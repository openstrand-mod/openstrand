#include "runtime.h"
#include "gamelayout.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    std::optional<std::vector<Runtime::LifeMember>> Runtime::lifeMembers(const mod::spawnreg::Group& g){
        namespace lf=mod::spawnreg::life;std::vector<LifeMember> v;
        const auto* k=mod::spawnkinds::find(g.p.kind);if(!k||!sampler)return std::nullopt;
#ifndef MOD_FAKE_NETWORK
        if(k->family==mod::spawnreg::Family::Mule){auto m=spawnMules.find(g.key);if(m==spawnMules.end())return std::nullopt;
            for(const auto& b:m->second.batches)for(const auto& o:b.actors)v.push_back({o.id,o.actor,lf::Body::MuleClass});return v;}
        if(k->family==mod::spawnreg::Family::Human){
            if(g.p.kind.rfind("soldier",0)!=0)return std::nullopt;   // soldiers are MULE-class actors (MULE units); the rest have no life read
            for(auto id:g.members)for(const auto& o:warriorMade.owned)if(uint64_t(o.id)==id)v.push_back({uint32_t(o.id),o.actor,lf::Body::MuleClass});
            return v;}
        if(k->family==mod::spawnreg::Family::Bt){
            if(g.p.kind=="hands")return std::nullopt;
            auto it=spawnBts.find(g.key);if(it==spawnBts.end())return std::nullopt;
            for(const auto& o:it->second.owned())v.push_back({o.id,o.actor,o.kind==mod::btareas::Kind::Gazer?lf::Body::Gazer:lf::Body::Other});
            if(v.empty())return std::nullopt;   // a BT area whose gazers have not come yet: the area alone is not beaten
            return v;}
#endif
        return std::nullopt;}
    mod::spawnreg::life::Read Runtime::lifeRead(const LifeMember& m,float* hp){
        namespace sp=mod::spawners;namespace lf=mod::spawnreg::life;lf::Read r;
        if(!sampler||!m.actor)return r;
        uint8_t on=0;uint32_t now=0;
        r.live=sampler->read(m.actor+sp::ActorLive,&on,1)&&on&&sampler->read(m.actor+8,&now,4)&&(now&sp::NoActor)==(m.id&sp::NoActor);
        if(!r.live)return r;
        if(m.body==lf::Body::MuleClass){r.read=sampler->read(m.actor+lf::MuleState,&r.state,4)&&sampler->read(m.actor+lf::MuleFlags,&r.flags,4);
            if(hp)sampler->read(m.actor+mod::spawnreg::ActorLife,hp,4);}   // the unit config's life (shown by lifestate only)
        else if(m.body==lf::Body::Gazer){r.read=sampler->read(m.actor+mod::spawnreg::GazerLife,&r.life,4)&&sampler->read(m.actor+lf::GazerFlags,&r.flags,4);if(hp)*hp=r.life;}
        return r;}
    std::optional<uint32_t> Runtime::standingOf(const mod::spawnreg::Group& g){
        namespace lf=mod::spawnreg::life;const auto ms=lifeMembers(g);if(!ms)return std::nullopt;
        if(lifeSeen.size()>64)for(auto it=lifeSeen.begin();it!=lifeSeen.end();){auto x=spawnReg.groups().find(it->first);
            if(x==spawnReg.groups().end()||x->second.state!=mod::spawnreg::State::Alive)it=lifeSeen.erase(it);else ++it;}
        auto& seen=lifeSeen[g.key];std::vector<lf::Life> lives;
        for(const auto& m:*ms){bool was=seen.count(m.id)!=0;lives.push_back(lf::seenFirst(lf::classify(m.body,lifeRead(m)),was));if(was)seen.insert(m.id);}
        return lf::standing(lives,lf::downCounts(g.p.options));}
    void Runtime::spawnRegSetup(){
        if(spawnRegReady)return;
        spawnRegReady=true;namespace sr=mod::spawnreg;using R=sr::Result;
        spawnReg.note=[this](const std::string& row){note(row.c_str());};
        spawnFront.note=spawnReg.note;
        spawnReg.slots=[this]()->int64_t{return sampler?mod::muleat::freeWeaponSlots(*sampler):-1;};
        spawnReg.slotsText=[this]()->std::string{if(!sampler)return "weapon slots unreadable";const auto room=mod::muleat::poolRoom(*sampler);
            return mod::weaponslots::text(mod::weaponslots::stats(*sampler))+"; MULE actor pool "+(room.free<0?std::string("unreadable"):std::to_string(room.free)+" free of "+std::to_string(room.count))+
                " (every MULE, Demens and soldier actor takes one); object registry "+std::to_string(mod::muleat::registryRoom(*sampler).used)+" of "+std::to_string(mod::muleat::RegistryCapacity);};
        using sr::releaseOnly;using sr::stillOwned;using sr::idsOf;using sr::newIds;
#ifdef MOD_FAKE_NETWORK
        // The fake world: every family places at once and keeps what it made until released.
        for(auto f:{sr::Family::Boss,sr::Family::Human,sr::Family::Mule,sr::Family::Bt}){sr::Backend b;
            b.place=[this](const sr::Group& g,std::vector<uint64_t>& m,std::string&){for(uint32_t i=0;i<g.p.count;++i)m.push_back(fakeSpawnNext++);return R::Ok;};
            b.alive=[](const sr::Group& g){return uint32_t(g.members.size());};
            b.release=[](const sr::Group&,std::string&){return R::Ok;};
            spawnReg.backend(f,b);}
#else
        auto log=[this](const std::string& row){note(row.c_str());};
        {   // Titans, whales, octopuses, quads: bossapi's Director (tickBosses steps it; its arena loads are its own), through
            // its front door; the group's trap options as the Director's placement (bossplace.h, shared with the module).
            mod::bossplace::Director d;
            d.place=[this](const mod::bossapi::Placement& p,std::string& why){return bossFront.place(p,why);};
            d.present=[this](uint32_t key){return bosses.present(key);};d.coming=[this](uint32_t key){return bosses.coming(key);};
            d.release=[this](uint32_t key,std::string& why){return bossFront.release(key,why);};
            d.refusedWhy=[this](uint32_t key){return bosses.refusedWhy(key);};
            spawnReg.backend(sr::Family::Boss,mod::bossplace::backend(d));}
        {   // Soldiers, Higgs, guns, launchers, planes: humanload's stream (pool N), then warriorat / higgsat / humanat.
            namespace hl=mod::humanload;namespace sp=mod::spawners;sr::Backend b;b.pooled=true;
            auto line=[this](const std::string& text){runHumanLoad(*hl::parse(text+" "+mod::runStamp(),mod::runStamp()),true);};
            b.load=[this,line](const std::string& kind,uint32_t pool,std::string& why){
                const auto k=hl::kindNamed(kind);if(!k){why="not a humanload kind";return R::Refused;}
                if(humanLoads[humanIndex(*k)].active)return R::Ok;   // a load of the kind held already (the lab's): taken as it is
                line("humanload "+kind+" pool "+std::to_string(std::min<uint32_t>(std::max<uint32_t>(pool,1),hl::PoolCeiling)));
                if(!humanLoads[humanIndex(*k)].active){why="humanload refused (the mod log says why)";return R::Refused;}
                return R::Ok;};
            b.loaded=[this,line](const std::string& kind,std::string& why){
                const auto k=hl::kindNamed(kind);if(!k){why="not a humanload kind";return R::Refused;}
                const auto& st=humanLoads[humanIndex(*k)];
                if(!st.active){why="the load was given back";return R::Refused;}
                line("humanloaded "+kind);   // complete: handed to warriorat / higgsat (runHumanLoad)
                if(!st.active){why=hl::family(*k)==hl::Family::Cliff?"humanloaded refused (for Cliff: his locator or config not found in the area file? the mod log says)":"humanloaded refused (the mod log says why)";return R::Refused;}
                if(st.complete)return R::Ok;
                why="the unit's file is streaming";return R::Waiting;};
            b.unload=[this,line](const std::string& kind,std::string& why){
                const auto k=hl::kindNamed(kind);if(!k||!humanLoads[humanIndex(*k)].active)return R::Ok;
                for(const auto s:hl::sharersOf(humanLoads,*k))line(std::string("humanunload ")+hl::name(s));   // the loads sharing its unit first (live sm2)
                line("humanunload "+kind);
                if(humanLoads[humanIndex(*k)].active){why="humanunload refused (the mod log says why)";return R::Refused;}
                return R::Ok;};
            b.place=[this,log](const sr::Group& g,std::vector<uint64_t>& m,std::string& why){
                const auto k=hl::kindNamed(g.p.kind);if(!k){why="not a humanload kind";return R::Refused;}
                const auto f=hl::family(*k);
                // Every armed body takes weapon slots from the game's 288 (muleat.h): MULE/Cliff 2 slots, Higgs 3 slots
                // (DSHiggsWeaponComponent vt[+0x58] 0x1921ef0). Soldiers are paced in tickSpawnReg; Higgs and Cliff wait.
                if(sampler){
                    if(f==hl::Family::Higgs){
                        if(!mod::muleat::overflow()){const int64_t free=mod::muleat::freeWeaponSlots(*sampler);
                            const int64_t needSlots=int64_t(g.p.count)*sp::HiggsWeaponSlots;
                            if(free<int64_t(mod::muleat::SlotReserve)+needSlots){
                                why="weapon slots: "+std::to_string(free)+" free of 288, "+std::to_string(g.p.count)+" Higgs bodies need "+std::to_string(needSlots)+" beyond the 24 kept";
                                return R::Waiting;}}
                    }else{const uint32_t fit=mod::muleat::bodiesThatFit(*sampler);
                        const uint32_t need=f==hl::Family::Cliff?g.p.count:(f==hl::Family::Soldier?1u:0u);
                        if(fit<need){why="weapon slots: "+std::to_string(mod::muleat::freeWeaponSlots(*sampler))+" free of 288, "+std::to_string(need)+" bodies need "+std::to_string(need*mod::muleat::SlotsPerBody)+" beyond the 24 kept";return R::Waiting;}}}
                // Soldiers are MULE-family actors: each takes one of the MULE manager's 256 pool entries (muleat.h).
                if(f==hl::Family::Soldier&&sampler){const auto fit=mod::muleat::actorsThatFit(*sampler);
                    if(fit<int64_t(g.p.count)){why="the MULE actor pool has room for "+std::to_string(std::max<int64_t>(fit,0))+" more actors (256 shared by every MULE, Demens and soldier; "+std::to_string(g.p.count)+" asked)";return R::Waiting;}}
                // No body another actor of the unit had (bodypool.h; live mx1 Higgs, mx2 Cliff): those given back are
                // destroyed now, so this one gets a fresh body at once; one not given back yet is asked again next step.
                if(f!=hl::Family::Soldier&&sampler){
                    uint64_t resource=humanLoads[humanIndex(*k)].resource;
                    if(f==hl::Family::Higgs&&higgsMade.kept)resource=higgsMade.kept->refs.resource;
                    uint64_t unit=0;if(resource)for(const auto& u:sp::readUnits(*sampler,sampler->base))if(u.resource==resource)unit=u.address;
                    if(unit){const auto c=mod::bodypool::clear(*sampler,unit,mod::bodypool::nativeFind(*sampler),mod::bodypool::native(*sampler),
                            [this](const std::string& row){note(("SPAWNREG "+row).c_str());},"spawn "+g.p.kind);
                        if(c.room==mod::bodypool::Room::Coming){why=c.why;return R::Soon;}
                        if(c.room==mod::bodypool::Room::Refused){why=c.why;return R::Refused;}}}
                if(f==hl::Family::Soldier){const auto before=idsOf(warriorMade.owned);
                    // warriorat makes the kept unit's soldiers: this kind's load is handed to it for the call (WW1, WW2,
                    // Vietnam, warriors_afg and friendly MULEs are separate units), and what was kept before is put back.
                    auto kept=warriorMade.kept;
                    if(!(kept&&kept->streamed&&kept->resource==humanLoads[humanIndex(*k)].resource)){
                        if(kept&&!kept->streamed){why="a warriorkeep is held (warriordrop first)";return R::Refused;}
                        auto mine=hl::adoptWarrior(*sampler,humanLoads[humanIndex(*k)],why);if(!mine)return R::Refused;warriorMade.kept=std::move(*mine);}
                    // Mod-owned DSPatrolPath so soldiers create directly on their own path without borrowing a world path.
                    const uint64_t ownPath=ensureGroupPatrolPath(g.key,g,true);
                    if(!ownPath)++patrolBorrowed;   // warriorat borrows the nearest loaded path's first nodes for the call
                    // This kind's own unit resource, never "the only one" (several eras may be out).
                    sp::Command c;c.verb=sp::Verb::WarriorAt;c.count=g.p.count;c.hasAt=true;c.at=g.p.at;c.weapon=-1;c.address=humanLoads[humanIndex(*k)].resource;
                    c.patrolPath=ownPath;
                    if(g.p.options.has("weapon")){c.weapon=g.p.options.number("weapon",-1);   // warriorat checks the id is registered and complete
                        note(("SPAWNREG group "+std::to_string(g.key)+" "+g.p.kind+": weapon "+std::to_string(c.weapon)+" asked for every member (warriorat checks it)\n").c_str());}
                    runSpawner(c,anchorNow(),true,0,false);
                    warriorMade.kept=kept;
                    m=newIds(warriorMade.owned,before);
                    if(ownPath&&patrolApi){
                        if(m.empty())patrolPaths.teardownGroup(*sampler,sampler->base,g.key,patrolGate(true),*patrolApi,log);
                        else if(walksOwnPath(g)){const auto pgate=patrolGate(true);
                            for(uint64_t id:m){uint64_t actor=0;for(const auto& o:warriorMade.owned)if(uint64_t(o.id)==id){actor=o.actor;break;}
                                patrolPaths.assign(*sampler,g.key,uint32_t(id),actor,pgate,*patrolApi,log);}}}}
                else if(f==hl::Family::Higgs){const auto before=idsOf(higgsMade.owned);
                    if(g.p.options.has("kind.ring")||g.p.options.has("kind.phase")||g.p.options.has("life"))
                        note(("SPAWNREG group "+std::to_string(g.key)+" higgs: ring "+(g.p.options.has("kind.ring")?g.p.options.get("kind.ring")+" m":std::string("default"))
                            +", phase "+std::to_string(g.p.options.number("kind.phase",0))+", life "+std::to_string(g.p.options.number("life",100))+" %\n").c_str());
                    for(const auto& at:sr::points(g.p.at,g.p.count,g.p.spread)){sp::Command c;c.verb=sp::Verb::HiggsAt;c.hasAt=true;c.at=at;c.mode=0;
                        if(g.p.behaviour==sr::Behaviour::Hold)c.path=sp::PathMode::Hold;   // his battle ring close to the point
                        c.ring=float(g.p.options.number("kind.ring",0));c.mode=uint32_t(g.p.options.number("kind.phase",0));c.life=float(g.p.options.number("life",100))/100.f;
                        runSpawner(c,anchorNow(),true,0,false);}
                    m=newIds(higgsMade.owned,before);}
                else if(f>=hl::Family::Gun){const auto before=idsOf(actorMade.owned);
                    hl::Command c;c.verb=hl::Verb::At;c.kind=*k;c.count=g.p.count;c.at=g.p.at;c.yaw=g.p.yaw;runHumanLoad(c,true);
                    m=newIds(actorMade.owned,before);}
                else{   // Cliff (WW1, WW2, Vietnam): cliffat with the locator his load found in its area file, one per point
                    const auto& load=humanLoads[humanIndex(*k)];
                    if(!load.active||!load.complete){why="no complete humanload "+g.p.kind;return R::Refused;}
                    if(!load.locator){note(("SPAWNREG "+g.p.kind+": no Cliff locator was found in its area file: nothing placed\n").c_str());
                        why="no Cliff locator in the "+g.p.kind+" area file";return R::Refused;}
                    const auto before=idsOf(cliffMade.owned);
                    try{const auto api=hl::nativeCliff(*sampler);uint64_t manager=0;sampler->read(sampler->base+sp::ActorManagerSlot,&manager,8);
                        cliffMade.world(anchorNow().entity,manager,true);
                        for(const auto& at:sr::onGround(sr::points(g.p.at,g.p.count,g.p.spread),groundFor(g.p)))hl::cliffAt(*sampler,load,at,cliffMade,api,[this](const std::string& row){note(row.c_str());});}
                    catch(const std::exception& e){why=std::string("unavailable: ")+e.what();return R::Refused;}
                    m=newIds(cliffMade.owned,before);}
                if(m.empty())why="none made (the mod log says why)";
                return R::Ok;};
            b.alive=[this](const sr::Group& g){
                const auto k=hl::kindNamed(g.p.kind);if(!k)return uint32_t(0);
                const auto f=hl::family(*k);
                // Only an actor live in the world now counts (its live byte +0x20, its id at +8).
                auto live=[this](uint64_t actor,uint32_t id){uint8_t on=0;uint32_t now=0;
                    return actor&&sampler->read(actor+sp::ActorLive,&on,1)&&on&&sampler->read(actor+8,&now,4)&&(now&sp::NoActor)==(id&sp::NoActor);};
                return f==hl::Family::Soldier?stillOwned(warriorMade.owned,g.members,live):f==hl::Family::Higgs?stillOwned(higgsMade.owned,g.members,live)
                    :f==hl::Family::Cliff?stillOwned(cliffMade.owned,g.members,live):stillOwned(actorMade.owned,g.members,live);};
            b.release=[this,log](const sr::Group& g,std::string& why){
                const auto k=hl::kindNamed(g.p.kind);if(!k)return R::Ok;
                const auto f=hl::family(*k);bool done=true;
                if(f==hl::Family::Soldier){
                    if(patrolApi&&patrolPaths.forGroup(g.key))patrolPaths.detachGroup(*sampler,g.key,patrolGate(true),*patrolApi,log);
                    done=releaseOnly(warriorMade.owned,g.members,[&]{sp::Command c;c.verb=sp::Verb::WarriorRelease;runSpawner(c,anchorNow(),true,0,false);});
                    if(done&&patrolApi&&patrolPaths.forGroup(g.key)&&!patrolPaths.teardownGroup(*sampler,sampler->base,g.key,patrolGate(true),*patrolApi,log)){
                        why="mod-owned patrol path teardown deferred (actor still references path)";return R::Refused;}}
                else if(f==hl::Family::Higgs)done=releaseOnly(higgsMade.owned,g.members,[&]{sp::Command c;c.verb=sp::Verb::HiggsRelease;runSpawner(c,anchorNow(),true,0,false);});
                else if(f==hl::Family::Cliff)done=releaseOnly(cliffMade.owned,g.members,[&]{   // by id: cliffrelease releases the owned list it is given
                    try{const auto api=hl::nativeCliff(*sampler);hl::cliffRelease(*sampler,cliffMade,api,[this](const std::string& row){note(row.c_str());});}
                    catch(const std::exception& e){note((std::string("SPAWNREG Cliff release unavailable: ")+e.what()+"\n").c_str());}});
                else done=releaseOnly(actorMade.owned,g.members,[&]{hl::Command c;c.verb=hl::Verb::Release;c.kind=*k;runHumanLoad(c,true);});
                if(!done){why="some stay (the mod log says why)";return R::Refused;}
                return R::Ok;};
            b.standing=[this](const sr::Group& g){return standingOf(g);};   // soldiers: dead or down in a fight
            spawnReg.backend(sr::Family::Human,b);}
        {   // MULEs and Demens: muleat, one State per group (its own stream and actors; released and dropped alone).
            namespace ma=mod::muleat;sr::Backend b;
            b.place=[this,log](const sr::Group& g,std::vector<uint64_t>& m,std::string& why){
                auto gate=muleAtGate(true);gate.lab=false;
                try{if(!muleAtApi){muleAtApi=ma::native(*sampler);muleAtApi->ground=groundFn();}}catch(const std::exception& e){why=std::string("unavailable: ")+e.what();return R::Refused;}
                auto it=spawnMules.find(g.key);
                if(it==spawnMules.end()){
                    ma::Request r;r.kind=g.p.kind=="demens"?ma::Kind::Demens:g.p.kind=="mule_friendly"?ma::Kind::Friendly:ma::Kind::Mule;r.count=g.p.count;r.at=g.p.at;
                    if(g.p.options.get("steal")=="false"){r.steal=false;note(("SPAWNREG group "+std::to_string(g.key)+" mule: steal=false: no cargo theft (MuleType 2 on its own unit resource)\n").c_str());}
                    if(g.p.options.has("weapon")){r.weapon=g.p.options.number("weapon",-1);
                        note(("SPAWNREG group "+std::to_string(g.key)+" "+g.p.kind+": weapon "+std::to_string(r.weapon)+" asked for every member (muleat checks it)\n").c_str());}
                    auto& st=spawnMules[g.key];
                    if(!ma::spawn(*sampler,r,gate,*muleAtApi,st,log)){why=st.failure.empty()?"refused (the mod log says why)":st.failure;spawnMules.erase(g.key);return R::Refused;}
                    why="streaming";return R::Soon;}   // its stream finishes in a few frames (live mx1: RetryMs made it 1057 ms)
                auto& st=it->second;
                if(st.pending){why="streaming";return R::Soon;}
                for(auto& x:st.batches)for(auto& a:x.actors)m.push_back(a.id);
                if(m.empty())why=st.failure;
                else{
                    const uint64_t ownPath=ensureGroupPatrolPath(g.key,g,false);
                    if(ownPath&&patrolApi){const auto pgate=patrolGate(true);
                        for(auto& x:st.batches)for(auto& a:x.actors)patrolPaths.assign(*sampler,g.key,a.id,a.actor,pgate,*patrolApi,log);}}
                return R::Ok;};
            b.alive=[this](const sr::Group& g){auto it=spawnMules.find(g.key);if(it==spawnMules.end())return uint32_t(0);
                uint32_t n=0;for(auto& x:it->second.batches)n+=uint32_t(x.actors.size());return n;};
            b.release=[this,log](const sr::Group& g,std::string& why){
                auto it=spawnMules.find(g.key);
                if(patrolApi&&patrolPaths.forGroup(g.key))patrolPaths.detachGroup(*sampler,g.key,patrolGate(true),*patrolApi,log);
                if(it!=spawnMules.end()&&muleAtApi){
                    auto gate=muleAtGate(true);gate.lab=false;
                    if(!ma::release(*sampler,gate,*muleAtApi,it->second,log)||!ma::drop(*sampler,gate,*muleAtApi,it->second,log)){why=it->second.failure;return R::Refused;}
                    spawnMules.erase(it);}
                if(patrolApi&&patrolPaths.forGroup(g.key)&&!patrolPaths.teardownGroup(*sampler,sampler->base,g.key,patrolGate(true),*patrolApi,log)){
                    why="mod-owned patrol path teardown deferred (actor still references path)";return R::Refused;}
                return R::Ok;};
            b.standing=[this](const sr::Group& g){return standingOf(g);};   // MULEs killed or knocked out stay in its batches
            spawnReg.backend(sr::Family::Mule,b);}
        {   // Gazers, jellyfish, BT areas: btareas, one Holder per group (resident units; the area's rain renewed by tick).
            namespace bt=mod::btareas;sr::Backend b;
            b.place=[this,log](const sr::Group& g,std::vector<uint64_t>& m,std::string& why){
                auto gate=btAreasGate(true);gate.lab=false;gate.job=true;
                if(g.p.kind=="hands"){
                    // Hands on demand (live hn1): inside a registered BT area the nearest gazer already hunting is brought to
                    // 2 m of the point and the game's own chain sends its hands (btareas.h handsByHunter). None hunting yet:
                    // Waiting (asked again until PlaceMs, then refused with that reason); outside an area: refused.
                    const auto r=bt::handsByHunter(*sampler,g.p.at,gate,[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);},log);
                    why=r.why;
                    if(r.call==bt::HandsCall::NoHunter)return R::Waiting;
                    if(r.call!=bt::HandsCall::Moved)return R::Refused;
                    m.push_back(r.actor);return R::Ok;}
                auto& h=spawnBts[g.key];const uint64_t now=mod::nowMs(),porter=anchorNow().entity;
                if(g.p.kind=="btarea"){
                    if(!h.place(*sampler,porter,now,g.p.at,float(g.p.spread),g.p.count,gate,btAreasAdapter(),log)){why="btarea refused (the mod log says why)";spawnBts.erase(g.key);return R::Refused;}
                    m.push_back(0);}   // the area itself
                else{const auto kind=g.p.kind=="jellyfish"?bt::Kind::Jellyfish:bt::Kind::Gazer;
                    for(const auto& at:sr::onGround(sr::points(g.p.at,g.p.count,g.p.spread),groundFor(g.p)))h.spawn(*sampler,porter,now,kind,at,gate,btAreasAdapter(),log);
                    // life (%) for gazers: each new one's ten lives scaled (actor+0x180..+0x1a4).
                    if(const int pct=g.p.options.number("life",100);pct!=100&&kind==bt::Kind::Gazer){unsigned n=0;
                        for(const auto& o:h.owned()){std::array<float,sr::GazerLives> l{};
                            if(o.kind!=bt::Kind::Gazer||!o.actor||!sampler->read(o.actor+sr::GazerLife,l.data(),sizeof l))continue;
                            const auto x=sr::scaledGazerLives(l,float(pct)/100.f);std::memcpy(reinterpret_cast<void*>(o.actor+sr::GazerLife),x.data(),sizeof x);++n;}
                        note(("SPAWNREG group "+std::to_string(g.key)+" gazer: life "+std::to_string(pct)+" %: "+std::to_string(n)+" gazer(s)\n").c_str());}}
                for(const auto& o:h.owned())m.push_back(o.id);
                if(m.empty()){why="none made (the mod log says why)";spawnBts.erase(g.key);}
                return R::Ok;};
            b.alive=[this](const sr::Group& g){
                if(g.p.kind=="hands")return uint32_t(!g.members.empty()&&bt::handsGoing(*sampler,g.members[0])?1:0);
                auto it=spawnBts.find(g.key);if(it==spawnBts.end())return uint32_t(0);
                return uint32_t(it->second.owned().size())+(it->second.areaActive()?1u:0u);};
            b.release=[this,log](const sr::Group& g,std::string& why){
                if(g.p.kind=="hands")return R::Ok;   // the game's own gazer and crowd: nothing of ours to take back
                auto it=spawnBts.find(g.key);if(it==spawnBts.end())return R::Ok;
                auto gate=btAreasGate(true);gate.lab=false;gate.job=true;const uint64_t now=mod::nowMs(),porter=anchorNow().entity;
                if(!it->second.releaseAll(*sampler,porter,now,gate,btAreasAdapter(),log)||!it->second.drop(*sampler,porter,now,gate,btAreasAdapter(),log)){why="the BTs stay (the mod log says why)";return R::Refused;}
                spawnBts.erase(it);return R::Ok;};
            b.standing=[this](const sr::Group& g){return standingOf(g);};   // gazers at life 0 stay in owned()
            spawnReg.backend(sr::Family::Bt,b);}
