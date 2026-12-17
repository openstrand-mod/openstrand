#include "missionsteps.h"
#include "image.h"
#include "codepatch.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace mod::missionsteps {
namespace {
template<class T> bool rd(const discovery::Sampler& s,uint64_t at,T& out){return at&&s.read(at,&out,sizeof out);}
bool pointerLike(uint64_t p){return p>=0x10000&&p<0x0000800000000000ull;}
}
int64_t keyOf(const Node& n){
    if(n.mission<1||n.mission>MissionMost)return 0;
    return int64_t((n.mission<<32)|n.msg);
}
groupevents::Event toEvent(const Node& n){groupevents::Event e;e.kind="step";e.key=keyOf(n);e.value=1;return e;}
Heard fromEvent(const groupevents::Event& e){
    Heard h;
    if(e.kind!="step"||e.party<=0||e.value!=1||e.key<1)return h;
    h.node.mission=uint64_t(e.key)>>32;h.node.msg=uint32_t(uint64_t(e.key)&0xffffffffu);
    if(h.node.mission<1||h.node.mission>MissionMost)return h;
    h.party=e.party;h.name=e.name;h.ageMs=double(std::max<int64_t>(0,e.age))*1000.0;h.ok=true;
    return h;
}
void Stream::feed(const Node& n,double now){
    ++seen_;
    if(keyOf(n)==0)return;
#ifndef MUTANT_MISSIONSTEPS_SAID
    auto f=said_.find(n);
    if(f!=said_.end()&&now-f->second<SayAgainMs)return;
#endif
    if(std::find(pending_.begin(),pending_.end(),n)!=pending_.end())return;
    pending_.push_back(n);
#ifndef MUTANT_MISSIONSTEPS_PENDING
    if(pending_.size()>PendingMax){pending_.erase(pending_.begin());++dropped_;}
#endif
}
std::vector<Node> Stream::take(double now){
    std::vector<Node> out;
    window_.erase(std::remove_if(window_.begin(),window_.end(),[&](double t){return now-t>=SayWindowMs;}),window_.end());
    size_t n=0;
    for(;n<pending_.size();++n){
#ifndef MUTANT_MISSIONSTEPS_RATE
        if(window_.size()>=SaysPerWindow)break;
#endif
        out.push_back(pending_[n]);window_.push_back(now);said_[pending_[n]]=now;
    }
    pending_.erase(pending_.begin(),pending_.begin()+long(n));
#ifndef MUTANT_MISSIONSTEPS_SAID_BOUND
    if(said_.size()>SaidMax){
        for(auto it=said_.begin();it!=said_.end();){if(now-it->second>=SayAgainMs)it=said_.erase(it);else ++it;}
        if(said_.size()>SaidMax)said_.clear();
    }
#endif
    return out;
}
const codepins::Table& pins(){
    static const codepins::Table t={
        // The Xbox app's build: the same handler at 0x143975F10 (rcx the entry; its second value argument r8 is gone, null inside).
        {"mission handler run",Handler,{0x40,0x53,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x30,0x48,0x8b,0x41,0x10,0x48,0x8b,0xd9,0x48,0x89,0x54,0x24,0x20,0x4c,0x89,0x44,0x24,0x28,0x48,0x85,0xc0,0x75,0x26,0xe8},
            {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x40,0x48,0x83,0x79,0x10,0x00,0x48,0x8b,0xd9,0x48,0x89,0x54,0x24,0x20,0x48,0xc7,0x44,0x24,0x30,0x00,0x00,0x00,0x00,0x75,0x0a,0xe8,-1,-1,-1,-1}}}},
    };
    return t;
}
std::string verify(const discovery::Sampler& s){
    static codepins::Once once;
    return once.verify(s,pins());
}
uint64_t Reader::missionIn(uint64_t svc,uint64_t entry) const{
    uint64_t map=0;int32_t bound=0;
    if(!svc||!rd(*s_,svc+SvcMap,map)||!pointerLike(map)||!rd(*s_,svc+SvcBound,bound)||bound<=0||bound>16384)return 0;
    constexpr int Chunk=128;
    std::vector<uint8_t> buf(size_t(Chunk)*MapEntrySize);
    for(int base=0;base<bound;base+=Chunk){
        const int n=std::min(Chunk,bound-base);
        if(!s_->readOnce(map+uint64_t(base)*MapEntrySize,buf.data(),size_t(n)*MapEntrySize))return 0;
        for(int i=0;i<n;++i){
            const uint8_t* e=buf.data()+size_t(i)*MapEntrySize;
            uint32_t used=0;uint64_t id=0,graph=0;
            std::memcpy(&used,e,4);std::memcpy(&id,e+8,8);std::memcpy(&graph,e+EntryGraph,8);
            if(!used||!graph)continue;
            uint8_t g[16];
            if(!s_->read(graph+GraphCount,g,sizeof g))continue;
            int32_t cnt=0;uint64_t arr=0;std::memcpy(&cnt,g,4);std::memcpy(&arr,g+8,8);
            if(cnt<=0||cnt>4096||!arr||entry<arr)continue;
            const uint64_t off=entry-arr;
#ifndef MUTANT_MISSIONSTEPS_ENTRY
            if(off<uint64_t(cnt)*EntrySize&&off%EntrySize==0)return id;
#else
            if(off<uint64_t(cnt)*EntrySize)return id;
#endif
        }
    }
    return 0;
}
Resolved Reader::resolve(uint64_t entry){
    Resolved r;
    auto c=cache_.find(entry);
    if(c!=cache_.end()){r.ok=true;r.node=c->second;return r;}
    uint64_t res=0;uint32_t hash=0xffffffffu;
    if(!rd(*s_,entry,res)||!pointerLike(res)||!rd(*s_,res+HandlerHash,hash))return r;
    uint64_t m1=0,m2=0,a=0,b=0;
    rd(*s_,s_->base+MsGlobal,m1);rd(*s_,s_->base+MsGlobal2,m2);
    if(pointerLike(m1))rd(*s_,m1+MsService,a);
    if(pointerLike(m2))rd(*s_,m2+MsService,b);
    if(b==a)b=0;
    if(!a&&!b)return r;                                     // the mission system is not up: nothing to say, nothing remembered
    uint64_t id=missionIn(a,entry);
    if(!id)id=missionIn(b,entry);
    r.ok=true;r.node.mission=id;r.node.msg=hash;
    if(!id)++unresolved_;
    if(cache_.size()>4096)cache_.clear();
    cache_[entry]=r.node;
    return r;
}
// ---- the ring
namespace {
constexpr size_t RingSize=512;
std::atomic<uint64_t> ring[RingSize];
std::atomic<uint64_t> head{0};uint64_t tail=0;std::atomic<uint64_t> lostCount{0};
std::atomic<bool> hooked{false};
}
void push(uint64_t entry){
    const uint64_t at=head.fetch_add(1,std::memory_order_acq_rel);
    ring[at%RingSize].store(entry,std::memory_order_release);
}
std::vector<uint64_t> drain(){
    std::vector<uint64_t> out;const uint64_t h=head.load(std::memory_order_acquire);
    if(h-tail>RingSize){lostCount+=h-tail-RingSize;tail=h-RingSize;}
    for(;tail<h;++tail){const uint64_t v=ring[tail%RingSize].exchange(0,std::memory_order_acq_rel);if(v)out.push_back(v);}
    return out;
}
uint64_t lost(){return lostCount.load();}
bool installed(){return hooked.load();}
#ifdef _WIN32
namespace {
mod::ImageBase image={};uint8_t* trampoline=nullptr;uint8_t* stub=nullptr;
codepatch::Group entries("missionsteps");
using Run=uint64_t(*)(uint64_t,uint64_t,uint64_t);
// Watch-only: the entry goes into the ring and the handler runs unchanged.
uint64_t run(uint64_t entry,uint64_t args,uint64_t ret){push(entry);return reinterpret_cast<Run>(trampoline)(entry,args,ret);}
}
void install(discovery::Sampler& s){
    if(installed())return;
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    image=s.base;const uint64_t at=image+Handler;
    if(!trampoline)trampoline=codepatch::arena().take(32);
    if(!stub)stub=codepatch::arena().take(32);
    if(!trampoline||!stub)throw std::runtime_error("mission step hook allocation failed");
    // The six bytes the jump covers are whole instructions (push rbx; sub rsp,0x40, or 0x50 in the Xbox app's build) with no
    // rip-relative operand.
    const bool xbox=s.base.map()&&s.base.map()->name&&std::strcmp(s.base.map()->name,"xbox")==0;
    static const uint8_t steamFirst[6]={0x40,0x53,0x48,0x83,0xec,0x40},xboxFirst[6]={0x40,0x53,0x48,0x83,0xec,0x50};
    const uint8_t* first=xbox?xboxFirst:steamFirst;
    std::memcpy(trampoline,first,6);
    const auto back=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(trampoline)+6,at+6);
    std::memcpy(trampoline+6,back.data(),back.size());codepatch::process().flush(trampoline,6+back.size());
    const auto to=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(stub),reinterpret_cast<uint64_t>(&run));
    std::memcpy(stub,to.data(),to.size());codepatch::process().flush(stub,to.size());
    std::string why;
    if(!entries.apply({codepatch::code("mission handler entry",at,codepatch::jump(codepatch::Jump::Rel5,at,reinterpret_cast<uint64_t>(stub),6),std::vector<uint8_t>(first,first+6))},why))
        throw std::runtime_error(why);
    hooked=true;
}
void uninstall(){if(!hooked.exchange(false))return;entries.restore();}
#else
void install(discovery::Sampler&){throw std::runtime_error("the mission step hook requires the game");}
void uninstall(){hooked=false;}
#endif
}
