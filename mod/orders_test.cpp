#include "orders.h"
#include <cstdio>
#include <cstring>
#include <string>
using namespace mod::orders;

static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"order oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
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
int main(){
    // On connecting, every standard order under way is reported; story orders never.
    { Sync s;auto a=s.observe({order(1,Progress,2),order(2,Available),order(3,Progress,2,0),order(4,Progress,2,3)});
      CHECK(a.size()==2&&a[0].id==1&&a[0].what==Start&&a[1].id==4);
      CHECK(s.observe({order(1,Progress,2),order(2,Available),order(3,Progress,2,0),order(4,Progress,2,3)}).empty());
      auto b=s.observe({order(1,Available,Completed),order(2,Progress,2),order(3,Available,Completed,0),order(4,Available,1,3)});
      CHECK(b.size()==3&&b[0].id==1&&b[0].what==Success&&b[1].id==2&&b[1].what==Start&&b[2].id==4&&b[2].what==Fail);
      s.reset();auto c=s.observe({order(2,Progress,2)});CHECK(c.size()==1&&c[0].what==Start); }
    // The partner's change applies only where it fits; what was done for the partner is not sent back, once.
    { Sync s;std::vector<Order> v{order(1,Available),order(2,Progress,2),order(3,Available,1,0)};s.observe(v);
      CHECK(s.wanted(v,{1,Start}));CHECK(!s.wanted(v,{2,Start}));CHECK(!s.wanted(v,{3,Start}));CHECK(!s.wanted(v,{9,Start}));
      CHECK(s.wanted(v,{2,Success}));CHECK(s.wanted(v,{2,Fail}));CHECK(!s.wanted(v,{1,Success}));
      s.applied({1,Start});CHECK(s.observe({order(1,Progress,2),order(2,Progress,2)}).empty());
      s.applied({2,Success});auto d=s.observe({order(1,Available,1),order(2,Available,Completed)});
      CHECK(d.size()==1&&d[0].id==1&&d[0].what==Fail);                               // given up here by the player: news
      auto e=s.observe({order(1,Progress,2),order(2,Available,Completed)});CHECK(e.size()==1&&e[0].what==Start); }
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
    // Story orders (share_story_orders): the host tells, the guest takes, and nothing of the story goes back.
    { Sync host;host.scope.storyOut=true;Sync guest;guest.scope.storyIn=true;
      std::vector<Order> h{order(1,Progress,2),order(30,Progress,2,0),order(31,Available,1,1)},g{order(1,Available),order(30,Available,1,0),order(31,Available,1,1)};
      auto a=host.observe(h);CHECK(a.size()==2&&a[1].id==30&&a[1].what==Start);
      CHECK(guest.observe(g).empty());
      CHECK(guest.wanted(g,{30,Start}));CHECK(!host.wanted(h,{31,Start}));          // a host never takes a story change
      guest.applied({30,Start});g[1]=order(30,Progress,2,0);
      CHECK(guest.observe(g).empty());
      g[1]=order(30,16,Completed,0);g[2]=order(31,Progress,2,1);                     // the guest's own story steps are not news
      CHECK(guest.observe(g).empty());
      h[1]=order(30,16,Completed,0);h[2]=order(31,Progress,2,1);auto b=host.observe(h);
      CHECK(b.size()==2&&b[0].id==30&&b[0].what==Success&&b[1].id==31&&b[1].what==Start);
      CHECK(!guest.wanted(g,{30,Success}));CHECK(!guest.wanted(g,{31,Start}));       // already there: does not apply twice
      h[2]=order(31,64,2,1);CHECK(host.observe(h).empty());                          // a story order leaving for an unknown state is no give-up
      h[2]=order(31,Progress,2,1);host.observe(h);h[2]=order(31,8,2,1);auto c=host.observe(h);CHECK(c.size()==1&&c[0].what==Fail);
      Sync plain;CHECK(!plain.wanted(g,{31,Success}));
      Scope none;none.standard=false;CHECK(!sends(none,order(1,Progress,2))&&!takes(none,order(1,Available))); }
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
    if(!failures)std::puts("order sync checks passed");
    return failures?1:0;
}
