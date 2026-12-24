#include "runtime.h"
#include "image.h"
#include "runtime_spawners.h"
#include "codepatch.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
#ifndef MOD_FAKE_NETWORK
    void Runtime::tickQuadTraces(uint64_t now){
        if(!sampler)return;namespace ba=mod::bossapi;
        for(const auto& [key,b]:bosses.bosses()){
            if(b.kind!=ba::Kind::Quad||!b.anchored||!b.entity)continue;
            auto it=spawnMade.fights.find(key);if(it==spawnMade.fights.end())continue;
            auto& t=spawnerState->quadTraces[key];if(t.done())continue;
            const auto a=anchorNow();const ba::Vec3 porter=a.pose.available?ba::Vec3{a.pose.position[0],a.pose.position[1],a.pose.position[2]}:ba::Vec3{0,0,0};
            for(const auto& row:t.step(ba::readQuadFrame(*sampler,b.entity,it->second.fight.id,porter,mod::moverclamp::clamped()),now))note(row.c_str());}}
    void Runtime::tickGhostTraces(uint64_t now){
        if(!sampler)return;namespace ba=mod::bossapi;
        for(const auto& [key,b]:bosses.bosses()){
            if(b.kind!=ba::Kind::Ghost)continue;
            auto it=spawnMade.fights.find(key);if(it==spawnMade.fights.end())continue;
            const uint32_t id=it->second.fight.id&mod::spawners::NoActor;
            auto t=spawnerState->ghostTraces.find(key);
            if(t==spawnerState->ghostTraces.end()||(t->second.second.done()&&t->second.first!=id))spawnerState->ghostTraces[key]={id,ba::GhostTrace{}};}   // a new fight under the key: traced again
        for(auto& [key,t]:spawnerState->ghostTraces)if(!t.second.done())for(const auto& row:t.second.step(ba::readGhostFrame(*sampler,t.first),now))note(row.c_str());}
    static constexpr int32_t LedGrows=8;static constexpr uint64_t LedUpMs=2500;   // a catcher comes with 23 components and has 43 or so when it rises, 3 s later
    void Runtime::tickBossOptions(uint64_t now){
        namespace ba=mod::bossapi;if(!sampler)return;const mod::ImageBase B=sampler->base;
        for(auto it=spawnerState->optStates.begin();it!=spawnerState->optStates.end();){const auto b=bosses.bosses().find(it->first);
            if(b==bosses.bosses().end()||b->second.state==ba::State::Gone||b->second.state==ba::State::Refused)it=spawnerState->optStates.erase(it);else ++it;}
        auto send=[B](uint64_t e,void* m){reinterpret_cast<void(*)(uint64_t,void*,int)>(B+ba::SendNotify)(e,m,0);};
        auto say=[this](uint32_t key,const ba::Boss& b,const std::string& what){note(("BOSSOPT "+mod::bosstrap::hexText(key)+" "+ba::name(b.kind)+": "+what+"\n").c_str());};
        for(const auto& [key,b]:bosses.bosses()){
            if(b.state!=ba::State::Fighting||!b.entity)continue;
            const bool held=b.behaviour==ba::Behaviour::Hold&&b.kind!=ba::Kind::Titan;
            if(!b.opts.any()&&!held)continue;
            auto& st=spawnerState->optStates[key];
            if(st.entity!=b.entity){st=OptState{};st.entity=b.entity;st.since=now;}
            // One that a player leads sleeps once it has come up: put to sleep before, it is never drawn (catchercopy.h). Its entity has more components from then on;
            // a whale can be told to come up asleep (mod_runtime_beast.cpp). tickBeasts puts it back to its place and keeps it there.
            if(b.opts.led&&!st.asleep){int32_t n=0;if(sampler->read(b.entity+mod::game::Entity::ComponentCount,&n,4)&&n>0){if(!st.parts)st.parts=n;if(!st.grownAt&&n>=st.parts+LedGrows)st.grownAt=now;}
                const bool up=b.kind==ba::Kind::Whale?now>=st.since+1500:st.grownAt&&now>=st.grownAt+LedUpMs;if(up||now>=st.since+15000){
                ba::SleepMessage m;m.vtable=B+ba::SleepVtable;m.asleep=1;send(b.entity,&m);st.asleep=true;say(key,b,"led: AI sleep sent after "+std::to_string(now-st.since)+" ms, "+std::to_string(st.parts)+" -> "+std::to_string(n)+" components");}}
            if(now<st.next)continue;st.next=now+(b.opts.led&&!st.asleep?100:1000);
            if(now-st.since<2000)continue;   // the fight's actor bound to its components first (MsgSetGameActorId)
            mod::bossapi::Vec3 place{};sampler->readStrict(b.entity+ba::EntityPosition,place.data(),24);
            if(!st.applied){st.applied=true;st.at=place;st.checkAt=now+10000;std::string why;
                if(b.opts.led)for(const auto& f:mod::multiboss::read(*sampler).fights)if(f.active&&f.entity==b.entity)keepTerritory(f.territory,b.kind,true);
                if(b.kind!=ba::Kind::Titan){   // the private parameter: life, abandon distance (held: the porter may go 400 m), weather
                    const uint64_t c=ba::componentOf(*sampler,b.entity,ba::BaseComponentType,why);uint64_t P=0,actor=0;
                    if(c&&sampler->readStrict(c+ba::CompParam,&P,8)&&P&&sampler->readStrict(c+ba::CompActor,&actor,8)){
                        const size_t size=ba::paramSize(*sampler,P,why);
                        if(size&&(spawnerState->paramPool||(spawnerState->paramPool=newParamPool(ParamSlots*ba::ParamMax)))&&spawnerState->paramUsed<ParamSlots){
                            std::vector<uint8_t> bytes(size);
                            if(sampler->readStrict(P,bytes.data(),size)){
                                const auto what=ba::privateParam(bytes,b.opts,held?ba::HeldTerritoryM:0);
                                uint8_t* mine=spawnerState->paramPool+ba::ParamMax*spawnerState->paramUsed++;std::memcpy(mine,bytes.data(),size);const uint64_t M=reinterpret_cast<uint64_t>(mine);
                                *reinterpret_cast<uint64_t*>(c+ba::CompParam)=M;*reinterpret_cast<uint64_t*>(c+ba::CompParam2)=M;
                                if(actor)*reinterpret_cast<uint64_t*>(actor+ba::ActorParam)=M;st.param=M;st.from=P;
                                say(key,b,"its own parameter "+mod::bosstrap::hexText(M)+" (from "+mod::bosstrap::hexText(P)+"): "+what);}
                            else say(key,b,"options NOT applied: its parameter is unreadable");}
                        else say(key,b,"options NOT applied: "+(why.empty()?std::string("no room for another private parameter"):why));}
                    else say(key,b,"options NOT applied: "+(why.empty()?std::string("its catcher component has no parameter or actor"):why));}
                else if(b.opts.life!=100){   // the titan: its damage scale, after MsgSetGameActorId wrote 1/LifeScale
                    const uint64_t c=ba::componentOf(*sampler,b.entity,ba::TitanDamageType,why);float s=0;
                    if(c&&sampler->readStrict(c+ba::TitanScale,&s,4)&&std::isfinite(s)&&s>0){st.scale0=s;st.scale=ba::titanScale(s,b.opts.life);*reinterpret_cast<float*>(c+ba::TitanScale)=st.scale;
                        say(key,b,"life "+std::to_string(b.opts.life)+" %: damage scale "+std::to_string(s)+" -> "+std::to_string(st.scale));}
                    else say(key,b,"life NOT applied: "+(why.empty()?std::string("its damage scale is unreadable"):why));}
                if(b.opts.calm&&!b.opts.led){   // its AI asleep (MsgSleepAIIndividual) until hurt or the porter within engage
                    ba::SleepMessage m;m.vtable=B+ba::SleepVtable;m.asleep=1;send(b.entity,&m);st.asleep=true;
                    say(key,b,"calm: AI sleep sent"+(b.opts.engage?", woken by a hit or the porter within "+std::to_string(b.opts.engage)+" m":", woken by a hit"));}}
            if(b.kind==ba::Kind::Titan&&st.scale>0){   // unknown: does the game write the scale again (a difficulty change)?
                const uint64_t c=[&]{std::string w;return ba::componentOf(*sampler,b.entity,ba::TitanDamageType,w);}();float s=0;
                if(c&&sampler->readStrict(c+ba::TitanScale,&s,4)&&s!=st.scale){say(key,b,"life: the game wrote the damage scale again ("+std::to_string(s)+"); applied again");
                    st.scale0=s;st.scale=ba::titanScale(s,b.opts.life);*reinterpret_cast<float*>(c+ba::TitanScale)=st.scale;}}
            if(st.asleep&&!st.woken&&!b.opts.led){   // wake: hurt (the life bar below 100), or the porter within engage
                bool hurt=false;std::string w;
                if(b.kind!=ba::Kind::Titan){const uint64_t c=ba::componentOf(*sampler,b.entity,ba::BaseComponentType,w);float l=100;if(c&&sampler->readStrict(c+ba::CompLife,&l,4))hurt=l<100;}
                const auto a=anchorNow();double away=1e9;if(a.entity&&a.pose.available)away=std::hypot(a.pose.position[0]-place[0],a.pose.position[1]-place[1]);
                if(hurt||(b.opts.engage&&away<=b.opts.engage)){ba::SleepMessage m;m.vtable=B+ba::SleepVtable;m.asleep=0;send(b.entity,&m);st.woken=true;
                    say(key,b,std::string("calm: woken (")+(hurt?"hurt":"the porter "+std::to_string(int(away))+" m away")+")");}}
            if(b.kind==ba::Kind::Whale&&(b.opts.dive==0||b.opts.fly==0)){   // kept surfaced / out of flight, sent every second
                ba::NotifyMessage m;m.vtable=B+ba::NotifyVtable;
                if(b.opts.dive==0){m.hash=ba::EnableAutoSinking;m.payload=0;m.consumed=0;send(b.entity,&m);m.hash=ba::SetRising;m.payload=1;m.consumed=0;send(b.entity,&m);}
                if(b.opts.fly==0){m.hash=ba::SetFlyMode;m.payload=0;m.consumed=0;send(b.entity,&m);}}
            if(!st.checked&&now>=st.checkAt){st.checked=true;   // one line per unknown, 10 s after the options took
                std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
                o<<"10 s on: moved "<<std::hypot(place[0]-st.at[0],place[1]-st.at[1])<<" m, height "<<place[2];
                if(st.param){std::string w;const uint64_t c=ba::componentOf(*sampler,b.entity,ba::BaseComponentType,w);uint64_t P=0;float l=-1;
                    if(c){sampler->readStrict(c+ba::CompParam,&P,8);sampler->readStrict(c+ba::CompLife,&l,4);}
                    o<<"; its parameter "<<(P==st.param?"still its own":"REPLACED by the game ("+mod::bosstrap::hexText(P)+")")<<", life bar "<<l;}
                if(st.asleep)o<<"; calm: "<<(st.woken?"woken":"still asleep")<<" (did it stay surfaced and idle? the picture says)";
                if(b.kind==ba::Kind::Whale&&(b.opts.dive==0||b.opts.fly==0)){std::string w;const uint64_t W=ba::whaleComponent(*sampler,b.entity,w);uint8_t dv=0,fl=0;
                    if(W){sampler->readStrict(W+ba::WhaleDiveFlag,&dv,1);sampler->readStrict(W+ba::WhaleFlyMode,&fl,1);}o<<"; whale dive flag (W+0x154) "<<int(dv)<<", fly mode (W+0x157) "<<int(fl);}
                say(key,b,o.str());}}
    }
