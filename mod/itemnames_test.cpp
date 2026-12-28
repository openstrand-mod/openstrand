// The game's own list of items (itemnames.h) on a made image: found by id, the free slots left out, names with their amount, and nothing said that was not read.
#include "itemnames.h"
#include "commands.h"
#include "ordernames.h"
#include <cstdio>
#include <cstring>
#include <vector>
#define TEST_LABEL "itemnames"
#include "../common/test_support.h"
using namespace mod::itemnames;
namespace {
struct World {
    static constexpr uint64_t Base=0x140000000ull,Heap=0x200000000ull,Globals=Base+0x7c00000,Manager=Heap+0x100,Slots=Heap+0x1000,Items=Heap+0x3000,Texts=Heap+0x5000;
    std::vector<uint8_t> globals=std::vector<uint8_t>(0x10000),heap=std::vector<uint8_t>(0x8000);unsigned reads=0;bool broken=false;
    mod::discovery::Sampler sampler{[this](uint64_t a,void* p,size_t n){++reads;if(broken)return false;
        auto in=[&](uint64_t b,std::vector<uint8_t>& m){if(a<b||a-b>m.size()||n>m.size()-(a-b))return false;std::memcpy(p,m.data()+(a-b),n);return true;};return in(Globals,globals)||in(Heap,heap);},Base};
    template<class T> void put(uint64_t a,T v){if(a>=Heap)std::memcpy(heap.data()+(a-Heap),&v,sizeof v);else std::memcpy(globals.data()+(a-Globals),&v,sizeof v);}
    void item(unsigned i,uint32_t hash,const std::string& name,float amount,float weight,bool used=true,uint64_t vtable=Base+mod::ordernames::LocalizedTextVtable){
        using namespace mod::commands::debugoffsets;const uint64_t e=Slots+i*EntryStride,d=Items+i*0x70,t=Texts+i*0x80;
        put<uint32_t>(e,used);put<uint32_t>(e+EntryKey,hash);put<uint64_t>(e+EntryDefinition,d);put<uint64_t>(d+0x20,t);put<uint32_t>(d+DefinitionName,hash);put<uint32_t>(d+0x48,uint32_t(amount));put<float>(d+0x50,weight);
        put<uint64_t>(t,vtable);put<uint64_t>(t+0x20,t+0x30);put<uint16_t>(t+0x28,uint16_t(name.size()));std::memcpy(heap.data()+(t+0x30-Heap),name.data(),name.size());}
    World(){using namespace mod::commands::debugoffsets;put<uint64_t>(Base+Definitions,Manager);put<uint64_t>(Manager+Entries,Slots);put<uint32_t>(Manager+Capacity,8);
        item(0,0x11,"Resins ({0})",80,8);item(2,0x22,"Bola Gun",0,1.5f);item(3,0x33,"An old one",0,1,false);item(5,0x66,"\xE2\x80\x94-",1,1);item(4,0x44,"No text",0,1,true,0x1234);}
};
}
int main(){
    World w;Reader r;auto name=[&](uint32_t h,double a=0){return r.name(w.sampler,World::Base,h,a,1000);};
    CHECK(name(0x11,40)=="Resins (40)"&&name(0x11,39.6)=="Resins (40)"&&name(0x11)=="Resins"&&name(0x22,3)=="Bola Gun");
    const auto* i=r.find(w.sampler,World::Base,0x11,1000);CHECK(i&&i->weight==8&&i->amount==80&&heavy(*i,40)==4&&heavy(*i,0)==8&&heavy(*i,90)==8);const auto* b=r.find(w.sampler,World::Base,0x22,1000);CHECK(b&&heavy(*b,1)==1.5);
    CHECK(name(0x33).empty()&&name(0x44).empty()&&name(0x55).empty()&&r.known()==4&&name(0x66).empty()&&r.find(w.sampler,World::Base,0x66,1000));
    // An order's own cargo: found once its order was read, under the id its cases have.
    const uint64_t order=World::Heap+0x7000,list=order+0x200,b1=order+0x300,b2=order+0x400;w.put<int32_t>(order+0xe8,3);w.put<uint64_t>(order+0xf0,list);w.put<uint64_t>(list,b1);w.put<uint64_t>(list+8,b2);
    w.put<uint64_t>(b1,World::Base+BaggageVtable);w.put<uint64_t>(b1+0x20,World::Items);w.put<uint32_t>(b1+0x48,0x99);w.put<uint64_t>(b2,World::Base+0x77);w.put<uint64_t>(b2+0x20,World::Items);w.put<uint32_t>(b2+0x48,0x98);
    w.put<int32_t>(order+0xd0,-5);CHECK(name(0x99).empty()&&r.order(w.sampler,World::Base,order)&&name(0x99,40)=="Resins (40)"&&name(0x98).empty()&&!r.order(w.sampler,World::Base,0));
    // What an order wants found out in the world: entries with the place in them, the cargo further in.
    {const uint64_t found=World::Heap+0x7800,all=found+0x200,b=found+0x400;w.put<int32_t>(found+0xf8,2);w.put<uint64_t>(found+0x100,all);w.put<uint64_t>(all+0x48+0x28,b);
     w.put<uint64_t>(b,World::Base+BaggageVtable);w.put<uint64_t>(b+0x20,World::Items);w.put<uint32_t>(b+0x48,0x9a);CHECK(name(0x9a).empty()&&r.order(w.sampler,World::Base,found)&&name(0x9a,40)=="Resins (40)");}
    // Read once.
    const auto before=w.reads;CHECK(name(0x11,1)=="Resins (1)"&&w.reads==before);
    CHECK(filled("\xE6\xA8\xB9\xE8\x84\x82\xEF\xBC\x88{0}\xEF\xBC\x89",0)=="\xE6\xA8\xB9\xE8\x84\x82"&&filled("{0} Resins",0)==" Resins"&&filled("",5).empty());
    // Not readable yet: asked again after a while, not at every look.
    World x;x.broken=true;Reader q;CHECK(!q.find(x.sampler,World::Base,0x22,1000));x.broken=false;const auto n=x.reads;
    CHECK(!q.find(x.sampler,World::Base,0x22,1100)&&x.reads==n&&q.find(x.sampler,World::Base,0x22,1000+AgainMs));
    if(failures)return 1;
    std::puts("item names tests: ok");return 0;}