#endif
    }
    mod::groundz::Ground Runtime::groundUnder(double x,double y,std::optional<double> hint){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(!groundTried&&sampler){groundTried=true;try{groundCast=mod::groundz::native(*sampler);}catch(const std::exception& e){note((std::string("GROUNDZ unavailable: ")+e.what()+"\n").c_str());}}
#endif
        return mod::groundz::groundAt(groundCast,x,y,hint);}
    std::function<std::optional<double>(double,double,double)> Runtime::groundFor(const mod::spawnreg::Placement& p){
        if(p.options.get("ground")=="keep")return {};
        return groundFn();}
    std::function<std::optional<double>(double,double,double)> Runtime::groundFn(){
        return [this](double x,double y,double hint)->std::optional<double>{const auto g=groundUnder(x,y,hint);if(g.found)return g.z;return std::nullopt;};}
    std::optional<float> Runtime::bossLifeOf(uint32_t key){
#ifdef MOD_FAKE_NETWORK
        (void)key;return std::nullopt;
#else
        auto it=spawnMade.fights.find(key);if(!sampler||it==spawnMade.fights.end())return std::nullopt;
        try{const auto snap=mod::bossstate::read(*sampler,anchorNow().entity);
            for(const auto& a:snap.actors)if((a.id&mod::bossstate::NoActor)==(it->second.fight.id&mod::spawners::NoActor)&&a.life&&a.life->full>0)return a.life->current/a.life->full*100.f;}
        catch(const std::exception& e){noteLimited("bossstate-life",30000,std::string("BOSSSTATE life read failed: ")+e.what());}
        return std::nullopt;
#endif
    }
    void Runtime::runTrapLife(const mod::spawnreg::TrapLife& t){
        const auto members=spawnReg.bossMembers(mod::spawnreg::ownerOfTag(t.tag));
        if(t.member>=members.size()){note(("TRAPSYNC traplife "+std::to_string(t.tag)+": no boss member "+std::to_string(t.member)+" here\n").c_str());return;}
#ifdef MOD_FAKE_NETWORK
        note(("TRAPSYNC traplife "+std::to_string(t.tag)+" member "+std::to_string(t.member)+" to "+std::to_string(t.percent)+"% (fake world: not written)\n").c_str());
#else
        const uint32_t key=uint32_t(members[t.member]);auto it=spawnMade.fights.find(key);
        const auto now=bossLifeOf(key);
        if(it==spawnMade.fights.end()||!now){note(("TRAPSYNC traplife "+std::to_string(t.tag)+" member "+std::to_string(t.member)+": its life is not read here\n").c_str());return;}
        if(*now<=float(t.percent)+0.5f)return;   // this game's copy is as low already
        mod::bossstate::Owned owned;owned.id=it->second.fight.id;owned.territory=it->second.fight.picked;owned.farFight=true;
        owned.porter=spawnMade.porter;owned.manager=farState.manager;
        try{auto h=mod::bossstate::hit(*sampler,anchorNow().entity,bossStateGate(true),owned,unsigned(std::floor(*now-float(t.percent))),[this](const mod::bossstate::Actor& a,float percent){
                mod::storyboss::Part p;p.address=a.lifeAddress;p.percent=a.life->current/a.life->full*100.f;p.catcherType=uint8_t(a.kind);
                if(a.kind==3){p.titanDamage=a.component;p.titanEntity=a.entity;}
                mod::storyboss::nativeHurt(*sampler)(p,percent);});
            note(("TRAPSYNC traplife "+std::to_string(t.tag)+" member "+std::to_string(t.member)+" "+std::to_string(int(*now))+"% -> "+std::to_string(t.percent)+"%: "+h.detail+"\n").c_str());}
        catch(const std::exception& e){note((std::string("TRAPSYNC traplife unavailable: ")+e.what()+"\n").c_str());}
#endif
    }
    bool Runtime::syncAuthority(const mod::spawnreg::Group& g){
        return mod::trapopts::syncOf(g.p.options,g.p.kind)=="authority"&&trapSteerByOwner.count(g.p.owner)&&mod::trapopts::listed(mod::trapopts::Walking,g.p.kind);}
    std::set<uint64_t> Runtime::rosterIds(){
        std::set<uint64_t> r;for(const auto& o:othersShown)r.insert(o.id);
        if(crowd)for(const auto& [id,name]:crowd->client().nearby())r.insert(id);
        return r;}
    bool Runtime::hitFromAuthority(uint64_t from,uint64_t key,uint64_t now){
        return from!=0&&(trapAuth.of(key)==from||trapAuth.justLeft(key,from,now,5000));}
    void Runtime::authorityHeard(const ds::broadcast::SteerNews& n,uint64_t now){
        if(!mod::authority::knownSource(n.source,config.playerId,rosterIds())){++authRefused;
            if(authRefused<=5||authRefused%100==0)note(("AUTHORITY refused a claim from player "+std::to_string(n.source)+": not a player this game knows ("+std::to_string(authRefused)+" so far)\n").c_str());
            return;}
        for(const auto& g:n.groups)for(const auto& p:g.poses){const uint64_t k=mod::authority::bare(p.key);
            if(!trapAuth.find(k)){   // a world MULE this game does not track (yet): its authority's last word, for worldmules::select
                if(config.groupEnemyAuthority&&mod::worldmules::isWorld(k))worldHeard.note(k,n.source,mod::authority::epochOf(p.key),p.position,now);
                else if(config.groupGazerAuthority&&mod::trapsteer::isBtKey(k))wbtHeard.note(k,n.source,mod::authority::epochOf(p.key),p.position,now);   // a world gazer this game does not track (yet)
                continue;}
            const uint64_t was=trapAuth.of(k);
            if(mod::trapsteer::isBtKey(k))wbtAuth.heard(k,n.source,mod::authority::epochOf(p.key),now);   // a pinned grab keeps its victim's game
            else trapAuth.heard(k,n.source,mod::authority::epochOf(p.key),now);
            trapMirror.member(k,trapAuth.of(k));
            if(trapAuth.of(k)!=was){
                if(mod::trapsteer::isBtKey(k))note(("AUTHORITY world gazer "+mod::bosstrap::hexText(k)+": player "+std::to_string(trapAuth.of(k))+" took it (epoch "+std::to_string(trapAuth.find(k)->epoch)+", was "+std::to_string(was)+")\n").c_str());
                else if(mod::worldmules::isWorld(k))note(("AUTHORITY world MULE "+mod::bosstrap::hexText(k)+": player "+std::to_string(trapAuth.of(k))+" took it (epoch "+std::to_string(trapAuth.find(k)->epoch)+", was "+std::to_string(was)+")\n").c_str());
                else note(("AUTHORITY member "+std::to_string(mod::trapsteer::keyMember(k))+" of trap tag "+std::to_string(mod::trapsteer::keyTrigger(k))
                +": player "+std::to_string(trapAuth.of(k))+" took it (epoch "+std::to_string(trapAuth.find(k)->epoch)+", was "+std::to_string(was)+")\n").c_str());}}}
    std::vector<mod::authority::Sam> Runtime::liveSams(){
        std::vector<mod::authority::Sam> v;const auto anchor=anchorNow();
        if(anchor.entity&&anchor.pose.available){const auto p=mod::puppet::transform(anchor.pose).position;v.push_back({config.playerId,{p[0],p[1],p[2]},ownAble()});}
        // Every connected player at the last place heard, fresh or stale: a far player's state may go stale (not sent to
        // players not near), and leaving him out made his game's members look unowned-near (authority.cpp, live 2026-11-27).
        const uint64_t now=mod::nowMs();
        // A player's state goes stale for seconds while he stands still (live: `connected 0 ... shown 0`): he counts at his last place
        // for worldmules::GraceMs after the last sign of him (the relay's nearby roster, or connected and fresh); gone at once when he
        // left the roster or the relay is offline (worldmules.h Presence).
        {std::vector<mod::worldmules::Player> known;std::map<uint64_t,bool> ables;
         for(const auto& o:othersShown){const auto& q=o.render.state.position;
            mod::worldmules::Player pl;pl.id=o.id;if(std::isfinite(q[0]))pl.at={q[0],q[2],q[1]};   // the core's State: y up
            pl.evidence=(o.connected&&std::isfinite(q[0])&&(q[0]!=0||q[1]!=0||q[2]!=0))||(crowd&&crowd->client().nearby().count(o.id)!=0);
            known.push_back(pl);
            bool able=mod::authority::ableOfFlags(o.render.state.flags);   // down, caught, a private room or a cutscene: on his presence
            const auto h=ableHeard.find(o.id);if(h!=ableHeard.end()&&now>=h->second.second&&now-h->second.second<=AbleFreshMs)able=h->second.first;   // what he says himself
            ables[o.id]=able;}
         nearSams.look(known,!crowd||crowd->client().online(),now);
         for(const auto& e:nearSams.present(now))v.push_back({e.id,e.at,ables.count(e.id)?ables[e.id]:true});}
        return v;}
    std::string Runtime::authorityScores(uint64_t key,const std::vector<mod::authority::Sam>& sams,uint64_t now){
        std::ostringstream o;o<<std::fixed<<std::setprecision(2);
        for(const auto& s:sams)o<<", player "<<s.player<<" threat "<<trapAuth.threatOf(key,s.player,now)<<(s.able?"":" unable");
        return o.str();}
    bool Runtime::ownAble(){
        if(ableOverride>=0)return ableOverride==1;
        return mod::authority::ableOfFlags(cache.local.flags)&&!ownLoading&&!inEvent;}
    void Runtime::runAble(const mod::authority::Ask& a){
        ableOverride=a.ableSet;ableTailUntil=0;
        note(("AUTHORITY able "+std::string(a.ableSet<0?"auto":a.ableSet?"yes":"no")+": this game's Sam is "+(ownAble()?"able":"unable")+" to be fought\n").c_str());}
    std::vector<ds::broadcast::SteerNews> Runtime::takeSteerNews(uint64_t now){   // the trap members' poses to trapMirror; the rest back
        std::vector<ds::broadcast::SteerNews> rest;if(!crowd)return rest;
        // The world's MULEs (group_enemy_authority: a key of that shape) go with the trap members, never to groupmules.h's holders.
        const std::function<bool(uint64_t)> world=config.groupEnemyAuthority?std::function<bool(uint64_t)>([](uint64_t k){return mod::worldmules::isWorld(k)||mod::trapsteer::isBtKey(k);}):std::function<bool(uint64_t)>();
        for(auto& n:crowd->client().takeSteers()){const auto t=mod::trapsteer::trapPart(n,true,world);if(!t.groups.empty()){authorityHeard(t,now);trapMirror.heard(t,now);}
            auto r=mod::trapsteer::trapPart(n,false,world);if(!r.groups.empty())rest.push_back(r);}
        return rest;}
    std::optional<uint64_t> Runtime::trapMemberKey(uint32_t groupKey,size_t i){
        const auto& gs=spawnReg.groups();auto g=gs.find(groupKey);if(g==gs.end())return std::nullopt;
        auto t=trapSteerByOwner.find(g->second.p.owner);if(t==trapSteerByOwner.end())return std::nullopt;
        size_t before=0;for(const auto& [k,x]:gs){if(k>=groupKey)break;if(x.p.owner==g->second.p.owner)before+=x.p.count;}
        if(before+i>255)return std::nullopt;
        return mod::trapsteer::memberKey(t->second.team,t->second.trigger,unsigned(before+i));}
    bool Runtime::trapMirrored(const std::string& owner){auto t=trapSteerByOwner.find(owner);return t!=trapSteerByOwner.end()&&t->second.owner!=config.playerId;}
    std::vector<std::pair<uint64_t,std::optional<mod::trapsteer::Vec3>>> Runtime::memberPlaces(uint32_t key,const mod::spawnreg::Group& g,const std::optional<mod::bossstate::Snapshot>& snap){
        std::vector<std::pair<uint64_t,std::optional<mod::trapsteer::Vec3>>> v;
        const auto* k=mod::spawnkinds::find(g.p.kind);if(!k||!sampler)return v;
        namespace sp=mod::spawners;
        auto actorAt=[&](uint64_t a)->std::optional<mod::trapsteer::Vec3>{mod::trapsteer::Vec3 p{};uint8_t live=0;
            if(a&&sampler->read(a+sp::ActorLive,&live,1)&&live&&sampler->read(a+sp::ActorPosition,p.data(),24)&&std::isfinite(p[0])&&std::isfinite(p[1]))return p;return std::nullopt;};
        if(k->family==mod::spawnreg::Family::Boss){
            for(auto m:g.members){std::optional<mod::trapsteer::Vec3> at;uint64_t actor=0;auto f=spawnMade.fights.find(uint32_t(m));
                if(f!=spawnMade.fights.end()&&snap)for(const auto& a:snap->actors)if((a.id&mod::bossstate::NoActor)==(f->second.fight.id&sp::NoActor)){actor=a.address;at=a.position;}
                v.push_back({actor,at});}
            return v;}
        if(k->family==mod::spawnreg::Family::Mule){auto m=spawnMules.find(key);if(m!=spawnMules.end())for(const auto& b:m->second.batches)for(const auto& o:b.actors)v.push_back({o.actor,actorAt(o.actor)});return v;}
        if(k->family==mod::spawnreg::Family::Human){
            auto take=[&](const auto& owned){for(auto id:g.members)for(const auto& o:owned)if(uint64_t(o.id)==id)v.push_back({o.actor,actorAt(o.actor)});};
            if(g.p.kind.rfind("soldier",0)==0)take(warriorMade.owned);else if(g.p.kind=="higgs")take(higgsMade.owned);
            else if(g.p.kind.rfind("cliff",0)==0)take(cliffMade.owned);else take(actorMade.owned);}
        return v;}
    void Runtime::tickTrapSteer(uint64_t now){
        namespace ts=mod::trapsteer;
        // The registry's traps (jobs) and the world's MULEs (group_enemy_authority) share the table, the mirror and the STEER.
        const bool traps=jobGlue&&crowd&&sampler&&spawnRegReady;
        const bool world=crowd&&sampler&&(config.groupEnemyAuthority||!worldWalkers.empty()||!worldFollowed.empty()||!wbtWalkers.empty()||!wbtFollowed.empty());
        if(!traps&&!world){if(!trapSteerByOwner.empty()){trapSteerByOwner.clear();trapMirror.forget();trapOwner.forget();trapAuth.forget();}return;}
        if(now<trapSteerAt)return;trapSteerAt=now+200;
        trapSteerByOwner.clear();
        if(traps)for(const auto& t:jobGlue->steerTraps()){trapSteerByOwner[mod::spawnreg::ownerOfTag(t.key)]=t;trapMirror.owner(ts::trapOf(ts::memberKey(t.team,t.trigger,0)),t.owner);}
        if(trapSteerByOwner.empty()&&!world)return;
        if(!config.groupEnemyPositions)takeSteerNews(now);   // otherwise tickGroupEnemyPositions takes them
        std::optional<mod::bossstate::Snapshot> snap;
#ifndef MOD_FAKE_NETWORK
        if(!trapSteerByOwner.empty())   // only the traps' members use it: world MULEs alone need no actor walk
        try{snap=mod::bossstate::read(*sampler,anchorNow().entity);}catch(const std::exception& e){noteLimited("bossstate-read",30000,std::string("BOSSSTATE read failed (the actors are not seen this tick): ")+e.what());}
#endif
        std::vector<ts::Member> mine;std::set<uint64_t> authKeys;std::vector<mod::authority::Sam> sams;bool samsRead=false;
        for(const auto& [key,g]:spawnReg.groups()){
            const bool lying=syncAuthority(g)&&bodiesKept(g,now);   // beaten, its bodies still in the world: every game goes on showing them as the authority's lie
            if(g.state!=mod::spawnreg::State::Alive&&!lying)continue;
            auto t=trapSteerByOwner.find(g.p.owner);if(t==trapSteerByOwner.end())continue;
            const auto places=memberPlaces(key,g,snap);
            const bool owned=t->second.owner==config.playerId;
            const auto* k=mod::spawnkinds::find(g.p.kind);
            const bool auth=syncAuthority(g);
            if(auth&&!samsRead){sams=liveSams();samsRead=true;}
            for(size_t i=0;i<places.size();++i){const auto mk=trapMemberKey(key,i);if(!mk)continue;
                if(auth){   // sync=authority: the engaged Sam's game says it (authority.h); puppets are placed by tickPuppets
                    trapAuth.track(*mk,t->second.owner,now,ts::trapOf(*mk));authKeys.insert(*mk);
                    std::optional<mod::authority::Vec3> place;
                    if(trapAuth.mine(*mk,config.playerId))place=places[i].second;else if(const auto w=trapMirror.where(*mk,now))place=w->at;
                    const auto why=lying||fallenOrStruck(*mk,now)?mod::authority::Why::None:trapAuth.decide(*mk,place,sams,config.playerId,now);
                    if(why!=mod::authority::Why::None)note(("AUTHORITY group "+std::to_string(key)+" "+g.p.kind+" member "+std::to_string(i)+": this game takes it ("
                        +mod::authority::name(why)+", epoch "+std::to_string(trapAuth.find(*mk)->epoch)+authorityScores(*mk,sams,now)+")\n").c_str());
                    trapMirror.member(*mk,trapAuth.of(*mk));
                    if(trapAuth.mine(*mk,config.playerId)&&places[i].second){ts::Member m;m.key=mod::authority::withEpoch(*mk,trapAuth.find(*mk)->epoch);m.at=*places[i].second;m.flags=ts::Alive;mine.push_back(m);}
                    continue;}
                if(!places[i].second)continue;
                if(owned){ts::Member m;m.key=*mk;m.at=*places[i].second;m.flags=ts::Alive;mine.push_back(m);continue;}
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                // A mirrored boss: placed at the owner's place once it is SnapM off (its entity and catcher actor).
                if(k&&k->family==mod::spawnreg::Family::Boss&&snap){const auto mv=trapMirror.plan(*mk,*places[i].second,now,ts::WalkM,ts::SnapM);
                    if(mv.what!=ts::Do::Snap)continue;
                    for(const auto& a:snap->actors)if(a.address==places[i].first&&a.entity){const uint64_t B=sampler->base;
                        mod::bossapi::placeAt(*sampler,a.entity,mv.to,[B](uint64_t e,const mod::bossapi::Transform* x){reinterpret_cast<void(*)(uint64_t,const mod::bossapi::Transform*)>(B+mod::bossapi::SetTransform)(e,x);});
                        mod::bossapi::Transform x{};if(sampler->readStrict(a.address+mod::moverclamp::ActorPlace,x.position,24)&&sampler->readStrict(a.address+mod::moverclamp::ActorBasis,x.basis,36)){
                            for(int c=0;c<3;++c)x.position[c]=mv.to[size_t(c)];mod::moverclamp::setActor(a.address,reinterpret_cast<const uint8_t*>(&x));}
                        if(++trapSnaps%20==1)note(("TRAPSTEER "+g.p.kind+": a boss "+std::to_string(int(mv.error))+" m off the owner's placed there ("+std::to_string(trapSnaps)+" so far)\n").c_str());}}
#else
                (void)k;
#endif
            }}
        tickWorldMules(now,mine,authKeys,sams,samsRead);
        tickWorldBts(now,mine,authKeys,sams,samsRead);
        trapAuth.keep(authKeys);
        auto& client=crowd->client();
        if(!mine.empty()&&!client.nearby().empty())trapSayingAt=now;
        if(!mine.empty()&&!client.nearby().empty()&&now>=muleSentAt+ds::broadcast::SteerEveryMs&&now>=trapSteerSentAt+ds::broadcast::SteerEveryMs){
            const bool positions=config.groupEnemyPositions&&!muleSay.empty()&&now<muleSayAt+1000;   // said with these, in what room is left
            auto groups=trapOwner.say(mine,now,positions?ds::broadcast::SteerPosesMax-ts::PositionsRoom:ds::broadcast::SteerPosesMax);
            if(positions)groups=ts::with(std::move(groups),muleSay);
            if(!groups.empty()&&client.steer(groups,now)){trapSteerSentAt=now;if(positions){muleSentAt=now;++muleSent;}if(++trapSteerSent%50==1)note(("TRAPSTEER says "+std::to_string(mine.size())+" member(s) of its trap(s) ("+std::to_string(trapSteerSent)+" STEERs so far)\n").c_str());}}
    }
    // ---- Enemy animation (enemyanim.h): the authority's copies' controls to the puppets --------------------------------
    bool Runtime::animBind(AnimBind& b,uint64_t actor){
        namespace mt=mod::multitarget;
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        const uint64_t e=mt::actorEntity(*sampler,actor);if(!e||!animatorVtable)return false;
        if(b.actor==actor&&b.entity==e&&b.manager&&animStillBound(b)){b.checkedAt=mod::nowMs();return true;}   // the parts are the game's: kept only while they check
        b=AnimBind{};b.actor=actor;b.entity=e;
        uint32_t components=0;uint64_t list=0;
        if(!sampler->read(e+mod::game::Entity::ComponentCount,&components,4)||components>4096||!q(e+mod::game::Entity::Components,list))return false;
        for(uint32_t i=0;i<components&&!b.manager;++i){uint64_t m=0,v=0,owner=0;if(q(list+8*i,m)&&q(m,v)&&v==animatorVtable&&q(m+0x48,owner)&&owner==e)b.manager=m;}
        uint32_t n=0;uint64_t slots=0;
        if(!b.manager||!sampler->read(b.manager+0x50,&n,4)||!n||n>mod::enemyanim::RecordsMax||!q(b.manager+0x58,slots)){b.manager=0;return false;}
        std::vector<std::string> names(n);b.skip.assign(n,false);
        for(uint32_t i=0;i<n;++i){uint64_t nm=0;char t[48]{};if(q(slots+48ull*i,nm)&&sampler->read(nm,t,sizeof t-1))names[i]=t;
            b.skip[i]=names[i]=="Teleported"||(names[i]=="Distance_To_Camera"&&!animCameraCopied);}   // each game's own teleports (and camera, unless `enemyanim camera on`)
        b.layout=mod::enemyanim::layoutHash(names);b.records=n;
        b.aimBody=animAimBody(actor);if(b.aimBody)q(b.aimBody-0x10,b.aimHead);   // its first word, for the frame's check
        b.checkedAt=mod::nowMs();
        for(uint32_t i=0;i<components&&!b.weapon;++i){uint64_t c=0,v=0;if(q(list+8*i,c)&&q(c,v)&&v==sampler->base+0x3dba588)b.weapon=c;}
        return true;}
    uint64_t Runtime::animAimBody(uint64_t actor){
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        if(const auto c=mod::mulegoal::read(*sampler,sampler->base,actor);c.ai&&*c.ai){uint64_t body=0;if(q(*c.ai+mod::mulegoal::AiRequests,body)&&body)return body+0x10;}
        return 0;}
    // The binding's parts are the game's and are freed or replaced with the world or the actor: read them again.
    bool Runtime::animStillBound(const AnimBind& b){
        namespace ea=mod::enemyanim;
        if(!sampler||!animatorVtable||!b.actor)return false;
        return ea::stillBound(*sampler,ea::Bound{b.actor,b.entity,b.manager,b.aimBody,b.weapon},mod::multitarget::actorEntity(*sampler,b.actor),animAimBody(b.actor),
            ea::Parts{animatorVtable,sampler->base+0x3dba588});}
    // The frame's check (P1): a handful of reads per binding; the full walk only every FullCheckMs (and at each tick's bind).
    bool Runtime::animFrameBound(AnimBind& b,uint64_t now){
        namespace ea=mod::enemyanim;
        if(!sampler||!animatorVtable||!b.actor)return false;
        if(!ea::quickBound(*sampler,ea::Bound{b.actor,b.entity,b.manager,b.aimBody,b.weapon,b.aimHead},mod::multitarget::actorEntity(*sampler,b.actor),
            ea::Parts{animatorVtable,sampler->base+0x3dba588}))return false;
        if(!ea::fullDue(now,b.checkedAt))return true;
        if(!animStillBound(b))return false;
        b.checkedAt=now;return true;}
    void Runtime::animDrop(){poseDrop();animMine.clear();animPuppets.clear();animHeard.clear();animShots.clear();mod::animmsg::watch({});
        // The hits, conditions and what was heard of who can be fought belong to the world's copies as well. A new sender starts at a
        // new seq: a receiver still remembers the old ones for a minute.
        hitSend=mod::enemyhit::Sender(uint16_t(mod::nowMs()));hitRecv=mod::enemyhit::Receiver();hitAdmit=mod::enemyhit::Admission();hitSpeak=mod::enemyhit::Speaker();hitConds=mod::enemyhit::Conditions();
        engage.clear();hitHold.clear();hitActors.clear();hitSeen.clear();hitWasMine.clear();hitDownAt.clear();hitUpWarned.clear();hitQueue.clear();hitNative.clear();ableHeard.clear();
        mod::mulehit::watchSet({});}   // the wraps leave every entity alone until the next bindings
    bool Runtime::readJoints(uint64_t e,std::vector<float>& quats){
        uint64_t m=0,sk=0,b=0;int32_t k=0,n=0;
        if(!e||!sampler->read(e+mod::game::Entity::Model,&m,8)||!m||!sampler->read(m+0x250,&k,4)||k<0||k>1||!sampler->read(m+0x190+0x70ull*uint64_t(k),&sk,8)||!sk
           ||!sampler->read(sk+0x20,&n,4)||n<=0||n>512||!sampler->read(m+0x1a0+0x70ull*uint64_t(k),&b,8)||!b)return false;
        std::vector<float> all(size_t(n)*12);if(!sampler->read(b,all.data(),all.size()*4))return false;
        quats.resize(size_t(n)*4);for(int32_t j=0;j<n;++j)std::memcpy(&quats[size_t(j)*4],&all[size_t(j)*12],16);return true;}
    uint64_t Runtime::lookAtOf(uint64_t e){
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        uint32_t n=0;uint64_t list=0;if(!e||!sampler->read(e+mod::game::Entity::ComponentCount,&n,4)||n>4096||!q(e+mod::game::Entity::Components,list))return 0;
        for(uint32_t i=0;i<n;++i){uint64_t c=0,v=0;if(q(list+8*i,c)&&q(c,v)&&v==sampler->base+0x3ef96d8)return c;}
        return 0;}
    void Runtime::enemyDescribe(uint64_t key,uint64_t e,const char* role){
        if(!e||animDescribed.count(e))return;animDescribed.insert(e);
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        std::ostringstream o;o<<"ENEMYBIND key 0x"<<std::hex<<key<<std::dec<<" "<<role<<" entity "<<mod::bosstrap::hexText(e);
        uint64_t m=0,sk=0,joints=0;int32_t k=0,n=0;
        if(q(e+mod::game::Entity::Model,m)&&sampler->read(m+0x250,&k,4)&&k>=0&&k<=1&&q(m+0x190+0x70ull*uint64_t(k),sk)&&sampler->read(sk+0x20,&n,4)&&q(sk+0x28,joints)&&n>0&&n<=512){
            o<<" joints "<<n<<":";for(int32_t j=0;j<n;++j){uint64_t name=0;char t[48]{};if(q(joints+0x10ull*uint64_t(j),name)&&sampler->read(name,t,sizeof t-1))o<<" "<<j<<"="<<t;else o<<" "<<j<<"=?";}}
        {uint64_t man=0;for(const auto& [k2,m]:animMine)if(m.b.entity==e)man=m.b.manager;for(const auto& [k2,p]:animPuppets)if(p.entity==e)man=p.manager;
         uint32_t rn=0;uint64_t slots=0;
         if(man&&sampler->read(man+0x50,&rn,4)&&rn<=512&&q(man+0x58,slots)){o<<" | records "<<rn<<":";
            for(uint32_t i=0;i<rn;++i){uint64_t nm=0;char t[48]{};uint8_t k=0;sampler->read(slots+48ull*i+0xd,&k,1);
                if(q(slots+48ull*i,nm)&&sampler->read(nm,t,sizeof t-1))o<<" "<<i<<"="<<t<<"/"<<unsigned(k);}}}
        uint32_t c=0;uint64_t list=0;
        if(sampler->read(e+mod::game::Entity::ComponentCount,&c,4)&&c<=4096&&q(e+mod::game::Entity::Components,list)){o<<" | components "<<c<<":";
            for(uint32_t i=0;i<c;++i){uint64_t comp=0,v=0;if(q(list+8*i,comp)&&q(comp,v))o<<" image+"<<std::hex<<(v-sampler->base)<<std::dec;}}
        o<<"\n";note(o.str().c_str());}
    uint64_t Runtime::weaponState(uint64_t comp){
        uint64_t arr=0,w=0;uint8_t i=0;
        if(!comp||!sampler->read(comp+0x68,&arr,8)||!arr||!sampler->read(comp+0xa0,&i,1)||i>8||!sampler->read(arr+8ull*i,&w,8))return 0;
        return w;}
    bool Runtime::enemyAnimPlaces(uint64_t key,uint64_t now) const{
        if(!animPuppets.count(key))return false;auto h=animHeard.find(key);
        return h!=animHeard.end()&&now<=h->second.at+AnimStaleMs;}
    // ---- Hits, conditions and threat on the copies (enemyhit.h) ------------------------------------------------------------
    std::optional<Runtime::Vitals> Runtime::readVitals(uint64_t actor){
        namespace sp=mod::spawners;namespace sr=mod::spawnreg;
        if(!sampler||!actor)return std::nullopt;
        uint8_t live=0;uint32_t state=0,flags=0;Vitals v;uint64_t cfg=0;
        if(!sampler->read(actor+sp::ActorLive,&live,1)||!live||!sampler->read(actor+sr::life::MuleState,&state,4)||!sampler->read(actor+sr::life::MuleFlags,&flags,4)||state==5)return std::nullopt;   // gone: removed, or the actor was freed
        if(!sampler->read(actor+sr::ActorLife,&v.life,4)||!sampler->read(actor+sr::ActorStamina,&v.stamina,4))return std::nullopt;
        if(sampler->read(actor+sr::ActorUnitConfig,&cfg,8)&&cfg){sampler->read(cfg+sr::ConfigMaxLife,&v.full,4);sampler->read(cfg+sr::ConfigMaxStamina,&v.fullStamina,4);}
        // A realized copy's pools are its damage component's (life +0x1ec of +0x1dc, conscious +0x1f0 of +0x1e0); the actor's are
        // those of a copy without a body.
        {uint64_t d=0,vt=0;float lim[2]{},now2[2]{};
         if(sampler->read(actor+0xe90,&d,8)&&d&&sampler->read(d,&vt,8)&&vt==sampler->base+mod::mulehit::DamageVtable&&sampler->read(d+0x1dc,lim,8)&&sampler->read(d+0x1ec,now2,8)
            &&std::isfinite(lim[0])&&std::isfinite(lim[1])&&lim[0]>0&&lim[1]>0&&std::isfinite(now2[0])&&std::isfinite(now2[1])){
            v.life=now2[0];v.full=lim[0];v.stamina=now2[1];v.fullStamina=lim[1];}}
        if(!std::isfinite(v.full))v.full=0;
        if(!std::isfinite(v.fullStamina))v.fullStamina=0;
        v.cond=mod::enemies::condition(state,flags);
        return v;}
    void Runtime::defeatCopy(uint64_t key,uint64_t actor,uint8_t kind,uint64_t now){
        (void)now;
        if(!enemyTried){enemyTried=true;try{enemyDefeat=mod::enemies::nativeDefeat(*sampler);}catch(const std::exception& e){note((std::string("ENEMY unavailable: ")+e.what()+"\n").c_str());}}
        if(!enemyDefeat){note(("ENEMYHIT condition key "+mod::bosstrap::hexText(key)+" down "+mod::enemyhit::conditionName(kind)+": the game's defeat is unavailable\n").c_str());return;}
        if(mod::mulehit::installed())if(const uint64_t e=mod::multitarget::actorEntity(*sampler,actor))mod::mulehit::allow(e,600);   // a puppet's own queue must take the authority's defeat
        enemyDefeat(actor,kind);
        // A world MULE: this is the authority's word, not a fall to tell the others of (group_enemies' down events would echo it).
        if(mod::worldmules::isWorld(key)){const auto i=worldInfo.find(key);if(i!=worldInfo.end())enemySync.applied(i->second.enemyKey);}
        note(("ENEMYHIT condition key "+mod::bosstrap::hexText(key)+" down "+mod::enemyhit::conditionName(kind)+"\n").c_str());}
    bool Runtime::fallenOrStruck(uint64_t key,uint64_t now){
        const auto* e=trapAuth.find(key);if(!e||e->player==config.playerId||now>e->heardAt+mod::authority::StaleMs)return false;   // its own, or its authority is silent: the usual rule
#ifndef MUTANT_ENEMYHIT_CLAIM_FALLEN
        const auto said=hitConds.latest(key,now);
        if(said&&said->say.condition!=mod::enemies::Up)return true;
        if(auto it=hitHold.find(key);it!=hitHold.end()){
            if(now<it->second.first&&(hitSend.inFlight(key)||!said||said->say.rev==it->second.second))return true;
            if(now>=it->second.first)hitHold.erase(it);}
        for(const auto& a:hitQueue)if(a.hit.key==key)return true;
#endif
        return false;}
    // A copy that lies while its authority's stands: the damage component's own recovery (0x2afb950; research/mule-hits.md,
    // "Down, dead and recovery"): down flags cleared, the down animation ended, the conscious pool full. Not for the dead.
    bool Runtime::recoverCopy(uint64_t actor){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        static const std::array<uint8_t,13> want{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x81,0x78,0x06,0x00,0x00};
        std::array<uint8_t,13> x{};uint64_t d=0,vt=0,owner=0;const auto v=readVitals(actor);
        if(!v||v->cond==mod::enemies::Dead||!sampler->read(sampler->base+0x2afb950,x.data(),x.size())||x!=want)return false;
        if(!sampler->read(actor+0xe90,&d,8)||!d||!sampler->read(d,&vt,8)||vt!=sampler->base+mod::mulehit::DamageVtable||!sampler->read(d+0x48,&owner,8)||owner!=mod::multitarget::actorEntity(*sampler,actor))return false;
        reinterpret_cast<void(*)(uint64_t)>(sampler->base+0x2afb950)(d);return true;
#else
        (void)actor;return false;
#endif
    }
    // The authority applies a hit to its awake copy (the plan: lowered, never raised, the game's defeat when it is down or out).
    void Runtime::applyHit(uint64_t from,const mod::enemyhit::Hit& h,uint64_t actor,uint64_t now){
        namespace eh=mod::enemyhit;namespace sr=mod::spawnreg;
        const auto v=readVitals(actor);
        if(!v){++hitStat.dropped;note(("ENEMYHIT dropped key "+mod::bosstrap::hexText(h.key)+" from "+std::to_string(from)+" seq "+std::to_string(h.seq)+": the copy is gone or unreadable\n").c_str());return;}
        if((h.flags&eh::FlagNative)&&nativeReplay(from,h,actor,*v,now))return;   // the game's own record: its update does the damage
        static const auto poke=mod::mulegoal::nativePoke();
        const auto p=eh::plan(v->life,v->stamina,h);
        if(p.life!=v->life)poke(actor+sr::ActorLife,&p.life,4);
        if(p.stamina!=v->stamina)poke(actor+sr::ActorStamina,&p.stamina,4);
        // The realized component's own pools (life +0x1ec, the conscious one +0x1f0; research/mule-hits.md): its update writes
        // them over the actor's (live 2026-12-02: 1500 -> 1200 was 1500 again at once).
        {uint64_t d=0,vt=0;float pool[2]{};
         if(sampler->read(actor+0xe90,&d,8)&&d&&sampler->read(d,&vt,8)&&vt==sampler->base+mod::mulehit::DamageVtable&&sampler->read(d+0x1ec,pool,8)&&std::isfinite(pool[0])&&std::isfinite(pool[1])){
            const float life=std::min(pool[0],std::max(pool[0]-h.life,eh::Epsilon)),con=std::min(pool[1],std::max(pool[1]-h.stamina,eh::Epsilon));
            if(life!=pool[0])poke(d+0x1ec,&life,4);
            if(con!=pool[1])poke(d+0x1f0,&con,4);}}
        uint8_t cond=v->cond;
        if(p.defeat&&v->cond==mod::enemies::Up){defeatCopy(h.key,actor,p.kind,now);cond=p.kind;++hitStat.downs;}
        ++hitStat.applied;
        std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"ENEMYHIT applied key "<<mod::bosstrap::hexText(h.key)<<" from "<<from<<" seq "<<h.seq<<" life "<<v->life<<" -> "<<p.life
            <<" stamina "<<v->stamina<<" -> "<<p.stamina<<" cond "<<eh::conditionName(cond)<<"\n";note(o.str().c_str());
        // What was done here is not a hit by this game's porter: what was seen moves with it, and the copies hear the condition.
        auto& seen=hitSeen[h.key];seen={true,p.life,p.stamina,cond};
        hitSpeak.set(h.key,cond,eh::permille(p.life,v->full),eh::permille(p.stamina,v->fullStamina));}
    // A hit by this game's player on its copy of a member (detected, or the lab's): the threat is recorded here at once; on
    // the authority's own copy it is told to the others as threat only; on a puppet it is sent to the authority, and the
    // puppet gets back what only the authority decides.
    void Runtime::localHit(uint64_t key,mod::enemyhit::Hit h,bool mine,const Vitals& v,uint64_t actor,uint64_t now,bool restore){
        namespace eh=mod::enemyhit;namespace sr=mod::spawnreg;
        h.kind=0;   // the damage kind is not read (unknown)
        const bool touched=h.life<=0&&h.stamina<=0&&h.condition==mod::enemies::Up;   // a shove, a contact: no threat; its record still makes the authority's copy stagger
        if(touched&&(mine||!(h.flags&eh::FlagNative)))return;
        if(!touched)trapAuth.threat(key,config.playerId,eh::points(h),now);
        if(mine){eh::Hit t=h;t.flags=uint8_t((t.flags|eh::FlagThreatOnly)&~eh::FlagNative);   // the threat only: no record
            if(hitSend.add(t,now)){++hitStat.threatSaid;
                std::ostringstream o;o<<"ENEMYHIT threat key "<<mod::bosstrap::hexText(key)<<" life "<<h.life<<" stamina "<<h.stamina<<" (the authority's own copy)\n";note(o.str().c_str());}
            return;}
        const auto seq=hitSend.add(h,now);if(!seq)return;
        ++hitStat.said;
        if(!touched){const auto said=hitConds.latest(key,now);hitHold[key]={now+HitHoldMs,said?said->say.rev:uint8_t(0)};}
        {std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"ENEMYHIT said key "<<mod::bosstrap::hexText(key)<<" seq "<<*seq<<" life "<<h.life<<" stamina "<<h.stamina<<" cond "<<eh::conditionName(h.condition)<<"\n";note(o.str().c_str());}
        if(!restore||!actor||!(v.full>0))return;
        float life=v.life+h.life,stamina=v.stamina+h.stamina;   // before the hit: the puppet must not die of it alone, its authority's word counts
        if(const auto said=hitConds.latest(key,now)){life=float(said->say.life)/1000.f*v.full;stamina=float(said->say.stamina)/1000.f*v.fullStamina;}
        life=std::max(life,eh::Epsilon);stamina=std::max(stamina,eh::Epsilon);
        static const auto poke=mod::mulegoal::nativePoke();
        poke(actor+sr::ActorLife,&life,4);poke(actor+sr::ActorStamina,&stamina,4);
        auto& seen=hitSeen[key];seen.life=life;seen.stamina=stamina;}
    void Runtime::runLabHit(const mod::enemyhit::Ask& a,uint64_t now){
        namespace eh=mod::enemyhit;
        const auto t=trapSteerByOwner.find(mod::spawnreg::ownerOfTag(a.tag));
        if(t==trapSteerByOwner.end()){note(("ENEMYHIT refused: no trap with tag "+std::to_string(a.tag)+" here\n").c_str());return;}
        const uint64_t mk=mod::trapsteer::memberKey(t->second.team,t->second.trigger,a.member);
        const auto it=hitActors.find(mk);const auto v=it!=hitActors.end()?readVitals(it->second.actor):std::nullopt;
        if(!v||!trapAuth.find(mk)){note(("ENEMYHIT refused: member "+std::to_string(a.member)+" of tag "+std::to_string(a.tag)+" has no readable copy here\n").c_str());return;}
        eh::Hit h;h.key=mk;h.life=a.life;h.stamina=a.stamina;h.kind=a.kind;h.condition=a.condition;++hitStat.lab;
        if(a.attack>=0){   // `attack HEX`: the game's own record of that attack, at the member, its impulse from this game's porter toward it
            namespace mh=mod::mulehit;mh::MuleHit m;m.attackId=uint16_t(a.attack);m.life=a.life;m.conscious=a.stamina;m.joint=-1;
            std::array<double,3> at{};double dir[3]{0,1,0};
            if(sampler->read(it->second.actor+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0])){
                for(int i=0;i<3;++i)m.pos[i]=at[i];
                if(const auto anchor=anchorNow();anchor.pose.available){double len=0;for(int i=0;i<3;++i){dir[i]=at[i]-anchor.pose.position[i];len+=dir[i]*dir[i];}
                    len=std::sqrt(len);if(len>1e-6)for(double& c:dir)c/=len;else{dir[0]=0;dir[1]=1;dir[2]=0;}}}
            m.normal[2]=1;for(int i=0;i<3;++i)m.impulse[i]=float(dir[i]*3);
            auto nh=mh::toHit(m,mk);nh.condition=a.condition;nh.kind=a.kind;h=nh;}
        const bool mine=trapAuth.mine(mk,config.playerId);
        if(mine)applyHit(config.playerId,h,it->second.actor,now);   // the blow's damage on its own copy
        localHit(mk,h,mine,*v,it->second.actor,now,false);}   // then the path of a detected hit; the lab's blow changed nothing on a puppet to give back
    // ---- Native hits (mulehit.h) ------------------------------------------------------------------------------------------------
    // Which entity is whose, for the wraps on the game's workers: this game's awake copies (record the threat only) and the puppets
    // (reject, copy the porter's blows, silence their swings). The first time there are members the wraps are installed (the pins
    // are checked first; without them the polling of life and stamina stays).
    void Runtime::muleWatch(const std::set<uint64_t>& mineKeys,const std::set<uint64_t>& puppetKeys){
        namespace mh=mod::mulehit;
        if(!sampler)return;
        if(!muleTried&&(!mineKeys.empty()||!puppetKeys.empty()||muleAsked)){muleTried=true;
            mh::install(sampler->base,muleWhy);
            note(mh::installed()?"MULEHIT installed: the damage component's record builder and rejection and the attack modes are wrapped\n"
                :("MULEHIT unavailable ("+muleWhy+"): hits on the copies are found by polling\n").c_str());}
        if(!mh::installed())return;
        std::vector<std::pair<uint64_t,mh::Role>> set;
        for(const auto& [mk,m]:animMine)if(mineKeys.count(mk)&&m.b.entity)set.emplace_back(m.b.entity,mh::Role::Mine);
        for(const auto& [mk,p]:animPuppets)if(puppetKeys.count(mk)&&p.entity)set.emplace_back(p.entity,mh::Role::Puppet);
        if(!mh::watchSet(set))note("MULEHIT the watch table is full: some copies are not watched\n");}
    // What the wraps copied since the last tick, as hits: the local porter's blows on a puppet go to its authority with the record;
    // on this game's awake copy they are threat only. A blow without a source counts when the porter stands within 60 m.
    void Runtime::drainMuleHits(uint64_t now){
        namespace mh=mod::mulehit;namespace eh=mod::enemyhit;
        if(!mh::installed()||!sampler)return;
        std::vector<mh::Captured> got;mh::gate().ring.drain(got);
        if(got.empty())return;
        std::map<uint64_t,uint64_t> keyOf;
        for(const auto& [mk,m]:animMine)if(m.b.entity)keyOf[m.b.entity]=mk;
        for(const auto& [mk,p]:animPuppets)if(p.entity)keyOf[p.entity]=mk;
        const auto anchor=anchorNow();
        for(const auto& c:got){
            const auto it=keyOf.find(c.entity);const auto ha=it!=keyOf.end()?hitActors.find(it->second):hitActors.end();
            if(ha==hitActors.end()){++hitStat.ignored;continue;}
            double metres=-1;
            if(c.who==mh::Who::Unknown&&anchor.pose.available){std::array<double,3> at{};
                if(sampler->read(ha->second.actor+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0]))
                    metres=std::sqrt(std::pow(at[0]-anchor.pose.position[0],2)+std::pow(at[1]-anchor.pose.position[1],2)+std::pow(at[2]-anchor.pose.position[2],2));}
            if(!mh::takes(c.who,metres)){++hitStat.ignored;continue;}
            muleLast.push_back(mh::describe(c)+" member 0x"+mod::bosstrap::hexText(it->second));if(muleLast.size()>5)muleLast.pop_front();
            eh::Hit h=mh::toHit(c.hit,it->second);
            if(!mh::replayable(c.hit.attackId))h.flags=uint8_t(h.flags&~eh::FlagNative);   // vehicle, bola, strand: the amounts and the condition only
            if(!eh::valid(h)){++hitStat.ignored;continue;}
            if(h.flags&eh::FlagNative)++hitStat.nativeSaid;
            localHit(it->second,h,c.role==mh::Role::Mine,Vitals{},ha->second.actor,now,false);}}
    // The authority appends the record to its awake copy's queue; the game's own update then does the damage, the reaction and the
    // down state. False: the path of the pools (the attack is state only, or the copy or the record does not read as expected).
    bool Runtime::nativeReplay(uint64_t from,const mod::enemyhit::Hit& h,uint64_t actor,const Vitals& v,uint64_t now){
        namespace mh=mod::mulehit;
        if(!mh::installed()||!sampler)return false;
        const auto m=mh::fromHit(h);   // the native part and the life amount beside it (replay validates both)
        if(!mh::replayable(m.attackId))return false;
        const uint64_t entity=mod::multitarget::actorEntity(*sampler,actor);
        const uint64_t body=from!=config.playerId&&otherBodies?otherBodies->entity(from):0;   // the sender's body here, when this game shows one
        std::vector<float> quats;int joints=0;if(entity&&readJoints(entity,quats))joints=int(quats.size()/4);
        std::string why;
        if(!entity||!mh::replay(sampler->base,actor,entity,body,m,joints,why)){++hitStat.replayFailed;
            note(("ENEMYHIT replay key "+mod::bosstrap::hexText(h.key)+" seq "+std::to_string(h.seq)+" refused ("+(entity?why:std::string("no entity"))+"): the pools instead\n").c_str());return false;}
        ++hitStat.replayed;++hitStat.applied;hitNative[h.key]={now,v.life,v.stamina};
        std::ostringstream o;o<<"ENEMYHIT replayed key "<<mod::bosstrap::hexText(h.key)<<" from "<<from<<" seq "<<h.seq<<" attack 0x"<<std::hex<<m.attackId<<std::dec<<" joint "<<m.joint
            <<" life "<<v.life<<" stamina "<<v.stamina<<(body?" body":" no body")<<"\n";note(o.str().c_str());
        return true;}
    // The copy's condition is said after the game's update has run on a replayed record: 100 ms, or a change of its pools or state.
    bool Runtime::nativeSettled(uint64_t key,const Vitals& v,uint64_t now){
        const auto it=hitNative.find(key);if(it==hitNative.end())return true;
        if(now-it->second.at>=400||v.life!=it->second.life||v.stamina!=it->second.stamina||v.cond!=mod::enemies::Up){
            std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"ENEMYHIT settled key "<<mod::bosstrap::hexText(key)<<" after "<<(now-it->second.at)<<" ms life "<<it->second.life<<" -> "<<v.life<<" of "<<v.full
                <<" stamina "<<it->second.stamina<<" -> "<<v.stamina<<" of "<<v.fullStamina<<" cond "<<mod::enemyhit::conditionName(v.cond)<<"\n";note(o.str().c_str());
            hitNative.erase(it);return true;}
        return false;}
    void Runtime::runMuleStats(){
        muleAsked=true;if(!muleTried)muleWatch({},{});   // the lab asks: installed now
        namespace mh=mod::mulehit;const auto& g=mh::gate();std::ostringstream o;
        o<<"MULEHIT installed "<<(mh::installed()?"yes":"no")<<(mh::installed()||muleWhy.empty()?"":" why: "+muleWhy)<<" watched "<<g.watch.used()
         <<" builds "<<g.stats.builds<<" captured "<<g.stats.captured<<" rejected "<<g.stats.rejected<<" passed "<<g.stats.passed<<" foreign "<<g.stats.foreign
         <<" duplicates "<<g.stats.duplicates<<" mine "<<g.stats.mine<<" swings_cut "<<g.stats.swings<<" replayed "<<g.stats.replayed<<" replay_failed "<<hitStat.replayFailed
         <<" said_native "<<hitStat.nativeSaid<<" ignored "<<hitStat.ignored<<" ring_pushed "<<g.ring.pushed()<<" ring_dropped "<<g.ring.dropped()<<"\n";
        note(o.str().c_str());
        for(const auto& l:muleLast)note(("MULEHIT last "+l+"\n").c_str());}
    // Who owns what, looked at before any hit of the tick is judged (the ACT payloads are read first): a member that became this game's
    // settles (Receiver::observe) before a retransmitted hit of it reaches the receiver, its condition is no longer heard; one that left says nothing more.
    void Runtime::hitOwnership(uint64_t now){
        const uint64_t self=config.playerId;
        for(const auto& [mk,m]:hitActors){const bool mine=trapAuth.mine(mk,self);const auto it=hitWasMine.find(mk);
            hitRecv.observe(mk,mine,now);
            if(it!=hitWasMine.end()&&!it->second&&mine)hitConds.forget(mk);
            if(it!=hitWasMine.end()&&it->second&&!mine)hitSpeak.forget(mk);
            hitWasMine[mk]=mine;}}
    void Runtime::tickEnemyHits(uint64_t now,std::vector<mod::enemyhit::Hit>& out){
        namespace eh=mod::enemyhit;const uint64_t self=config.playerId;
        drainMuleHits(now);
        // A hand-over: a member that became this game's waits for the old authority's acks (Receiver::gained), its condition
        // is no longer heard; one that left says nothing more.
        hitOwnership(now);
        for(auto it=hitWasMine.begin();it!=hitWasMine.end();){
            if(hitActors.count(it->first)){++it;continue;}
            const uint64_t k=it->first;hitSpeak.forget(k);hitConds.forget(k);hitSeen.erase(k);hitDownAt.erase(k);hitUpWarned.erase(k);hitNative.erase(k);it=hitWasMine.erase(it);}
        // The hits this game has to send; those on a member that is its own now are fed to its own receiver as if from itself.
        for(const auto& h:hitSend.pending(now)){
            if(!(h.flags&eh::FlagThreatOnly)&&trapAuth.mine(h.key,self)){
                for(auto& a:hitRecv.take(self,{h},[this](uint64_t k){return trapAuth.mine(k,config.playerId);},now))hitQueue.push_back(a);}
            else out.push_back(h);}
        for(const auto& a:hitRecv.acks(now))if(a.toPlayer==self&&hitSend.ack(self,a.key,a.seq,[](uint64_t,uint64_t){return true;}))++hitStat.acked;   // this game's own receiver acking its own member's hit
        // The hits heard for members that are this game's.
        auto queued=std::move(hitQueue);hitQueue.clear();
        for(const auto& a:queued){
            if(hitRecv.acknowledged(a.from,a.hit.key,a.hit.seq)){++hitStat.dropped;   // another game applied it (its ack came after this one was queued)
                note(("ENEMYHIT dropped key "+mod::bosstrap::hexText(a.hit.key)+" from "+std::to_string(a.from)+" seq "+std::to_string(a.hit.seq)+": acked by another game meanwhile\n").c_str());continue;}
            if(mod::trapsteer::isBtKey(a.hit.key)){wbtApplyHit(a);continue;}   // a world gazer: its life lowered, the game's destroy at 0
            const auto it=hitActors.find(a.hit.key);
            if(it==hitActors.end()||!trapAuth.mine(a.hit.key,self)){++hitStat.dropped;
                note(("ENEMYHIT dropped key "+mod::bosstrap::hexText(a.hit.key)+" from "+std::to_string(a.from)+" seq "+std::to_string(a.hit.seq)+": no copy of it here\n").c_str());continue;}
            applyHit(a.from,a.hit,it->second.actor,now);}
        auto lab=std::move(labHitQueue);labHitQueue.clear();
        for(const auto& a:lab)runLabHit(a,now);
        // Each copy: a hit by this game's player (detected), the authority's condition said, a puppet's followed.
        for(const auto& [mk,m]:hitActors){
            const auto v=readVitals(m.actor);if(!v)continue;
            const bool mine=trapAuth.mine(mk,self);
            auto& seen=hitSeen[mk];
            if(!mod::mulehit::installed())if(const auto h=eh::detect(seen,mk,v->life,v->stamina,v->cond))localHit(mk,*h,mine,*v,m.actor,now,true);   // the fallback: no wraps
            if(mine){if(!nativeSettled(mk,*v,now))continue;hitSpeak.set(mk,v->cond,eh::permille(v->life,v->full),eh::permille(v->stamina,v->fullStamina));continue;}
            const auto act=hitConds.decide(mk,v->cond,now,hitSend.inFlight(mk));
            if(act.kind==eh::Action::Down){
                const auto d=hitDownAt.find(mk);   // the defeat is queued in the game: not asked again for a while
                if(v->cond==mod::enemies::Up&&(d==hitDownAt.end()||now-d->second>=1500)){hitDownAt[mk]=now;defeatCopy(mk,m.actor,act.down,now);hitSeen[mk].condition=act.down;++hitStat.downs;}}
            else if(act.kind==eh::Action::Up){
                const auto d=hitDownAt.find(mk);   // asked again after a while, as the defeat is
                if(d!=hitDownAt.end()&&now-d->second<1500){}
                else if(recoverCopy(m.actor)){hitDownAt[mk]=now;++hitStat.ups;hitSeen[mk].condition=mod::enemies::Up;
                    note(("ENEMYHIT condition key "+mod::bosstrap::hexText(mk)+" up: the game's recovery\n").c_str());}
                else if(hitUpWarned.insert(mk).second){++hitStat.upsUnsupported;
                    note(("ENEMYHIT condition key "+mod::bosstrap::hexText(mk)+" up: its authority says it stands, the game's recovery is unavailable here (ups_unsupported "+std::to_string(hitStat.upsUnsupported)+")\n").c_str());}}
            else hitUpWarned.erase(mk);}
    }
    // ---- The final pose (enemypose.h): the authority's joints over a puppet's own -------------------------------------
    namespace {
    mod::enemypose::Board& poseBoard(){static mod::enemypose::Board b;return b;}
    void poseApply(uint64_t entity,void* joints,uint32_t room){   // the game's animation workers (posehook.h)
        mod::btprobe::applyPose(entity,joints,room);   // the lab's probe (btprobe.h): a table lookup that finds nothing unless a lab command watches this entity
        thread_local mod::enemypose::Snapshot s;thread_local uint32_t have=0;   // one copy per worker, taken again only when the board's slot was published anew
        if(s.entity!=entity)have=0;
        if(poseBoard().lookup(entity,s,&have)!=mod::enemypose::Board::Find::Yes||s.joints>room)return;
        mod::enemypose::applyTo(static_cast<uint8_t*>(joints),s.joints,s);}
    }
    const Runtime::PoseShape* Runtime::poseShape(uint64_t e){
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        uint64_t m=0,sk=0,joints=0;int32_t k=0,n=0;
        if(!e||!q(e+mod::game::Entity::Model,m)||!m||!sampler->read(m+0x250,&k,4)||k<0||k>1||!q(m+0x190+0x70ull*uint64_t(k),sk)||!sk)return nullptr;
        if(auto it=poseShapes.find(sk);it!=poseShapes.end())return it->second.joints?&it->second:nullptr;
        auto& shape=poseShapes[sk];
        if(!sampler->read(sk+0x20,&n,4)||n<2||n>int32_t(mod::enemypose::JointsMax)||!q(sk+0x28,joints)||!joints)return nullptr;
        std::vector<std::string> names(static_cast<size_t>(n));shape.importance.assign(size_t(n),0);shape.importance[0]=2;   // the root is each game's own
        for(int32_t j=0;j<n;++j){uint64_t at=0;char t[64]{};if(q(joints+0x10ull*uint64_t(j),at)&&sampler->read(at,t,sizeof t-1))names[size_t(j)]=t;
            const auto& x=names[size_t(j)];
            if(x.rfind("MTP_",0)==0)shape.importance[size_t(j)]=2;           // a mount point: no mesh
            else if(x.find("_H_")!=std::string::npos)shape.importance[size_t(j)]=1;   // a finger: when there is room
            if(x.find("Hips")!=std::string::npos&&!shape.hips)shape.hips=uint8_t(j);}
        if(!shape.hips)shape.hips=1;
        shape.layout=mod::enemyanim::layoutHash(names);shape.joints=uint16_t(n);
        poseEnc.setImportance(shape.layout,shape.importance);
        return &shape;}
    void Runtime::poseHear(uint64_t from,const std::vector<uint8_t>& bytes,uint64_t now){
        auto v=mod::enemypose::decodeEntries(bytes.data(),bytes.size());
        if(!v){++poseRefused;return;}
        std::vector<mod::enemypose::Entry> mine;
        for(auto& e:*v){if(trapAuth.of(e.key)!=from){++poseRefused;continue;}poseHeardLayout[e.key]=e.layout;mine.push_back(std::move(e));}
        poseHeardN+=mine.size();if(!mine.empty())posePlay.hear(from,mine,now);}
    // Member -> entity of the copies the pose stream concerns: this game's awake ones (said) or its puppets (written), the MULEs' and
    // the world gazers'.
    std::map<uint64_t,uint64_t> Runtime::poseEntities(bool mine) const{
        std::map<uint64_t,uint64_t> v;
        if(mine){for(const auto& [k,m]:animMine)if(m.b.entity)v[k]=m.b.entity;v.insert(wbtMineEntity.begin(),wbtMineEntity.end());}
        else{for(const auto& [k,p]:animPuppets)if(p.entity)v[k]=p.entity;v.insert(wbtPuppetEntity.begin(),wbtPuppetEntity.end());}
        return v;}
    void Runtime::poseSay(mod::enemyact::Payload& pl,uint64_t now){
        if(!poseOn)return;
        const auto mines=poseEntities(true);if(mines.empty())return;
        std::vector<float> rec;
        for(const auto& [mk,entity]:mines){const auto* shape=poseShape(entity);if(!shape)continue;
            uint64_t md=0,b=0;int32_t k=0;
            if(!sampler->read(entity+mod::game::Entity::Model,&md,8)||!sampler->read(md+0x250,&k,4)||k<0||k>1||!sampler->read(md+0x1a0+0x70ull*uint64_t(k),&b,8)||!b)continue;
            rec.resize(size_t(shape->joints)*12);if(!sampler->read(b,rec.data(),rec.size()*4))continue;
            mod::enemypose::Pose p;p.key=mk;p.layout=shape->layout;p.joints=shape->joints;p.hipsJoint=shape->hips;p.t=uint32_t(now);p.q.resize(shape->joints);
            for(size_t j=0;j<p.q.size();++j)std::memcpy(p.q[j].data(),&rec[12*j],16);
            std::memcpy(p.hips.data(),&rec[12*size_t(shape->hips)+4],12);
            poseEnc.offer(p,now);poseEncKeys.insert(mk);}
        size_t n=0;pl.poses=poseEnc.build(mod::enemyact::poseRoom(pl),now,&n);
        if(!pl.poses.empty()){++poseSaid;poseEntriesSaid+=n;}}
    bool Runtime::restoreHooks(std::string& why){
        bool ok=true;auto fail=[&](const std::string& w){ok=false;if(why.empty())why=w;};
        poseDrop();   // each wrapped entity proven first; one that is not the wrapped one is forgotten, not touched
        for(int i=0;i<200&&!poseLeft.empty();++i){poseRetry(mod::nowMs());if(!poseLeft.empty())std::this_thread::sleep_for(std::chrono::milliseconds(1));}   // a worker holds an entity's lock for the length of a dispatch
        if(!poseLeft.empty())fail("an entity's pose handlers are still wrapped (a worker holds its lock)");
        mod::posehook::callback(nullptr);
        std::string w;
        if(!mod::mulehit::uninstall(w))fail("hit wraps: "+w);
        if(sampler){mod::animmsg::watch({});w.clear();if(!mod::animmsg::uninstall(sampler->base,w))fail("animation message wraps: "+w);
            const auto e=mod::btprobe::uninstallPause(sampler->base);if(!e.empty())fail("knowledge wrap: "+e);}
        if(!mod::wrapguard::drained(200))fail("a wrapped call is still running in this module");
        return ok;}
    bool Runtime::poseProven(const mod::posehook::Attachment& a){
        if(!sampler||!a.actor||!a.entity)return false;
        uint64_t vt=0;if(!sampler->read(a.entity,&vt,8))vt=0;
        return mod::posehook::alive(a,mod::multitarget::actorEntity(*sampler,a.actor),vt);}
    uint64_t Runtime::poseActorOf(uint64_t key){
        if(const auto p=animPuppets.find(key);p!=animPuppets.end())return p->second.actor;
        if(const auto m=animMine.find(key);m!=animMine.end())return m->second.b.actor;
        if(const auto w=wbtInfo.find(key);w!=wbtInfo.end())return w->second.actor;
        return 0;}
    void Runtime::poseLetGo(const mod::posehook::Attachment& a,uint64_t now){
        poseBoard().clear(a.entity);
        if(!sampler)return;
        if(!mod::posehook::detach(sampler->base,a.entity,poseProven(a),uint32_t(now)))poseLeft.push_back(a);}   // its lock was held: tried again
    void Runtime::poseRetry(uint64_t now){
        if(!sampler)return;
        if(!poseLeft.empty())mod::posehook::retry(poseLeft,[this](const mod::posehook::Attachment& a){return poseProven(a);},
            [this,now](const mod::posehook::Attachment& a,bool al){return mod::posehook::detach(sampler->base,a.entity,al,uint32_t(now));});
        mod::posehook::tick(uint32_t(now));}   // slots whose handlers are back for long enough are freed
    void Runtime::poseDrop(){
        const uint64_t now=mod::nowMs();
        for(const auto& [mk,a]:poseAttached)poseLetGo(a,now);
        poseAttached.clear();posePlay.clear();poseShapes.clear();poseHeardLayout.clear();poseEnc=mod::enemypose::Encoder();poseRetry(now);}
    // What the pose maps hold is the current members' only: a member that is gone (killed, released, another world) leaves no
    // encoder state to spend the payload on, no heard pose and no layout.
    void Runtime::poseForget(const std::map<uint64_t,uint64_t>& mines,const std::map<uint64_t,uint64_t>& puppets){
        for(auto it=poseHeardLayout.begin();it!=poseHeardLayout.end();){if(puppets.count(it->first)||mines.count(it->first))++it;else{posePlay.forget(it->first);it=poseHeardLayout.erase(it);}}
        std::vector<uint64_t> stale;
        for(const auto& k:poseEncKeys)if(!mines.count(k))stale.push_back(k);
        for(uint64_t k:stale){poseEnc.forget(k);poseEncKeys.erase(k);}}
    void Runtime::poseTick(uint64_t now){
        const auto puppets=poseEntities(false),mines=poseEntities(true);
        for(auto it=poseAttached.begin();it!=poseAttached.end();){auto p=puppets.find(it->first);
            if(poseOn&&p!=puppets.end()&&p->second==it->second.entity){++it;continue;}
            poseLetGo(it->second,now);it=poseAttached.erase(it);}
        poseRetry(now);
        for(const auto& [mk,e]:mines)posePlay.forget(mk);   // this game's again: what was heard is over
        poseForget(mines,puppets);
        if(!poseOn)return;
        if(!poseTold)mod::posehook::callback(&poseApply);
        for(const auto& [mk,entity]:puppets){if(!entity)continue;
            std::string why;const size_t n=mod::posehook::attach(sampler->base,entity,why);   // each tick: handlers come and go
            if(n){if(!poseTold){poseTold=true;note(("ENEMYPOSE stream: "+std::to_string(n)+" pose handler(s) of a puppet wrapped\n").c_str());}
                auto& at=poseAttached[mk];
                if(at.entity!=entity){at=mod::posehook::Attachment{};at.entity=entity;at.actor=poseActorOf(mk);uint64_t vt=0;if(sampler->read(entity,&vt,8))at.vtable=vt;}}
            else if(why!=poseWhy&&why!="Windows only"){poseWhy=why;note(("ENEMYPOSE stream: a puppet's pose is left to its records: "+why+"\n").c_str());}}}
    void Runtime::poseFrame(uint64_t now){
        if(poseAttached.empty())return;
        // Written through entities the tick bound: nothing while neither the tick nor the gazers' look has seen them lately.
        if(!mod::enemyanim::fresh(now,animTickedAt)&&!mod::enemyanim::fresh(now,wbtTickedAt)){for(const auto& [mk,at]:poseAttached)poseBoard().clear(at.entity);return;}
        std::vector<mod::enemypose::Quat> q;mod::enemypose::Vec3f hips{};float weight=0;std::vector<bool> known;uint8_t hipsJoint=0;
        // The board holds BoardSlots poses: the nearest puppets first, the ones beyond its room are taken off it before the rest publish.
        std::vector<std::pair<double,uint64_t>> order;
        {const auto anchor=anchorNow();
         for(const auto& [mk,at]:poseAttached){double d=1e18;
            if(anchor.pose.available)if(const auto h=animHeard.find(mk);h!=animHeard.end())
                d=std::sqrt(std::pow(h->second.s.at[0]-anchor.pose.position[0],2)+std::pow(h->second.s.at[1]-anchor.pose.position[1],2)+std::pow(h->second.s.at[2]-anchor.pose.position[2],2));
            order.emplace_back(std::isfinite(d)?d:1e18,mk);}
         std::sort(order.begin(),order.end());
         for(size_t i=mod::enemypose::BoardSlots;i<order.size();++i)poseBoard().clear(poseAttached[order[i].second].entity);
         if(order.size()>mod::enemypose::BoardSlots)order.resize(mod::enemypose::BoardSlots);}
        for(const auto& [dist,mk]:order){const uint64_t e=poseAttached[mk].entity;(void)dist;
            const auto* shape=poseShape(e);auto l=poseHeardLayout.find(mk);
            if(!shape||l==poseHeardLayout.end()||l->second!=shape->layout||!posePlay.sample(mk,now,q,hips,weight,&known,&hipsJoint)||q.size()!=shape->joints||weight<=0){
                if(shape&&l!=poseHeardLayout.end()&&l->second!=shape->layout)++poseMismatch;
                poseBoard().clear(e);continue;}
            static mod::enemypose::Snapshot s;s.entity=e;s.joints=shape->joints;s.hipsJoint=hipsJoint;s.weight=weight;s.hips=hips;s.mask={};
            for(size_t j=1;j<q.size();++j)if(known[j])s.set(unsigned(j),q[j]);
            if(poseBoard().publish(e,s))++poseShownN;}}
    // ---- The BT probe (btprobe.h; lab) -----------------------------------------------------------------------------------------
    void Runtime::tickBtProbe(bool gameContext){
        if(!gameContext||!sampler||!config.puppetProbe)return;
        if(!btProbe.active()&&!btProbeBound){btProbeWorld=0;return;}
        const auto a=anchorNow();btProbeInWorld=inWorldNow();btProbeWorld=a.pose.available?a.entity:0;btProbePorterKnown=a.pose.available;
        if(a.pose.available)btProbePorter={a.pose.position[0],a.pose.position[1],a.pose.position[2]};}
    void Runtime::runBtProbe(const mod::btprobe::Command& c,bool gameContext){
        namespace bp=mod::btprobe;
        bp::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();
#ifdef COOP_RELEASE
        g.release=true;
#endif
        if(const char* why=bp::refusal(g);*why){note((std::string("BTPROBE refused: ")+why+"\n").c_str());return;}
        if(!gameContext||!sampler){note("BTPROBE refused: not on the game thread\n");return;}
        if(!btProbeBound){
            try{bp::Native n=bp::native(*sampler);
                n.poseAttach=[this](uint64_t e,std::string& why){mod::posehook::callback(&poseApply);return mod::posehook::attach(sampler->base,e,why);};
                n.poseDetach=[this](uint64_t e,bool alive){if(sampler)mod::posehook::detach(sampler->base,e,alive,uint32_t(mod::nowMs()));};
                n.catcherActor=[this](uint32_t id,uint8_t type){return sampler?mod::bossapi::catcherActor(*sampler,id,type):uint64_t(0);};
                btProbe.bind(n);btProbeBound=true;}
            catch(const std::exception& e){note((std::string("BTPROBE refused: ")+e.what()+"\n").c_str());return;}}
        const auto a=anchorNow();btProbeInWorld=inWorldNow();btProbeWorld=a.pose.available?a.entity:0;btProbePorterKnown=a.pose.available;
        if(a.pose.available)btProbePorter={a.pose.position[0],a.pose.position[1],a.pose.position[2]};
        bp::Frame f;f.s=sampler.get();f.base=sampler->base;f.world=btProbeWorld;f.nowMs=mod::nowMs();f.porter=btProbePorter;f.porterKnown=btProbePorterKnown;f.inWorld=btProbeInWorld;
        for(const auto& line:btProbe.run(c,g,f))note((line+"\n").c_str());}
    // Every game frame on the game thread (mod_game_thread_frame): holds, the copy, the watch and the status lines.
    void Runtime::btProbeFrame(){
        if(!btProbeBound||!sampler||!btProbe.active())return;
        mod::btprobe::Frame f;f.s=sampler.get();f.base=sampler->base;f.world=btProbeWorld;f.nowMs=mod::nowMs();f.porter=btProbePorter;f.porterKnown=btProbePorterKnown;f.inWorld=btProbeInWorld;
        for(const auto& line:btProbe.frame(f))note((line+"\n").c_str());}
    // ---- The interaction-prompt lab (promptlab.h) -------------------------------------------------------------------------------
    // The frame as the verb sees it: the porter entity as the world's identity, the drawn other players' feet in game axes.
    mod::promptlab::Frame Runtime::promptFrame(bool& ok){
        mod::promptlab::Frame f;ok=false;if(!sampler)return f;
        const auto a=anchorNow();f.s=sampler.get();f.base=sampler->base;f.inWorld=inWorldNow()&&a.pose.available;f.world=a.pose.available?a.entity:0;f.porter=a.entity;
        for(const auto& o:othersShown)if(o.visible)f.bodies.push_back({o.render.state.position[0],o.render.state.position[2],o.render.state.position[1]});   // the core's State axes -> game axes (z up)
        ok=true;return f;}
    void Runtime::runPromptLab(const mod::promptlab::Command& c,bool gameContext){
        namespace pl=mod::promptlab;
        pl::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();
#ifdef COOP_RELEASE
        g.release=true;
#endif
        if(const char* why=pl::refusal(g);*why){note((std::string("PROMPT refused: ")+why+"\n").c_str());return;}
        if(!gameContext||!sampler){note("PROMPT refused: not on the game thread\n");return;}
        if(c.verb==pl::Verb::Row){
            stopHandPrompt("prompt lab",mod::nowMs()); // the lab owns the shared hook until its rows are off
            if(!promptRow.bound()){
                try{promptRow.bind(pl::rowHook(*sampler));}
                catch(const std::exception& e){note((std::string("PROMPT refused: ")+e.what()+"\n").c_str());return;}}
            bool ok=false;const auto f=promptFrame(ok);if(!ok){note("PROMPT refused: no game memory reader\n");return;}
            for(const auto& line:promptRow.run(c,f))note((line+"\n").c_str());
            if(c.row==pl::RowMode::Off){
                for(const auto& line:mod::hudrow::rowShutdown())note((line+"\n").c_str());
                promptRow.release();
            }
            return;}
        if(!promptLab.bound()){
            try{promptLab.bind(pl::native(*sampler));}
            catch(const std::exception& e){note((std::string("PROMPT refused: ")+e.what()+"\n").c_str());return;}}
        bool ok=false;const auto f=promptFrame(ok);if(!ok){note("PROMPT refused: no game memory reader\n");return;}
        for(const auto& line:promptLab.run(c,f))note((line+"\n").c_str());}
    // Every tick on the game thread: the follows, and a changed world drops the records.
    void Runtime::tickPromptLab(bool gameContext){
        if(!gameContext||!sampler||!config.puppetProbe||(!promptLab.active()&&!promptRow.active()))return;
        bool ok=false;const auto f=promptFrame(ok);if(!ok)return;
        if(promptLab.active())for(const auto& line:promptLab.frame(f))note((line+"\n").c_str());
        if(promptRow.active())for(const auto& line:promptRow.frame(f))note((line+"\n").c_str());}
    // ---- The native-UI lab (uiprobe.h) ---------------------------------------------------------------------------------------
    // The frame as the probe sees it: the porter entity as the world's identity, and the input device byte the action HUD's
    // producer reads (*(*(P+0x1158)+0x3d10)+5, P the porter's pad operator), when it reads.
    mod::uiprobe::Frame Runtime::uiProbeFrame(){
        mod::uiprobe::Frame f;if(!sampler)return f;
        const auto a=anchorNow();f.s=sampler.get();f.base=sampler->base;f.inWorld=inWorldNow()&&a.pose.available;f.world=a.pose.available?a.entity:0;
        if(a.pose.available)f.position=std::array<double,3>{double(a.pose.position[0]),double(a.pose.position[1]),double(a.pose.position[2])};
        f.now=double(mod::nowMs())/1000.0;
        if(a.entity){std::string why;
            if(const auto A=mod::promptlab::actionObject(*sampler,sampler->base,a.entity,why)){
                uint64_t P=0,D=0,dev=0;uint8_t src=0;namespace hr=mod::hudrow;
                if(sampler->read(*A+mod::promptlab::ActPad,&P,8)&&P&&sampler->read(P+hr::PadInput,&D,8)&&D&&sampler->read(D+hr::InputDevice,&dev,8)&&dev&&
                   sampler->read(dev+hr::InputSourceAt,&src,1))f.device=src;}}
        return f;}
    void Runtime::runUiProbe(const mod::uiprobe::Command& c,bool gameContext){
        namespace up=mod::uiprobe;
        up::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();
#ifdef COOP_RELEASE
        g.release=true;
#endif
        if(const char* why=up::refusal(g);*why){note((std::string("UIPROBE refused: ")+why+"\n").c_str());return;}
        if(!gameContext||!sampler){note("UIPROBE refused: not on the game thread\n");return;}
        if(!uiProbe.bound()){
            try{uiProbe.bind(up::native(*sampler));}
            catch(const std::exception& e){note((std::string("UIPROBE refused: ")+e.what()+"\n").c_str());return;}}
        for(const auto& line:uiProbe.run(c,uiProbeFrame()))note((line+"\n").c_str());}
    // Every tick on the game thread: the timer's seconds, the watches and the scan.
    void Runtime::tickUiProbe(bool gameContext){
        if(!gameContext||!sampler||!config.puppetProbe||!uiProbe.active())return;
        for(const auto& line:uiProbe.frame(uiProbeFrame()))note((line+"\n").c_str());}
    // A member this game stops following: its entity is live (the caller checked), so the pose handlers get their originals back.
    void Runtime::poseRelease(uint64_t key){
        auto it=poseAttached.find(key);if(it==poseAttached.end())return;
        poseLetGo(it->second,mod::nowMs());poseAttached.erase(it);}
    // ---- A MULE that notices a Sam (muleengage.h) ----------------------------------------------------------------------------
    mod::muleengage::State Runtime::engageRead(Engage& e,uint64_t actor){
        namespace me=mod::muleengage;namespace sr=mod::spawnreg;
        me::Fields f;int32_t phase=0;uint32_t life=0;
        if(sampler->read(actor+me::ActorPhase,&phase,4))f.phase=phase;
        if(sampler->read(actor+sr::life::MuleState,&life,4))f.life=int32_t(life);
        if(animBind(e.bind,actor)&&e.bind.manager){
            auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
            uint64_t slots=0;
            if(q(e.bind.manager+0x58,slots)&&slots){
                if(e.manager!=e.bind.manager||e.records!=e.bind.records){   // the indices of the three records, by name, once per manager
                    e.manager=e.bind.manager;e.records=e.bind.records;e.idx[0]=e.idx[1]=e.idx[2]=-1;
                    for(uint32_t i=0;i<e.records;++i){uint64_t nm=0;char t[24]{};if(!q(slots+48ull*i,nm)||!sampler->read(nm,t,sizeof t-1))continue;
                        const std::string s=t;if(s=="Combat")e.idx[0]=int(i);else if(s=="CombatID")e.idx[1]=int(i);else if(s=="Posture_Alert")e.idx[2]=int(i);}}
                auto value=[&](int i)->std::optional<float>{if(i<0)return std::nullopt;uint8_t k=0;uint32_t w=0;
                    if(!sampler->read(slots+48ull*uint64_t(i)+0xd,&k,1)||!sampler->read(slots+48ull*uint64_t(i)+0x20,&w,4))return std::nullopt;
                    if(k==0)return float(w&0xff?1:0);float x=0;std::memcpy(&x,&w,4);return x;};
                f.combat=value(e.idx[0]);f.combatId=value(e.idx[1]);f.postureAlert=value(e.idx[2]);}}
        return me::stateOf(f);}
    std::optional<Runtime::EngageView> Runtime::engageView(uint64_t key) const{
        const auto it=engage.find(key);if(it==engage.end())return std::nullopt;
        const auto& e=it->second;EngageView v;
        const bool live=e.ai!=0&&trapAuth.mine(key,config.playerId);
        v.engaged=mod::muleengage::name(live?e.told:e.said.value_or(mod::muleengage::State::Calm));
        v.noticed=live&&e.sight.noticed()?"yes":"no";v.suspicion=live?e.sight.suspicion():0;
        return v;}
    void Runtime::runLabEngage(const mod::muleengage::Ask& a,uint64_t now){
        namespace me=mod::muleengage;
        if(a.verb==me::Ask::Off||a.verb==me::Ask::On){engageOn=a.verb==me::Ask::On;++engageStat.lab;note(engageOn?"MULEENGAGE sight rule on\n":"MULEENGAGE sight rule off: hits, hand-overs and the lab verbs only\n");return;}
        const auto t=trapSteerByOwner.find(mod::spawnreg::ownerOfTag(a.tag));
        if(t==trapSteerByOwner.end()){note(("MULEENGAGE refused: no trap with tag "+std::to_string(a.tag)+" here\n").c_str());return;}
        const uint64_t mk=mod::trapsteer::memberKey(t->second.team,t->second.trigger,a.member);
        const auto it=engage.find(mk);
        if(it==engage.end()||!it->second.ai||!trapAuth.mine(mk,config.playerId)||!engageApi){
            note(("MULEENGAGE refused: member "+std::to_string(a.member)+" of tag "+std::to_string(a.tag)+" is not awake and this game's"+(engageApi?"":" (the AI calls are unavailable)")+"\n").c_str());return;}
        auto& e=it->second;++engageStat.lab;
        if(a.verb==me::Ask::Calm){const auto why=engageApi->calm(e.ai,e.actor);e.sight.calm();e.keeper.reset();++engageStat.wakeCalm;
            note(("MULEENGAGE lab calm member "+std::to_string(a.member)+" of tag "+std::to_string(a.tag)+(why.empty()?": calm reset":": refused: "+why)+"\n").c_str());return;}
        const auto anchor=anchorNow();
        if(!anchor.entity||!anchor.pose.available){note("MULEENGAGE refused: the porter's place is not read\n");return;}
        const auto p=mod::puppet::transform(anchor.pose).position;
        const auto why=engageApi->inject(e.ai,{p[0],p[1],p[2]});
        if(why.empty()){e.sight.notice(now);e.keeper.kick(now);++engageStat.injected;}else ++engageStat.refused;
        note(("MULEENGAGE lab notice member "+std::to_string(a.member)+" of tag "+std::to_string(a.tag)+(why.empty()?": injected":": refused: "+why)+"\n").c_str());}
    void Runtime::tickEngage(uint64_t now){
        namespace me=mod::muleengage;namespace sp=mod::spawners;namespace mg=mod::mulegoal;
        if(!sampler||(!spawnRegReady&&!config.groupEnemyAuthority)||now<engageAt)return;engageAt=now+EngageEveryMs;
        if(!engageTried){engageTried=true;try{engageApi=me::native(*sampler);}catch(const std::exception& x){note((std::string("MULEENGAGE unavailable: ")+x.what()+"\n").c_str());}}
        auto lab=std::move(labEngageQueue);labEngageQueue.clear();
        for(const auto& a:lab)runLabEngage(a,now);
        const auto anchor=anchorNow();const bool porterOk=anchor.entity&&anchor.pose.available;
        me::Vec3 porter{};if(porterOk){const auto p=mod::puppet::transform(anchor.pose).position;porter={p[0],p[1],p[2]};}
        me::PorterState ps;
        {const auto& l=cache.local;const double speed=std::hypot(l.velocity[0],l.velocity[2]);
         ps.crouching=(l.flags&ds::Crouch)!=0;ps.inVehicle=(l.flags&ds::Vehicle)!=0;ps.moving=speed>0.3;ps.fast=(l.flags&ds::Sprint)!=0||speed>3.5;ps.down=!ownAble();}
        const uint64_t self=config.playerId;std::set<uint64_t> seen;
        const auto ground=groundFn();
        eachAuthMember(now,false,[&](const AuthMember& am){
                auto& w=*am.w;const std::optional<uint64_t> mk=am.key;
                const std::string aware=am.g?am.g->p.options.get("aware"):std::string("normal"),target=am.g?am.g->p.options.get("target"):std::string();
                seen.insert(*mk);
                auto& e=engage[*mk];
                if(e.actor!=w.actor){e=Engage{};e.actor=w.actor;e.wakes=w.wakes;}
                if(!trapAuth.mine(*mk,self)||w.puppet){   // another game's: remember what its authority says of it
                    if(const auto h=hitConds.latest(*mk,now)){e.said=me::fromByte(h->say.engaged);e.saidAt=now;}
                    e.sight.calm();e.keeper.reset();e.native=e.told=me::State::Calm;e.ai=0;return;}
                if(w.slept)return;   // leashGroups wakes it
                if(w.asleep){e.wasAsleep=true;return;}   // aware=calm until woken, target=none always
                const auto v=readVitals(w.actor);
                if(!v||v->cond!=mod::enemies::Up){e.sight.calm();e.keeper.reset();e.native=e.told=me::State::Calm;hitSpeak.engaged(*mk,uint8_t(me::State::Calm));return;}   // down: nothing to engage
                const auto chain=mg::read(*sampler,sampler->base,w.actor);
                if(!chain.agree()||!chain.ai||!*chain.ai||!chain.aiVtable||*chain.aiVtable!=sampler->base+mg::AiVtable){++engageStat.skipped;e.ai=0;return;}
                e.ai=*chain.ai;
                me::Options o;o.sees=engageOn&&aware!="calm"&&target!="none"&&!am.world;   // a world MULE perceives natively: only hits, hand-overs and the lab notice
                o.alert=aware=="alert";e.sight.options(o);
                auto tell=[&](const char* what){note(("MULEENGAGE "+am.tag+": "+what+"\n").c_str());};
                const double threat=trapAuth.threatOf(*mk,self,now);
                // A hand-over (leashGroups woke it): fight on when its old authority fought or the claim came by a hit of this Sam;
                // else a calm start (what survived the sleep is removed).
                if(w.wakes!=e.wakes){e.wakes=w.wakes;
                    const bool byThreat=threat>=mod::authority::ThreatMin;
                    const auto said=e.said&&now>=e.saidAt&&now-e.saidAt<=10000?e.said:std::nullopt;
                    if(me::atWake(said,byThreat)==me::AtWake::Noticed){e.sight.notice(now);e.keeper.kick(now);++engageStat.wakeNoticed;++e.noticed;
                        tell((std::string("woken, noticed at once (")+(byThreat?"a hit by this Sam":said?me::name(*said):"")+(byThreat&&said?std::string(", it was ")+me::name(*said):std::string())+")").c_str());}
                    else{if(engageApi&&!am.world){const auto why=engageApi->calm(e.ai,w.actor);if(!why.empty())tell(("calm reset refused: "+why).c_str());}   // a world MULE keeps what its camp made of it
                        e.sight.calm();e.keeper.reset();++engageStat.wakeCalm;tell(am.world?"woken calm (its old authority said calm or nothing): its camp's own state kept":"woken calm (its old authority said calm or nothing): the notice store cleared");}
                    e.said.reset();e.threat=threat;e.threatAt=now;e.wasAsleep=false;}
                // A hit by this porter: his threat against it rose beyond what the old score had decayed to.
                const double expected=e.threat*std::pow(0.5,double(now>=e.threatAt?now-e.threatAt:0)/double(mod::authority::ThreatHalfMs));
                const bool hit=threat>expected+0.05;e.threat=threat;e.threatAt=now;if(hit)++engageStat.hits;
                // An aware=calm member woken by a hit or the porter inside move.engage has noticed him.
                if(e.wasAsleep){e.wasAsleep=false;if(e.sight.notice(now)==me::Event::Noticed){++e.noticed;++engageStat.noticed;tell("woken by a hit or the porter: noticed");}}
                me::Event ev=me::Event::None;
                if(porterOk){
                    me::Input in;std::array<double,3> at{};std::array<float,9> rot{};
                    if(sampler->read(w.actor+sp::ActorPosition,at.data(),24)&&sampler->read(w.actor+sp::ActorPosition+0x18,rot.data(),36)&&std::isfinite(at[0])){
                        in.member={at[0],at[1],at[2]};in.porter=porter;in.heading=mod::enemyposes::heading(rot);in.porterState=ps;in.hit=hit;
                        if(o.sees&&me::stimulus(in).seen){const auto blocked=me::terrainBlocks(ground,in.member,in.porter);if(blocked)in.lineOfSight=!*blocked;}   // terrain only; unknown: clear
                        ev=e.sight.step(in,now);}}
                if(ev==me::Event::Noticed){++e.noticed;++engageStat.noticed;
                    std::ostringstream x;x<<std::fixed<<std::setprecision(2)<<"noticed him ("<<(hit?"a hit":o.alert?"aware=alert":"seen or heard")<<", suspicion "<<e.sight.suspicion()<<")";tell(x.str().c_str());}
                else if(ev==me::Event::Lost){++engageStat.lost;tell("lost him (not seen or heard beyond 60 m for 20 s)");}
                e.native=engageRead(e,w.actor);
                if(engageApi&&e.keeper.due(e.sight.noticed(),e.native,now)){
                    const auto why=engageApi->inject(e.ai,porter);
                    if(why.empty()){++e.injected;++engageStat.injected;}
                    else if(engageStat.refused++%50==0)tell(("notice refused: "+why).c_str());}
                e.told=e.native!=me::State::Calm?e.native:e.sight.noticed()?me::State::Suspicious:me::State::Calm;
                hitSpeak.engaged(*mk,uint8_t(e.told));});
        for(auto it=engage.begin();it!=engage.end();)if(!seen.count(it->first))it=engage.erase(it);else ++it;
        if((engageStat.noticed||engageStat.injected||engageStat.wakeNoticed||engageStat.wakeCalm||engageStat.lab)&&now>=engageNoteAt){engageNoteAt=now+10000;
            note(("MULEENGAGE members "+std::to_string(engage.size())+" noticed "+std::to_string(engageStat.noticed)+" lost "+std::to_string(engageStat.lost)+" injected "+std::to_string(engageStat.injected)
                +" refused "+std::to_string(engageStat.refused)+" hits "+std::to_string(engageStat.hits)+" wake_noticed "+std::to_string(engageStat.wakeNoticed)+" wake_calm "+std::to_string(engageStat.wakeCalm)
                +" skipped "+std::to_string(engageStat.skipped)+" sight "+(engageOn?"on":"off")+"\n").c_str());}
    }
    void Runtime::tickEnemyAnim(uint64_t now){
        namespace ea=mod::enemyanim;namespace bc=ds::broadcast;namespace sp=mod::spawners;
        if(!crowd||!sampler||(!spawnRegReady&&!config.groupEnemyAuthority)){animDrop();animWorld=0;animTickedAt=0;return;}
        auto& client=crowd->client();
        // What was heard: a member's sample is taken from its authority only.
        hitOwnership(now);   // before any hit of the payloads below is judged
        std::vector<mod::authority::Sam> hitSams;bool hitSamsRead=false;
        for(auto& n:client.takeActs()){
            std::optional<mod::enemyact::Payload> d;try{d=mod::enemyact::decodeAct(n.payload.data(),n.payload.size());}catch(const std::exception&){}   // the container, or a legacy plain animation payload
            if(!d){++animRefused;continue;}
            if(d->able>=0)ableHeard[n.player]={d->able==1,now};
            const auto fromAuthority=[this,now](uint64_t from,uint64_t key){return hitFromAuthority(from,key,now);};
            if(!d->hits.empty()){
                hitStat.heard+=d->hits.size();
                // The sender, the member and the place of each hit (enemyhit.h Admission); a hit of a stranger or one beyond reach is neither applied nor counted as a threat.
                const auto originOf=[&](uint64_t key){mod::enemyhit::Origin o;
                    if(crowd)o.nearby=crowd->client().nearby().count(n.player)!=0;
                    const auto roster=rosterIds();o.known=roster.count(n.player)!=0||o.nearby;
                    if(!hitSamsRead){hitSams=liveSams();hitSamsRead=true;}
                    std::array<double,3> from{};bool placed=false;
                    for(const auto& s:hitSams)if(s.player==n.player&&(s.at[0]!=0||s.at[1]!=0||s.at[2]!=0)&&std::isfinite(s.at[0])){from={s.at[0],s.at[1],s.at[2]};placed=true;o.known=true;}
                    std::array<double,3> at{};bool where=false;
                    if(const auto ha=hitActors.find(key);ha!=hitActors.end())where=sampler&&sampler->read(ha->second.actor+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0]);
                    else if(const auto wi=wbtInfo.find(key);wi!=wbtInfo.end()){at=wi->second.at;where=std::isfinite(at[0]);}
                    if(placed&&where){o.placeKnown=true;o.metres=std::sqrt(std::pow(at[0]-from[0],2)+std::pow(at[1]-from[1],2)+std::pow(at[2]-from[2],2));}
                    return o;};
                std::vector<mod::enemyhit::Hit> screened;
                for(const auto& h:d->hits){if(hitAdmit.screen(h,originOf(h.key))==mod::enemyhit::Refused::None)screened.push_back(h);else ++hitScreened;}
                for(const auto& w:hitRecv.witness(n.player,screened,now)){   // the threat is every game's, whether or not the member is its own
                    ++hitStat.witnessed;if(w.hit.life>0||w.hit.stamina>0||w.hit.condition!=mod::enemies::Up)trapAuth.threat(w.hit.key,n.player,mod::enemyhit::points(w.hit),now);}
                const auto admit=[&](const mod::enemyhit::Hit& h){const auto r=hitAdmit.admit(n.player,h,originOf(h.key),now);
                    if(r==mod::enemyhit::Refused::None)return true;
                    if(++hitRefusedLogged<=10||hitRefusedLogged%100==0)note(("ENEMYHIT refused key "+mod::bosstrap::hexText(h.key)+" from "+std::to_string(n.player)+" seq "+std::to_string(h.seq)+": "+mod::enemyhit::name(r)+" ("+std::to_string(hitRefusedLogged)+" so far)\n").c_str());
                    return false;};
                for(auto& a:hitRecv.take(n.player,d->hits,[this](uint64_t k){return trapAuth.mine(k,config.playerId);},now,admit))hitQueue.push_back(a);}
            if(!d->acks.empty()){hitRecv.heard(n.player,d->acks,fromAuthority,[this,rosterNow=rosterIds()](uint64_t id){return id==config.playerId||rosterNow.count(id)!=0;},now);
                for(const auto& a:d->acks)if(a.toPlayer==config.playerId&&hitSend.ack(n.player,a.key,a.seq,fromAuthority))++hitStat.acked;}
            if(!d->poses.empty())poseHear(n.player,d->poses,now);
            for(const auto& y:d->says)if(y.condition!=mod::enemies::Up&&trapAuth.mine(y.key,config.playerId)&&trapAuth.justLeft(y.key,n.player,now,LeftMs)){
                // It fell there as it changed hands: this game's copy falls too (its own word from now on).
                if(const auto m=hitActors.find(y.key);m!=hitActors.end())if(const auto v=readVitals(m->second.actor);v&&v->cond==mod::enemies::Up){
                    const auto dn=hitDownAt.find(y.key);if(dn==hitDownAt.end()||now-dn->second>=1500){hitDownAt[y.key]=now;defeatCopy(y.key,m->second.actor,y.condition,now);++hitStat.downs;}}}
            if(!d->says.empty())hitConds.hear(n.player,d->says,[this](uint64_t k){return trapAuth.of(k);},now);
            for(const auto& s:d->anim){const uint64_t bare=s.key&~mod::authority::EpochMask;
                if(trapAuth.of(bare)!=n.player){++animRefused;continue;}
                auto& h=animHeard[bare];
                h.two=h.from==n.player&&h.at&&now-h.at<=AnimStaleMs;if(h.two){h.prev=h.s;h.prevAt=h.at;}
                h.s=s;h.from=n.player;h.at=now;h.pulsed=false;h.shotsTaken=false;++animHeardN;}}
        for(auto it=animHeard.begin();it!=animHeard.end();)if(now>it->second.at+10*AnimStaleMs)it=animHeard.erase(it);else ++it;
        if(now<animTickAt)return;animTickAt=now+bc::ActEveryMs;
        // A new world (the porter is another entity, or none is readable) frees every actor, entity and manager the bindings
        // keep: they are dropped, not read, and made again from the registry.
        {const auto porter=anchorNow();const uint64_t world=porter.pose.available?porter.entity:0;
         if(world!=animWorld){if(animWorld&&(!animMine.empty()||!animPuppets.empty()))note("ENEMYANIM the world changed: bindings dropped\n");animDrop();animWorld=world;}
         if(!world){animTickedAt=0;return;}}
        animTickedAt=now;
        // Whose is each member: this game's awake copies are said, the others are puppets.
        std::set<uint64_t> mineKeys,puppetKeys;hitActors.clear();
        eachAuthMember(now,true,[&](const AuthMember& a){const auto& w=*a.w;
            const uint64_t holder=trapAuth.of(a.key);
            if(a.world&&!holder)return;   // a world MULE no Sam is near: native in every game, nothing of it is shared
            hitActors[a.key]={w.actor,w.puppet};
            if(trapAuth.mine(a.key,config.playerId)){if(w.slept||w.puppet)return;
                auto& m=animMine[a.key];const uint64_t was=m.b.manager;
                if(!animBind(m.b,w.actor))return;
                if(m.b.manager!=was)m.gather.reset();
                mineKeys.insert(a.key);}
            else if(w.puppet){if(animBind(animPuppets[a.key],w.actor))puppetKeys.insert(a.key);}});
        for(auto it=animMine.begin();it!=animMine.end();)if(!mineKeys.count(it->first))it=animMine.erase(it);else ++it;
        // The network events (messages, forced states) of this game's awake copies are recorded by the vtable wraps.
        if(!animMsgTried&&!animMine.empty()){animMsgTried=true;std::string why;
            note(mod::animmsg::install(sampler->base,why)?"ENEMYANIM network events: the animation manager's message and state slots wrapped\n":("ENEMYANIM network events unavailable: "+why+"\n").c_str());}
        {std::set<uint64_t> managers;for(const auto& [mk,m]:animMine)if(m.b.manager)managers.insert(m.b.manager);mod::animmsg::watch(managers);}
        for(auto it=animPuppets.begin();it!=animPuppets.end();)if(!puppetKeys.count(it->first))it=animPuppets.erase(it);else ++it;
        poseTick(now);
        muleWatch(mineKeys,puppetKeys);
        // Hits on the copies (applied, detected, conditions followed): the hits to send now.
        wbtHits(now);
        std::vector<mod::enemyhit::Hit> hitsOut;tickEnemyHits(now,hitsOut);
        tickEngage(now);
        // Said: every awake copy's latest controls, its place and heading, and the hits, acks, conditions and able of this game.
        if(!client.nearby().empty()){
            std::vector<ea::Sample> out;
            for(auto& [mk,m]:animMine){if(!m.gather.ready())continue;
                std::array<double,3> at{};std::array<float,9> rot{};
                if(!sampler->read(m.b.actor+sp::ActorPosition,at.data(),24)||!sampler->read(m.b.actor+sp::ActorPosition+0x18,rot.data(),36)||!std::isfinite(at[0]))continue;
                const auto* e=trapAuth.find(mk);
                auto sample=m.gather.take(mod::authority::withEpoch(mk,e?e->epoch:0),at,mod::enemyposes::heading(rot),m.b.layout);
                // The aim and weapon state outside the records (blocks, raw bytes; world points are the same in every game).
                auto block=[&](uint8_t id,uint64_t at,size_t n)->std::vector<uint8_t>*{std::vector<uint8_t> v(n);if(!at||!sampler->read(at,v.data(),n))return nullptr;
                    sample.blocks.push_back({id,std::move(v)});return &sample.blocks.back().bytes;};
                if(m.b.aimBody){block(BlockAim,m.b.aimBody+AimBlock,AimBlockBytes);block(BlockAimType,m.b.aimBody+AimType,8);block(BlockAimFlags,m.b.aimBody+AimFlags,1);}
                if(m.b.weapon)if(auto* w=block(BlockWeapon,m.b.weapon+WeaponTarget,WeaponTargetBytes)){
                    uint32_t id=0,none=0;std::memcpy(&id,w->data()+(WeaponTargetId-WeaponTarget),4);
                    if(sampler->read(sampler->base+0x4af1150,&none,4)&&id!=none&&m.b.aimBody){   // an entity: its id means nothing elsewhere; the AI's aim point instead
                        sampler->read(m.b.aimBody+AimBlock,w->data(),24);std::memcpy(w->data()+(WeaponTargetId-WeaponTarget),&none,4);}}
                if(m.shots){std::vector<uint8_t> v(19);v[0]=m.shotAimed?1:0;const uint16_t n=uint16_t(std::min<uint32_t>(m.shots,0xffff));std::memcpy(v.data()+1,&n,2);
                    std::memcpy(v.data()+3,m.shotAim.data(),16);sample.blocks.push_back({BlockShots,std::move(v)});animShotsSaid+=m.shots;m.shots=0;}
                if(auto ev=mod::animmsg::take(m.b.manager);!ev.empty()){animEventsSaid+=ev.size();sample.blocks.push_back({BlockEvents,mod::animmsg::encode(ev)});}
                animBlocksSaid+=sample.blocks.size();out.push_back(std::move(sample));}
            wbtSay(out);
            mod::enemyact::Payload pl;pl.anim=std::move(out);pl.hits=std::move(hitsOut);pl.acks=hitRecv.acks(now);
            pl.says=hitSpeak.due(now);
            {const bool flagsAble=mod::authority::ableOfFlags(cache.local.flags),own=ownAble();
             if(own!=flagsAble)ableTailUntil=now+1500;   // what the flags do not say (a lab override, loading): said, and for a while after it ends
             if(own!=flagsAble||now<ableTailUntil)pl.able=own?1:0;}
            poseSay(pl,now);
            if(!pl.anim.empty()||!pl.hits.empty()||!pl.acks.empty()||!pl.says.empty()||pl.able>=0||!pl.poses.empty()){std::vector<uint8_t> payload;
                try{payload=mod::enemyact::encodeAct(pl);}catch(const std::exception& x){note((std::string("ENEMYANIM not said: ")+x.what()+"\n").c_str());}
                if(!payload.empty()&&client.act(payload.data(),payload.size(),now))++animSent;}}
        if(config.puppetProbe&&!cargoCommand.empty()&&now>=animDumpAt&&(!animMine.empty()||!animPuppets.empty())){animDumpAt=now+200;
            // With 9 members these lines were 200 KB/s: the two copies nearest this porter, unless `enemyanim dump all`.
            std::set<uint64_t> dumpKeys;
            {std::vector<std::pair<double,uint64_t>> byDistance;const auto at0=anchorNow();
             auto add=[&](uint64_t mk,uint64_t actor){double d=0;if(at0.pose.available)if(const auto a=actorAt(actor)){const auto p0=mod::puppet::transform(at0.pose).position;d=std::hypot((*a)[0]-p0[0],(*a)[1]-p0[1],(*a)[2]-p0[2]);}byDistance.push_back({d,mk});};
             for(const auto& [mk,m]:animMine)add(mk,m.b.actor);for(const auto& [mk,p]:animPuppets)add(mk,p.actor);
             std::sort(byDistance.begin(),byDistance.end());
             for(size_t i=0;i<byDistance.size()&&(animDumpAll||i<2);++i)dumpKeys.insert(byDistance[i].second);}
            std::vector<float> qs;
            auto dump=[&](uint64_t mk,uint64_t e,const char* role){if(!readJoints(e,qs))return;std::ostringstream o;o<<std::fixed<<std::setprecision(3)
                <<"ENEMYPOSE key 0x"<<std::hex<<mk<<std::dec<<" "<<role<<" t "<<now<<" joints "<<qs.size()/4<<" q";for(float f:qs)o<<" "<<f;o<<"\n";note(o.str().c_str());};
            for(const auto& [mk,m]:animMine)if(dumpKeys.count(mk))dump(mk,m.b.entity,"mine");
            for(const auto& [mk,p]:animPuppets)if(dumpKeys.count(mk))dump(mk,p.entity,"puppet");
            // ENEMYREC: each copy's nonzero records (index:kind:value words), to diff the games record by record.
            auto recs=[&](uint64_t mk,const AnimBind& b,const char* role){uint64_t slots=0;uint32_t n=0;
                if(!b.manager||!sampler->read(b.manager+0x50,&n,4)||n!=b.records||!sampler->read(b.manager+0x58,&slots,8)||!slots)return;
                std::vector<uint8_t> blk(size_t(n)*48);if(!sampler->read(slots,blk.data(),blk.size()))return;
                std::ostringstream o;o<<"ENEMYREC key 0x"<<std::hex<<mk<<" "<<role<<" t "<<std::dec<<now<<" r";
                for(uint32_t i=0;i<n;++i){const uint8_t k=blk[48*size_t(i)+0xd];uint32_t w[4];std::memcpy(w,blk.data()+48*size_t(i)+0x20,16);
                    const unsigned nw=k==3?4:k==2?3:1;bool z=true;for(unsigned j=0;j<nw;++j)if(k==0?(w[0]&0xff)!=0:w[j]!=0)z=false;if(z)continue;
                    o<<" "<<i<<":"<<unsigned(k);for(unsigned j=0;j<nw;++j)o<<":"<<std::hex<<(k==0?(w[0]&0xff):w[j])<<std::dec;}
                o<<"\n";note(o.str().c_str());};
            for(const auto& [mk,m]:animMine)if(dumpKeys.count(mk))recs(mk,m.b,"mine");
            for(const auto& [mk,p]:animPuppets)if(dumpKeys.count(mk))recs(mk,p,"puppet");
            auto look=[&](uint64_t mk,uint64_t e,const char* role){enemyDescribe(mk,e,role);const uint64_t c=lookAtOf(e);if(!c)return;
                std::array<uint8_t,0x318> bytes{};if(!sampler->read(c,bytes.data(),bytes.size()))return;
                std::ostringstream o;o<<"ENEMYLOOK key 0x"<<std::hex<<mk<<" "<<role<<" comp "<<c<<" bytes ";
                for(size_t i=0x50;i<bytes.size();++i)o<<std::setw(2)<<std::setfill('0')<<unsigned(bytes[i]);o<<std::dec<<"\n";note(o.str().c_str());};
            for(const auto& [mk,m]:animMine)if(dumpKeys.count(mk))look(mk,m.b.entity,"mine");
            for(const auto& [mk,p]:animPuppets)if(dumpKeys.count(mk))look(mk,p.entity,"puppet");
            // ENEMYWPN: the weapon's active handler (comp+0x270, as an offset into comp), the weapon state's flags W+0x450, and
            // the IK component's (vtable image+0x3dc97f8) right-arm mode +0x4d0, enables +0x664..+0x66b, +0xd68, quat +0x530.
            auto wpn=[&](uint64_t mk,const AnimBind& b,const char* role){if(!b.weapon)return;
                uint64_t h=0;uint32_t f=0;const uint64_t W=weaponState(b.weapon);sampler->read(b.weapon+0x270,&h,8);if(W)sampler->read(W+0x450,&f,4);
                uint64_t ik=0;{uint32_t n=0;uint64_t list=0;if(sampler->read(b.entity+mod::game::Entity::ComponentCount,&n,4)&&n<=4096&&sampler->read(b.entity+mod::game::Entity::Components,&list,8))
                    for(uint32_t i=0;i<n&&!ik;++i){uint64_t c=0,v=0;if(sampler->read(list+8*i,&c,8)&&c&&sampler->read(c,&v,8)&&v==sampler->base+0x3dc97f8)ik=c;}}
                std::ostringstream o;o<<"ENEMYWPN key 0x"<<std::hex<<mk<<" "<<role<<" handler "<<(h?h-b.weapon:0)<<" wflags "<<f;
                if(ik){uint32_t mode=0;uint8_t en[8]{};uint32_t d68=0;float qt[4]{};sampler->read(ik+0x4d0,&mode,4);sampler->read(ik+0x664,en,8);sampler->read(ik+0xd68,&d68,4);sampler->read(ik+0x530,qt,16);
                    o<<" ik_mode "<<mode<<" ik_en";for(auto e:en)o<<" "<<unsigned(e);o<<" ik_d68 "<<d68<<std::dec<<std::setprecision(3)<<" ik_q "<<qt[0]<<" "<<qt[1]<<" "<<qt[2]<<" "<<qt[3];}
                o<<"\n";note(o.str().c_str());};
            for(const auto& [mk,m]:animMine)if(dumpKeys.count(mk))wpn(mk,m.b,"mine");
            for(const auto& [mk,p]:animPuppets)if(dumpKeys.count(mk))wpn(mk,p,"puppet");}
        if((animSent||animHeardN||hitStat.said||hitStat.heard||hitStat.threatSaid)&&now>=animNoteAt){animNoteAt=now+10000;std::ostringstream o;
            o<<"ENEMYANIM mine "<<animMine.size()<<" puppets "<<animPuppets.size()<<" said "<<animSent<<" heard "<<animHeardN<<" refused "<<animRefused
             <<" writes "<<animOps<<" places "<<animPlaces<<" layout_mismatch "<<animMismatch<<" stale "<<animStale<<" revoked "<<animRevoked<<" blocks_said "<<animBlocksSaid<<" blocks_written "<<animBlocksWritten<<" shots_said "<<animShotsSaid<<" shots_fired "<<animShotsFired<<" shots_refused "<<animShotsRefused<<" events_said "<<animEventsSaid<<" events_replayed "<<animEventsReplayed<<" events_recorded "<<mod::animmsg::recorded()<<" poses_said "<<poseEntriesSaid<<" poses_heard "<<poseHeardN<<" poses_published "<<poseShownN<<" poses_refused "<<poseRefused<<" poses_mismatch "<<poseMismatch<<" pose_puppets "<<poseAttached.size()<<" pose_calls "<<mod::posehook::stats().calls.load()<<" pose_given "<<mod::posehook::stats().given.load()<<" pose_bad "<<mod::posehook::stats().bad.load()<<" pose_lost "<<mod::posehook::stats().lost.load()<<"\n";note(o.str().c_str());
            std::ostringstream h;h<<"ENEMYHIT said "<<hitStat.said<<" heard "<<hitStat.heard<<" applied "<<hitStat.applied<<" acked "<<hitStat.acked<<" dropped "<<hitStat.dropped
             <<" threat_said "<<hitStat.threatSaid<<" witnessed "<<hitStat.witnessed<<" downs "<<hitStat.downs<<" ups "<<hitStat.ups<<" ups_unsupported "<<hitStat.upsUnsupported<<" lab "<<hitStat.lab
             <<" replayed "<<hitStat.replayed<<" replay_failed "<<hitStat.replayFailed<<" native_said "<<hitStat.nativeSaid<<" pending "<<hitSend.size()<<" refused "<<hitAdmit.counters().refused()<<" screened "<<hitScreened<<" auth_refused "<<authRefused<<" settling "<<hitRecv.counters().settling<<" not_mine "<<hitRecv.counters().notMine<<" duplicates "<<hitRecv.counters().duplicates<<"\n";note(h.str().c_str());}
    }
    // Where a copy goes: between the last two samples of its authority, one sample interval behind the newest.
    void Runtime::animPlaceAt(const AnimHeard& H,uint64_t now,std::array<double,3>& at,double& heading){
        heading=H.s.heading;at=H.s.at;
        if(H.two&&H.at>H.prevAt){const double t=std::clamp(double(now-H.at)/double(H.at-H.prevAt),0.0,1.0);
            for(int c=0;c<3;++c)at[size_t(c)]=H.prev.at[size_t(c)]+(H.s.at[size_t(c)]-H.prev.at[size_t(c)])*t;
            double d=std::remainder(H.s.heading-H.prev.heading,2*3.14159265358979);heading=H.prev.heading+d*t;}}
    void Runtime::enemyAnimFrame(){
        namespace ea=mod::enemyanim;
        if(sampler&&!wbtPuppetEntity.empty())wbtFrame(mod::nowMs());   // the world gazers' puppets: placed every frame
        if(!sampler)return;
        if(animMine.empty()&&animPuppets.empty()){if(!poseAttached.empty())poseFrame(mod::nowMs());return;}   // only world gazers: their final poses still go out
        const uint64_t now=mod::nowMs();
        // Everything below writes through pointers the tick bound: nothing while the tick has not seen them lately (a
        // world that went), and each binding is read again below before it is used.
        if(!ea::fresh(now,animTickedAt))return;
        for(auto& [mk,m]:animMine)if(!animFrameBound(m.b,now)){m.b=AnimBind{};++animRevoked;}
        // A record (48 bytes): its type at +0xd (0 bool, 1 float, 2 vec3, 3 vec4), its value at +0x20 (16 bytes).
        std::vector<ea::Record> raw;std::vector<uint8_t> block;
        auto readRaw=[&](const AnimBind& b)->bool{uint64_t slots=0;uint32_t n=0;
            if(!b.manager||!sampler->read(b.manager+0x50,&n,4)||n!=b.records||!sampler->read(b.manager+0x58,&slots,8)||!slots)return false;
            block.resize(size_t(n)*48);if(!sampler->read(slots,block.data(),block.size()))return false;
            raw.resize(n);for(uint32_t i=0;i<n;++i){raw[i].kind=ea::Kind(block[48*size_t(i)+0xd]);std::memcpy(raw[i].raw.data(),block.data()+48*size_t(i)+0x20,16);}
            return true;};
        for(auto& [mk,m]:animMine)if(readRaw(m.b)){for(size_t i=0;i<raw.size()&&i<m.b.skip.size();++i)if(m.b.skip[i])raw[i].raw={};m.gather.add(raw);}
        // The authority's shots this frame (the weapon update counts them, 0x2940a60) and the aim they flew at.
        for(auto& [mk,m]:animMine)if(const uint64_t W=weaponState(m.b.weapon)){int32_t n=0;
            if(sampler->read(W+0x45c,&n,4)&&n>0&&n<64){m.shots+=uint32_t(n);uint32_t f=0;
                m.shotAimed=sampler->read(W+0x450,&f,4)&&(f&0x40)&&sampler->read(W+0x390,m.shotAim.data(),16);}}
        poseFrame(now);
        if(animPuppets.empty())return;
        // The setters AnimationManager_ExportedSet{Bool,Float,Vec3,Vec4}AnimationVariable (0x23971e0, 0x2397220, 0x2397260,
        // 0x23972c0): each starts `test rcx,rcx; je ..; movsxd rax,edx; lea rdx,[rax+rax*2]; shl rdx,4` (the je's offset aside).
        static constexpr std::array<uint64_t,4> Setters{0x23971e0,0x2397220,0x2397260,0x23972c0};
        if(!animSettersTried){animSettersTried=true;animSettersOk=true;
            const std::array<uint8_t,16> want{0x48,0x85,0xc9,0x74,0,0x48,0x63,0xc2,0x48,0x8d,0x14,0x40,0x48,0xc1,0xe2,0x04};
            for(uint64_t rva:Setters){std::array<uint8_t,16> x{};
                if(!sampler->read(sampler->base+rva,x.data(),16)){animSettersOk=false;break;}x[4]=0;if(x!=want){animSettersOk=false;break;}}
            if(!animSettersOk)note("ENEMYANIM the animation setters are not the pinned build's: puppets are placed, not animated\n");}
        using SetFloatFn=void(*)(uint64_t,int,float);using SetBoolFn=void(*)(uint64_t,int,bool);using SetVecFn=void(*)(uint64_t,int,const float*);
        auto setB=reinterpret_cast<SetBoolFn>(sampler->base+Setters[0]);auto setF=reinterpret_cast<SetFloatFn>(sampler->base+Setters[1]);
        auto setV3=reinterpret_cast<SetVecFn>(sampler->base+Setters[2]);auto setV4=reinterpret_cast<SetVecFn>(sampler->base+Setters[3]);
        for(auto& [mk,p]:animPuppets){if(!animFrameBound(p,now)){p=AnimBind{};++animRevoked;continue;}
            auto h=animHeard.find(mk);if(h==animHeard.end())continue;
            auto& H=h->second;if(now>H.at+AnimStaleMs){++animStale;continue;}
            if(H.s.layout!=p.layout||H.s.records!=p.records){++animMismatch;continue;}
#ifndef MUTANT_ENEMYANIM_NO_WRITE
            if(animSettersOk&&animWrites&&readRaw(p)){
                const auto ops=ea::plan(H.s,raw,!H.pulsed,&p.skip);H.pulsed=true;
                for(const auto& o:ops){if(!mod::puppet::liveAnimationControl(*sampler,p.manager,o.index))continue;
                    alignas(16) float v[4];std::memcpy(v,o.raw.data(),16);
                    if(o.op==ea::OpKind::Pulse)setB(p.manager,o.index,true);   // set now; the next frame's plan puts it back
                    else switch(o.kind){
                        case ea::Kind::Bool:setB(p.manager,o.index,uint8_t(o.raw[0])!=0);break;
                        case ea::Kind::Float:setF(p.manager,o.index,v[0]);break;
                        case ea::Kind::Vec3:setV3(p.manager,o.index,v);break;
                        case ea::Kind::Vec4:setV4(p.manager,o.index,v);break;}
                    ++animOps;}}
#endif
            // The aim (a soldier's arms and gun): the authority's aim block into the puppet's asleep AI body, its weapon's target.
            if(animWrites){static const auto poke=mod::mulegoal::nativePoke();
                for(const auto& b:H.s.blocks){
                    if(b.id==BlockAim&&p.aimBody&&b.bytes.size()==AimBlockBytes)poke(p.aimBody+AimBlock,b.bytes.data(),b.bytes.size());
                    else if(b.id==BlockAimType&&p.aimBody&&b.bytes.size()==8)poke(p.aimBody+AimType,b.bytes.data(),8);
                    else if(b.id==BlockAimFlags&&p.aimBody&&b.bytes.size()==1){uint8_t f=0;
                        if(sampler->read(p.aimBody+AimFlags,&f,1)){const uint8_t n=uint8_t((f&~AimFlagMask)|(b.bytes[0]&AimFlagMask));if(n!=f)poke(p.aimBody+AimFlags,&n,1);}}
                    else if(b.id==BlockWeapon&&p.weapon&&b.bytes.size()==WeaponTargetBytes)poke(p.weapon+WeaponTarget,b.bytes.data(),b.bytes.size());
                    else if(b.id==BlockEvents&&!H.shotsTaken)animEventsReplayed+=mod::animmsg::replay(p.manager,mod::animmsg::decode(b.bytes));
                    else if(b.id==BlockShots&&b.bytes.size()==19&&!H.shotsTaken){auto& q=animShots[mk];uint16_t n=0;std::memcpy(&n,b.bytes.data()+1,2);
                        q.pending=std::min<uint32_t>(q.pending+n,8);q.aimed=b.bytes[0]!=0;std::memcpy(q.aim.data(),b.bytes.data()+3,16);}
                    else continue;
                    ++animBlocksWritten;}
                H.shotsTaken=true;
                // Fire: aim (vt+0x110 0x2bbef60), press (vt+0xf0 0x2bacf40) this frame, release (vt+0xf8 0x2bacf70) the next;
                // the component's own update fires (bullets, effects, recoil). Only while its weapon is equipped and loaded.
                auto sh=animShots.find(mk);
                if(sh!=animShots.end()&&p.weapon){auto& q=sh->second;uint64_t vt=0;
                    if(sampler->read(p.weapon,&vt,8)&&vt==sampler->base+0x3dba588){
                        using AimFn=void(*)(uint64_t,const float*);using PressFn=void(*)(uint64_t);
                        auto slot=[&](uint64_t off)->uint64_t{uint64_t f=0;return sampler->read(vt+off,&f,8)?f-sampler->base:0;};
                        const bool calls=slot(0x110)==0x2bbef60&&slot(0xf0)==0x2bacf40&&slot(0xf8)==0x2bacf70;
                        if(calls&&q.held){reinterpret_cast<PressFn>(sampler->base+0x2bacf70)(p.weapon);q.held=false;}
                        else if(calls&&q.pending){const uint64_t W=weaponState(p.weapon);uint32_t f=0;uint16_t kind=0;uint64_t ent=0;
                            const bool ready=W&&sampler->read(W+0x450,&f,4)&&(f&0x2)&&(f&0x8000000)&&sampler->read(W+0x12,&kind,2)&&kind!=0&&kind!=0x5d&&sampler->read(W+0x308,&ent,8)&&ent;
                            if(ready){alignas(16) float a[4];std::memcpy(a,q.aim.data(),16);a[3]=0;
                                if(q.aimed&&!(f&0x8))reinterpret_cast<AimFn>(sampler->base+0x2bbef60)(p.weapon,a);
                                reinterpret_cast<PressFn>(sampler->base+0x2bacf40)(p.weapon);q.held=true;--q.pending;++q.fired;++animShotsFired;}
                            else{q.pending=0;++q.refused;++animShotsRefused;}}}}}
            // The place: between the last two samples, one sample interval behind the newest.
            mod::enemyposes::Place place;double heading=0;animPlaceAt(H,now,place.position,heading);
            place.rotation=mod::enemyposes::upright(heading);
            if(leashTeleport&&leashTeleport(p.actor,place))++animPlaces;}
    }
    void Runtime::runSpawnLine(const mod::spawnreg::Command& c){
        namespace sr=mod::spawnreg;
        auto news=[&](const std::string& refused){if(c.tag&&spawnNews.size()<16)spawnNews.push_back({"spawn",refused});};   // a job's spawn trap (tickJobs)
        if(!(config.puppetProbe&&!cargoCommand.empty())){note("SPAWNREG refused: needs puppet_probe (the lab's command files)\n");news("off here (the spawn registry needs puppet_probe)");return;}
        spawnRegSetup();
        if(c.verb==sr::Verb::Census){note(spawnFront.census().c_str());note(bossFront.census().c_str());return;}
        if(c.verb==sr::Verb::Despawn){
            std::string why;
            if(c.all)note(("SPAWNREG "+std::to_string(spawnFront.releaseAll())+" group(s) to release\n").c_str());
            else if(c.tag)note(("SPAWNREG "+std::to_string(spawnFront.releaseOwner(sr::ownerOfTag(*c.tag)))+" group(s) of tag "+std::to_string(*c.tag)+" to release\n").c_str());
            else note(spawnFront.release(*c.key,why)?"SPAWNREG release asked\n":("SPAWNREG release refused: "+why+"\n").c_str());
            tickSpawnReg(mod::nowMs());   // released in this frame, not the next tick's
            return;}
        // The point on the ground under it (groundz.h): the given height is only the hint, kept when nothing was hit.
        sr::Placement p=c.placement;
        if(p.options.get("ground")=="keep"){   // a trap's ground=keep: the given height, no ground cast
            if(!p.zGiven){note(("SPAWNREG spawn "+p.kind+" refused: ground=keep needs a height\n").c_str());news("ground=keep needs a height");return;}
            note(("SPAWNREG "+p.kind+" at "+std::to_string(p.at[0])+" "+std::to_string(p.at[1])+": the given height "+std::to_string(p.at[2])+" kept (ground=keep)\n").c_str());}
        else{const auto g=groundUnder(p.at[0],p.at[1],p.zGiven?std::optional<double>(p.at[2]):std::nullopt);
         if(g.found){note(("SPAWNREG "+p.kind+" at "+std::to_string(p.at[0])+" "+std::to_string(p.at[1])+": ground "+std::to_string(g.z)+(p.zGiven?" (given "+std::to_string(p.at[2])+")":std::string())+", "+g.source+"\n").c_str());p.at[2]=g.z;}
         else if(!p.zGiven){note(("SPAWNREG spawn "+p.kind+" refused: no height given and "+g.source+"\n").c_str());news("no ground under the point");return;}
         else note(("SPAWNREG "+p.kind+" at "+std::to_string(p.at[0])+" "+std::to_string(p.at[1])+": the given height "+std::to_string(p.at[2])+" kept, "+g.source+"\n").c_str());}
        std::string why;const uint32_t key=spawnFront.place(p,why);
        if(!key){note(("SPAWNREG spawn "+p.kind+" refused: "+why+"\n").c_str());news(why);return;}
        news("");
        if(p.kind=="hands"){handsManagerBytes.reset();handsCrowdBytes.reset();handsWatchLines=0;}   // a fresh watch for its evidence
        std::ostringstream o;o<<"SPAWNREG queued group "<<key<<": "<<p.count<<" "<<p.kind<<" ("<<mod::spawnkinds::behaviourName(p.behaviour)
            <<", owner "<<p.owner<<"); `spawned` reads its progress, `despawn "<<key<<"` gives it back\n";note(o.str().c_str());
        tickSpawnReg(mod::nowMs());}
    void Runtime::paceSoldiers(const std::function<void(const std::string&)>& log){
        namespace hl=mod::humanload;
        try{if(!muleAtApi){muleAtApi=mod::muleat::native(*sampler);muleAtApi->ground=groundFn();}}catch(const std::exception& e){noteLimited("muleat-native",60000,std::string("MULEAT soldier pacing unavailable: ")+e.what());return;}
        for(const auto& load:humanLoads){
            if(!load.active||!load.complete||!load.resource||hl::family(load.kind)!=hl::Family::Soldier)continue;
            std::vector<uint64_t> actors;for(const auto& o:warriorMade.owned)if(o.resource==load.resource)actors.push_back(o.actor);
            if(actors.empty())continue;
            auto& p=soldierPace[load.resource];
            try{p.first=mod::muleat::paceUnit(*sampler,load.resource,actors,muleAtApi->poke,p.first,p.second,log);}
            catch(const std::exception& e){log(std::string("SPAWNREG soldier pacing: ")+e.what()+"\n");}}
    }
    std::vector<std::pair<std::string,uint64_t>> Runtime::playerBodies(){
        std::vector<std::pair<std::string,uint64_t>> out;
        if(otherBodies)for(auto k:otherBodies->keys())if(auto e=otherBodies->entity(k)){std::ostringstream o;o<<"other "<<std::hex<<k;out.emplace_back(o.str(),e);}
        if(crowdBodies)for(auto k:crowdBodies->keys())if(auto e=crowdBodies->entity(k))out.emplace_back("crowd "+std::to_string(k),e);
        return out;}
    std::vector<uint64_t> Runtime::groupActors(uint32_t key,const mod::spawnreg::Group& g){
        std::vector<uint64_t> actors;const auto* k=mod::spawnkinds::find(g.p.kind);if(!k)return actors;
        if(k->family==mod::spawnreg::Family::Mule){auto m=spawnMules.find(key);if(m!=spawnMules.end())for(const auto& b:m->second.batches)for(const auto& o:b.actors)actors.push_back(o.actor);}
        else for(auto id:g.members)for(const auto& o:warriorMade.owned)if(o.id==id)actors.push_back(o.actor);
        return actors;}
    void Runtime::runAnimVars(){
        namespace mt=mod::multitarget;namespace sr=mod::spawnreg;
        const auto anchor=anchorNow();
        if(!sampler||!anchor.entity||!anchor.pose.available){note("ANIMVARS refused: no porter\n");return;}
        const auto porter=anchor.pose.position;
        uint32_t best=0;double bestD=1e18;std::vector<uint64_t> actors;
        for(const auto& [key,g]:spawnReg.groups()){
            if(g.state!=sr::State::Alive||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
            auto as=groupActors(key,g);
            for(auto a:as){mt::Vec3 at{};if(a&&sampler->read(a+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0])){
                const double d=std::hypot(at[0]-porter[0],at[1]-porter[1]);if(d<bestD){bestD=d;best=key;actors=as;}break;}}}
        if(!best){note("ANIMVARS no live group of a walking kind\n");return;}
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        size_t lines=0;
        for(size_t j=0;j<actors.size()&&j<4;++j){
            const uint64_t e=mt::actorEntity(*sampler,actors[j]);if(!e)continue;
            uint32_t components=0;uint64_t list=0,manager=0;
            if(!sampler->read(e+mod::game::Entity::ComponentCount,&components,4)||components>4096||!q(e+mod::game::Entity::Components,list))continue;
            for(uint32_t i=0;i<components&&!manager;++i){uint64_t m=0,v=0,owner=0;if(q(list+8*i,m)&&q(m,v)&&v==animatorVtable&&q(m+0x48,owner)&&owner==e)manager=m;}
            uint32_t count=0;uint64_t slots=0;
            if(!manager||!sampler->read(manager+0x50,&count,4)||!count||count>4096||!q(manager+0x58,slots)){note(("ANIMVARS group "+std::to_string(best)+" member "+std::to_string(j)+" no animation manager\n").c_str());continue;}
            std::ostringstream o;o<<"ANIMVARS group "<<best<<" member "<<j<<" entity "<<mod::bosstrap::hexText(e)<<" manager "<<mod::bosstrap::hexText(manager)<<" vars "<<count<<"\n";
            for(uint32_t i=0;i<count;++i){uint64_t name=0;char text[48]{};float f=0;uint8_t b=0;
                if(!q(slots+48ull*i,name)||!sampler->read(name,text,sizeof text-1))continue;
                sampler->read(slots+48ull*i+0x20,&f,4);sampler->read(slots+48ull*i+0x20,&b,1);
                o<<"ANIMVARS m"<<j<<" "<<i<<" "<<text<<" f="<<f<<" b="<<unsigned(b)<<"\n";++lines;}
            note(o.str().c_str());}
        note(("ANIMVARS row=end group "+std::to_string(best)+" lines "+std::to_string(lines)+"\n").c_str());}
    void Runtime::runAnimSet(const std::string& name,char kind,float value,bool gameContext){
        namespace mt=mod::multitarget;namespace sr=mod::spawnreg;
        const auto anchor=anchorNow();
        if(!gameContext){note("ANIMSET refused: not on the game thread\n");return;}
        if(!sampler||!anchor.entity||!anchor.pose.available){note("ANIMSET refused: no porter\n");return;}
        const auto porter=anchor.pose.position;uint32_t best=0;double bestD=1e18;std::vector<uint64_t> actors;
        for(const auto& [key,g]:spawnReg.groups()){
            if(g.state!=sr::State::Alive||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
            auto as=groupActors(key,g);
            for(auto a:as){mt::Vec3 at{};if(a&&sampler->read(a+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0])){
                const double d=std::hypot(at[0]-porter[0],at[1]-porter[1]);if(d<bestD){bestD=d;best=key;actors=as;}break;}}}
        if(!best){note("ANIMSET no live group of a walking kind\n");return;}
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        using SetFloatFn=void(*)(uint64_t,int,float);using SetBoolFn=void(*)(uint64_t,int,bool);
        auto setF=reinterpret_cast<SetFloatFn>(sampler->base+0x2397220);auto setB=reinterpret_cast<SetBoolFn>(sampler->base+0x23971e0);
        size_t done=0;
        for(auto a:actors){const uint64_t e=mt::actorEntity(*sampler,a);if(!e)continue;
            uint32_t components=0;uint64_t list=0,manager=0;
            if(!sampler->read(e+mod::game::Entity::ComponentCount,&components,4)||components>4096||!q(e+mod::game::Entity::Components,list))continue;
            for(uint32_t i=0;i<components&&!manager;++i){uint64_t m=0,v=0,owner=0;if(q(list+8*i,m)&&q(m,v)&&v==animatorVtable&&q(m+0x48,owner)&&owner==e)manager=m;}
            uint32_t count=0;uint64_t slots=0;if(!manager||!sampler->read(manager+0x50,&count,4)||!count||count>4096||!q(manager+0x58,slots))continue;
            int handle=-1;for(uint32_t i=0;i<count&&handle<0;++i){uint64_t nm=0;char text[48]{};if(q(slots+48ull*i,nm)&&sampler->read(nm,text,sizeof text-1)&&name==text)handle=int(i);}
            if(handle<0||!mod::puppet::liveAnimationControl(*sampler,manager,handle))continue;
            if(kind=='b')setB(manager,handle,value!=0);else setF(manager,handle,value);++done;}
        note(("ANIMSET "+name+" "+kind+" "+std::to_string(value)+" on "+std::to_string(done)+" of "+std::to_string(actors.size())+" member(s) of group "+std::to_string(best)+"\n").c_str());}
    // animcopy: the members' entities and animation managers (as animvars finds them), the name map, the per-frame copy.
    void Runtime::runAnimCopy(const std::string& args,bool gameContext){
        std::istringstream in(args);std::string a,b,c;in>>a>>b>>c;
        auto say=[this](const std::string& t){note(("ANIMCOPY "+t+"\n").c_str());};
        if(a=="off"||a.empty()){animCopy.on=false;std::ostringstream o;o<<"off after "<<animCopy.frames<<" frames, "<<animCopy.sets<<" sets, "<<animCopy.places<<" places, "<<animCopy.misses<<" misses";say(o.str());return;}
        if(!gameContext){say("refused: not on the game thread");return;}
        // a negative key counts back from the newest live group (-1 the newest, -2 the one before)
        std::vector<uint32_t> live;for(const auto& [key,g]:spawnReg.groups())if(g.state==mod::spawnreg::State::Alive)live.push_back(key);
        std::sort(live.begin(),live.end());
        auto keyOf=[&](const std::string& t)->uint32_t{const long v=std::strtol(t.c_str(),nullptr,10);
            if(v<0){const size_t back=size_t(-v);return back<=live.size()?live[live.size()-back]:0;}return uint32_t(v);};
        AnimCopy n;n.src=keyOf(a);n.dst=keyOf(b);
        if(!c.empty()&&c.find_first_not_of("-.0123456789")==std::string::npos)n.offset=std::strtod(c.c_str(),nullptr);
        {std::string d;in>>d;n.placeOnly=(d=="place"||c=="place");}
        if(!n.src||!n.dst||n.src==n.dst){say("usage: animcopy SRC DST [OFFSET_M] | animcopy off (registry group keys; -1 the newest live group, -2 the one before)");return;}
        n.on=true;animCopy=n;say("on: group "+std::to_string(n.src)+" -> group "+std::to_string(n.dst)+" offset "+std::to_string(n.offset)+" m"+(n.placeOnly?" (place only: no controls copied)":""));}
    std::optional<std::pair<double,double>> Runtime::poseDiff(uint64_t e1,uint64_t e2){
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        struct P{uint64_t joints=0;int32_t n=0;};
        auto rec=[&](uint64_t e)->std::optional<P>{uint64_t m=0,sk=0,b=0;int32_t k=0,n=0;
            if(!q(e+mod::game::Entity::Model,m)||!sampler->read(m+0x250,&k,4)||k<0||k>1||!q(m+0x190+0x70ull*uint64_t(k),sk)||!sampler->read(sk+0x20,&n,4)||n<=0||n>512||!q(m+0x1a0+0x70ull*uint64_t(k),b))return std::nullopt;
            return P{b,n};};
        const auto a=rec(e1),b=rec(e2);if(!a||!b||a->n!=b->n)return std::nullopt;
        std::vector<float> x(size_t(a->n)*12),y(size_t(b->n)*12);
        if(!sampler->read(a->joints,x.data(),x.size()*4)||!sampler->read(b->joints,y.data(),y.size()*4))return std::nullopt;
        double sum=0,mx=0;unsigned used=0;
        for(int32_t j=0;j<a->n;++j){const float* u=&x[size_t(j)*12];const float* v=&y[size_t(j)*12];
            const double nu=std::sqrt(double(u[0])*u[0]+double(u[1])*u[1]+double(u[2])*u[2]+double(u[3])*u[3]),nv=std::sqrt(double(v[0])*v[0]+double(v[1])*v[1]+double(v[2])*v[2]+double(v[3])*v[3]);
            if(!(nu>0.5&&nu<1.5&&nv>0.5&&nv<1.5))continue;
            const double d=std::min(1.0,std::fabs((double(u[0])*v[0]+double(u[1])*v[1]+double(u[2])*v[2]+double(u[3])*v[3])/(nu*nv)));
            const double ang=2*std::acos(d)*180/3.14159265358979;sum+=ang;mx=std::max(mx,ang);++used;}
        if(!used)return std::nullopt;
        return std::make_pair(sum/used,mx);}
    void Runtime::tickAnimCopy(uint64_t now,bool gameContext){
        auto& k=animCopy;if(!k.on||!gameContext||!sampler)return;
        if(!k.srcE||!k.dstE)return;
        if(const auto d=poseDiff(k.srcE,k.dstE)){k.diffSum+=d->first;k.diffMaxSum+=d->second;++k.diffN;}
        if(now>=k.lastNote+1000){k.lastNote=now;std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"ANIMCOPY "<<k.frames<<" frames, "<<k.sets<<" sets, "<<k.places<<" places, "<<k.misses<<" misses";
            if(k.diffN)o<<", pose diff mean "<<k.diffSum/k.diffN<<" deg, max "<<k.diffMaxSum/k.diffN<<" deg over "<<k.diffN<<" samples";else o<<", pose diff unread";
            o<<(k.placeOnly?" (place only)":"")<<"\n";note(o.str().c_str());k.diffSum=k.diffMaxSum=0;k.diffN=0;}}
    // Every game frame on the game thread (mod_game_thread_frame): the copy and the placement.
    void Runtime::animCopyFrame(){
        namespace mt=mod::multitarget;namespace sr=mod::spawnreg;namespace sp=mod::spawners;
        auto& k=animCopy;if(!k.on||!sampler)return;
        const uint64_t now=mod::nowMs();
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        auto first=[&](uint32_t key)->uint64_t{auto g=spawnReg.groups().find(key);if(g==spawnReg.groups().end()||g->second.state!=sr::State::Alive)return 0;
            const auto as=groupActors(key,g->second);return as.empty()?0:as[0];};
        auto managerOf=[&](uint64_t e)->uint64_t{uint32_t components=0;uint64_t list=0;
            if(!e||!sampler->read(e+mod::game::Entity::ComponentCount,&components,4)||components>4096||!q(e+mod::game::Entity::Components,list))return 0;
            for(uint32_t i=0;i<components;++i){uint64_t m=0,v=0,owner=0;if(q(list+8*i,m)&&q(m,v)&&v==animatorVtable&&q(m+0x48,owner)&&owner==e)return m;}
            return 0;};
        auto stop=[&](const std::string& why){k.on=false;k.why=why;note(("ANIMCOPY stopped: "+why+"\n").c_str());};
        const uint64_t sa=first(k.src),da=first(k.dst);if(!sa||!da){stop("a group is not alive");return;}
        const uint64_t se=mt::actorEntity(*sampler,sa),de=mt::actorEntity(*sampler,da);
        if(!se||!de){++k.misses;return;}
        if(se!=k.srcE||de!=k.dstE){   // (re)bind: the managers and the name map
            k.srcE=se;k.dstE=de;k.srcM=managerOf(se);k.dstM=managerOf(de);k.map.clear();k.type.clear();
            uint32_t ns=0,nd=0;uint64_t ss=0,ds=0;
            if(!k.srcM||!k.dstM||!sampler->read(k.srcM+0x50,&ns,4)||!sampler->read(k.dstM+0x50,&nd,4)||!ns||!nd||ns>4096||nd>4096||!q(k.srcM+0x58,ss)||!q(k.dstM+0x58,ds)){stop("no animation manager");return;}
            auto names=[&](uint64_t slots,uint32_t n){std::vector<std::string> v(n);for(uint32_t i=0;i<n;++i){uint64_t nm=0;char t[48]{};if(q(slots+48ull*i,nm)&&sampler->read(nm,t,sizeof t-1))v[i]=t;}return v;};
            const auto sn=names(ss,ns),dn=names(ds,nd);std::map<std::string,int> at;for(uint32_t j=0;j<nd;++j)if(!dn[j].empty())at[dn[j]]=int(j);
            k.map.assign(ns,-1);k.type.assign(ns,0);unsigned matched=0;
            for(uint32_t i=0;i<ns;++i){auto f=at.find(sn[i]);if(f!=at.end()&&sn[i]!="Distance_To_Camera"&&sn[i]!="Teleported"){k.map[i]=f->second;++matched;}}
            note(("ANIMCOPY bound: src entity "+mod::bosstrap::hexText(se)+" "+std::to_string(ns)+" records, dst entity "+mod::bosstrap::hexText(de)+" "+std::to_string(nd)+", "+std::to_string(matched)+" matched\n").c_str());}
        uint64_t ss=0,ds=0;if(!q(k.srcM+0x58,ss)||!q(k.dstM+0x58,ds)){++k.misses;return;}
        using SetFloatFn=void(*)(uint64_t,int,float);using SetBoolFn=void(*)(uint64_t,int,bool);
        auto setF=reinterpret_cast<SetFloatFn>(sampler->base+0x2397220);auto setB=reinterpret_cast<SetBoolFn>(sampler->base+0x23971e0);
        for(size_t i=0;i<k.map.size()&&!k.placeOnly;++i){const int j=k.map[i];if(j<0)continue;
            uint32_t sv=0,dv=0;if(!sampler->read(ss+48ull*i+0x20,&sv,4)||!sampler->read(ds+48ull*uint64_t(j)+0x20,&dv,4))continue;
            // the type, learnt: raw 1 is a bool (a float 1.0 is 0x3f800000), any value other than 0/1 a float
            for(uint32_t v:{sv,dv}){if(v==1)k.type[i]=1;else if(v>1&&(v&0xffffff00u))k.type[i]=2;}
            const int8_t t=k.type[i];if(!t)continue;
            if(t==1){if(uint8_t(sv)==uint8_t(dv))continue;if(!mod::puppet::liveAnimationControl(*sampler,k.dstM,j))continue;setB(k.dstM,j,uint8_t(sv)!=0);}
            else{if(sv==dv)continue;if(!mod::puppet::liveAnimationControl(*sampler,k.dstM,j))continue;float f=0;std::memcpy(&f,&sv,4);setF(k.dstM,j,f);}
            ++k.sets;}
        // the place: SRC's, moved along x; SRC's rotation
        mod::enemyposes::Place p;uint8_t live=0;
        if(leashTeleport&&sampler->read(sa+sp::ActorLive,&live,1)&&live&&sampler->read(sa+sp::ActorPosition,p.position.data(),24)&&sampler->read(sa+0x40,p.rotation.data(),36)&&std::isfinite(p.position[0])){
            p.position[0]+=k.offset;if(leashTeleport(da,p))++k.places;else ++k.misses;}
        ++k.frames;(void)now;}
    void Runtime::runPerceive(bool on,bool gameContext){
        namespace mt=mod::multitarget;namespace sr=mod::spawnreg;
        const auto anchor=anchorNow();
        if(!gameContext){note("PERCEIVE refused: not on the game thread\n");return;}
        if(!sampler||!anchor.entity||!anchor.pose.available){note("PERCEIVE refused: no porter\n");return;}
        const auto porter=anchor.pose.position;uint32_t best=0;double bestD=1e18;std::vector<uint64_t> actors;
        for(const auto& [key,g]:spawnReg.groups()){
            if(g.state!=sr::State::Alive||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
            auto as=groupActors(key,g);
            for(auto a:as){mt::Vec3 at{};if(a&&sampler->read(a+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0])){
                const double d=std::hypot(at[0]-porter[0],at[1]-porter[1]);if(d<bestD){bestD=d;best=key;actors=as;}break;}}}
        if(!best){note("PERCEIVE no live group of a walking kind\n");return;}
        size_t changed=0,members=0;
        for(auto a:actors){const uint64_t e=mt::actorEntity(*sampler,a);if(!e)continue;const auto m=mt::readMind(*sampler,sampler->base,e);
            if(!m.agree())continue;uint64_t obj=0,items=0;int32_t count=0;
            sampler->read(*m.ai+0x3ad8,&obj,8);if(obj&&obj<0x800000000000ULL){sampler->read(obj+0x40,&count,4);sampler->read(obj+0x48,&items,8);}
            {std::ostringstream o;o<<"PERCEIVE member ai "<<std::hex<<*m.ai<<" obj "<<obj<<" count "<<std::dec<<count<<" items "<<std::hex<<items;
             for(int32_t i=0;i<count&&i<12;++i){uint64_t it=0;uint32_t id=0;if(sampler->read(items+8ull*i,&it,8)&&it&&sampler->read(it,&id,4))o<<" "<<std::dec<<id;}
             o<<"\n";note(o.str().c_str());}
            if(!obj||obj>=0x800000000000ULL||count<=0||count>32||!items)continue;
            ++members;
            for(int32_t i=0;i<count;++i){uint64_t it=0;uint32_t id=0;if(!sampler->read(items+8ull*i,&it,8)||!it||!sampler->read(it,&id,4))continue;
                const uint32_t from=on?(id==0x40000001u?id:id==0x40000004u?id:0):(id==1u||id==4u?id:0);if(!from)continue;
                const uint32_t to=on?(from&0xff):(0x40000000u|from);
                *reinterpret_cast<volatile uint32_t*>(it)=to;++changed;}}
        note(("PERCEIVE "+std::string(on?"on":"off")+" group "+std::to_string(best)+": "+std::to_string(changed)+" id(s) rewritten on "+std::to_string(members)+" of "+std::to_string(actors.size())+" member(s)\n").c_str());}
    void Runtime::runDummyAi(bool on,bool gameContext){
        namespace mt=mod::multitarget;namespace sr=mod::spawnreg;
        const auto anchor=anchorNow();
        if(!gameContext){note("DUMMYAI refused: not on the game thread\n");return;}
        if(!sampler||!anchor.entity||!anchor.pose.available){note("DUMMYAI refused: no porter\n");return;}
        const auto porter=anchor.pose.position;uint32_t best=0;double bestD=1e18;std::vector<uint64_t> actors;
        for(const auto& [key,g]:spawnReg.groups()){
            if(g.state!=sr::State::Alive||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
            auto as=groupActors(key,g);
            for(auto a:as){mt::Vec3 at{};if(a&&sampler->read(a+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0])){
                const double d=std::hypot(at[0]-porter[0],at[1]-porter[1]);if(d<bestD){bestD=d;best=key;actors=as;}break;}}}
        if(!best){note("DUMMYAI no live group of a walking kind\n");return;}
        std::set<uint64_t> done;
        for(auto a:actors){const uint64_t e=mt::actorEntity(*sampler,a);if(!e)continue;const auto m=mt::readMind(*sampler,sampler->base,e);
            if(!m.agree())continue;uint64_t res=0;uint8_t was=0;
            if(!sampler->read(*m.ai+0x40,&res,8)||!res||res>=0x800000000000ULL||!sampler->read(res+0xb8,&was,1)||done.count(res))continue;
            done.insert(res);*reinterpret_cast<volatile uint8_t*>(res+0xb8)=on?1:0;
            note(("DUMMYAI "+std::string(on?"on":"off")+" resource "+mod::bosstrap::hexText(res)+" was "+std::to_string(was)+" (ai "+mod::bosstrap::hexText(*m.ai)+")\n").c_str());}
        if(done.empty())note("DUMMYAI no resource read\n");}
    void Runtime::runSeqFlag(bool on,bool gameContext){
        namespace mt=mod::multitarget;namespace sr=mod::spawnreg;
        const auto anchor=anchorNow();
        if(!gameContext){note("SEQFLAG refused: not on the game thread\n");return;}
        if(!sampler||!anchor.entity||!anchor.pose.available){note("SEQFLAG refused: no porter\n");return;}
        const auto porter=anchor.pose.position;uint32_t best=0;double bestD=1e18;std::vector<uint64_t> actors;
        for(const auto& [key,g]:spawnReg.groups()){
            if(g.state!=sr::State::Alive||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
            auto as=groupActors(key,g);
            for(auto a:as){mt::Vec3 at{};if(a&&sampler->read(a+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0])){
                const double d=std::hypot(at[0]-porter[0],at[1]-porter[1]);if(d<bestD){bestD=d;best=key;actors=as;}break;}}}
        if(!best){note("SEQFLAG no live group of a walking kind\n");return;}
        for(auto a:actors){uint32_t x=0,y=0;if(!a||!sampler->read(a+0x124,&x,4)||!sampler->read(a+0xea8,&y,4))continue;
            const uint32_t nx=on?(x|0x1000u):(x&~0x1000u),ny=on?(y|0x1000u):(y&~0x1000u);
            *reinterpret_cast<volatile uint32_t*>(a+0x124)=nx;*reinterpret_cast<volatile uint32_t*>(a+0xea8)=ny;
            std::ostringstream o;o<<"SEQFLAG "<<(on?"on":"off")<<" actor "<<std::hex<<a<<" +124 "<<x<<"->"<<nx<<" +ea8 "<<y<<"->"<<ny<<"\n";note(o.str().c_str());}}
    void Runtime::runTargetInfo(uint32_t n){
        namespace mt=mod::multitarget;namespace sr=mod::spawnreg;
        const auto anchor=anchorNow();
        if(!sampler||!anchor.entity){note("TARGETINFO refused: no porter\n");return;}
        mt::Vec3 porter{0,0,0};if(anchor.pose.available)porter={anchor.pose.position[0],anchor.pose.position[1],anchor.pose.position[2]};
        auto dist=[&](const mt::Target& t){return t.position?std::hypot((*t.position)[0]-porter[0],(*t.position)[1]-porter[1],(*t.position)[2]-porter[2]):1e18;};
        std::vector<mt::Target> others;for(const auto& [label,e]:playerBodies())others.push_back(mt::readTarget(*sampler,sampler->base,e,label));
        std::stable_sort(others.begin(),others.end(),[&](const mt::Target& a,const mt::Target& b){return dist(a)<dist(b);});
        if(others.size()>n)others.resize(n);
        targetBodies.clear();targetBodies.push_back(mt::readTarget(*sampler,sampler->base,anchor.entity,"porter"));
        for(auto& t:others)targetBodies.push_back(std::move(t));
        note(("TARGETINFO "+std::to_string(targetBodies.size()-1)+" other-player bodies shown of "+std::to_string(playerBodies().size())+"\n").c_str());
        for(size_t i=0;i<targetBodies.size();++i)note(("TARGETINFO body "+std::to_string(i)+mt::describe(targetBodies[i],sampler->base,porter)+"\n").c_str());
        // The nearest live groups of walking kinds, by their first member.
        struct Near {uint32_t key=0;std::string kind;double d=1e18;std::vector<uint64_t> actors;};std::vector<Near> groups;
        for(const auto& [key,g]:spawnReg.groups()){
            if(g.state!=sr::State::Alive||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
            Near e;e.key=key;e.kind=g.p.kind;e.actors=groupActors(key,g);
            for(auto a:e.actors){mt::Vec3 at{};if(a&&sampler->read(a+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0])){e.d=std::hypot(at[0]-porter[0],at[1]-porter[1],at[2]-porter[2]);break;}}
            groups.push_back(e);}
        std::sort(groups.begin(),groups.end(),[](const Near& a,const Near& b){return a.d<b.d;});
        if(groups.empty())note("TARGETINFO no live group of a walking kind (spawn one: spawn mule 2 X Y, spawn soldier 2 X Y)\n");
        for(size_t i=0;i<groups.size()&&i<mt::MaxGroups;++i){const auto& e=groups[i];
            std::ostringstream o;o<<"TARGETINFO group "<<e.key<<" "<<e.kind<<" members "<<e.actors.size()<<" dist "<<e.d<<"\n";note(o.str().c_str());
            for(size_t j=0;j<e.actors.size()&&j<mt::MaxMembers;++j){const uint64_t entity=mt::actorEntity(*sampler,e.actors[j]);
                const auto m=mt::readMind(*sampler,sampler->base,entity);std::string h;
                for(size_t b=0;b<targetBodies.size();++b)h+=" "+std::to_string(b)+":"+mt::hostile(m,targetBodies[b]);
                note(("TARGETINFO group "+std::to_string(e.key)+" member "+std::to_string(j)+" actor "+mod::bosstrap::hexText(e.actors[j])+" hostile to bodies"+h+mt::describe(m,sampler->base,targetBodies)+"\n").c_str());}}
    }
    void Runtime::runAiTarget(const mod::multitarget::Ask& ask,bool gameContext){
        namespace mt=mod::multitarget;namespace sr=mod::spawnreg;
        const mt::Gate gate{config.puppetProbe&&!cargoCommand.empty(),gameContext};
        if(!sampler){note("AITARGET refused: no reader\n");return;}
        if(ask.body>=targetBodies.size()){note(("AITARGET refused: no body "+std::to_string(ask.body)+" in the last targetinfo (run targetinfo first)\n").c_str());return;}
        uint32_t key=ask.group;
        if(ask.last){key=mt::newestLive(spawnReg.groups(),[](const sr::Group& x){return x.state==sr::State::Alive;});
            if(!key){note("AITARGET refused: no live registry group (last)\n");return;}}
        auto g=spawnReg.groups().find(key);
        if(g==spawnReg.groups().end()||g->second.state!=sr::State::Alive){note(("AITARGET refused: group "+std::to_string(key)+" is not a live registry group\n").c_str());return;}
        if(!awareApi&&!leashTried){leashTried=true;
            try{leashTeleport=mod::enemyposes::nativeTeleport(*sampler);}catch(const std::exception& e){note((std::string("SPAWNREG walking kinds: no teleport: ")+e.what()+"\n").c_str());}
            try{awareApi=mod::mulegoal::nativeAware(*sampler);}catch(const std::exception& e){note((std::string("SPAWNREG walking kinds: no AI calls: ")+e.what()+"\n").c_str());}}
        // The body read again now; the current bodies are the porter and every other-player body.
        const auto& was=targetBodies[ask.body];const auto body=mt::readTarget(*sampler,sampler->base,was.entity,was.label);
        std::vector<uint64_t> current;if(const auto a=anchorNow();a.entity)current.push_back(a.entity);
        for(const auto& [label,e]:playerBodies())current.push_back(e);
        std::vector<mt::Mind> planned;std::vector<uint64_t> members;
        for(auto a:groupActors(key,g->second)){const uint64_t e=mt::actorEntity(*sampler,a);if(!e)continue;planned.push_back(mt::readMind(*sampler,sampler->base,e));members.push_back(e);}
        note(("AITARGET EXPERIMENTAL group "+std::to_string(key)+" "+g->second.p.kind+" ("+std::to_string(planned.size())+" members with a body) on body "+std::to_string(ask.body)+" "+body.label+" entity "+mod::bosstrap::hexText(body.entity)+"\n").c_str());
        for(const auto& m:planned)note(("AITARGET before member"+mt::describe(m,sampler->base,targetBodies)+"\n").c_str());
        mt::Alert alert;if(awareApi&&awareApi->alert)alert=awareApi->alert;
        const auto o=mt::alertAll(*sampler,sampler->base,gate,planned,body,current,targetBodies,alert,[this](const std::string& row){note(row.c_str());});
        note(("AITARGET done: "+std::to_string(o.called)+" called, "+std::to_string(o.refused)+" refused; the minds again in 1 s and 5 s\n").c_str());
        if(o.called){AiTargetWatch w;w.group=key;w.body=ask.body;w.members=members;w.at1=mod::nowMs()+1000;w.at5=mod::nowMs()+5000;aiTargetWatch=w;}
    }
    uint64_t Runtime::lpRealPlayer(){
        namespace lp=mod::lpredirect;uint64_t pm=0,list=0;int32_t n=0;
        if(!sampler->read(sampler->base+lp::PlayerManagerSlot,&pm,8)||!pm||!sampler->read(pm+lp::ManagerCount,&n,4)||n<=0||n>64||!sampler->read(pm+lp::ManagerList,&list,8)||!list)return 0;
        for(int32_t i=0;i<n;++i){uint64_t p=0;uint32_t idx=1;if(sampler->read(list+8*uint64_t(i),&p,8)&&p&&sampler->read(p+lp::PlayerIndex,&idx,4)&&idx==0)return p;}
        return 0;}
    std::optional<std::array<double,3>> Runtime::lpPlace(uint64_t entity){std::array<double,3> v{};
        if(!entity||!sampler->read(entity+mod::lpredirect::EntityPosition,v.data(),24)||!std::isfinite(v[0]))return std::nullopt;
        return v;}
    void Runtime::runLpRedirect(const mod::lpredirect::Ask& ask){
        namespace lp=mod::lpredirect;namespace sr=mod::spawnreg;namespace mg=mod::mulegoal;
        auto say=[this](const std::string& t){note(("LPREDIRECT "+t+"\n").c_str());};
        if(!sampler){say("refused: no reader");return;}
        if(ask.kind==lp::Ask::Status){say(std::string(lp::installed()?"installed":"not installed")+", stand-ins "+std::to_string(lpStandins.size())+": "+lp::describeStats());return;}
        if(ask.kind==lp::Ask::Off){lp::table().clear();lpWatch.reset();say("off: every key removed ("+lp::describeStats()+")");return;}
        if(ask.kind==lp::Ask::Sample){lp::seen().on=true;say("sampling every slot's `this` (up to "+std::to_string(lp::SeenMax)+" each)");return;}
        if(ask.kind==lp::Ask::Seen){lpSeen();return;}
        if(ask.kind==lp::Ask::Scan){lpScan();return;}
        if(ask.kind==lp::Ask::SwapOn||ask.kind==lp::Ask::SwapOff){lpSwap=ask.kind==lp::Ask::SwapOn;lpSwaps=0;say(std::string("swap ")+(lpSwap?"on: the porter's entry in each member's AI+0x30 list becomes the body's, every tick":"off"));return;}
        if(ask.kind==lp::Ask::FreeOn||ask.kind==lp::Ask::FreeOff){lpFreeSteer=ask.kind==lp::Ask::FreeOn;say(std::string("free ")+(lpFreeSteer?"on: the watched group's members are left to their own AI":"off: steered as their options say"));return;}
        if(ask.kind==lp::Ask::ForceOn||ask.kind==lp::Ask::ForceOff){
            if(!lp::installed()||lpStandins.empty()){say("force refused: run lpredirect GROUP BODY first (installs, makes the stand-in)");return;}
            lp::forcedStandin()=uint64_t(lpStandins.front().block);std::string done;
            for(size_t i=0;i<lp::ForcedFns.size();++i){const std::string nm=lp::ForcedFns[i].name;
                if(ask.name=="all"?(ask.kind==lp::Ask::ForceOn&&(nm=="mgr"||nm=="mgr2"||nm=="cbb750")):ask.name!=nm)continue;   // all: not the three that crashed live (lp18, lp19)
                try{if(ask.kind==lp::Ask::ForceOn)lp::force(i,sampler->base+lp::ForcedFns[i].rva,sampler->base);else lp::unforce(i);done+=std::string(" ")+lp::ForcedFns[i].name;}
                catch(const std::exception& e){say(std::string("force ")+lp::ForcedFns[i].name+" refused: "+e.what());}}
            say(std::string("force ")+(ask.kind==lp::Ask::ForceOn?"on:":"off:")+done+" (stand-in for body "+mod::bosstrap::hexText(lpStandins.front().body)+")");return;}
        if(ask.kind==lp::Ask::ActorOff){lp::actors().replace=false;say("actor off: the porter's id resolves to his own actor ("+lp::describeStats()+")");return;}
        if(ask.kind==lp::Ask::BlindOn||ask.kind==lp::Ask::BlindOff){
            if(ask.kind==lp::Ask::BlindOn&&(!lp::installed()||lp::actors().porterId.load()==lp::NoId)){say("blind on refused: "+std::string(!lp::installed()?"not installed":"the porter's actor id is not learned yet"));return;}
            lp::actors().blind=ask.kind==lp::Ask::BlindOn;say(std::string("blind ")+(lp::actors().blind?"on: in a puppet context the visual filter rejects the porter's stimuli":"off"));return;}
        if(ask.kind==lp::Ask::IdOff){lp::actors().fakeId=false;say("id off: the porter-id getter answers the porter ("+lp::describeStats()+")");return;}
        if(ask.kind==lp::Ask::ActorOn||ask.kind==lp::Ask::IdOn){auto& a=lp::actors();const uint64_t real=a.porterActor.load();const char* what=ask.kind==lp::Ask::IdOn?"id on":"actor on";
            if(!lp::installed()||!real||!lpWatch||!lpWatch->redirect){say(std::string(what)+" refused: "+(!lp::installed()?"not installed":!real?"the porter's actor id is not learned yet":"no redirected group"));return;}
            if(!lpActorBlock){lpActorBlock=newParamPool(0x1000);if(!lpActorBlock){say(std::string(what)+" refused: no memory");return;}   // never freed
                size_t n=0;for(size_t want:{size_t(0x800),size_t(0x400),size_t(0x200)})if(sampler->read(real,lpActorBlock,want)){n=want;break;}
                if(!n){say(std::string(what)+" refused: the porter's actor is unreadable");return;}
                lpActorCopied=n;}
            const uint64_t weak=lpWatch->body+mod::game::WeakPtrRTTITarget::Bias;std::memcpy(lpActorBlock+lp::ActorEntityWeak,&weak,8);
            if(const auto at=lpPlace(lpWatch->body))std::memcpy(lpActorBlock+lp::ActorPlace,at->data(),24);
            lpActorBody=lpWatch->body;a.standin=uint64_t(lpActorBlock);if(ask.kind==lp::Ask::IdOn)a.fakeId=true;else a.replace=true;
            std::ostringstream o;o<<what<<": porter id 0x"<<std::hex<<a.porterId.load()<<" actor 0x"<<real<<" -> stand-in 0x"<<uint64_t(lpActorBlock)<<std::dec<<" ("<<lpActorCopied<<" bytes copied), body entity "<<mod::bosstrap::hexText(lpActorBody)
                <<(ask.kind==lp::Ask::IdOn?", the getter answers id "+std::to_string(lp::FakeId)+" in a context":"");say(o.str());return;}
        if(!(config.puppetProbe&&!cargoCommand.empty())){say("refused: needs puppet_probe (the lab's command files)");return;}
        if(ask.body>=targetBodies.size()){say("refused: no body "+std::to_string(ask.body)+" in the last targetinfo (run targetinfo first)");return;}
        uint32_t key=ask.group;
        if(ask.last){key=mod::multitarget::newestLive(spawnReg.groups(),[](const sr::Group& x){return x.state==sr::State::Alive;});if(!key){say("refused: no live registry group (last)");return;}}
        auto g=spawnReg.groups().find(key);
        if(g==spawnReg.groups().end()||g->second.state!=sr::State::Alive){say("refused: group "+std::to_string(key)+" is not a live registry group");return;}
        const uint64_t body=targetBodies[ask.body].entity;const auto bodyAt=lpPlace(body);
        LpWatch w;w.group=key;w.body=body;w.since=mod::nowMs();w.redirect=ask.kind==lp::Ask::On;
        for(auto a:groupActors(key,g->second))if(a)w.actors.push_back(a);
        if(!w.redirect){lpWatch=w;say("watch only: group "+std::to_string(key)+" "+g->second.p.kind+" ("+std::to_string(w.actors.size())+" members), body "+std::to_string(ask.body)+" "+targetBodies[ask.body].label);return;}
        const uint64_t real=lpRealPlayer();if(!real){say("refused: no local Player in the manager");return;}
        if(!lp::installed()){
            auto t=lp::gameTargets(sampler->base);std::array<uint64_t,lp::Slots.size()> fns{};for(size_t i=0;i<fns.size();++i)fns[i]=sampler->base+lp::Slots[i].fn;
            // The porter-id getter through the live manager's own vtable (live lp27: the static 0x3e1b408 copy is not the one called).
            {uint64_t mgr=0,vt=0,fn=0;
             if(sampler->read(sampler->base+lp::ActorManagerSlot,&mgr,8)&&mgr&&sampler->read(mgr,&vt,8)&&vt&&sampler->read(vt+0x40,&fn,8)&&fn==sampler->base+lp::IdGetterFn){
                 t.idSlot=vt+0x40;std::ostringstream o;o<<"porter-id getter: the live manager's vtable 0x"<<std::hex<<vt<<" (image+0x"<<(vt-sampler->base)<<") slot +0x40";say(o.str());}
             else{t.idSlot=0;say("porter-id getter not hooked: the live manager's vtable slot +0x40 is not 0x2f0fe20");}}
            if(auto why=lp::verify(t,fns);!why.empty()){say("refused: "+why);return;}
            try{lp::install(t);}catch(const std::exception& e){say(std::string("refused: install failed: ")+e.what());return;}
            lp::actors().porterWeak=anchorNow().entity+mod::game::WeakPtrRTTITarget::Bias;   // the porter's actor holds his entity + 0x20 at +0x68 (mule_goal.h)
            say("installed (TLS index "+std::to_string(lp::tlsIndex())+", game thread "+std::to_string(currentThread())+")");}
        LpStandin* st=nullptr;for(auto& x:lpStandins)if(x.body==body)st=&x;
        if(!st){if(lpStandins.size()>=lp::MaxStandins){say("refused: stand-ins full");return;}
            auto* b=newParamPool(0x1000);if(!b){say("refused: no memory");return;}   // never freed: AI daemons keep the pointer
            std::vector<uint8_t> copy(lp::PlayerGameSize);if(!sampler->read(real,copy.data(),copy.size())){say("refused: the real Player is unreadable");return;}
            lp::fill(b,copy.data(),body,bodyAt?bodyAt->data():nullptr);lpStandins.push_back({body,b});st=&lpStandins.back();}
        std::array<double,3> realAt{};sampler->read(real+lp::PlayerPosition,realAt.data(),24);const auto porterAt=lpPlace(anchorNow().entity);
        std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"group "<<key<<" "<<g->second.p.kind<<" -> body "<<ask.body<<" "<<targetBodies[ask.body].label<<" entity "<<mod::bosstrap::hexText(body)
            <<" stand-in "<<mod::bosstrap::hexText(uint64_t(st->block))<<" (real Player "<<mod::bosstrap::hexText(real)<<" +0x520 "<<realAt[0]<<","<<realAt[1]<<","<<realAt[2];
        if(porterAt)o<<"; porter entity +0xc8 "<<(*porterAt)[0]<<","<<(*porterAt)[1]<<","<<(*porterAt)[2];
        if(bodyAt)o<<"; body "<<(*bodyAt)[0]<<","<<(*bodyAt)[1]<<","<<(*bodyAt)[2];
        o<<")";say(o.str());
        w.standin=uint64_t(st->block);lpWatch=w;lp::seen().on=true;lpRegister();   // sampling finds the member's camp (lpRegister)
    }
    void Runtime::lpSeen(){
        namespace lp=mod::lpredirect;std::vector<uint64_t> keys;
        if(lpWatch)for(auto a:lpWatch->actors){const auto c=mod::mulegoal::read(*sampler,sampler->base,a);keys.push_back(a);if(c.entity&&*c.entity)keys.push_back(*c.entity);if(c.ai&&*c.ai)keys.push_back(*c.ai);}
        if(keys.empty()){note("LPREDIRECT seen refused: no watched group (lpredirect [watch] GROUP BODY first)\n");return;}
        for(size_t i=0;i<lp::Slots.size();++i){size_t n=0,inside=0,holds=0;std::ostringstream o;
            for(auto& x:lp::seen().v[i]){const uint64_t t=x.load();if(!t)continue;++n;
                for(size_t k=0;k<keys.size();++k){if(t>=keys[k]&&t<keys[k]+0x8000){++inside;o<<" key"<<k<<"+0x"<<std::hex<<(t-keys[k])<<std::dec;}}
                std::array<uint64_t,0x80> q{};if(sampler->read(t,q.data(),sizeof q))for(size_t j=0;j<q.size();++j)for(size_t k=0;k<keys.size();++k)
                    if(q[j]==keys[k]||q[j]==keys[k]+mod::game::WeakPtrRTTITarget::Bias){++holds;o<<" [0x"<<std::hex<<t<<"+0x"<<8*j<<"]=key"<<std::dec<<k<<(q[j]!=keys[k]?"+0x20":"");}}
            note(("LPREDIRECT seen "+std::string(lp::Slots[i].name)+": "+std::to_string(n)+" distinct, inside "+std::to_string(inside)+", holding "+std::to_string(holds)+o.str()+"\n").c_str());}
        std::ostringstream o;for(size_t k=0;k<keys.size();++k)o<<" key"<<k<<" 0x"<<std::hex<<keys[k]<<std::dec;note(("LPREDIRECT seen keys (actor, entity, AI per member):"+o.str()+"\n").c_str());
        for(size_t c=0;c<lp::Slots.size();++c){if(std::string(lp::Slots[c].name)!="mulecp+e8")continue;
            for(auto& x:lp::seen().v[c]){const uint64_t cp=x.load();if(!cp)continue;int32_t n=0;uint64_t arr=0;std::ostringstream q;q<<std::hex<<"LPREDIRECT camp 0x"<<cp;
                if(sampler->read(cp+0x4c0,&n,4)&&n>0&&n<=256&&sampler->read(cp+0x4c8,&arr,8)&&arr){std::vector<uint64_t> it(static_cast<size_t>(std::min(n,8)));sampler->read(arr,it.data(),8*it.size());q<<std::dec<<" MULEs "<<n<<std::hex<<":";for(auto v:it)q<<" 0x"<<v;}
                else q<<std::dec<<" MULEs "<<n<<" (no list)";
                note((q.str()+"\n").c_str());}}
    }
    void Runtime::lpScan(){
        namespace lp=mod::lpredirect;namespace mg=mod::mulegoal;
        if(!lpWatch){note("LPREDIRECT scan refused: no watched group\n");return;}
        const uint64_t E=anchorNow().entity,P=lpRealPlayer(),A=lp::actors().porterActor.load();
        struct Want {uint64_t v;const char* what;};const std::vector<Want> wants{{E,"porter entity"},{E+0x20,"porter entity+0x20"},{A,"porter actor"},{P,"Player"},{P+lp::PlayerStatus,"Player status"},{E+0x38,"porter entity+0x38"}};
        for(auto a:lpWatch->actors){const auto c=mg::read(*sampler,sampler->base,a);
            std::vector<std::pair<std::string,std::pair<uint64_t,size_t>>> areas{{"actor",{a,0x2000}}};
            if(c.entity&&*c.entity)areas.push_back({"entity",{*c.entity,0x1000}});
            if(c.ai&&*c.ai)areas.push_back({"AI",{*c.ai,0x6000}});
            if(c.entity&&*c.entity){int32_t n=0;uint64_t arr=0;
                if(sampler->read(*c.entity+mg::ComponentCount,&n,4)&&n>0&&n<=int32_t(mg::MaxComponents)&&sampler->read(*c.entity+mg::ComponentArray,&arr,8)&&arr)
                    for(int32_t i=0;i<n;++i){uint64_t comp=0,vt=0;if(sampler->read(arr+8*uint64_t(i),&comp,8)&&comp&&sampler->read(comp,&vt,8)){std::ostringstream o;o<<"comp"<<i<<"(vt image+0x"<<std::hex<<(vt-sampler->base)<<")";areas.push_back({o.str(),{comp,0x600}});}}}
            size_t hits=0;
            for(const auto& [name,ar]:areas){std::vector<uint64_t> q(ar.second/8);
                for(size_t off=0;off<ar.second;off+=0x200){const size_t n=std::min<size_t>(0x200,ar.second-off);if(!sampler->read(ar.first+off,reinterpret_cast<uint8_t*>(q.data())+off,n))std::memset(reinterpret_cast<uint8_t*>(q.data())+off,0,n);}
                for(size_t j=0;j<q.size();++j)for(const auto& w:wants)if(w.v&&q[j]==w.v){++hits;std::ostringstream o;o<<"LPREDIRECT scan actor "<<mod::bosstrap::hexText(a)<<" "<<name<<" 0x"<<std::hex<<ar.first<<"+0x"<<8*j<<std::dec<<" = "<<w.what<<"\n";note(o.str().c_str());}}
            // One pointer deeper from the AI: every qword of the AI that points into the heap near it, 0x400 bytes there.
            if(c.ai&&*c.ai){std::vector<uint64_t> q(0x6000/8);for(size_t off=0;off<0x6000;off+=0x200)if(!sampler->read(*c.ai+off,reinterpret_cast<uint8_t*>(q.data())+off,0x200))std::memset(reinterpret_cast<uint8_t*>(q.data())+off,0,0x200);
                std::set<uint64_t> done;size_t deep=0;
                for(size_t j=0;j<q.size();++j){const uint64_t p=q[j];if(p<0x10000000000ull||p>0x7ff000000000ull||(p&7)||!done.insert(p).second||done.size()>4000)continue;
                    std::array<uint64_t,0x80> r{};if(!sampler->read(p,r.data(),sizeof r))continue;++deep;
                    for(size_t k=0;k<r.size();++k)for(const auto& w:wants)if(w.v&&r[k]==w.v){++hits;std::ostringstream o;o<<"LPREDIRECT scan actor "<<mod::bosstrap::hexText(a)<<" AI+0x"<<std::hex<<8*j<<" -> 0x"<<p<<"+0x"<<8*k<<" (its qword 0 0x"<<r[0];
                        if(r[0]>sampler->base&&r[0]<sampler->base+0x10000000)o<<" = image+0x"<<(r[0]-sampler->base);
                        o<<"; head";for(size_t h=0;h<6;++h)o<<" "<<r[h];o<<")"<<std::dec<<" = "<<w.what<<"\n";note(o.str().c_str());}}
                note(("LPREDIRECT scan actor "+mod::bosstrap::hexText(a)+": "+std::to_string(deep)+" objects one pointer from the AI read\n").c_str());}
            note(("LPREDIRECT scan actor "+mod::bosstrap::hexText(a)+": "+std::to_string(hits)+" hit(s) in "+std::to_string(areas.size())+" areas\n").c_str());}
    }
    void Runtime::lpRegister(){
        namespace lp=mod::lpredirect;namespace mg=mod::mulegoal;if(!lpWatch||!lpWatch->redirect||!lpWatch->standin)return;auto& w=*lpWatch;
        for(auto a:w.actors){const auto chain=mg::read(*sampler,sampler->base,a);
            std::vector<uint64_t> keys{a};if(chain.entity&&*chain.entity)keys.push_back(*chain.entity);if(chain.ai&&*chain.ai)keys.push_back(*chain.ai);
            size_t added=0;for(auto k:keys)if(lp::table().find(k)!=w.standin){added+=lp::table().add(k,w.standin);}
            // Its camp (DSMuleCPGameActor, the camp MULEs at CP+0x4c8[CP+0x4c0]; static 2026-11-28): every sampled camp
            // whose list holds this member's actor, entity (or weak) or AI is keyed too, so the camp's sensing and
            // combat requests run in the puppet context.
            if(lp::seen().on)for(size_t c=0;c<lp::Slots.size();++c){if(std::string(lp::Slots[c].name)!="mulecp+e8")continue;
                for(auto& x:lp::seen().v[c]){const uint64_t cp=x.load();if(!cp||lp::table().find(cp)==w.standin)continue;
                    int32_t n=0;uint64_t arr=0;if(!sampler->read(cp+0x4c0,&n,4)||n<=0||n>256||!sampler->read(cp+0x4c8,&arr,8)||!arr)continue;
                    std::vector<uint64_t> items(static_cast<size_t>(n));if(!sampler->read(arr,items.data(),8*items.size()))continue;
                    for(auto it:items){bool hit=false;for(auto k:keys)hit=hit||it==k||it==k+mod::game::WeakPtrRTTITarget::Bias;
                        if(hit&&lp::table().add(cp,w.standin)){++added;note(("LPREDIRECT camp 0x"+[&]{std::ostringstream o;o<<std::hex<<cp;return o.str();}()+" holds member actor "+mod::bosstrap::hexText(a)+" ("+std::to_string(n)+" camp MULEs): keyed\n").c_str());break;}}}}
            if(added)note(("LPREDIRECT member actor "+mod::bosstrap::hexText(a)+" entity "+(chain.entity?mod::bosstrap::hexText(*chain.entity):std::string("?"))
                +" AI "+(chain.ai?mod::bosstrap::hexText(*chain.ai):std::string("?"))+": "+std::to_string(added)+" key(s) added\n").c_str());}
    }
    void Runtime::tickLpRedirect(uint64_t now){
        namespace lp=mod::lpredirect;if(!sampler)return;
        if(lp::installed())for(auto& s:lpStandins){const auto at=lpPlace(s.body);lp::refresh(s.block,s.body,at?at->data():nullptr);}
        if(lpActorBlock&&lpActorBody)if(const auto at=lpPlace(lpActorBody))std::memcpy(lpActorBlock+lp::ActorPlace,at->data(),24);
        if(!lpWatch)return;auto& w=*lpWatch;
        if(now>=w.registerAt){w.registerAt=now+500;lpRegister();}
        if(lpSwap&&w.redirect){const uint64_t E=anchorNow().entity;const auto poke=mod::mulegoal::nativePoke();
            for(auto a:w.actors){const auto c=mod::mulegoal::read(*sampler,sampler->base,a);uint64_t list=0;
                if(!c.ai||!*c.ai||!sampler->read(*c.ai+0x30,&list,8)||!list)continue;std::array<uint64_t,16> it{};if(!sampler->read(list,it.data(),sizeof it))continue;
                for(size_t k=0;k<it.size();++k)if(it[k]==E){const uint64_t b=w.body;poke(list+8*k,&b,8);if(lpSwaps++%200==0)note(("LPREDIRECT swap: AI+0x30 list entry "+std::to_string(k)+" of actor "+mod::bosstrap::hexText(a)+" porter -> body ("+std::to_string(lpSwaps)+" so far)\n").c_str());}}}
        static constexpr uint64_t marks[]{1000,5000,10000,15000,20000,30000,45000};constexpr unsigned N=sizeof marks/sizeof marks[0];
        if(w.told>=N||now-w.since<marks[w.told])return;
        const auto porter=lpPlace(anchorNow().entity),body=lpPlace(w.body);
        for(auto a:w.actors){std::array<double,3> at{};if(!sampler->read(a+mod::spawners::ActorPosition,at.data(),24))continue;
            auto d=[&](const std::optional<std::array<double,3>>& p){return p?std::hypot(at[0]-(*p)[0],at[1]-(*p)[1]):-1.0;};
            std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"after "<<marks[w.told]/1000<<" s group "<<w.group<<(w.redirect?" redirected":" watched")<<" actor "<<mod::bosstrap::hexText(a)<<" at "<<at[0]<<","<<at[1]<<" to porter "<<d(porter)<<" m, to body "<<d(body)<<" m";
            note(("LPREDIRECT "+o.str()+"\n").c_str());}
        if(w.redirect)note(("LPREDIRECT after "+std::to_string(marks[w.told]/1000)+" s: "+lp::describeStats()+"\n").c_str());
        ++w.told;
    }
    void Runtime::tickAiTargetWatch(uint64_t now){
        if(!aiTargetWatch||!sampler)return;auto& w=*aiTargetWatch;
        const bool first=w.at1&&now>=w.at1,last=now>=w.at5;if(!first&&!last)return;
        for(auto e:w.members)note(("AITARGET "+std::string(last?"5 s":"1 s")+" after, group "+std::to_string(w.group)+" body "+std::to_string(w.body)+" member"+mod::multitarget::describe(mod::multitarget::readMind(*sampler,sampler->base,e),sampler->base,targetBodies)+"\n").c_str());
        if(last)aiTargetWatch.reset();else w.at1=0;
    }
    void Runtime::runPerception(const mod::perception::Ask& a,bool gameContext){
        namespace pc=mod::perception;namespace ph=mod::perception::hooks;namespace sr=mod::spawnreg;
        const std::string verb=pc::verbName(a.verb);
        auto say=[this,&verb](const std::string& json){std::string j=json;j.insert(1,"\"by\":\"mod\",");note(("PERC "+verb+" "+j+"\n").c_str());};
        auto refuse=[this,&verb](const std::string& why){note(("PERC refused: "+verb+": "+why+"\n").c_str());};
#ifdef COOP_RELEASE
        const bool release=true;
#else
        const bool release=false;
#endif
        if(auto why=pc::refusal(pc::Gate{config.puppetProbe&&!cargoCommand.empty(),release,gameContext},a);!why.empty()){refuse(why);return;}
        if(!sampler){refuse("no reader");return;}
        const pc::Read read=[this](uint64_t at,void* out,size_t n){return sampler->read(at,out,n);};
        const pc::Write write=[](uint64_t at,const void* in,size_t n){return ph::poke(at,in,n);};
        pc::World w;w.base=sampler->base;w.porter=anchorNow().entity;w.porterAt=lpPlace(w.porter);
        if(targetBodies.size()>1)w.body=targetBodies[1].entity;
        if(percStim.on&&percStim.entity)w.body=percStim.entity;
        // The AI a selector names: a registry group's member through its actor's chain, else among the manager's AIs.
        auto resolve=[&](const pc::Sel& s,uint64_t& actor,std::string& why)->uint64_t{
            actor=0;
            if(s.kind==pc::Sel::Group||s.kind==pc::Sel::Last){
                uint32_t key=s.group;
                if(s.kind==pc::Sel::Last){key=mod::multitarget::newestLive(spawnReg.groups(),[](const sr::Group& x){return x.state==sr::State::Alive;});
                    if(!key){why="no live registry group (last)";return 0;}}
                auto g=spawnReg.groups().find(key);
                if(g==spawnReg.groups().end()||g->second.state!=sr::State::Alive){why="group "+std::to_string(key)+" is not a live registry group";return 0;}
                const auto as=groupActors(key,g->second);
                if(s.member>=as.size()||!as[s.member]){why="group "+std::to_string(key)+" has no member "+std::to_string(s.member);return 0;}
                actor=as[s.member];const auto c=mod::mulegoal::read(*sampler,sampler->base,actor);
                if(!c.ai||!*c.ai){why="member "+std::to_string(s.member)+" has no AI (actor "+mod::bosstrap::hexText(actor)+")";return 0;}
                return *c.ai;}
            const uint64_t ai=pc::pick(pc::aiList(read,w),s,w.base);
            if(!ai)why=s.kind==pc::Sel::Mule?"no MULE AI "+std::to_string(s.index)+" (the Kth nearest with the MULE notice filter)":"not an AI of the manager's list";
            return ai;};
        switch(a.verb){
        case pc::Ask::Mgr:say(pc::mgrJson(read,w));return;
        case pc::Ask::Ais:say(pc::aisJson(read,w,a.n));return;
        case pc::Ask::Stims:say(pc::stimsJson(read,w,a.n));return;
        case pc::Ask::Body:{
            if(a.n>=targetBodies.size()){refuse("no body "+std::to_string(a.n)+" in the last targetinfo (run targetinfo first)");return;}
            say(pc::bodyJson(read,w,targetBodies[a.n].entity,a.n));return;}
        case pc::Ask::Ai:{uint64_t actor=0;std::string why;const uint64_t ai=resolve(a.sel,actor,why);if(!ai){refuse(why);return;}
            std::string j=pc::aiJson(read,w,ai);j.insert(1,"\"actor\":\""+pc::hex(actor)+"\",");say(j);return;}
        case pc::Ask::FilterStat:say(pc::filterJson(ph::filters(),w.base));return;
        case pc::Ask::MuteStat:say(pc::muteJson(ph::mutes(),read,w.base));return;
        case pc::Ask::StimStat:say(pc::stimJson(percStim));return;
        default:break;}
        std::string why;if(!ph::available(why)){refuse(why);return;}
        switch(a.verb){
        case pc::Ask::FilterOn:{uint64_t actor=0;const uint64_t ai=resolve(a.sel,actor,why);if(!ai){refuse(why);return;}
            why=pc::filterInstall(ph::filters(),ai,a.mode,a.id,ph::filterFunction(),read,write);if(!why.empty()){refuse(why);return;}
            say(pc::filterJson(ph::filters(),w.base));return;}
        case pc::Ask::FilterOff:{unsigned skipped=0;const unsigned n=pc::filterRestore(ph::filters(),ph::filterFunction(),read,write,&skipped);
            std::string j=pc::filterJson(ph::filters(),w.base);j.insert(1,"\"restored\":"+std::to_string(n)+",\"skipped\":"+std::to_string(skipped)+",");say(j);return;}
        case pc::Ask::MuteOn:{uint64_t actor=0,comp=0;const uint64_t ai=resolve(a.sel,actor,why);if(!ai){refuse(why);return;}
            why=pc::muteInstall(ph::mutes(),w.base,ai,actor,a.mode,read,write,[](size_t n,bool x){return ph::allocate(n,x);},&comp);
            if(!why.empty()){refuse(why+(comp?" (component "+pc::hex(comp)+")":""));return;}
            say(pc::muteJson(ph::mutes(),read,w.base));return;}
        case pc::Ask::MuteOff:{unsigned skipped=0;const unsigned n=pc::muteRestore(ph::mutes(),read,write,&skipped);
            std::string j=pc::muteJson(ph::mutes(),read,w.base);j.insert(1,"\"restored\":"+std::to_string(n)+",\"skipped\":"+std::to_string(skipped)+",");say(j);return;}
        case pc::Ask::StimOff:percStim.on=false;percStim.why="off";say(pc::stimJson(percStim));return;
        case pc::Ask::StimOn:{
            if(a.n>=targetBodies.size()){refuse("no body "+std::to_string(a.n)+" in the last targetinfo (run targetinfo first)");return;}
            const uint64_t e=targetBodies[a.n].entity;uint64_t obj=0;
            if(!e||!sampler->read(e+pc::EntityObject,&obj,8)||!obj){refuse("body "+std::to_string(a.n)+" has no object at +0x170");return;}
            // The porter's own stimulus resource, copied with a finite Duration (the export refuses "for ever").
            const uint64_t comp=pc::visualComponent(read,w.base,w.porter);uint64_t res=0,sres=0;
            if(!comp||!sampler->read(comp+pc::ComponentResource,&res,8)||!res||!sampler->read(res+pc::ComponentResStim,&sres,8)||!sres){
                // No component (the live porter has none): his node in the global list carries the resource.
                uint64_t pobj=0;sres=w.porter&&sampler->read(w.porter+pc::EntityObject,&pobj,8)&&pobj?pc::nodeResource(read,w.base,pobj):0;
                if(!sres){refuse("the porter has no visual stimulus resource (no component, no node)");return;}}
            std::array<uint8_t,pc::ResourceSize> bytes{};if(!sampler->read(sres,bytes.data(),bytes.size())){refuse("the porter's stimulus resource is unreadable");return;}
            const auto timed=pc::timedResource(bytes,w.base,pc::StimDurationS);if(!timed){refuse("the porter's stimulus resource is not an AIVisualStimulusResource");return;}
            if(!percResource&&!(percResource=ph::allocate(pc::ResourceSize,false))){refuse("no memory");return;}   // never freed: nodes keep it
            std::memcpy(percResource,timed->data(),timed->size());
            const uint64_t now=mod::nowMs();
            percStim=pc::StimState{};percStim.on=true;percStim.body=a.n;percStim.entity=e;percStim.object=obj;percStim.resource=uint64_t(percResource);
            percStim.id=a.id;percStim.until=now+uint64_t(a.secs)*1000;percStim.next=now;
            say(pc::stimJson(percStim));return;}
        default:return;}
    }
    void Runtime::tickPerception(uint64_t now){
        namespace pc=mod::perception;namespace ph=mod::perception::hooks;
        if(!percStim.on||!sampler)return;
        if(now>=percStim.until){percStim.on=false;percStim.why="time";note(("PERC stim {\"by\":\"mod\","+pc::stimJson(percStim).substr(1)+"\n").c_str());return;}
        if(now<percStim.next)return;percStim.next=now+pc::StimEveryMs;
        uint64_t obj=0;if(!sampler->read(percStim.entity+pc::EntityObject,&obj,8)||obj!=percStim.object){
            percStim.on=false;percStim.why="the body's object changed";note(("PERC stim {\"by\":\"mod\","+pc::stimJson(percStim).substr(1)+"\n").c_str());return;}
        std::string why;if(ph::createStimulus(sampler->base,percStim.resource,percStim.entity,why))++percStim.made;else{++percStim.refused;percStim.why=why;}
        const pc::Read read=[this](uint64_t at,void* out,size_t n){return sampler->read(at,out,n);};
        const pc::Write write=[](uint64_t at,const void* in,size_t n){return ph::poke(at,in,n);};
        unsigned written=0;percStim.found+=pc::markNodes(read,write,sampler->base,percStim.object,percStim.id,&written);percStim.written+=written;
    }
    mod::writewatch::Format Runtime::writeWatchFormat(){
        mod::writewatch::Format f;f.module=mod::writewatch::engine::module;
        if(!sampler)return f;
        if(!writeWatchImageSize){uint32_t pe=0,size=0;   // SizeOfImage from the image's own PE header
            if(sampler->read(sampler->base+0x3c,&pe,4)&&pe<0x1000&&sampler->read(sampler->base+pe+0x50,&size,4))writeWatchImageSize=size;}
        f.image=sampler->base;f.imageSize=writeWatchImageSize;return f;}
    std::optional<uint64_t> Runtime::writeWatchAddress(const mod::writewatch::Where& w,std::string& why){
        namespace ww=mod::writewatch;namespace sr=mod::spawnreg;namespace mt=mod::multitarget;
        uint64_t start=0;
        switch(w.base){
        case ww::Base::Raw:start=w.value;break;
        case ww::Base::Image:start=sampler->base+w.value;break;
        case ww::Base::Porter:start=anchorNow().entity;if(!start){why="no porter";return std::nullopt;}break;
        case ww::Base::Member:{
            const auto& gs=spawnReg.groups();uint32_t key=w.group;
            if(w.last){key=mt::newestLive(gs,[](const sr::Group& x){return x.state==sr::State::Alive;});
                if(!key){why="no live registry group";return std::nullopt;}}
            auto g=gs.find(key);
            if(g==gs.end()||g->second.state!=sr::State::Alive){why="group "+std::to_string(key)+" is not a live registry group";return std::nullopt;}
            std::optional<mod::bossstate::Snapshot> snap;
#ifndef MOD_FAKE_NETWORK
            try{snap=mod::bossstate::read(*sampler,anchorNow().entity);}catch(const std::exception& e){noteLimited("bossstate-read",30000,std::string("BOSSSTATE read failed (the actors are not seen this tick): ")+e.what());}
#endif
            const auto places=memberPlaces(key,g->second,snap);
            if(w.member>=places.size()||!places[w.member].first){why="group "+std::to_string(key)+" "+g->second.p.kind+" has no member "+std::to_string(w.member)+" with an actor ("+std::to_string(places.size())+" listed)";return std::nullopt;}
            const uint64_t actor=places[w.member].first;
            if(!w.entity){start=actor;break;}
            const auto* k=mod::spawnkinds::find(g->second.p.kind);
            if(k&&k->family==sr::Family::Boss){if(snap)for(const auto& a:snap->actors)if(a.address==actor)start=a.entity;}
            else start=mt::actorEntity(*sampler,actor);
            if(!start){why="member "+std::to_string(w.member)+" of group "+std::to_string(key)+" has no entity (not realized)";return std::nullopt;}
            break;}
        case ww::Base::Body:{
            const auto anchor=anchorNow();
            if(w.index==0){start=anchor.entity;if(!start){why="no porter";return std::nullopt;}break;}
            // As targetinfo numbers them: the other-player bodies nearest the porter first.
            mt::Vec3 porter{0,0,0};if(anchor.pose.available)porter={anchor.pose.position[0],anchor.pose.position[1],anchor.pose.position[2]};
            std::vector<std::pair<double,uint64_t>> bodies;
            for(const auto& [label,e]:playerBodies()){const auto t=mt::readTarget(*sampler,sampler->base,e,label);
                bodies.push_back({t.position?std::hypot((*t.position)[0]-porter[0],(*t.position)[1]-porter[1],(*t.position)[2]-porter[2]):1e18,e});}
            std::stable_sort(bodies.begin(),bodies.end(),[](const auto& a,const auto& b){return a.first<b.first;});
            if(w.index>bodies.size()){why="no body "+std::to_string(w.index)+" ("+std::to_string(bodies.size())+" other-player bodies)";return std::nullopt;}
            start=bodies[w.index-1].second;break;}
        case ww::Base::Gazer:case ww::Base::Hunter:{
            if(!cache.available){why="the porter's place is unknown";return std::nullopt;}
            const std::array<double,3> porter{cache.local.position[0],cache.local.position[2],cache.local.position[1]};   // presence axes to the game's
            const auto v=ww::gazers(*sampler,porter,w.base==ww::Base::Hunter);
            if(w.index>=v.size()){why="no "+std::string(w.base==ww::Base::Hunter?"hunting":"resting")+" gazer "+std::to_string(w.index)+" ("+std::to_string(v.size())+" live)";return std::nullopt;}
            start=v[w.index].actor;
            note(("WATCH "+std::string(w.base==ww::Base::Hunter?"hunter ":"gazer ")+std::to_string(w.index)+": actor "+mod::bosstrap::hexText(start)+" state "+std::to_string(v[w.index].state)+" at "+std::to_string(int(v[w.index].distance))+" m\n").c_str());
            break;}
        case ww::Base::Hit:{
            const auto r=writeWatch.reg(w.index,w.reg,&why);
            if(!r)return std::nullopt;
            start=*r;break;}
        }
        return ww::follow(start,w.steps,[this](uint64_t at,uint64_t& v){return sampler->read(at,&v,8);},why);
    }
    void Runtime::writeWatchCleared(unsigned slot,const std::string& why){
        note(("WATCH slot "+std::to_string(slot)+" cleared ("+why+"): its table follows\n").c_str());
        for(const auto& l:writeWatch.report(slot,writeWatchFormat()))note((l+"\n").c_str());}
    void Runtime::runWriteWatch(const mod::writewatch::Command& c){
        namespace ww=mod::writewatch;
        if(!c.error.empty()){note(("WATCH refused: "+c.error+"\n").c_str());return;}
        if(c.verb==ww::Verb::Report){for(const auto& l:writeWatch.report(c.slot,writeWatchFormat()))note((l+"\n").c_str());return;}
        if(c.verb==ww::Verb::List){for(const auto& l:writeWatch.list(mod::nowMs(),ww::engine::status()))note((l+"\n").c_str());return;}
        if(c.verb==ww::Verb::Off){const auto v=writeWatch.off(c.slot);
            if(v.empty()){note("WATCH off: nothing armed\n");return;}
            ww::engine::want(writeWatch.desired());for(auto i:v)writeWatchCleared(i,"off");return;}
        ww::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();
#ifdef COOP_RELEASE
        g.release=true;
#endif
        g.engine=ww::engine::available(g.engineWhy);
        if(auto why=ww::refusal(g);!why.empty()){note(("WATCH refused: "+why+"\n").c_str());return;}
        if(!sampler){note("WATCH refused: no reader\n");return;}
        std::string why;const auto at=writeWatchAddress(c.arm.where,why);
        if(!at){note(("WATCH refused: "+c.arm.where.text+": "+why+"\n").c_str());return;}
        if(auto bad=ww::check(*at,c.arm.len,c.arm.type);!bad.empty()){note(("WATCH refused: "+c.arm.where.text+" = "+mod::bosstrap::hexText(*at)+": "+bad+"\n").c_str());return;}
        uint64_t value=0;
        if(!sampler->read(*at,&value,c.arm.len)){note(("WATCH refused: "+c.arm.where.text+" = "+mod::bosstrap::hexText(*at)+" is unreadable\n").c_str());return;}
        const auto r=writeWatch.arm(c.arm,*at,value,mod::nowMs(),c.arm.where.text);
        if(!r.slot){note(("WATCH refused: "+r.why+"\n").c_str());return;}
        ww::engine::want(writeWatch.desired());
        std::ostringstream o;o<<"WATCH slot "<<*r.slot<<" armed: "<<c.arm.where.text<<" = "<<ww::where(*at,writeWatchFormat())<<" ("<<mod::bosstrap::hexText(*at)<<") len "<<c.arm.len
            <<" "<<ww::typeName(c.arm.type)<<" value "<<mod::bosstrap::hexText(value)<<" for "<<c.arm.secs<<" s or "<<c.arm.hits<<" hits; every thread within "<<ww::SweepMs<<" ms\n";
        note(o.str().c_str());
    }
    void Runtime::tickWriteWatch(uint64_t now){
        namespace ww=mod::writewatch;
        if(now<writeWatchAt)return;writeWatchAt=now+ww::NewLinesEveryMs;
        for(const auto& l:writeWatch.fresh(writeWatchFormat()))note((l+"\n").c_str());
        const auto gone=writeWatch.expire(now);
        if(!gone.empty()){ww::engine::want(writeWatch.desired());for(const auto& [slot,why]:gone)writeWatchCleared(slot,why);}
        const auto s=ww::engine::status();
        if(s.applied&&s.applied!=writeWatchTold&&s.applied==writeWatch.desired().generation){writeWatchTold=s.applied;
            std::ostringstream o;o<<"WATCH registers "<<(writeWatch.any()?"set":"cleared")<<" on "<<s.threads<<" threads (generation "<<s.applied<<", failed "<<s.failed<<", foreign "<<s.foreign<<")\n";note(o.str().c_str());}
        if(writeWatchRunning&&!s.running)note("WATCH handler removed: no debug register of ours is left on any thread\n");
        writeWatchRunning=s.running;
    }
    double Runtime::processMb(){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        PROCESS_MEMORY_COUNTERS_EX m{};if(K32GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),sizeof m))return double(m.PrivateUsage)/1048576.0;