#endif
#ifndef MOD_FAKE_NETWORK
    void Runtime::tickPlacedSpheres(uint64_t now){
        if(!sampler||now<placedSpheresAt)return;placedSpheresAt=now+250;
        namespace mb=mod::multiboss;
        const auto going=worldGoing();const uint64_t porter=anchorNow().entity;
        if(going.first||going.second||porter!=spawnerState->placedSpheresPorter){spawnerState->placedSpheres.forget();sceneFog.forget();spawnerState->quadPatch.forget();spawnerState->mercyOurs=false;spawnerState->placedSpheresPorter=porter;return;}
        // What the groups' boss options want (trapwants.h: the feature module's policy while it holds the registry).
        const auto wants=spawnFront.wants();
        sceneFog.want(sceneFogLab||wants.weatherOff);   // weather=off (trapopts.h) of a group not gone yet
        std::vector<uint64_t> params;std::map<uint32_t,uint64_t> paramOf;   // the placed fights' parameters, by boss key
        uint64_t C=0,array=0;int32_t n=0;
        if(sampler->read(sampler->base+mb::CatcherSlot,&C,8)&&C&&sampler->read(C+mb::Records,&n,4)&&n>0&&n<=int32_t(mb::MaxRecords)&&sampler->read(C+mb::RecordArray,&array,8)&&array)
            for(const auto& [key,b]:bosses.bosses()){
                auto it=spawnMade.fights.find(key);if(it==spawnMade.fights.end())continue;
                const uint32_t id=it->second.fight.id&mb::NoActor;
                for(int32_t i=0;i<n;++i){const uint64_t r=array+uint64_t(i)*mb::RecordSize;uint32_t rid=0;uint64_t T=0;uint8_t ended=1;mod::bossapi::Vec3 c{};
                    if(!sampler->read(r+mb::RecordId,&rid,4)||(rid&mb::NoActor)!=id||!sampler->read(r+mb::RecordEnded,&ended,1)||ended||!sampler->read(r+mb::RecordTerritory,&T,8)||!T)continue;
                    if(sampler->read(T+mod::bossapi::TerritoryCentre,c.data(),24)&&std::isfinite(c[0])&&std::isfinite(c[1]))spawnerState->placedSpheres.mark(c,now);
                    if(const uint64_t P=mb::parameterOf(*sampler,T)){params.push_back(P);paramOf[key]=P;}}}
        // kind.reinforce=false (quads) and mercy, by the registry groups whose bosses fight now.
        {std::vector<uint64_t> keep;bool mercy=false;
         auto r32=[this](uint64_t at,uint32_t& v){return sampler->read(at,&v,4);};auto w32=[](uint64_t at,uint32_t v){*reinterpret_cast<volatile uint32_t*>(at)=v;};
         for(const auto& [k,g]:spawnReg.groups()){if(g.state!=mod::spawnreg::State::Alive)continue;
             for(auto key:g.members){auto pit=paramOf.find(uint32_t(key));if(pit==paramOf.end())continue;
                 if(mod::trapwants::listed(wants.mercy,k))mercy=true;
                 if(mod::trapwants::listed(wants.quiet,k))
                     for(const auto& [at,v]:mod::bossapi::quadNoReinforce(pit->second,[this](uint64_t a,uint64_t& v){return sampler->read(a,&v,8);})){
                         keep.push_back(at);if(spawnerState->quadPatch.set(at,v,r32,w32))note(("SPAWNREG group "+std::to_string(k)+" quad: kind.reinforce=false: "+mod::bosstrap::hexText(at)+" set to "+std::to_string(v)+"\n").c_str());}}}
         if(const size_t back=spawnerState->quadPatch.keep(keep,r32,w32))note(("SPAWNREG quad reinforcements: "+std::to_string(back)+" parameter value(s) put back\n").c_str());
         const auto branch=mod::godmode::eatBranch(*sampler);
         const auto step=mod::bossapi::mercyStep(mercy,branch==mod::godmode::Branch::Original,branch==mod::godmode::Branch::Patched,spawnerState->mercyOurs,godmode.isOn());
         if(step!=mod::bossapi::MercyStep::None&&godReady()){
             const bool patch=step==mod::bossapi::MercyStep::Patch;
             if(godApi->eat&&godApi->eat(sampler->base+mod::godmode::EatBranch,patch?mod::godmode::EatPatched:mod::godmode::EatOriginal)){spawnerState->mercyOurs=patch;
                 note(patch?"SPAWNREG mercy: a placed catcher's catch never kills (its eat event sent to holds-nobody)\n":"SPAWNREG mercy: no mercy group fights: the eat event put back\n");}}}
        for(const auto& row:sceneFog.step(params,[this](uint64_t at,uint8_t& v){return sampler->read(at,&v,1);},[](uint64_t at,uint8_t v){*reinterpret_cast<volatile uint8_t*>(at)=v;}))note(row.c_str());
        const auto centres=spawnerState->placedSpheres.centres(now);
        if(const size_t k=mod::bossapi::removeSpheresAt(*sampler,centres,[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);})){
            spawnerState->placedSpheres.taken+=k;note(("BOSSAPI took out "+std::to_string(k)+" cleared sphere(s) at a placed fight's point (spawnable there again)\n").c_str());}}
#endif
#ifndef MOD_FAKE_NETWORK
    void Runtime::titanLeave(uint64_t entity){
        namespace bt=mod::bosstrap;namespace lv=mod::bosstrap::leave;
        if(!entity||!sampler)return;
        const auto t=bt::titanEntity(*sampler,entity);
        if(t.gone){note(("SPAWN titan entity "+bt::hexText(entity)+" is out of the world already\n").c_str());return;}
        if(!t.refused.empty()){note(("SPAWN titan entity "+bt::hexText(entity)+" left in the world: "+t.refused+"\n").c_str());return;}
        std::array<uint8_t,16> got{};uint64_t world=0,vtable=0,remove=0;const mod::ImageBase B=sampler->base;
        sampler->read(B+lv::RemoveEntity,got.data(),16);sampler->read(B+lv::WorldSlot,&world,8);
        if(world&&sampler->read(world,&vtable,8)&&vtable)sampler->read(vtable+lv::WorldRemove,&remove,8);
        if(const auto no=bt::removalPins(B,got,world,vtable,remove);!no.empty()){
            note(("SPAWN titan entity "+bt::hexText(entity)+" left in the world: "+no+"\n").c_str());return;}
        reinterpret_cast<void(*)(uint64_t)>(B+lv::RemoveEntity)(entity);
        note(("SPAWN titan entity "+bt::hexText(entity)+" (component "+bt::hexText(t.component)+", children "+bt::hexText(t.children[0])+" "+bt::hexText(t.children[1])+" "+bt::hexText(t.children[2])
              +") taken out of the world: "+bt::leftWorld(*sampler,t)+"\n").c_str());}
#endif
#ifndef MOD_FAKE_NETWORK
    void Runtime::bodyLeave(uint64_t entity){
        namespace bt=mod::bosstrap;namespace lv=mod::bosstrap::leave;
        if(!entity||!sampler)return;
        const auto t=bt::bodyEntity(*sampler,entity);
        if(t.gone)return;
        if(!t.refused.empty()){note(("SPAWN catcher body "+bt::hexText(entity)+" left to the game: "+t.refused+"\n").c_str());return;}
        std::array<uint8_t,16> got{};uint64_t world=0,vtable=0,remove=0;const mod::ImageBase B=sampler->base;
        sampler->read(B+lv::RemoveEntity,got.data(),16);sampler->read(B+lv::WorldSlot,&world,8);
        if(world&&sampler->read(world,&vtable,8)&&vtable)sampler->read(vtable+lv::WorldRemove,&remove,8);
        if(const auto no=bt::removalPins(B,got,world,vtable,remove);!no.empty()){note(("SPAWN catcher body "+bt::hexText(entity)+" left to the game: "+no+"\n").c_str());return;}
        reinterpret_cast<void(*)(uint64_t)>(B+lv::RemoveEntity)(entity);
        uint64_t flags=0;sampler->read(entity+lv::EntityFlags,&flags,8);
        note(("SPAWN catcher body "+bt::hexText(entity)+" taken out of the world: "+((flags&lv::Removed)?"removed":(flags&lv::InWorld)?"STILL IN THE WORLD":"queued for the world's next pass")+"\n").c_str());}
