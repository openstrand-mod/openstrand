#include "codepins.h"
#include "replayhooks.h"
#include "runtime.h"
#include "groupreplay.h"
#include "bt_layout.h"
#include "../core/api.h"
#include "../common/random.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    bool Runtime::replayCallsUsable(){
#ifdef _WIN32
        return sampler&&mod::replayhooks::missionCallsDiffer(*sampler).empty();
#else
        return false;
#endif
    }
    int Runtime::replayFact(){
#ifdef _WIN32
        if(!sampler)return -1;
        if(replayUsable<0)replayUsable=replayCallsUsable()?1:0;
        uint64_t s=0;if(!replayUsable||!sampler->read(sampler->base+mod::game::DSMissionSystem::Slot,&s,8)||!s)return -1;
        return reinterpret_cast<bool(*)(uint64_t,uint8_t)>(sampler->base+0x33acd40)(s,12)?1:0;
#else
        return -1;
#endif
    }
    uint64_t Runtime::gameFlow(){uint64_t g=0;if(!sampler||!sampler->read(sampler->base+0x7c0d6c0,&g,8))return 0;return g;}
    int Runtime::inPrivateRoom(){const uint64_t g=gameFlow();uint32_t f=0;if(!g||!sampler->read(g+0x58,&f,4))return -1;return int((f>>25)&1);}
    bool Runtime::writeReplayCode(int32_t code,bool flag,bool trace){
#ifdef _WIN32
        const uint64_t g=gameFlow();if(!g||inPrivateRoom()!=1)return false;
        if(flag){auto anchor=anchorNow();
            if(!anchor.entity||!mod::replayhooks::flagWriterDiffers(*sampler).empty())return false;
            if(trace)debugLog("replay trigger: porter identity and flag signature matched");
            reinterpret_cast<void(*)(uint64_t,int32_t,bool,bool)>(sampler->base+0x273fe10)(anchor.entity,0x1a,true,false);
            if(trace)debugLog("replay trigger: porter flag call returned");}
        *reinterpret_cast<volatile int32_t*>(g+0x80)=code;
        if(trace)debugLog("replay trigger: blackboard code stored "+std::to_string(code));
        *reinterpret_cast<volatile uint8_t*>(g+0x8c)=1;
        if(trace)debugLog("replay trigger: blackboard ready stored");
        return true;
#else
        (void)code;(void)flag;(void)trace;return false;
#endif
    }
    mod::roomexit::Context Runtime::roomExitContext(bool gameContext){
        mod::roomexit::Context c;c.enabled=config.puppetProbe&&!cargoCommand.empty();c.thread=gameContext;
        c.riding=cache.local.vehicle!=0;c.replayPending=debugActions.waiting();
        c.arenaListed=farState.borrowed.active||!farState.keyed.empty()||!farState.restored.empty()||(warriorMade.kept&&warriorMade.kept->listed)
            ||!higgsMade.owned.empty()||!cliffMade.owned.empty()||!actorMade.owned.empty()||(higgsMade.kept&&higgsMade.kept->refs.listed);c.world=inWorldNow();
        c.ui=mod::ui::read(*sampler,sampler->base,cache.available);
        c.replay=gameContext?replayFact():-1;
        return c;
    }
    void Runtime::requestRoomExit(bool gameContext,const mod::roomexit::Request& r){
        if(!sampler)return;
        auto log=[this](const std::string& row){note(row.c_str());};
        if(r.state){   // read only: in the room, in the world, during a load
            if(!config.puppetProbe||cargoCommand.empty()){log("ROOMEXIT state refused: needs puppet_probe\n");return;}
            mod::roomexit::state(*sampler,sampler->base,mod::ui::read(*sampler,sampler->base,cache.available),log);return;}
        if(r.load>=0){   // roomload: the game's own load of a save, asked from the settled room (roomexit.h loadGate)
            try{auto c=roomExitContext(gameContext);
                const auto save=mod::story::readSaveState(*sampler,sampler->base);
                c.saving=!save.readable||!save.inGame||save.requests||save.pending;
                log("ROOMLOAD preflight: "+mod::ui::describe(c.ui)+", replay "+std::to_string(c.replay)+", armed "+std::to_string(c.replayPending)+", arena listed "+std::to_string(c.arenaListed)
                    +", save system "+storyState(save)+"; "+std::to_string(farState.kept.size())+" kept, "+std::to_string(farState.arena.size())+" held arena object(s)\n");
                if(auto why=mod::roomexit::loadGate(c);!why.empty()){log("ROOMLOAD refused: "+why+"\n");return;}
                if(!storyLoad)storyLoad=mod::story::nativeLoad(*sampler);   // throws when the game's code differs from the pinned image
                const int result=storyLoad(uint8_t(r.load/100),uint8_t(r.load%100));
                const std::string name="type "+std::to_string(r.load/100)+" slot "+std::to_string(r.load%100);
                if(result!=2){log("ROOMLOAD refused: "+std::string(result==1?"the game does not list the save of ":"no game runs for the save of ")+name+"\n");return;}
                replayWatch=true;
                log("ROOMLOAD asked: the game's own load of "+name+" (the pause menu's request 0x3668f00); a loading screen follows only if the game takes it; after: "
                    +storyState(mod::story::readSaveState(*sampler,sampler->base))+"\n");}
            catch(const std::exception& e){log(std::string("ROOMLOAD unavailable: ")+e.what()+"\n");health.refuse("group_replays","Boss Battle replays cannot be started together here (the game's room calls differ)",mod::nowMs());}
            return;}
        try{auto c=roomExitContext(gameContext);
            std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
            if(r.hasAt){c.hasDestination=true;c.destination=r.at;o<<"ROOMEXIT destination "<<r.at[0]<<","<<r.at[1]<<","<<r.at[2]<<" (given)\n";}
            else{const auto f=mod::roomexit::roomFacility(*sampler,sampler->base);
                if(f.found){c.hasDestination=true;c.destination=f.at;
                    o<<"ROOMEXIT destination "<<f.at[0]<<","<<f.at[1]<<","<<f.at[2]<<": the room's facility, id "<<f.id<<" type "<<unsigned(f.type)<<" area "<<f.area<<" (its own place; ground there is not established)\n";}
                else o<<"ROOMEXIT destination: none ("<<(f.recorded?"the room's facility id "+std::to_string(f.id)+" is not among the constructions":std::string("no room facility recorded"))<<")\n";}
            log(o.str());
            auto api=mod::roomexit::native(sampler->base);
            if(mod::roomexit::request(*sampler,sampler->base,c,api,log)){replayWatch=true;roomLanding.arm(c.destination,mod::nowMs());
                log("ROOMEXIT landing armed: waits for the room mode off, the player's busy bit clear and the scene tree loaded ("+std::to_string(mod::roomexit::LandWaitMs/1000)+" s at most)\n");}}
        catch(const std::exception& e){log(std::string("ROOMEXIT unavailable: ")+e.what()+"\n");}
    }
    void Runtime::tickRoomExit(uint64_t now){
        if(!sampler||!roomLanding.on())return;
        using S=mod::roomexit::Landing::Step;
        auto log=[this](const std::string& row){note(row.c_str());};
        const auto ui=mod::ui::read(*sampler,sampler->base,cache.available);
        const auto step=roomLanding.step(mod::roomexit::landLook(*sampler,sampler->base),ui,now);
        if(step==S::Off||step==S::Wait)return;
        if(step==S::Expired){log("ROOMEXIT landing expired: the porter was not moved\n");mod::roomexit::state(*sampler,sampler->base,ui,log);return;}
        const auto porter=mod::join::readPorter(*sampler,localNow());
        if(step==S::Report){
            if(porter.readable)log(mod::roomexit::describe(mod::roomexit::arrival(roomLanding.at(),porter.position),porter.position));
            else log("ROOMEXIT landed: porter unreadable\n");
            mod::roomexit::state(*sampler,sampler->base,ui,log);return;}
        // Fire: once.
        if(!porter.readable||cache.local.vehicle){log("ROOMEXIT landing failed: the porter is unreadable or in a vehicle; not moved\n");roomLanding.stop();return;}
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(!rideTeleport){try{rideTeleport=mod::join::nativeTeleport(*sampler);}catch(const std::exception& e){log(std::string("ROOMEXIT landing: ")+e.what()+"\n");}}
#endif
        if(!rideTeleport){log("ROOMEXIT landing failed: the game's player teleport is unavailable; not moved\n");roomLanding.stop();return;}
        mod::puppet::Transform t;t.position=roomLanding.at();t.rotation=porter.rotation;
        std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
        o<<"ROOMEXIT landing: room mode off, the porter at "<<porter.position[0]<<","<<porter.position[1]<<","<<porter.position[2]<<" goes to "
         <<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<" with the game's player teleport (ground placement)\n";
        log(o.str());
        try{rideTeleport(porter.player,t);}
        catch(const std::exception& e){log(std::string("ROOMEXIT landing failed: ")+e.what()+"\n");roomLanding.stop();}
    }
    bool Runtime::requestPrivateRoom(bool enter){
#ifdef _WIN32
        const uint64_t g=gameFlow();const int room=inPrivateRoom();
        if(!g||room<0||(room==1)==enter){note(room<0?"REPLAY private room: the game flow is not read\n":enter?"REPLAY private room: already in it\n":"REPLAY private room: not in it\n");return false;}
        if(!enter){   // live bd4: asked during the room's load, the game faulted and hung
            const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
            if(!mod::ui::privateRoomSettled(u.flagsKnown,u.flags)){note(("REPLAY private room exit refused: the room is not settled ("+mod::ui::flagNames(u.flags)+")\n").c_str());return false;}}
        if(const auto why=mod::replayhooks::roomRequestDiffers(*sampler,enter);!why.empty()){note(("REPLAY private room: "+why+"\n").c_str());return false;}
        uint64_t facility=0,player=0,table=0;uint32_t handle=0x1fffff;
        if(enter&&sampler->read(sampler->base+mod::game::DSPlayerSystem::Slot,&player,8)&&player&&sampler->read(player+0xfeb4,&handle,4)&&sampler->read(sampler->base+mod::game::DSConstructionPointManager::Slot,&table,8)&&table)
            facility=reinterpret_cast<uint64_t(*)(uint64_t,uint32_t,bool)>(sampler->base+0x2c57cf0)(table,handle,false);
        reinterpret_cast<void(*)(uint64_t,uint32_t,int32_t,uint64_t)>(sampler->base+0x3411950)(g,enter?0x3a1bb216u:0x303767f9u,-1,facility);
        std::ostringstream o;o<<"REPLAY private room "<<(enter?"entry":"exit")<<" asked (facility handle 0x"<<std::hex<<handle<<", facility "<<(facility?"found":"none")<<")\n";note(o.str().c_str());
        return true;
#else
        (void)enter;return false;
#endif
    }
    void Runtime::drainReplayHooks(){
        if(!mod::replayhooks::installed())return;
        for(auto& r:mod::replayhooks::drain()){
            if(!replayLog)continue;
            std::ostringstream o;o<<"REPLAYLOG ";
            switch(r.kind){
            case mod::replayhooks::Kind::Accept:o<<"Boss Battle accepted: code 0x"<<std::hex<<r.a<<std::dec<<", row "<<r.b;break;
            case mod::replayhooks::Kind::Blackboard:o<<"private room hands on code 0x"<<std::hex<<r.a<<" (object 0x"<<r.b<<", index 0x"<<r.c<<")"<<std::dec;
                {auto anchor=anchorNow();o<<(anchor.entity&&r.b==anchor.entity?"; the object is the porter's entity":"; the object is not the porter's entity");}break;
            case mod::replayhooks::Kind::Script:o<<"room script asks a mission start: resource 0x"<<std::hex<<r.a<<", record 0x"<<r.b<<std::dec<<", mission "<<r.c;break;
            case mod::replayhooks::Kind::Start:o<<"mission start "<<r.a<<(r.b?" passed the check":" refused by the check")<<(mod::groupreplay::replayMission(int64_t(r.a))?" (a boss replay)":"");break;}
            o<<"\n";note(o.str().c_str());}
    }
    mod::bossstate::Gate Runtime::bossStateGate(bool gameContext){
        mod::bossstate::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();g.thread=gameContext;
        auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        g.loaded=cache.available&&!cache.gated&&u.flagsKnown&&!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13)));
        g.inWorld=inWorldNow();g.event=inEvent;g.riding=cache.local.vehicle!=0;return g;
    }
    void Runtime::sampleBossState(uint64_t now,bool gameContext){
        if(!sampler||!config.puppetProbe||!gameContext)return;
        auto g=bossStateGate(gameContext);bossStateSampled=now;
        bossStateJson=mod::bossstate::refusal(g,false).empty()?mod::bossstate::json(mod::bossstate::read(censusNow().units(*sampler),anchorNow().entity)):"null";
    }
    void Runtime::tickBossState(uint64_t now,bool gameContext){
        if(now<bossStateAt)return;
        bossStateAt=now+1000;sampleBossState(now,gameContext);
    }
    void Runtime::runUnitCensus(const mod::unitcensus::Command& command,bool gameContext){
        const auto b=bossStateGate(gameContext);
        const mod::unitcensus::Gate g{b.lab,b.thread,b.loaded};
        if(auto why=mod::unitcensus::refusal(g);!why.empty()){note(("UNITCENSUS refused: "+why+"\n").c_str());return;}
        try{
            const auto census=mod::unitcensus::read(*sampler,command.locations);
            if(command.json){note(mod::unitcensus::json(census,command).c_str());return;}
            for(const auto& line:mod::unitcensus::text(census,command))note(line.c_str());
        }catch(const std::exception& e){note((std::string("UNITCENSUS failed: ")+e.what()+"\n").c_str());}
    }
    void Runtime::runBossState(const mod::bossstate::Command& command,bool gameContext){
        auto g=bossStateGate(gameContext);
        if(auto why=mod::bossstate::refusal(g,command.hit);!why.empty()){note(("BOSSSTATE refused: "+why+"\n").c_str());return;}
        try{
            if(command.hit){
                mod::bossstate::Owned owned;
                if(spawnMade.fight){owned.id=spawnMade.fight->id;owned.territory=spawnMade.fight->picked;}
                owned.farFight=farState.borrowed.active&&farState.borrowed.territory==owned.territory;
                owned.porter=spawnMade.porter;owned.manager=farState.manager;
                auto h=mod::bossstate::hit(*sampler,anchorNow().entity,g,owned,command.damage,[this](const mod::bossstate::Actor& a,float percent){
                    mod::storyboss::Part p;p.address=a.lifeAddress;p.percent=a.life->current/a.life->full*100.f;p.catcherType=uint8_t(a.kind);
                    if(a.kind==3){p.titanDamage=a.component;p.titanEntity=a.entity;}
                    mod::storyboss::nativeHurt(*sampler)(p,percent);
                });
                note(("BOSSHIT "+h.detail+"\n").c_str());
            }
            sampleBossState(mod::nowMs(),gameContext);note(("BOSSSTATE "+bossStateJson+"\n").c_str());
        }catch(const std::exception& e){note((std::string("BOSSSTATE unavailable: ")+e.what()+"\n").c_str());}
    }
    bool Runtime::godReady(){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(!godTried){godTried=true;
            try{godApi=mod::godmode::nativeApi(*sampler);
                // A placed ghost's fight is its catch (live gt2: let go, the fight ended within 0.25 s): kept.
                godApi->spare=[this](uint32_t handle){
                    for(const auto& [key,b]:bosses.bosses()){if(b.kind!=mod::bossapi::Kind::Ghost)continue;
                        auto it=spawnMade.fights.find(key);
                        if(it!=spawnMade.fights.end()&&(it->second.fight.id&mod::spawners::NoActor)==(handle&mod::spawners::NoActor))return true;}
                    return false;};}
            catch(const std::exception& e){note((std::string("GODMODE unavailable: ")+e.what()+"\n").c_str());}}
#endif
        return godApi.has_value();
    }
    mod::godmode::Gate Runtime::godGate(bool gameContext){
        mod::godmode::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();g.thread=gameContext;
        auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        g.loaded=cache.available&&!cache.gated&&u.flagsKnown&&!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13)));
        g.loading=u.flagsKnown&&(u.flags&mod::ui::LoadingMask);   // a load; an Annihilation or Game Over screen is not one
        return g;
    }
    void Runtime::runGodmode(mod::godmode::Verb v,bool gameContext){
        if(!sampler)return;
        using V=mod::godmode::Verb;
        if(v==V::State){note(("GODMODE "+godmode.state(*sampler)+"\n").c_str());return;}
        if(v==V::Off){godmode.automatic(false);
            note(("GODMODE off: "+(godApi?godmode.off(*sampler,*godApi,"command"):std::string("already off"))+"\n").c_str());return;}
        if(!godReady()){note("GODMODE refused: unavailable (the pinned code differs, or not the game)\n");return;}
        const auto why=godmode.on(*sampler,anchorNow().entity,godGate(gameContext),*godApi);
        note((why.empty()?"GODMODE on: "+godmode.state(*sampler)+"\n":"GODMODE refused: "+why+"\n").c_str());
    }
    void Runtime::tickGodmode(uint64_t now,bool gameContext){
        if(!sampler||!config.puppetProbe||!gameContext)return;
        if(config.labGodmode&&!godAutoSet){godAutoSet=true;godmode.automatic(true);}
        if((godmode.isOn()||godmode.automaticOn())&&godReady())
            godmode.tick(*sampler,cache.available?anchorNow().entity:0,godGate(gameContext),*godApi,[this](const std::string& t){note((t+"\n").c_str());});
        if(godTried&&now>=godJsonAt){godJsonAt=now+500;godmodeJson=godmode.json(*sampler);}
    }
    mod::btareas::Api& Runtime::btAreasAdapter(){
        if(!btAreasTried){btAreasTried=true;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
            btAreasApi=mod::btareas::nativeApi(*sampler);
#else
            btAreasApi=mod::btareas::Api{};
#endif
        }
        return *btAreasApi;
    }
    mod::btareas::Gate Runtime::btAreasGate(bool gameContext){
        mod::btareas::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();g.thread=gameContext;
        auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        g.loaded=cache.available&&u.flagsKnown&&!(u.flags&(mod::ui::LoadingMask|mod::ui::bit(13)));
        g.inWorld=inWorldNow();g.inEvent=inEvent;g.riding=cache.local.vehicle!=0;return g;
    }
    void Runtime::runBtAreas(const mod::btareas::Command& c,bool gameContext){
        if(!sampler)return;
        btAreas.run(*sampler,anchorNow().entity,mod::nowMs(),c,btAreasGate(gameContext),btAreasAdapter(),[this](const std::string& row){note(row.c_str());});
    }
    void Runtime::tickBtAreas(uint64_t now,bool gameContext){
        if(!sampler||!config.puppetProbe||!gameContext)return;
        if(btAreas.areaActive()||!btAreas.owned().empty())
            btAreas.tick(*sampler,anchorNow().entity,now,btAreasGate(gameContext),btAreasAdapter(),[this](const std::string& row){note(row.c_str());});
    }
    void Runtime::tickBossLifeSurvey(uint64_t now){
        if(!bossLifeSurvey||!sampler||now<bossLifeAt)return;bossLifeAt=now+2000;
        auto anchor=anchorNow();std::ostringstream o;o<<"BOSSLIFE replay "<<replayFact()<<", BossBattle "<<(replayRunning?1:0);
        const auto p=mod::bossstate::read(censusNow().units(*sampler),anchor.entity).porter;
        if(p.destructibility){
            o<<"; porter destructibility "<<(*p.destructibility?"present":"absent");
            if(p.damage)o<<" damage "<<*p.damage;
            if(p.extraLife)o<<" extra "<<*p.extraLife;
            if(p.destructibilityFull)o<<" full "<<*p.destructibilityFull;
        }else o<<"; porter destructibility unreadable";
        if(p.blood)o<<"; porter blood "<<p.blood->current<<"/"<<p.blood->full;else o<<"; porter blood unreadable";
        auto fightsNow=mod::bts::readFights(*sampler,sampler->base);
        if(fightsNow.active>0){o<<"; catchers";for(auto& c:mod::bts::readCatchers(*sampler,sampler->base))o<<" "<<c.percent<<"% (type "<<int(c.type)<<")";}
        o<<"\n";note(o.str().c_str());
        std::ostringstream u;
        for(const auto& e:censusNow().units(*sampler).units()){uint32_t n=0;   // the tick's actor census (tickcensus.h)
            if(e.address&&e.vtableKnown&&sampler->read(e.address+mod::game::GameActorUnit::ActorCount,&n,4))u<<" "<<std::hex<<(e.vtable-sampler->base)<<std::dec<<":"<<n;}
        if(u.str()!=bossUnitsNoted){bossUnitsNoted=u.str();note(("BOSSLIFE actor units (vtable:actors)"+bossUnitsNoted+"\n").c_str());}
    }
    void Runtime::tickReplayWatch(uint64_t now){
        drainReplayHooks();
        tickBossLifeSurvey(now);
        if(!(replayWatch||config.groupReplays||bossLifeSurvey)||!sampler||now<replayCheckAt)return;replayCheckAt=now+1000;
#ifdef _WIN32
        uint64_t g=0,flags=0;
        if(sampler->read(sampler->base+mod::game::DSGameState::Slot,&g,8)&&g)sampler->read(g+8,&flags,8);
        const int fact=replayFact();const int room=inPrivateRoom();
        replayRunning=fact==1;
        if(!replayWatch)return;
        const int state=int(fact==1)|int((flags>>13)&1)<<1|int((flags>>15)&1)<<2|int((flags>>16)&1)<<3|int(room==1)<<4;
        if(state!=replayNoted){replayNoted=state;std::ostringstream o;o<<"REPLAY boss replay runs "<<fact<<", BossBattle "<<((flags>>15)&1)<<", AfterBeatBoss "<<((flags>>16)&1)<<", GameOver "<<((flags>>13)&1)<<", private room "<<room<<"\n";note(o.str().c_str());}
#else
        (void)now;
#endif
    }
    void Runtime::replayStep(const std::vector<mod::groupevents::Answer>& reads,uint64_t now,std::vector<mod::groupevents::Event>& out){
        if(!config.groupReplays||!sampler)return;
        if(!groupReplay){
            if(!replayHooksTried){replayHooksTried=true;try{mod::replayhooks::install(*sampler);note("REPLAY hooks on\n");}catch(const std::exception& e){note((std::string("REPLAY unavailable: ")+e.what()+"\n").c_str());}}
            if(!mod::replayhooks::installed())return;
            groupReplay=std::make_unique<mod::groupreplay::Group>(mod::groupreplay::Settings{true,!config.groupBossReplays},[]{return uint16_t(1+common::random32()%65535);},
                [this](const std::string& s){note(s.c_str());});
            note("REPLAY group replays on: a boss replay started here is told to the group; one another player started is joined from the private room\n");
            if(config.groupBossReplays)note("REPLAY the boss's life is left to group_bosses (group_boss_replays)\n");}
        for(auto& a:reads)for(auto& e:a.events)if(e.kind=="replay"||e.kind=="bosslife")groupReplay->heard({e.kind,e.key,e.value},now);
        if(now<replayStepAt)return;replayStepAt=now+250;
        if(!btTried){btTried=true;try{btDestroy=censusWriter(mod::bts::nativeDestroy(*sampler));btHurt=mod::bts::nativeHurt(*sampler);btCatcher=mod::bts::nativeCatcher(*sampler);}catch(const std::exception& e){note((std::string("BT unavailable: ")+e.what()+"\n").c_str());}}
        mod::groupreplay::Local l;
        auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        l.available=u.flagsKnown&&!(u.flags&(uint64_t(1)<<22));   // the game runs and is not loading
        l.boss=u.flagsKnown&&(u.flags&(uint64_t(1)<<15));
        l.inRoom=inPrivateRoom()==1;l.running=replayFact()==1;replayRunning=l.running;
        l.mission=mod::replayhooks::lastMission();l.code=mod::replayhooks::lastCode();
        // The boss's life: the catchers of a BT boss (whale, titans). A human boss's life is not read yet (`bosslife`).
        std::vector<mod::bts::Catcher> catchers;
        if(l.running&&btHurt&&mod::bts::readFights(*sampler,sampler->base).active>0){catchers=mod::bts::readCatchers(*sampler,sampler->base);for(auto& c:catchers)l.lives.push_back(c.percent);}
        auto act=groupReplay->tick(l,now);
        for(auto& e:act.say)out.push_back({e.kind,e.key,e.value});
        if(act.start&&!writeReplayCode(*act.start,false))note("REPLAY the code could not be written (not in the private room)\n");
        for(auto& h:act.hurt)if(h.part<catchers.size())btHurt(catchers[h.part],h.percent);
        for(auto& n:act.notices){replayLines.push_back(routeWide(n));if(replayLines.size()>8)replayLines.erase(replayLines.begin());}
    }
    void Runtime::tickGroupReplays(uint64_t now){
        if(!config.groupReplays||config.strandToken.empty()||!sampler)return;
        auto* courier=groupCourier();if(!courier)return;
        std::vector<mod::groupevents::Event> out;replayStep(std::exchange(replayReads,{}),now,out);
        if(!out.empty())courier->send(std::move(out));
    }
    mod::groupevents::Courier* Runtime::groupCourier(){
        if(!enemyCourier){
            auto at=serverAt();if(!at)return nullptr;
            const std::string target=at->base+api::Events,token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            enemyCourier=std::make_unique<mod::groupevents::Courier>(
                [=](const std::string& since){auto r=mod::strand::get(address,port,target+(since.empty()?std::string():"?since="+since),token,mod::strand::ConnectMs);return mod::groupevents::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::groupevents::Result{r.status,r.body};},
                [this](const std::string& s){note(s.c_str());});
            if(config.groupEnemies)note("ENEMYSRV on: MULEs down and camps alarmed are shared through the server\n");
            if(config.groupVoidouts)note("VOIDOUTSRV on: new craters are shared through the server\n");
            if(clearedOn())note("CLEARED on: a cleared area is shared with the other players of the shared story through the server\n");
            if(config.groupOrders)note("GROUPORDER on: standard orders are taken together by the players at one terminal, through the server\n");}
        for(auto& a:enemyCourier->reads()){
            {cutvote.hear(a,mod::nowMs());cutvoteGroup.hear(a,double(mod::nowMs()));}
            if(config.groupOrders){if(a.read)storyCasesOn=a.orders;storyCases.hear(a,mod::nowMs());hearOneHandin(a);
                std::lock_guard<std::mutex> guard(earlyLock);earlyFinish.hear(a,mod::nowMs());}
            if(config.groupVoidouts)voidReads.push_back(a);
            if(clearedOn())clearedReads.push_back(a);
            if(config.groupOrders)orderReads.push_back(a);
            if(config.groupReplays)replayReads.push_back(a);
            if(config.groupMaterials)supplyReads.push_back(a);
            if(config.groupWear)wearReads.push_back(a);
            if(config.storyTimers&&config.groupOrders)timerReads.push_back(a);
            if(config.cutsceneFollow)cfReads.push_back(a);
            if(config.storySteps)stepReads.push_back(a);
            if(config.storyFacts)sfReads.push_back(a);
            if(config.orderGate||config.orderHide||config.settingMatch||config.subtitleRelay||config.titleFlow)ssReads.push_back(a);
            if(config.groupZiplines)zipReads.push_back(a);
            if(config.groupEnemies)enemyReads.push_back(std::move(a));}
        auto cap=[](std::vector<mod::groupevents::Answer>& v){if(v.size()>32)v.erase(v.begin(),v.end()-32);};   // a consumer that cannot take them yet
        cap(enemyReads);cap(orderReads);cap(replayReads);cap(supplyReads);cap(wearReads);cap(timerReads);cap(cfReads);cap(stepReads);cap(sfReads);cap(ssReads);cap(voidReads);cap(clearedReads);cap(zipReads);
        return enemyCourier.get();
    }
    void Runtime::tickStoryCases(uint64_t now){
        if(!sampler||now<storyCasesAt+1000)return;
        storyCasesAt=now;
        if(storyPolicyRead.valid()&&storyPolicyRead.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            auto r=storyPolicyRead.get();storyPolicy.read(r.status==200?r.body:std::string(),now);
            if(r.status!=200)noteLimited("storycases-policy",60000,"STORYCASES server policy read failed: status "+std::to_string(r.status)+(r.status?": "+r.body.substr(0,120):std::string(" (no answer)"))+"; the last known policy applies");
            cutvotePolicy.read(r.status==200?r.body:std::string(),now);cwPolicy.read(r.status==200?r.body:std::string(),now);
        }
        if(!storyPolicyRead.valid()&&now>=storyPolicyNext){
            storyPolicyNext=now+mod::storycases::PolicyReadMs;
            if(auto at=serverAt())storyPolicyRead=std::async(std::launch::async,[a=*at]{
                return mod::strand::get(a.address,a.port,a.base+api::Policy,std::string(),mod::strand::ConnectMs);});
        }
        auto settings=storyPolicy.settings(config.shareStoryCases,config.groupOrders,now,config.storyFinish,config.storyEarlyFinish);
        if(storyPolicy.noticeOrders(settings)){note("STORYCASES server requested sharing; group_orders is off, story sharing unavailable\n");}
        if(settings.sharing)groupCourier();
        auto anchor=anchorNow();
        if(anchor.entity&&anchor.entity!=storyCasesPorter){
            if(!storyCases.underWay().empty()){std::ostringstream o;o<<"STORYCASES orders no longer under way: a load (the porter changed); orders";for(auto m:storyCases.underWay())o<<" "<<m;o<<"\n";note(o.str().c_str());}
            storyCases.reset();storyCasesPorter=anchor.entity;}
        mod::storycases::View v;v.wall=uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());v.connected=crowd&&crowd->client().online();v.sharing=settings.sharing&&storyCasesOn&&!config.strandToken.empty();
        v.finish=settings.finish;
        const bool gated=!cache.available||cache.gated||!anchor.entity;
        v.loading=worldGoing().second;
