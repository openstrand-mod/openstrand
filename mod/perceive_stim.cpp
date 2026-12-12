#include "perceive_stim.h"
#include "codepins.h"
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
namespace mod::perceive::stim {
namespace {
bool pointerLike(uint64_t p){return p>=0x10000&&p<0x0000800000000000ULL&&!(p&7);}
uint32_t bits(float f){uint32_t u;std::memcpy(&u,&f,4);return u;}
}
Stimuli::Stimuli(const Calls& c,uint64_t base):c_calls_(c),base_(base){}
Stimuli::Rec* Stimuli::find(uint64_t player){auto it=recs_.find(player);return it==recs_.end()?nullptr:&it->second;}
const Stimuli::Rec* Stimuli::find(uint64_t player) const {auto it=recs_.find(player);return it==recs_.end()?nullptr:&it->second;}
size_t Stimuli::count() const {return recs_.size();}
bool Stimuli::inLive(uint64_t mgr,uint64_t stim) const {
    uint64_t s=0;if(!stim||!c_calls_.read(mgr+LiveOff,&s,8))return false;
    for(unsigned n=0;s&&n<ListCap;++n){
        if(s==stim)return true;
        uint64_t next=0;if(!c_calls_.read(s+SNext,&next,8))return false;s=next;}
    return false;}
// Live and ours: in the live list with our agent and our resource (no node of the game's pairs the two). A node whose agent was
// cleared (step 1) is not ours any more.
bool Stimuli::ours(const Rec& r) const {
    uint64_t agent=0,res=0;
#ifndef MUTANT_PERCEIVE_STIM_OWNS
    return inLive(r.mgr,r.stimAt)&&c_calls_.read(r.stimAt+SAgent,&agent,8)&&agent==r.agent&&c_calls_.read(r.stimAt+SRes,&res,8)&&res==r.resource;}
#else
    (void)agent;(void)res;return inLive(r.mgr,r.stimAt);}   // the mutant: any node at the address is taken for ours
#endif
// The thread-safe copies of a node (manager+ThreadSafeOff): the list the game's sensor reads. The create call puts the node there
// with the values it was given (no id: the classifier would see "no actor"), and step 1 keeps them in step, so every update writes
// them too: without that the sensor keeps the create-time place, visibility and id and the player channel stays empty. Matched by
// agent and resource, as step 1 matches them. Returns false when a write failed.
bool Stimuli::writeCopies(uint64_t mgr,uint64_t agent,uint64_t resource,const double* place,const float* velocity,float visibility,uint32_t id){
#ifndef MUTANT_PERCEIVE_STIM_UPDATE_COPIES
    uint64_t s=0;
    if(!agent||!c_calls_.read(mgr+ThreadSafeOff,&s,8))return true;   // no copies (or not readable): nothing to update
    bool ok=true;const uint8_t off=0;
    for(unsigned n=0;s&&n<ListCap;++n){
        uint64_t a=0,r=0,next=0;
        if(c_calls_.read(s+SAgent,&a,8)&&c_calls_.read(s+SRes,&r,8)&&a==agent&&r==resource)
            ok=c_calls_.write(s+SPlace0,place,24)&&c_calls_.write(s+SPlace1,place,24)&&c_calls_.write(s+SPlace2,place,24)
                &&c_calls_.write(s+SVel,velocity,16)&&c_calls_.store32(s+SMul,bits(visibility))&&c_calls_.store32(s+SId,id)
                &&c_calls_.write(s+SOff,&off,1)&&ok;
        if(!c_calls_.read(s+SNext,&next,8))break;
        s=next;}
    return ok;
#else
    (void)mgr;(void)agent;(void)resource;(void)place;(void)velocity;(void)visibility;(void)id;return true;   // the mutant: the sensor keeps the create-time values
#endif
}
// The first step: invisible. The multiplier 0 and the id "no actor" (the classifier rejects the node before it reads the agent),
// the off byte, and the agent cleared by a compare-exchange (only while it still holds ours). Its thread-safe copies (matched by
// agent and resource) get the multiplier and the id. Nothing is freed. Any thread: atomic stores only. Returns the faults.
unsigned Stimuli::step1(uint64_t mgr,uint64_t stim,uint64_t agent,uint64_t resource){
    unsigned faults=0;const uint8_t one=1;
    if(!c_calls_.store32(stim+SMul,0))++faults;
    if(!c_calls_.store32(stim+SId,NoActor))++faults;
    if(!c_calls_.write(stim+SOff,&one,1))++faults;
    if(agent)c_calls_.cas64(stim+SAgent,agent,0);   // false: it held something else (left alone)
    uint64_t s=0;
#ifndef MUTANT_PERCEIVE_STIM_COPIES
    if(agent&&c_calls_.read(mgr+ThreadSafeOff,&s,8))
#else
    if(false)
#endif
        for(unsigned n=0;s&&n<ListCap;++n){
            uint64_t a=0,r=0,next=0;
            if(c_calls_.read(s+SAgent,&a,8)&&c_calls_.read(s+SRes,&r,8)&&a==agent&&r==resource){
                if(!c_calls_.store32(s+SMul,0))++faults;
                if(!c_calls_.store32(s+SId,NoActor))++faults;}
            if(!c_calls_.read(s+SNext,&next,8))break;
            s=next;}
    return faults;}
