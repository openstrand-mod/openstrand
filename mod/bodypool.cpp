#include "bodypool.h"
#include "codepins.h"
#include <algorithm>
#include <array>
#include <cstring>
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
const codepins::Table& destroyPin(){
    static const codepins::Table t={{"body destroy",BodyDestroy,{0x40,0x55,0x56,0x57,0x41,0x57,0x48,0x83,0xec,0x28,0x48,0x63,0x41,0x50,0x45,0x33},
#ifndef MUTANT_BODYPOOL_PIN_STEAM_BYTES
        {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x63,0x41,0x50,0x4c,0x8d,0x51,0x50,0x48,0x8b,0xda}}}
#endif
        }};
    return t;
}
bool pinned(const discovery::Sampler& s,uint64_t unit){
    uint64_t vt=0,slot=0;
    return codepins::compare(s,destroyPin()[0]).empty()&&rd(s,unit,vt)&&vt&&rd(s,vt+UnitDestroySlot,slot)&&slot==s.base+BodyDestroy;
}
Find nativeFind(discovery::Sampler& s){
#ifdef _WIN32
    static const std::array<uint8_t,16> want{{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}};
    if(!codepins::differs(s,"actor by id",ActorById,want.data(),want.size()).empty())return {};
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
namespace {
// The rows of one of the set's tables (row pointer +0, capacity +0xc), read at once; false when unreadable.
bool rows(const discovery::Sampler& s,uint64_t table,uint32_t size,std::vector<uint8_t>& out,std::string& why){
    uint64_t data=0;uint32_t capacity=0;
    if(!rd(s,table,data)||!rd(s,table+TableCapacity,capacity)){why="the table at "+hex(table)+" is unreadable";return false;}
    if(!data||!capacity){out.clear();return true;}
    if(capacity>MaxRows){why="the table at "+hex(table)+" claims "+std::to_string(capacity)+" rows";return false;}
    out.resize(size_t(capacity)*size);
    if(!s.read(data,out.data(),out.size())){why="the rows of the table at "+hex(table)+" are unreadable";return false;}
    return true;
}
bool hasRow(const std::vector<uint8_t>& rows,uint32_t size,const void* key,size_t keySize){
    for(size_t at=0;at+size<=rows.size();at+=size){uint32_t hash=0;std::memcpy(&hash,rows.data()+at,4);
        if(hash&&std::memcmp(rows.data()+at+8,key,keySize)==0)return true;}
    return false;
}
}
std::string releasable(const discovery::Sampler& s,uint64_t actor){
    uint32_t id=0,serial=0;uint64_t locator=0,set=0;std::string why;
    if(!actor||!rd(s,actor+ActorId,id)||!rd(s,actor+ActorSerial,serial)||!rd(s,actor+ActorLocator,locator))return "the actor is unreadable";
    if(!rd(s,s.base+LocatorSetSlot,set)||!set)return "the game's locator set *(image+0x7bf29b8) is missing";
    std::vector<uint8_t> t;
    if(!rows(s,set+SetActors,ActorRowSize,t,why))return why;
    const uint64_t key=actorKey(id,serial);
    size_t row=t.size();
    for(size_t at=0;at+ActorRowSize<=t.size();at+=ActorRowSize){uint32_t hash=0;uint64_t k=0;std::memcpy(&hash,t.data()+at,4);std::memcpy(&k,t.data()+at+8,8);
        if(hash&&k==key){row=at;break;}}
    if(row==t.size())return "";   // not in the set: the release erases nothing there
    uint32_t kind=0;std::memcpy(&kind,t.data()+row+0x10,4);
    if(kind!=SetKindLocated)return "";   // another kind: its own handler, no unchecked erase (0x2b97567)
#ifndef MUTANT_BODYPOOL_SERIAL_ROW
    if(!rows(s,set+SetSerials,ActorRowSize,t,why))return why;
    if(!hasRow(t,ActorRowSize,&serial,4))return "the actor's serial "+hex(serial)+" is not in the game's locator set: its release would erase past the table's end (0x2b9759f)";
#endif
    if(!locator)return "";   // no locator: no UUID erased (0x2b975ec)
    std::array<uint8_t,16> object{},original{};
    if(!s.read(locator+LocatorUuid,object.data(),16)||!s.read(locator+LocatorOriginalUuid,original.data(),16))return "the actor's locator "+hex(locator)+" is unreadable";
#ifndef MUTANT_BODYPOOL_UUID_ROW
    if(!rows(s,set+SetUuids,UuidRowSize,t,why))return why;
    if(!hasRow(t,UuidRowSize,object.data(),16))return "his locator "+hex(locator)+"'s ObjectUUID is not in the game's locator set: his release would erase past the set's end (live mx4, 0x2b97600)";
    if(original!=object&&!hasRow(t,UuidRowSize,original.data(),16))return "his locator "+hex(locator)+"'s OriginalUUID is not in the game's locator set: his release would erase past the set's end";
#endif
    return "";
}
namespace {
uint32_t mixSerial(uint32_t actorId,uint32_t salt,uint32_t counter){
    uint32_t h=(actorId*0x9e3779b1u)^(salt*0x85ebca6bu)^(counter*0xc2b2ae35u);
    h^=h>>16;h*=0x85ebca6bu;h^=h>>13;h*=0xc2b2ae35u;h^=h>>16;
    return h;
}
}
std::string serialAvailable(const discovery::Sampler& s,uint32_t actorId,uint32_t serial){
#ifndef MUTANT_BODYPOOL_SERIAL_ZERO
    if(!serial)return "actor serial 0 is reserved";
#endif
    uint64_t set=0;std::string why;
    if(!rd(s,s.base+LocatorSetSlot,set)||!set)return "the game's locator set *(image+0x7bf29b8) is missing";
    std::vector<uint8_t> serials,actors;
    if(!rows(s,set+SetSerials,ActorRowSize,serials,why))return why;
    if(!rows(s,set+SetActors,ActorRowSize,actors,why))return why;
#ifndef MUTANT_BODYPOOL_SERIAL_UNCHECKED
    if(hasRow(serials,ActorRowSize,&serial,4))return "serial "+hex(serial)+" is already in the game's locator set (S+0x38)";
#endif
#ifndef MUTANT_BODYPOOL_SERIAL_KEY
    const uint64_t key=actorKey(actorId,serial);
    if(hasRow(actors,ActorRowSize,&key,8))return "actor key "+hex(key)+" is already in the game's locator set (S+0x68)";
#else
    (void)actorId;
#endif
    return "";
}
Serial allocateSerial(const discovery::Sampler& s,uint32_t actorId,uint32_t salt,uint32_t& counter,uint32_t maxAttempts){
    Serial out;uint64_t set=0;
    if(!maxAttempts){out.why="no serial allocation attempts allowed";return out;}
    if(!rd(s,s.base+LocatorSetSlot,set)||!set){out.why="the game's locator set *(image+0x7bf29b8) is missing";return out;}
    std::vector<uint8_t> serials,actors;
    if(!rows(s,set+SetSerials,ActorRowSize,serials,out.why))return out;
    if(!rows(s,set+SetActors,ActorRowSize,actors,out.why))return out;
#ifdef MUTANT_BODYPOOL_SERIAL_FIXED
    (void)actorId;(void)counter;(void)serials;(void)actors;
    out.value=salt?salt:1u;return out;
#else
    for(uint32_t attempt=0;attempt<maxAttempts;++attempt){
        ++counter;
        const uint32_t candidate=mixSerial(actorId,salt,counter);
        if(!candidate)continue;
#ifndef MUTANT_BODYPOOL_SERIAL_UNCHECKED
        if(hasRow(serials,ActorRowSize,&candidate,4))continue;
#endif
#ifndef MUTANT_BODYPOOL_SERIAL_KEY
        const uint64_t key=actorKey(actorId,candidate);
        if(hasRow(actors,ActorRowSize,&key,8))continue;
#endif
        out.value=candidate;return out;
    }
    out.why="no unused actor serial found in the game's locator set (S+0x38 / S+0x68) after "+std::to_string(maxAttempts)+" attempts";
    return out;
#endif
}
}
