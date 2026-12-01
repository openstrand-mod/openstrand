// The final-pose hook (posehook.h): the message's pose is found and validated, the entity's pose handlers read
// (sorted type list, strict counts and ranges, flag bit stripped, empties skipped, every read checked), and the
// Originals table publishes objects so animation-worker readers never see an object without its function.
#if defined(MUTANT_POSEHOOK_OBJECT_FIRST)
#define POSEHOOK_TEST 1
#endif
#include "posehook.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <set>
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
    findTests();handlersTests();originalsTests();concurrencyTest();
    if(failures){std::fprintf(stderr,"posehook test: %d failure(s)\n",failures);return 1;}
    std::puts("posehook: all checks passed");return 0;
}