bool Stimuli::quiet() const {
    for(int i=0;i<4000;++i){
#ifndef MUTANT_PERCEIVE_STIM_QUIET
        if(busy_.load(std::memory_order_seq_cst)==0)return true;
#else
        return true;   // the mutant: a remove while the destroy guard is still writing the node
#endif
        std::this_thread::yield();}
    return false;}
void Stimuli::unpublish(size_t i){
    pub_[i].stim.exchange(0,std::memory_order_seq_cst);
    pub_[i].entity.store(0);pub_[i].agent.store(0);pub_[i].player.store(0);}
uint64_t Stimuli::ownerOfAgent(uint64_t agent) const {
    if(!agent)return 0;
    for(const auto& p:pub_)if(p.stim.load(std::memory_order_acquire)&&p.agent.load()==agent)return p.player.load();
    return 0;}
bool Stimuli::anyPublished() const {for(const auto& p:pub_)if(p.stim.load(std::memory_order_acquire))return true;return false;}
void Stimuli::removing(uint64_t entity){
    if(!entity)return;
    for(auto& p:pub_){
        if(p.entity.load(std::memory_order_acquire)!=entity)continue;
        busy_.fetch_add(1,std::memory_order_seq_cst);
        const uint64_t stim=p.stim.load(std::memory_order_seq_cst);
        if(stim&&p.entity.load()==entity){step1(p.mgr.load(),stim,p.agent.load(),p.resource.load());++c_.guarded;}
        busy_.fetch_sub(1,std::memory_order_seq_cst);}}
