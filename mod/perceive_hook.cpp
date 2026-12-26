#include "perceive_hook.h"
#include "image.h"
#include "codepatch.h"
#include "codepins.h"
#include "wrapguard.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <chrono>
#include <cstring>
#include <set>
#include <stdexcept>
namespace mod::perceive {
Sensor::Sensor(const stim::Stimuli& s,const stim::Calls& c):stim_(s),calls_(c){}
void Sensor::publish(uint64_t self,bool selfAble,const std::vector<View>& v){
    std::lock_guard<std::mutex> l(m_);self_=self;selfAble_=selfAble;views_=v;}
void Sensor::clear(){std::lock_guard<std::mutex> l(m_);picker_.clear();views_.clear();channelAt_.clear();calm_.clear();own_.clear();anyCalm_=false;}
void Sensor::leaveAlone(const std::set<uint64_t>& calm,const std::unordered_set<uint64_t>& own){
    if(calm.empty()&&!anyCalm_.load(std::memory_order_relaxed))return;
    std::lock_guard<std::mutex> l(m_);calm_=calm;own_=own;anyCalm_.store(!calm.empty(),std::memory_order_release);}
Sensor::Did Sensor::process(uint64_t n,uint64_t now){
    if(!stim_.anyPublished()&&!leaves())return Did::Nothing;   // the usual case: no body of ours is perceived and nobody is left alone, the game's bucket stays as it is
    std::unique_lock<std::mutex> l(m_,std::try_to_lock);
    if(!l.owns_lock())return Did::Skipped;
    ++c_.calls;
    if(!self_)return Did::Nothing;
    int32_t nb=0;uint64_t arr=0;
    if(!calls_.read(n+NoticeStoreChannels,&nb,4)||!calls_.read(n+NoticeStoreChannelList,&arr,8)){++c_.faults;return Did::Fault;}
    if(nb<=0||nb>ChannelsMax||!arr){++c_.noChannels;return Did::Nothing;}
    uint64_t bucket=0;
    // An enemy's channels keep their places: the one found last is looked at first, the whole list only when it is another now.
    auto known=channelAt_.find(n);
    if(known!=channelAt_.end()&&known->second<nb){
        uint64_t bp=0;uint32_t type=0;
        if(calls_.read(arr+8ull*uint64_t(known->second),&bp,8)&&bp&&calls_.read(bp+ChannelType,&type,4)
#ifndef MUTANT_PERCEIVE_CHANNEL_UNCHECKED
           &&type==BucketType
#endif
           )bucket=bp;}
    for(int32_t b=0;!bucket&&b<nb;++b){
        uint64_t bp=0;uint32_t type=0;
        if(!calls_.read(arr+8ull*uint64_t(b),&bp,8)||!bp||!calls_.read(bp+ChannelType,&type,4))continue;
        if(type<64)c_.typesSeen|=1ull<<type;
        if(type==BucketType){bucket=bp;if(channelAt_.size()>=ChannelsKept)channelAt_.clear();channelAt_[n]=b;}}
    if(!bucket){++c_.noPlayerChannel;return Did::Nothing;}
    int32_t count=0;uint64_t recs=0;
    if(!calls_.read(bucket+ChannelCount,&count,4)||!calls_.read(bucket+ChannelRecords,&recs,8)){++c_.faults;return Did::Fault;}
    if(count<=0||!recs){++c_.emptyPlayerChannel;return Did::Nothing;}
    const size_t cnt=size_t(std::min(count,BucketMax));
    std::vector<uint64_t> owners(cnt,self_);std::vector<float> metres(cnt,0.f);std::vector<uint64_t> ids(cnt,0);
    for(size_t i=0;i<cnt;++i){
        const uint64_t rec=recs+RecordSize*i;uint64_t s=0,agent=0;float d=0;
        if(calls_.read(rec+RecordMetres,&d,4)&&std::isfinite(d))metres[i]=d;
        if(!calls_.read(rec+RecordStim,&s,8)||!s||!calls_.read(s+stim::SAgent,&agent,8)){++c_.unknownRecords;continue;}   // not readable: the game's own record, taken as this game's porter's
        uint32_t id=0;calls_.read(s+stim::SId,&id,4);ids[i]=id;
        if(const uint64_t o=stim_.ownerOfAgent(agent))owners[i]=o;}
#ifndef MUTANT_PERCEIVE_SENSOR_DUMP
    c_.lastCount=uint32_t(cnt);c_.lastSelf=uint32_t(self_);
    for(size_t i=0;i<cnt&&i<4;++i){c_.lastOwners[i]=owners[i];c_.lastMetres[i]=metres[i];c_.lastStimIds[i]=ids[i];}
#endif
    // Whom an enemy of the world leaves alone is not in its bucket: with nobody else in it there is nothing to notice, or another one of them comes first.
#ifndef MUTANT_PERCEIVE_CALM_OWN
    const bool world=!own_.count(n);
#else
    const bool world=true;
#endif
    const auto left=[&](uint64_t id){return world&&calm_.count(id)!=0;};
    if(std::all_of(owners.begin(),owners.end(),left)){const int32_t zero=0;
        if(!calls_.write(bucket+ChannelCount,&zero,4)){++c_.faults;return Did::Fault;}
        ++c_.leftAlone;return Did::Cleared;}
    std::vector<Cand> cands;std::set<uint64_t> blocked;if(left(self_))blocked.insert(self_);
    auto cand=[&](uint64_t id,bool able,bool self,double threat=0,uint64_t hitAt=0){
        Cand c;c.player=id;c.able=able;c.self=self;c.metres=1e9;c.threat=threat;c.hitAt=hitAt;
        for(size_t i=0;i<cnt;++i)if(owners[i]==id){c.seen=true;c.metres=std::min<double>(c.metres,metres[i]);}
        cands.push_back(c);};
    cand(self_,selfAble_&&!left(self_),true);
    for(const auto& v:views_){if(v.id==self_)continue;if(v.blocked||left(v.id)){blocked.insert(v.id);continue;}cand(v.id,v.able,false,v.threat,v.hitAt);}
    // A record of a player this game was not told about (a node that outlived his view) is blocked too.
    for(size_t i=0;i<cnt;++i)if(owners[i]!=self_){bool known=false;for(const auto& v:views_)known|=v.id==owners[i];if(!known)blocked.insert(owners[i]);}
    const Choice ch=picker_.pick(n,cands,now);
    ++c_.picks;if(ch.changed)++c_.changes;
    bool inBucket=false;for(size_t i=0;i<cnt;++i)inBucket|=owners[i]==ch.player;
    const Plan p=planBucket(owners,left(self_)?0:self_,ch.player,blocked,ch.player!=0&&!inBucket);
    if(now>lastPrune_+10000){picker_.prune(now,30000);lastPrune_=now;}
    if(p.act==Plan::Front&&p.index>0&&p.index<cnt){
        uint8_t a[RecordSize],b[RecordSize];
        const uint64_t ra=recs,rb=recs+RecordSize*p.index;
        if(!calls_.read(ra,a,sizeof a)||!calls_.read(rb,b,sizeof b)||!calls_.write(ra,b,sizeof b)||!calls_.write(rb,a,sizeof a)){++c_.faults;return Did::Fault;}
        ++c_.swapped;return Did::Swapped;}
    if(p.act==Plan::Clear){
        const int32_t zero=0;
        if(!calls_.write(bucket+ChannelCount,&zero,4)){++c_.faults;return Did::Fault;}
        ++c_.cleared;return Did::Cleared;}
    return Did::Nothing;}
namespace hook {
namespace {
std::atomic<bool> hooked{false};
std::atomic<uint64_t> guardCount{0},guardNs{0},sensorCalls{0},sensorNs{0},sensorMaxNs{0};
}
uint64_t guardCalls(){return guardCount.load();}
Cost cost(){return {guardCount.load(),guardNs.load(),sensorCalls.load(),sensorNs.load(),sensorMaxNs.load()};}
bool installed(){return hooked.load();}
#ifdef _WIN32
namespace {
stim::Stimuli* stimuli=nullptr;Sensor* sensor=nullptr;
uint8_t* removeTrampoline=nullptr;uint8_t* sensorTrampoline=nullptr;
codepatch::Group group("perceive");
constexpr size_t RemoveBytes=12,SensorBytes=17;   // whole instructions, no rip-relative byte in either
uint8_t* trampoline(uint8_t*& piece,uint64_t at,const uint8_t* bytes,size_t n){
    if(!piece)piece=codepatch::arena().take(48);
    if(!piece)throw std::runtime_error("perception trampoline allocation failed");
    std::memcpy(piece,bytes,n);const auto back=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(piece)+n,at+n);
    std::memcpy(piece+n,back.data(),back.size());codepatch::process().flush(piece,n+back.size());return piece;}
codepatch::Item patch(const char* what,uint64_t at,uint64_t to,size_t n){return codepatch::code(what,at,codepatch::jump(codepatch::Jump::Rax12,at,to,n));}
uint64_t nowMs(){return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
// World::RemoveEntityNow(world, entity, flag): the game marks the entity and queues it to be freed. A stimulus whose agent is that
// entity's must be invisible before that.
uint64_t removeEntity(uint64_t world,uint64_t entity,uint64_t a3,uint64_t a4){
    const wrapguard::Scope inside;
    if(stimuli&&entity){const auto t0=std::chrono::steady_clock::now();stimuli->removing(entity);++guardCount;
        guardNs+=uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-t0).count());}
    return reinterpret_cast<uint64_t(*)(uint64_t,uint64_t,uint64_t,uint64_t)>(removeTrampoline)(world,entity,a3,a4);}
// DSAINoticeAndKnowledge::ProcessSensorResults(N, time): the bucket is arranged first, then the game's own code runs on it.
uint64_t sensorResults(uint64_t n,uint64_t a2,uint64_t a3,uint64_t a4){
    const wrapguard::Scope inside;
    if(sensor&&n){const auto t0=std::chrono::steady_clock::now();sensor->process(n,nowMs());
        const uint64_t ns=uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-t0).count());
        ++sensorCalls;sensorNs+=ns;uint64_t m=sensorMaxNs.load();while(ns>m&&!sensorMaxNs.compare_exchange_weak(m,ns)){}}
    return reinterpret_cast<uint64_t(*)(uint64_t,uint64_t,uint64_t,uint64_t)>(sensorTrampoline)(n,a2,a3,a4);}
}
void install(discovery::Sampler& s,stim::Stimuli& st,Sensor* se){
    if(installed())return;
    static const codepins::Table pins={stim::pinTable()[3],stim::pinTable()[4]};   // with the Xbox build's own bytes
    static codepins::Once checked;checked.require(s,pins,"perception detours");
    const mod::ImageBase image=s.base;
    stimuli=&st;sensor=se;
    uint8_t rb[RemoveBytes],sb[SensorBytes];
    if(!s.read(image+stim::RemoveEntityNow,rb,sizeof rb)||!s.read(image+stim::ProcessSensorResults,sb,sizeof sb))throw std::runtime_error("perception detour sites are not readable");
    std::vector<codepatch::Item> items;
    trampoline(removeTrampoline,image+stim::RemoveEntityNow,rb,sizeof rb);
    items.push_back(patch("RemoveEntityNow entry",image+stim::RemoveEntityNow,reinterpret_cast<uint64_t>(&removeEntity),RemoveBytes));
    if(se){trampoline(sensorTrampoline,image+stim::ProcessSensorResults,sb,sizeof sb);
        items.push_back(patch("ProcessSensorResults entry",image+stim::ProcessSensorResults,reinterpret_cast<uint64_t>(&sensorResults),SensorBytes));}
    std::string why;
    if(!group.apply(items,why)){stimuli=nullptr;sensor=nullptr;throw std::runtime_error(why);}
    hooked=true;
}
void uninstall(){
    if(!hooked.exchange(false))return;
    group.restore();sensor=nullptr;stimuli=nullptr;
}
#else
void install(discovery::Sampler&,stim::Stimuli&,Sensor*){throw std::runtime_error("the perception detours need the game");}
void uninstall(){hooked=false;}
#endif
}
}