#ifdef MOD_FAKE_NETWORK
        // The fake game's story orders (mod_test_cases "story M units N", "order M deliver U", "order M dest X Y Z"): game axes.
        (void)gated;v.porter=cache.local.position;   // the porter and the destinations in one frame (only their distance counts)
        for(auto& [m,n]:fakeStoryUnits)if(auto x=fakeMissions.find(m);x!=fakeMissions.end()){
            v.orders.push_back({m,mod::orders::Progress,2,0});   // result 2: under way, as the real game reads it (live sa1)
            for(int u=0;u<n;++u)v.units.push_back({m,uint8_t(u),uint16_t(x->second.delivered.count(uint8_t(u))?mod::orders::Delivered:mod::orders::NotDelivered)});
            if(x->second.hasDestination){auto& d=x->second.destination;v.goals[m]={d[0],d[2],d[1]};earlyGoals[m]=true;}}
        for(auto& [m,text]:fakeStoryTexts)v.texts[m]=text;
        if(false)
#else
        const auto& orderTable=orderSnap.table(*sampler,sampler->base,now,0);   // read now: readGoals below hands its resource pointers to the game
        v.orders=orderSnap.orders(*sampler,sampler->base,now);
        v.units=orderSnap.units(*sampler,sampler->base,now);
        // The orders' displayed number, category and name (ordernames.h): read once per (mission, generation) and cached,
        // for this game's own document and for what it announces to the server.
        {std::vector<uint64_t> storyIds;for(auto& o:v.orders)if(mod::orders::story(o)&&o.state==mod::orders::Progress&&o.result!=mod::orders::Completed)storyIds.push_back(o.id);
         if(!storyIds.empty())for(auto& n:orderNames.read(*sampler,sampler->base,orderTable,storyIds)){
             if(!n.found)continue;
             mod::storycases::OrderText text;text.number=n.number;text.category=n.category;text.name=n.name;v.texts[n.mission]=std::move(text);}}
        if(anchor.pose.available)v.porter=mod::puppet::transform(anchor.pose).position;
        if(!gated&&!inEvent)