#endif
        return 0;}
    bool Runtime::bodiesKept(const mod::spawnreg::Group& g,uint64_t now){
        return g.state==mod::spawnreg::State::Gone&&g.byLife&&g.fellAt&&now<g.fellAt+mod::spawnreg::BodyMs;}
    void Runtime::tickSpawnReg(uint64_t now){
#ifndef MOD_FAKE_NETWORK
        if(sampler)tickSpawnMode(now);
#endif
        if(!spawnRegReady)return;
        mod::spawnreg::Look look;
#ifdef MOD_FAKE_NETWORK
        look={true,1,1};
#else
        if(!sampler)return;
        const auto l=spawnLook();look.loaded=l.loaded&&l.inWorld;look.porter=l.porter;
        {const auto going=worldGoing();look.gameOver=going.first;look.loading=going.second;}
        sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&look.manager,8);
        {const auto anchor=anchorNow();if(anchor.pose.available){look.porterKnown=true;look.porterAt=mod::puppet::transform(anchor.pose).position;}}   // until.far
        auto log=[this](const std::string& row){note(row.c_str());};
        {uint64_t worldReg=0;sampler->read(sampler->base+mod::patrolpath::WorldRegistrySlot,&worldReg,8);
         if(patrolPaths.world(worldReg,look.manager,look.porter,look.loaded&&!look.gameOver&&!look.loading,log))patrolVisits.clear();}
        // One weapon slot round for every paced pool this tick: the registry's MULE groups and its soldiers.
        if(spawnReg.busy()||!spawnMules.empty())ensureWeaponSlots();
        trimWeaponSlots(now);
        mod::muleat::slotRound(*sampler);
        struct RoundEnd{~RoundEnd(){mod::muleat::slotRoundEnd();}} roundEnd;
        paceSoldiers(log);
        // The groups' own spawners: each MULE group's stream finished, each BT group's rain renewed; a group the registry
        // no longer holds (another world, refused) has what is left given back by its own State or Holder.
        if(muleAtApi)for(auto it=spawnMules.begin();it!=spawnMules.end();){
            auto gate=muleAtGate(true);gate.lab=false;
            try{mod::muleat::tick(*sampler,gate,*muleAtApi,it->second,log);}catch(const std::exception& e){note((std::string("SPAWNREG MULEs: ")+e.what()+"\n").c_str());}
            const auto g=spawnReg.groups().find(it->first);
            const bool held=g!=spawnReg.groups().end()&&(g->second.state==mod::spawnreg::State::Placing||g->second.state==mod::spawnreg::State::Alive||g->second.state==mod::spawnreg::State::Releasing
                ||bodiesKept(g->second,now));
            if(!held&&!it->second.pending){
                if(patrolApi&&patrolPaths.forGroup(it->first))patrolPaths.detachGroup(*sampler,it->first,patrolGate(true),*patrolApi,log);
                if(mod::muleat::release(*sampler,gate,*muleAtApi,it->second,log)&&mod::muleat::drop(*sampler,gate,*muleAtApi,it->second,log)){
                    if(patrolApi&&patrolPaths.forGroup(it->first))patrolPaths.teardownGroup(*sampler,sampler->base,it->first,patrolGate(true),*patrolApi,log);
                    it=spawnMules.erase(it);continue;}}
            ++it;}
        for(auto it=spawnBts.begin();it!=spawnBts.end();){
            auto gate=btAreasGate(true);gate.lab=false;gate.job=true;const uint64_t porter=anchorNow().entity;
            it->second.tick(*sampler,porter,now,gate,btAreasAdapter(),log);
            const auto g=spawnReg.groups().find(it->first);
            const bool held=g!=spawnReg.groups().end()&&(g->second.state==mod::spawnreg::State::Placing||g->second.state==mod::spawnreg::State::Alive||g->second.state==mod::spawnreg::State::Releasing
                ||bodiesKept(g->second,now));
            if(!held&&it->second.releaseAll(*sampler,porter,now,gate,btAreasAdapter(),log)&&it->second.drop(*sampler,porter,now,gate,btAreasAdapter(),log)){it=spawnBts.erase(it);continue;}
            ++it;}
