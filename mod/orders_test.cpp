#include "orders.h"
#include "fakexbox.h"
#include <cstdio>
#include <cstring>
#include <string>
#include "../common/test_support.h"
using namespace mod::orders;

static Order order(uint64_t id,uint16_t state,uint8_t result=1,uint8_t detail=2){Order o;o.id=id;o.state=state;o.result=result;o.detail=detail;return o;}

// A fake image: the mission system with static order records, their resources (a delivery order with two delivery
// points, a main order whose points array is empty, a collection, one with a bad vtable), the function's first bytes.
struct World {
    static constexpr uint64_t Base=0x140000000ull,Heap=0x200000000ull,Globals=Base+0x7c00000,Code=Base+0x333d000,Vt=Base+0x3e00000;
    std::vector<uint8_t> globals=std::vector<uint8_t>(0x10000),code=std::vector<uint8_t>(0x1000),vt=std::vector<uint8_t>(0x10000),heap=std::vector<uint8_t>(0x10000);
    mod::discovery::Sampler sampler{[this](uint64_t a,void* p,size_t n){
        auto in=[&](uint64_t b,std::vector<uint8_t>& m){if(a<b||a-b>m.size()||n>m.size()-(a-b))return false;std::memcpy(p,m.data()+(a-b),n);return true;};
        return in(Globals,globals)||in(Code,code)||in(Vt,vt)||in(Heap,heap);},Base};
    template<class T> void put(uint64_t a,T v){
        auto at=[&](std::vector<uint8_t>& m,uint64_t b){std::memcpy(m.data()+(a-b),&v,sizeof v);};
        if(a>=Heap)at(heap,Heap);else if(a>=Globals)at(globals,Globals);else if(a>=Vt)at(vt,Vt);else at(code,Code);}
    static constexpr uint64_t System=Heap+0x100,List=Heap+0x400,Records=Heap+0x800;
    static uint64_t resource(int i){return Heap+0x2000+uint64_t(i)*0x200;}
    static uint64_t point(int i){return Heap+0x6000+uint64_t(i)*0x100;}
    static constexpr uint64_t DeliveryVt=Vt+0x1000,ExVt=Vt+0x2000,PointVt=Vt+0x3000;
    void order(int i,uint64_t id,uint16_t state,uint8_t detail,uint32_t no,uint64_t vtable){
        uint64_t rec=Records+uint64_t(i)*0xa0,r=resource(i);
        put<uint64_t>(rec,r);put<uint16_t>(rec+0x2c,state);put<uint8_t>(rec+0x2a,2);put<uint64_t>(rec+0x38,id);
        put<uint64_t>(r,vtable);put<uint32_t>(r+0x40,no);put<uint8_t>(r+0x46,detail);
    }
    World(){
        code.assign(0x1000,0);const uint8_t bytes[16]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0xfa};
        std::memcpy(code.data()+0x700,bytes,16);
        sampler.sections={{Base+0x1000,0x3d00000,true},{Vt,0x10000,false}};
        put<uint64_t>(Base+0x7c0aff8,System);put<uint64_t>(System+0x108,List);put<int32_t>(List,6);put<uint64_t>(List+8,Records);
        put<uint64_t>(DeliveryVt+0xd0,Base+0x3366180);put<uint64_t>(DeliveryVt+0x1a8,Base+0x18f5a20);
        put<uint64_t>(ExVt+0xd0,Base+0x336b250);put<uint64_t>(ExVt+0x1a8,Base+0x336bd40);
        put<uint64_t>(PointVt+0x80,Base+0x1bffb60);
        order(0,0x372d7,4,2,414,DeliveryVt);           // standard delivery under way: two delivery points
        put<int32_t>(resource(0)+0xc0,2);put<uint64_t>(resource(0)+0xc8,Heap+0x5000);put<uint64_t>(Heap+0x5000,point(0));put<uint64_t>(Heap+0x5008,point(1));
        put<uint64_t>(point(0),PointVt);put<uint64_t>(point(1),PointVt);
        order(1,0x36330,1,2,415,DeliveryVt);           // standard delivery not started: not asked for by "goal 0"
        put<int32_t>(resource(1)+0xc0,1);put<uint64_t>(resource(1)+0xc8,Heap+0x5100);put<uint64_t>(Heap+0x5100,point(0));
        order(2,0x30001,1,0,1,ExVt);                   // main order, not started, no delivery points, an optional goal point
        put<int32_t>(resource(2)+0xd8,0);put<uint64_t>(resource(2)+0x168,point(2));put<uint64_t>(point(2),PointVt);
        order(3,0x30002,1,0,2,ExVt);                   // main order whose optional goal point is gone
        order(4,0x30003,4,1,3,DeliveryVt);             // sub order under way whose first point's vtable is junk
        put<int32_t>(resource(4)+0xc0,1);put<uint64_t>(resource(4)+0xc8,Heap+0x5200);put<uint64_t>(Heap+0x5200,point(3));put<uint64_t>(point(3),Heap+0x7f00);
        put<uint64_t>(Records+5*0xa0+0x38,0x30004);   // an order record without a resource, main category unknown (no resource)
        put<uint16_t>(Records+5*0xa0+0x2c,4);
    }
};