std::string Stimuli::place(uint64_t player,uint64_t body,uint64_t porter,const Vec3& at,const std::array<float,4>& vel,float vis,uint64_t tick){
    if(!player||!pointerLike(body))return "no body";
    if(!std::isfinite(at[0])||!std::isfinite(at[1])||!std::isfinite(at[2]))return "place not finite";
    uint64_t mgr=0;
    if(!c_calls_.read(base_+ManagerGlobal,&mgr,8)||!pointerLike(mgr)){++c_.refused;return "no AI manager";}
    Rec* r=find(player);
    uint32_t id=NoActor;
    if(!c_calls_.localId||!c_calls_.localId(id)){++c_.refused;return "the local player's id does not read";}
    id&=NoActor;
    const double p3[3]={at[0],at[1],at[2]};
    if(r){
        if(r->parked)return "being released";
        if(r->mgr!=mgr){recs_.erase(player);return "the AI manager changed";}
        uint64_t agent=0;
        if(r->body!=body||!c_calls_.read(body+EntityAgent,&agent,8)||agent!=r->agent){release(player,tick);return "the body or its agent changed";}
        if(!c_calls_.lock(mgr,true)){++c_.faults;return "the pool lock";}
        std::string why;
        if(!ours(*r)){
            // The destroy guard (removing) already made it invisible: parked, removed two ticks later. Anything else: lost.
            uint64_t a=0;const bool live=inLive(mgr,r->stimAt);
            if(live&&c_calls_.read(r->stimAt+SAgent,&a,8)&&a==0){r->parked=true;r->parkedAt=tick;why="parked by the destroy guard";}
            else{for(size_t i=0;i<Slots;++i)if(pub_[i].stim.load()==r->stimAt)unpublish(i);recs_.erase(player);++c_.lost;why="no longer ours";}}
        else{
            const uint8_t off=0;
            bool ok=c_calls_.write(r->stimAt+SPlace0,p3,24)&&c_calls_.write(r->stimAt+SPlace1,p3,24)&&c_calls_.write(r->stimAt+SPlace2,p3,24)
                &&c_calls_.write(r->stimAt+SVel,vel.data(),16)&&c_calls_.store32(r->stimAt+SMul,bits(vis))&&c_calls_.store32(r->stimAt+SId,id)&&c_calls_.write(r->stimAt+SOff,&off,1);
            if(ok)ok=writeCopies(mgr,r->agent,r->resource,p3,vel.data(),vis,id);
            if(ok)++c_.updated;else{++c_.faults;why="a write failed";}}
        c_calls_.lock(mgr,false);
        return why;}
    if(recs_.size()>=Slots){++c_.refused;return "no free slot";}
    if(!c_calls_.resource){++c_.refused;return "no resource call";}
    const uint64_t resource=c_calls_.resource(porter);
    float life=0;
    if(!pointerLike(resource)||!c_calls_.read(resource+ResourceLife,&life,4)){++c_.refused;return "this game's porter has no stimulus resource";}
#ifndef MUTANT_PERCEIVE_STIM_LIFE
    // The game's own remove (0x254ce00) only takes a node whose resource lasts for ever (life -1); a node made with another would never go.
    if(life!=-1.0f){++c_.refused;return "the resource does not last for ever";}
#endif
    uint64_t agent=0;
    if(!c_calls_.read(body+EntityAgent,&agent,8)||!pointerLike(agent)){++c_.refused;return "the body has no agent";}
#ifndef MUTANT_PERCEIVE_STIM_AGENT
    if(!c_calls_.agentEntity||c_calls_.agentEntity(agent)!=body){++c_.refused;return "the agent does not name the body";}
#endif
    if(!c_calls_.lock(mgr,true)){++c_.faults;return "the pool lock";}
    const float v4[4]={vel[0],vel[1],vel[2],vel[3]};
    const uint64_t stim=c_calls_.create?c_calls_.create(mgr,resource,p3,v4,agent):0;
    std::string why;
    if(!stim||!inLive(mgr,stim)){++c_.refused;why=stim?"the new node is not in the live list":"the pool refused (full)";}
    else{
        uint64_t a=0,rs=0;
        if(!c_calls_.read(stim+SAgent,&a,8)||a!=agent||!c_calls_.read(stim+SRes,&rs,8)||rs!=resource){++c_.refused;why="the new node is not ours";}
        else{
            size_t slot=Slots;for(size_t i=0;i<Slots;++i)if(!pub_[i].stim.load()){slot=i;break;}
            // The multiplier and the place first, the id last: the node is only a player's once it has the id.
            if(slot==Slots||!c_calls_.store32(stim+SMul,bits(vis))||!c_calls_.write(stim+SPlace1,p3,24)||!c_calls_.write(stim+SPlace2,p3,24)||!c_calls_.store32(stim+SId,id)){
                ++c_.faults;why="a write failed";
                Rec tmp;tmp.mgr=mgr;tmp.stimAt=stim;tmp.agent=agent;tmp.resource=resource;
                step1(mgr,stim,agent,resource);tmp.parked=true;tmp.parkedAt=tick;tmp.player=player;recs_[player]=tmp;}
            else{
                Rec n;n.player=player;n.body=body;n.agent=agent;n.resource=resource;n.mgr=mgr;n.stimAt=stim;recs_[player]=n;
                Pub& p=pub_[slot];p.player.store(player);p.agent.store(agent);p.entity.store(body);p.resource.store(resource);p.mgr.store(mgr);
                p.stim.store(stim,std::memory_order_seq_cst);++c_.made;
                if(!writeCopies(mgr,agent,resource,p3,v4,vis,id))++c_.faults;}}}
    c_calls_.lock(mgr,false);
    return why;}
