// The MULE post reader (worldpost.h) against fake memory: the construction id from the local carrier id, the slot kind,
// the sentinel carrier id, a non-post carrier, a bad slot kind, and the ledger carrier text that never uses the local id.
#include "worldpost.h"
#include "cargo.h"
#include <cstdio>
#include <cstring>
#include "../common/test_support.h"
using namespace mod::worldpost;
namespace discovery=mod::discovery;

struct Memory : testsup::FlatMemory {
    static constexpr uint64_t Base=0x100000,Manager=Base+0x1000,Vtable=0xabcdef,Item=Base+0x300,ConstManager=Base+0x4000;
    // The construction manager's global sits at image+0x7bf4960, outside the low table: map that window to 0x700000.
    discovery::Sampler s{reader(),Base};
    Memory():FlatMemory(Base,0x1000000){window(0x7bf0000,0x7c20000,0x700000);put(Manager,Vtable);}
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
// The MULE posts standing in this game: objects of the construction manager's list whose carrier is of type 9, with their id
// and place; other constructions (a postbox, type 6) and unreadable or empty entries are left out.
static void points(){
    Memory m;m.wire();
    const uint64_t list=Memory::Base+0x20000,post=Memory::Base+0x21000,box=Memory::Base+0x22000,blank=Memory::Base+0x23000;
    const uint64_t postCarrier=Memory::Base+0x24000,boxCarrier=Memory::Base+0x25000;
    m.put(Memory::ConstManager+mod::game::DSConstructionPointManager::ObjectCount,int32_t(4));
    m.put(Memory::ConstManager+mod::game::DSConstructionPointManager::Objects,list);
    m.put(list,post);m.put(list+8,box);m.put(list+16,uint64_t(0));m.put(list+24,blank);
    m.put(post+ConstructionIdAt,uint32_t(562));m.put(post+ObjectPlaceAt,1452.5);m.put(post+ObjectPlaceAt+8,209.0);m.put(post+ObjectPlaceAt+16,133.75);
    m.put(post+ObjectCarrierAt,postCarrier);m.put(postCarrier,uint8_t(CarrierMulePost));
    m.put(box+ConstructionIdAt,uint32_t(77));m.put(box+ObjectCarrierAt,boxCarrier);m.put(boxCarrier,uint8_t(6));
    m.put(blank+ConstructionIdAt,uint32_t(78));   // no carrier: a structure that holds no cargo
    std::string why;auto ps=mod::worldpost::points(m.s,&why);
    CHECK(why.empty()&&ps.size()==1&&ps[0].construction==562&&ps[0].at[0]==1452.5&&ps[0].at[1]==209.0&&ps[0].at[2]==133.75);
    Memory none;CHECK(mod::worldpost::points(none.s,&why).empty()&&!why.empty());   // no manager
}
// Into a post with the game's calls (faked: the remove detaches, the add attaches only a detached or lying record, or refuses).
static void placing(){
    Memory m;m.wire();
    const uint64_t postCarrier=Memory::Base+0x30000,slots=Memory::Base+0x31000,priv=Memory::Base+0x32000,pub=Memory::Base+0x33000;
    const uint64_t muleCarrier=Memory::Base+0x34000,pack=Memory::Base+0x35000;
    m.put(postCarrier,uint8_t(CarrierMulePost));m.put(postCarrier+0x10,int32_t(2));m.put(postCarrier+0x18,slots);m.put(slots,pub);m.put(slots+8,priv);
    m.put(pub+1,SlotPublic);m.put(priv+1,SlotPrivate);m.put(pack+1,uint8_t(24));m.put(pack+0x28,muleCarrier);
    Point post;post.construction=562;post.carrier=postCarrier;
    bool refuse=false;std::vector<std::string> calls;
    Calls c;
    c.remove=[&](uint64_t carrier,uint64_t record,uint8_t kind){calls.push_back("remove "+std::to_string(carrier==muleCarrier)+" "+std::to_string(kind));m.put(record+0x21,uint8_t(8));m.put(record+0x90,uint64_t(0));};
    c.add=[&](uint64_t carrier,uint8_t kind,uint64_t record){calls.push_back("add "+std::to_string(carrier==postCarrier)+" "+std::to_string(kind));
        if(m.get<uint8_t>(record+0x21)==2)return false;   // still on a carrier: the game's add does not take it
        if(carrier==postCarrier&&refuse)return false;
        m.put(record+0x21,uint8_t(2));m.put(record+0x80,uint8_t(carrier==postCarrier?9:8));m.put(record+0x90,carrier==postCarrier?(kind==SlotPrivate?priv:pub):pack);return true;};
    auto onMule=[&](unsigned i){m.cargo(i,0x77,8,0x42,pack);};
    onMule(1);
    CHECK(place(m.s,Memory::Manager,1,0x1001,post,SlotPrivate,c).empty());
    CHECK(m.get<uint8_t>(Memory::rec(1)+0x21)==2&&m.get<uint8_t>(Memory::rec(1)+0x80)==9&&m.get<uint64_t>(Memory::rec(1)+0x90)==priv);
    CHECK(calls==std::vector<std::string>({"remove 1 24","add 1 19"}));
    calls.clear();CHECK(place(m.s,Memory::Manager,1,0x1001,post,SlotPrivate,c).empty()&&calls.empty());   // already there: nothing
    // Lying in the world: only the add.
    m.cargo(2,0x77,0,0);m.put(Memory::rec(2)+0x21,uint8_t(1));calls.clear();
    CHECK(place(m.s,Memory::Manager,2,0x1002,post,SlotPublic,c).empty()&&calls==std::vector<std::string>({"add 1 20"})&&m.get<uint64_t>(Memory::rec(2)+0x90)==pub);
    // The post's add refuses: back on the MULE where it was.
    onMule(3);refuse=true;calls.clear();
    const auto why=place(m.s,Memory::Manager,3,0x1003,post,SlotPrivate,c);
    CHECK(!why.empty()&&m.get<uint8_t>(Memory::rec(3)+0x21)==2&&m.get<uint64_t>(Memory::rec(3)+0x90)==pack&&calls.size()==3);
    refuse=false;
    // Another record in that slot now, a post without that slot, no calls: nothing moves.
    onMule(4);calls.clear();
    CHECK(!place(m.s,Memory::Manager,4,0x9999,post,SlotPrivate,c).empty()&&!place(m.s,Memory::Manager,4,0x1004,post,SlotSupply,c).empty()&&calls.empty());
    CHECK(!place(m.s,Memory::Manager,4,0x1004,post,SlotPrivate,Calls{}).empty()&&m.get<uint64_t>(Memory::rec(4)+0x90)==pack);
    uint32_t id=0;uint8_t kind=0;
    CHECK(parse("post-562-19",id,kind)&&id==562&&kind==19);
    CHECK(!parse("post-562",id,kind)&&!parse("post--19",id,kind)&&!parse("locker",id,kind)&&!parse("post-0-19",id,kind)&&!parse("post-5-300",id,kind)&&!parse("post-5x-19",id,kind));
}
int main(){points();placing();
    resolution();badSlot();sentinel();idOffset();refusals();
    if(failures){std::fprintf(stderr,"%u worldpost oracle failures\n",failures);return 1;}
    std::puts("worldpost tests passed");return 0;
}
