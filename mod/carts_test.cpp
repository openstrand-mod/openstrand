#include "carts.h"
#include "gamelayout.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include "fakexbox.h"
#include "../common/test_support.h"
using namespace mod::carts;
namespace layout=mod::game;
int main(){
    // Fake memory: image at 0x100000 (the manager slot at +Manager), heap above it.
    const uint64_t base=0x100000,heap=0x9000000;std::vector<uint8_t> image(layout::DSBaggage2Manager::Slot+16),mem(0x480000);
    auto put=[&](uint64_t a,const void* v,size_t n){if(a>=heap)std::memcpy(&mem[a-heap],v,n);else std::memcpy(&image[a-base],v,n);};
    auto q=[&](uint64_t a,uint64_t v){put(a,&v,8);};auto d=[&](uint64_t a,uint32_t v){put(a,&v,4);};
    mod::discovery::Sampler s{[&](uint64_t a,void* o,size_t n){
        if(a>=heap&&a+n<=heap+mem.size()){std::memcpy(o,&mem[a-heap],n);return true;}
        if(a>=base&&a+n<=base+image.size()){std::memcpy(o,&image[a-base],n);return true;}return false;},base};
    const uint64_t manager=heap+0x10000,list=heap+0x100;
    q(base+layout::DSBaggage2Manager::Slot,manager);q(manager+layout::DSBaggage2Manager::CarrierCount,0);d(manager+layout::DSBaggage2Manager::CarrierCount,4);q(manager+layout::DSBaggage2Manager::Carriers,list);
    // Four carriers: an attached cart, a parked cart, a truck (type 3) and a cart whose entity is something else.
    auto cart=[&](int i,uint32_t type,uint32_t id,uint32_t flags,uint64_t vt,std::array<double,3> at){
        uint64_t c=heap+0x1000+0x400*uint64_t(i),e=heap+0x8000+0x400*uint64_t(i);q(list+8*uint64_t(i),c);
        d(c,type);d(c+CarrierId,id);d(c+CarrierFlags,flags);q(c+CarrierEntity,e+0x20);q(e,vt);put(e+layout::Entity::Position,at.data(),24);
        std::array<float,9> r{0,0,1, 1,0,0, 0,1,0};put(e+layout::Entity::Rotation,r.data(),36);};
    cart(0,2,(9u<<13)|1,0x21,base+layout::DSHoveringCartEntity::Vtable,{102,200,10});
    cart(1,2,(9u<<13)|2,0x20,base+layout::DSHoveringCartEntity::Vtable,{150,200,10});
    cart(2,3,(9u<<13)|3,0x21,base+layout::DSHoveringCartEntity::Vtable,{101,200,10});
    cart(3,2,(9u<<13)|4,0x21,base+0x1234,{101,200,10});
    auto all=read(s,base);
    CHECK(all.size()==2&&all[0].attached&&!all[1].attached&&std::fabs(all[0].position[0]-102)<1e-9);
    // Towed: the attached one only, as an offset in mm; one drawn here for the partner is not sent back.
    auto t=towed(all,{100,200,9.5},{});
    CHECK(t.size()==1&&t[0].offset[0]==2000&&t[0].offset[1]==0&&t[0].offset[2]==500&&t[0].flags==1);
    CHECK(towed(all,{100,200,9.5},{(9u<<13)|1}).empty());
    CHECK(towed(all,{-1000,200,10},{}).empty());   // more than 100 m away: does not fit the wire
    auto back=place(t[0],{10,20,30});CHECK(std::fabs(back.position[0]-12)<1e-9&&std::fabs(back.position[2]-30.5)<1e-9);
    CHECK(std::fabs(back.rotation[2]-1)<1e-3&&std::fabs(back.rotation[3]-1)<1e-3&&std::fabs(back.rotation[7]-1)<1e-3);
    // Nearest first, at most two.
    std::vector<Cart> three(3);for(int i=0;i<3;++i){three[size_t(i)].id=uint32_t(i);three[size_t(i)].attached=true;three[size_t(i)].rotation={1,0,0,0,1,0,0,0,1};three[size_t(i)].position={double(10-3*i),0,0};}
    auto two=towed(three,{0,0,0},{});CHECK(two.size()==2&&two[0].offset[0]==4000&&two[1].offset[0]==7000);
    // Display: one make at a time (the game makes a cart a few frames later), moves once it exists, removes extras,
    // gives up on a cart that never came, clears.
    std::map<uint32_t,int> exists;uint32_t next=100;int made=0,removed=0;
    Api api;api.make=[&](const Place&){++made;return next++;};
    api.move=[&](uint32_t id,const Place&){return exists.count(id)>0;};
    api.remove=[&](uint32_t id){++removed;exists.erase(id);};
    Display shown;Place p;
    shown.show({p,p},api,1000);CHECK(made==1&&shown.count()==1);
    shown.show({p,p},api,1100);CHECK(made==1);                       // the first is not there yet
    exists[100]=1;shown.show({p,p},api,1200);CHECK(made==2&&shown.count()==2);
    shown.show({p,p},api,1200+Display::MakeWaitMs+1);CHECK(removed==1&&made==3&&shown.count()==2);   // 101 never came: removed, asked again
    exists[102]=1;shown.show({p},api,9000);CHECK(shown.count()==1&&removed==2&&shown.ids()==std::set<uint32_t>{100});
    exists.erase(100);shown.show({p},api,9100);CHECK(removed==3&&made==4&&shown.count()==1);   // gone in the game: made again
    {   // Where each was put last, for a rider standing on it (the entity's own pose lags): none before a move is taken.
        Display d;std::map<uint32_t,int> live;Api a2;a2.make=[&](const Place&){return 500u;};a2.move=[&](uint32_t id,const Place&){return live.count(id)>0;};a2.remove=[](uint32_t){};
        Place one,two;one.position={1,2,3};two.position={4,5,6};
        d.show({one},a2,0);CHECK(!d.placed(500));
        live[500]=1;d.show({one},a2,10);d.show({two},a2,20);CHECK(d.placed(500)&&d.placed(500)->position==two.position&&!d.placed(501));}
    shown.clear(api);CHECK(shown.count()==0&&removed==4);
    {   // Another world: the ids are forgotten without removal (the game may give them to other carts there), and the
        // next show makes a new cart instead of moving the old id.
        Display d;std::map<uint32_t,int> live;uint32_t next=700;int made=0,removed=0;
        Api a;a.make=[&](const Place&){++made;return next++;};a.move=[&](uint32_t id,const Place&){return live.count(id)>0;};a.remove=[&](uint32_t){++removed;};
        Place one;d.show({one},a,0);live[700]=1;d.show({one},a,10);CHECK(d.ids()==std::set<uint32_t>{700});
        d.forget();CHECK(d.count()==0&&d.ids().empty()&&removed==0);   // forgotten, not removed
        d.show({one},a,20);CHECK(made==2&&d.count()==1&&d.ids().empty());   // asked for: named once it is there
        live[701]=1;d.show({one},a,30);CHECK(d.ids()==std::set<uint32_t>{701});}
    {   // The carrier table: carts of Floating Carrier records the game made; the one asked for is the new one nearest
        // the place, within ClaimMetres, not there before and not another ask's.
        const uint64_t tab=heap+0x200000;q(manager+CarrierTable,tab);d(manager+CarrierTableCount,5);
        auto rec=[&](unsigned i){return manager+layout::DSBaggage2Manager::Records+layout::DSBaggage2Manager::RecordStride*i;};
        auto entry=[&](int k,uint32_t id,uint64_t record){d(tab+CarrierEntry*uint64_t(k),id);q(tab+CarrierEntry*uint64_t(k)+CarrierEntryRecord,record);};
        auto record=[&](unsigned i,uint32_t hash,std::array<double,3> at){d(rec(i)+layout::DSBaggage2::Hash,hash);put(rec(i)+layout::DSBaggage2::Position,at.data(),24);};
        record(3,FloatingCarrier,{10,0,0});record(4,FloatingCarrier,{11,0,0});record(5,0x1234,{10,0,0});record(6,FloatingCarrier,{30,0,0});
        entry(0,(9u<<13)|11,rec(3));entry(1,(9u<<13)|12,rec(4));entry(2,(9u<<13)|13,rec(5));entry(3,(9u<<13)|14,rec(6));
        entry(4,(9u<<13)|15,rec(4)+8);   // not a record's start
        auto e=table(s,manager);
        CHECK(e.size()==5&&e[0].index==3&&e[1].index==4&&e[0].hash==FloatingCarrier&&e[4].index==-1&&std::fabs(e[0].position[0]-10)<1e-9);
        CHECK(claim(e,{},{},{10,0,0})==((9u<<13)|11));                     // nearest
        CHECK(claim(e,{(9u<<13)|11},{},{10,0,0})==((9u<<13)|12));          // there before
        CHECK(claim(e,{},{(9u<<13)|11,(9u<<13)|12},{10,0,0})==0);          // both claimed; 13 is no carrier; 14 too far
        CHECK(claim(e,{},{},{30,0,0})==((9u<<13)|14));
        CHECK(claim(e,{},{},{50,0,0})==0);
        q(manager+CarrierTable,0);d(manager+CarrierTableCount,0);CHECK(table(s,manager).empty());}
    {   // Tickets: what make answers is not the cart's id; the Display names carts by the game's id once they exist.
        Display d;std::map<uint32_t,uint32_t> made;Api a;
        a.make=[&](const Place&){return 0x80000001u;};a.cart=[&](uint32_t t){return made.count(t)?made[t]:0u;};
        a.move=[&](uint32_t t,const Place&){return made.count(t)>0;};std::vector<uint32_t> gone;a.remove=[&](uint32_t t){gone.push_back(t);};
        Place one;one.position={1,2,3};
        d.show({one},a,0);CHECK(d.count()==1&&d.ids().empty()&&!d.idAt(0));
        made[0x80000001u]=(9u<<13)|7;d.show({one},a,10);
        CHECK(d.ids()==std::set<uint32_t>{(9u<<13)|7}&&d.idAt(0)==((9u<<13)|7)&&d.placed((9u<<13)|7)&&!d.placed(0x80000001u));
        d.clear(a);CHECK(gone==std::vector<uint32_t>{0x80000001u});}   // removed by its ticket
    {   // Frozen while a menu (the cargo menu is BaggageSelect, bit 4; a terminal bit 0) or the pause is up.
        using namespace mod::ui;CHECK(frozen(bit(4))&&frozen(bit(0))&&frozen(bit(2))&&!frozen(0)&&!frozen(bit(22)));
        CHECK(frozen(bit(8))&&frozen(bit(50)));   // a menu still closing: Subspace, StaySubspace
        Hold h;CHECK(!h.held(true,0,100));CHECK(h.held(false,0,200));CHECK(h.held(true,bit(4),1000));
        CHECK(h.held(true,0,1000+Hold::SettleMs-1)&&!h.held(true,0,1000+Hold::SettleMs));
        Absence a;CHECK(!a.keep(true,0)&&a.keep(false,10)&&a.keep(false,10+Absence::AbsentMs-1)&&!a.keep(false,10+Absence::AbsentMs));
        CHECK(!a.keep(true,50000)&&a.keep(false,50001));}   // drawn again: a new absence
    {   // The world a display's ids belong to: a load (every tick of it, and the first tick of the world after), or
        // another porter/actor manager.
        World w;
        CHECK(w.step(0x100,0x500,true));                // the first world: nothing is remembered yet
        CHECK(!w.step(0x100,0x500,true));
        CHECK(w.step(0,0,false));                       // a load begins: the ids were the old world's
        CHECK(w.step(0,0,false));                       // still loading: anything made meanwhile goes too
        CHECK(w.step(0x100,0x500,true));                // the first tick of the world after the load
        CHECK(!w.step(0x100,0x500,true));
        CHECK(w.step(0x200,0x500,true));                // another porter
        CHECK(w.step(0x200,0x600,true));}               // another actor manager
    {   // a porter who tows nothing is searched for carriers four times a second, one who tows every tick
        ScanGate g;CHECK(g.due(1000));g.found(false);CHECK(!g.due(1050)&&!g.due(1249)&&g.due(1250));
        g.found(true);CHECK(g.due(1300)&&g.due(1350));g.found(false);CHECK(!g.due(1400)&&g.due(1600));}
    {   // the send's head, per build: the pinned build's bytes are not what the Xbox build holds there
        namespace fx=mod::fakexbox;
        const std::vector<int16_t> steam{0x4c,0x8b,0xdc,0x53,0x55,0x57,0x48,0x83};
        const std::vector<int16_t> xbox{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x40};
        auto sites=[]{return std::vector<fx::Site>{{mod::carts::SendRva,0x23ad810,0x40}};};
        {fx::Image im(sites());im.bytes(0x23ad810,xbox);CHECK(mod::carts::sendOk(im.sampler));}
        {fx::Image im(sites());im.bytes(0x23ad810,steam);CHECK(!mod::carts::sendOk(im.sampler));}
        {fx::Image im(sites());im.bytes(0x23ad810,xbox);im.mem[0x23ad810+17]^=1;CHECK(!mod::carts::sendOk(im.sampler));}
    }
    if(!failures)std::puts("carts read, towed, place and display checks passed");
    return failures?1:0;
}