#endif
    mod::localplayer::Local Runtime::localNow(){
        if(!sampler)return {};
        if(localTick!=tickId){localMemo=mod::localplayer::resolve(*sampler);localTick=tickId;}return localMemo;}
    mod::puppet::Anchor Runtime::anchorNow(){if(anchorTick!=tickId){anchorMemo=mod::puppet::readLocalAnchor(*sampler,localNow());anchorTick=tickId;}return anchorMemo;}
    bool Runtime::doubleBusy(uint64_t entity){if(!twin)return false;if(busyTick!=tickId||busyEntity!=entity){busyMemo=twin->gameUsesDouble(entity);busyTick=tickId;busyEntity=entity;}return busyMemo;}
    size_t Runtime::arenaIndex(mod::arenakinds::Kind k){return size_t(k);}
    size_t Runtime::arenaIndex(mod::arenaload::Boss b){return size_t(mod::arenakinds::ofBoss(b));}
    mod::muleat::Gate Runtime::muleAtGate(bool gameContext){
        mod::muleat::Gate g;g.thread=gameContext;g.lab=config.puppetProbe&&!cargoCommand.empty();
        if(!sampler)return g;
        const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        g.loaded=cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)));
        g.play=g.loaded&&inWorldNow()&&!inEvent&&!cache.local.vehicle;
        g.porter=anchorNow().entity;sampler->read(sampler->base+mod::game::GameActorManager::Slot,&g.manager,8);return g;}
    void Runtime::ensureWeaponSlots(){
        if(spawnerState->weaponSlotsTried||!sampler)return;spawnerState->weaponSlotsTried=true;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        try{mod::weaponslots::install(*sampler);mod::muleat::setOverflow(true);
            note("WEAPONSLOTS overflow installed: past the game's 288 weapon slots, chunks of 64 are made as bodies need them\n");}
        catch(const std::exception& e){note((std::string("WEAPONSLOTS overflow not installed: ")+e.what()+"; bodies stay paced by the 288\n").c_str());}
#endif
    }
    void Runtime::trimWeaponSlots(uint64_t now){
        if(!sampler||!mod::weaponslots::installed())return;
        uint64_t manager=0;sampler->read(sampler->base+mod::game::GameActorManager::Slot,&manager,8);
        const uint64_t world=anchorNow().entity^(manager<<1);
        if(world!=spawnerState->weaponSlotsWorld||now>=spawnerState->weaponSlotsTrimAt){spawnerState->weaponSlotsWorld=world;spawnerState->weaponSlotsTrimAt=now+60000;
            if(const auto n=mod::weaponslots::trim(*sampler))note(("WEAPONSLOTS "+std::to_string(n)+" overflow chunk(s) with no slot in use given back\n").c_str());}
    }
    void Runtime::runMuleAt(const mod::muleat::Command& c,bool gameContext){
        if(c.verb==mod::muleat::Verb::At)ensureWeaponSlots();
        if(!sampler)return;
        const auto g=muleAtGate(gameContext);auto log=[this](const std::string& t){note(t.c_str());};
        if(!g.lab){log("MULEAT refused: lab command requires puppet_probe\n");return;}
        try{if(c.verb==mod::muleat::Verb::Census){mod::muleat::census(*sampler,spawnerState->muleAtState,log);return;}
            if(!spawnerState->muleAtApi){spawnerState->muleAtApi=mod::muleat::native(*sampler);spawnerState->muleAtApi->ground=groundFn();}
            mod::muleat::command(*sampler,c,g,*spawnerState->muleAtApi,spawnerState->muleAtState,log);
        }catch(const std::exception& e){log(std::string("MULEAT unavailable: ")+e.what()+"\n");}}
    void Runtime::tickMuleAt(uint64_t now,bool gameContext){
        if(!sampler||!spawnerState->muleAtApi)return;
        auto g=muleAtGate(gameContext);g.play=g.play&&g.lab&&now>=spawnerState->muleAtPoll;
        if(g.play)spawnerState->muleAtPoll=now+250; // observe every load; poll pending streaming work at 250 ms
        mod::muleat::tick(*sampler,g,*spawnerState->muleAtApi,spawnerState->muleAtState,
            [this](const std::string& t){note(t.c_str());});}
    size_t Runtime::humanIndex(mod::humanload::Kind k){return size_t(k);}
    std::string Runtime::humanBusy(mod::humanload::Kind k){
        namespace hl=mod::humanload;const auto f=hl::family(k);
        if(auto shared=hl::sharedBy(humanLoads,k);!shared.empty())return shared;
        const uint64_t resource=humanLoads[humanIndex(k)].resource;
        if(f>=hl::Family::Gun){size_t n=0;for(const auto& o:actorMade.owned)n+=o.kind==k;return n?std::to_string(n)+" owned "+hl::name(k)+"(s): humanrelease first":std::string();}
        if(f==hl::Family::Cliff){
            const size_t n=hl::ownedOn(cliffMade.owned,resource,[this](const hl::CliffOwned& o){uint64_t r=0;if(o.unit)sampler->read(o.unit+mod::spawners::UnitResource,&r,8);return r;});
            return n?std::to_string(n)+" owned Cliff: cliffrelease first":std::string();}
        if(f==hl::Family::Higgs){
            if(!higgsMade.owned.empty())return std::to_string(higgsMade.owned.size())+" owned Higgs: higgsrelease first";
            if(higgsMade.kept&&!higgsMade.kept->refs.streamed)return "a higgskeep is held: higgsdrop first";
            return {};}
        if(const size_t n=hl::ownedOn(warriorMade.owned,resource,[](const mod::spawners::WarriorOwned& o){return o.resource;}))return std::to_string(n)+" owned soldier(s): warriorrelease first";
        if(warriorMade.kept&&!warriorMade.kept->streamed)return "a warriorkeep is held: warriordrop first";
        return {};}
    void Runtime::humanForget(mod::humanload::Kind k,uint64_t resource){
        namespace hl=mod::humanload;
        if(hl::family(k)==hl::Family::Higgs){if(higgsMade.kept&&higgsMade.kept->refs.streamed)higgsMade.kept.reset();}
        else if(hl::family(k)==hl::Family::Soldier&&warriorMade.kept&&warriorMade.kept->streamed&&warriorMade.kept->resource==resource)warriorMade.kept.reset();}
    void Runtime::runHumanLoad(const mod::humanload::Command& c,bool gameContext){
        namespace hl=mod::humanload;using P=hl::Progress;
        auto log=[this](const std::string& row){note(row.c_str());};
        if(!(config.puppetProbe&&!cargoCommand.empty())){note("HUMANLOAD refused: needs puppet_probe (the lab's command files)\n");return;}
        if(c.verb==hl::Verb::Scene){
            std::vector<std::pair<uint64_t,std::string>> extra;
            if(higgsMade.kept){extra.push_back({higgsMade.kept->refs.resource,"higgskeep's unit resource"});extra.push_back({higgsMade.kept->config,"higgskeep's config"});}
            if(warriorMade.kept){extra.push_back({warriorMade.kept->resource,"warriorkeep's unit resource"});extra.push_back({warriorMade.kept->config,"warriorkeep's config"});}
            hl::scene(*sampler,c,gameContext,extra,log);return;}
        const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        if(c.verb==hl::Verb::CliffAt||c.verb==hl::Verb::CliffRelease){
            if(!gameContext){note("HUMANLOAD cliff refused: not on the game thread\n");return;}
            try{const auto api=hl::nativeCliff(*sampler);
                uint64_t manager=0;sampler->read(sampler->base+mod::game::GameActorManager::Slot,&manager,8);
                const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
                if(cliffMade.world(anchorNow().entity,manager,cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)))))note("HUMANLOAD Cliff ownership forgotten: another world\n");
                // The first complete load of Cliff's family (WW1, WW2 or Vietnam).
                const hl::State* load=nullptr;for(const auto& l:humanLoads)if(!load&&l.active&&l.complete&&hl::family(l.kind)==hl::Family::Cliff)load=&l;
                if(c.verb==hl::Verb::CliffAt){if(load)hl::cliffAt(*sampler,*load,c.at,cliffMade,api,log);else note("HUMANLOAD cliffat refused: no complete humanload of Cliff's family\n");}
                else hl::cliffRelease(*sampler,cliffMade,api,log);}
            catch(const std::exception& e){note((std::string("HUMANLOAD cliff unavailable: ")+e.what()+"\n").c_str());}
            return;}
        if(c.verb==hl::Verb::At||c.verb==hl::Verb::Release){
            if(!gameContext){note("HUMANLOAD humanat refused: not on the game thread\n");return;}
            try{uint64_t manager=0;sampler->read(sampler->base+mod::game::GameActorManager::Slot,&manager,8);
                const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
                if(actorMade.world(anchorNow().entity,manager,cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)))))note("HUMANLOAD humanat ownership forgotten: another world\n");
                if(c.verb==hl::Verb::At){auto api=hl::nativeActors(*sampler,hl::family(*c.kind));api.ground=groundFn();hl::actorsAt(*sampler,humanLoads[humanIndex(*c.kind)],c.count,c.at,c.yaw,actorMade,api,log,c.shell,c.spots);}
                else{bool all=true;for(auto f:{hl::Family::Gun,hl::Family::Launcher,hl::Family::Plane}){
                        std::optional<hl::Kind> k;for(const auto& i:hl::kinds())if(i.family==f&&(!c.kind||*c.kind==i.kind))k=i.kind;
                        if(!k||std::none_of(actorMade.owned.begin(),actorMade.owned.end(),[&](const hl::Owned& o){return hl::family(o.kind)==f;}))continue;
                        all=hl::actorsRelease(*sampler,c.kind?c.kind:std::optional<hl::Kind>(),actorMade,hl::nativeActors(*sampler,f),log)&&all;break;}
                    if(actorMade.owned.empty()&&all)note("HUMANLOAD humanrelease: nothing owned now\n");}}
            catch(const std::exception& e){note((std::string("HUMANLOAD humanat unavailable: ")+e.what()+"\n").c_str());}
            return;}
        hl::Gate g;g.thread=gameContext;g.loaded=cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)));
        g.busy=[this](hl::Kind k){return humanBusy(k);};
        if(c.kind)g.shares=[this,k=*c.kind](uint64_t resource){return mod::humanload::sharable(humanLoads,k,resource);};
        hl::Api api;
        if(gameContext)try{api=hl::native(*sampler);}catch(const std::exception& e){note((std::string("HUMANLOAD unavailable: ")+e.what()+"\n").c_str());return;}
        std::vector<hl::Kind> kinds;
        if(c.kind)kinds.push_back(*c.kind);
        else for(const auto& i:hl::kinds())if(humanLoads[humanIndex(i.kind)].active)kinds.push_back(i.kind);
        if(kinds.empty()){note("HUMANLOAD: nothing loaded\n");return;}
        for(auto k:kinds){auto& state=humanLoads[humanIndex(k)];
            if(c.verb==hl::Verb::Load){hl::load(*sampler,k,c.pool,c.files,g,api,state,log);continue;}
            if(c.verb==hl::Verb::Unload){const uint64_t resource=state.resource;if(hl::unload(*sampler,g,api,state,log))humanForget(k,resource);continue;}
            if(hl::loaded(*sampler,g,api,state,log)!=P::Complete)continue;
            std::string why;
            if(hl::family(k)==hl::Family::Higgs&&!higgsMade.kept){if(auto h=hl::adoptHiggs(*sampler,state,why))higgsMade.kept=std::move(*h);
                note(higgsMade.kept?"HUMANLOAD higgs: handed to higgsat (higgskept reads it)\n":("HUMANLOAD higgs: NOT handed to higgsat: "+why+"\n").c_str());}
            if(hl::family(k)==hl::Family::Soldier&&!warriorMade.kept){if(auto w=hl::adoptWarrior(*sampler,state,why))warriorMade.kept=std::move(*w);
                note(warriorMade.kept?"HUMANLOAD soldier: handed to warriorat (warriorkept reads it)\n":("HUMANLOAD soldier: NOT handed to warriorat: "+why+"\n").c_str());}}
    }
    mod::spawners::KeepClear::Look Runtime::spawnLook(){
        mod::spawners::KeepClear::Look l;l.inWorld=inWorldNow();l.porter=anchorNow().entity;
        if(!sampler)return l;
        auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        l.loaded=cache.available&&(u.flagsKnown?!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13))):!cache.gated);   // bit 13: GameOver
        sampler->read(sampler->base+mod::spawners::CatcherManagerSlot,&l.manager,8);
        return l;}
    void Runtime::tickSpawners(uint64_t now){
        if(!sampler)return;
        if(const uint64_t porter=anchorNow().entity;porter&&spawnMade.world(porter))
            note("SPAWN another world (a load, a Game Over): the MULE ids and the catcher fights made before (keyed ones too) are forgotten\n");
        if(const uint64_t porter=anchorNow().entity;porter&&fightCap.world(porter))note("MULTIBOSS cap back to 4: another world (a load, a Game Over)\n");
        {   // A load with a territory kept or an arena held: seen once, the held set read and logged (farWorld).
            const bool held=!farState.kept.empty()||!farState.arena.empty();
            const auto look=held?spawnLook():mod::spawners::KeepClear::Look{};
            // A ghostkeep copy is freed at a world change: the far api for that (only while one is held).
            std::optional<mod::spawners::FarApi> farApi;
            for(const auto& k:farState.kept)if(k.copy&&!farApi)try{farApi=mod::spawners::nativeFar(*sampler);}catch(const std::exception& e){noteLimited("spawn-far",60000,std::string("SPAWN far-world call unavailable (a kept copy is not freed at a world change): ")+e.what());}
            mod::spawners::farWorld(*sampler,sampler->base,farState,look.loaded,look.porter,look.manager,[this](const std::string& row){note(row.c_str());},farApi?&*farApi:nullptr);}
        if(mod::spawners::holding(farState)){   // path=hold: each held titan's move helper on its own route (after farWorld saw the world)
            if(!spawnerState->holdApi&&!spawnerState->holdUnavailable){
                try{spawnerState->holdApi=mod::spawners::nativeHold(*sampler);}
                catch(const std::exception& e){spawnerState->holdUnavailable=true;note((std::string("SPAWN hold unavailable: ")+e.what()+"\n").c_str());}}
            if(spawnerState->holdApi){const auto look=spawnLook();
                mod::spawners::holdStep(*sampler,sampler->base,farState,*spawnerState->holdApi,look.loaded,look.porter,now,[this](const std::string& row){note(row.c_str());});}}
        if(!spawnerState->spawnRetry.empty()){
            auto due=std::move(spawnerState->spawnRetry);spawnerState->spawnRetry.clear();
            for(auto& [c,until]:due){
                if(now>=until){note("SPAWN cleanup line dropped: the gate refused it for 120 s\n");continue;}
                runSpawner(c,anchorNow(),true,until);}}
        if(!warriorMade.owned.empty()){   // warriorat's ids name other actors after a load: forgotten, never released there
            uint64_t warriorManager=0;sampler->read(sampler->base+mod::game::GameActorManager::Slot,&warriorManager,8);
            const auto warriorUi=mod::ui::read(*sampler,sampler->base,cache.available);
            const bool warriorLoaded=cache.available&&warriorUi.flagsKnown&&!(warriorUi.flags&(mod::ui::LoadingMask|mod::ui::bit(13)));
            if((!cache.available||warriorUi.flagsKnown)&&warriorMade.world(anchorNow().entity,warriorManager,warriorLoaded))
                note("SPAWN warrior ownership forgotten at load/world change; old ids never released in the new world\n");}
        if(warriorMade.kept&&warriorMade.kept->listed){   // the unit warriorrestore made belongs to that actor manager only
            uint64_t manager=0;
            if(sampler->read(sampler->base+mod::game::GameActorManager::Slot,&manager,8)&&manager&&manager!=warriorMade.kept->manager){
                warriorMade.kept->listed=false;note("SPAWN the restored warrior unit's actor manager is gone (another world): the unit is forgotten, the references stay until warriordrop\n");}}
        if(higgsWatchUntil&&now>=higgsWatchNext){
            note(mod::spawners::higgsWatch(*sampler,sampler->base,higgsMade).c_str());
            higgsWatchNext=now+10000;if(now>=higgsWatchUntil)higgsWatchUntil=0;}
        // A Higgs falling through the world is released before the game unlinks his body (live sc4 crash, higgsFallGuard).
        if(!higgsMade.owned.empty()&&now>=spawnerState->higgsFallNext){spawnerState->higgsFallNext=now+1000;
            try{const auto api=mod::spawners::nativeHiggs(*sampler);if(const auto r=mod::spawners::higgsFallGuard(*sampler,sampler->base,higgsMade,api);!r.empty())note(r.c_str());
                // A released Higgs's private unit, unlisted once the body he gave back is gone (the body sweep below).
                if(const auto r=mod::spawners::higgsUnitSweep(*sampler,sampler->base,higgsMade,api);!r.empty())note(r.c_str());}
            catch(const std::exception& e){note(("SPAWN Higgs fall guard unavailable: "+std::string(e.what())+"\n").c_str());spawnerState->higgsFallNext=now+60000;}}
        if(!higgsMade.owned.empty()){
            const auto u=mod::ui::read(*sampler,sampler->base,cache.available);uint64_t manager=0;
            sampler->read(sampler->base+mod::game::GameActorManager::Slot,&manager,8);
            if((!cache.available||u.flagsKnown)&&higgsMade.world(anchorNow().entity,manager,
                cache.available&&u.flagsKnown&&!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13)))))
                note("SPAWN Higgs ownership forgotten at load/world change; references retained\n");}
        if(!cliffMade.owned.empty()){uint64_t manager=0;sampler->read(sampler->base+mod::game::GameActorManager::Slot,&manager,8);
            const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
            if((!cache.available||u.flagsKnown)&&cliffMade.world(anchorNow().entity,manager,cache.available&&u.flagsKnown&&!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13)))))
                note("HUMANLOAD Cliff ownership forgotten at load/world change\n");}
        if(!actorMade.owned.empty()){uint64_t manager=0;sampler->read(sampler->base+mod::game::GameActorManager::Slot,&manager,8);
            const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
            if((!cache.available||u.flagsKnown)&&actorMade.world(anchorNow().entity,manager,cache.available&&u.flagsKnown&&!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13)))))
                note("HUMANLOAD humanat ownership forgotten at load/world change\n");}
        // A body one of the mod's human actors gave back (down to a lower detail level, live sc4) is destroyed before an
        // actor of that unit can take it again: the game's reuse moves it before linking it (bodypool.h).
        if(!higgsMade.owned.empty()||!cliffMade.owned.empty()||!actorMade.owned.empty()){
            std::vector<uint64_t> units;for(const auto& o:higgsMade.owned)units.push_back(o.unit);for(const auto& o:cliffMade.owned)units.push_back(o.unit);
            for(const auto& o:actorMade.owned)units.push_back(o.unit);
            std::sort(units.begin(),units.end());units.erase(std::unique(units.begin(),units.end()),units.end());
            const auto find=mod::bodypool::nativeFind(*sampler);const auto destroy=mod::bodypool::native(*sampler);
            for(const uint64_t unit:units)if(unit)mod::bodypool::clear(*sampler,unit,find,destroy,[this](const std::string& row){note(("SPAWN "+row).c_str());},"body sweep");}
        for(const auto& kindInfo:mod::humanload::kinds())if(const auto k=kindInfo.kind;mod::humanload::world(*sampler,humanLoads[humanIndex(k)])){
            humanForget(k,humanLoads[humanIndex(k)].resource);note((std::string("HUMANLOAD ")+mod::humanload::name(k)+": the world changed: its unit is the old world's; humanunload gives the request back\n").c_str());}
        if(higgsMade.kept&&higgsMade.kept->refs.listed){
            uint64_t manager=0;sampler->read(sampler->base+mod::game::GameActorManager::Slot,&manager,8);
            if(manager&&manager!=higgsMade.kept->refs.manager)higgsMade.kept->refs.listed=false;}
        using S=mod::spawners::KeepClear::Step;
        auto& keep=spawnMade.keep;if(!keep.on())return;
        const auto step=keep.step(spawnLook(),now);
        if(step==S::Ended){note(("SPAWN keep-clear over: "+std::to_string(keep.taken)+" cleared sphere(s) taken out\n").c_str());return;}
        if(step!=S::Write)return;   // off, or a game event: nothing written
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        auto poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
        if(size_t n=mod::spawners::removeNewSpheres(*sampler,sampler->base,keep.before(),poke)){keep.taken+=n;
            note(("SPAWN took out "+std::to_string(n)+" new cleared sphere(s)\n").c_str());}