void Stimuli::release(uint64_t player,uint64_t tick,bool now){
    Rec* r=find(player);if(!r)return;
    if(!r->parked){
        for(size_t i=0;i<Slots;++i)if(pub_[i].stim.load()==r->stimAt)unpublish(i);
        if(c_calls_.lock(r->mgr,true)){
            if(ours(*r)||inLive(r->mgr,r->stimAt))c_.faults+=step1(r->mgr,r->stimAt,r->agent,r->resource);
            c_calls_.lock(r->mgr,false);}
        r->parked=true;r->parkedAt=tick;++c_.released;}
    if(now)tick=r->parkedAt+ParkTicks;
    if(now)this->tick(tick);}
void Stimuli::releaseAll(uint64_t tick,bool now){
    std::vector<uint64_t> ids;for(const auto& [id,r]:recs_)ids.push_back(id);
    for(uint64_t id:ids)release(id,tick,false);
    if(now)this->tick(tick+ParkTicks);}
void Stimuli::tick(uint64_t t){
    std::vector<uint64_t> done;
    for(auto& [id,r]:recs_){
        if(!r.parked||t<r.parkedAt+ParkTicks)continue;
        uint64_t mgrNow=0;
        if(!c_calls_.read(base_+ManagerGlobal,&mgrNow,8)||mgrNow!=r.mgr){done.push_back(id);continue;}   // another manager: the node went with the old one
        if(!c_calls_.lock(r.mgr,true)){++c_.faults;continue;}
        if(!inLive(r.mgr,r.stimAt)){c_calls_.lock(r.mgr,false);done.push_back(id);continue;}
        uint64_t agent=1,res=0;uint32_t nid=0;
        const bool parkedNode=c_calls_.read(r.stimAt+SAgent,&agent,8)&&agent==0&&c_calls_.read(r.stimAt+SRes,&res,8)&&res==r.resource&&c_calls_.read(r.stimAt+SId,&nid,4)&&nid==NoActor;
        bool finished=false;
#ifndef MUTANT_PERCEIVE_STIM_PARKCHECK
        if(!parkedNode){
            // Still ours and live (a step 1 that was skipped), or another's: step 1 again for ours, never remove what is not ours.
            if(ours(r)){c_.faults+=step1(r.mgr,r.stimAt,r.agent,r.resource);r.parkedAt=t;}
            else finished=true;}
        else
#endif
        if(quiet()){
            const uint8_t zero=0,one=1;
            // The game's remove skips a node whose off byte is set: step 1 set it, so it goes back to 0 for the call.
#ifndef MUTANT_PERCEIVE_STIM_OFF_RESET
            bool ok=c_calls_.write(r.stimAt+SOff,&zero,1)&&c_calls_.remove&&c_calls_.remove(r.mgr,r.stimAt);
#else
            bool ok=c_calls_.remove&&c_calls_.remove(r.mgr,r.stimAt);
#endif
            if(!ok)++c_.faults;
            if(ok&&!inLive(r.mgr,r.stimAt)){++c_.removed;finished=true;}
            else c_calls_.write(r.stimAt+SOff,&one,1);}
        c_calls_.lock(r.mgr,false);
        if(finished)done.push_back(id);}
    for(uint64_t id:done)recs_.erase(id);}
Calls bind(const discovery::Sampler& s,const Calls& game){
    static const codepins::Table pins={
        {"perception stimulus create",Create,std::vector<int16_t>(CreatePin,CreatePin+sizeof CreatePin)},
        {"perception stimulus remove",Remove,std::vector<int16_t>(RemovePin,RemovePin+sizeof RemovePin)},
        {"streaming reference object",RefGet,std::vector<int16_t>(RefGetPin,RefGetPin+sizeof RefGetPin)},
        {"World::RemoveEntityNow",RemoveEntityNow,std::vector<int16_t>(RemoveEntityPin,RemoveEntityPin+sizeof RemoveEntityPin)},
        {"DSAINoticeAndKnowledge::ProcessSensorResults",ProcessSensorResults,std::vector<int16_t>(SensorResultsPin,SensorResultsPin+sizeof SensorResultsPin)}};
    if(const auto why=codepins::check(s,pins);!why.empty())throw std::runtime_error("the perception calls differ from the pinned image: "+why);
    return game;}
