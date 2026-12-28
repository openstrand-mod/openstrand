// One hand-in for the group (onehandin.h): two and more games played against each other through what they say. Every
// protection has a MUTANT_ONEHANDIN_* build of onehandin.cpp that must fail it.
#include "onehandin.h"
#include "../common/test_support.h"
using namespace mod::onehandin;
namespace net=mod::facilitynet;
namespace {
constexpr uint64_t Quiet=144,Scenes=80;
struct Game {
    Core core;View v;
    Game(){v.on=v.connected=v.known=v.calm=true;v.now=1000000;
        for(uint64_t m:{Quiet,Scenes}){Order o;o.running=true;o.facility=m==Quiet?202:106;o.limit=NoLimit;o.name=m==Quiet?"Smoke":"Morphine";v.orders[m]=o;}
        v.facilities={{106,{net::NotConnected,0}},{202,{net::NotConnected,0}}};}
    Step go(uint64_t ms=250){v.now+=ms;auto s=core.step(v);for(auto& r:s.raise){if(r.limit)v.orders[r.mission].limit=r.limit;if(r.state)v.facilities[r.unit].state=r.state;if(r.level)v.facilities[r.unit].level=r.level;}return s;}
    // Everything that comes out over some seconds.
    Step run(uint64_t ms){Step all;
        for(uint64_t t=0;t<ms;t+=250){
            auto s=go();
            for(auto& e:s.say)all.say.push_back(e);
            for(auto& r:s.raise)all.raise.push_back(r);
            for(auto& l:s.tell)all.tell.push_back(l);
            if(s.finish){CHECK(!all.finish);all.finish=s.finish;}}
        return all;}
    void complete(uint64_t m){v.orders[m].running=false;v.orders[m].completed=true;}
};
std::vector<mod::groupevents::Event> from(const Step& s,const char* name){auto e=s.say;for(auto& x:e)x.name=name;return e;}
mod::groupevents::Event done(uint64_t m,std::vector<double> data,const char* by="Anna"){mod::groupevents::Event e;e.kind=EventKind;e.key=int64_t(m);e.value=1;e.data=std::move(data);e.name=by;return e;}
}
int main(){
    for(auto m:quietOrders())CHECK(quiet(m));
    CHECK(!quiet(0)&&!quiet(Scenes)&&!quiet(999999));
    // Anna hands it in: said once, after the terminal's scenes, with the state the scenes gave the facility
    { Game a,b;a.run(1000);b.run(1000);
      a.v.calm=false;a.complete(Quiet);CHECK(a.run(EarlyMs-500).say.empty());
      // They stay in the terminal: the order is said, its place follows. Bob's is finished meanwhile, the shelter left as it is
      auto early=a.run(20000);CHECK(early.say.size()==1&&early.say[0].key==int64_t(Quiet)&&early.say[0].data.empty());
      { Game c;c.run(1000);c.core.hear(from(early,"Anna"));auto s=c.run(6000);CHECK(s.finish&&*s.finish==Quiet);c.complete(Quiet);c.core.finished(Quiet,true,c.v.now);
        s=c.run(10000);CHECK(s.raise.empty()&&s.tell.size()==1);
        c.core.hear({done(Quiet,{202,2,0})});s=c.run(10000);CHECK(s.raise.size()==1&&s.raise[0].state==net::Bridges&&s.tell.empty()&&!s.finish); }
      a.v.facilities[202].state=net::Bridges;a.v.calm=true;
      auto said=a.run(10000);CHECK(said.say.size()==1&&said.say[0].key==int64_t(Quiet)&&said.say[0].data==(std::vector<double>{202,net::Bridges,0})&&said.tell.empty()&&!said.finish);
      CHECK(a.run(10000).say.empty());
      // Bob's game finishes it, connects the shelter and says so to Bob, not to the others
      b.core.hear(from(said,"Anna"));auto s=b.run(6000);CHECK(s.finish&&*s.finish==Quiet&&s.raise.empty()&&s.tell.empty());
      b.complete(Quiet);b.core.finished(Quiet,true,b.v.now);
      s=b.run(10000);CHECK(s.say.empty()&&!s.finish&&s.raise.size()==1&&s.raise[0].unit==202&&s.raise[0].state==net::Bridges);
      CHECK(s.tell.size()==1&&s.tell[0].line==Line::FinishedBy&&s.tell[0].by=="Anna"&&s.tell[0].order=="Smoke");
      b.core.hear(from(said,"Anna"));s=b.run(10000);CHECK(!s.finish&&s.raise.empty()&&s.tell.empty()&&s.say.empty()); }
    // Anna's game ended before the place was said: the server has the order alone, the next session says the rest, once
    { Game a;a.complete(Quiet);a.v.facilities[202].state=net::Uca;a.run(1000);auto mine=done(Quiet,{});mine.own=true;a.core.hear({mine});CHECK(a.core.asks(Quiet));
      auto s=a.run(10000);CHECK(s.say.size()==1&&s.say[0].value==1&&s.say[0].data==(std::vector<double>{202,3,0})&&s.tell.empty()&&!s.finish);
      mine.data={202,3,0};a.core.hear({mine});CHECK(a.run(10000).say.empty()&&!a.core.asks(Quiet));
      Game b;b.run(1000);auto open=done(Quiet,{});open.own=true;b.core.hear({open});s=b.run(10000);CHECK(s.say.size()==1&&!s.say[0].value); }   // open again: taken back, no place
    // An order with no single place: said once, early or not
    { Game a;a.v.orders[Quiet].facility=-1;a.run(1000);a.v.calm=false;a.complete(Quiet);auto s=a.run(10000);CHECK(s.say.size()==1);a.v.calm=true;CHECK(a.run(10000).say.empty()); }
    // Not while something is in the way, and not in the first moment after it
    { Game b;b.run(1000);b.v.calm=false;b.core.hear({done(Quiet,{202,2,0})});CHECK(!b.run(30000).finish);
      b.v.calm=true;CHECK(!b.run(CalmMs-500).finish);CHECK(b.run(2000).finish); }
    // An order with scenes waits for the player at the terminal, and so does every order of a player who wants that
    { Game b;b.run(1000);b.core.hear({done(Scenes,{106,3,0})});auto s=b.run(20000);
      CHECK(!s.finish&&s.raise.empty()&&s.tell.size()==1&&s.tell[0].line==Line::HandInYourself&&b.core.waiting().count(Scenes));
      b.complete(Scenes);b.v.facilities[106].state=3;s=b.run(10000);CHECK(b.core.waiting().empty()&&s.raise.empty()&&s.say.size()==1); }
    { Game b;b.v.myself=true;b.run(1000);b.core.hear({done(Quiet,{202,2,0})});auto s=b.run(20000);CHECK(!s.finish&&s.tell.size()==1&&b.core.waiting().count(Quiet)); }
    // The chain refused: tried again later, then left to the player
    { Game b;b.run(1000);b.core.hear({done(Quiet,{202,2,0})});unsigned tries=0;Step last;
      for(int i=0;i<40;++i){auto s=b.run(5000);if(s.finish){++tries;b.core.finished(Quiet,false,b.v.now);}if(!s.tell.empty())last=s;}
      CHECK(tries==Tries&&last.tell.size()==1&&last.tell[0].line==Line::CouldNot&&b.v.facilities[202].state==net::NotConnected); }
    // Orders this game does not have are left alone; the rule off or no server: nothing happens
    { Game b;b.v.orders.erase(Quiet);b.run(1000);b.core.hear({done(Quiet,{202,2,0})});auto s=b.run(20000);CHECK(!s.finish&&s.raise.empty()&&s.tell.empty()); }
    for(int k=0;k<2;++k){Game b;(k?b.v.on:b.v.connected)=false;b.run(1000);b.core.hear({done(Quiet,{202,2,0})});b.complete(Scenes);auto s=b.run(20000);CHECK(!s.finish&&s.say.empty()&&s.tell.empty()); }
    // Finished here and the shelter not raised (the game was closed in between): caught up, and never lowered
    { Game b;b.complete(Quiet);b.run(1000);b.core.hear({done(Quiet,{202,2,0})});auto s=b.run(5000);CHECK(s.raise.size()==1&&s.say.empty());
      b.v.facilities[202].state=net::Uca;CHECK(b.run(60000).raise.empty()); }
    // Its bandwidth: this player's own stars there, once it is connected; never lowered, and nothing without stars
    { Game b;b.complete(Quiet);b.v.orders[Quiet].stars=1;b.run(1000);b.core.hear({done(Quiet,{202,2,0})});auto s=b.run(5000);
      CHECK(s.raise.size()==2&&s.raise[0].state==2&&!s.raise[0].level&&s.raise[1].unit==202&&!s.raise[1].state&&s.raise[1].level==1);
      CHECK(b.run(60000).raise.empty());b.v.facilities[202].level=3;CHECK(b.run(60000).raise.empty()); }
    { Game b;b.complete(Quiet);b.v.orders[Quiet].stars=2;b.run(1000);b.core.hear({done(Quiet,{202,1,0})});CHECK(b.run(60000).raise.empty()); }   // not connected yet
    { Game b;b.complete(Quiet);b.v.facilities[202].state=2;b.run(1000);b.core.hear({done(Quiet,{202,2,0})});CHECK(b.run(60000).raise.empty());
      b.v.orders[Quiet].stars=9;auto s=b.run(1000);CHECK(s.raise.size()==1&&s.raise[0].level==net::LevelMax);
      CHECK(b.core.asks(Quiet)&&!b.core.asks(Scenes)); }
    // How many stars the place may give: said by the finisher once it is known, raised here, never lowered, also from none at all
    { Game a;a.run(1000);a.v.orders[Quiet].limit=-1;a.complete(Quiet);a.v.facilities[202].state=3;CHECK(a.run(20000).say.empty()&&a.core.asks(Quiet));
      a.v.orders[Quiet].limit=4;auto said=a.run(3000);CHECK(said.say.size()==1&&said.say[0].data==(std::vector<double>{202,3,4})&&!a.core.asks(Quiet));
      for(int had:{0,2,4,5,NoLimit}){Game b;b.complete(Quiet);b.v.facilities[202].state=3;b.v.orders[Quiet].limit=had;b.run(1000);b.core.hear(from(said,"Anna"));auto s=b.run(60000);
        if(had<4)CHECK(s.raise.size()==1&&s.raise[0].limit==4&&s.raise[0].mission==Quiet&&!s.raise[0].state&&!s.raise[0].level&&b.v.orders[Quiet].limit==4);else CHECK(s.raise.empty());} }
    { Game b;b.complete(Quiet);b.v.facilities[202].state=3;b.run(1000);b.core.hear({done(Quiet,{202,3,4},"Anna"),done(Quiet,{202,3,2},"Cy")});b.v.orders[Quiet].limit=2;
      auto s=b.run(1000);CHECK(s.raise.size()==1&&s.raise[0].limit==4);unsigned n=0;
      for(int i=0;i<240;++i){b.v.orders[Quiet].limit=2;n+=unsigned(b.go().raise.size());}CHECK(n>=2&&n<=4); }
    // A shelter that does not take the state is not asked every moment
    { Game b;b.complete(Quiet);b.run(1000);b.core.hear({done(Quiet,{202,2,0})});unsigned n=0;
      for(int i=0;i<240;++i){b.v.facilities[202].state=net::NotConnected;n+=unsigned(b.go().raise.size());}CHECK(n>=2&&n<=4); }
    { Game b;b.complete(Quiet);b.v.orders[Quiet].stars=1;b.v.facilities[202].state=2;b.run(1000);b.core.hear({done(Quiet,{202,2,0})});unsigned n=0;
      for(int i=0;i<240;++i){b.v.facilities[202].level=0;n+=unsigned(b.go().raise.size());}CHECK(n>=2&&n<=4); }
    // What a loaded save has finished is no hand-in, not at the start and not after another load
    { Game a;a.complete(Quiet);CHECK(a.run(10000).say.empty());
      a.v.orders[Quiet].completed=false;a.v.orders[Quiet].running=true;a.run(1000);a.core.reset();a.complete(Quiet);CHECK(a.run(10000).say.empty()); }
    // Two friends handed it in: the furthest state counts; data that is no facility is passed over
    { Game b;b.run(1000);b.core.hear({done(Quiet,{202,3,0},"Anna"),done(Quiet,{202,2,0},"Cy"),done(Scenes,{1e9,77,0}),done(0,{202,2,0})});auto s=b.run(6000);CHECK(s.finish);
      b.complete(Quiet);b.core.finished(Quiet,true,b.v.now);s=b.run(5000);CHECK(s.raise.size()==1&&s.raise[0].state==net::Uca&&s.tell.back().by=="Anna"); }
    // Its own words read back are not a friend's
    { Game a;a.run(1000);auto e=done(Quiet,{202,2,0});e.own=true;a.core.hear({e});CHECK(!a.run(10000).finish); }
    // The group goes back to an older save: whoever handed it in takes it back, and nobody's order finishes itself
    { Game a,b;a.run(1000);auto mine=done(Quiet,{202,2,0});mine.own=true;a.core.hear({mine});
      auto s=a.run(20000);CHECK(s.say.size()==1&&s.say[0].value==0&&s.say[0].key==int64_t(Quiet)&&!s.finish);CHECK(a.run(20000).say.empty());
      b.run(1000);b.v.calm=false;b.run(1000);b.core.hear({done(Quiet,{202,2,0})});auto back=s.say[0];back.name="Anna";b.core.hear({back});b.v.calm=true;CHECK(!b.run(20000).finish);
      b.core.hear({done(Quiet,{202,2,0})});CHECK(b.run(20000).finish);   // handed in anew
      Game c;c.complete(Quiet);c.run(1000);c.core.hear({mine});CHECK(c.run(20000).say.empty()); }   // it is finished here: it stands
    // One order at a time
    { Game b;Order o;o.running=true;o.facility=201;b.v.orders[142]=o;b.run(1000);b.core.hear({done(Quiet,{202,2,0}),done(142,{201,3,0})});auto s=b.run(20000);CHECK(s.finish&&*s.finish==142);
      b.complete(142);b.core.finished(142,true,b.v.now);s=b.run(5000);CHECK(s.finish&&*s.finish==Quiet); }
    // How it is finished here: with all its cases the terminal's steps, else the rows in the condition the group's cases had
    { const std::vector<UnitCargo> none,two={{0,{900,400},false},{1,{900,300},false}},given={{0,{800,350},true},{1,{700,250},true}};
      const std::vector<UnitRow> open={{0,false},{1,false}};
      CHECK(planFinish(open,two,none).way==FinishPlan::Chain&&planFinish(open,two,given).way==FinishPlan::Chain);
      auto p=planFinish(open,none,given);CHECK(p.way==FinishPlan::Rows&&p.fill.size()==2&&p.fill[1].unit==1&&p.fill[1].life[0]==700&&p.fill[1].life[1]==250);
      p=planFinish(open,{{1,{900,300},false}},given);CHECK(p.way==FinishPlan::Rows&&p.fill.size()==2&&p.fill[1].life[0]==700);   // one copy here: the group's counts
      p=planFinish(open,{{1,{900,300},false}},{{0,{800,350},true}});CHECK(p.way==FinishPlan::Rows&&p.fill.size()==2&&p.fill[1].life[1]==300);
      p=planFinish({{0,true},{1,false}},two,none);CHECK(p.way==FinishPlan::Rows&&p.fill.size()==1&&p.fill[0].unit==1);   // one handed in here before
      p=planFinish(open,none,{{0,{800,350},true},{1,{700,250},false}});CHECK(p.way==FinishPlan::Rows&&p.fill.size()==2&&p.fill[1].life[0]==0&&p.fill[1].life[1]==0);   // never brought
      p=planFinish(open,none,{{0,{800,350},true}});CHECK(p.way==FinishPlan::No&&p.fill.empty()&&!p.why.empty());
      CHECK(planFinish({},two,given).way==FinishPlan::No); }
    if(failures)return 1;
    std::puts("one hand-in checks passed");
}