#endif
        try{spawnFront.step(look,now);}catch(const std::exception& e){note((std::string("SPAWNREG step unavailable: ")+e.what()+"\n").c_str());}
#ifndef MOD_FAKE_NETWORK
        // Tear down any mod-owned patrol path whose group has ended (despawn, until.*, beaten, job end, refused).
        if(patrolApi)for(uint32_t pk:patrolPaths.groupKeys()){
            const auto g=spawnReg.groups().find(pk);
            const bool held=g!=spawnReg.groups().end()&&(g->second.state==mod::spawnreg::State::Placing||g->second.state==mod::spawnreg::State::Alive||g->second.state==mod::spawnreg::State::Releasing
                ||bodiesKept(g->second,now));   // its members still in the world: their path stays until they are given back
            if(!held)patrolPaths.teardownGroup(*sampler,sampler->base,pk,patrolGate(true),*patrolApi,log);}
#endif
        mstateTick(now);   // the live matrix's timings and mreset (mstate_glue.inc)
        tarStructsTick(now);   // structures spared in boss traps' tar (tarstructs_glue.inc)
        ownLoading=!look.loaded||look.gameOver||look.loading;   // this game's Sam cannot be fought (ownAble)
#ifndef MOD_FAKE_NETWORK
        if(look.loaded&&!look.gameOver&&!look.loading){leashGroups(now);tickPuppets(now);}
        // The hands' evidence (live hd2/hg7: a crowd was kept at H+0x158 and never showed, H+0x140 stayed 0): while a hands
        // group lives, the hunter manager (0x200 bytes) and the object it keeps (0x200 bytes) read twice a second, what
        // changed logged, at most HandsWatchLines lines.
        if(now>=handsWatchAt&&handsWatchLines<HandsWatchLines){handsWatchAt=now+500;bool live=false;
            for(const auto& [key,g]:spawnReg.groups())live=live||(g.p.kind=="hands"&&(g.state==mod::spawnreg::State::Alive||g.state==mod::spawnreg::State::Placing));
            uint64_t H=0;if(live&&sampler->read(sampler->base+mod::btareas::HunterManagerSlot,&H,8)&&H){
                auto watchBytes=[&](mod::spawnreg::ByteWatch& bw,uint64_t at,const char* what){
                    std::vector<uint8_t> bytes(0x200);if(!at||!sampler->read(at,bytes.data(),bytes.size()))return;
                    const auto d=bw.step(bytes);if(d.empty())return;++handsWatchLines;note(("HANDS "+std::string(what)+" "+mod::bosstrap::hexText(at)+": "+d+"\n").c_str());};
                watchBytes(handsManagerBytes,H,"hunter manager");
                watchBytes(handsCrowdBytes,mod::btareas::huntersHeld(*sampler),"crowd object");}}
