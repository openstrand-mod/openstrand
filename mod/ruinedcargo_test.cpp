// A ruined package of a main order (ruinedcargo.h): which cases the order goes on without, what the hooks tell the game thread, and
// what a terminal gives for them.
#include "ruinedcargo.h"
#include "fakexbox.h"
#include <atomic>
#include <cstdio>
#include <memory>
#include <thread>
#define TEST_LABEL "ruinedcargo"
#include "../common/test_support.h"
using namespace mod::ruinedcargo;
using mod::cargo::Record;
namespace {
Piece piece(uint64_t mission,uint32_t item=0x1234,uint8_t caseType=0){Piece p;p.mission=mission;p.item=item;p.name=item;p.caseType=caseType;return p;}
Record record(uint32_t index,uint64_t mission,float contents,uint8_t where=mod::cargo::OnPorter){
    Record r;r.index=index;r.slot=0x1000+index;r.mission=mission;r.unit=uint8_t(index);r.hash=0x500+index;r.item=0x500+index;r.life[0]=0;r.life[1]=contents;r.amount=1;
    r.state=uint32_t(where)<<8;r.caseType=0;r.position={9,9,9};return r;}
const std::array<double,3> Porter{100,200,30};
std::optional<Wear> fresh(const Record&){return Wear{900,800};}
bool nobody(uint64_t){return false;}
}
int main(){
    {   // when: a terminal's menu is a scene to the game, and that is when the desk is wanted
        const uint64_t Terminal=0x41,Room=uint64_t(1)<<3,Stay=uint64_t(1)<<39;               // TerminalOperation with Cutscene (live 2026-12-28)
        auto m=moment(true,true,false,0);CHECK(m.arm&&!m.desk);
        m=moment(false,true,true,Terminal);CHECK(!m.arm&&m.desk);
        m=moment(false,true,false,0x40);CHECK(!m.arm&&!m.desk);                           // any other scene
        m=moment(false,false,true,Terminal);CHECK(!m.arm&&!m.desk);                       // a load
        m=moment(false,true,true,Terminal|Room);CHECK(!m.desk);m=moment(false,true,true,Terminal|Stay);CHECK(!m.desk);
    }
    constexpr uint32_t Fall=0x1c26f835,Tar=0x4dcd4a9d;
    {   // which cases
        Mains m;CHECK(!m.has(0)&&!m.has(0x92));m.set({0x90,0x92});
        CHECK(m.has(0x90)&&m.has(0x92)&&!m.has(0x91)&&!m.has(0));
        CHECK(kept(piece(0x92),Fall,m)&&kept(piece(0x92),0,m)&&kept(piece(0x92),Tar,m));
        CHECK(!kept(piece(0x91),Fall,m)&&!kept(piece(0),Fall,m));                       // a standard order, a case of no order: as in the game
        CHECK(!kept(piece(0x92),HitVoidout,m));
        CHECK(!kept(piece(0x92,ThermonuclearWeapon),Fall,m)&&!kept(piece(0x92,AntimatterBomb),Fall,m));
        Piece named=piece(0x92);named.name=AntimatterBomb;CHECK(!kept(named,Fall,m));   // by the record's own name too
        CHECK(!kept(piece(0x92,0x1e2e71b4,PersonCase),Fall,m));
        m.set({0x92});CHECK(!m.has(0x90)&&m.has(0x92));m.set({});CHECK(!m.has(0x92));
        std::set<uint64_t> many;for(uint64_t i=1;i<=Mains::Max+5;++i)many.insert(i);
        m.set(many);CHECK(m.has(1)&&m.has(Mains::Max)&&!m.has(Mains::Max+1));           // more than there is room for: the rest as in the game
    }
    {   // what the hooks tell: each case once until it is read, whichever routine; a full table drops
        Told t;CHECK(t.take().empty());
        t.add({0x92,3,false});t.add({0x92,3,false});t.add({0x92,3,true});t.add({0x92,4,true});
        auto e=t.take();REQUIRE(e.size()==2);
        CHECK(e[0].mission==0x92&&e[0].unit==3&&!e[0].destroyed&&e[1].mission==0x92&&e[1].unit==4&&e[1].destroyed);
        CHECK(t.take().empty());t.add({0x92,3,false});CHECK(t.take().size()==1);
        for(unsigned i=0;i<Told::Max+3;++i)t.add({0x100+i,1,false});
        CHECK(t.take().size()==Told::Max&&t.take().empty());
        t.add({0,0,false});CHECK(t.take().size()==1);                                  // nothing about a case reads as an empty place
        std::atomic<bool> go{false};std::vector<std::thread> ts;
        for(int p=0;p<4;++p)ts.emplace_back([&,p]{while(!go)std::this_thread::yield();for(int i=0;i<8;++i)t.add({uint64_t(1+p*8+i),0,false});});
        go=true;for(auto& x:ts)x.join();CHECK(t.take().size()==32);
    }
    {   // at a terminal
        const std::set<uint64_t> mains{0x92};Desk d;
        std::vector<Record> all{record(1,0x92,0),record(2,0x92,450),record(3,0x91,0),record(4,0,0),record(5,0x92,0,mod::cargo::InWorld)};
        CHECK(!d.due(false)&&d.due(true));
        CHECK(d.step(false,all,mains,Porter,nobody,fresh).empty());
        auto g=d.step(true,all,mains,Porter,nobody,fresh);REQUIRE(g.size()==2);
        CHECK(g[0].index==1&&g[0].slot==0x1001&&g[0].name==0x501&&g[0].life[0]==900&&g[0].life[1]==800&&!g[0].bring);
        CHECK(g[1].index==5&&g[1].bring);
        const double dx=g[1].at[0]-Porter[0],dy=g[1].at[1]-Porter[1];CHECK(dx*dx+dy*dy>1&&dx*dx+dy*dy<9&&g[1].at[2]>Porter[2]&&g[1].at[2]<Porter[2]+1);
        CHECK(d.step(true,all,mains,Porter,nobody,fresh).empty());                      // once in a visit, even when the write has not been seen yet
        all.push_back(record(6,0x92,0));g=d.step(true,all,mains,Porter,nobody,fresh);CHECK(g.size()==1&&g[0].index==6);   // one that turns up a moment later
        d.step(false,{},mains,Porter,nobody,fresh);CHECK(d.step(true,all,mains,Porter,nobody,fresh).size()==3);           // the next visit
        for(unsigned i=0;i<Desk::Tries;++i)d.step(true,{},mains,Porter,nobody,fresh);
        CHECK(!d.due(true));CHECK(d.step(true,{record(7,0x92,0)},mains,Porter,nobody,fresh).empty());                     // the menu stays open: no more looks
        d.step(false,{},mains,Porter,nobody,fresh);CHECK(d.due(true));
        CHECK(d.step(true,{record(1,0x92,0)},mains,Porter,[](uint64_t s){return s==0x1001;},fresh).empty());              // a friend's case: in that friend's game
        CHECK(d.step(true,{record(1,0x92,0)},mains,Porter,nullptr,fresh).size()==1);
        Desk e;CHECK(e.step(true,{record(1,0x92,0)},mains,Porter,nobody,[](const Record&){return std::optional<Wear>();}).empty());
        CHECK(e.step(true,{record(1,0x92,0)},mains,Porter,nobody,[](const Record&){return std::optional<Wear>(Wear{900,0});}).empty());   // an unread item: tried again
        CHECK(e.step(true,{record(1,0x92,0)},mains,Porter,nobody,fresh).size()==1);
        auto bomb=record(2,0x92,0);bomb.item=AntimatterBomb;auto person=record(3,0x92,0);person.caseType=PersonCase;auto named=record(4,0x92,0);named.hash=ThermonuclearWeapon;
        CHECK(e.step(true,{bomb,person,named},mains,Porter,nobody,fresh).empty());
        std::vector<Record> nine;for(uint32_t i=1;i<=9;++i)nine.push_back(record(i,0x92,0,mod::cargo::InWorld));
        Desk n;g=n.step(true,nine,mains,Porter,nobody,fresh);REQUIRE(g.size()==9);
        for(size_t i=0;i<9;++i)for(size_t j=0;j<i;++j){const double x=g[i].at[0]-g[j].at[0],y=g[i].at[1]-g[j].at[1];CHECK(x*x+y*y>0.5);}   // none inside another
    }
    {   // the words
        CHECK(ruinedLine()=="The order goes on: any terminal gives you a new package.");
        CHECK(newLine("Gun Parts",false)=="You have a new package: Gun Parts."&&newLine("Gun Parts",true)=="A new package lies next to you: Gun Parts.");
        CHECK(newLine("",true)!=newLine("",false));
    }
    {   // the pins: this game's bytes pass, others are refused; the hook's own bytes are among them
        const auto t=pins();REQUIRE(t.size()==2);
        CHECK(t[0].rva==RuinedRva&&t[1].rva==DestroyRva&&t[0].bytes.size()>9&&t[1].bytes.size()>5);
        for(int i=0;i<5;++i)CHECK(t[0].bytes[i]>=0&&t[1].bytes[i]>=0);
        // The Xbox build: its own two places, and a changed byte at either is refused.
        const auto x=xboxPins();REQUIRE(x.size()==2);
        for(int bad=-1;bad<2;++bad){auto img=std::make_unique<mod::fakexbox::Image>();
            for(size_t i=0;i<x.size();++i){img->bytes(x[i].at.rva,x[i].bytes);if(int(i)==bad)++img->mem[x[i].at.rva+2];}
            CHECK(verify(img->sampler).empty()==(bad<0));}
        for(auto& p:x)for(int i=0;i<5;++i)CHECK(p.bytes[i]>=0);
        CHECK(outOfWorld(OutOfWorld)&&outOfWorld(OutOfArea)&&!outOfWorld(HitVoidout)&&!outOfWorld(0));
        Mains& m=mains();m.set({5});CHECK(mains().has(5));m.set({});
        CHECK(!installed()&&drain().empty());arm(true);arm(false);uninstall();
    }
    if(failures)return 1;
    std::puts("ruinedcargo passed");return 0;
}
