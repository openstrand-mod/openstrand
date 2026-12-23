#include "setupwatch.h"
#include "gamelayout.h"
#include <cstdio>
namespace mod::setupwatch {
namespace {
template<class T> bool get(const discovery::Sampler& s,uint64_t at,T& v){return at&&s.read(at,&v,sizeof v);}
uint64_t object(const discovery::Sampler& s,uint64_t slot){uint64_t v=0;return get(s,s.base+slot,v)?v:0;}
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
}
Waits look(const discovery::Sampler& s,uint64_t player,const std::function<bool(uint64_t,uint64_t)>& ready){
    Waits w;const uint64_t gs=object(s,game::DSGameState::Slot);uint64_t now=0,next=0;int32_t step=0;
    if(!get(s,gs+game::DSGameState::Bits-8,now)||!get(s,gs+game::DSGameState::Bits,next)||!get(s,gs+Step,step))return w;
    w.known=true;w.setup=((now|next)&SetupBit)&&!((now|next)&LoadingBit);if(!w.setup)return w;
    get(s,gs+Seconds,w.seconds);auto say=[&](std::string t){w.what.push_back(std::move(t));};
    if(step!=Waiting){say("its step is "+std::to_string(step)+", not "+std::to_string(Waiting));return w;}
    uint8_t held=0;if(get(s,gs+Held,held)&&held)say("it is held (+0x5ec)");
    if(now>>10&1)say("the state's bit 10");
    {int32_t n=0;if(get(s,object(s,game::GameModule::Slot)+game::GameModule::PauseCounter,n)&&n>0)say("the game is paused "+std::to_string(n)+" times");}
    if(player){uint64_t mover=0,ride=0;uint8_t on=0;int32_t state=0;
        if(!get(s,player+PlayerMover,mover)||!mover)say("the player has no mover");else if(get(s,mover+MoverReady,on)&&!on)say("the player is not standing in the world yet");
        if(get(s,player+PlayerRide,ride)&&ride&&get(s,ride+RideState,state)&&state)say("the player's ride state is "+std::to_string(state));}
    {int32_t n=0;if(get(s,object(s,PlayerStatusSlot)+PlayerStage,n)&&n<2)say("the player's stage is "+std::to_string(n));}
    if(const uint64_t c=object(s,game::DSBaggage2Manager::Slot)){for(auto q:CargoQueues){int32_t n=0;if(get(s,c+q,n)&&n)say("cargo still to be done: "+std::to_string(n)+" (+"+hex(q)+")");}
        uint8_t f=0;if(get(s,c+CargoFlags,f)&&(f&4))say("the cargo manager is busy");}
    {uint32_t f=0;if(get(s,object(s,game::DSConstructionPointManager::Slot)+BuildFlags,f)&&(f&BuildBusy))say("structures are still being made");}
    if(const uint64_t m=object(s,game::GameActorManager::Slot);m&&ready){int32_t n=0;uint64_t units=0,table=0,asks=0;
        if(get(s,m,table)&&get(s,table+8*ManagerReadySlot,asks)&&asks==s.base+ManagerReady&&get(s,m+game::GameActorManager::UnitCount,n)&&get(s,m+game::GameActorManager::Units,units)&&n>0&&unsigned(n)<=UnitsMost)for(int32_t i=0;i<n;++i){
            uint64_t u=0,vt=0,code=0;int32_t id=0,actors=0;if(!get(s,units+8*uint64_t(i),u)||!get(s,u,vt)||!get(s,vt+8*UnitReadySlot,code)||!code||ready(u,code))continue;
            get(s,u+game::GameActorUnit::FirstId,id);get(s,u+game::GameActorUnit::ActorCount,actors);
            say("actor unit "+std::to_string(i)+" is not ready: vtable "+hex(s.base.offset(vt))+", first id "+hex(uint32_t(id))+", "+std::to_string(actors)+" actors");}}
    {int32_t n=-1;if(get(s,object(s,AreaManagerSlot)+AreaAsked,n)&&n!=-1)say("another area is asked for ("+std::to_string(n)+")");}
    {uint8_t streaming=0,scenes=1;if(((get(s,gs+Streaming,streaming)&&streaming)||(now>>14&1))&&get(s,object(s,SceneManagerSlot)+SceneReady,scenes)&&!scenes)say("scenes are still loading");}
    {int32_t n=0;if(get(s,object(s,game::DSMissionSystem::Slot)+OrderQueue,n)&&n>0)say(std::to_string(n)+" order changes are still to be worked through");}
    return w;}
}