#endif
    }
    uint32_t Runtime::mstatePresent(const mod::spawnreg::Group& g){
        const auto* k=mod::spawnkinds::find(g.p.kind);if(!k||k->family!=mod::spawnreg::Family::Boss)return 0;
        uint32_t n=0;namespace ba=mod::bossapi;
        for(auto m:g.members){auto b=bosses.bosses().find(uint32_t(m));if(b!=bosses.bosses().end()&&b->second.state!=ba::State::Gone&&b->second.state!=ba::State::Refused)++n;}
        return n;}
    size_t Runtime::mstateLoaded(){
        size_t in=0;for(const auto& name:spawnModeKinds){if(const auto b=mod::bossapi::kindNamed(name))in+=bosses.loaded(*b);else in+=spawnReg.loaded(name);}return in;}
    uint32_t Runtime::mstateHumans(const mod::spawnreg::Group& g){
        const auto k=mod::humanload::kindNamed(g.p.kind);if(!k)return 0;namespace hl=mod::humanload;using mod::spawnreg::stillOwned;
        const auto f=hl::family(*k);
        return f==hl::Family::Soldier?stillOwned(warriorMade.owned,g.members):f==hl::Family::Higgs?stillOwned(higgsMade.owned,g.members)
            :f==hl::Family::Cliff?stillOwned(cliffMade.owned,g.members):stillOwned(actorMade.owned,g.members);}
    std::vector<mod::bossapi::Vec3> Runtime::mstatePoints(){
        std::vector<mod::bossapi::Vec3> v;
        for(const auto& [k,g]:spawnReg.groups()){if(k<mstateRowFrom)continue;v.push_back(g.p.at);
            for(size_t i=0;i<g.p.count&&i<64;++i)v.push_back(mod::mstate::homeOf(g.p,i));}
        return v;}
    mod::mstate::Census Runtime::mstateCensus(uint64_t now){
        namespace sr=mod::spawnreg;mod::mstate::Census c;
        for(const auto& [k,g]:spawnReg.groups()){
            if(g.state==sr::State::Queued||g.state==sr::State::Placing||g.state==sr::State::Alive||g.state==sr::State::Releasing)++c.groups;
            c.bosses+=mstatePresent(g);
            if(k>=mstateRowFrom)c.humans+=mstateHumans(g);}
        c.mules=spawnMules.size();c.bts=spawnBts.size();c.drops=pendingDrops.size();c.paths=patrolPaths.count();
#ifndef MOD_FAKE_NETWORK
        if(!sampler){c.world=false;return c;}
        {const auto l=spawnLook();const auto going=worldGoing();c.world=l.loaded&&l.inWorld&&l.porter&&!going.first&&!going.second;}
        if(c.world){auto centres=placedSpheres.centres(now);for(const auto& p:mstatePoints())centres.push_back(p);
            if(const size_t k=mod::bossapi::removeSpheresAt(*sampler,centres,[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);}))
                note(("MRESET took out "+std::to_string(k)+" cleared sphere(s) at the row's points\n").c_str());
            for(const auto& s:mod::spawners::clearedSpheres(*sampler,sampler->base))
                for(const auto& p:centres)if(std::hypot(double(s[0])-p[0],double(s[1])-p[1])<=mod::bossapi::SphereNear){++c.spheres;break;}}
