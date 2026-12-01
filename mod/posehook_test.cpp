// The final-pose hook (posehook.h): the message's pose is found and validated, the entity's pose handlers read
// (sorted type list, strict counts and ranges, flag bit stripped, empties skipped, every read checked), and the
// Originals table publishes objects so animation-worker readers never see an object without its function.
#if defined(MUTANT_POSEHOOK_OBJECT_FIRST)
#define POSEHOOK_TEST 1
#endif
#include "posehook.h"
#include "wrapguard.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <set>
#include <chrono>
#include <string>
#include <thread>
#include <vector>
using namespace mod::posehook;
namespace {
int failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"posehook oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
constexpr uint64_t Base=0x100000;
struct Mem {
    std::vector<unsigned char> b=std::vector<unsigned char>(0x20000);
    std::set<uint64_t> blocked;
    bool read(uint64_t a,void* p,size_t n) const {
        if(a<Base||n>b.size()||a-Base>b.size()-n)return false;
        for(uint64_t x:blocked)if(x>=a&&x<a+n)return false;
        std::memcpy(p,b.data()+(a-Base),n);return true;
    }
    void put(uint64_t a,const void* p,size_t n){std::memcpy(b.data()+(a-Base),p,n);}
    template<class T> void put(uint64_t a,const T& v){put(a,&v,sizeof v);}
    void block(uint64_t a){blocked.insert(a);}
};
template<class M> auto readOf(M& m){return [&](uint64_t a,void* p,size_t n){return m.read(a,p,n);};}

struct FindLayout {Mem m;uint64_t message=Base+0x1000,pose=Base+0x2000,buf=Base+0x3000,blocks=Base+0x4000;};
FindLayout goodFind(){
    FindLayout l;
    l.m.put<uint64_t>(l.message+0x10,l.pose);
    l.m.put<uint64_t>(l.pose+0x38,l.buf);
    l.m.put<uint64_t>(l.buf+0x10,l.blocks);
    l.m.put<uint32_t>(l.buf+0x1c,3);
    l.m.put<uint32_t>(l.buf+0x20,0x40);
    l.m.put<uint32_t>(l.buf+0x24,0x30);
    return l;
}
void findTests(){
    {FindLayout l=goodFind();auto j=find(l.message,readOf(l.m));CHECK(j.at==l.blocks+uint64_t(2)*0x40&&j.room==1);}   // the last block is the pose being made
    {FindLayout l=goodFind();l.m.put<uint32_t>(l.buf+0x1c,5);l.m.put<uint32_t>(l.buf+0x20,0x100);auto j=find(l.message,readOf(l.m));CHECK(j.at==l.blocks+uint64_t(4)*0x100&&j.room==1);}
    {Mem m;CHECK(find(0,readOf(m)).at==0);}
    {FindLayout l=goodFind();l.m.put<uint64_t>(l.message+0x10,0);CHECK(find(l.message,readOf(l.m)).at==0);}
    {FindLayout l=goodFind();l.m.put<uint64_t>(l.pose+0x38,0);CHECK(find(l.message,readOf(l.m)).at==0);}
    {FindLayout l=goodFind();l.m.put<uint64_t>(l.buf+0x10,0);CHECK(find(l.message,readOf(l.m)).at==0);}
    {FindLayout l=goodFind();l.m.put<uint32_t>(l.buf+0x1c,0);CHECK(find(l.message,readOf(l.m)).at==0);}
    {FindLayout l=goodFind();l.m.put<uint32_t>(l.buf+0x1c,65);CHECK(find(l.message,readOf(l.m)).at==0);}
    {FindLayout l=goodFind();l.m.put<uint32_t>(l.buf+0x20,0);CHECK(find(l.message,readOf(l.m)).at==0);}
    {FindLayout l=goodFind();l.m.put<uint32_t>(l.buf+0x20,0x100001);CHECK(find(l.message,readOf(l.m)).at==0);}
    {FindLayout l=goodFind();l.m.put<uint32_t>(l.buf+0x24,0x2f);CHECK(find(l.message,readOf(l.m)).at==0);}
    {FindLayout l=goodFind();l.m.put<uint32_t>(l.buf+0x24,uint32_t((JointsMax+1)*JointBytes));CHECK(find(l.message,readOf(l.m)).at==0);}
    {FindLayout l=goodFind();l.m.put<uint32_t>(l.buf+0x20,0x40);l.m.put<uint32_t>(l.buf+0x24,0x80);CHECK(find(l.message,readOf(l.m)).at==0);}
}

struct EntLayout {Mem m;uint64_t entity=Base+0x5000,typeList=Base+0x6000,list=Base+0x7000;};
void putEnt(EntLayout& l,uint32_t types,uint32_t all){
    l.m.put<uint32_t>(l.entity+Messaging,types);
    l.m.put<uint64_t>(l.entity+Messaging+8,l.typeList);
    l.m.put<uint32_t>(l.entity+Messaging+0x10,all);
    l.m.put<uint64_t>(l.entity+Messaging+0x18,l.list);
}
void putType(EntLayout& l,uint32_t i,uint16_t id,uint32_t first,uint32_t n){
    uint8_t t[TypeBytes]={0};
    const uint32_t packed=first|(n<<14);
    t[0]=uint8_t(id);t[1]=uint8_t(id>>8);
    t[8]=uint8_t(packed);t[9]=uint8_t(packed>>8);t[10]=uint8_t(packed>>16);t[11]=uint8_t(packed>>24);
    l.m.put(l.typeList+uint64_t(i)*TypeBytes,t,TypeBytes);
}
void putHandler(EntLayout& l,uint32_t i,uint64_t object,uint64_t fn){
    const uint64_t pair[2]={object,fn};
    l.m.put(l.list+uint64_t(i)*HandlerBytes,pair,sizeof pair);
}
EntLayout goodEnt(){
    EntLayout l;putEnt(l,1,1);putType(l,0,7,0,1);putHandler(l,0,0x10,0x20);return l;
}
std::vector<Handler> h(EntLayout& l,uint16_t id=7){return handlers(l.entity,id,readOf(l.m));}
void handlersTests(){
    {   // a sorted type list: the middle entry's handlers are found, and only they
        EntLayout l;putEnt(l,3,5);
        putType(l,0,3,0,1);putType(l,1,7,2,2);putType(l,2,9,4,1);
        putHandler(l,0,0x110,0xaaa);putHandler(l,1,0x220,0xbbb);putHandler(l,2,0x330,0xccc);putHandler(l,3,0x440,0xddd);putHandler(l,4,0x550,0xeee);
        auto hs=h(l);
        CHECK(hs.size()==2);
        CHECK(hs[0].at==l.list+2*HandlerBytes&&hs[0].object==0x330&&hs[0].fn==0xccc);
        CHECK(hs[1].at==l.list+3*HandlerBytes&&hs[1].object==0x440&&hs[1].fn==0xddd);
    }
    {EntLayout l;putEnt(l,1,1);putType(l,0,5,0,1);putHandler(l,0,1,2);CHECK(h(l,7).empty());}   // missing id
    {EntLayout l;putEnt(l,0,1);putHandler(l,0,1,2);CHECK(h(l).empty());}
    {EntLayout l;putEnt(l,TypesMax+1,1);CHECK(h(l).empty());}
    {EntLayout l;putEnt(l,1,0);putType(l,0,7,0,1);CHECK(h(l).empty());}
    {EntLayout l;putEnt(l,1,HandlersMax+1);putType(l,0,7,0,1);CHECK(h(l).empty());}
    {   // first+n beyond all: without the range check these handlers would be returned
        EntLayout l;putEnt(l,1,5);putType(l,0,7,4,2);putHandler(l,4,0x40,0x41);putHandler(l,5,0x50,0x51);CHECK(h(l).empty());
    }
    {   // n > EntityHandlersMax: 33 valid handlers would be returned without the count check
        EntLayout l;putEnt(l,1,64);putType(l,0,7,0,EntityHandlersMax+1);
        for(uint32_t i=0;i<=EntityHandlersMax;++i)putHandler(l,i,0x100+2*i,0x200+2*i);
        CHECK(h(l).empty());
    }
    {EntLayout l;putEnt(l,1,1);putType(l,0,7,0,1);putHandler(l,0,0x124|1,0x456);auto hs=h(l);CHECK(hs.size()==1&&hs[0].object==0x124&&hs[0].fn==0x456);}   // the object flag bit is stripped
    {   // empty objects and missing functions are handlers on their way out
        EntLayout l;putEnt(l,1,3);putType(l,0,7,0,3);
        putHandler(l,0,0,0x111);putHandler(l,1,0x220,0);putHandler(l,2,0x330,0x444);
        auto hs=h(l);CHECK(hs.size()==1&&hs[0].object==0x330&&hs[0].fn==0x444);
    }
    {Mem m;CHECK(handlers(0,7,readOf(m)).empty());}
    {EntLayout l=goodEnt();l.m.block(l.entity+Messaging);CHECK(h(l).empty());}   // unreadable memory at each step
    {EntLayout l=goodEnt();l.m.block(l.entity+Messaging+8);CHECK(h(l).empty());}
    {EntLayout l=goodEnt();l.m.block(l.entity+Messaging+0x10);CHECK(h(l).empty());}
    {EntLayout l=goodEnt();l.m.block(l.entity+Messaging+0x18);CHECK(h(l).empty());}
    {EntLayout l=goodEnt();l.m.block(l.typeList);CHECK(h(l).empty());}
    {EntLayout l=goodEnt();l.m.block(l.list);CHECK(h(l).empty());}
}

void originalsTests(){
    Originals o;
    CHECK(o.put(0x1000,0x2000,0x3000));
    auto f=o.find(0x1000);CHECK(f.fn==0x3000&&f.entity==0x2000);
    o.off(0x1000);f=o.find(0x1000);CHECK(f.fn==0x3000&&f.entity==0);   // off keeps the original function known
    CHECK(o.put(0x1000,0x4000,0x5000));f=o.find(0x1000);CHECK(f.fn==0x5000&&f.entity==0x4000);
    CHECK(o.find(0).fn==0&&o.find(0x777).fn==0);o.off(0x777);
    Originals c;CHECK(c.put(1,0xa,0xb)&&c.put(2,0xc,0xd));   // same hash: linear probing
    CHECK(c.find(1).fn==0xb&&c.find(2).fn==0xd);
    Originals full;
    for(size_t i=0;i<Originals::Size;++i)CHECK(full.put(0x10000+i,0x20000+i,0x30000+i));
    CHECK(full.used()==Originals::Size);
    CHECK(!full.put(0x10000+Originals::Size,1,2));
    f=full.find(0x10000+123);CHECK(f.fn==0x30000+123&&f.entity==0x20000+123);
    CHECK(full.find(0xdead).fn==0);
#ifdef POSEHOOK_TEST
    Originals::setPublishTrace(true);Originals::clearPublishTrace();
    Originals p;CHECK(p.put(0x9000,0x9100,0x9200));
    CHECK(Originals::publishTraceValue()=="feo");   // fn and entity are published before the object
    Originals::setPublishTrace(false);
#endif
}
// Slots are freed only after the handler is back and QuiesceMs have passed; a freed slot is a tombstone a lookup goes past.
void reapTests(){
    Originals o;
    CHECK(o.put(0x1000,0x2000,0x3000));o.retire(0x1000,5000);
    CHECK(o.find(0x1000).fn==0x3000&&o.find(0x1000).entity==0);               // retired: known, not given to the callback
    CHECK(o.reap(5000)==0&&o.reap(5000+Originals::QuiesceMs-1)==0&&o.used()==1);   // not before the quiet time (the wrap may still be running)
    CHECK(o.find(0x1000).fn==0x3000);
    CHECK(o.reap(5000+Originals::QuiesceMs)==1&&o.used()==0&&o.find(0x1000).fn==0);
    // attached again before its time: it stays
    CHECK(o.put(0x1000,0x2000,0x3000));o.retire(0x1000,100);CHECK(o.put(0x1000,0x2100,0x3000));
    CHECK(o.reap(100+Originals::QuiesceMs)==0&&o.find(0x1000).entity==0x2100);
    // a clock that wraps
    Originals w;CHECK(w.put(0x2000,1,2));w.retire(0x2000,0xfffffff0u);CHECK(w.reap(0xfffffff0u+Originals::QuiesceMs-1)==0&&w.reap(0xfffffff0u+Originals::QuiesceMs)==1);
    // a chain of three that start at one slot: the middle one goes, the others are still found, a new one takes its place
    uint64_t a=0x10000,b=a+0x10,c=b+0x10,d=c+0x10;
    // objects whose lookups start at the same slot
    std::vector<uint64_t> same;for(uint64_t x=0x10000;same.size()<4;x+=0x10)if(Originals::startOf(x)==Originals::startOf(0x10000))same.push_back(x);
    a=same[0];b=same[1];c=same[2];d=same[3];
    Originals t;CHECK(t.put(a,1,11)&&t.put(b,2,12)&&t.put(c,3,13));
    t.retire(b,0);CHECK(t.reap(Originals::QuiesceMs)==1);
    CHECK(t.find(a).fn==11&&t.find(c).fn==13&&t.find(b).fn==0);              // past the tombstone
    CHECK(t.put(d,4,14)&&t.find(d).fn==14&&t.find(c).fn==13&&t.used()==3);
    CHECK(t.put(c,5,15)&&t.find(c).fn==15&&t.used()==3);                     // an object already in the chain is found, not added again
    t.retire(c,10);t.retire(d,10);t.retire(a,10);CHECK(t.reap(10+Originals::QuiesceMs)==3&&t.used()==0&&t.find(a).fn==0);
    // 10000 attach/detach cycles of fresh objects in a table of 4096: it never fills
    Originals fresh;uint32_t now=1000;size_t refused=0;
    for(uint64_t i=0;i<10000;++i){const uint64_t obj=0x7ff000000000ull+i*0x230;
        if(!fresh.put(obj,0x100000+i,0x200000+i))++refused;
        fresh.retire(obj,now);now+=500;fresh.reap(now);
        if(i%3==0)CHECK(fresh.find(obj).fn!=0||refused);}
    CHECK(refused==0&&fresh.used()<=Originals::QuiesceMs/500+2);
    // many at once, all gone, again and again
    Originals bulk;now=1;
    for(int round=0;round<4;++round){
        for(uint64_t i=0;i<3000;++i)CHECK(bulk.put(0x40000000+uint64_t(round)*0x100000+i*0x40,1,2));
        for(uint64_t i=0;i<3000;++i)bulk.retire(0x40000000+uint64_t(round)*0x100000+i*0x40,now);
        now+=Originals::QuiesceMs;CHECK(bulk.reap(now)==3000&&bulk.used()==0);}
}
// The pending-detach list: asked again until done; an entity not proven to be the wrapped one is only forgotten.
void retryTests(){
    Attachment a;a.entity=0x5000;a.actor=0x6000;a.vtable=0x7000;
    CHECK(alive(a,0x5000,0x7000));
    CHECK(!alive(a,0x5008,0x7000)&&!alive(a,0,0x7000)&&!alive(a,0x5000,0x7001)&&!alive(a,0x5000,0));   // the actor owns another entity now; freed memory
    Attachment noActor=a;noActor.actor=0;CHECK(!alive(noActor,0x5000,0x7000));
    Attachment noVt=a;noVt.vtable=0;CHECK(!alive(noVt,0x5000,0));
    // busy twice, then restored
    std::vector<Attachment> left{a};int tries=0,aliveCalls=0,forgotten=0;
    auto proven=[&](const Attachment&){return true;};
    auto detach=[&](const Attachment&,bool al){if(al)++aliveCalls;else ++forgotten;return ++tries>=3;};
    CHECK(retry(left,proven,detach)==0&&left.size()==1);
    CHECK(retry(left,proven,detach)==0&&left.size()==1);
    CHECK(retry(left,proven,detach)==1&&left.empty()&&aliveCalls==3&&forgotten==0);
    CHECK(retry(left,proven,detach)==0);
    // an entity that is no longer the wrapped one: forgotten, never touched as alive
    Attachment gone=a;left={gone};aliveCalls=forgotten=0;
    auto dead=[&](const Attachment& x){return alive(x,0x9999,0x7000);};
    auto forget=[&](const Attachment&,bool al){if(al)++aliveCalls;else ++forgotten;return true;};
    CHECK(retry(left,dead,forget)==1&&left.empty()&&aliveCalls==0&&forgotten==1);
    // two attachments, one busy: only the busy one stays
    Attachment b2=a;b2.entity=0x5100;left={a,b2};
    auto onlyA=[&](const Attachment& x,bool){return x.entity==0x5000;};
    CHECK(retry(left,proven,onlyA)==1&&left.size()==1&&left[0].entity==0x5100);
}
// The wrap counter: an unload waits for the wraps that are running.
void guardTests(){
    using namespace mod::wrapguard;
    CHECK(inFlight()==0&&drained(0));
    {Scope s;CHECK(inFlight()==1&&!drained(5));}
    CHECK(inFlight()==0&&drained(0));
    std::atomic<bool> in{false},leave{false};
    std::thread w([&]{Scope s;in=true;while(!leave.load())std::this_thread::yield();});
    while(!in.load())std::this_thread::yield();
    CHECK(!drained(20));                                      // a worker is inside: not drained
    std::thread rel([&]{std::this_thread::sleep_for(std::chrono::milliseconds(30));leave=true;});
    CHECK(drained(2000));                                     // it leaves: the wait ends
    rel.join();w.join();CHECK(inFlight()==0);
}
void concurrencyTest(){
    Originals o;constexpr size_t K=64;
    std::atomic<bool> start{false},stop{false};std::atomic<int> bad{0};
    auto reader=[&]{
        while(!start.load(std::memory_order_acquire)){}
        while(!stop.load(std::memory_order_acquire)){
            for(size_t i=0;i<K;++i){
#ifdef POSEHOOK_TEST
                auto r=o.raw(0x1000+i);   // the raw slot: an object already visible with its function still null is the forbidden order
                if(r.object==0x1000+i&&!r.fn){bad.fetch_add(1,std::memory_order_relaxed);return;}
#else
                auto f=o.find(0x1000+i);
                if(f.entity&&!f.fn){bad.fetch_add(1,std::memory_order_relaxed);return;}
#endif
            }
            std::this_thread::yield();
        }
    };
    std::thread writer([&]{
        while(!start.load(std::memory_order_acquire)){}
        for(int r=0;r<2000;++r){for(size_t i=0;i<K;++i)o.put(0x1000+i,0x2000+i,0x3000+i);for(size_t i=0;i<K;++i)o.off(0x1000+i);}
        stop.store(true,std::memory_order_release);
    });
    std::vector<std::thread> readers;for(int i=0;i<4;++i)readers.emplace_back(reader);
    start.store(true,std::memory_order_release);
    writer.join();for(auto& t:readers)t.join();
    CHECK(bad.load()==0);
}
}
int main(){
    findTests();handlersTests();originalsTests();reapTests();retryTests();guardTests();concurrencyTest();
    if(failures){std::fprintf(stderr,"posehook test: %d failure(s)\n",failures);return 1;}
    std::puts("posehook: all checks passed");return 0;
}