#endif
    }
    bool Runtime::keyFree(uint32_t key){
        auto it=spawnMade.fights.find(key);if(it==spawnMade.fights.end())return true;
        for(uint32_t id:mod::spawners::readFight(*sampler,sampler->base).ids)if(id==(it->second.fight.id&mod::spawners::NoActor))return false;
        spawnMade.fights.erase(it);return true;}
    void Runtime::runMultiboss(const mod::multiboss::Request& r,bool gameContext){
        const bool lab=config.puppetProbe&&!cargoCommand.empty()&&gameContext;
        if(r.cap){note(fightCap.ask(r,lab).c_str());return;}
        if(!lab){note("MULTIBOSS refused: needs puppet_probe and the game thread\n");return;}
        namespace mb=mod::multiboss;
        const auto census=mb::read(*sampler);std::ostringstream o;o<<mb::text(census)<<fightCap.ask(r,lab);
        auto hex=[](uint64_t v){std::ostringstream h;h<<"0x"<<std::hex<<v;return h.str();};
        if(spawnMade.fight)o<<"MULTIBOSS mod fight (unkeyed) id "<<hex(spawnMade.fight->id&mod::spawners::NoActor)<<" territory "<<hex(spawnMade.fight->territory)<<"\n";
        for(const auto& [key,k]:spawnMade.fights)o<<"MULTIBOSS mod fight key "<<key<<" id "<<hex(k.fight.id&mod::spawners::NoActor)<<" territory "<<hex(k.fight.territory)<<"\n";
        if(farState.borrowed.active)o<<"MULTIBOSS mod borrowed (unkeyed) territory "<<hex(farState.borrowed.territory)<<" fight "<<hex(farState.borrowed.id)<<"\n";
        for(const auto& [key,f]:farState.keyed)o<<"MULTIBOSS mod borrowed key "<<key<<" territory "<<hex(f.territory)<<" fight "<<hex(f.id)<<(f.shared?" shared":"")<<(f.standIn?" stand-in":"")<<"\n";
        auto pathLine=[&](const std::string& who,const mod::spawners::Far& f){if(!f.path.path)return;std::ostringstream b;b.setf(std::ios::fixed);b.precision(1);
            b<<f.path.by[0]<<","<<f.path.by[1]<<","<<f.path.by[2];
            if(f.path.mode==mod::spawners::PathMode::Toward)b<<", turned "<<f.path.turn<<" deg, stretched x"<<f.path.stretch;
            o<<"MULTIBOSS mod titan path "<<hex(f.path.path)<<" ("<<f.path.nodes.size()<<" nodes) path="<<mod::spawners::pathName(f.path.mode)<<": first node moved by "<<b.str()<<" with "<<who<<"'s territory\n";};
        if(farState.borrowed.active)pathLine("the unkeyed far fight",farState.borrowed);
        for(const auto& [key,f]:farState.keyed)pathLine("key "+std::to_string(key),f);
        o<<mod::spawners::holdText(*sampler,sampler->base,farState,spawnerState->holdApi?*spawnerState->holdApi:mod::spawners::HoldApi{});
        for(const auto& k:farState.kept)o<<"MULTIBOSS mod kept "<<mod::spawners::typeName(k.type)<<" territory "<<hex(k.territory)<<" parameter "<<hex(mb::parameterOf(*sampler,k.territory))
            <<(census.firstParameter&&mb::parameterOf(*sampler,k.territory)==census.firstParameter?" (C+0xc0: the first fight's)":"")<<"\n";
        for(size_t i=0;i<spawnerState->arenaLoads.size();++i)if(spawnerState->arenaLoads[i].active)
            o<<"MULTIBOSS mod arena "<<(i?"whale":"titan")<<" territory "<<hex(spawnerState->arenaLoads[i].territory)<<" listed "<<spawnerState->arenaLoads[i].listed
             <<(spawnerState->arenaLoads[i].poolSet?" pool "+std::to_string(spawnerState->arenaLoads[i].pool)+" (R+0x20 was "+std::to_string(spawnerState->arenaLoads[i].poolOriginal)+")":std::string())
             <<(spawnerState->arenaLoads[i].entitiesSet?" entity slots "+std::to_string(spawnerState->arenaLoads[i].pool)+" (R+0x24 was "+std::to_string(spawnerState->arenaLoads[i].entitiesOriginal)+")":std::string())<<"\n";
        std::vector<uint64_t> held;for(auto& t:mod::spawners::readTerritories(*sampler,sampler->base,mod::spawners::readUnits(*sampler,sampler->base)))held.push_back(t.address);
        for(auto& k:farState.kept)held.push_back(k.territory);
        const auto no=mb::refusal(census,{},held,fightCap.value);
        o<<"MULTIBOSS next fight: "<<(no.empty()?std::string("allowed"):"refused: "+no)<<"\n";
        note(o.str().c_str());}
    mod::arenaload::Progress Runtime::runArenaLoad(const mod::arenaload::Command& c,bool gameContext,std::string* last){
        namespace al=mod::arenaload;
        const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        // Which kind's load: the one named; else the only one asked (arenaloaded polls each, arenaunload needs a name
        // while more than one is loaded); a load never takes another kind's state.
        std::vector<size_t> which;
        if(c.kind)which.push_back(arenaIndex(*c.kind));
        else if(c.boss)which.push_back(arenaIndex(*c.boss));
        else if(c.verb==al::Verb::Loaded||c.verb==al::Verb::Unload){for(size_t i=0;i<spawnerState->arenaLoads.size();++i)if(spawnerState->arenaLoads[i].active)which.push_back(i);}
        if(c.verb==al::Verb::Unload&&which.size()>1){note("ARENALOAD arenaunload refused: more than one arena is loaded: arenaunload KIND; nothing written\n");return al::Progress::Refused;}
        if(which.empty())which.push_back(0);
        if(c.verb==al::Verb::Loaded&&which.size()>1){
            al::Progress worst=al::Progress::Complete;
            for(size_t i:which){al::Command one=c;one.kind=mod::arenakinds::Kind(i);one.boss=mod::arenakinds::info(*one.kind).planBoss;const auto p=runArenaLoad(one,gameContext,last);
                if(p==al::Progress::Refused)worst=p;else if(p==al::Progress::Waiting&&worst==al::Progress::Complete)worst=p;}
            return worst;}
        al::State& state=spawnerState->arenaLoads[which[0]];
        if(c.verb==al::Verb::Load&&c.sceneRoute)for(size_t i=0;i<spawnerState->arenaLoads.size();++i)if(i!=which[0]&&spawnerState->arenaLoads[i].active){
            note("ARENALOAD scene route refused: the other boss's arena is loaded (the scene route is one at a time); nothing written\n");return al::Progress::Refused;}
        // farFight: a far fight borrows this load's territory (the unkeyed one: any territory, as before keyed fights).
        bool borrowing=farState.borrowed.active;   // (not `far`: a Windows macro)
        for(const auto& [key,f]:farState.keyed)if(state.territory&&f.territory==state.territory)borrowing=true;
        al::Gate g{config.puppetProbe&&!cargoCommand.empty(),gameContext,
            cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13))),borrowing};
        g.kept=[this](uint64_t territory){for(const auto& k:farState.kept)if(k.territory==territory)return true;return false;};
        g.poolLimit=std::max({al::MaxPool,fightCap.value,spawnerState->bossPoolAsk});   // pool N up to the lab's keyed-fight limit (multiboss cap) or the boss API's ask
        // The research's rule 3: C+0xc0 names the first fight's parameter until every record is gone.
        g.first=[this](uint64_t territory){return mod::multiboss::firstData(mod::multiboss::read(*sampler),mod::multiboss::parameterOf(*sampler,territory));};
        const auto log=[this,last](const std::string& row){note(row.c_str());if(last){auto r=row;while(!r.empty()&&r.back()=='\n')r.pop_back();const auto nl=r.rfind('\n');*last=nl==std::string::npos?r:r.substr(nl+1);}};
        al::Api api=al::native(sampler->base);
        if(c.verb!=al::Verb::Scene&&g.lab&&g.thread){
            // The listing is the spawners' (their prologue checks throw): without it the by-Location route refuses.
            try{const auto listing=mod::spawners::nativeFar(*sampler);api.list=listing.list;api.unlist=listing.unlist;}
            catch(const std::exception& e){note((std::string("ARENALOAD listing adapter unavailable: ")+e.what()+"\n").c_str());}}
        using P=al::Progress;
        if(c.verb==al::Verb::Scene)return al::scene(*sampler,c,g,api,state,log)?P::Complete:P::Refused;
        if(c.verb==al::Verb::Load)return al::load(*sampler,c,g,api,state,log)?P::Complete:P::Refused;
        if(c.verb==al::Verb::Unload)return al::unload(*sampler,g,api,state,log)?P::Complete:P::Refused;
        const auto progress=al::loaded(*sampler,g,api,state,log);
        if(progress==P::Complete&&!state.held){
            state.held=true;const bool stream=state.stream;
            mod::spawners::Command keep;keep.verb=mod::spawners::Verb::CatcherKeep;keep.type=al::catcherType(state.kind);
            mod::spawners::Command hold;hold.verb=mod::spawners::Verb::ArenaKeep;hold.mode=1;
            note(("ARENALOAD holds: asking catcherkeep "+std::to_string(keep.type)+(stream?"":" and arenakeep 1")+" (the SPAWN lines follow; catcherkept reads the result)\n").c_str());
            runSpawner(keep,anchorNow(),gameContext);if(!stream)runSpawner(hold,anchorNow(),gameContext);}
        return progress;
    }
    bool Runtime::runSpawner(const mod::spawners::Command& c,const mod::puppet::Anchor& anchor,bool gameContext,uint64_t retryUntil,bool queue){
        // A titan fight's release (catcherat_end 7|107) or its far fight's drop (catcherfar_drop 0): its entity, read
        // before, is taken out of the world after it (bosstrap.h TitanEntity), so no titan stays for a load to tear down.
        const uint64_t titan=gameContext?titanBefore(c):0;
        spawnerState->spawnWhy.clear();spawnerState->spawnOk=true;runSpawnerLine(c,anchor,gameContext,retryUntil,queue);
        if(spawnerState->spawnOk&&titan)titanLeave(titan);
        return spawnerState->spawnOk;}
    uint64_t Runtime::titanBefore(const mod::spawners::Command& c){
#ifdef MOD_FAKE_NETWORK
        (void)c;return 0;
#else
        namespace sp=mod::spawners;using V=sp::Verb;if(!sampler)return 0;
        uint32_t id=sp::NoActor;
        if(c.verb==V::CatcherAtEnd&&c.mode%sp::NoSphere==sp::EndRelease)
            id=c.id!=sp::NoActor?c.id:spawnMade.fight?spawnMade.fight->id:spawnMade.sent?spawnMade.sent->id:sp::NoActor;
        else if(c.verb==V::CatcherFarDrop&&c.mode==0){
            if(c.keyed){auto it=farState.keyed.find(c.trap);if(it!=farState.keyed.end())id=it->second.id;}
            else if(farState.borrowed.active)id=farState.borrowed.id;}
        if((id&sp::NoActor)==sp::NoActor)return 0;
        try{std::vector<mod::bosstrap::SeenRecord> records;
            for(const auto& f:mod::multiboss::read(*sampler).fights)records.push_back({f.id,f.type,f.active,f.entity});
            return mod::bosstrap::entityToTake(records,id);}
        catch(const std::exception& e){noteLimited("multiboss-take",30000,std::string("BOSS fight list unreadable (no entity to take): ")+e.what());return 0;}
#endif
    }
    void Runtime::spawnRefused(const std::string& why){spawnerState->spawnOk=false;spawnerState->spawnWhy=why;}
    void Runtime::runSpawnerLine(const mod::spawners::Command& c,const mod::puppet::Anchor& anchor,bool gameContext,uint64_t retryUntil,bool queue){
        auto log=[this](const std::string& row){note(row.c_str());};
        mod::spawners::Gate g;g.puppetProbe=config.puppetProbe&&!cargoCommand.empty();g.gameThread=gameContext;g.inWorld=inWorldNow();g.inEvent=inEvent;g.riding=cache.local.vehicle!=0;
        g.loaded=cache.available&&!cache.gated;
        using V=mod::spawners::Verb;
        const bool warriorKeeping=c.verb==V::WarriorKeep||c.verb==V::WarriorKept||c.verb==V::WarriorDrop||c.verb==V::WarriorRestore||c.verb==V::WarriorBody;
        if(c.verb==V::HumanInv||c.verb==V::WarriorAt||c.verb==V::WarriorRelease||warriorKeeping||mod::spawners::higgsCommand(c.verb)){
            const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
            g.loaded=cache.available&&u.flagsKnown&&!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13)));}
        const char* verb=c.verb==V::CatcherAt||c.verb==V::CatcherAtMove?"catcherat":c.verb==V::MuleReinforce?"mulereinforce":nullptr;
        auto news=[&](const std::string& refused){if(verb&&spawnNews.size()<16)spawnNews.push_back({verb,refused,0});};   // for a job's trap (tickJobs)
