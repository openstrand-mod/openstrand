// The order reader (ordernames.h) on a fake image: the number/category/state/result fields, the LocalizedTextResource
// scan (both encodings, the first-candidate rule, a wrong vtable, the 0x200 bound, a text over TextMax, a null text),
// the per-(mission, generation) cache, and fail-closed reads. Every protection has a mutant that this fails.
#include "ordernames.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using namespace mod::ordernames;

static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"ordernames oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
static const Order* find(const std::vector<Order>& v,uint64_t id){for(const auto& o:v)if(o.mission==id)return &o;return nullptr;}

static std::string utf16le(const std::string& s){std::string out;for(char c:s){out+=c;out+='\0';}return out;}

struct World {
    static constexpr uint64_t Base=0x140000000ull,Heap=0x200000000ull,Globals=Base+0x7c00000;
    static constexpr uint64_t LocalizedVt=Base+0x3c1e730;
    std::vector<uint8_t> globals=std::vector<uint8_t>(0x10000),heap=std::vector<uint8_t>(0x20000);
    mod::discovery::Sampler sampler{[this](uint64_t a,void* p,size_t n){
        auto in=[&](uint64_t b,std::vector<uint8_t>& m){if(a<b||a-b>m.size()||n>m.size()-(a-b))return false;std::memcpy(p,m.data()+(a-b),n);return true;};
        return in(Globals,globals)||in(Heap,heap);},Base};
    template<class T> void put(uint64_t a,T v){
        auto at=[&](std::vector<uint8_t>& m,uint64_t b){std::memcpy(m.data()+(a-b),&v,sizeof v);};
        if(a>=Heap)at(heap,Heap);else at(globals,Globals);}
    void putBytes(uint64_t a,const std::string& bytes){
        if(a<Heap||a-Heap>heap.size()||bytes.size()>heap.size()-(a-Heap))return;
        std::memcpy(heap.data()+(a-Heap),bytes.data(),bytes.size());}
    static constexpr uint64_t System=Heap+0x100,List=Heap+0x400,Records=Heap+0x800;
    static uint64_t resource(int i){return Heap+0x3000+uint64_t(i)*0x400;}
    static uint64_t local(int i){return Heap+0x10000+uint64_t(i)*0x100;}
    static uint64_t text(int i){return Heap+0x18000+uint64_t(i)*0x100;}
    void order(int i,uint64_t id,uint16_t state,uint8_t result,uint8_t detail,uint32_t number){
        const uint64_t rec=Records+uint64_t(i)*0xa0,r=resource(i);
        put<uint64_t>(rec,r);put<uint16_t>(rec+0x2c,state);put<uint8_t>(rec+0x2a,result);put<uint64_t>(rec+0x38,id);
        put<uint64_t>(r,0x1234);   // the resource's own vtable, not a LocalizedTextResource
        put<uint32_t>(r+0x40,number);put<uint8_t>(r+0x46,detail);
    }
    void attach(int orderIdx,uint64_t offset,int localIdx,const std::string& bytes,uint64_t vtable=LocalizedVt,
                uint16_t lengthOverride=0,uint64_t textOverride=0,bool nullText=false){
        const uint64_t t=text(localIdx);
        if(!textOverride)putBytes(t,bytes);
        put<uint64_t>(local(localIdx),vtable);
        put<uint64_t>(local(localIdx)+0x20,nullText?uint64_t(0):(textOverride?textOverride:t));
        put<uint16_t>(local(localIdx)+0x28,lengthOverride?lengthOverride:uint16_t(bytes.size()));
        put<uint64_t>(resource(orderIdx)+offset,local(localIdx));
    }
    World(){
        put<uint64_t>(Base+0x7c0aff8,System);put<uint64_t>(System+0x108,List);put<int32_t>(List,7);put<uint64_t>(List+8,Records);
        order(0,0x1001,4,2,Category::Main,414);attach(0,0x50,0,"Smart Drug Delivery");attach(0,0x78,1,"Other");
        order(1,0x1002,4,2,Category::StandardDelivery,7);attach(1,0x40,2,utf16le("Fragile Cargo"));
        order(2,0x1003,1,1,Category::Sub,3);
        attach(2,0x40,3,"Wrong Vtable",0x9999);                       // wrong vtable: never a candidate
        attach(2,0x200,4,"Beyond the scan");                          // one qword past the 0x200 bound
        order(3,0x1004,4,2,Category::StandardCollection,9);           // a length over TextMax
        {std::string big(0x800,'A');putBytes(Heap+0x1c000,big);attach(3,0x40,5,std::string(),LocalizedVt,0x800,Heap+0x1c000);}
        order(4,0x1005,1,1,Category::Main,12);attach(4,0x40,6,"unused",LocalizedVt,0,0,true);   // null text pointer
        order(5,0x1006,1,1,Category::Main,99);attach(5,0x40,7,std::string("\xff\xfe\xfd",3));   // neither encoding
        order(6,0x1007,4,2,Category::StandardDelivery,8);attach(6,0x40,8,"First");attach(6,0x48,9,"Second");
    }
    // A second mission system (a load/restart) whose order table is the same one.
    void newGeneration(){put<uint64_t>(Heap+0x200+0x108,List);put<uint64_t>(Base+0x7c0aff8,Heap+0x200);}
    void breakGeneration(){put<uint64_t>(Base+0x7c0aff8,0);}
    void badCount(){put<int32_t>(List,9000);}
};
int main(){
    CHECK(std::string(categoryName(Category::Main))=="main"&&std::string(categoryName(Category::StandardDelivery))=="standard_delivery"&&
          std::string(categoryName(Category::Race))=="race"&&std::string(categoryName(200))=="unknown");
    World w;Reader r;
    auto all=r.read(w.sampler,World::Base);
    CHECK(all.size()==7);
    // The fields and the first-candidate rule (order 0 and 6).
    if(const auto* o=find(all,0x1001)){
        CHECK(o->found&&o->resource&&o->named&&o->number==414&&o->category==Category::Main&&o->state==4&&o->result==2);
        CHECK(o->name=="Smart Drug Delivery"&&o->nameOffset==0x50&&!o->nameUtf16&&o->why.empty());
    }else CHECK(false);
    if(const auto* o=find(all,0x1007)){CHECK(o->named&&o->name=="First"&&o->nameOffset==0x40);}else CHECK(false);
    // Both encodings: UTF-16LE is detected.
    if(const auto* o=find(all,0x1002)){CHECK(o->named&&o->name=="Fragile Cargo"&&o->nameUtf16);}else CHECK(false);
    // A wrong vtable and a member past 0x200 give no name; a length over TextMax, a null text and undecodable bytes too.
    if(const auto* o=find(all,0x1003)){CHECK(!o->named&&o->name.empty()&&!o->why.empty());}else CHECK(false);
    if(const auto* o=find(all,0x1004)){CHECK(!o->named&&o->name.empty());}else CHECK(false);
    if(const auto* o=find(all,0x1005)){CHECK(!o->named&&o->name.empty());}else CHECK(false);
    if(const auto* o=find(all,0x1006)){CHECK(!o->named&&o->name.empty());}else CHECK(false);
    // All candidates are reported with their offsets for the lab.
    std::string why;auto c=r.candidates(w.sampler,World::Base,0x1001,&why);
    CHECK(c.size()==2&&c[0].offset==0x50&&c[0].valid&&c[0].text=="Smart Drug Delivery"&&!c[0].utf16&&
          c[1].offset==0x78&&c[1].valid&&c[1].text=="Other"&&why.empty());
    CHECK(r.candidates(w.sampler,World::Base,0x9999,&why).empty()&&why=="no such order record");
    // The cache is per (mission, generation): a changed text is not seen until the mission system pointer changes.
    w.putBytes(World::text(0),"Changed");w.put<uint16_t>(World::local(0)+0x28,7);
    auto cached=r.read(w.sampler,World::Base);CHECK(find(cached,0x1001)&&find(cached,0x1001)->name=="Smart Drug Delivery");
    w.newGeneration();auto fresh=r.read(w.sampler,World::Base);CHECK(find(fresh,0x1001)&&find(fresh,0x1001)->name=="Changed");
    // Fail closed: no mission system, and an implausible order count.
    w.breakGeneration();CHECK(r.read(w.sampler,World::Base).empty());
    w.put<uint64_t>(World::Base+0x7c0aff8,World::System);w.badCount();CHECK(r.read(w.sampler,World::Base).empty());
    if(failures){std::fprintf(stderr,"ordernames: %d failed\n",failures);return 1;}
    std::puts("ordernames: number, category, state/result, the name scan (both encodings, first member), the cache and fail-closed reads hold");
    return 0;
}