#else
        (void)now;
#endif
        return c;}
    void Runtime::mstateTick(uint64_t now){
#ifndef MOD_FAKE_NETWORK
        if(sampler){const uint64_t porter=anchorNow().entity;std::optional<bool> caught;
            if(porter){const auto v=mod::vitals::read(*sampler,porter);if(v.known)caught=v.caught;}
            porterWatch.observe(caught,worldGoing().first,now);
            for(const auto& [key,g]:spawnReg.groups()){
                if(g.state!=mod::spawnreg::State::Alive||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
                for(uint64_t a:groupActors(key,g)){
                    const auto mp=mod::patrolpath::readMemberPatrol(*sampler,sampler->base,a);
                    if(mp.activePath&&mp.node&&patrolPaths.isOurs(mp.activePath))patrolVisits.observe(a,*mp.node);}}}
#endif
        // Nodes reached by the forced-destination steering are counted where it advances (leashGroups, patrolVisits.steered).
        mstateTimes.observe(spawnReg.groups(),now,[this](const mod::spawnreg::Group& g){return mstatePresent(g);});
        mstateTimes.mode(spawnModeOn,spawnModeAt,mstateLoaded(),spawnModeKinds.size(),now);
        if(!mstateReset.active()||now<mstateAt)return;
        mstateAt=now+250;
        if(auto line=mstateReset.step(mstateCensus(now),now))note((*line+"\n").c_str());}
    void Runtime::runMReset(uint64_t timeoutMs){
        if(!(config.puppetProbe&&!cargoCommand.empty())){note("MRESET refused: needs puppet_probe (the lab's command files)\n");return;}
        spawnRegSetup();const uint64_t now=mod::nowMs();
        mstateRowFrom=mstateReset.firstKey();   // the last row's groups: their spheres and actors are what is checked
        const uint32_t first=mod::mstate::nextKey(spawnReg.groups());const size_t n=spawnFront.releaseAll();
        mstateReset.ask(now,first,timeoutMs);mstateAt=0;patrolVisits.clear();
        patrolPaths.resetCounts();patrolBorrowed=0;patrolStalls=0;if(!patrolPaths.count())patrolBase.reset();
        note(("MRESET row=asked released="+std::to_string(n)+" first_key="+std::to_string(first)+" timeout_ms="+std::to_string(timeoutMs)+"\n").c_str());
        tickSpawnReg(now);}
    Runtime::MstateLook Runtime::mstateLook(){
        MstateLook l;
#ifndef MOD_FAKE_NETWORK
        if(sampler){const auto a=anchorNow();
            if(a.entity&&a.pose.available)l.porter=mod::puppet::transform(a.pose).position;
            if(a.entity)sampler->read(a.entity+mod::multitarget::EntityAiObject,&l.porterObject,8);
            try{l.snap=mod::bossstate::read(*sampler,a.entity);}catch(const std::exception& e){noteLimited("bossstate-read",30000,std::string("BOSSSTATE read failed (the actors are not seen this tick): ")+e.what());}}
#endif
        return l;}
    bool Runtime::mstateAllowed(const char* what){
        if(config.puppetProbe&&!cargoCommand.empty()){spawnRegSetup();return true;}
        note((std::string(what)+" refused: needs puppet_probe (the lab's command files)\n").c_str());return false;}
    void Runtime::runSpawnMembers(const mod::mstate::MembersAsk& ask){
        namespace ms=mod::mstate;if(!mstateAllowed("SPAWNMEMBERS"))return;
        const auto l=mstateLook();const auto keys=ms::selected(spawnReg.groups(),ask,mstateReset.firstKey());std::vector<ms::Member> all;
        for(const uint32_t key:keys){const auto& g=spawnReg.groups().at(key);
            for(size_t i=0;i<g.members.size()&&i<256;++i)all.push_back(mstateMember(key,g,i,l.porter,l.porterObject,l.snap));}
        const std::string what=ask.by==ms::MembersAsk::All?"all":ask.by==ms::MembersAsk::Key?std::to_string(ask.n):"tag "+std::to_string(ask.n);
        note((ms::membersLine(what,keys,all,mstateTimes)+"\n").c_str());}
    void Runtime::runPorterState(){
        namespace ms=mod::mstate;if(!mstateAllowed("PORTER"))return;
        const uint64_t now=mod::nowMs();mstateTick(now);   // the watch read once more now
        const auto l=mstateLook();ms::Porter p;p.at=l.porter;
#ifndef MOD_FAKE_NETWORK
        if(l.snap&&l.snap->porter.blood){p.blood=l.snap->porter.blood->current;p.bloodFull=l.snap->porter.blood->full;}
        if(sampler)if(const uint64_t e=anchorNow().entity){const auto v=mod::vitals::read(*sampler,e);if(v.known){p.dead=v.dead;p.caught=v.caught;}}
#endif
        note((ms::porterLine(p,porterWatch,now)+"\n").c_str());porterWatch.read();}
    void Runtime::runMState(const mod::mstate::Ask& ask){
        namespace ms=mod::mstate;
        if(!mstateAllowed("MSTATE"))return;
        const auto look=mstateLook();const auto& porter=look.porter;const uint64_t porterObject=look.porterObject;const auto& snap=look.snap;
        ms::World w;w.porter=porter;w.spawnMode=spawnModeOn;w.kinds=spawnModeKinds.size();w.loaded=mstateLoaded();w.firstKey=mstateReset.firstKey();w.reset=mstateReset.state();
        for(const auto& [k,g]:spawnReg.groups())w.groupsLive+=g.state==mod::spawnreg::State::Queued||g.state==mod::spawnreg::State::Placing||g.state==mod::spawnreg::State::Alive||g.state==mod::spawnreg::State::Releasing;
        w.godmode=godmode.isOn();w.mercy=mercyOurs;
#ifndef MOD_FAKE_NETWORK
        if(sampler)w.patrolPaths=mod::patrolpath::countRegisteredPaths(*sampler,sampler->base);
#endif
        w.modPaths=patrolPaths.count();w.pathsMade=patrolPaths.made();w.pathsTorn=patrolPaths.torn();w.pathsBorrowed=patrolBorrowed;w.pathsBase=patrolBase;
        note((ms::worldLine(w,mstateTimes)+"\n").c_str());
        size_t groups=0,members=0;
        for(const uint32_t key:ms::selected(spawnReg.groups(),ask,mstateReset.firstKey())){
            const auto& g=spawnReg.groups().at(key);++groups;
            note((ms::groupLine(g,mstateTimes,mstatePresent(g))+"\n").c_str());
            for(size_t i=0;i<g.members.size()&&i<256;++i){++members;note((ms::memberLine(mstateMember(key,g,i,porter,porterObject,snap),mstateTimes)+"\n").c_str());}}
        note((ms::endLine(groups,members)+"\n").c_str());}
    void Runtime::tarStructsTick(uint64_t now){
        namespace ts=mod::tarstructs;
        const auto c=tarTracker.step(spawnReg.groups(),now);
        if(c==tarCircles)return;
        if(!c.empty()&&tarHook=="off"){
#ifndef MOD_FAKE_NETWORK
            try{if(!sampler)throw std::runtime_error("no sampler");ts::install(*sampler);tarHook="on";note("TARSTRUCTS hook on: the structure tick's tar call (0x2cc4eea) asks the mod\n");}
            catch(const std::exception& e){tarHook="failed";note((std::string("TARSTRUCTS refused: tar.structures=spare not built in this build: ")+e.what()+" (structures sink)\n").c_str());}
#else
            tarHook="failed";note("TARSTRUCTS refused: tar.structures=spare needs the game (structures sink)\n");
#endif
        }
        std::ostringstream o;o<<"TARSTRUCTS spared circles "<<c.size();for(const auto& k:c)o<<" ("<<k.x<<","<<k.y<<" r "<<k.r<<")";o<<" hook "<<tarHook<<"\n";note(o.str().c_str());
        tarCircles=c;ts::publish(c);
    }
    void Runtime::runStructState(const mod::tarstructs::Ask& a){
        namespace ts=mod::tarstructs;if(!mstateAllowed("STRUCTSTATE"))return;
        std::vector<ts::Row> rows;
#ifndef MOD_FAKE_NETWORK
        uint64_t manager=0;
        if(sampler&&sampler->read(sampler->base+mod::game::DSConstructionPointManager::Slot,&manager,8)&&manager){
            if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
            for(const auto& r:mod::structures::readTable(*sampler,manager,sampler->base,imageSize)){
                ts::Row w;w.id=r.id;w.type=r.type;w.category=r.category;w.state=r.state;w.level=r.level;w.recordAt=r.at.position;w.recordRot=r.at.rotation;
                uint8_t owner=0,flags=0;float durability=0;uint64_t entity=0;
                if(r.object&&sampler->read(r.object+0xb2,&owner,1))w.owner=owner;
                if(r.object&&sampler->read(r.object+0xaa,&flags,1))w.inTar=(flags&4)!=0;
                if(r.object&&sampler->read(r.object+0xd8,&durability,4))w.durability=durability;
                std::array<double,3> at{};ts::Rotation rot{};
                if(r.object&&sampler->read(r.object+0x88,&entity,8)&&entity&&sampler->read(entity+mod::game::Entity::Position,at.data(),24)&&sampler->read(entity+mod::game::Entity::Rotation,rot.data(),36)
                   &&std::isfinite(at[0])&&std::isfinite(at[1])&&std::isfinite(at[2])){w.shownAt=at;w.shownRot=rot;}
                rows.push_back(w);}}
#endif
        rows=ts::select(rows,a);
        if(a.mark)for(const auto& r:rows)tarMarks[r.id]=ts::markOf(r);
        note((ts::askLine(a,tarHook,ts::sparedCount(),tarCircles.size(),tarMarks.size())+"\n").c_str());
        for(const auto& r:rows)note((ts::rowLine(r,a,tarMarks)+"\n").c_str());
        note((ts::endLine(rows,tarMarks)+"\n").c_str());
    }
    mod::labreads::Gate Runtime::labReadsGate(){
        mod::labreads::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();
#ifdef COOP_RELEASE
        g.release=true;
#endif
        return g;}
    bool Runtime::labReadsAllowed(const char* what){
        const char* why=mod::labreads::refusal(labReadsGate());
        if(!*why)return true;
        note((std::string(what)+" refused: "+why+"\n").c_str());return false;}
    void Runtime::runKillGroup(const mod::labreads::KillAsk& a){
        namespace lr=mod::labreads;
        if(!labReadsAllowed("KILLGROUP"))return;
        spawnRegSetup();uint32_t tag=a.n;
        if(a.by==lr::KillAsk::Trap){
            const auto* r=jobGlue?jobGlue->runner():nullptr;std::optional<uint32_t> t;
            if(r)t=lr::trapTag(r->job(),jobGlue->spawnTraps(),a.trap);
            if(!t){note(("KILLGROUP refused: the loaded job has no open spawn trap of trigger "+a.trap+"\n").c_str());return;}
            tag=*t;}
        const auto v=lr::kill(spawnReg,lr::killKeys(spawnReg.groups(),a,tag));
        for(const auto& l:lr::killLines(lr::askText(a),v))note((l+"\n").c_str());
        tickSpawnReg(mod::nowMs());}
    void Runtime::runLifeState(const mod::labreads::KillAsk& a){
        namespace lr=mod::labreads;
        if(!labReadsAllowed("LIFESTATE"))return;
        spawnRegSetup();uint32_t tag=a.n;
        if(a.by==lr::KillAsk::Trap){
            const auto* r=jobGlue?jobGlue->runner():nullptr;std::optional<uint32_t> t;
            if(r)t=lr::trapTag(r->job(),jobGlue->spawnTraps(),a.trap);
            if(!t){note(("LIFESTATE refused: the loaded job has no open spawn trap of trigger "+a.trap+"\n").c_str());return;}
            tag=*t;}
        std::vector<lr::LifeGroup> v;
        for(const uint32_t key:lr::killKeys(spawnReg.groups(),a,tag)){
            const auto& g=spawnReg.groups().at(key);lr::LifeGroup lg;lg.group=&g;
            if(const auto ms=lifeMembers(g)){lg.lives=true;
                for(const auto& m:*ms){lr::LifeSeen x;x.id=m.id;x.actor=m.actor;x.body=m.body;float hp=0;x.read=lifeRead(m,&hp);if(x.read.live&&m.body!=mod::spawnreg::life::Body::Other)x.hp=hp;lg.members.push_back(x);}}
            v.push_back(lg);}
        for(const auto& l:lr::lifeLines(lr::askText(a),v))note((l+"\n").c_str());}
    void Runtime::runLastRun(){
        if(!labReadsAllowed("LASTRUN"))return;
        note(("LASTRUN "+(jobGlue?jobGlue->lastRunJson(mod::nowMs()):std::string("{\"run\":false,\"outcome\":\"none\",\"jobs\":false}"))+"\n").c_str());}
    void Runtime::runJobDoc(){
        if(!labReadsAllowed("JOBDOC"))return;
        note(("JOBDOC "+mod::labreads::jobdocJson(editor.get())+"\n").c_str());}
    void Runtime::runBoardState(){
        if(!labReadsAllowed("BOARDSTATE"))return;
        note(("BOARDSTATE "+mod::labreads::boardJson(jobBoard.get(),boardUp)+"\n").c_str());}
    void Runtime::runMemState(bool mark){
        if(!labReadsAllowed("MEMSTATE"))return;
        mod::labreads::Memory m;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        PROCESS_MEMORY_COUNTERS_EX c{};
        if(K32GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&c),sizeof c)){
            m.workingSet=uint64_t(c.WorkingSetSize);m.privateBytes=uint64_t(c.PrivateUsage);m.peak=uint64_t(c.PeakWorkingSetSize);}