// A fake image for finishOrder: the mission system with its graph manager and unit table, static order records with
// resources and instances, and the four functions' first bytes. The calls are recorded in order.
struct FinishWorld {
    static constexpr uint64_t Base=0x140000000ull,Heap=0x200000000ull,Globals=Base+0x7c00000,Lookup=Base+0x3330000,Graph=Base+0x33a0000;
    std::vector<uint8_t> globals=std::vector<uint8_t>(0x10000),lookup=std::vector<uint8_t>(0x10000),graph=std::vector<uint8_t>(0x20000),heap=std::vector<uint8_t>(0x20000);
    mod::discovery::Sampler sampler{[this](uint64_t a,void* p,size_t n){
        auto in=[&](uint64_t b,std::vector<uint8_t>& m){if(a<b||a-b>m.size()||n>m.size()-(a-b))return false;std::memcpy(p,m.data()+(a-b),n);return true;};
        return in(Globals,globals)||in(Lookup,lookup)||in(Graph,graph)||in(Heap,heap);},Base};
    template<class T> void put(uint64_t a,T v){
        auto at=[&](std::vector<uint8_t>& m,uint64_t b){std::memcpy(m.data()+(a-b),&v,sizeof v);};
        if(a>=Heap)at(heap,Heap);else if(a>=Globals)at(globals,Globals);else if(a>=Graph)at(graph,Graph);else at(lookup,Lookup);}
    template<class T> T get(uint64_t a){T v{};sampler.read(a,&v,sizeof v);return v;}
    static constexpr uint64_t System=Heap+0x100,Graphs=Heap+0x300,Records=Heap+0x800,Units=Heap+0x4000;
    static uint64_t rec(int i){return Records+uint64_t(i)*0xa0;}
    static uint64_t res(int i){return Heap+0x2000+uint64_t(i)*0x200;}
    static uint64_t inst(int i){return Heap+0x3000+uint64_t(i)*0x80;}
    int units=0;
    void order(int i,uint64_t id,uint16_t state,uint8_t category,bool instance=true){
        put<uint64_t>(rec(i),res(i));put<uint64_t>(rec(i)+8,instance?inst(i):0);put<uint16_t>(rec(i)+0x2c,state);put<uint64_t>(rec(i)+0x38,id);
        put<uint8_t>(res(i)+0x46,category);
    }
    void unit(uint64_t id,uint8_t n,uint16_t state){   // a row of the unit table: hash at +0, key at +8, state at +0x18
        uint64_t row=Units+uint64_t(units)*0x38;put<uint32_t>(row,1+units);put<uint64_t>(row+8,id|uint64_t(n)<<48);put<uint16_t>(row+0x18,state);++units;
        put<uint32_t>(Heap+0x3f00+0x14,units);}
    void signatures(){
        const uint8_t a[12]={0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x40,0x48,0x8b},b[12]={0x40,0x53,0x55,0x57,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b},
                      d[16]={0x40,0x53,0x57,0x48,0x83,0xec,0x28,0x48,0x8b,0xfa,0x48,0x8b,0xd9,0x48,0x8b,0x12};
        std::memcpy(lookup.data()+0xb210,a,12);std::memcpy(graph.data()+0x5400,b,12);std::memcpy(graph.data()+0x6ab0,a,12);std::memcpy(graph.data()+0x17700,d,16);}
    FinishWorld(){
        signatures();
        put<uint64_t>(Base+0x7c0aff8,System);put<uint64_t>(System+0x30,Graphs);put<uint64_t>(System+0x18,Heap+0x3f00);put<uint64_t>(Heap+0x3f00+8,Units);
        order(0,0x30001,Progress,0);unit(0x30001,0,Delivered);unit(0x30001,1,Delivered);unit(0x99,0,NotDelivered);   // main order, delivered; another order's row
        order(1,0x30002,Progress,0);unit(0x30002,0,Delivered);unit(0x30002,1,NotDelivered);                            // one unit short
        order(2,0x30003,Progress,1);unit(0x30003,0,Delivered);                                                          // sub order, delivered
        order(3,0x30004,Progress,2);unit(0x30004,0,Delivered);                                                          // standard delivery
        order(4,0x30005,Available,0);unit(0x30005,0,Delivered);                                                         // not started
        order(5,0x30006,Progress,0,false);unit(0x30006,0,Delivered);                                                    // no instance
        order(6,0x30007,Progress,0);                                                                                    // no unit rows
        order(7,0x30008,Progress,0);unit(0x30008,0,Delivered);put<uint16_t>(inst(7)+0x20,2);                           // already marked
        order(8,0x30009,Progress,0);unit(0x30009,0,Delivered);put<uint32_t>(res(8)+0x74,8);                            // resource bit 3: other branch
        order(9,0x3000a,Progress,0);unit(0x3000a,0,Delivered);put<uint32_t>(res(9)+0x74,0x800);                        // the graph decides (bit 11)
        order(10,0x4000000000030000ull|0xb,Progress,0);unit(0x4000000000030000ull|0xb,0,Delivered);                    // dynamic order key
    }
    // The fake game: records every call; the lookup finds a record by id, the mark writes the word, the push keeps the entry.
    std::vector<std::string> calls;std::vector<uint8_t> entry;bool graphAccepts=true,pushOk=true,markOk=true;uint32_t terminal=0;uint8_t actors[16]{};
    mod::orders::FinishCalls fake(){
        mod::orders::FinishCalls c;
        c.record=[this](uint64_t table,uint64_t id)->uint64_t{calls.push_back("record "+std::to_string(table==System+0xa8));for(int i=0;i<11;++i)if(get<uint64_t>(rec(i)+0x38)==id)return rec(i);return 0;};
        c.trigger=[this](uint64_t g,uint64_t,uint32_t t,const void* a){calls.push_back(g==Graphs?"trigger":"trigger wrong graphs");terminal=t;std::memcpy(actors,a,16);};
        c.decides=[this](uint64_t,uint64_t){calls.push_back("decides");return graphAccepts;};
        c.mark=[this](uint64_t at,uint16_t m){calls.push_back("mark");if(!markOk)return false;put<uint16_t>(at,uint16_t(get<uint16_t>(at)|m));return true;};
        c.push=[this](uint64_t sys,const void* e){calls.push_back(sys==System?"push":"push wrong system");entry.assign(static_cast<const uint8_t*>(e),static_cast<const uint8_t*>(e)+0x18);return pushOk;};
        return c;}
};
static constexpr uint64_t Heap0=FinishWorld::Heap+0x600;   // the order list's header
// The shared order and unit tables (Snapshot): one walk for every consumer in FreshMs, a fresh one after it or when a
// caller needs current pointers, and one category cache dropped when the mission system changes.
static void snapshotChecks(){
    World w;unsigned walks=0;
    mod::discovery::Sampler counted{[&](uint64_t a,void* p,size_t n){if(a==World::Base+0x7c0aff8)++walks;return w.sampler.read(a,p,n);},World::Base};
    Snapshot snap;
    auto first=snap.orders(counted,World::Base,1000);CHECK(first.size()==6&&first[0].id==0x372d7&&first[0].state==4&&first[0].detail==2);
    const unsigned once=walks;CHECK(once>=1);
    snap.orders(counted,World::Base,1050);snap.table(counted,World::Base,1199);CHECK(walks==once&&snap.tableReads()==1);
    w.put<uint16_t>(World::Records+0x2c,1);   // the order ends in the game: seen by the next walk, not before
    CHECK(snap.orders(counted,World::Base,1150)[0].state==4);
    CHECK(snap.orders(counted,World::Base,1200)[0].state==1&&snap.tableReads()==2);
    snap.table(counted,World::Base,1210,0);CHECK(snap.tableReads()==3);   // asked for a fresh one
    snap.units(counted,World::Base,1210);snap.units(counted,World::Base,1300);CHECK(snap.unitReads()==1);
    snap.units(counted,World::Base,1410);CHECK(snap.unitReads()==2);
    // The category is cached per order; another mission system (a load) reads it again.
    w.put<uint8_t>(World::resource(0)+0x46,3);CHECK(snap.orders(counted,World::Base,2000)[0].detail==2);
    w.put<uint64_t>(World::Base+0x7c0aff8,World::System+0x40);w.put<uint64_t>(World::System+0x40+0x108,World::List);
    CHECK(snap.orders(counted,World::Base,3000)[0].detail==3);
}
// A story order's unit beyond its own cargo list is no case of it; other kinds of orders and an order without a list keep all.
static void extraChecks(){
    FinishWorld w;const auto read=[&]{auto t=readTable(w.sampler,FinishWorld::Base);auto u=readUnits(w.sampler,FinishWorld::Base);markExtra(w.sampler,t,u);return u;};
    const auto extras=[&](uint64_t id){std::string out;for(auto& u:read())if(u.mission==id)out+=u.extra?'x':'.';return out;};
    const auto list=[&](int i,int32_t count,int32_t capacity){w.put<int32_t>(FinishWorld::res(i)+CargoList,count);w.put<int32_t>(FinishWorld::res(i)+CargoList+4,capacity);};
    w.put<uint64_t>(FinishWorld::System+0x108,Heap0);w.put<int32_t>(Heap0,11);w.put<uint64_t>(Heap0+8,FinishWorld::Records);
    CHECK(extras(0x30001)=="..");                        // no list: as before
    list(0,1,1);list(1,2,2);list(3,1,1);w.unit(0x30004,1,NotDelivered);
    CHECK(extras(0x30001)==".x"&&extras(0x30002)==".."&&extras(0x99)==".");
    CHECK(extras(0x30004)=="..");                        // a standard delivery: another layout at that place
    list(0,1,0);CHECK(extras(0x30001)=="..");            // no list at all: more than its room
    list(0,-1,4);CHECK(extras(0x30001)=="..");
    list(0,65,99);CHECK(cargoCount(w.sampler,FinishWorld::res(0))==0);
    CHECK(cargoCount(w.sampler,0)==0&&cargoCount(w.sampler,0x10)==0);
    // The shared table marks them too, and the finish does not wait for one.
    list(1,1,1);Snapshot snap;const auto& units=snap.units(w.sampler,FinishWorld::Base,1000);bool marked=false;
    for(auto& u:units)if(u.mission==0x30002&&u.unit==1)marked=u.extra;
    CHECK(marked);
    mod::orders::FinishAsk ask;ask.id=0x30002;
    list(1,2,2);CHECK(!finishOrder(w.sampler,FinishWorld::Base,ask,w.fake()).done);
    list(1,1,1);CHECK(finishOrder(w.sampler,FinishWorld::Base,ask,w.fake()).done);
}
int main(){
    snapshotChecks();extraChecks();
    // Units: one that goes from not delivered to delivered in a shared order under way is news, once; the partner's
    // hand-in marks a waiting unit only, and is not sent back.
    { auto unit=[](uint64_t m,uint8_t n,uint16_t st){Unit u;u.mission=m;u.unit=n;u.state=st;u.stateAt=0x1000+n;return u;};
      UnitSync s;std::vector<uint64_t> on{7};
      CHECK(s.observe({unit(7,0,1),unit(7,1,2),unit(9,0,1)},on).empty());
      auto a=s.observe({unit(7,0,2),unit(7,1,2),unit(9,0,2)},on);CHECK(a.size()==1&&a[0].mission==7&&a[0].unit==0);
      CHECK(s.observe({unit(7,0,2),unit(7,1,2)},on).empty());
      std::vector<Unit> v{unit(7,2,1),unit(7,3,2)};
      auto* w=s.wanted(v,7,2);CHECK(w&&w->stateAt==0x1002);CHECK(!s.wanted(v,7,3));CHECK(!s.wanted(v,7,5));CHECK(!s.wanted(v,8,2));
      s.observe(v,on);s.applied(7,2);CHECK(s.observe({unit(7,2,2),unit(7,3,2)},on).empty());
      CHECK(UnitSync::key(0x372d7,3)==0x30000000372d7ull); }
    // The story watch: every change of a main or sub order, and a count of those that were completed.
    { StoryWatch w;CHECK(w.observe({order(30,Progress,2,0),order(1,Progress,2)}).empty());
      auto m=w.observe({order(30,16,Completed,0),order(1,16,Completed)});CHECK(m.size()==1&&m[0].was.state==Progress&&m[0].now.state==16&&w.completed()==1);
      CHECK(w.observe({order(30,16,Completed,0)}).empty());
      auto n=w.observe({order(30,16,Completed,0),order(31,Progress,2,1)});CHECK(n.empty());   // first seen: learnt
      auto k=w.observe({order(30,16,Completed,0),order(31,8,2,1)});CHECK(k.size()==1&&w.completed()==1); }
    // Goal positions (lab verb): the game's function is asked only for orders that pass the checks, only for the orders
    // asked for, and only when its first bytes are the known ones.
    { World w;std::vector<uint64_t> asked;
      mod::orders::GoalCall call=[&](const uint64_t* holder,double* out){
          asked.push_back(*holder);
          if(*holder==World::resource(2)||*holder==World::resource(3))return false;      // no goal delivery point
          out[0]=1000.5+double(*holder&0xff);out[1]=2000;out[2]=-30.25;return true;};
      CHECK(goalSiteOk(w.sampler));
      auto all=readGoals(w.sampler,World::Base,0,call);
      // main orders (0, 2, 3 by detail) and those under way (0, 4, 5): records 0,2,3,4,5; not record 1
      CHECK(all.size()==5&&all[0].id==0x372d7&&all[1].id==0x30001&&all[2].id==0x30002&&all[3].id==0x30003&&all[4].id==0x30004);
      CHECK(all[0].found&&all[0].no==414&&all[0].state==4&&all[0].result==2&&all[0].points==2&&all[0].at[1]==2000&&all[0].at[2]==-30.25);
      CHECK(!all[1].found&&all[1].points==0&&all[1].reason.find("no goal delivery point")!=std::string::npos);
      CHECK(!all[3].found&&all[3].reason.find("vtable")!=std::string::npos);
      CHECK(!all[4].found&&all[4].reason=="order has no resource");
      CHECK(asked.size()==3&&asked[0]==World::resource(0)&&asked[1]==World::resource(2)&&asked[2]==World::resource(3));   // never null, never a junk vtable
      CHECK(goalLine(all[0])=="ORDER goal id 372d7 no 414 state 4 result 2 at 1000.50,2000.00,-30.25 points 2");
      CHECK(goalLine(all[3]).find(" none: ")!=std::string::npos);
      // one id: that order only, also when it is not started; an unknown id says so
      asked.clear();auto one=readGoals(w.sampler,World::Base,0x36330,call);
      CHECK(one.size()==1&&one[0].found&&one[0].state==1&&asked.size()==1&&asked[0]==World::resource(1));
      auto none=readGoals(w.sampler,World::Base,0x999,call);CHECK(none.size()==1&&!none[0].found&&none[0].reason=="no such static order");
      // an unreadable mission system is a reason, not a crash
      World empty;empty.put<uint64_t>(World::Base+0x7c0aff8,uint64_t(0));
      auto gone=readGoals(empty.sampler,World::Base,0,call);CHECK(gone.size()==1&&!gone[0].found&&gone[0].reason=="mission system not readable");
      // different function bytes: refused
      World other;other.code[0x700]=0x90;CHECK(!goalSiteOk(other.sampler)); }

    // Finishing a story order the way the terminal does: the graph event, the instance mark, the completion entry, in that order.
    { FinishWorld w;auto c=w.fake();auto cat=[](const std::vector<std::string>& v){std::string o;for(auto& x:v)o+=(o.empty()?"":",")+x;return o;};
      CHECK(finishSitesOk(w.sampler));
      CHECK(finishAsk(0x372d7).graph&&finishAsk(0x372d7).id==0x372d7&&!finishAsk(1000000000u+0x372d7).graph&&finishAsk(1000000000u+0x372d7).id==0x372d7);
      auto r=finishOrder(w.sampler,FinishWorld::Base,finishAsk(0x30001),c);
      CHECK(r.done&&r.reason.empty());
      CHECK(cat(w.calls)=="record 1,trigger,mark,push");
      CHECK(w.get<uint16_t>(FinishWorld::inst(0)+0x20)==2&&w.terminal==0xffffffffu);
      uint64_t k=0;uint32_t id=0;std::memcpy(&k,w.entry.data(),8);std::memcpy(&id,w.entry.data()+8,4);
      CHECK(w.entry.size()==0x18&&k==0x30001&&id==0xffffffffu&&w.entry[0xc]==2&&w.entry[0x10]==0);
      uint8_t zero[16]{};CHECK(!std::memcmp(w.actors,zero,16));   // an empty actor list
      // the same order again: marked, refused, no second graph event
      w.calls.clear();auto again=finishOrder(w.sampler,FinishWorld::Base,finishAsk(0x30001),c);
      CHECK(!again.done&&again.reason.find("marked already")!=std::string::npos&&cat(w.calls)=="record 1");
      // a sub order too; and without the graph event: mark and entry only
      FinishWorld v;auto cv=v.fake();auto sub=finishOrder(v.sampler,FinishWorld::Base,finishAsk(1000000000u+0x30003),cv);
      CHECK(sub.done&&cat(v.calls)=="record 1,mark,push"); }
    // The refusals: nothing is called beyond the lookup, nothing is marked.
    { struct Case{uint32_t id;const char* why;};
      const Case cases[]={{0x30002,"1 of 2 units are not delivered"},{0x30004,"not a main or sub order"},{0x30005,"not in progress"},{0x30006,"no instance"},{0x30007,"no unit rows"},
                          {0x3000b,"dynamic order key"},{0x30008,"marked already"},{0x30009,"other branch"},{0x77777,"no such order"},{0,"no order id"}};
      for(auto& cs:cases){FinishWorld w;auto c=w.fake();auto r=finishOrder(w.sampler,FinishWorld::Base,{cs.id,true},c);
          bool quiet=true;for(auto& x:w.calls)quiet=quiet&&x.rfind("record",0)==0;
          if(cs.id==0x3000b){FinishWorld x;auto cx=x.fake();r=finishOrder(x.sampler,FinishWorld::Base,{0x4000000000030000ull|0xb,true},cx);quiet=true;for(auto& y:x.calls)quiet=quiet&&y.rfind("record",0)==0;}
          CHECK(!r.done&&r.reason.find(cs.why)!=std::string::npos&&quiet&&w.entry.empty());}
      // the record's id is not the one asked for (a lookup that finds a neighbour)
      FinishWorld w;auto c=w.fake();c.record=[&](uint64_t,uint64_t){return FinishWorld::rec(1);};
      auto r=finishOrder(w.sampler,FinishWorld::Base,{0x30001,true},c);CHECK(!r.done&&r.reason.find("does not carry")!=std::string::npos); }
    // The graph decides (resource bit 11): a declining graph leaves the instance unmarked, the entry is queued as the terminal does.
    { FinishWorld w;w.graphAccepts=false;auto c=w.fake();auto r=finishOrder(w.sampler,FinishWorld::Base,{0x3000a,true},c);
      CHECK(r.done&&w.get<uint16_t>(FinishWorld::inst(9)+0x20)==0&&w.entry.size()==0x18);
      FinishWorld y;y.graphAccepts=true;auto cy=y.fake();auto ry=finishOrder(y.sampler,FinishWorld::Base,{0x3000a,true},cy);
      CHECK(ry.done&&y.get<uint16_t>(FinishWorld::inst(9)+0x20)==2); }
    // For a delivery with no terminal (delivery.h): the entry says a terminal took it, so no results page opens by itself; an order whose
    // own program declines is refused, not queued.
    { FinishWorld w;auto c=w.fake();auto r=finishOrder(w.sampler,FinishWorld::Base,{0x30001,true,true},c);
      CHECK(r.done&&w.entry.size()==0x18&&w.entry[0xc]==2&&w.entry[0x10]==1);
      FinishWorld n;n.graphAccepts=false;auto cn=n.fake();auto rn=finishOrder(n.sampler,FinishWorld::Base,{0x3000a,true,true},cn);
      CHECK(!rn.done&&rn.reason.find("declines")!=std::string::npos&&n.entry.empty()); }
    // Unwritable instance memory or a refused entry is a refusal, not a pretence.
    { FinishWorld w;w.markOk=false;auto c=w.fake();auto r=finishOrder(w.sampler,FinishWorld::Base,{0x30001,true},c);CHECK(!r.done&&w.entry.empty());
      FinishWorld x;x.pushOk=false;auto cx=x.fake();auto rx=finishOrder(x.sampler,FinishWorld::Base,{0x30001,true},cx);CHECK(!rx.done&&rx.reason.find("refused the completion entry")!=std::string::npos); }
    // Different function bytes in any of the four: refused before any call; an unreadable mission system too.
    { for(int site=0;site<4;++site){FinishWorld w;auto c=w.fake();
          std::vector<uint8_t>& m=site==0?w.lookup:w.graph;size_t at=site==0?0xb210:site==1?0x5400:site==2?0x6ab0:0x17700;m[at+1]^=1;
          CHECK(!finishSitesOk(w.sampler));auto r=finishOrder(w.sampler,FinishWorld::Base,{0x30001,true},c);CHECK(!r.done&&w.calls.empty()&&r.reason.find("first bytes")!=std::string::npos);}
      FinishWorld e;e.put<uint64_t>(FinishWorld::Base+0x7c0aff8,uint64_t(0));auto ce=e.fake();auto re=finishOrder(e.sampler,FinishWorld::Base,{0x30001,true},ce);
      CHECK(!re.done&&e.calls.empty()); }
    // The Xbox app's build: its own bytes for the three requests and the finish functions, no goal function (the same three
    // virtual calls made by the mod), no graph-event functions (the graph event is refused, "no graph event" is not).
    { using mod::fakexbox::Image;
      { Image img;img.put(requestSites());CHECK(requestSitesWhy(img.sampler).empty());
        for(const auto& p:requestSites()){Image bad;bad.put(requestSites());bad.mem[bad.build(p.rva)]^=1;CHECK(!requestSitesWhy(bad.sampler).empty());}
        // the pinned build's bytes are not the Xbox build's: start and fail differ
        Image pinnedBytes;pinnedBytes.put(requestSites());pinnedBytes.bytes(pinnedBytes.build(0x33b80a0),requestSites()[0].bytes);CHECK(!requestSitesWhy(pinnedBytes.sampler).empty()); }
      { Image img;for(const auto& p:xboxGoalInline())img.bytes(p.at.rva,p.bytes);
        CHECK(goalSiteOk(img.sampler));
        Image bad;for(const auto& p:xboxGoalInline())bad.bytes(p.at.rva,p.bytes);bad.mem[xboxGoalInline()[0].at.rva+14]^=1;CHECK(!goalSiteOk(bad.sampler));
        Image none;CHECK(!goalSiteOk(none.sampler)); }
      { Image img;img.put(finishSites(false));
        CHECK(finishSitesOk(img.sampler)&&!finishGraphOk(img.sampler));
        const uint64_t table=img.sampler.base.address()+0x100000+0xa8;
        CHECK(recordArgument(img.sampler,table)==table-0xa8);                      // the mission system itself
        mod::orders::FinishCalls none;none.record=[](uint64_t,uint64_t){return uint64_t(0);};
        auto r=finishOrder(img.sampler,img.sampler.base,{0x30001,true},none);CHECK(!r.done&&r.reason.find("no graph event")!=std::string::npos);
        auto q=finishOrder(img.sampler,img.sampler.base,{0x30001,false},none);CHECK(q.reason.find("no graph event")==std::string::npos);
        for(const auto& p:finishSites(false)){Image bad;bad.put(finishSites(false));bad.mem[bad.build(p.rva)]^=1;CHECK(!finishSitesOk(bad.sampler));} }
      { World w;const uint64_t table=World::Base+0x100+0xa8;CHECK(recordArgument(w.sampler,table)==table); }   // the pinned build: the table
      // goalByVirtuals: +0xd0 first, +0x1a8 when it returns nothing, then +0x80, three doubles
      { std::map<std::pair<uint64_t,uint32_t>,uint64_t> ret;std::vector<std::pair<uint64_t,uint32_t>> asked;
        const double pos[3]={10.5,-20,30.25};
        auto call=[&](uint64_t o,uint32_t slot){asked.push_back({o,slot});auto it=ret.find({o,slot});return it==ret.end()?uint64_t(0):it->second;};
        auto read=[&](uint64_t at,void* to,size_t n){if(at!=0x7000||n!=sizeof pos)return false;std::memcpy(to,pos,n);return true;};
        const uint64_t object=0x1000,holder=object;double out[3]{};
        ret[{object,0xd0}]=0x2000;ret[{0x2000,0x80}]=0x7000;
        CHECK(goalByVirtuals(&holder,out,call,read)&&out[0]==10.5&&out[1]==-20&&out[2]==30.25&&asked.size()==2&&asked[0].second==0xd0&&asked[1].second==0x80);
        ret.clear();ret[{object,0x1a8}]=0x3000;ret[{0x3000,0x80}]=0x7000;asked.clear();out[0]=0;
        CHECK(goalByVirtuals(&holder,out,call,read)&&out[0]==10.5&&asked.size()==3&&asked[1].second==0x1a8);          // the fallback
        ret.clear();CHECK(!goalByVirtuals(&holder,out,call,read));                                                      // no delivery point at all
        ret[{object,0xd0}]=0x2000;ret[{0x2000,0x80}]=0x7100;CHECK(!goalByVirtuals(&holder,out,call,read));             // unreadable position
        const uint64_t none=0;asked.clear();CHECK(!goalByVirtuals(&none,out,call,read)&&asked.empty()&&!goalByVirtuals(nullptr,out,call,read)); } }
    { // what a hand-in writes into a unit's row, and nothing beside it
      std::array<uint8_t,0x20> row;row.fill(0xaa);markDelivered(row.data(),900.f,400.f);
      uint16_t state=0;uint32_t packed=0;float contents=0,container=0;
      std::memcpy(&state,row.data(),2);std::memcpy(&packed,row.data()+4,4);std::memcpy(&contents,row.data()+0x10,4);std::memcpy(&container,row.data()+0x14,4);
      CHECK(state==Delivered&&packed==0x7fff&&contents==900.f&&container==400.f&&row[0x18]==0);
      for(size_t k:{2,3,8,15,0x19,0x1f})CHECK(row[k]==0xaa); }
    if(!failures)std::puts("order table, unit, story and finish checks passed");
    return failures?1:0;
}