#ifdef COOP_RELEASE
        if(mod::spawners::labOnly(c.verb)){log("SPAWN refused: a lab command, not in the player build\n");spawnRefused("a lab command, not in the player build");return;}
#endif
        if(mod::spawners::higgsCommand(c.verb)){
            if(auto why=mod::spawners::gate(g,c);!why.empty()){log("SPAWN Higgs refused: "+why+"\n");return;}
            try{
#ifndef COOP_RELEASE
                if(c.verb==V::HiggsInv){auto m=mod::spawners::nativeMules(*sampler);auto missions=mod::spawners::nativeMissions(*sampler);
                    mod::spawners::higgsInventory(*sampler,sampler->base,m,missions,log);return;}
#endif
                mod::spawners::HiggsContext h;h.gate=g;
                const auto context=roomExitContext(gameContext);h.replay=context.replay;h.replayPending=context.replayPending;
                h.settledWorld=mod::roomexit::restoreGate(context).empty();
                if(c.verb==V::HiggsKeep||c.verb==V::HiggsRestore||c.verb==V::HiggsAt){
                    const auto missions=mod::spawners::nativeMissions(*sampler);
                    h.missionKnown=missions.lookup&&missions.lookup(20615)!=0;
                    h.mission20615=missions.busy&&missions.busy(20615);}
                uint64_t manager=0;sampler->read(sampler->base+mod::game::GameActorManager::Slot,&manager,8);
                higgsMade.world(anchor.entity,manager,g.loaded);
                // Kept is read-only and remains available even if a native prologue is damaged.
                auto api=c.verb==V::HiggsKept?mod::spawners::HiggsApi{}:mod::spawners::nativeHiggs(*sampler);
                if(c.verb==V::HiggsAt)api.ground=groundFn();   // Higgs and his ring on the ground under each point
                const size_t ownedBefore=higgsMade.owned.size();
                mod::spawners::higgsRun(*sampler,sampler->base,c,h,higgsMade,api,log);
                // A Higgs made: watched every 10 s for 60 s (whether the game keeps him; live sk1: gone within 45 s).
                if(c.verb==V::HiggsAt&&higgsMade.owned.size()>ownedBefore){higgsWatchUntil=mod::nowMs()+60000;higgsWatchNext=mod::nowMs()+10000;}
            }catch(const std::exception& e){log(std::string("SPAWN Higgs unavailable: ")+e.what()+"\n");}
            return;}
#ifndef COOP_RELEASE   // the lab verbs (spawners_lab.cpp; labOnly refused them above in a release build)
        if(c.verb==V::HumanInv){
            if(auto why=mod::spawners::gate(g,c);!why.empty()){log("SPAWN humaninv refused: "+why+"\n");return;}
            try{auto api=mod::spawners::nativeMules(*sampler);auto missions=mod::spawners::nativeMissions(*sampler);
                mod::spawners::humanInventory(*sampler,sampler->base,api,missions,log,&warriorMade.owned);}
            catch(const std::exception& e){log(std::string("SPAWN humaninv unavailable: ")+e.what()+"\n");}
            return;}
        if(warriorKeeping){   // warriors in the open world (spawners.h): keep in the replay, restore in the settled world
            if(auto why=mod::spawners::gate(g,c);!why.empty()){log("SPAWN warrior keep refused: "+why+"\n");return;}
            if(c.verb==V::WarriorKept){mod::spawners::warriorKeptRead(*sampler,sampler->base,warriorMade,log);return;}
            if(c.verb==V::WarriorRestore){auto context=roomExitContext(gameContext);
                if(auto why=mod::roomexit::restoreGate(context);!why.empty()){log("SPAWN warriorrestore refused: "+why+"\n");return;}}
            try{auto wapi=mod::spawners::nativeWarriors(*sampler);uint64_t manager=0;
                sampler->read(sampler->base+mod::game::GameActorManager::Slot,&manager,8);
                if(warriorMade.world(anchor.entity,manager,g.loaded))log("SPAWN warrior identities reset for this world\n");
                if(c.verb==V::WarriorKeep)mod::spawners::warriorKeep(*sampler,sampler->base,c,warriorMade,wapi,log);
                else if(c.verb==V::WarriorRestore)mod::spawners::warriorRestore(*sampler,sampler->base,warriorMade,wapi,log);
                else if(c.verb==V::WarriorDrop)mod::spawners::warriorDrop(*sampler,sampler->base,warriorMade,wapi,log);
                else{auto api=mod::spawners::nativeMules(*sampler);mod::spawners::warriorBody(*sampler,sampler->base,api,wapi,warriorMade,log);}}
            catch(const std::exception& e){log(std::string("SPAWN warrior keep unavailable: ")+e.what()+"\n");}
            return;}
        if(c.verb==V::MissionCheck){   // read only: also in the private room
            mod::spawners::Gate r=g;r.inWorld=true;r.inEvent=false;r.riding=false;
            if(auto why=mod::spawners::gate(r);!why.empty()){log("SPAWN refused: "+why+"\n");return;}
            try{auto m=mod::spawners::nativeMissions(*sampler);mod::spawners::missionCheck(*sampler,sampler->base,c,m,log);}
            catch(const std::exception& e){log(std::string("SPAWN unavailable: ")+e.what()+"\n");}
            return;}
