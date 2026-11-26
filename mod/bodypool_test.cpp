// A unit's pool of bodies (bodypool.h) against fake memory: which bodies are destroyed, which are waited for.
#include "bodypool.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <utility>
using namespace mod::bodypool;
namespace {
int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"bodypool line %d: %s\n",__LINE__,#x);++failures;}}while(0)
constexpr uint64_t B=0x140000000,M=0x20000000,U=M+0x1000,Pool0=M+0x2000,Pending0=M+0x3000,E1=M+0x10000,E2=M+0x11000,E3=M+0x12000,A1=M+0x20000,A2=M+0x21000,UVt=B+0x3e2b878;
struct Fake {
    std::map<uint64_t,uint8_t> mem;std::vector<std::pair<uint64_t,uint64_t>> destroyed;bool destroyWorks=true;std::string rows;
    std::map<uint32_t,uint64_t> actors;
    template<class T> void put(uint64_t at,T v){for(size_t i=0;i<sizeof v;++i)mem[at+i]=reinterpret_cast<const uint8_t*>(&v)[i];}
    template<class T> T get(uint64_t at){T v{};for(size_t i=0;i<sizeof v;++i)reinterpret_cast<uint8_t*>(&v)[i]=mem[at+i];return v;}
    void zero(uint64_t at,size_t n){for(size_t i=0;i<n;++i)mem[at+i]=0;}
    mod::discovery::Sampler sampler(){return mod::discovery::Sampler([this](uint64_t at,void* out,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(at+i);if(it==mem.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}return true;},B);}
    Fake(){zero(U,0x100);put<uint64_t>(U,UVt);put<uint64_t>(U+UnitBodies,Pool0);put<uint64_t>(U+UnitPending,Pending0);zero(Pool0,0x100);zero(Pending0,0x100);
        for(auto e:{E1,E2,E3}){zero(e,0x400);put<uint32_t>(e+BodyActorId,NoActor);}
        for(auto a:{A1,A2})zero(a,0x100);}
    void body(uint64_t e,uint32_t actor=NoActor){const int32_t n=get<int32_t>(U+UnitBodyCount);put<uint64_t>(Pool0+EntryStride*uint64_t(n),e+HandleOffset);put<int32_t>(U+UnitBodyCount,n+1);put<uint32_t>(e+BodyActorId,actor);}
    void pending(uint64_t e){const int32_t n=get<int32_t>(U+UnitPendingCount);put<uint64_t>(Pending0+EntryStride*uint64_t(n),e+HandleOffset);put<int32_t>(U+UnitPendingCount,n+1);}
    void actor(uint64_t a,uint32_t id,uint64_t e,bool live=true){put<uint64_t>(a+ActorBody,e?e+HandleOffset:0);put<uint64_t>(a+ActorUnit,U);put<uint8_t>(a+ActorLive,live);actors[id]=a;}
    Find find(){return [this](uint32_t id){auto it=actors.find(id);return it==actors.end()||!get<uint8_t>(it->second+ActorLive)?0:it->second;};}
    // The unit's vt[+0xd8]: the entry taken out of the pool (the rest moved down).
    Destroy destroy(){return [this](uint64_t unit,uint64_t e){destroyed.push_back({unit,e});if(!destroyWorks)return true;
        const int32_t n=get<int32_t>(U+UnitBodyCount);int32_t at=-1;for(int32_t i=0;i<n;++i)if(get<uint64_t>(Pool0+EntryStride*uint64_t(i))==e+HandleOffset)at=i;
        if(at<0)return false;
        for(int32_t i=at;i+1<n;++i){put<uint64_t>(Pool0+EntryStride*uint64_t(i),get<uint64_t>(Pool0+EntryStride*uint64_t(i+1)));}
        put<int32_t>(U+UnitBodyCount,n-1);return true;};}
    Clear run(bool withDestroy=true){auto s=sampler();return clear(s,U,find(),withDestroy?destroy():Destroy{},[this](const std::string& r){rows+=r;},"test");}
};
}
int main(){
    // Nothing in the pool: ready, nothing destroyed.
    {Fake f;auto c=f.run();CHECK(c.room==Room::Ready&&c.destroyed==0&&f.destroyed.empty());}
    // A body another actor had, given back (actor id none, not pending): destroyed through the unit's own call, verified.
    {Fake f;f.body(E1);auto c=f.run();CHECK(c.room==Room::Ready&&c.destroyed==1&&f.destroyed.size()==1&&f.destroyed[0].first==U&&f.destroyed[0].second==E1);
     auto s=f.sampler();CHECK(read(s,U,f.find()).bodies.empty()&&f.rows.find("fresh body")!=std::string::npos);}
    // Two free bodies beside a linked one: both free ones go, the linked one stays.
    {Fake f;f.body(E1);f.body(E2,(20u<<13)|7);f.actor(A1,(20u<<13)|7,E2);f.body(E3);auto c=f.run();
     CHECK(c.room==Room::Ready&&c.destroyed==2&&f.destroyed.size()==2);auto s=f.sampler();auto p=read(s,U,f.find());CHECK(p.bodies.size()==1&&p.bodies[0].entity==E2&&p.bodies[0].kind==Kind::Linked);}
    // A destroy that did not take it out: refused, never ready.
    {Fake f;f.body(E1);f.destroyWorks=false;auto c=f.run();CHECK(c.room==Room::Refused&&c.destroyed==0&&c.why.find("not taken out")!=std::string::npos);}
    // A free body and no destroy available: refused.
    {Fake f;f.body(E1);auto c=f.run(false);CHECK(c.room==Room::Refused);}
    // A body on the pending list (not given back yet): coming, nothing destroyed, also when its id reads none.
    {Fake f;f.body(E1,(23u<<13)|3);f.pending(E1);auto c=f.run();CHECK(c.room==Room::Coming&&f.destroyed.empty()&&c.waiting==1);}
    {Fake f;f.body(E1);f.pending(E1);auto c=f.run();CHECK(c.room==Room::Coming&&f.destroyed.empty());}
    // Stale: the id names an actor handed out again (the new one holds no body, or another): coming, never linked.
    {Fake f;const uint32_t id=(20u<<13)|7;f.body(E1,id);f.actor(A1,id,0);auto c=f.run();CHECK(c.room==Room::Coming&&f.destroyed.empty());
     auto s=f.sampler();CHECK(read(s,U,f.find()).bodies.at(0).kind==Kind::Stale);}
    {Fake f;const uint32_t id=(20u<<13)|7;f.body(E1,id);f.actor(A1,id,E1,false);auto c=f.run();CHECK(c.room==Room::Coming);}   // a released actor
    {Fake f;const uint32_t id=(20u<<13)|7;f.body(E1,id);f.actor(A1,id,E1);f.put<uint64_t>(A1+ActorUnit,M);auto c=f.run();CHECK(c.room==Room::Coming);}   // another unit's
    // Linked to the live actor of this unit that holds it: ready, nothing touched.
    {Fake f;const uint32_t id=(20u<<13)|7;f.body(E1,id);f.actor(A1,id,E1);auto c=f.run();CHECK(c.room==Room::Ready&&f.destroyed.empty());}
    // An unreadable pool: refused.
    {Fake f;f.put<int32_t>(U+UnitBodyCount,-1);CHECK(f.run().room==Room::Refused);}
    {Fake f;f.put<int32_t>(U+UnitBodyCount,1);f.put<uint64_t>(U+UnitBodies,0);CHECK(f.run().room==Room::Refused);}
    // The native call is used only when the unit's vt[+0xd8] is the pinned function with its pinned first bytes.
    {Fake f;const uint8_t bytes[16]={0x40,0x55,0x56,0x57,0x41,0x57,0x48,0x83,0xec,0x28,0x48,0x63,0x41,0x50,0x45,0x33};
     for(size_t i=0;i<16;++i){f.put<uint8_t>(B+BodyDestroy+i,bytes[i]);}
     f.put<uint64_t>(UVt+UnitDestroySlot,B+BodyDestroy);auto s=f.sampler();CHECK(pinned(s,U));
     f.put<uint64_t>(UVt+UnitDestroySlot,B+0x22f8361);CHECK(!pinned(s,U));f.put<uint64_t>(UVt+UnitDestroySlot,B+BodyDestroy);f.put<uint8_t>(B+BodyDestroy+3,0x90);CHECK(!pinned(s,U));}
    // The game's locator set (live mx4): an actor's release erases his rows unchecked, so each must be there.
    {Fake f;const uint64_t Set=M+0x40000,Rows=M+0x41000,L=M+0x42000,A=A1;const uint32_t id=(20u<<13)|7,serial=0x55;
     f.zero(Set,0x80);f.put<uint64_t>(B+LocatorSetSlot,Set);f.zero(Rows,0x300);f.zero(L,0x100);f.zero(A,0x40);
     f.put<uint32_t>(A+ActorId,id);f.put<uint32_t>(A+ActorSerial,serial);f.put<uint64_t>(A+ActorLocator,L);f.put<uint8_t>(L+LocatorUuid,0x77);f.put<uint8_t>(L+LocatorOriginalUuid,0x77);
     auto s=f.sampler();
     CHECK(releasable(s,A).empty());   // not in the set: nothing erased
     for(auto [t,r]:{std::pair{SetActors,Rows},{SetSerials,Rows+0x100},{SetUuids,Rows+0x200}}){f.put<uint64_t>(Set+t,r);f.put<uint32_t>(Set+t+TableCapacity,4);}
     f.put<uint32_t>(Rows+ActorRowSize,0x80000001);f.put<uint64_t>(Rows+ActorRowSize+8,(uint64_t(id&0x1fe000)<<19)|serial);f.put<uint32_t>(Rows+ActorRowSize+0x10,SetKindLocated);
     CHECK(releasable(s,A).find("serial")!=std::string::npos);
     f.put<uint32_t>(Rows+0x100+ActorRowSize*3,0x80000002);f.put<uint32_t>(Rows+0x100+ActorRowSize*3+8,serial);
     CHECK(releasable(s,A).find("ObjectUUID")!=std::string::npos);
     f.put<uint32_t>(Rows+0x200+UuidRowSize,0x80000003);f.put<uint8_t>(Rows+0x200+UuidRowSize+8,0x77);
     CHECK(releasable(s,A).empty());
     f.put<uint8_t>(L+LocatorOriginalUuid,0x78);CHECK(releasable(s,A).find("OriginalUUID")!=std::string::npos);   // differs: erased too
     f.put<uint8_t>(L+LocatorOriginalUuid,0x77);f.put<uint32_t>(Rows+0x200+UuidRowSize,0);CHECK(!releasable(s,A).empty());   // an empty row (hash 0) is not a row
     f.put<uint32_t>(Rows+ActorRowSize+0x10,5);CHECK(releasable(s,A).empty());   // another kind: no unchecked erase
     f.put<uint32_t>(Rows+ActorRowSize+0x10,SetKindLocated);f.put<uint64_t>(A+ActorLocator,0);CHECK(releasable(s,A).empty());   // no locator: no UUID erased
     f.put<uint64_t>(B+LocatorSetSlot,0);CHECK(!releasable(s,A).empty());}
    // Pre-spawn serial allocation and S+0x38 / S+0x68 uniqueness checks (research/multi-higgs.md).
    {Fake f;const uint64_t Set=M+0x40000,Rows=M+0x41000;const uint32_t id=(20u<<13)|7,id2=(20u<<13)|8,cliffId=(23u<<13)|1;
     f.zero(Set,0x80);f.put<uint64_t>(B+LocatorSetSlot,Set);f.zero(Rows,0x300);
     for(auto [t,r]:{std::pair{SetActors,Rows},{SetSerials,Rows+0x100}}){f.put<uint64_t>(Set+t,r);f.put<uint32_t>(Set+t+TableCapacity,4);}
     auto s=f.sampler();
     CHECK(!serialAvailable(s,id,0).empty());                                       // 0 is reserved
     CHECK(serialAvailable(s,id,0x68696767u).empty());                              // empty set: available
     // Serial collision in S+0x38: refused.
     f.put<uint32_t>(Rows+0x100,0x80000001);f.put<uint32_t>(Rows+0x100+8,0x68696767u);
     CHECK(serialAvailable(s,id,0x68696767u).find("S+0x38")!=std::string::npos);
     // Key collision in S+0x68 (only kind bits, slot masked off): refuses any slot of the same kind, allows another kind.
     f.put<uint32_t>(Rows,0x80000002);f.put<uint64_t>(Rows+8,actorKey(id,0x11223344u));f.put<uint32_t>(Rows+0x10,SetKindLocated);
     CHECK(serialAvailable(s,id,0x11223344u).find("S+0x68")!=std::string::npos);
     CHECK(serialAvailable(s,id2,0x11223344u).find("S+0x68")!=std::string::npos);
     CHECK(serialAvailable(s,cliffId,0x11223344u).empty());
     // allocateSerial: distinct non-zero serials across calls, skips collisions in S+0x38 and S+0x68.
     uint32_t counter=0;
     const auto a1=allocateSerial(s,id,0x68696767u,counter);
     const auto a2=allocateSerial(s,id,0x68696767u,counter);
     CHECK(a1.value!=0&&a2.value!=0&&a1.value!=a2.value&&a1.why.empty()&&a2.why.empty());
     uint32_t cb=0;const auto b1=allocateSerial(s,id2,0x68696767u,cb);CHECK(b1.value!=0&&b1.value!=a1.value);
     // Pre-seed a1 into S+0x38: with counter reset to 0 and 1 attempt it refuses, with 64 attempts it skips a1.
     f.put<uint32_t>(Rows+0x100+ActorRowSize,0x80000003);f.put<uint32_t>(Rows+0x100+ActorRowSize+8,a1.value);
     uint32_t c1=0;CHECK(allocateSerial(s,id,0x68696767u,c1,1).value==0);
     c1=0;const auto skipS=allocateSerial(s,id,0x68696767u,c1,64);CHECK(skipS.value!=0&&skipS.value!=a1.value);
     // Remove from S+0x38 and seed the S+0x68 key of b1 (id2's first candidate) under id's slot instead: the key masks the
     // slot, so id2 aliases it. 1 attempt refuses, 64 attempts skip b1.
     f.put<uint32_t>(Rows+0x100+ActorRowSize,0);
     f.put<uint32_t>(Rows+ActorRowSize,0x80000004);f.put<uint64_t>(Rows+ActorRowSize+8,actorKey(id,b1.value));f.put<uint32_t>(Rows+ActorRowSize+0x10,SetKindLocated);
     uint32_t c2=0;CHECK(allocateSerial(s,id2,0x68696767u,c2,1).value==0);
     c2=0;const auto skipA=allocateSerial(s,id2,0x68696767u,c2,64);CHECK(skipA.value!=0&&skipA.value!=b1.value);
     // Missing S: refused honestly.
     f.put<uint64_t>(B+LocatorSetSlot,0);
     uint32_t c3=0;CHECK(!serialAvailable(s,id,0x55u).empty()&&allocateSerial(s,id,0x68696767u,c3).value==0);}
    if(failures)std::fprintf(stderr,"%d bodypool check(s) failed\n",failures);else std::puts("bodypool tests passed");
    return failures?1:0;
}
