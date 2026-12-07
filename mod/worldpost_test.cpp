// The MULE post reader (worldpost.h) against fake memory: the construction id from the local carrier id, the slot kind,
// the sentinel carrier id, a non-post carrier, a bad slot kind, and the ledger carrier text that never uses the local id.
#include "worldpost.h"
#include "cargo.h"
#include <cstdio>
#include <cstring>
using namespace mod::worldpost;
namespace discovery=mod::discovery;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"worldpost oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)

struct Memory {
    static constexpr uint64_t Base=0x100000,Manager=Base+0x1000,Vtable=0xabcdef,Item=Base+0x300,ConstManager=Base+0x4000;
    // The construction manager's global sits at image+0x7bf4960, outside the low table: map that window to 0x700000.
    std::vector<uint8_t> bytes=std::vector<uint8_t>(0x1000000);
    static uint64_t off(uint64_t a){const uint64_t o=a-Base;return o>=0x7bf0000&&o<0x7c20000?o-0x7bf0000+0x700000:o;}
    std::vector<std::pair<uint64_t,size_t>> denied;
    discovery::Sampler s{[this](uint64_t a,void* out,size_t n){
        if(a<Base)return false;
        const uint64_t o=off(a);if(o>bytes.size()||n>bytes.size()-o)return false;
        for(auto [b,size]:denied)if(a<b+size&&b<a+n)return false;
        std::memcpy(out,bytes.data()+o,n);return true;},Base};
    Memory(){put(Manager,Vtable);}
    template<class T> void put(uint64_t a,T v){std::memcpy(bytes.data()+off(a),&v,sizeof v);}
    template<class T> T get(uint64_t a){T v;std::memcpy(&v,bytes.data()+off(a),sizeof v);return v;}
    static uint64_t rec(unsigned i){return Manager+0x20+0x240ull*i;}
    static uint64_t object(uint32_t index){return ConstManager+ArrayBase+uint64_t(index)*Stride;}
    void wire(){put(Base+mod::game::DSConstructionPointManager::Slot,ConstManager);}
    void cargo(unsigned i,uint32_t hash,uint8_t carrier,uint32_t carrierId,uint64_t slotPtr=0){
        auto a=rec(i);put(a+0x28,Item);put(a+0x18,uint64_t(0x1000+i));put(a+0x20,uint8_t(7));put(a+0x21,uint8_t(2));put(a+0xc8,hash);
        put(a+0x80,carrier);put(a+0x84,carrierId);if(slotPtr)put(a+0x90,slotPtr);}
    void construction(uint32_t index,uint32_t id){put(object(index)+0x30,id);}
    void slot(uint64_t ptr,uint8_t kind){put(ptr+1,kind);}
};
static std::vector<mod::cargo::Record> records(Memory& m){return mod::cargo::readRecords(m.s,Memory::Manager,Memory::Vtable,mod::cargo::MaxRecords);}
static mod::cargo::Record* find(std::vector<mod::cargo::Record>& rs,unsigned index){for(auto& r:rs)if(r.index==index)return &r;return nullptr;}

static void resolution(){
    Memory m;m.wire();
    const uint64_t slotA=Memory::Base+0x8000,slotB=Memory::Base+0x9000,slotBad=Memory::Base+0xa000;
    m.construction(0x105,4242);m.construction(0x106,4243);
    m.slot(slotA,SlotPrivate);m.slot(slotB,SlotPublic);m.slot(slotBad,5);
    m.cargo(1,0x11,CarrierMulePost,0x105,slotA);
    m.cargo(2,0x22,CarrierMulePost,0x106,slotB);
    m.cargo(3,0x33,CarrierMulePost,0x107,slotBad);     // no construction object there
    m.cargo(4,0x44,3,0x105,slotA);                     // a truck carrier: not a post
    m.cargo(5,0x55,CarrierMulePost,CarrierIdNone,slotA);   // no carrier
    auto rs=records(m);
    std::string why;const size_t n=annotate(m.s,rs,&why);
    CHECK(n==2&&why.empty());
    auto a=find(rs,1),b=find(rs,2),c=find(rs,3),d=find(rs,4),e=find(rs,5);
    CHECK(a&&a->postConstruction==4242&&a->postSlot==SlotPrivate);
    CHECK(b&&b->postConstruction==4243&&b->postSlot==SlotPublic);
    CHECK(c&&c->postConstruction==0&&c->postSlot==0);
    CHECK(d&&d->postConstruction==0&&d->carrier==3);
    CHECK(e&&e->postConstruction==0);
    // The holder text: construction id and slot, never the local carrier id, and two slots of one post differ.
    CHECK(carrier(*a)=="post-4242-19"&&carrier(*b)=="post-4243-20"&&carrier(*a)!=carrier(*b));
    CHECK(carrier(*c).empty());
    // Already named records are not read again.
    CHECK(annotate(m.s,rs,nullptr)==0);
}
static void badSlot(){
    // The construction is known but the carrier slot is not one of 19/20/22: the id is used, the slot kind stays unknown.
    Memory m;m.wire();const uint64_t slot=Memory::Base+0x8000;
    m.slot(slot,5);m.construction(0x200,777);m.cargo(1,1,CarrierMulePost,0x200,slot);
    auto rs=records(m);annotate(m.s,rs,nullptr);
    CHECK(rs[0].postConstruction==777&&rs[0].postSlot==0&&carrier(rs[0])=="post-777-0");
}
static void sentinel(){
    // +0x84 == 0x1fffff means "on no carrier": index 8191 must never be taken for a post, even if that slot holds data.
    Memory m;m.wire();const uint64_t slot=Memory::Base+0x8000;m.slot(slot,SlotPrivate);
    m.put(Memory::object(0x1fff)+0x30,uint32_t(9999));
    m.cargo(1,1,CarrierMulePost,CarrierIdNone,slot);
    auto rs=records(m);annotate(m.s,rs,nullptr);
    CHECK(rs[0].postConstruction==0);
}
static void idOffset(){
    // The construction id is at object +0x30; +0x18 is not it.
    Memory m;m.wire();const uint64_t slot=Memory::Base+0x8000;m.slot(slot,SlotPrivate);
    m.construction(0x105,4242);m.put(Memory::object(0x105)+0x18,uint32_t(9999));
    m.cargo(1,1,CarrierMulePost,0x105,slot);
    auto rs=records(m);annotate(m.s,rs,nullptr);
    CHECK(rs[0].postConstruction==4242);
}
static void refusals(){
    // No construction manager: nothing is named and the caller is told why.
    Memory m;const uint64_t slot=Memory::Base+0x8000;m.slot(slot,SlotPrivate);m.cargo(1,1,CarrierMulePost,0x105,slot);
    auto rs=records(m);std::string why;CHECK(annotate(m.s,rs,&why)==0&&!why.empty()&&rs[0].postConstruction==0);
    // No post records at all: no manager read is needed.
    Memory k;auto none=records(k);CHECK(annotate(k.s,none,nullptr)==0);
    // A record with no construction named says so with an empty carrier.
    mod::cargo::Record r;CHECK(carrier(r).empty());
}
int main(){
    resolution();badSlot();sentinel();idOffset();refusals();
    if(failures){std::fprintf(stderr,"%u worldpost oracle failures\n",failures);return 1;}
    std::puts("worldpost tests passed");return 0;
}
