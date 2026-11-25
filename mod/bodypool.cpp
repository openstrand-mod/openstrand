#include "bodypool.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <stdexcept>
namespace mod::bodypool {
namespace {
template<class T> bool rd(const discovery::Sampler& s,uint64_t at,T& v){return s.read(at,&v,sizeof v);}
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
// The pending list: the handles of bodies the unit has not given back yet.
bool pendingHandles(const discovery::Sampler& s,uint64_t unit,std::vector<uint64_t>& out){
    int32_t n=0;uint64_t data=0;
    if(!rd(s,unit+UnitPendingCount,n)||n<0||uint32_t(n)>MaxBodies)return false;
    if(!n)return true;
    if(!rd(s,unit+UnitPending,data)||!data)return false;
    for(int32_t i=0;i<n;++i){uint64_t h=0;if(!rd(s,data+EntryStride*uint64_t(i),h))return false;if(h)out.push_back(h);}
    return true;
}
}
const char* name(Kind k){static const char* const n[]={"linked","free","pending","stale"};return n[size_t(k)];}
size_t Pool::count(Kind k)const{return size_t(std::count_if(bodies.begin(),bodies.end(),[k](const Body& b){return b.kind==k;}));}
Pool read(const discovery::Sampler& s,uint64_t unit,const Find& find){
    Pool p;int32_t n=0;uint64_t data=0;std::vector<uint64_t> pending;
    if(!unit||!rd(s,unit+UnitBodyCount,n)||n<0||uint32_t(n)>MaxBodies){p.why="the unit's body pool is unreadable";return p;}
    if(n&&(!rd(s,unit+UnitBodies,data)||!data)){p.why="the unit's body pool has no storage";return p;}
    if(!pendingHandles(s,unit,pending)){p.why="the unit's pending bodies are unreadable";return p;}
    for(int32_t i=0;i<n;++i){
        Body b;if(!rd(s,data+EntryStride*uint64_t(i),b.handle)){p.why="a body entry is unreadable";return p;}
        if(!b.handle)continue;   // a weak handle whose body is gone already
        b.entity=b.handle-HandleOffset;
        if(!rd(s,b.entity+BodyActorId,b.actor)){p.why="body "+hex(b.entity)+" is unreadable";return p;}
        const bool waiting=std::find(pending.begin(),pending.end(),b.handle)!=pending.end();
#ifndef MUTANT_BODYPOOL_PENDING
        if(waiting){b.kind=Kind::Pending;p.bodies.push_back(b);continue;}
#endif
        if((b.actor&NoActor)==NoActor){b.kind=Kind::Free;p.bodies.push_back(b);continue;}
        // Linked only to the live actor of this unit that holds this very body; an id handed out again names another.
        const uint64_t actor=find?find(b.actor&NoActor):0;uint64_t held=0,owner=0;uint8_t live=0;
        const bool linked=actor&&rd(s,actor+ActorBody,held)&&held==b.handle&&rd(s,actor+ActorUnit,owner)&&owner==unit&&rd(s,actor+ActorLive,live)&&live;
#ifndef MUTANT_BODYPOOL_STALE
        b.kind=linked?Kind::Linked:Kind::Stale;
#else
        (void)linked;b.kind=Kind::Linked;
#endif
        p.bodies.push_back(b);}
    p.read=true;return p;
}
std::string text(const Pool& p){
    if(!p.read)return p.why;
    return std::to_string(p.bodies.size())+" bodies: "+std::to_string(p.count(Kind::Linked))+" linked, "+std::to_string(p.count(Kind::Free))+" free, "
        +std::to_string(p.count(Kind::Pending))+" pending, "+std::to_string(p.count(Kind::Stale))+" stale";
}
Clear clear(const discovery::Sampler& s,uint64_t unit,const Find& find,const Destroy& destroy,const Log& log,const std::string& tag){
    Clear c;auto p=read(s,unit,find);
    if(!p.read){c.why=p.why;return c;}
    for(const auto& b:p.bodies){
        if(b.kind!=Kind::Free)continue;
#ifndef MUTANT_BODYPOOL_KEEP_FREE
        if(!destroy){c.why="a free body "+hex(b.entity)+" is in the unit's pool and no destroy is available";return c;}
        bool ok=false;
        try{ok=destroy(unit,b.entity);}catch(const std::exception& e){c.why=std::string("destroying body ")+hex(b.entity)+" threw: "+e.what();return c;}
        // Verified: the pool no longer names it.
        const auto after=read(s,unit,find);
#ifndef MUTANT_BODYPOOL_VERIFY
        const bool gone=after.read&&std::none_of(after.bodies.begin(),after.bodies.end(),[&](const Body& x){return x.handle==b.handle;});
#else
        const bool gone=true;(void)after;
#endif
        if(!ok||!gone){c.why="body "+hex(b.entity)+" was not taken out of the unit's pool";return c;}
        ++c.destroyed;
        if(log)log(tag+": a body another actor of unit "+hex(unit)+" had ("+hex(b.entity)+") destroyed, so the next one gets a fresh body\n");
#endif
    }
    p=read(s,unit,find);
    if(!p.read){c.why=p.why;return c;}
    c.waiting=p.count(Kind::Pending)+p.count(Kind::Stale);
#ifndef MUTANT_BODYPOOL_KEEP_FREE
    if(p.count(Kind::Free)){c.why="a free body stays in the unit's pool ("+text(p)+")";return c;}
#endif
#ifndef MUTANT_BODYPOOL_COMING
    if(c.waiting){c.room=Room::Coming;c.why="coming: a body a released actor had is not given back to the unit yet ("+text(p)+")";return c;}
#endif
    c.room=Room::Ready;return c;
}
bool pinned(const discovery::Sampler& s,uint64_t unit){
    static const std::array<uint8_t,16> want{{0x40,0x55,0x56,0x57,0x41,0x57,0x48,0x83,0xec,0x28,0x48,0x63,0x41,0x50,0x45,0x33}};
    std::array<uint8_t,16> got{};uint64_t vt=0,slot=0;
    return s.read(s.base+BodyDestroy,got.data(),16)&&got==want&&rd(s,unit,vt)&&vt&&rd(s,vt+UnitDestroySlot,slot)&&slot==s.base+BodyDestroy;
}
Find nativeFind(discovery::Sampler& s){
#ifdef _WIN32
    static const std::array<uint8_t,16> want{{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}};
    std::array<uint8_t,16> got{};if(!s.read(s.base+ActorById,got.data(),16)||got!=want)return {};
    return [&s](uint32_t id)->uint64_t{uint64_t m=0;if(!rd(s,s.base+ActorManagerSlot,m)||!m)return 0;
        return reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(s.base+ActorById)(m,id);};
#else
    (void)s;return {};
#endif
}
Destroy native(discovery::Sampler& s){
#ifdef _WIN32
    return [&s](uint64_t unit,uint64_t body){
        if(!pinned(s,unit))throw std::runtime_error("the unit's body destroy (vt[+0xd8] 0x22f8360) differs from the pinned image");
        reinterpret_cast<void(*)(uint64_t,uint64_t)>(s.base+BodyDestroy)(unit,body);return true;};
#else
    (void)s;return {};
#endif
}
}