#endif
        try {auto call=mod::orders::nativeGoal(*sampler);
            for(auto& g:mod::orders::readGoals(*sampler,sampler->base,orderSnap.table(*sampler,sampler->base,now),0,call)){
                if(g.found)earlyGoals[g.id]=g.points==0||g.points==1;   // 0: the order's own goal point; -1: unknown
                if(g.points>1)v.multipleGoals.insert(g.id);
                else if(g.found)v.goals[g.id]={g.at[0],g.at[1],g.at[2]};
            }
        }catch(const std::exception& e){noteLimited("storycases-goals",60000,std::string("STORYCASES order goal points unreadable (the destination is not known): ")+e.what());}
        const std::set<uint64_t> underWayBefore=storyCases.underWay();
        auto step=storyCases.step(v,now);
        // Say why an order left the orders under way (once, at the look it happened).
        for(auto m:underWayBefore)if(!storyCases.underWay().count(m)){
            std::ostringstream o;o<<"STORYCASES order "<<m<<" no longer under way: ";
            const mod::orders::Order* found=nullptr;for(auto& x:v.orders)if(x.id==m)found=&x;
            if(v.loading)o<<"a load (the order list is not trusted while the game loads)";
            else if(!found)o<<"it is gone from the order list";
            else if(found->result==mod::orders::Completed)o<<"completed";
            else if(found->state!=mod::orders::Progress)o<<"given up or failed (state "<<found->state<<" result "<<unsigned(found->result)<<")";
            else o<<"no longer shared (fewer than two cases, several goal points, or sharing off)";
            o<<"\n";note(o.str().c_str());}
        // The case ledger keeps the units of these orders (caseledger.h; docs/design/case-ledger.md, "Story units in the ledger"). It is
        // given what this look read: the orders under way, their delivered rows, where they are handed in.
        if(!v.loading){ordersInWork.clear();for(auto& o:v.orders)if(o.state==mod::orders::Progress&&o.result!=mod::orders::Completed)ordersInWork.insert(o.id);}
        if(!v.loading){orderGoals.clear();for(auto& [m,at]:v.goals)if(ordersInWork.count(m)&&!v.multipleGoals.count(m))orderGoals[m]=at;}
        caseMissions.clear();
        if(config.caseLedger){
            // An order that leaves the orders under way completed: its last hand-in ends it before the row is read delivered.
            if(v.sharing)for(auto m:underWayBefore)if(!storyCases.underWay().count(m))
                for(auto& o:v.orders)if(o.id==m&&o.result==mod::orders::Completed)caseCompleted.insert(m);
            if(v.sharing)for(auto m:storyCases.underWay()){
                mod::caseledger::Mission x;
                for(auto& u:v.units)if(u.mission==m){if(u.extra)x.own.insert(u.unit);else if(u.state==mod::orders::Delivered)x.delivered.insert(u.unit);}
                auto goal=v.goals.find(m);if(goal!=v.goals.end()){x.hasDestination=true;x.destination=goal->second;}
                caseMissions[m]=x;}
        }
        // The numbers the story document shows for this game's orders (casemarkers.h: a case pin's label).
        caseOrderNumbers.clear();
        for(auto& [m,text]:v.texts)if(text.number)caseOrderNumbers[m]=text.number;
        lookEarlyFinish(v,settings,now);
        tickOneHandin(v,settings,now);
        publishStoryState(v,settings,now);
        for(auto& line:step.info)storyLines.push_back(mod::debugmenu::wide(line));
        for(auto& line:step.log)note((line+"\n").c_str());
        if(!step.say.empty())if(auto* courier=groupCourier())courier->send(std::move(step.say));
    }
    void Runtime::tickGroupOrders(uint64_t now){
        tickStoryView();
        tickStoryCases(now);
        if(!config.groupOrders||config.strandToken.empty()||!sampler)return;
        if(!orderTried){orderTried=true;try{orderRequest=mod::orders::nativeRequest(*sampler);}catch(const std::exception& e){note((std::string("ORDER unavailable: ")+e.what()+"\n").c_str());}}
        if(!orderRequest)return;
        auto* courier=groupCourier();if(!courier)return;
        if(!together)together.emplace(config.playerId^(now*0x9e3779b97f4a7c15ull)^uint64_t(mod::nowUs()));
        std::vector<mod::groupevents::Event> heard;
        for(auto& a:std::exchange(orderReads,{})){
            if(!a.orders&&!groupOrderOffTold){groupOrderOffTold=true;note("GROUPORDER the server keeps orders each player's own (its rule cargo is off): nothing is shared\n");}
            for(auto& e:a.events)if(e.kind=="order"||e.kind=="unit")heard.push_back(e);}
        if(!heard.empty())together->hear(heard,now);
        if(now<groupOrderAt+mod::activeTimers().groupOrdersStepMs)return;
        groupOrderAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        auto anchor=anchorNow();
        if(anchor.entity!=groupOrderPorter){if(groupOrderPorter)together->reset();groupOrderPorter=anchor.entity;}   // another world: its parties are left
        if(!anchor.entity)return;
        std::optional<mod::grouporders::Place> porter;if(anchor.pose.available)porter=mod::puppet::transform(anchor.pose).position;
        auto orders=orderSnap.orders(*sampler,sampler->base,now);if(orders.empty())return;
        const auto& units=orderSnap.units(*sampler,sampler->base,now);
        auto step=together->step(now,orders,units,porter);
        for(auto& line:step.log)note((line+"\n").c_str());
        for(auto& r:step.apply){
            bool ok=false;
            if(r.what==mod::grouporders::Request::Unit){
                for(auto& u:units)if(u.mission==r.mission&&u.unit==r.unit&&u.state==mod::orders::NotDelivered){
                    const unsigned removed=deliverUnitHere(u,r.packed,r.life[0],r.life[1]);ok=true;
                    std::ostringstream o;o<<"GROUPORDER unit "<<int(r.unit)<<" of "<<std::hex<<r.mission<<std::dec<<" marked delivered, "<<removed<<" cargo record(s) removed\n";note(o.str().c_str());}}
            else{ok=orderRequest(r.mission,uint8_t(r.what));
                if(!ok){std::ostringstream o;o<<"GROUPORDER the game refused the request "<<int(r.what)<<" for order "<<std::hex<<r.mission<<std::dec<<"\n";note(o.str().c_str());}}
            together->done(r,ok);
            if(ok&&r.what==mod::grouporders::Request::Success)deliveryWatch.skip(r.mission);}   // not this porter's own delivery (tickGroupTogether)
        if(!step.say.empty())courier->send(std::move(step.say));
        for(auto l:step.lines)switch(l){
            case mod::grouporders::Line::Joined:orderLines.push_back(u"A porter here took this order: it is under way for you too. Give it up to go alone.");break;
            case mod::grouporders::Line::UnitByOther:orderLines.push_back(u"A porter on your order handed in part of it.");break;
            case mod::grouporders::Line::DoneByOther:orderLines.push_back(u"A porter on your order completed it.");break;
            case mod::grouporders::Line::GivenUpByLeader:orderLines.push_back(u"The porter who took your order gave it up.");break;}
        if(orderLines.size()>8)orderLines.erase(orderLines.begin(),orderLines.end()-8);
    }
    void Runtime::tickGroupVoidouts(uint64_t now){
        if(!config.groupVoidouts||!sampler)return;
        auto* courier=groupCourier();if(!courier)return;
        groupVoids.hear(std::exchange(voidReads,{}),now);
        if(jobGlue&&jobGlue->hostileRun())return;   // hostile mode: no crater is said or added while a hostile race runs (held until it ends)
        if(now<groupVoidAt+mod::activeTimers().groupVoidoutsStepMs||!cache.available||cache.gated||inEvent)return;
        groupVoidAt=now;
        if(!groupVoidTried){groupVoidTried=true;try{
            voidAdd=mod::voidout::nativeAdd(*sampler,[this](const std::string& row){note(row.c_str());});
            groupVoidArea=mod::voidout::nativeArea(*sampler);
        }catch(const std::exception& e){note((std::string("VOIDOUTSRV unavailable: ")+e.what()+"\n").c_str());}}
        if(!voidAdd||!groupVoidArea)return;
        auto anchor=anchorNow();if(!anchor.entity||!anchor.pose.available)return;
        uint64_t manager=0;if(!sampler->read(sampler->base+mod::game::DSCatcherManager::Slot,&manager,8)||!manager)return;
        auto step=groupVoids.step(mod::voidout::read(*sampler,sampler->base,true),anchor.entity^manager,groupVoidArea(),
            mod::puppet::transform(anchor.pose).position,now,[this](const mod::voidout::Crater& k){const auto id=voidAdd(k);if(id)craterReceived.insert(id);return id;});
        for(auto& e:step.say)note(("VOIDOUTSRV a crater appeared here -> server, key "+std::to_string(e.key)+"\n").c_str());
        if(step.added)note(("VOIDOUTSRV "+std::to_string(step.added)+" other players' craters queued here\n").c_str());
        courier->send(std::move(step.say));
        for(auto& name:step.names){auto clean=mod::nametag::fromUtf8(name);if(clean.empty())clean=u"A porter";voidLines.push_back(clean+u" voided out nearby.");}
        if(voidLines.size()>8)voidLines.erase(voidLines.begin(),voidLines.end()-8);
    }
    void Runtime::tickGroupCleared(uint64_t now){
        if(!clearedOn()||!sampler)return;
        auto* courier=groupCourier();if(!courier)return;
        groupCleared.hear(std::exchange(clearedReads,{}),now);
        if(now<groupClearedAt+mod::activeTimers().groupVoidoutsStepMs||!cache.available||cache.gated||inEvent)return;
        groupClearedAt=now;
        if(!clearedTried){clearedTried=true;
            try{clearedArea=mod::voidout::nativeArea(*sampler);}catch(const std::exception& e){note((std::string("CLEARED unavailable: ")+e.what()+"\n").c_str());}
#ifdef _WIN32
            // The game's own array grow (0x1907990, the one its append of a cleared sphere calls): only on the build whose bytes are pinned;
            // elsewhere a list without room is left alone and said so.
            static const mod::codepins::Pin grow{"array grow (cleared list)",mod::groupcleared::ArrayGrow,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x8b,0xf2,0x48,0x8b,0x79,0x08,0x48,0x8b,0xd9,0x3b,0x51,0x04,0x7f,0x13}};
            if(mod::codepins::differs(*sampler,grow).empty()){const auto base=sampler->base;clearedGrow=[base](uint64_t list,int32_t count)->uint64_t{return reinterpret_cast<uint64_t(*)(uint64_t,int32_t)>(base+mod::groupcleared::ArrayGrow)(list,count);};}
            else note("CLEARED the game's array grow differs here: a cleared area is written only where the list has room\n");
#endif
        }
        if(!clearedArea)return;
        auto anchor=anchorNow();if(!anchor.entity||!anchor.pose.available)return;
        uint64_t manager=0;if(!sampler->read(sampler->base+mod::game::DSCatcherManager::Slot,&manager,8)||!manager)return;
        mod::groupcleared::Look look;look.readable=true;look.spheres=mod::spawners::clearedSpheres(*sampler,sampler->base);
        look.world=anchor.entity^manager;look.area=clearedArea();look.here=mod::puppet::transform(anchor.pose).position;
        look.quiet=spawnMade.keep.on();                              // a shown copy was sent back: its new spheres are being taken out
        look.apply=!(fights&&fights->shown());                       // a copy of the owner's fight shown here adds the sphere itself when it ends
        auto writable=mod::mulegoal::nativeWritable();auto poke=mod::mulegoal::nativePoke();
        mod::groupcleared::Memory memory;
        memory.read=[this](uint64_t a,void* p,size_t n){return sampler->read(a,p,n);};
        memory.write=[&](uint64_t a,const void* p,size_t n){if(!writable(a,n))return false;poke(a,p,n);return true;};
        memory.grow=clearedGrow;
        mod::groupcleared::Put why=mod::groupcleared::Put::Done;
        auto step=groupCleared.step(look,now,[&](const mod::groupcleared::Sphere& s){
            why=mod::groupcleared::append(memory,manager,s);
            if(why==mod::groupcleared::Put::Done){
                std::ostringstream o;o<<"CLEARED a cleared area from another player written here: at "<<int(s[0])<<","<<int(s[1])<<" r "<<int(s[2])<<", "<<int(s[3])<<" s left\n";note(o.str().c_str());return true;}
            if(now>=clearedRefusedAt+30000){clearedRefusedAt=now;note((std::string("CLEARED a cleared area was not written here: ")+mod::groupcleared::putText(why)+"\n").c_str());}
            return false;});
        for(auto& e:step.say){std::ostringstream o;o<<"CLEARED a cleared area appeared here -> server, key "<<e.key<<" at "<<int(e.place[0])<<","<<int(e.place[1])<<" r "<<int(e.data[0])<<"\n";note(o.str().c_str());}
        for(auto& name:step.names)note(("CLEARED "+name+" cleared an area nearby\n").c_str());
        courier->send(std::move(step.say));
    }
    void Runtime::tickGroupTogether(uint64_t now){
        if(!config.groupTogether||config.strandToken.empty()||!sampler)return;
        if(!deliveryCourier){
            auto at=serverAt();if(!at)return;
            const std::string target=at->base+api::Together,token=config.strandToken,me="me="+std::to_string(config.playerId);const uint32_t address=at->address;const uint16_t port=at->port;
            deliveryCourier=std::make_unique<mod::together::Courier>(
                [=](const std::string& since){auto r=mod::strand::get(address,port,target+"?"+me+(since.empty()?std::string():"&since="+since),token,mod::strand::ConnectMs);return mod::together::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::together::Result{r.status,r.body};},
                [this](const std::string& s){note(s.c_str());});
            note("TOGETHER on (group play): deliveries made with players near are said to the server, credits read back\n");}
        for(auto& s:deliveryCourier->said()){
            if(s.status!=200||s.credited.empty())continue;
            std::vector<std::string> names;for(auto& c:s.credited)names.push_back(c.second.empty()?"player "+std::to_string(c.first):c.second);
            deliveryCredited+=s.credited.size();deliveryLines.push_back(mod::together::deliveredLine(names));
            note(("TOGETHER the server credited "+std::to_string(s.credited.size())+" near, refused "+std::to_string(s.refused)+"\n").c_str());}
        for(auto& r:deliveryCourier->reads()){
            if(!r.on&&!deliveryOffTold){deliveryOffTold=true;note("TOGETHER the server's rule together is off: nobody is credited there\n");}
            for(auto& c:deliveryTold.take(r)){
                ++deliveryHeard;deliveryLines.push_back(mod::together::creditLine(c));
                std::ostringstream o;o<<"TOGETHER credited: delivered with "<<c.from<<", order "<<std::hex<<c.order<<std::dec<<", "<<c.cases<<" cases, "<<c.likes<<" likes\n";note(o.str().c_str());}}
        if(deliveryLines.size()>8)deliveryLines.erase(deliveryLines.begin(),deliveryLines.end()-8);
        if(now<deliveryAt+mod::activeTimers().togetherStepMs)return;
        deliveryAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        auto anchor=anchorNow();
        if(anchor.entity!=deliveryPorter){if(deliveryPorter)deliveryWatch.reset();deliveryPorter=anchor.entity;}   // a load: learn again
        if(!anchor.entity)return;
        std::optional<mod::together::Place> porter;porter=cache.local.position;   // the core's axes, like the others'
        std::vector<mod::together::Near> near;for(auto& s:othersShown)near.push_back({s.id,s.name.empty()?"player "+std::to_string(s.id):s.name,s.render.state.position});
#ifndef MOD_FAKE_NETWORK
        auto orders=orderSnap.orders(*sampler,sampler->base,now);if(orders.empty())return;
        const auto& units=orderSnap.units(*sampler,sampler->base,now);
        std::set<uint64_t> going;for(auto& o:orders)if(o.state==mod::orders::Progress&&mod::orders::shareable(o))going.insert(o.id);
        auto facts=mod::together::readFacts(*sampler,orderSnap.table(*sampler,sampler->base,now),going);
#else
        auto orders=fakeOrders;auto units=fakeUnits;auto facts=fakeFacts;
#endif
        auto step=deliveryWatch.step(now,orders,units,facts,porter,near);
        for(auto& line:step.log)note((line+"\n").c_str());
#ifndef MOD_MUTANT_TOGETHER_GROUP
        for(auto& d:step.deliveries){deliveryCourier->send(mod::together::body(d,config.playerId));++deliverySaid;}
#endif
    }
    void Runtime::tickGroupEnemies(uint64_t now){
        if(!config.groupEnemies||config.strandToken.empty()||!sampler)return;
        // No cargo moves into a MULE this game follows for another game, nor into a MULE post while it follows MULEs and runs none
        // (baggagegate.h). The detour on the game's own check is a native write: only with group_baggage_gate_apply.
        if(config.groupBaggageGate&&config.groupBaggageGateApply){
            if(!baggageGateTried){baggageGateTried=true;try{mod::baggagegate::install(*sampler);note("BAGGAGE the can-move check is gated\n");}catch(const std::exception& e){note((std::string("BAGGAGE gate unavailable: ")+e.what()+"\n").c_str());}}
            const auto gate=worldPuppetCarriers(now);const bool held=gate.held;mod::baggagegate::setPuppets(gate.carriers,gate.held&&!gate.runs);
            if(mod::baggagegate::installed()&&(now>=baggageNotedAt+30000||held!=baggageNotedHeld)){const auto n=mod::baggagegate::counts();
                if(n.checks!=baggageNotedChecks||n.refused!=baggageNotedRefused||held!=baggageNotedHeld){baggageNotedAt=now;baggageNotedChecks=n.checks;baggageNotedRefused=n.refused;baggageNotedHeld=held;
                    note(("BAGGAGE checks "+std::to_string(n.checks)+" refused "+std::to_string(n.refused)+" unread "+std::to_string(n.unread)+" puppets "+(held?"yes":"no")
                         +" (carriers "+std::to_string(gate.carriers.size())+", runs "+(gate.runs?"yes":"no")+", own MULE moves "+std::to_string(n.ownMule)+")\n").c_str());}}}
        if(!enemyTried){try{campAlert=censusWriter(mod::enemies::nativeAlert(*sampler));}catch(const std::exception& e){note((std::string("ENEMY camp alert call unavailable: ")+e.what()+"\n").c_str());}}
        if(!enemyTried){enemyTried=true;try{enemyDefeat=censusWriter(mod::enemies::nativeDefeat(*sampler));}catch(const std::exception& e){note((std::string("ENEMY unavailable: ")+e.what()+"\n").c_str());}}
        if(!enemyDefeat)return;
        if(!groupCourier())return;
        auto reads=std::exchange(enemyReads,{});
        if(!cache.available||cache.gated||inEvent)reads.clear();
        {std::vector<mod::groupevents::Event> lv;levelsStep(reads,now,lv);rainStep(reads,now,lv);enemyCourier->send(std::move(lv));}
        if(reads.empty()&&now-groupEnemyAt<mod::activeTimers().groupEnemyStepMs)return;
        groupEnemyAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        if(!btTried){btTried=true;try{btDestroy=censusWriter(mod::bts::nativeDestroy(*sampler));btHurt=mod::bts::nativeHurt(*sampler);btCatcher=mod::bts::nativeCatcher(*sampler);}catch(const std::exception& e){note((std::string("BT unavailable: ")+e.what()+"\n").c_str());}}
        if(btDestroy&&!btDestroyAs)try{btDestroyAs=censusWriter(mod::bts::nativeDestroyAs(*sampler));}catch(const std::exception& e){note((std::string("BT unavailable: ")+e.what()+"\n").c_str());}
        auto gazers=btDestroy?censusNow().gazers(*sampler):std::vector<mod::bts::Gazer>{};
        for(auto& a:reads)for(auto& e:a.events)if(e.kind=="gazer"&&btDestroy&&btDestroyAs)
            if(auto* g=mod::bts::GazerSync::wanted(gazers,uint64_t(e.key))){
                // The killer's cause written first: this game's own defeat notify carries it, so a mission that counts the kill
                // (order 15: a hematic kill after GoToBTArea) counts it here too, by its own script.
                const uint32_t cause=mod::bts::causeOf(e.value);gazerSync.applied(uint64_t(e.key));btDestroyAs(g->address,cause);++btApplied;
                std::ostringstream o;o<<"BT another player destroyed a gazer: gone here too (cause 0x"<<std::hex<<cause<<std::dec<<")\n";note(o.str().c_str());}
        if(btDestroy)gazerHpHear(reads,gazers,now);
        auto mules=censusNow().mules(*sampler);
        auto camps=campAlert?censusNow().camps(*sampler):std::vector<mod::enemies::Camp>{};
        for(auto& a:reads)for(auto& e:a.events){
            if(e.kind=="camp"){if(calmRun())continue;   // the world leaves him alone: no alarm from elsewhere either
                if(auto* c=campSync.wanted(camps,uint64_t(e.key))){campSync.applied(uint64_t(e.key));campAlert(c->uuid);++enemyApplied;note("ENEMY another player's camp alarm: this game's camp is put on alert\n");}continue;}
            if(e.kind!="mule")continue;
            // A corpse's fate rides the same event (corpse.h): 3 says it lies (the defeat kind), 4 carried and 5 gone are not defeat kinds and never
            // reach the down rules below.
            if(e.value>=mod::corpse::ValueLying&&e.value<=mod::corpse::ValueGone){
                if(config.groupCorpses)if(auto st=mod::corpse::fromValue(uint8_t(e.value)))if(corpseTable.merge(uint64_t(e.key),*st,e.stamp))++corpseHeard;
                if(e.value>mod::corpse::ValueLying)continue;}
            mod::enemies::Down d{uint64_t(e.key),uint8_t(e.value)};
            // A MULE some game runs by the authority scheme (group_enemy_authority): the authority decides whether it is down, and
            // its word reaches this game's copy as a condition (applied above, not echoed): a down by UUID is not taken twice.
            if(worldHandled.count(d.key)){++enemyWorldIgnored;continue;}
            if(auto* m=enemySync.wanted(mules,d)){
                enemySync.applied(d.key);enemyDefeat(m->address,d.kind);++enemyApplied;
                if(d.kind!=mod::enemies::Fainted&&d.kind!=mod::enemies::Dead)enemyRetry[d.key]=now;
                std::ostringstream o;o<<"ENEMY another player put a MULE down: id "<<std::hex<<m->id<<std::dec<<" kind "<<int(d.kind)<<"\n";note(o.str().c_str());}}
        for(auto it=enemyRetry.begin();it!=enemyRetry.end();){
            if(now-it->second<1000){++it;continue;}
            for(auto& m:mules)if(!m.clone&&mod::enemies::key(m.uuid)==it->first&&mod::enemies::condition(m.state,m.flags)==mod::enemies::Up&&m.state!=5){
                enemyDefeat(m.address,mod::enemies::Fainted);note("ENEMY another player's MULE still stood here: made to faint instead\n");}
            it=enemyRetry.erase(it);}
        if(config.groupCorpses&&corpseTable.size())tickCorpses(mules,now);
        std::vector<mod::groupevents::Event> out;
        auto anchor=anchorNow();
        if(anchor.entity!=groupEnemyPorter){corpseWatch.reset();corpseHidden.clear();corpseActed.clear();groupEnemyPorter=anchor.entity;groupEnemySettled=now+mod::activeTimers().groupEnemySettleMs;groupEnemyTell=true;}
        if(groupEnemyTell&&groupEnemyPorter&&now>=groupEnemySettled){groupEnemyTell=false;
            for(auto& d:mod::enemies::Sync::everything(mules))out.push_back({"mule",int64_t(d.key),d.kind});
            for(auto k:mod::bts::GazerSync::everything(gazers))out.push_back({"gazer",int64_t(k),1});
            if(!out.empty())note(("ENEMY "+std::to_string(out.size())+" MULEs are down in this world -> server\n").c_str());}
        for(auto k:campSync.observe(camps)){if(calmRun())continue;   // taken back here at once: nobody else has to hear of it
            out.push_back({"camp",int64_t(k),mod::enemies::CampAlert});note("ENEMY a camp went on alert here -> server\n");}
        if(btDestroy)for(auto k:gazerSync.observe(gazers)){
            uint32_t cause=0;for(auto& g:gazers)if(mod::bts::key(g.uuid)==k)cause=g.cause;
            out.push_back({"gazer",int64_t(k),mod::bts::causeCode(cause)});
            std::ostringstream o;o<<"BT a gazer was destroyed here (cause 0x"<<std::hex<<cause<<std::dec<<") -> server\n";note(o.str().c_str());}
        if(btDestroy)gazerHpSay(gazers,now,out);
        for(auto& d:enemySync.observe(mules)){out.push_back({"mule",int64_t(d.key),d.kind});std::ostringstream o;o<<"ENEMY a MULE went down here: kind "<<int(d.kind)<<" -> server\n";note(o.str().c_str());}
        if(config.groupCorpses){
            std::vector<mod::corpse::Look> looks;
            for(auto& m:mules){
                if(m.clone)continue;
                mod::corpse::Look l;l.key=mod::enemies::key(m.uuid);l.removed=m.state==5;l.dead=m.state==3;l.carried=l.dead&&m.rides;l.realized=m.lod==2;
                if(l.dead){uint32_t f=0;l.hidden=sampler->read(m.address+mod::corpse::FlagsOffset,&f,4)&&(f&mod::corpse::HiddenBit);}
                looks.push_back(l);}
            for(auto& f:corpseWatch.observe(looks,[&](uint64_t k){return corpseTable.held(k)||corpseHidden.count(k)>0;})){
                out.push_back({"mule",int64_t(f.key),f.value});++corpseSaid;
                std::ostringstream o;o<<"CORPSE "<<(f.value==mod::corpse::ValueGone?"gone":f.value==mod::corpse::ValueCarried?"carried":"put down")<<" here: key "<<std::hex<<f.key<<std::dec<<" -> server\n";note(o.str().c_str());}}
        enemyCourier->send(std::move(out));
    }
    // What this game does to its copy of a MULE whose corpse another game carried off or disposed of (corpse.h act()). A standing copy is put down
    // by the game's own defeat, once per change of the news; the hide of a dead copy is the native call behind group_corpse_apply (off: counted and
    // logged as would-hide). A copy this game hid is shown again when the news says it lies.
    void Runtime::tickCorpses(const std::vector<mod::enemies::Mule>& mules,uint64_t now){
        (void)now;
        if(!corpseTried){corpseTried=true;if(config.groupCorpseApply)try{corpseHide=censusWriter(mod::corpse::nativeHide(*sampler));}catch(const std::exception& e){note((std::string("CORPSE hide unavailable: ")+e.what()+"\n").c_str());}}
        for(auto& m:mules){
            if(m.clone)continue;
            const uint64_t key=mod::enemies::key(m.uuid);const auto state=corpseTable.get(key);
            if(state==mod::corpse::State::None)continue;
            uint32_t flags=0;
            mod::corpse::Local l;l.present=m.state!=5;l.dead=m.state==3;l.carriedHere=l.dead&&m.rides;
            if(l.dead)l.hidden=sampler->read(m.address+mod::corpse::FlagsOffset,&flags,4)&&(flags&mod::corpse::HiddenBit);
            l.hiddenByUs=corpseHidden.count(key)>0;
            const auto act=mod::corpse::act(state,l);
            if(act==mod::corpse::Act::None)continue;
            const uint32_t tag=uint32_t(state)*8+uint32_t(act);
            const bool again=corpseActed.count(key)&&corpseActed[key]==tag;
            std::ostringstream o;o<<"CORPSE "<<mod::corpse::text(state)<<" elsewhere: "<<mod::corpse::text(act)<<" key "<<std::hex<<key<<std::dec;
            if(act==mod::corpse::Act::PutDown){
                if(again||!enemyDefeat||worldHandled.count(key))continue;   // a MULE some game runs: its authority's condition decides
                enemySync.applied(key);enemyDefeat(m.address,mod::enemies::Dead);++corpseActs;o<<"\n";note(o.str().c_str());}
            else if(act==mod::corpse::Act::Hide){
                if(corpseHide){if(again)continue;corpseHide(m.address,true);corpseHidden.insert(key);++corpseActs;o<<"\n";note(o.str().c_str());}
                else if(!again){o<<" (not done: group_corpse_apply is off)\n";note(o.str().c_str());}}
            else if(act==mod::corpse::Act::Show){
                if(!corpseHide||again)continue;corpseHide(m.address,false);corpseHidden.erase(key);++corpseActs;o<<"\n";note(o.str().c_str());}
            corpseActed[key]=tag;}
    }
    void Runtime::tickMuleGoto(uint64_t now) {
        auto& g=muleGoto;if(!g.active||!sampler)return;
        if(now>=g.watchUntil){g.active=false;std::ostringstream o;o<<"MULEGOAL test: forced end key "<<std::hex<<g.key<<std::dec<<" writes "<<g.writes<<" refusals "<<g.refusals<<" last "<<(g.stopped.empty()?"ok":g.stopped)<<"\n";note(o.str().c_str());return;}
        mod::mulegoal::Vec3 mule{};bool placed=sampler->read(g.chain.actor+mod::game::GameActor::Place,mule.data(),24);
        if(now<g.until){
            auto anchor=anchorNow();std::string why="porter or MULE position unreadable";
            if(placed&&anchor.pose.available)why=mod::mulegoal::force(*sampler,sampler->base,g.chain,mule,mod::puppet::transform(anchor.pose).position,g.destination,g.first,mod::mulegoal::nativeWritable(),mod::mulegoal::nativePoke());
            if(why.empty()){++g.writes;g.first=false;}else ++g.refusals;
            g.stopped=why;
        }
        if(now<g.logAt)return;
        g.logAt=now+mod::mulegoal::LogMs;
        auto c=mod::mulegoal::read(*sampler,sampler->base,g.chain.actor);
        std::ostringstream o;o<<"MULEGOAL test: forced watch key "<<std::hex<<g.key<<std::dec<<" phase "<<(now<g.until?"writing":"after")<<" writes "<<g.writes<<" refusals "<<g.refusals<<" last "<<(g.stopped.empty()?"ok":g.stopped)<<" at ";
        if(placed)o<<mule[0]<<","<<mule[1]<<","<<mule[2];else o<<"unreadable";
        o<<mod::mulegoal::describe(c,sampler->base)<<"\n";note(o.str().c_str());
    }
    void Runtime::tickPad() {
        if(!config.virtualPad)return;
        if(std::filesystem::exists(padCommand)) {
            std::string text;
            try{text=readConfig(padCommand);std::filesystem::remove(padCommand);}
            catch(const std::exception&){return;}   // busy: asked again next tick, never a failed tick (that ends the game)
            try {
                auto steps=mod::pad::parse(text,mod::runStamp());auto n=steps.size();
                {std::lock_guard<std::mutex> l(padShared.lock);padShared.player.load(std::move(steps));}
                padRunning=true;note(("PAD script started steps="+std::to_string(n)+"\n").c_str());
            } catch(const std::exception& e) {note((std::string("PAD script refused: ")+e.what()+"\n").c_str());}
        }
        if(padRunning)tickPadUntil();
        if(padRunning) {bool done,failed;std::string why;{std::lock_guard<std::mutex> l(padShared.lock);done=padShared.player.done();failed=padShared.player.failed();why=padShared.player.failure();}
            if(done&&failed){padRunning=false;note(("PAD script FAILED: "+why+" (UI state: "+(uiWatch.text().empty()?"not read":uiWatch.text())+")\n").c_str());}
            else if(done){padRunning=false;note("PAD script finished\n");}}
    }
    // The `until near|still|carried` step that is running, looked at once a tick (pad.h; `until ui` is tickUi's, as waitui).
    void Runtime::tickPadUntil() {
        const auto now=mod::nowMs();mod::pad::Cond c;size_t step=0;uint8_t load=0;
        {std::lock_guard<std::mutex> l(padShared.lock);auto* w=padShared.player.awaiting(now);if(!w)return;
            c=*w;step=padShared.player.index();load=padShared.player.loads();}
        mod::pad::Seen s;
        if(sampler){
            const auto anchor=anchorNow();
            if(anchor.pose.available){const auto p=mod::puppet::transform(anchor.pose).position;s.placed=true;s.x=p[0];s.y=p[1];s.z=p[2];}
            uint64_t manager=0;
            if(c.kind==mod::pad::Cond::Carried&&anchor.entity&&cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
                if(auto items=mod::carry::readCarried(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager)){
                    s.cargo=true;for(const auto& i:*items)s.carried+=i.hash==c.hash;}
        }
        std::string value;const bool holds=padJudge.check(c,step,load,s,now,value);
        {std::lock_guard<std::mutex> l(padShared.lock);auto& p=padShared.player;
            if(!p.awaiting(now)||p.index()!=step||p.loads()!=load)return;   // another step or script since
            p.saw(value);if(holds)p.met(now);}
        if(holds)note(("PAD until met: "+c.text+" ("+value+")\n").c_str());
    }
    void Runtime::sampleCutscene(mod::cutscene::Callback source){
        if(!cutsceneWatch.enabled()||!sampler)return;
        auto line=cutsceneWatch.sample(*sampler,mod::nowMs(),source);if(line.empty())return;
        // Diagnostics stay in the mod log; note() also echoes to the in-game command panel.
        logWrite(line.data(),line.size());
    }
    void Runtime::tickUi() {
        bool force=false,dump=false;auto now=mod::nowMs();
        if(commandWaiting(uiCommand)) {
            auto text=takeCommand(uiCommand,"ui");auto stamp=" "+mod::runStamp()+"\n";
            if(cutsceneWatch.command(text,mod::runStamp())){}
            else if(text=="cutvote state"+stamp){cutvoteLab=true;tickCutvote(now);note((cutvoteState()+"\n").c_str());}
            else if(text=="cutvote skip"+stamp){cutvoteLab=true;tickCutvote(now);
                note(cutvoteTrigger.ask(cutvoteScene)?"CUTVOTE native skip requested\n":"CUTVOTE native skip unavailable for this scene\n");}
            else if(text=="on"+stamp)uiOn=true;else if(text=="off"+stamp)uiOn=false;
            else if(text=="state"+stamp)force=true;else if(text=="dump"+stamp)dump=true;
            else note("UI command refused (on, off, state, dump, cutscene on|off|once, cutvote state|skip)\n");
        }
        std::string wanted;
        if(padRunning){std::lock_guard<std::mutex> l(padShared.lock);if(auto w=padShared.player.waiting(now))wanted=*w;}
        if(!sampler){if(force||dump)note("UI state: unknown (no reader in this mode)\n");return;}
        if(!force&&!dump&&wanted.empty()&&(!(uiOn||config.virtualPad)||!uiWatch.due(now)))return;
        auto state=mod::ui::read(*sampler,sampler->base,cache.available,true);
        if(uiWatch.changed(state,now)||force)note(("UI state: "+uiWatch.text()+"\n").c_str());
        if(dump)for(auto& row:mod::ui::dump(*sampler,sampler->base,cache.available))note((row+"\n").c_str());
        if(!wanted.empty()&&mod::ui::matches(state,wanted)){
            {std::lock_guard<std::mutex> l(padShared.lock);padShared.player.met(mod::nowMs());}
            note(("PAD waitui met: "+wanted+"\n").c_str());
        }
    }
    void Runtime::notePose() {
        if(!game||(poseLogged&&posePublished==poseAvailable))return;
        poseLogged=true;posePublished=poseAvailable;
        note((std::string("POSE ")+(poseAvailable?"available":"unavailable")+" reason="+poseReason+"\n").c_str());
    }
    bool Runtime::commandWaiting(const std::filesystem::path& file){
        return !file.empty()&&(commandInbox.pending(file.filename().string())||std::filesystem::exists(file));
    }
    std::string Runtime::peekCommand(const std::filesystem::path& file){
        if(auto text=commandInbox.peek(file.filename().string()))return *text;
        return readConfig(file);
    }
    std::string Runtime::takeCommand(const std::filesystem::path& file,const char* what){
        // A line of a lab command file taken (puppet.cargo, .debug, .environment, .vehicle; the debug menu, Strandbox and a job's traps post
        // to them too) is a lab tool in use: the achievements rule taints the session (achievements.h).
        auto lab=[&](const std::string& line){
            if(line.empty())return;
            const std::string n=file.filename().string();
            if(n=="puppet.cargo"||n=="puppet.debug"||n=="puppet.environment"||n=="puppet.vehicle"||n=="puppet.character")++achCommands;};
        if(auto text=commandInbox.take(file.filename().string())){lab(*text);return *text;}
        auto text=readConfig(file);
        if(!std::filesystem::remove(file)&&what)throw std::runtime_error(std::string("cannot consume ")+what+" command");
        lab(text);
        return text;
    }
    void Runtime::note(const char* s) {
        menuEcho(s);
        diagnostic.Line(s);
        if(!std::strncmp(s,"LINK",4)||!std::strncmp(s,"STATE",5)||!std::strncmp(s,"POSE",4)||!std::strncmp(s,"HANDSHAKE",9))diagnostic.Flight(s);
        std::cerr<<"mod: "<<s<<'\n';
#ifdef _WIN32
        OutputDebugStringA(s);
#endif
        logWrite(s,strlen(s));
    }
    void Runtime::logWrite(const char* s,size_t n){
        if(!log.ready())return;
        const bool ok=log.write(s,n);
#ifndef MOD_MUTANT_LOG_THROWS
        if(!ok&&log.dropped()==1)diagnostic.Line("LOG the mod log cannot be written; its lines are dropped and counted (log_dropped in the status)");
#else
        if(!ok)throw std::runtime_error("mod log write failure");
#endif
    }
#ifdef MOD_FAKE_NETWORK
    void Runtime::breakLogForTest(){
        const int unwritable=open("/dev/null",O_RDONLY);if(unwritable!=-1)log.adoptForTest(unwritable);
    }
#endif

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
