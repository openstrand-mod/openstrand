// Why the game does not come out of its set-up (setupwatch.h).
#include "setupwatch.h"
#include "gamelayout.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace mod;
int main(){
    testsup::Memory m;const uint64_t base=0x7ff700000000;discovery::Sampler s(m.reader(),image::Base(base));using namespace setupwatch;
    // The world as it is a moment before the set-up ends: everything it waits for is there.
    const uint64_t gs=0x1000,module=0x20000,player=0x40000,mover=0x50000,ride=0x51000,status=0x52000,cargo=0x100000,build=0x700000,actors=0x60000,table=0x61000,list=0x62000,area=0x63000,scenes=0x64000,orders=0xd00000;
    auto slot=[&](uint64_t at,uint64_t v){m.put(base+at,v);};
    slot(game::DSGameState::Slot,gs);slot(game::GameModule::Slot,module);slot(PlayerStatusSlot,status);slot(game::DSBaggage2Manager::Slot,cargo);slot(game::DSConstructionPointManager::Slot,build);
    slot(game::GameActorManager::Slot,actors);slot(AreaManagerSlot,area);slot(SceneManagerSlot,scenes);slot(game::DSMissionSystem::Slot,orders);
    m.put(gs+8,SetupBit);m.put(gs+0x10,uint64_t(0));m.put(gs+Step,Waiting);m.put(gs+Seconds,3.5f);m.put(gs+Held,uint8_t(0));m.put(gs+Streaming,uint8_t(0));m.put(module+game::GameModule::PauseCounter,int32_t(0));
    m.put(player+PlayerMover,mover);m.put(mover+MoverReady,uint8_t(1));m.put(player+PlayerRide,ride);m.put(ride+RideState,int32_t(0));m.put(status+PlayerStage,int32_t(2));
    for(auto q:CargoQueues)m.put(cargo+q,int32_t(0));
    m.put(cargo+CargoFlags,uint8_t(0));m.put(build+BuildFlags,uint32_t(0));m.put(area+AreaAsked,int32_t(-1));m.put(scenes+SceneReady,uint8_t(1));m.put(orders+OrderQueue,int32_t(0));
    m.put(actors,table);m.put(table+8*ManagerReadySlot,base+ManagerReady);m.put(actors+game::GameActorManager::UnitCount,int32_t(3));m.put(actors+game::GameActorManager::Units,list);
    for(uint64_t i=0;i<3;++i){const uint64_t u=0x70000+i*0x1000,vt=base+0x3db0000+i*0x100;m.put(list+8*i,u);m.put(u,vt);m.put(vt+8*UnitReadySlot,base+0x2000000+i);m.put(u+game::GameActorUnit::FirstId,int32_t(0xe000+i));m.put(u+game::GameActorUnit::ActorCount,int32_t(4));}
    uint64_t late=0;unsigned asked=0;const auto ready=[&](uint64_t u,uint64_t code){++asked;CHECK(code>=base+0x2000000&&code<base+0x2000003);return u!=late;};
    {const auto w=look(s,player,ready);CHECK(w.known&&w.setup&&w.seconds==3.5f&&w.what.empty()&&asked==3);}
    // Each of them alone, named.
    auto only=[&](const char* says){const auto w=look(s,player,ready);const bool ok=w.what.size()==1&&w.what[0].find(says)!=std::string::npos;if(!ok)std::printf("%s: %zu %s\n",says,w.what.size(),w.what.empty()?"":w.what[0].c_str());CHECK(ok);};
#define ONE(at,bad,good,says) m.put(at,bad);only(says);m.put(at,good)
    ONE(gs+Held,uint8_t(1),uint8_t(0),"held");ONE(module+game::GameModule::PauseCounter,int32_t(2),int32_t(0),"paused 2 times");ONE(mover+MoverReady,uint8_t(0),uint8_t(1),"not standing");ONE(ride+RideState,int32_t(5),int32_t(0),"ride state is 5");
    ONE(status+PlayerStage,int32_t(1),int32_t(2),"stage is 1");ONE(cargo+CargoQueues[3],int32_t(7),int32_t(0),"7 (+0x45d360)");ONE(cargo+CargoFlags,uint8_t(4),uint8_t(0),"cargo manager is busy");ONE(build+BuildFlags,uint32_t(0x11),uint32_t(1),"structures");
    ONE(area+AreaAsked,int32_t(100),int32_t(-1),"another area");ONE(orders+OrderQueue,int32_t(1),int32_t(0),"1 order changes");
    m.put(scenes+SceneReady,uint8_t(0));CHECK(look(s,player,ready).what.empty());ONE(gs+Streaming,uint8_t(1),uint8_t(0),"scenes are still loading");m.put(scenes+SceneReady,uint8_t(1));
    late=0x71000;only("actor unit 1 is not ready: vtable 0x3db0100, first id 0xe001, 4 actors");
    // The units are asked only when the caller can, and only where the manager asks them as this build does.
    CHECK(look(s,player).what.empty());asked=0;m.put(table+8*ManagerReadySlot,base+ManagerReady+0x10);CHECK(look(s,player,ready).what.empty()&&asked==0);m.put(table+8*ManagerReadySlot,base+ManagerReady);late=0;
    // Loading, or in the world: nothing to say. Another step: that alone. Nothing readable: not known.
    m.put(gs+8,SetupBit|LoadingBit);CHECK(!look(s,player,ready).setup);m.put(gs+8,uint64_t(1)<<35);CHECK(look(s,player,ready).known&&!look(s,player,ready).setup);m.put(gs+8,SetupBit);
    ONE(gs+Step,int32_t(1),Waiting,"step is 1");m.deny(gs+8,8);CHECK(!look(s,player,ready).known);
    if(!failures)std::puts("setupwatch tests passed");
    return failures?1:0;
}