Calls native(const discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the perception stimulus calls need Windows");
#else
    const discovery::Sampler sm=s;const uint64_t b=s.base;Calls c;
    auto writable=[](uint64_t at,size_t n){MEMORY_BASIC_INFORMATION info{};
        return at&&at<0x800000000000ULL&&n&&n<=0x800000000000ULL-at&&VirtualQuery(reinterpret_cast<void*>(at),&info,sizeof info)==sizeof info
            &&info.State==MEM_COMMIT&&info.Protect==PAGE_READWRITE&&n<=info.RegionSize&&at-reinterpret_cast<uint64_t>(info.BaseAddress)<=info.RegionSize-n;};
    auto executable=[sm](uint64_t at){for(const auto& sec:sm.sections)if(sec.executable&&at>=sec.address&&at-sec.address<sec.size)return true;return false;};
    c.read=[sm](uint64_t at,void* out,size_t n){return sm.readOnce(at,out,n);};
    c.write=[writable](uint64_t at,const void* from,size_t n){if(!writable(at,n))return false;std::memcpy(reinterpret_cast<void*>(at),from,n);return true;};
    c.store32=[writable](uint64_t at,uint32_t v){if(at&3||!writable(at,4))return false;InterlockedExchange(reinterpret_cast<volatile LONG*>(at),LONG(v));return true;};
    c.cas64=[writable](uint64_t at,uint64_t want,uint64_t to){if(at&7||!writable(at,8))return false;
        return InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(at),LONG64(to),LONG64(want))==LONG64(want);};
    c.create=[b](uint64_t mgr,uint64_t res,const double* place,const float* vel,uint64_t agent)->uint64_t{
        return reinterpret_cast<uint64_t(*)(uint64_t,uint64_t,const double*,const float*,uint64_t)>(b+Create)(mgr+PoolOff,res,place,vel,agent);};
    c.remove=[b](uint64_t mgr,uint64_t stim){reinterpret_cast<void(*)(uint64_t,uint64_t)>(b+Remove)(mgr+PoolOff,stim);return true;};
    c.lock=[](uint64_t mgr,bool enter){auto* cs=reinterpret_cast<CRITICAL_SECTION*>(mgr+PoolOff+PoolLockOff);if(enter)EnterCriticalSection(cs);else LeaveCriticalSection(cs);return true;};
    c.resource=[b,sm](uint64_t porter)->uint64_t{
        if(!pointerLike(porter))return 0;
        const uint64_t obj=reinterpret_cast<uint64_t(*)(uint64_t)>(b+RefGet)(porter+SamResourceRef);
        uint64_t res=0;return pointerLike(obj)&&sm.readOnce(obj+RefResource,&res,8)?res:0;};
    c.localId=[b,sm,executable](uint32_t& id){
        uint64_t reg=0,vt=0,fn=0;
        if(!sm.readOnce(b+RegistryGlobal,&reg,8)||!pointerLike(reg)||!sm.readOnce(reg,&vt,8)||!pointerLike(vt)||!sm.readOnce(vt+LocalIdSlot,&fn,8)||!executable(fn))return false;
        alignas(16) uint8_t buf[64]={};
        const uint32_t* p=reinterpret_cast<const uint32_t*(*)(uint64_t,void*)>(fn)(reg,buf);
        return p&&sm.readOnce(reinterpret_cast<uint64_t>(p),&id,4);};
    c.agentEntity=[sm,executable](uint64_t agent)->uint64_t{
        uint64_t vt=0,fn=0;
        if(!pointerLike(agent)||!sm.readOnce(agent,&vt,8)||!pointerLike(vt)||!sm.readOnce(vt+AgentVtEntityOf,&fn,8)||!executable(fn))return 0;
        return reinterpret_cast<uint64_t(*)(uint64_t)>(fn)(agent);};
    return c;   // not checked here: bind() is the one pin check, made once before the detours go in (a later check would read the detour)
#endif
}
}