#endif
        if(c.verb==V::ArenaRestore){
            auto context=roomExitContext(gameContext);
            if(auto why=mod::roomexit::restoreGate(context);!why.empty()){log("SPAWN arenarestore refused: "+why+"\n");return;}
            try{auto farApi=mod::spawners::nativeFar(*sampler);mod::spawners::arenaRestore(*sampler,sampler->base,farState,farApi,log);}
            catch(const std::exception& e){log(std::string("SPAWN unavailable: ")+e.what()+"\n");}
            return;}
        if(c.verb==V::ArenaDrop||c.verb==V::CatcherFarDrop){   // also in the private room (ak1: the test is there)
            mod::spawners::Gate r=g;r.inWorld=true;r.inEvent=false;r.riding=false;
            if(auto why=mod::spawners::gate(r);!why.empty()){log("SPAWN refused: "+why+"\n");spawnRefused(why);return;}
            try{auto farApi=mod::spawners::nativeFar(*sampler);
                if(c.verb==V::ArenaDrop)mod::spawners::arenaDrop(*sampler,sampler->base,farState,farApi,log);
                else if(!mod::spawners::catcherFarDrop(*sampler,sampler->base,c,farApi,farState,log))spawnRefused("catcherfar_drop refused (a catcher fight still runs, or arenarestore holds a listing)");}
            catch(const std::exception& e){log(std::string("SPAWN unavailable: ")+e.what()+"\n");spawnRefused(std::string("unavailable: ")+e.what());}
            return;}
        if(c.verb==V::CatcherKept){   // read only: also in the private room or a load
            mod::spawners::Gate r=g;r.inWorld=true;r.inEvent=false;r.riding=false;
            if(auto why=mod::spawners::gate(r);!why.empty()){log("SPAWN refused: "+why+"\n");return;}
            mod::spawners::catcherKept(*sampler,sampler->base,farState,log);return;}
        if(auto why=mod::spawners::gate(g,c);!why.empty()){
            // A trap's cleanup is never lost: again on a later tick (after a load it finds nothing of the old world's).
            spawnRefused(why);
            if(queue&&mod::spawners::cleanup(c)&&gameContext&&g.puppetProbe&&spawnerState->spawnRetry.size()<16){
                if(!retryUntil)log("SPAWN cleanup line waits: "+why+"\n");
                spawnerState->spawnRetry.push_back({c,retryUntil?retryUntil:mod::nowMs()+SpawnRetryMs});return;}
            log("SPAWN refused: "+why+"\n");news(why);return;}
        std::optional<mod::spawners::Vec3> porter;if(anchor.pose.available)porter=mod::puppet::transform(anchor.pose).position;
        try{
            if((c.verb==V::CatcherAt||c.verb==V::CatcherFar)&&c.keyed&&!keyFree(c.trap)){
                const std::string why="key "+std::to_string(c.trap)+" has a fight running (catcherat_end 2|7 ID first)";
                log("SPAWN refused: "+why+"\n");news(why);spawnRefused(why);}
            else if(c.verb==V::CatcherAt||c.verb==V::CatcherAtMove){
                auto api=mod::spawners::nativeCatcher(*sampler);auto r=mod::spawners::catcherAt(*sampler,sampler->base,c,api,log);
                news(r.refused);
                if(r.refused.empty()&&c.keyed)spawnMade.fights[c.trap]={r,c.at};
                else if(r.refused.empty()){spawnMade.fight=r;spawnMade.point=c.at;}}
#ifndef MOD_MUTANT_VISIT_END_REFUSED
            // The fight this game shows for a visit (fights.h) was started by the fights, not by catcherat: a convoy trap's
            // cleanup ends that copy (sent back, no cleared area left). Without this the line was refused ("no catcher
            // fight made here") and the copy outlived the visit (game_offsets.md, "A catcher fight left running when its
            // area unloads").
            else if(c.verb==V::CatcherAtEnd&&!spawnMade.fight&&(c.mode%mod::spawners::NoSphere==1||c.mode%mod::spawners::NoSphere==4)&&fights&&fights->shown()){
                if(!fights->endCopy("catcherat_end"))log("SPAWN catcherat_end: the fight shown here for a visit is over or was sent back already\n");}
#endif
            else if(c.verb==V::CatcherAtEnd&&c.id!=mod::spawners::NoActor&&!(spawnMade.fight&&(spawnMade.fight->id&mod::spawners::NoActor)==c.id)
                    &&!(spawnMade.sent&&(spawnMade.sent->id&mod::spawners::NoActor)==c.id)){
                // One fight by its id among the keyed fights made here (catcherat_end 2|7|102|107 ID).
                auto api=mod::spawners::nativeCatcher(*sampler);
                auto before=mod::spawners::clearedSpheres(*sampler,sampler->base);
                const auto* k=spawnMade.byId(c.id);
                const bool sent=mod::spawners::catcherEnd(*sampler,sampler->base,c,api,k?&k->fight:nullptr,k?&k->point:nullptr,log);
                if(!sent)spawnRefused("catcherat_end did not end fight "+std::to_string(c.id)+" (the mod log says why)");
                else{if(c.mode%mod::spawners::NoSphere==mod::spawners::EndRelease)spawnMade.forget(c.id);
                    if(c.mode>=mod::spawners::NoSphere)spawnMade.keep.arm(std::move(before),spawnLook(),mod::nowMs());}}
            else if(c.verb==V::CatcherAtEnd){
                auto api=mod::spawners::nativeCatcher(*sampler);
                auto before=mod::spawners::clearedSpheres(*sampler,sampler->base);
                // A release (7 / 107) may follow a command 1 or 4 the boss did not answer: that fight is remembered as sent.
                const bool release=c.mode%mod::spawners::NoSphere==mod::spawners::EndRelease;
                const auto* last=spawnMade.fight?&*spawnMade.fight:release&&spawnMade.sent?&*spawnMade.sent:nullptr;
                if(c.id!=mod::spawners::NoActor&&release&&spawnMade.sent&&(spawnMade.sent->id&mod::spawners::NoActor)==c.id)last=&*spawnMade.sent;
                const bool sent=mod::spawners::catcherEnd(*sampler,sampler->base,c,api,last,spawnMade.point?&*spawnMade.point:nullptr,log);
                if(!sent)spawnRefused("catcherat_end did not end the fight (the mod log says why)");
                if(sent){   // ended: a second command finds no fight of ours
                    if(release)spawnMade.sent.reset();else if(spawnMade.fight)spawnMade.sent=spawnMade.fight;
                    spawnMade.fight.reset();spawnMade.point.reset();
                    if(c.mode>=mod::spawners::NoSphere)spawnMade.keep.arm(std::move(before),spawnLook(),mod::nowMs());}}
            else if(c.verb==V::CatcherKeepNear){auto farApi=mod::spawners::nativeFar(*sampler);mod::spawners::catcherKeepNear(*sampler,sampler->base,c,porter,farState,farApi,log);}
            else if(c.verb==V::ArenaRestore){auto farApi=mod::spawners::nativeFar(*sampler);mod::spawners::arenaRestore(*sampler,sampler->base,farState,farApi,log);}
            else if(c.verb==V::ArenaKeep){auto farApi=mod::spawners::nativeFar(*sampler);mod::spawners::arenaKeep(*sampler,sampler->base,c,farState,farApi,log);}
            else if(c.verb==V::ArenaDrop){auto farApi=mod::spawners::nativeFar(*sampler);mod::spawners::arenaDrop(*sampler,sampler->base,farState,farApi,log);}
            else if(c.verb==V::CatcherKeep){auto farApi=mod::spawners::nativeFar(*sampler);mod::spawners::catcherKeep(*sampler,sampler->base,c,porter,farState,farApi,log);}
            else if(c.verb==V::GhostKeep){
                // The ghost's fight crashed live on an emitter sampling an empty path (sk3): the guard first.
                if(auto no=mod::spawners::installEmptyPathGuard(*sampler);!no.empty()){log("SPAWN ghostkeep refused: the emitter path guard: "+no+"\n");spawnRefused("ghostkeep refused: "+no);}
                else{log("SPAWN emitter path guard in place (0x32d51a3)\n");auto farApi=mod::spawners::nativeFar(*sampler);
                    if(!mod::spawners::ghostKeep(*sampler,sampler->base,farState,farApi,log))spawnRefused("ghostkeep refused (the mod log says why)");}}
            else if(c.verb==V::CatcherFar){
                auto api=mod::spawners::nativeCatcher(*sampler);auto farApi=mod::spawners::nativeFar(*sampler);farApi.porter=porter;
                auto r=mod::spawners::catcherFar(*sampler,sampler->base,c,api,farApi,farState,log);
                if(r.refused.empty()&&c.keyed)spawnMade.fights[c.trap]={r,c.at};
                else if(r.refused.empty()){spawnMade.fight=r;spawnMade.point=c.at;}else spawnRefused(r.refused);}
#ifndef COOP_RELEASE
            else if(c.verb==V::MissionStart){auto m=mod::spawners::nativeMissions(*sampler);mod::spawners::missionStart(*sampler,sampler->base,c,m,log);}
            else if(c.verb==V::SceneFact){auto facts=mod::spawners::nativeFacts(*sampler);mod::spawners::sceneFact(*sampler,sampler->base,c,facts,log);}
#endif
            else if(c.verb==V::CatcherFarDrop){auto farApi=mod::spawners::nativeFar(*sampler);if(!mod::spawners::catcherFarDrop(*sampler,sampler->base,c,farApi,farState,log))spawnRefused("catcherfar_drop refused");}
            else if(c.verb==V::WarriorAt||c.verb==V::WarriorRelease){
                auto api=mod::spawners::nativeMules(*sampler);uint64_t manager=0;
                sampler->read(sampler->base+mod::game::GameActorManager::Slot,&manager,8);
                if(warriorMade.world(anchor.entity,manager,g.loaded))log("SPAWN warrior identities reset for this world\n");
                if(c.verb==V::WarriorAt)mod::spawners::warriorAt(*sampler,sampler->base,c,api,warriorMade,log);
                else mod::spawners::warriorRelease(*sampler,sampler->base,api,warriorMade,log);}
            else if(c.verb==V::MuleReinforce){
                auto api=mod::spawners::nativeMules(*sampler);
                auto made=mod::spawners::muleReinforce(*sampler,sampler->base,c,api,porter,log);
                news(made.empty()?std::string("no MULEs made (the mod log says why)"):std::string());
                spawnMade.addMules(c.trap,made);}
            else{auto api=mod::spawners::nativeMules(*sampler);   // this key's MULEs only (a job trap's, or the lab's own)
                auto ids=spawnMade.takeMules(c.trap);spawnMade.addMules(c.trap,mod::spawners::muleRelease(*sampler,sampler->base,c,api,ids,log));}
        }catch(const std::exception& e){log(std::string("SPAWN unavailable: ")+e.what()+"\n");news(std::string("unavailable: ")+e.what());spawnRefused(std::string("unavailable: ")+e.what());}
    }
    uint8_t* Runtime::newParamPool(size_t n){   // committed read-write mod memory (the game reads it through the component)
        return mod::codepatch::dataPages(n);
    }
    void Runtime::keepTerritory(uint64_t T,mod::bossapi::Kind k,bool led){
#ifndef MOD_FAKE_NETWORK
        if(!T||!sampler||spawnerState->keptRadius.count(T))return;
        float r=0;if(!sampler->readStrict(T+mod::arenaload::TerritoryRadius,&r,4)||!std::isfinite(r)||r<=0)return;
        const float want=float(mod::bossapi::heldTerritory(r,led));if(want<=r)return;
        spawnerState->keptRadius[T]={r,k};*reinterpret_cast<float*>(T+mod::arenaload::TerritoryRadius)=want;
        note(("BOSSAPI "+std::string(mod::bossapi::name(k))+" territory radius "+std::to_string(int(r))+" -> "+std::to_string(int(want))+" m while "+(led?"led":"held")+" (its fight ends when the porter leaves it)\n").c_str());
#else
        (void)T;(void)k;(void)led;
#endif
    }
    void Runtime::giveTerritories(mod::bossapi::Kind k){
        for(auto it=spawnerState->keptRadius.begin();it!=spawnerState->keptRadius.end();){
            if(it->second.second!=k){++it;continue;}
#ifndef MOD_FAKE_NETWORK
            float now=0;if(sampler&&sampler->readStrict(it->first+mod::arenaload::TerritoryRadius,&now,4)&&(now==float(mod::bossapi::heldTerritory(it->second.first))||now==float(mod::bossapi::heldTerritory(it->second.first,true))))
                *reinterpret_cast<float*>(it->first+mod::arenaload::TerritoryRadius)=it->second.first;
#endif
            it=spawnerState->keptRadius.erase(it);}}
    void Runtime::tickPendingDrops(uint64_t now){
        if(spawnerState->pendingDrops.empty()||now<spawnerState->pendingDropsNext)return;spawnerState->pendingDropsNext=now+250;
        for(auto it=spawnerState->pendingDrops.begin();it!=spawnerState->pendingDrops.end();){
            if(!farState.keyed.count(it->first)){it=spawnerState->pendingDrops.erase(it);continue;}
            mod::spawners::Command d;d.verb=mod::spawners::Verb::CatcherFarDrop;d.mode=0;d.keyed=true;d.trap=it->first;
            if(runSpawner(d,anchorNow(),true,0,false)){note(("BOSSAPI "+mod::bosstrap::hexText(it->first)+" territory given back "+std::to_string(now-it->second)+" ms after the despawn\n").c_str());it=spawnerState->pendingDrops.erase(it);}
            else ++it;}}
    bool Runtime::ghostCopyKept(){for(const auto& k:farState.kept)if(k.copy&&mod::spawners::intact(*sampler,sampler->base,k).empty())return true;return false;}
    bool Runtime::ghostSourceKept(){for(const auto& k:farState.kept)if(!k.copy&&(k.type==0||k.type==1)&&mod::spawners::intact(*sampler,sampler->base,k).empty())return true;return false;}
    void Runtime::runBossLine(const mod::bossapi::Command& c){
        namespace ba=mod::bossapi;
        if(!(config.puppetProbe&&!cargoCommand.empty())){note("BOSSAPI refused: needs puppet_probe (the lab's command files)\n");return;}
        std::string why;
        if(c.verb==ba::Verb::Census){note(bossFront.census().c_str());return;}
        if(c.verb==ba::Verb::Release){
            if(c.all){note(("BOSSAPI "+std::to_string(bossFront.releaseAll())+" boss(es) to release\n").c_str());return;}
            note(bossFront.release(*c.key,why)?"BOSSAPI release asked\n":("BOSSAPI release refused: "+why+"\n").c_str());return;}
        const auto keys=bossFront.place(c.placement,why);
        if(keys.empty()){note(("BOSSAPI bossplace refused: "+why+"\n").c_str());return;}
        ++achPlaced;   // achievements.h: a boss placed by a lab command
        std::ostringstream o;o<<"BOSSAPI queued "<<keys.size()<<" "<<ba::name(c.placement.kind)<<"(s), "<<ba::name(c.placement.behaviour)<<", keys";
        for(auto k:keys)o<<" 0x"<<std::hex<<k<<std::dec;
        o<<"; `bosses` reads their progress, `bossrelease KEY|all` gives them back\n";note(o.str().c_str());}
    void Runtime::tickBosses(uint64_t now){
#ifdef MOD_FAKE_NETWORK
        (void)now;
#else
        tickGhostTraces(now);tickQuadTraces(now);tickPlacedSpheres(now);tickPendingDrops(now);
        if(!sampler||!bosses.busy())return;
        namespace ba=mod::bossapi;namespace sp=mod::spawners;namespace al=mod::arenaload;using R=ba::Result;
        const auto l=spawnLook();ba::Look look{l.loaded&&l.inWorld,l.porter,l.manager};
        {const auto going=worldGoing();look.gameOver=going.first;look.loading=going.second;}
        {const auto a=anchorNow();if(a.entity&&a.pose.available){look.porterKnown=true;look.porterAt={a.pose.position[0],a.pose.position[1],a.pose.position[2]};}}
        auto log=[this](const std::string& row){note(row.c_str());};
        auto idOf=[this](uint32_t key){auto it=spawnMade.fights.find(key);return it==spawnMade.fights.end()?sp::NoActor:it->second.fight.id&sp::NoActor;};
        auto record=[this,idOf](uint32_t key)->std::optional<mod::multiboss::Fight>{const uint32_t id=idOf(key);if(id==sp::NoActor)return std::nullopt;
            for(const auto& f:mod::multiboss::read(*sampler).fights)if(f.active&&f.id==id)return f;
            return std::nullopt;};
        // The arena kind of each boss (arenakinds.h): titan and whale, the octopus and the quad by their arena files; the
        // ghost's source is the octopus's arena (its territory template is copied: spawners.h ghostKeep).
        auto arena=[](ba::Kind k){using AK=mod::arenakinds::Kind;static const AK a[]={AK::Titan,AK::Whale,AK::Octopus,AK::Quad,AK::Octopus};return a[size_t(k)];};
        auto command=[arena](ba::Kind k,al::Verb v){al::Command c;c.verb=v;c.kind=arena(k);const auto& i=mod::arenakinds::info(*c.kind);c.boss=i.planBoss;c.uuid=i.sceneUuid;return c;};
        ba::Exec x;x.log=log;
        x.load=[this,command,arena](ba::Kind k,uint32_t pool,std::string& why){
            if(k==ba::Kind::Ghost){
                if(pool>1){why="the ghost's unit is the area file's own, with a pool of 1";return R::Refused;}
                if(ghostSourceKept()){spawnerState->ghostArena=false;return R::Ok;}   // an octopus or quad territory kept already: copied from it
                // The octopus's own load (or the lab's) of the same arena: shared, its territory copied once it is kept (live bd1).
                if(spawnerState->arenaLoads[arenaIndex(arena(k))].active){spawnerState->ghostArena=false;return R::Ok;}
                // The octopus arena with the octopus's own pool, so an octopus asked later shares this load (live bd1).
                al::Command c=command(k,al::Verb::Load);c.templateRoute=true;c.pool=mod::bossapi::PoolHeadroom;spawnerState->bossPoolAsk=c.pool;
                const auto p=runArenaLoad(c,true,&why);spawnerState->bossPoolAsk=0;
                if(p!=al::Progress::Complete)return R::Refused;spawnerState->ghostArena=true;return R::Ok;}
            // The octopus arena loaded for the ghost already (live bd1: the octopus waited behind it for ever): the octopus
            // takes that load over (the ghost keeps its copy), so either order works.
            if(k==ba::Kind::Octopus&&spawnerState->ghostArena&&spawnerState->arenaLoads[arenaIndex(arena(k))].active){spawnerState->ghostArena=false;note("BOSSAPI octopus: the arena the ghost loaded is shared\n");return R::Ok;}
            al::Command c=command(k,al::Verb::Load);c.templateRoute=true;
            c.pool=pool>1?pool:0;spawnerState->bossPoolAsk=pool;const auto p=runArenaLoad(c,true,&why);spawnerState->bossPoolAsk=0;return p==al::Progress::Complete?R::Ok:R::Refused;};
        x.loaded=[this,command](ba::Kind k,std::string& why){
            if(k==ba::Kind::Ghost&&!spawnerState->ghostArena&&ghostSourceKept()){   // the source is kept: the copy is all that is left
                if(!ghostCopyKept()){sp::Command g;g.verb=sp::Verb::GhostKeep;runSpawner(g,anchorNow(),true,0,false);}
                if(ghostCopyKept())return R::Ok;why="ghostkeep refused (the mod log says why)";return R::Refused;}
            const auto p=runArenaLoad(command(k,al::Verb::Loaded),true,&why);
            if(p==al::Progress::Refused)return R::Refused;if(p==al::Progress::Waiting)return R::Waiting;
            if(k==ba::Kind::Ghost){
                if(!arenaKept(0)){sp::Command keep;keep.verb=sp::Verb::CatcherKeep;keep.type=0;runSpawner(keep,anchorNow(),true,0,false);}
                if(!arenaKept(0)){why="the octopus territory is not kept yet";return R::Waiting;}
                if(!ghostCopyKept()){sp::Command g;g.verb=sp::Verb::GhostKeep;runSpawner(g,anchorNow(),true,0,false);}
                if(ghostCopyKept())return R::Ok;why="ghostkeep refused (the mod log says why)";return R::Refused;}
            const uint8_t type=ba::catcherType(k);if(arenaKept(type))return R::Ok;
            sp::Command keep;keep.verb=sp::Verb::CatcherKeep;keep.type=type;runSpawner(keep,anchorNow(),true,0,false);
            if(arenaKept(type))return R::Ok;why="the arena's territory is not kept yet";return R::Waiting;};
        x.unload=[this,arena,command](ba::Kind k,std::string& why){
            giveTerritories(k);
            // A fight whose world is gone (he died while it ran) still holds its territory; it is given back first. Until 2026-12-24 the give-back waited for ever, with two lines of log a second.
            {std::vector<uint32_t> old;for(auto& [key,f]:farState.keyed)if(f.id==mod::game::GameActor::NoActor)old.push_back(key);
             for(auto key:old){sp::Command c;c.verb=sp::Verb::CatcherFarDrop;c.mode=0;c.keyed=true;c.trap=key;runSpawner(c,anchorNow(),true,0,false);}}
            sp::Gate g;g.puppetProbe=config.puppetProbe&&!cargoCommand.empty();g.gameThread=true;g.inWorld=true;g.loaded=cache.available&&!cache.gated;
            if(auto no=sp::gate(g);!no.empty()){why=no;return R::Refused;}
            auto farApi=sp::nativeFar(*sampler);size_t held=0;sp::giveBack(*sampler,sampler->base,farState,farApi,ba::catcherType(k),[this](const std::string& row){note(row.c_str());},&held);
            if(held){why=std::to_string(held)+" kept territory(ies) stay held";return R::Refused;}
            if(k==ba::Kind::Ghost){   // the copy freed above; the octopus arena only when it was loaded for the ghost
                if(!spawnerState->ghostArena)return R::Ok;
                sp::giveBack(*sampler,sampler->base,farState,farApi,0,[this](const std::string& row){note(row.c_str());},&held);
                if(held){why=std::to_string(held)+" octopus territory(ies) stay held";return R::Refused;}}
            if(!spawnerState->arenaLoads[arenaIndex(arena(k))].active){if(k==ba::Kind::Ghost)spawnerState->ghostArena=false;return R::Ok;}
            const bool done=runArenaLoad(command(k,al::Verb::Unload),true,&why)==al::Progress::Complete;
            if(done&&k==ba::Kind::Ghost)spawnerState->ghostArena=false;
            return done?R::Ok:R::Refused;};
        x.spawn=[this](uint32_t key,ba::Kind k,const ba::Vec3& at,ba::Behaviour b,std::string& why){
            // The ghost's territory has no scene record: catcherfar's stand-in (S 1) is set there for its fight.
            sp::Command c;c.verb=sp::Verb::CatcherFar;c.at=at;c.hasAt=true;c.type=ba::catcherType(k);c.mode=k==ba::Kind::Ghost?1:0;c.keyed=true;c.trap=key;c.fights=uint8_t(mod::multiboss::MaxFights);
            {const auto g=groundUnder(at[0],at[1],at[2]);if(g.found)c.at[2]=g.z;}   // each boss of a group on the ground under its own point
            c.at=spotNudged(c.at,std::string("boss ")+ba::name(k));   // not in a rock or under the ground (spotcheck.h)
            // A held whale roams its route like any whale; its own OverridePosition holds it (x.anchor below).
            c.path=b==ba::Behaviour::Hold&&k==ba::Kind::Titan?sp::PathMode::Hold:b==ba::Behaviour::Toward?sp::PathMode::Toward:sp::PathMode::Move;
            // A titan's drawn route or following the porter: its own path (spawners.h path=route|follow).
            if(const auto it=bosses.bosses().find(key);it!=bosses.bosses().end()&&k==ba::Kind::Titan){
                if(it->second.follow)c.path=sp::PathMode::Follow;
                else if(!it->second.route.empty()){c.path=sp::PathMode::Route;c.routeMode=it->second.routeMode;for(const auto& q:it->second.route)c.route.push_back({q[0],q[1],q[2]});}}
            if(runSpawner(c,anchorNow(),true,0,false))return R::Ok;why=spawnerState->spawnWhy;return R::Refused;};
        x.entity=[record](uint32_t key)->uint64_t{const auto f=record(key);return f?f->entity:0;};
        x.fighting=[record](uint32_t key){return record(key).has_value();};
        // An instant despawn (owner direction 2026-11-25): the catcher actor released by id (its record ends by the game's
        // own cleanup), its body out of the world at once (a titan through titanLeave's checks, any other kind through
        // bodyLeave), then the territory's drop; a drop the catcher manager still blocks (C+0xc0 names the first fight's
        // data until it removed every record; live gz1: 1 s and more) is left to tickPendingDrops, the boss is gone.
        x.end=[this,idOf,record](uint32_t key,std::string& why){
            const uint32_t id=idOf(key);bool running=false;
            const auto f=record(key);const uint64_t body=f?f->entity:0;const unsigned type=f?f->type:255;
            if(id!=sp::NoActor)for(uint32_t r:sp::readFight(*sampler,sampler->base).ids)running=running||(r&sp::NoActor)==id;
            if(running){sp::Command c;c.verb=sp::Verb::CatcherAtEnd;c.mode=sp::NoSphere+sp::EndRelease;c.id=id;
                if(!runSpawner(c,anchorNow(),true,0,false)){why=spawnerState->spawnWhy;return R::Refused;}
                if(body&&type!=3)bodyLeave(body);}
            else if(id!=sp::NoActor)spawnMade.forget(id);
            if(farState.keyed.count(key)){sp::Command d;d.verb=sp::Verb::CatcherFarDrop;d.mode=0;d.keyed=true;d.trap=key;
                if(!runSpawner(d,anchorNow(),true,0,false)){
                    if(!spawnerState->pendingDrops.count(key))note(("BOSSAPI "+mod::bosstrap::hexText(key)+" its territory is given back once the catcher manager lets go ("+spawnerState->spawnWhy+"); the boss is gone\n").c_str());
                    spawnerState->pendingDrops.emplace(key,mod::nowMs());}}
            return R::Ok;};
        x.whaleFix=[this,record](uint32_t key)->std::string{const auto f=record(key);if(!f||!f->entity)return "no entity";
            return ba::whaleFix(*sampler,f->entity,mod::multiboss::parameterOf(*sampler,f->territory),[](uint64_t at,uint64_t value){*reinterpret_cast<uint64_t*>(at)=value;});};
        // A held whale: the game's own MsgDsNotify OverridePosition sent to its entity on the game thread (bossapi.h).
        x.anchor=[this,record](uint32_t key,const ba::Vec3& at,bool on,std::string& why)->R{const auto f=record(key);if(!f||!f->entity){why="no entity";return R::Refused;}
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
            // The octopus, the quad and the ghost: every writer of their body's and catcher actor's place clamped to their
            // radius (moverclamp.h), put at the point once, put back each tick; their territory kept around the porter.
            {const auto it=bosses.bosses().find(key);
             if(on&&it!=bosses.bosses().end())keepTerritory(f->territory,it->second.kind);
             if(it!=bosses.bosses().end()&&ba::clampHeld(it->second.kind)){
                if(!on){mod::moverclamp::release(f->entity);if(const uint64_t a=ba::catcherActor(*sampler,f->id,ba::catcherType(it->second.kind)))mod::moverclamp::release(a);return R::Ok;}
                if(!mod::moverclamp::installed()){try{mod::moverclamp::install(*sampler);note("MOVERCLAMP held catchers kept within their hold radius (10 m by default) of their points (the mover's commit, the entity transform setter, the catcher actor's setter)\n");}
                    catch(const std::exception& e){why=std::string("the mover clamp is not installed: ")+e.what();return R::Refused;}}
                const double radius=it->second.radius;
                // Its catcher actor drives its body (live sc3, QUADTRACE: entity = actor+0x28 at every move): the actor is
                // held as well (the actor setter's clamp) and both are put at the point once.
                // Held through the catcher actor class's setter slot only (live sc4): an actor of another class is not held.
                uint64_t actor=ba::catcherActor(*sampler,f->id,ba::catcherType(it->second.kind));
                if(actor&&!mod::moverclamp::catcherActor(*sampler,actor)){note(("BOSSAPI "+std::string(ba::name(it->second.kind))+" actor 0x"+[a=actor]{std::ostringstream h;h<<std::hex<<a;return h.str();}()+" is not of the catcher actor class: not held, not placed\n").c_str());actor=0;}
                if(!mod::moverclamp::hold(f->entity,at[0],at[1],radius)||(actor&&!mod::moverclamp::hold(actor,at[0],at[1],radius))){why="the held table is full";return R::Refused;}
                const mod::ImageBase B=sampler->base;
                const auto placed=ba::placeAt(*sampler,f->entity,at,[B](uint64_t e,const ba::Transform* t){reinterpret_cast<void(*)(uint64_t,const ba::Transform*)>(B+ba::SetTransform)(e,t);});
                if(actor){ba::Transform t{};if(sampler->readStrict(actor+mod::moverclamp::ActorPlace,t.position,24)&&sampler->readStrict(actor+mod::moverclamp::ActorBasis,t.basis,36)){
                    for(int i=0;i<3;++i)t.position[i]=at[size_t(i)];mod::moverclamp::setActor(actor,reinterpret_cast<const uint8_t*>(&t));}}
                note(("BOSSAPI "+std::string(ba::name(it->second.kind))+(placed.empty()?" placed at its point":" not placed: "+placed)+(actor?", its actor too":", no actor found")
                      +", held within "+std::to_string(int(radius))+" m; the clamps have moved "+std::to_string(mod::moverclamp::clamped())+" position(s) so far\n").c_str());
                return R::Ok;}}
            const mod::ImageBase B=sampler->base;
            why=ba::whaleAnchor(*sampler,f->entity,at,on,[B](uint64_t e,ba::NotifyMessage* m){reinterpret_cast<void(*)(uint64_t,ba::NotifyMessage*,int)>(B+ba::SendNotify)(e,m,0);});
            // The mover clamp (whaleclamp.h): the override alone did not hold a whale that attacks (live wh4).
            {std::string w;const uint64_t W=ba::whaleComponent(*sampler,f->entity,w);
             const auto bit=bosses.bosses().find(key);const double radius=bit!=bosses.bosses().end()?bit->second.radius:mod::whaleclamp::DefaultRadius;
             if(W&&on&&why.empty()){if(!mod::whaleclamp::installed()){try{mod::whaleclamp::install(*sampler);note("WHALECLAMP held whales' mover positions kept within their hold radius of their points\n");}
                     catch(const std::exception& e){note((std::string("WHALECLAMP not installed: ")+e.what()+"\n").c_str());}}
                 mod::whaleclamp::hold(W,at[0],at[1],at[2],radius);
                 // Its entity's other writers as well (the entity setter, the mover's commit, the component-owner setter):
                 // live sc6 saw held whales leave their points in their attack with the mover clamp alone.
                 if(!mod::moverclamp::installed()){try{mod::moverclamp::install(*sampler);}catch(const std::exception& e){note((std::string("MOVERCLAMP not installed: ")+e.what()+"\n").c_str());}}
                 if(mod::moverclamp::installed())mod::moverclamp::hold(f->entity,at[0],at[1],radius);}
             else if(W&&!on){mod::whaleclamp::release(W);mod::moverclamp::release(f->entity);}}
            return why.empty()?R::Ok:R::Refused;
#else
            (void)at;(void)on;why="needs the game";return R::Refused;
#endif
        };
        x.anchored=[this,record](uint32_t key){const auto f=record(key);if(!f||!f->entity)return -1;
            const auto it=bosses.bosses().find(key);
            if(it!=bosses.bosses().end()&&ba::clampHeld(it->second.kind))return mod::moverclamp::holding(f->entity)?1:0;
            return ba::whaleAnchored(*sampler,f->entity);};
        try{bossFront.step(look,x,now);}catch(const std::exception& e){note((std::string("BOSSAPI step unavailable: ")+e.what()+"\n").c_str());}
        tickBossOptions(now);
        // A held octopus or quad whose body is beyond its hold radius is put back on its circle (live sc5: the clamped actor
        // stayed on the 10 m circle while the quad's body walked 29 m; the body's own writer is not found).
        for(const auto& [key,b]:bosses.bosses()){
            if(b.state!=ba::State::Fighting||!b.anchored||!b.entity||!ba::clampHeld(b.kind))continue;
            ba::Vec3 body{};if(!sampler->readStrict(b.entity+ba::EntityPosition,body.data(),24))continue;
            const auto to=ba::putBack(b.at,body,b.radius);if(!to)continue;
            const mod::ImageBase B=sampler->base;
            if(ba::placeAt(*sampler,b.entity,*to,[B](uint64_t e,const ba::Transform* t){reinterpret_cast<void(*)(uint64_t,const ba::Transform*)>(B+ba::SetTransform)(e,t);}).empty())++spawnerState->putBacks;}
        if(spawnerState->putBacks!=spawnerState->putBacksSaid&&now>=spawnerState->putBackLogAt){spawnerState->putBackLogAt=now+10000;spawnerState->putBacksSaid=spawnerState->putBacks;
            note(("BOSSAPI held bodies put back on their circle "+std::to_string(spawnerState->putBacks)+" time(s) so far\n").c_str());}
        // No held whale left (released, another world): the clamp table is emptied (its components name nothing now).
        {bool any=false;for(const auto& [k,b]:bosses.bosses())any=any||(b.anchored&&(b.state==ba::State::Fighting||b.state==ba::State::Releasing));
         if(!any&&mod::whaleclamp::held())mod::whaleclamp::releaseAll();
         if(!any&&mod::moverclamp::held())mod::moverclamp::releaseAll();}
#endif
    }
    void Runtime::tickHandsWatch(uint64_t now){
        // The A5 observer's temporary crowd hold belongs to one world (this observer never arms it): clear it when the
        // porter/world entity changes so a future caller can never restore a target across a world change.
        if(sampler){const uint64_t world=anchorNow().entity;
            if(world!=hunterHoldWorld){hunterHold.reset();hunterHoldWorld=world;}}
#ifndef MOD_FAKE_NETWORK
        if(!handsWatchOn||!sampler||now<handsWatchNext||handsWatchLog>=HandsWatchMax)return;
        handsWatchNext=now+500;namespace bt=mod::btareas;
        uint64_t H=0,G=0;sampler->read(sampler->base+bt::HunterManagerSlot,&H,8);sampler->read(sampler->base+bt::GazerManagerSlot,&G,8);
        auto line=[&](const std::string& t){++handsWatchLog;note(("HANDSWATCH "+t+"\n").c_str());};
        // The state: the BT area's rain and areas, the gazers, the porter's catch, the crowd held and attached.
        uint8_t timefall=0;int32_t active=0,live=0;uint64_t held=0,attached=0;
        if(G){sampler->read(G+bt::GazerTimefall,&timefall,1);sampler->read(G+bt::GazerActiveAreas,&active,4);sampler->read(G+bt::GazerLiveIds,&live,4);}
        if(H){sampler->read(H+bt::HuntersHeld,&held,8);sampler->read(H+0x140,&attached,8);}
        std::ostringstream st;st<<"timefall "<<unsigned(timefall)<<", active BT areas "<<active<<", live gazers "<<live<<", porter "
            <<(vitalsSeen.known?(vitalsSeen.caught?"caught":vitalsSeen.dead?"dead":"free"):"unknown")<<", crowd held "<<mod::bosstrap::hexText(held)<<" attached "<<mod::bosstrap::hexText(attached);
        if(st.str()!=handsWatchState){handsWatchState=st.str();line("state: "+handsWatchState);}
        if(H){std::vector<uint8_t> b(0x170);if(sampler->read(H,b.data(),b.size())){const auto d=handsWatchH.step(b,32);if(!d.empty())line("hunter manager "+mod::bosstrap::hexText(H)+": "+d);}}
        // The attached crowd (H+0x140 is its entity's weak link, entity + 0x20).
        if(attached>0x20){std::vector<uint8_t> b(0x200);if(sampler->read(attached-0x20,b.data(),b.size())){const auto d=handsWatchCrowd.step(b,32);
            if(!d.empty())line("attached crowd "+mod::bosstrap::hexText(attached-0x20)+": "+d);}}
        // The nearest live gazer to the porter (the gazer unit's actors, their place +0x28): its first 0x200 bytes, for
        // the fields its detection moves (live hw1/hw2: the porter standing still was never found).
        if(cache.available){namespace sp=mod::spawners;const double px=cache.local.position[0],py=cache.local.position[2];
            uint64_t best=0;double bestD=1e30;
            for(const auto& u:sp::readUnits(*sampler,sampler->base)){if(u.vtable!=bt::GazerUnitVtable)continue;uint64_t actors=0;
                if(!sampler->read(u.address+sp::UnitActors,&actors,8)||!actors)continue;
                for(uint32_t i=0;i<u.pool&&i<512;++i){uint64_t a=0;uint8_t liveByte=0;double at[3]{};uint32_t state=0;
                    if(!sampler->read(actors+8*uint64_t(i),&a,8)||!a||!sampler->read(a+sp::ActorLive,&liveByte,1)||!liveByte||!sampler->read(a+sp::ActorPosition,at,24))continue;
                    sampler->read(a+0x24,&state,4);
                    // A hunting gazer (live hw3: the one that found the porter had state +0x24 = 2) first, then the nearest.
                    const double d=std::hypot(at[0]-px,at[1]-py)-(state==2?100000.0:0.0);if(d<bestD){bestD=d;best=a;}}}
            if(bestD<0)bestD+=100000.0;
            if(best!=handsWatchGazer){handsWatchGazer=best;handsWatchGazerBytes.reset();
                uint32_t state=0;if(best)sampler->read(best+0x24,&state,4);
                if(best)line(std::string(state==2?"hunting":"nearest")+" gazer "+mod::bosstrap::hexText(best)+" at "+std::to_string(int(bestD))+" m (state "+std::to_string(state)+")");}
            if(best){std::vector<uint8_t> b(0x200);if(sampler->read(best,b.data(),b.size())){const auto d=handsWatchGazerBytes.step(b,32);
                if(!d.empty())line("gazer "+mod::bosstrap::hexText(best)+" ("+std::to_string(int(bestD))+" m): "+d);}}}
        if(handsWatchLog>=HandsWatchMax)note("HANDSWATCH: 400 lines logged; handswatch on starts again\n");
#else
        (void)now;
#endif
    }
    std::pair<bool,bool> Runtime::worldGoing(){
        if(!sampler)return {false,false};
        const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        const bool over=u.pageId==1||(u.flagsKnown&&(u.flags&(mod::ui::bit(13)|mod::ui::bit(17)|mod::ui::bit(31+12))));
        const bool loading=u.flagsKnown&&(u.flags&mod::ui::LoadingMask)!=0;
        return {over,loading};}

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
