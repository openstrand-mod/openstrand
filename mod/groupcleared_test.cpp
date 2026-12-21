// Cleared areas in group play (groupcleared.h): what a game says, what it writes, what it must not, and the native list's append on fake memory.
#include "groupcleared.h"
#include "bt_layout.h"
#include <cstring>
#include <iostream>
#include "../common/test_support.h"
using namespace mod::groupcleared;
namespace groupevents=mod::groupevents;
namespace C=mod::game::DSCatcherManager;
namespace {
groupevents::Answer answer(std::vector<groupevents::Event> events,bool on=true){groupevents::Answer a;a.read=true;a.on=on;a.events=std::move(events);return a;}
Look look(std::vector<Sphere> spheres,uint64_t world=1,uint32_t area=3){Look l;l.readable=true;l.spheres=std::move(spheres);l.world=world;l.area=area;return l;}
groupevents::Event said(const Sphere& s,uint32_t area=3,int64_t age=0,const char* name="Ann"){auto e=encode(s,area);e.age=age;e.name=name;return e;}
struct Written {std::vector<Sphere> list;bool refuse=false;
    std::function<bool(const Sphere&)> add(){return [this](const Sphere& s){if(refuse)return false;list.push_back(s);return true;};}};
// A catcher manager of fake memory: count, capacity, data pointer at the game's offsets; the data block after it.
struct FakeManager {
    std::vector<uint8_t> mem=std::vector<uint8_t>(0x2000,0);static constexpr uint64_t Base=0x10000,Data=Base+0x800,Grown=Base+0x1000;
    FakeManager(int32_t count,int32_t capacity,uint64_t data=Data){put(C::ClearedCount,count);put(C::ClearedCapacity,capacity);put(C::Cleared,data);}
    template<class T> void put(uint64_t off,T v){std::memcpy(mem.data()+off,&v,sizeof v);}
    template<class T> T get(uint64_t off) const {T v;std::memcpy(&v,mem.data()+off,sizeof v);return v;}
    bool in(uint64_t a,size_t n) const {return a>=Base&&a+n<=Base+mem.size();}
    int grows=0;bool growFails=false,writeFails=false,growStale=false;
    Memory memory(bool withGrow){
        Memory m;
        m.read=[this](uint64_t a,void* p,size_t n){if(!in(a,n))return false;std::memcpy(p,mem.data()+(a-Base),n);return true;};
        m.write=[this](uint64_t a,const void* p,size_t n){if(writeFails||!in(a,n))return false;std::memcpy(mem.data()+(a-Base),p,n);return true;};
        if(withGrow)m.grow=[this](uint64_t list,int32_t count)->uint64_t{++grows;if(growFails)return 0;
            const uint64_t old=get<uint64_t>(C::Cleared);const int32_t n=get<int32_t>(C::ClearedCount);
            if(old)std::memcpy(mem.data()+(Grown-Base),mem.data()+(old-Base),16*size_t(n));
            if(growStale)return Grown;   // a pointer that is not in the list: the grow did not take
            put(C::Cleared,Grown);put(C::ClearedCapacity,count+2+count/8);(void)list;return Grown;};
        return m;}
    Sphere entry(int i,uint64_t data=Data) const {Sphere s;std::memcpy(s.data(),mem.data()+(data-Base)+16*i,16);return s;}
};
}
int main(){try{
    const Sphere area{717.f,252.f,230.f,280.f};
    // The event: stable key, valid payload, round trip.
    {const auto e=encode(area,3);REQUIRE(e.kind=="cleared"&&e.place.size()==3&&e.data.size()==3);
     const auto d=decode(e);REQUIRE(d&&d->area==3&&d->sphere==area);
     REQUIRE(encode(area,3).key==e.key&&encode({717.2f,252.2f,230.f,100.f},3).key==e.key);   // the same territory's sphere is one key, at any moment of its countdown
     REQUIRE(encode(area,4).key!=e.key);
     auto bad=e;bad.data[0]=0;REQUIRE(!decode(bad));bad=e;bad.data[2]=65535;REQUIRE(!decode(bad));bad=e;bad.data[1]=601;REQUIRE(!decode(bad));bad=e;bad.kind="voidout";REQUIRE(!decode(bad));}
    // A new sphere is said once; the list at the start of a world is not news.
    {Group g;g.hear({answer({})},0);
     auto s0=g.step(look({area}),1000,Written{}.add());REQUIRE(s0.say.empty());          // the start: the save's own spheres
     const Sphere other{900.f,300.f,200.f,299.f};
     auto s1=g.step(look({area,other}),2000,Written{}.add());REQUIRE(s1.say.size()==1&&decode(s1.say[0])->sphere==other);
     REQUIRE(g.step(look({area,other}),3000,Written{}.add()).say.empty());               // not again
     REQUIRE(g.step(look({area}),4000,Written{}.add()).say.empty());                     // it ran out: forgotten
     REQUIRE(g.step(look({area,other}),5000,Written{}.add()).say.size()==1);             // a later fight there is news again
     REQUIRE(g.step(look({area,other},2),6000,Written{}.add()).say.empty());             // another world: its list is its own
     }
    // The server rule: nothing is said while it is off, and nothing before the server was heard.
    {Group g;Written w;g.step(look({}),0,w.add());
     auto s=g.step(look({area}),1000,w.add());REQUIRE(s.say.empty());                    // not heard yet
     g.hear({answer({},false)},1500);REQUIRE(g.step(look({area,{1.f,1.f,50.f,200.f}}),2000,w.add()).say.empty());
     g.hear({answer({},true)},2500);REQUIRE(g.step(look({area,{1.f,1.f,50.f,200.f},{2.f,5.f,50.f,200.f}}),3000,w.add()).say.size()==1);}
    // Spheres the mod takes out again (a shown copy sent back) are never said and never written.
    {Group g;Written w;g.hear({answer({})},0);g.step(look({}),0,w.add());
     auto q=look({area});q.quiet=true;REQUIRE(g.step(q,1000,w.add()).say.empty());
     q.spheres={};REQUIRE(g.step(q,2000,w.add()).say.empty());
     // while it is up, an event is held, then written once it is over
     g.hear({answer({said(area)})},2500);REQUIRE(g.step(q,3000,w.add()).added==0&&w.list.empty());
     auto after=look({});REQUIRE(g.step(after,4000,w.add()).added==1&&w.list.size()==1);}
    // A game with no copy of the owner's fight gets the sphere, once, with what is left of its seconds; it does not say it back.
    {Group g;Written w;g.hear({answer({})},0);g.step(look({}),0,w.add());
     g.hear({answer({said(area,3,20)})},1000);
     auto s=g.step(look({}),1000,w.add());REQUIRE(s.added==1&&w.list.size()==1);
     REQUIRE(w.list[0][0]==717.f&&w.list[0][1]==252.f&&w.list[0][2]==230.f&&w.list[0][3]<=261.f&&w.list[0][3]>=259.f);   // 280 - age 20
     REQUIRE(s.names.size()==1&&s.names[0]=="Ann");
     auto written=look(w.list);REQUIRE(g.step(written,2000,w.add()).say.empty()&&w.list.size()==1);
     REQUIRE(g.step(look({}),3000,w.add()).added==0);}                                     // done: not written again even if the list lost it
    // Another map area, a sphere already there, an expired one, an unknown area: nothing is written.
    {Group g;Written w;g.hear({answer({})},0);g.step(look({}),0,w.add());
     g.hear({answer({said(area,5)})},1000);REQUIRE(g.step(look({}),1000,w.add()).added==0);       // area 5, this porter is in 3
     g.hear({answer({said({800.f,100.f,100.f,200.f},3)})},1000);REQUIRE(g.step(look({},1,65535),1100,w.add()).added==0);   // area unknown
     REQUIRE(g.step(look({}),1200,w.add()).added==1);                                            // the area is known again: written
     g.hear({answer({said({50.f,50.f,100.f,100.f},3,98)})},1300);REQUIRE(g.step(look({}),1400,w.add()).added==0);  // 2 s left: expired
     g.hear({answer({said({60.f,60.f,100.f,200.f},3)})},1500);
     REQUIRE(g.step(look({{61.f,59.f,100.f,10.f}}),1600,w.add()).added==0&&w.list.size()==1);}   // within 3 m of one that is there
    // The time since this game read it counts too.
    {Group g;Written w;g.hear({answer({})},0);g.step(look({}),0,w.add());
     g.hear({answer({said(area,3,0)})},1000);auto s=g.step(look({}),101000,w.add());REQUIRE(s.added==1&&w.list[0][3]<=181.f&&w.list[0][3]>=179.f);}
    // A refused write is asked again, a bounded number of times; a copy shown here leaves the write to its own end.
    {Group g;Written w;g.hear({answer({})},0);g.step(look({}),0,w.add());w.refuse=true;
     g.hear({answer({said(area)})},1000);
     for(unsigned i=0;i<MaxTries+3;++i)g.step(look({}),1000+i,w.add());
     w.refuse=false;REQUIRE(g.step(look({}),5000,w.add()).added==0&&w.list.empty());          // given up
     Group h;Written v;h.hear({answer({})},0);h.step(look({}),0,v.add());v.refuse=true;h.hear({answer({said(area)})},1000);
     REQUIRE(h.step(look({}),1100,v.add()).refused==1);v.refuse=false;REQUIRE(h.step(look({}),1200,v.add()).added==1);   // asked again
     Group k;Written x;k.hear({answer({})},0);k.step(look({}),0,x.add());k.hear({answer({said(area)})},1000);
     auto shown=look({});shown.apply=false;REQUIRE(k.step(shown,1100,x.add()).added==0&&x.list.empty());}
    // A new world: what was heard is written into it again.
    {Group g;Written w;g.hear({answer({})},0);g.step(look({},1),0,w.add());g.hear({answer({said(area)})},1000);
     REQUIRE(g.step(look({},1),1100,w.add()).added==1);REQUIRE(g.step(look({},2),1200,w.add()).added==1&&w.list.size()==2);}
    // The native list: room in the array, the entry, then the count; no room is grown through the game's call; nothing else is touched.
    {FakeManager f(1,4);
     const Sphere first{1.f,2.f,3.f,4.f};std::memcpy(f.mem.data()+(FakeManager::Data-FakeManager::Base),first.data(),16);
     REQUIRE(append(f.memory(false),FakeManager::Base,area)==Put::Done);
     REQUIRE(f.get<int32_t>(C::ClearedCount)==2&&f.get<int32_t>(C::ClearedCapacity)==4&&f.entry(0)==first&&f.entry(1)==area&&f.grows==0);}
    {FakeManager f(2,2);REQUIRE(append(f.memory(false),FakeManager::Base,area)==Put::Full&&f.get<int32_t>(C::ClearedCount)==2);}   // no grow call here: said so, nothing written
    {FakeManager f(2,2);const Sphere a{1.f,1.f,1.f,1.f},b{2.f,2.f,2.f,2.f};std::memcpy(f.mem.data()+(FakeManager::Data-FakeManager::Base),a.data(),16);std::memcpy(f.mem.data()+(FakeManager::Data-FakeManager::Base)+16,b.data(),16);
     REQUIRE(append(f.memory(true),FakeManager::Base,area)==Put::Done&&f.grows==1);
     REQUIRE(f.get<int32_t>(C::ClearedCount)==3&&f.get<uint64_t>(C::Cleared)==FakeManager::Grown&&f.entry(0,FakeManager::Grown)==a&&f.entry(1,FakeManager::Grown)==b&&f.entry(2,FakeManager::Grown)==area);}
    {FakeManager f(0,0,0);REQUIRE(append(f.memory(true),FakeManager::Base,area)==Put::Done&&f.get<int32_t>(C::ClearedCount)==1&&f.entry(0,FakeManager::Grown)==area);}   // a list that never held one
    {FakeManager f(0,0,0);f.growFails=true;REQUIRE(append(f.memory(true),FakeManager::Base,area)==Put::GrowFailed&&f.get<int32_t>(C::ClearedCount)==0);}
    {FakeManager f(2,2);f.growStale=true;REQUIRE(append(f.memory(true),FakeManager::Base,area)==Put::GrowFailed&&f.get<int32_t>(C::ClearedCount)==2);}
    {FakeManager f(1,4);f.writeFails=true;REQUIRE(append(f.memory(false),FakeManager::Base,area)==Put::WriteFailed&&f.get<int32_t>(C::ClearedCount)==1);}
    {FakeManager f(-1,4);REQUIRE(append(f.memory(false),FakeManager::Base,area)==Put::Unreadable);}
    {FakeManager f(MostSpheres,4);REQUIRE(append(f.memory(true),FakeManager::Base,area)==Put::Unreadable);}   // a list that long is not read as one
    {FakeManager f(1,4);REQUIRE(append(f.memory(false),0,area)==Put::Unreadable&&append(f.memory(false),0x5,area)==Put::Unreadable);}
    std::cout<<"group cleared areas passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
