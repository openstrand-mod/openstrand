// The mission step stream (missionsteps.h): the node on the wire, what is said and how often, the entry-to-mission walk over
// fake memory, the ring, and the pinned handler.
#include "missionsteps.h"
#include "../common/test_support.h"
#include <cstdio>
using namespace mod::missionsteps;
namespace {
void wire(){
    Node n{130,0xdeadbeef};
    CHECK(keyOf(n)==((int64_t(130)<<32)|0xdeadbeefll));
    auto e=toEvent(n);CHECK(e.kind=="step"&&e.key==keyOf(n)&&e.value==1&&e.data.empty());
    e.party=4;e.name="Ann";e.age=3;auto h=fromEvent(e);
    CHECK(h.ok&&h.node==n&&h.party==4&&h.name=="Ann"&&h.ageMs==3000);
    CHECK(keyOf(Node{0,5})==0&&keyOf(Node{MissionMost+1,5})==0&&keyOf(Node{MissionMost,5})>0);
    auto bad=e;bad.party=0;CHECK(!fromEvent(bad).ok);
    bad=e;bad.value=2;CHECK(!fromEvent(bad).ok);
    bad=e;bad.kind="timer";CHECK(!fromEvent(bad).ok);
    bad=e;bad.key=77;CHECK(!fromEvent(bad).ok);                    // no mission
}
void stream(){
    Stream s;
    s.feed({130,1},0);s.feed({130,1},10);s.feed({130,2},20);        // one entry per node
    CHECK(s.pending()==2&&s.seen()==3);
    auto a=s.take(100);CHECK(a.size()==2&&a[0]==Node({130,1})&&a[1]==Node({130,2})&&s.pending()==0);
    s.feed({130,1},1000);CHECK(s.pending()==0);                     // said: not again soon
    s.feed({130,1},SayAgainMs+101);CHECK(s.pending()==1);          // again after a while
    CHECK(s.take(SayAgainMs+102).size()==1);
    s.feed({0,9},0);CHECK(s.pending()==0);                          // no mission: not said
    // a rate limit: a burst goes out over several windows, in order
    Stream r;for(uint32_t i=1;i<=50;++i)r.feed({7,i},0);
    auto b=r.take(0);CHECK(b.size()==SaysPerWindow&&b[0].msg==1);
    CHECK(r.take(500).empty());
    b=r.take(SayWindowMs);CHECK(b.size()==SaysPerWindow&&b[0].msg==21);
    b=r.take(2*SayWindowMs);CHECK(b.size()==10&&r.pending()==0);
    // pending is bounded: the oldest are dropped
    Stream q;for(uint32_t i=1;i<=PendingMax+10;++i)q.feed({7,i},0);
    CHECK(q.pending()==PendingMax&&q.dropped()==10);
    // the said record is bounded
    Stream w;double t=0;for(uint32_t i=1;i<=SaidMax+50;++i){w.feed({7,i},t);t+=SayWindowMs;w.take(t);}
    CHECK(w.known()<=SaidMax);
    q.clear();CHECK(q.pending()==0&&q.known()==0);
}
struct Fake : testsup::Memory {
    const uint64_t base=0x140000000,ms=0x200000,svc=0x210000,map=0x220000,graph=0x230000,arr=0x240000,res1=0x250000,res2=0x251000;
    mod::discovery::Sampler sampler;
    Fake():sampler([this](uint64_t a,void* o,size_t n){return read(a,o,n);},base){}
    void q(uint64_t a,uint64_t v){put(a,v);}
    void setup(){
        q(base+MsGlobal,ms);q(ms+MsService,svc);q(base+MsGlobal2,ms);
        q(svc+SvcMap,map);put(svc+SvcBound,int32_t(2));
        zero(map,2*MapEntrySize);
        put(map+MapEntrySize,uint32_t(1));q(map+MapEntrySize+8,uint64_t(130));q(map+MapEntrySize+0x10,graph);   // slot 1 used; slot 0 empty
        zero(graph+GraphCount,16);put(graph+GraphCount,int32_t(3));q(graph+GraphCount+8,arr);
        q(arr,res1);q(arr+EntrySize,res2);put(res1+HandlerHash,uint32_t(0x1111));put(res2+HandlerHash,uint32_t(0x2222));
        q(arr+2*EntrySize,res1);
    }
};
void reading(){
    Fake f;f.setup();Reader r(f.sampler);
    auto a=r.resolve(f.arr);CHECK(a.ok&&a.node.mission==130&&a.node.msg==0x1111);
    a=r.resolve(f.arr+EntrySize);CHECK(a.ok&&a.node.mission==130&&a.node.msg==0x2222);
    // an address inside the array that is not an entry start, and one past it: not a graph's entry
    f.q(f.arr+0x14,f.res1);a=r.resolve(f.arr+0x14);CHECK(a.ok&&a.node.mission==0);
    f.q(f.arr+3*EntrySize,f.res2);a=r.resolve(f.arr+3*EntrySize);CHECK(a.ok&&a.node.mission==0&&r.unresolved()==2);
    // unreadable handler: not ok; the mission system not up: not ok, and nothing remembered
    CHECK(!r.resolve(0x999999).ok);
    Fake g;g.setup();g.q(g.base+MsGlobal,0);g.q(g.base+MsGlobal2,0);Reader r2(g.sampler);CHECK(!r2.resolve(g.arr).ok);
    g.q(g.base+MsGlobal,g.ms);CHECK(r2.resolve(g.arr).ok);
    // the cached answer is kept
    Fake h;h.setup();Reader r3(h.sampler);r3.resolve(h.arr);h.deny(h.map,8);CHECK(r3.resolve(h.arr).node.mission==130);r3.forget();CHECK(r3.resolve(h.arr).node.mission==0);
}
void ring(){
    drain();
    push(0x10);push(0x20);auto d=drain();CHECK(d.size()==2&&d[0]==0x10&&d[1]==0x20&&drain().empty());
    for(uint64_t i=1;i<=600;++i)push(i);
    d=drain();CHECK(d.size()==512&&d.back()==600&&lost()==88);
}
void pinned(){
    CHECK(pins().size()==1&&pins()[0].rva==Handler);
    Fake f;CHECK(!verify(f.sampler).empty());
    CHECK(!installed());
#ifndef _WIN32
    bool threw=false;try{install(f.sampler);}catch(const std::exception&){threw=true;}CHECK(threw&&!installed());
#endif
}
}
int main(){
    wire();stream();reading();ring();pinned();
    if(failures)std::printf("%d failures\n",failures);else std::printf("missionsteps ok\n");
    return failures?1:0;
}