#endif
        const uint64_t now=mod::nowMs();
        if(mark)memMark.mark(m,now);
        note(("MEMSTATE "+memMark.json(m,now,spawnModeOn?spawnModeMb:0)+"\n").c_str());}
    bool Runtime::arenaKept(uint8_t type){
        for(const auto& k:farState.kept)if(k.type==int(type)&&mod::spawners::intact(*sampler,sampler->base,k).empty())return true;
        return false;}
    mod::bosstrap::Result Runtime::arenaStep(size_t i,mod::bosstrap::Step step,const mod::bosstrap::Want& w,std::string& why){
        namespace bt=mod::bosstrap;
#ifdef MOD_FAKE_NETWORK
        return fakeArenas[i].run(step,w.at,arenaTraps[i].boss(),why);
#else
        using R=bt::Result;namespace al=mod::arenaload;namespace sp=mod::spawners;using P=al::Progress;
        const al::Boss boss=arenaTraps[i].boss()==bt::Boss::Titan?al::Boss::Titan:al::Boss::Whale;const uint8_t type=bt::catcherType(arenaTraps[i].boss());
        try{
            switch(step){
            case bt::Step::Load:{al::Command c;c.verb=al::Verb::Load;c.boss=boss;c.templateRoute=true;c.uuid=al::sceneUuid(boss);
                if(runArenaLoad(c,true,&why)!=P::Complete)return R::Refused;arenaLoadMine[arenaIndex(boss)]=true;return R::Ok;}
            case bt::Step::Poll:{al::Command c;c.verb=al::Verb::Loaded;c.boss=boss;
                const auto p=runArenaLoad(c,true,&why);if(p==P::Refused)return R::Refused;if(p==P::Waiting)return R::Waiting;
                if(arenaKept(type))return R::Ok;
                sp::Command keep;keep.verb=sp::Verb::CatcherKeep;keep.type=type;runSpawner(keep,anchorNow(),true,0,false);   // again (refused while riding, say)
                if(arenaKept(type))return R::Ok;
                why="the arena's territory is not kept yet (catcherkeep "+std::to_string(type)+": the mod log says why)";return R::Waiting;}
            case bt::Step::Spawn:{sp::Command c;c.verb=sp::Verb::CatcherFar;c.at=w.at;c.hasAt=true;c.type=type;c.mode=0;
                c.path=sp::JobPath;   // a titan's path laid towards the porter: the titan starts only when his nearest path point is >15 m away
                // Beside another fight of ours: keyed, with the census's rules (two fights at most for a job).
                const bool beside=spawnMade.fight||farState.borrowed.active||!spawnMade.fights.empty()||!farState.keyed.empty();
                if(beside){c.keyed=true;c.trap=ArenaKeyBase+uint32_t(i);c.fights=JobFights;}
                if(!runSpawner(c,anchorNow(),true,0,false)){why=spawnWhy;return R::Refused;}
                if(beside)arenaKey[i]=c.trap;
                return R::Ok;}
            case bt::Step::End:{
                const uint32_t id=arenaFightId(i);
                if(id==sp::NoActor){why.clear();return R::Ok;}   // forgotten at a load (spawners.h Made::world), or ended
                // A titan's entity, read before its actor goes: runSpawner takes it out of the world after the release
                // (bosstrap.h); here only when the fight was over already.
                uint64_t entity=0;
                if(boss==al::Boss::Titan){std::vector<mod::bosstrap::SeenRecord> records;
                    for(const auto& f:mod::multiboss::read(*sampler).fights)records.push_back({f.id,f.type,f.active,f.entity});
                    entity=mod::bosstrap::entityToTake(records,id);}
                sp::Command c;c.verb=sp::Verb::CatcherAtEnd;c.mode=sp::NoSphere+sp::EndRelease;if(arenaKey[i])c.id=id;   // this fight only
                if(runSpawner(c,anchorNow(),true,0,false))return R::Ok;
                why=spawnWhy;bool running=false;
                for(uint32_t x:sp::readFight(*sampler,sampler->base).ids)running=running||(x&sp::NoActor)==id;
                if(!running){note("ARENATRAP the trap's fight is over already: nothing to end\n");titanLeave(entity);
                    if(arenaKey[i])spawnMade.forget(id);else{spawnMade.fight.reset();spawnMade.point.reset();}return R::Ok;}
                return R::Refused;}
            case bt::Step::DropFar:{sp::Command c;c.verb=sp::Verb::CatcherFarDrop;c.mode=0;
                if(arenaKey[i]){c.keyed=true;c.trap=*arenaKey[i];}
                if(runSpawner(c,anchorNow(),true,0,false)){arenaKey[i].reset();return R::Ok;}why=spawnWhy;return R::Refused;}
            case bt::Step::DropKept:{
                sp::Gate g;g.puppetProbe=config.puppetProbe&&!cargoCommand.empty();g.gameThread=true;g.inWorld=true;g.loaded=cache.available&&!cache.gated;
                if(auto no=sp::gate(g);!no.empty()){why=no;return R::Refused;}
                if(!farState.restored.empty()){why="arenarestore has a territory listed (arenadrop first)";return R::Refused;}
                auto farApi=sp::nativeFar(*sampler);size_t held=0;sp::giveBack(*sampler,sampler->base,farState,farApi,type,[this](const std::string& row){note(row.c_str());},&held);
                if(held){why=std::to_string(held)+" kept territory(ies) stay held: another fight runs on it, or C+0xc0 still names its data";return R::Refused;}
                return R::Ok;}
            case bt::Step::Unload:{
                bool& mine=arenaLoadMine[arenaIndex(boss)];
                if(!arenaLoads[arenaIndex(boss)].active||!mine){mine=false;why.clear();return R::Ok;}   // nothing of the driver's
                al::Command c;c.verb=al::Verb::Unload;c.boss=boss;
                if(runArenaLoad(c,true,&why)!=P::Complete)return R::Refused;mine=false;return R::Ok;}
            default:return R::Ok;}
        }catch(const std::exception& e){why=std::string("unavailable: ")+e.what();return R::Refused;}
#endif
    }
    mod::bosstrap::Look Runtime::arenaLook(){
        mod::bosstrap::Look look;
        const auto l=spawnLook();look.loaded=l.loaded;look.inWorld=l.inWorld;look.porter=l.porter;look.manager=l.manager;
        // The Game Over's other signs: its menu open, Annihilation, PlayerDied (ui.h names) count as no world as well.
        const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        if(u.pageId==1||(u.flagsKnown&&(u.flags&(mod::ui::bit(17)|mod::ui::bit(31+12)))))look.loaded=false;
        // For a titan's fight ended before the load (bosstrap.h): the Game Over shows, and whether a load runs (or the
        // flags are unread: then the world may be going away and nothing is ended in it).
        look.gameOver=u.pageId==1||(u.flagsKnown&&(u.flags&mod::ui::bit(13)));
        look.loading=!cache.available||!u.flagsKnown||(u.flags&mod::ui::LoadingMask)!=0;
        return look;}
    void Runtime::tickLabTitans(uint64_t now){
        namespace sp=mod::spawners;namespace bt=mod::bosstrap;
        if(!sampler||(spawnMade.fights.empty()&&!spawnMade.fight))return;
        if(!labOver.step(arenaLook(),now))return;
        std::vector<bt::MadeFight> made;
        for(const auto& [key,k]:spawnMade.fights)made.push_back({k.fight.id&sp::NoActor,key==ArenaKeyBase||key==ArenaKeyBase+1});
        if(spawnMade.fight){bool driver=false;for(size_t i=0;i<arenaTraps.size();++i)driver=driver||(arenaTraps[i].fightMine()&&!arenaKey[i]);
            made.push_back({spawnMade.fight->id&sp::NoActor,driver});}
        std::vector<bt::SeenRecord> records;
        try{for(const auto& f:mod::multiboss::read(*sampler).fights)records.push_back({f.id,f.type,f.active,f.entity});}catch(const std::exception& e){noteLimited("multiboss-read",30000,std::string("BOSS fight list unreadable: ")+e.what());return;}
        const auto ids=bt::labTitansToEnd(made,records);
        if(ids.empty())return;
        labOver.tried(now);
        note(("SPAWN Game Over with "+std::to_string(ids.size())+" lab titan fight(s): each ended and its entity taken out before the load\n").c_str());
        for(uint32_t id:ids){sp::Command c;c.verb=sp::Verb::CatcherAtEnd;c.mode=sp::NoSphere+sp::EndRelease;c.id=id;runSpawner(c,anchorNow(),true,0,false);}
    }
    void Runtime::tickArenaTrap(uint64_t now){
        namespace bt=mod::bosstrap;
        for(size_t i=0;i<arenaTraps.size();++i){
        auto& driver=arenaTraps[i];const auto& wanted=arenaWanted[i];
        bt::Want w;
        if(wanted.on)if(auto b=bt::of(wanted.boss)){w.on=true;w.boss=*b;w.fight=wanted.fight;w.serial=wanted.serial;
            w.at={wanted.at.x,wanted.at.z,wanted.at.y};}   // presence axes (y up) to the game's (z up)
        w.lost=arenaLost[i];arenaLost[i]=false;
        if(!w.on&&!driver.active())continue;
        bt::Look look;
#ifdef MOD_FAKE_NETWORK
        look=fakeArenas[i].look();if(!fakeArenas[i].late&&fakeJobFlagsKnown&&(fakeJobFlags&mod::jobs::FlagGameOver)){look.loaded=false;look.gameOver=!look.loading;}
#else
        if(!sampler)return;
        look=arenaLook();
#endif
        // Another world: a keyed fight's id was the old world's (Made::world forgot it); its territory is still dropped.
        const auto step=driver.next(w,look,now);
        auto tell=[&]{for(auto& n:driver.take()){   // the news before the step's line: "another world" precedes its release
            static const char* const kinds[]={"loaded","load refused","fighting","fight refused","another world","released","ended before the load"};
            note(("ARENATRAP "+std::string(kinds[size_t(n.kind)])+" ("+bt::name(driver.boss())+(n.serial?", fight "+std::to_string(n.serial):std::string())+")"+(n.why.empty()?"":": "+n.why)+"\n").c_str());
            if(!n.serial&&wanted.fight)n.serial=wanted.serial;   // a load refused for a fight wanted: that fight's news
            if(arenaNews.size()<32)arenaNews.push_back(n);}};
        tell();
        if(step!=bt::Step::None){
            std::string why;const auto r=arenaStep(i,step,w,why);driver.done(step,r,why,now);
            const std::string row=std::string("ARENATRAP ")+bt::name(driver.boss())+" "+bt::stepName(step)+": "+(r==bt::Result::Ok?"ok":r==bt::Result::Waiting?"waiting":"refused")+(why.empty()?"":" ("+why+")");
            if(step!=bt::Step::Poll||r!=bt::Result::Waiting||why!=arenaWhyNoted[i]){note((row+"\n").c_str());arenaWhyNoted[i]=step==bt::Step::Poll&&r==bt::Result::Waiting?why:std::string();}}
        tell();}
    }

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
