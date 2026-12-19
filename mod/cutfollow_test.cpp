// The cutscene follow (cutfollow.h): the rows that may be followed, the plan on the wire, the leader's watch and planner, the
// follower's gate and records for several players, and the registry reader over fake memory.
#include "cutfollow.h"
#include "xboxpins_test.h"
#include "ui.h"
#include "../data/story/native/story_catalogue.hpp"
#include "../common/test_support.h"
#include <cstdio>
#include <cstring>
#include <cmath>
using namespace mod::cutfollow;
namespace sc=st::storycat;
namespace {
int firstFact=-1,idleRow=-1,chained=-1,deathRow=-1,secondFact=-1;
void rows(){
    for(int i=0;i<sc::kDemoCount;++i){
        if(plannable(i)){if(hasPlayFact(i)){if(firstFact<0)firstFact=i;else if(secondFact<0)secondFact=i;}else if(idleRow<0)idleRow=i;}
        else{const sc::DemoRow* d=sc::Demo(i);
            if(chained<0&&d->chain&&d->cls==sc::kDemoStory&&d->mission>0&&d->review==sc::kReviewOk)chained=i;
            if(deathRow<0&&d->cls!=sc::kDemoStory)deathRow=i;}
    }
}
int rowNamed(const char* name){
    for(int i=0;i<sc::kDemoCount;++i)if(std::strcmp(sc::Demo(i)->name,name)==0)return i;
    return -1;
}
void table(){
    rows();
    CHECK(firstFact>=0&&secondFact>=0&&idleRow>=0&&deathRow>=0);
    CHECK(refusal(-1)=="no such row"&&refusal(100000)=="no such row");
    CHECK(!refusal(deathRow).empty());
    if(chained>=0)CHECK(!plannable(chained));
    // every plannable row has a key that gives a plannable row back with the same network
    int n=0;
    for(int i=0;i<sc::kDemoCount;++i)if(plannable(i)){
        ++n;const int64_t k=keyOfRow(i);
        CHECK(k>0&&k<(int64_t(1)<<52));
        const int r=rowOfKey(k);CHECK(r>=0&&plannable(r));
        CHECK(std::memcmp(sc::Demo(r)->net,sc::Demo(i)->net,16)==0);
        Guid g;std::memcpy(g.data(),sc::Demo(i)->net,16);
        bool in=false;for(int x:rowsOfNet(g))if(x==i)in=true;CHECK(in);
    }
    CHECK(n>40);
    for(int i=0;i<sc::kDemoCount;++i){const sc::DemoRow* d=sc::Demo(i);
        if(d->cls!=sc::kDemoStory||d->chain||(d->review!=sc::kReviewOk&&d->review!=sc::kReviewBoss))CHECK(!plannable(i));}
    // boss-class story cutscenes are followed (owner decision 2026-12-10; live: cs02_s03300 followed in three games)
    int boss=0,order16=-1;
    for(int i=0;i<sc::kDemoCount;++i){const sc::DemoRow* d=sc::Demo(i);
        if(std::strcmp(d->name,"cs02_s03300")==0)order16=i;
        if(d->review==sc::kReviewBoss&&d->cls==sc::kDemoStory&&d->mission>0&&!sc::GuidZero(d->net)&&!d->chain&&!d->room_parent
           &&d->mission!=615&&d->mission!=20615&&d->mission!=20610&&!sc::GuidZero(d->play)){++boss;CHECK(plannable(i));}}
    CHECK(boss>0&&order16>=0&&plannable(order16)&&sc::Demo(order16)->review==sc::kReviewBoss);
    CHECK(keyOfRow(deathRow)==0&&rowOfKey(0)==-1&&rowOfKey(12345)==-1);
}
void wire(){
    Plan p;p.row=firstFact;p.kind=Kind::Fact;p.area=3;p.pos={10,-20,30.5};
    auto e=toEvent(p);
    CHECK(e.kind=="cutplan"&&e.key==keyOfRow(firstFact)&&e.value==2&&e.data.size()==4);
    e.party=7;e.name="Sam";e.age=2;
    auto h=fromEvent(e);
    CHECK(h.ok&&h.party==7&&h.plan.row==firstFact&&h.plan.kind==Kind::Fact&&!h.plan.ended&&h.plan.area==3&&h.plan.pos[2]==30.5&&h.ageMs==2000);
    p.ended=true;e=toEvent(p);e.party=7;CHECK(e.value==3);h=fromEvent(e);CHECK(h.ok&&h.plan.ended);
    Plan q;q.row=idleRow;q.kind=Kind::Idle;auto ei=toEvent(q);ei.party=1;CHECK(ei.value==1&&fromEvent(ei).plan.kind==Kind::Idle);
    // a play fact plan for a row without one, and every malformed event, is refused
    ei.value=2;CHECK(!fromEvent(ei).ok);
    auto bad=toEvent(Plan{firstFact,Kind::Fact,false,3,{1,2,3}});bad.party=1;CHECK(fromEvent(bad).ok);
    auto b1=bad;b1.party=0;CHECK(!fromEvent(b1).ok);
    auto b2=bad;b2.value=9;CHECK(!fromEvent(b2).ok);
    auto b3=bad;b3.data.pop_back();CHECK(!fromEvent(b3).ok);
    auto b4=bad;b4.key=77;CHECK(!fromEvent(b4).ok);
    auto b5=bad;b5.data[1]=1e300;CHECK(!fromEvent(b5).ok);
    auto b6=bad;b6.data[0]=2.5;CHECK(!fromEvent(b6).ok);
    auto b7=bad;b7.kind="step";CHECK(!fromEvent(b7).ok);
    // The transition integer rides as a fifth number, only when there is one; a plan without one is as before.
    Plan t;t.row=firstFact;t.kind=Kind::Fact;t.area=3;t.pos={1,2,3};t.transition=5;
    auto et=toEvent(t);et.party=2;CHECK(et.data.size()==5&&et.data[4]==5);
    auto ht=fromEvent(et);CHECK(ht.ok&&ht.plan.transition==5);
    t.transition=0;CHECK(toEvent(t).data.size()==4);
    t.transition=5;t.ended=true;CHECK(toEvent(t).data.size()==4);      // an ended plan needs none
    for(double v:{0.0,-1.0,2.5,double(TransitionMax)+1}){auto x=et;x.data[4]=v;CHECK(!fromEvent(x).ok);}
    {auto x=et;x.data.push_back(1);CHECK(!fromEvent(x).ok);}
    {auto x=bad;auto hx=fromEvent(x);CHECK(hx.ok&&hx.plan.transition==0);}   // an older leader's four numbers
}
void watch(){
    Watch w;
    Sight s;s.inst=1;s.row=firstFact;s.hasFact=true;s.value=0;s.running=true;
    CHECK(w.feed({s},0).empty());                       // first sight is recorded only
    CHECK(w.feed({s},250).empty());
    s.value=1;auto o=w.feed({s},500);
    CHECK(o.size()==1&&o[0].row==firstFact&&o[0].kind==Kind::Fact&&o[0].at==500);
    CHECK(w.feed({s},750).empty());                     // no second start while it stays set
    // a fact that rose while the network did not run is no start
    Watch w2;Sight t=s;t.value=0;t.running=false;w2.feed({t},0);t.value=1;CHECK(w2.feed({t},250).empty());
    // a fact already set at the first sight has played
    Watch w3;Sight u=s;u.value=1;CHECK(w3.feed({u},0).empty()&&w3.feed({u},250).empty());
    // an unread value does not count as 0
    Watch w4;Sight v=s;v.value=0;w4.feed({v},0);v.value=-1;w4.feed({v},250);v.value=1;CHECK(w4.feed({v},500).size()==1);
    // an idle network that begins to run
    Watch w5;Sight i;i.inst=2;i.row=idleRow;i.hasFact=false;i.running=false;w5.feed({i},0);
    i.running=true;auto k=w5.feed({i},250);CHECK(k.size()==1&&k[0].kind==Kind::Idle);CHECK(w5.feed({i},500).empty());
    // an instance that is gone is forgotten
    CHECK(w5.size()==1);w5.feed({},750);CHECK(w5.size()==0);
    // an unplannable row is ignored
    Watch w6;Sight d;d.inst=3;d.row=deathRow;d.hasFact=true;d.value=0;d.running=true;w6.feed({d},0);CHECK(w6.size()==0);
}
void picking(){
    std::vector<Start> c={{firstFact,Kind::Fact,1000}};
    CHECK(pick(c,1500).index==0);
    CHECK(pick(c,1000+CandidateKeepMs+1).index==-1);          // too old
    CHECK(pick(c,1000-PlanLateMs-1).index==-1);               // began long before the start
    c.push_back({secondFact,Kind::Fact,1200});CHECK(pick(c,1500).index==1);   // the latest
    std::vector<Start> i1={{idleRow,Kind::Idle,1000}};
    CHECK(pick(i1,1500).index==0&&pick(i1,1000+IdleMatchMs+1).index==-1);
    std::vector<Start> i2={{idleRow,Kind::Idle,1000},{secondFact,Kind::Idle,1100}};
    CHECK(pick(i2,1500).index==-1);                           // two idle starts: cannot be told apart
    i2.push_back({firstFact,Kind::Fact,1050});CHECK(pick(i2,1500).index==2);  // a play fact start wins
}
Cut cutAt(uint32_t no,double since,mod::cutstate::Kind k=mod::cutstate::Kind::Cutscene){Cut c;c.on=true;c.kind=k;c.no=no;c.since=since;return c;}
Where here(){Where w;w.known=true;w.area=4;w.pos={1,2,3};return w;}
void planner(){
    Planner p;
    p.note({firstFact,Kind::Fact,990});
    auto o=p.step(cutAt(1,1000),here(),1500);CHECK(o.say.empty());   // decides PlanLateMs after it began
    o=p.step(cutAt(1,1000),here(),1000+PlanLateMs);
    CHECK(o.say.size()==1&&o.say[0].row==firstFact&&o.say[0].area==4&&o.say[0].pos[0]==1&&!o.say[0].ended);
    o=p.step(cutAt(1,1000),here(),1000+PlanLateMs+100);CHECK(o.say.empty());   // once
    o=p.step(cutAt(1,1000),here(),1000+PlanLateMs+HeartbeatMs);CHECK(o.say.size()==1);   // heartbeat
    // the cutscene ends: said ended
    Cut off;o=p.step(off,here(),9000);CHECK(o.say.size()==1&&o.say[0].ended&&o.say[0].row==firstFact);
    o=p.step(off,here(),9500);CHECK(o.say.empty());
    // a second cutscene without a start gets no plan; with an unknown place neither
    p.step(cutAt(2,20000),here(),22500);CHECK(p.planned()==0);
    Planner q;q.note({firstFact,Kind::Fact,29990});o=q.step(cutAt(3,30000),Where{},32000);CHECK(o.say.empty()&&q.planned()==0);
    // a cutscene whose root is a death's or the private room's has no plan, one with a story root has
    {int death=-1,story=-1;for(int i=0;i<sc::kRootCount;++i){const int c=sc::RootClassOf(sc::kRoots[i]);if(death<0&&c==sc::kRootDeath)death=i;if(story<0&&c==sc::kRootStory)story=i;}
     CHECK(death>=0&&story>=0);
     Planner d;d.note({firstFact,Kind::Fact,990});Cut c=cutAt(1,1000);c.rootKnown=true;std::memcpy(c.root.data(),sc::kRoots[death].guid,16);
     o=d.step(c,here(),3500);CHECK(o.say.empty()&&d.planned()==0);
     Planner e;e.note({firstFact,Kind::Fact,990});std::memcpy(c.root.data(),sc::kRoots[story].guid,16);o=e.step(c,here(),3500);CHECK(o.say.size()==1);}
    // a movie or an unknown kind is not followed
    Planner m;m.note({firstFact,Kind::Fact,990});o=m.step(cutAt(1,1000,mod::cutstate::Kind::Movie),here(),3500);CHECK(o.say.empty());
    // an in-game cutscene that runs on into a demo: a later start opens one more decision
    Planner r;r.note({firstFact,Kind::Fact,990});r.step(cutAt(1,1000),here(),3000);CHECK(r.planned()==1);
    r.note({secondFact,Kind::Fact,6000});o=r.step(cutAt(1,1000),here(),6100);CHECK(o.say.size()==1&&o.say[0].row==secondFact&&r.planned()==2);
    // the same row twice in one cutscene: one plan
    r.note({secondFact,Kind::Fact,6500});o=r.step(cutAt(1,1000),here(),6600);CHECK(o.say.empty()&&r.planned()==2);
    // a new cutscene number: the old plans end, and a new decision is made
    o=r.step(cutAt(2,50000),here(),50100);int ended=0;for(auto& x:o.say)if(x.ended)++ended;CHECK(ended==2);
}
GateIn base(){GateIn g;g.inWorld=true;g.area=4;g.leaderArea=4;g.dist=3;g.probe.here=Here::Waiting;return g;}
void gating(){
    CHECK(gate(base()).verdict==Verdict::Start);
    {auto g=base();g.enabled=false;CHECK(gate(g).verdict==Verdict::Hold);}
    {auto g=base();g.watched=true;CHECK(gate(g).verdict==Verdict::Hold);}
    {auto g=base();g.played=1;CHECK(gate(g).verdict==Verdict::Hold);}
    {auto g=base();g.inWorld=false;CHECK(gate(g).verdict==Verdict::Wait);}
    {auto g=base();g.areaChanging=true;CHECK(gate(g).verdict==Verdict::Wait);}
    {auto g=base();g.leaderArea=9;CHECK(gate(g).verdict==Verdict::Wait);}
    {auto g=base();g.localCut=true;CHECK(gate(g).verdict==Verdict::Wait);}
    // this game's own boss fight is on or just won: its story starts the boss's cutscenes itself; the follow waits and starts nothing
    {auto g=base();g.ownBoss=true;CHECK(gate(g).verdict==Verdict::Wait);}
    {auto g=base();g.ownBoss=true;g.played=1;CHECK(gate(g).verdict==Verdict::Hold);}
    {auto g=base();g.otherActive=true;CHECK(gate(g).verdict==Verdict::Wait);}
    {auto g=base();g.probe.here=Here::Played;CHECK(gate(g).verdict==Verdict::Hold);}
    {auto g=base();g.probe.here=Here::Running;CHECK(gate(g).verdict==Verdict::Hold);}
    {auto g=base();g.probe.here=Here::Ready;CHECK(gate(g).verdict==Verdict::Start);}
    {auto g=base();g.probe.here=Here::Unknown;CHECK(gate(g).verdict==Verdict::Wait);}
    {auto g=base();g.probe.here=Here::Absent;CHECK(gate(g).verdict==Verdict::Wait);}               // near: streams in
    {auto g=base();g.probe.here=Here::Absent;g.dist=500;CHECK(gate(g).verdict==Verdict::Pull);}
    {auto g=base();g.probe.here=Here::Absent;g.dist=500;g.pullAllowed=false;CHECK(gate(g).verdict==Verdict::Wait);}
    {auto g=base();g.probe.here=Here::Absent;g.dist=500;g.pulled=true;CHECK(gate(g).verdict==Verdict::Wait);}
    {auto g=base();g.probe.here=Here::Absent;g.dist=-1;CHECK(gate(g).verdict==Verdict::Wait);}
}
void spacing(){
    Pulls p;CHECK(p.allow(0));p.made(0);
    CHECK(!p.allow(PullGapMs-1)&&p.allow(PullGapMs));
    p.made(PullGapMs);CHECK(!p.allow(3*PullGapMs-1)&&!p.allow(2*PullGapMs-1));   // two in a minute
    CHECK(p.allow(60000+1));
    // each player's own place on the ring
    const std::array<double,3> at{100,200,5};
    auto a=Pulls::spot(at,1),b=Pulls::spot(at,2);
    CHECK(a!=at&&a!=b);CHECK(Pulls::slotOf(-3)>=0&&Pulls::slotOf(-3)<8);
    CHECK(std::fabs(std::hypot(a[0]-at[0],a[1]-at[1])-2.5)<1e-9&&a[2]==5);
}
Env env(){Env e;e.inWorld=true;e.area=4;e.poseKnown=true;e.pos={1,2,3};e.me=5;
    e.probe=[](int){Probe p;p.here=Here::Waiting;p.inst=1;p.fact=0x99;p.value=0;return p;};e.played=[](int){return 0;};return e;}
Heard heard(int row,int64_t party,bool ended=false,Kind k=Kind::Fact){Heard h;h.ok=true;h.party=party;h.plan.row=row;h.plan.kind=k;h.plan.ended=ended;h.plan.area=4;h.plan.pos={1,2,3};return h;}
void watching(){
    using mod::cutwatch::Mode;
    auto absent=[&]{auto g=base();g.probe.here=Here::Absent;g.dist=500;return g;};
    {auto g=base();g.mode=Mode::Off;auto o=gate(g);CHECK(o.verdict==Verdict::Hold&&!o.notNear);}                       // off: nothing starts
    {auto g=absent();g.mode=Mode::Off;CHECK(gate(g).verdict==Verdict::Hold);}
    {auto g=base();g.mode=Mode::Anywhere;g.nearM=120;g.dist=5000;CHECK(gate(g).verdict==Verdict::Start);}          // anywhere ignores the distance
    // near: within the distance a copy that can start starts, and one whose scene is not loaded is brought; beyond it nothing happens
    {auto g=base();g.mode=Mode::Near;g.nearM=120;g.dist=100;CHECK(gate(g).verdict==Verdict::Start);}
    {auto g=base();g.mode=Mode::Near;g.nearM=120;g.dist=121;auto o=gate(g);CHECK(o.verdict==Verdict::Hold&&o.notNear);}
    {auto g=absent();g.mode=Mode::Near;g.nearM=120;g.dist=100;CHECK(gate(g).verdict==Verdict::Pull);}
    {auto g=absent();g.mode=Mode::Near;g.nearM=120;g.dist=500;auto o=gate(g);CHECK(o.verdict==Verdict::Hold&&o.notNear);}
    {auto g=base();g.mode=Mode::Near;g.nearM=120;g.leaderArea=9;auto o=gate(g);CHECK(o.verdict==Verdict::Hold&&o.notNear);}   // another area is not near
    {auto g=base();g.mode=Mode::Near;g.nearM=0;g.dist=5000;CHECK(gate(g).verdict==Verdict::Start);}                // 0: no limit
    {auto g=base();g.mode=Mode::Near;g.nearM=120;g.dist=-1;CHECK(gate(g).verdict==Verdict::Start);}                // unknown distance: not refused
    {auto g=base();g.mode=Mode::Near;g.nearM=120;g.areaChanging=true;g.dist=500;CHECK(gate(g).verdict==Verdict::Wait);}   // not judged while the area changes
    // a short cutscene and the guard refuse the move, never the start
    {auto g=absent();g.shortCut=true;auto o=gate(g);CHECK(o.verdict==Verdict::Hold&&!o.notNear);}
    {auto g=base();g.shortCut=true;CHECK(gate(g).verdict==Verdict::Start);}
    {auto g=absent();g.guard="x";CHECK(gate(g).verdict==Verdict::Hold);}
    {auto g=base();g.guard="x";CHECK(gate(g).verdict==Verdict::Start);}
    {auto g=absent();g.dist=30;g.guard="x";CHECK(gate(g).verdict==Verdict::Wait);}                                  // within 40 m it streams in: no move to refuse
}
void watchingFollower(){
    using mod::cutwatch::Mode;
    const int row=firstFact;
    auto distant=[&]{Env e=env();e.watch={Mode::Near,120,15};e.pos={1000,2,3};return e;};
    {   // near, beyond the distance: held with one line for the player and nothing started
        Follower f;auto h=heard(row,2);h.name="Bea";f.hear(h,0);
        auto a=f.step(distant(),100);
        CHECK(f.records().at(row).state==Follower::Held);
        int tells=0;bool start=false;for(auto& x:a){if(x.kind==Act::Tell){++tells;CHECK(x.text.find("Bea started a cutscene")!=std::string::npos&&x.text.find("999 m")!=std::string::npos&&x.text.find("You keep playing")!=std::string::npos);}
            if(x.kind==Act::StartFact||x.kind==Act::StartIdle||x.kind==Act::Pull)start=true;}
        CHECK(tells==1&&!start);
        a=f.step(distant(),200);CHECK(a.empty());                                                                     // said once
        f.hear(h,500);a=f.step(distant(),600);CHECK(a.empty());                                                         // and not again by the next heartbeat
    }
    {   // near, within the distance: started; anywhere and the old default: started from afar
        Follower f;f.hear(heard(row,2),0);Env e=distant();e.pos={50,2,3};auto a=f.step(e,100);CHECK(a.size()==1&&a[0].kind==Act::StartFact);}
    {   Follower f;f.hear(heard(row,2),0);Env e=distant();e.watch.mode=Mode::Anywhere;auto a=f.step(e,100);CHECK(a.size()==1&&a[0].kind==Act::StartFact);}
    {   Follower f;f.hear(heard(row,2),0);Env e=distant();e.watch.mode=Mode::Off;auto a=f.step(e,100);
        CHECK(f.records().at(row).state==Follower::Held);for(auto& x:a)CHECK(x.kind==Act::Note);}                 // off: held, no line, nothing started
    // a pull: only when the row is long enough, nobody is in or just out of a private room, and the plan's leader was not either
    // the row's length comes from the tables: pick a long row and a short row
    int longRow=-1,shortRow=-1;
    for(int i=0;i<sc::kDemoCount;++i){if(!plannable(i)||!hasPlayFact(i))continue;const double s=mod::cutwatch::rowSeconds(i);
        if(s>=60&&longRow<0)longRow=i;
        if(s>=1&&s<15&&shortRow<0)shortRow=i;}
    CHECK(longRow>=0&&shortRow>=0);
    auto pull=[&](int r,mod::cutwatch::GuardIn g,bool leaderGuard){
        Follower f;auto h=heard(r,2);h.plan.guarded=leaderGuard;f.hear(h,0);
        Env e=env();e.watch={Mode::Anywhere,0,15};e.pos={500,2,3};e.guard=g;
        e.probe=[](int){Probe p;p.here=Here::Absent;return p;};
        auto a=f.step(e,100);for(auto& x:a)if(x.kind==Act::Pull)return int(f.records().at(r).state==Follower::Waiting?1:2);
        return f.records().at(r).state==Follower::Held?0:3;};
    CHECK(pull(longRow,{},false)==1);                                                    // moved
    CHECK(pull(shortRow,{},false)==0);                                                   // a short cutscene moves nobody (held, dropped)
    {mod::cutwatch::GuardIn g;g.room=true;CHECK(pull(longRow,g,false)==0);}                  // this game is in its room
    {mod::cutwatch::GuardIn g;g.leftAgoMs=3000;CHECK(pull(longRow,g,false)==0);}             // left it 3 s ago
    {mod::cutwatch::GuardIn g;g.passage=true;CHECK(pull(longRow,g,false)==0);}               // a room passage plays
    CHECK(pull(longRow,{},true)==0);                                                     // the leader's guard held
    {mod::cutwatch::GuardIn g;g.leftAgoMs=mod::cutwatch::AfterRoomMs+1;CHECK(pull(longRow,g,false)==1);}   // long enough ago
    // a refused move is dropped, never made later: the guard clears and nothing is pulled
    {Follower f;f.hear(heard(longRow,2),0);Env e=env();e.watch={Mode::Anywhere,0,15};e.pos={500,2,3};e.guard.room=true;
     e.probe=[](int){Probe p;p.here=Here::Absent;return p;};f.step(e,100);e.guard.room=false;auto a=f.step(e,5000);
     for(auto& x:a){CHECK(x.kind!=Act::Pull);}
     CHECK(f.records().at(longRow).state==Follower::Held);}
    // a short cutscene whose scene is loaded here starts
    {Follower f;f.hear(heard(shortRow,2),0);Env e=env();e.watch={Mode::Near,120,15};auto a=f.step(e,100);CHECK(a.size()==1&&a[0].kind==Act::StartFact);}
}
void guardWire(){
    Plan p;p.row=firstFact;p.kind=Kind::Fact;p.area=300;p.pos={1,2,3};
    auto e=toEvent(p);e.party=2;auto h=fromEvent(e);CHECK(h.ok&&h.plan.area==300&&!h.plan.guarded&&e.data[0]==300);
    p.guarded=true;e=toEvent(p);e.party=2;CHECK(e.data[0]==300+mod::cutwatch::GuardAreaOffset&&e.data[0]<=32000);
    h=fromEvent(e);CHECK(h.ok&&h.plan.area==300&&h.plan.guarded);
    // the planner says its leader's guard, and keeps saying it
    Planner pl;pl.note({firstFact,Kind::Fact,990});Where w=here();w.guarded=true;
    auto o=pl.step(cutAt(1,1000),w,1000+PlanLateMs);CHECK(o.say.size()==1&&o.say[0].guarded);
    o=pl.step(cutAt(1,1000),here(),1000+PlanLateMs+HeartbeatMs);CHECK(o.say.size()==1&&o.say[0].guarded);
}
void completion(){
    // The exact row and fact from the checked catalogue and the static FactDatabase table (objectives.py).
    const int row=rowNamed("cs02_s03300");
    CHECK(row==CompletionRow&&row==60);
    // The row's play fact is the known ldfn_00130_demo_playing_Cs02s03300 (demo-scenes.txt/catalogue bytes).
    const uint8_t play[16]={0x09,0x4f,0xa4,0xf0,0xb3,0x29,0x48,0x29,0xb1,0x65,0x5b,0x64,0x5a,0x71,0xdb,0xc3};
    CHECK(std::memcmp(sc::Demo(row)->play,play,16)==0);
    Guid g{};CHECK(completionFact(row,g));
    const uint8_t want[16]={0xde,0xf0,0x11,0x88,0x43,0x17,0x46,0x48,0xae,0xf4,0x4b,0x0d,0x10,0xd6,0xbc,0x07};
    CHECK(std::memcmp(g.data(),want,16)==0);
    CHECK(std::string(completionFactName(row))=="ldfp_00130_demo_finished_Cs02s03300");
    CHECK(std::string(completionFactGuidText(row))=="def01188-4317-4648-aef4-4b0d10d6bc07");
    // Only that row carries it; an unknown row or another row gets nothing (a changed catalogue would read as no fact).
    CHECK(!completionFact(-1,g)&&!completionFact(firstFact,g)&&!completionFact(100000,g));
    CHECK(std::string(completionFactName(-1)).empty()&&std::string(completionFactName(firstFact)).empty());
    CHECK(std::string(completionFactGuidText(firstFact)).empty());
}
void completionFollower(){
    const int row=rowNamed("cs02_s03300");
    auto start=[&](Follower& f,const Env& e){f.hear(heard(row,2),0);auto a=f.step(e,100);
        CHECK(a.size()==1&&a[0].kind==Act::StartFact);f.result(a[0],true,"",100);return a;};
    {   // a positively sampled false before the start, then a true in the same area while the cutscene kind stays set
        int fact=0;Follower f;auto e=env();e.worldIdentity=42;e.finished=[&](int r){return r==row?fact:-1;};
        start(f,e);
        e.localCut=true;e.inWorld=false;auto a=f.step(e,500);CHECK(f.records().at(row).state==Follower::Running);
        fact=1;a=f.step(e,1000);
        CHECK(f.records().at(row).state==Follower::Done);
        bool ended=false,byFact=false;
        for(auto& x:a)if(x.kind==Act::Note){
            if(x.text.find("the followed cutscene cs02_s03300 is over here")!=std::string::npos)ended=true;
            if(x.text.find("finished by its local fact ldfp_00130_demo_finished_Cs02s03300")!=std::string::npos&&
               x.text.find("def01188-4317-4648-aef4-4b0d10d6bc07")!=std::string::npos)byFact=true;}
        CHECK(ended&&byFact);
    }
    {   // a saved true at the start is not this follow's end: the record stays running
        Follower f;Env e=env();e.worldIdentity=42;int saved=1;e.finished=[&](int r){return r==row?saved:-1;};
        f.hear(heard(row,2),0);auto a=f.step(e,100);CHECK(a.size()==1);f.result(a[0],true,"",100);
        CHECK(f.records().at(row).completionStale&&!f.records().at(row).completionWorld);
        e.localCut=true;f.step(e,500);CHECK(f.records().at(row).state==Follower::Running);
        a=f.step(e,1000);CHECK(f.records().at(row).state==Follower::Running);
    }
    {   // a true with no false sample (the fact was not readable at the start) does not end it
        int fact=-1;Follower f;auto e=env();e.worldIdentity=42;e.finished=[&](int r){return r==row?fact:-1;};
        f.hear(heard(row,2),0);auto a=f.step(e,100);CHECK(a.size()==1);f.result(a[0],true,"",100);
        e.localCut=true;f.step(e,500);CHECK(f.records().at(row).state==Follower::Running);
        fact=1;a=f.step(e,1000);CHECK(f.records().at(row).state==Follower::Running);
    }
    {   // a true after the area changed is not this scene's completion
        int fact=0;Follower f;auto e=env();e.worldIdentity=42;e.finished=[&](int r){return r==row?fact:-1;};
        start(f,e);e.localCut=true;f.step(e,500);
        Env moved=e;moved.area=9;fact=1;f.step(moved,1000);
        CHECK(f.records().at(row).state==Follower::Running);
        moved=e;moved.worldIdentity=43;f.step(moved,1100);
        CHECK(f.records().at(row).state==Follower::Running);
        moved.worldIdentity=0;f.step(moved,1200);
        CHECK(f.records().at(row).state==Follower::Running);
    }
    {   // another row never takes the completion path, whatever the callback says
        int fact=0;Follower f;auto e=env();e.worldIdentity=42;e.finished=[&](int r){return r==firstFact?fact:-1;};
        f.hear(heard(firstFact,2),0);auto a=f.step(e,100);CHECK(a.size()==1);f.result(a[0],true,"",100);
        e.localCut=true;f.step(e,500);CHECK(f.records().at(firstFact).state==Follower::Running);
        fact=1;a=f.step(e,1000);CHECK(f.records().at(firstFact).state==Follower::Running);
    }
}
// The script starts: bound to their scenes by name, with the trigger-once fact where the scene has one, and the follower's
// start carries the leader's transition integer (kept when a later plan comes without one).
// A follower whose own boss fight is on or just won starts nothing for the leader's plan; once its own story moves on, it can.
void ownBoss(){
    Follower f;f.hear(heard(firstFact,2),0);
    auto e=env();e.ownBoss=true;
    auto a=f.step(e,0);
    bool started=false;for(auto& x:a)if(x.kind==Act::StartFact||x.kind==Act::StartIdle)started=true;
    CHECK(!started&&f.records().at(firstFact).state==Follower::Waiting);
    e.ownBoss=false;a=f.step(e,100);
    CHECK(a.size()==1&&(a[0].kind==Act::StartFact||a[0].kind==Act::StartIdle));
}

void transitions(){
    const int row=rowNamed("cs02_s03300");
    ScriptStart t;CHECK(row>=0&&scriptStart(row,t));
    CHECK(std::strcmp(t.transitionName,"ldfn_00130_demo_transition_type_Cs02s03300")==0&&t.hasOnce&&std::strcmp(t.onceName,"ldfn_00130_demo_playing_Cs02s03300_trigger_once")==0);
    const uint8_t want[16]={0xb3,0xc4,0xda,0xbb,0x42,0x64,0x44,0xab,0x80,0x4e,0x22,0xc9,0xa4,0x3d,0x59,0x53};
    const uint8_t once[16]={0x42,0xea,0xa2,0x30,0x32,0xc4,0x40,0x58,0x98,0x05,0x0b,0x6c,0x26,0x89,0x85,0x1d};
    CHECK(std::memcmp(t.transition.data(),want,16)==0&&std::memcmp(t.once.data(),once,16)==0);
    CHECK(!scriptStart(-1,t)&&!scriptStart(idleRow,t)&&!scriptStart(firstFact,t));
    CHECK(scriptStartRows()==7);   // cs04_s00500 and cs05_s00800 are chained (the scene before them starts them): not followed
    for(const char* name:{"cs02_s03600","cs04_s00200","cs08_s00300"}){const int r=rowNamed(name);CHECK(r>=0&&plannable(r)&&scriptStart(r,t));}
    {const int r=rowNamed("cs04_s00200");ScriptStart u;CHECK(scriptStart(r,u)&&!u.hasOnce);}
    {   // the start act carries the leader's value
        Follower f;Heard h=heard(row,2);h.plan.transition=5;f.hear(h,0);
        auto a=f.step(env(),100);CHECK(a.size()==1&&a[0].kind==Act::StartFact&&a[0].transition==5);}
    {   // a second leader without one (an older game) does not wipe it
        Follower f;Heard h=heard(row,2);h.plan.transition=5;f.hear(h,0);f.hear(heard(row,3),10);
        auto a=f.step(env(),100);CHECK(a.size()==1&&a[0].transition==5);}
    {   // no value said: none carried
        Follower f;f.hear(heard(row,2),0);auto a=f.step(env(),100);CHECK(a.size()==1&&a[0].transition==0);}
}
void follower(){
    {Follower f;f.hear(heard(firstFact,2),0);
     auto startEnv=env();startEnv.worldIdentity=42;auto a=f.step(startEnv,100);
     CHECK(a.size()==1&&a[0].kind==Act::StartFact&&a[0].probe.fact==0x99);
     f.result(a[0],true,"",100);
     CHECK(f.records().at(firstFact).restore);
     // the cutscene begins here: the play fact is put back
     auto e=env();e.localCut=true;a=f.step(e,500);CHECK(a.size()==1&&a[0].kind==Act::Note);
     CHECK(f.records().at(firstFact).state==Follower::Running);
     a=f.step(e,1700);CHECK(a.size()==1&&a[0].kind==Act::Restore&&a[0].probe.fact==0x99&&!a[0].value);
     CHECK(a[0].worldIdentity==42); // Restore carries the start's world, even if the current sample differs.
     // it is over: watched; a later plan for it is held
     e.localCut=false;f.step(e,2000);a=f.step(e,2000+QuietMs+1);CHECK(f.records().at(firstFact).state==Follower::Done&&f.watchedCount()==1);
     f.hear(heard(firstFact,2),5000);a=f.step(env(),5100);CHECK(a.empty());
    }
    {   // the plan is not started when the cutscene did not begin: held, play fact put back
     Follower f;f.hear(heard(firstFact,2),0);auto a=f.step(env(),0);f.result(a[0],true,"",0);
     a=f.step(env(),RestoreMaxMs+1);CHECK(f.records().at(firstFact).state==Follower::Held);
     a=f.step(env(),RestoreMaxMs+2);bool back=false;for(auto& x:a)if(x.kind==Act::Restore)back=true;CHECK(back);
    }
    {   // an idle plan starts the idle network; a refused start lets the record go
     Follower f;f.hear(heard(idleRow,2,false,Kind::Idle),0);auto e=env();e.probe=[](int){Probe p;p.here=Here::Ready;p.inst=7;return p;};
     auto a=f.step(e,0);CHECK(a.size()==1&&a[0].kind==Act::StartIdle&&a[0].probe.inst==7);
     f.result(a[0],false,"x",0);CHECK(f.records().at(idleRow).state==Follower::Held&&!f.records().at(idleRow).restore);
    }
    {   // pulled when far and absent; once, and not again while it streams in; then held on the window
     Follower f;f.hear(heard(firstFact,2),0);auto e=env();e.pos={900,900,0};e.probe=[](int){Probe p;p.here=Here::Absent;return p;};
     auto a=f.step(e,0);CHECK(a.size()==1&&a[0].kind==Act::Pull&&a[0].to!=std::array<double,3>({1,2,3}));
     f.result(a[0],true,"",0);a=f.step(e,100);CHECK(a.empty());
     a=f.step(e,StreamWindowMs+1);CHECK(f.records().at(firstFact).state==Follower::Held);
     int backs=0;for(auto& x:a)if(x.kind==Act::Back){++backs;CHECK(x.text.find("did not start here")!=std::string::npos&&x.row==firstFact);}
     CHECK(backs==1);                                                                  // Sam was moved and the cutscene never began: put back, once
     a=f.step(e,StreamWindowMs+500);CHECK(a.empty());
    }
    {   // the exact point of the plan rides on the pull (the retry's spot), one metre up like the ring spot
     Follower f;auto h=heard(firstFact,2);h.plan.pos={7,8,9};f.hear(h,0);auto e=env();e.pos={900,900,0};e.probe=[](int){Probe p;p.here=Here::Absent;return p;};
     auto a=f.step(e,0);CHECK(a.size()==1&&a[0].kind==Act::Pull&&a[0].exact==std::array<double,3>({7,8,10}));
    }
    {   // a hold with no move made before it (a guard) puts nobody back
     Follower f;f.hear(heard(firstFact,2),0);auto e=env();e.pos={900,900,0};e.guard.room=true;e.probe=[](int){Probe p;p.here=Here::Absent;return p;};
     auto a=f.step(e,0);for(auto& x:a)CHECK(x.kind!=Act::Back&&x.kind!=Act::Pull);
    }
    {   // a refused pull holds the record
     Follower f;f.hear(heard(firstFact,2),0);auto e=env();e.pos={900,900,0};e.probe=[](int){Probe p;p.here=Here::Absent;return p;};
     auto a=f.step(e,0);f.result(a[0],false,"no",0);CHECK(f.records().at(firstFact).state==Follower::Held);
    }
    {   // a leader that is not heard from any more: held; and one leader ending while another runs does not
     Follower f;f.hear(heard(firstFact,2),0);f.hear(heard(firstFact,3),0);f.hear(heard(firstFact,2,true),10);
     auto e=env();e.inWorld=false;f.step(e,100);CHECK(f.records().at(firstFact).state==Follower::Waiting);
     f.hear(heard(firstFact,3),FreshMs);f.step(e,FreshMs+100);CHECK(f.records().at(firstFact).state==Follower::Waiting);
     f.step(e,2*FreshMs+200);CHECK(f.records().at(firstFact).state==Follower::Held);
    }
    {   // one stuck record does not freeze another: the first cannot start (area), the second row's own leader is in this area
     Follower f;auto h1=heard(firstFact,2);h1.plan.area=9;f.hear(h1,0);f.hear(heard(secondFact,3),0);
     auto a=f.step(env(),100);CHECK(a.size()==1&&a[0].row==secondFact);
     a=f.step(env(),PlanMaxMs+1000);CHECK(f.records().at(firstFact).state==Follower::Held);
    }
    {   // only one followed cutscene at a time
     Follower f;f.hear(heard(firstFact,2),0);f.hear(heard(secondFact,3),0);
     auto a=f.step(env(),100);CHECK(a.size()==1&&f.busy());
    }
    {   // the world not being ready does not run the window down, but the plan's own limit still holds
     Follower f;f.hear(heard(firstFact,2),0);auto e=env();e.inWorld=false;f.step(e,StartWindowMs*3);CHECK(f.records().at(firstFact).state==Follower::Waiting);
     f.hear(heard(firstFact,2),PlanMaxMs);f.step(e,PlanMaxMs+1);CHECK(f.records().at(firstFact).state==Follower::Held);
    }
    {   // a plan that ended before it was heard of makes no record; an ended plan after a run makes the record retire
     Follower f;f.hear(heard(firstFact,2,true),0);CHECK(f.records().empty());
     f.hear(heard(firstFact,2),0);f.hear(heard(firstFact,2,true),10);auto e=env();f.step(e,100);CHECK(f.records().at(firstFact).state==Follower::Held);
     f.step(e,100+RetainMs+FreshMs+1);CHECK(f.records().empty());
    }
    {   // newWorld forgets everything; disabled holds
     Follower f;f.hear(heard(firstFact,2),0);f.watched(secondFact);f.newWorld();CHECK(f.records().empty()&&f.watchedCount()==0);
     f.hear(heard(firstFact,2),0);auto e=env();e.enabled=false;f.step(e,10);CHECK(f.records().at(firstFact).state==Follower::Held);
    }
    {   // a run that never ends is over after RunMaxMs
     Follower f;f.hear(heard(firstFact,2),0);auto a=f.step(env(),0);f.result(a[0],true,"",0);auto e=env();e.localCut=true;f.step(e,100);
     f.hear(heard(firstFact,2),RunMaxMs);f.step(e,RunMaxMs+200);CHECK(f.records().at(firstFact).state==Follower::Done);
    }
    {   // a plan after a finished life, when its leaders have all ended: a new life
     Follower f;f.hear(heard(firstFact,2),0);f.hear(heard(firstFact,2,true),1);f.step(env(),10);CHECK(f.records().at(firstFact).state==Follower::Held);
     f.hear(heard(firstFact,2),20);CHECK(f.records().at(firstFact).state==Follower::Waiting);
    }
}
// ---- the registry over fake memory
struct Fake : testsup::Memory {
    const uint64_t base=0x140000000,reg=0x101000,arr=0x102000,inst=0x103000,res=0x104000,nodes=0x105000,node=0x106000,fact=0x107000;
    mod::discovery::Sampler sampler;
    Fake():sampler([this](uint64_t a,void* o,size_t n){return read(a,o,n);},base){}
    void q(uint64_t a,uint64_t v){put(a,v);}
    void setup(int row,bool running,bool idle,uint8_t started=1){
        const sc::DemoRow* d=sc::Demo(row);
        q(base+NetRegistry,reg);put(reg,int32_t(1));q(reg+8,arr);q(arr,inst);
        q(inst+NetRes,res);put_bytes(res+ResGuid,d->net,16);
        put(inst+NetBusyA,int32_t(idle?0:1));q(inst+NetBusyB,0);q(inst+NetBusyC,0);put(inst+NetStarted,started);(void)running;
        put(res+ResNodesN,uint32_t(1));q(res+ResNodes,nodes);q(nodes,node);q(node,base+BoolNodeVtable);q(node+NodeFact,fact);q(fact,base+BoolFactVtable);
        put_bytes(fact+FactGuid,d->play,16);
        q(base+AreaManager,0x108000);put(0x108000+MgrArea,uint16_t(4));
    }
};
void worldContext(){
    using namespace mod;
    Fake f;
    constexpr uint64_t module=0x201000,state=0x202000;
    CHECK(!nativeWorld(f.sampler));
    f.q(f.base+game::GameModule::Slot,0);
    CHECK(nativeWorld(f.sampler)==0);
    f.q(f.base+game::GameModule::Slot,module);
    f.q(module,f.base+game::GameModule::Vtable);
    f.q(f.base+game::DSGameState::Slot,state);
    f.q(state,f.base+game::DSGameState::Vtable);
    f.q(state+ui::FlagsNow,ui::bit(6)|ui::bit(15));  // Cutscene + BossBattle
    f.q(state+ui::FlagsNext,0);
    CHECK(nativeWorld(f.sampler)==module);
    f.q(state+ui::FlagsNext,ui::LoadingMask);
    CHECK(nativeWorld(f.sampler)==0);
    f.q(state+ui::FlagsNext,0);
    f.q(state+ui::FlagsNow,ui::bit(13));
    CHECK(nativeWorld(f.sampler)==0);
    f.q(state,0);
    CHECK(!nativeWorld(f.sampler));
}
void registry(){
    Fake f;f.setup(firstFact,true,false);Reader r(f.sampler);
    int value=0;auto get=[&](uint64_t a){return a==f.fact?value:-1;};
    auto s=r.read(get);
    CHECK(s.ok&&s.sights.size()>=1);
    bool found=false;for(auto& x:s.sights)if(x.row==firstFact){found=true;CHECK(x.inst==f.inst&&x.hasFact&&x.value==0&&x.running);}CHECK(found);
    auto p=r.probe(firstFact,get);CHECK(p.here==Here::Waiting&&p.fact==f.fact&&p.inst==f.inst);
    Act restore;restore.kind=Act::Restore;restore.row=firstFact;restore.probe=p;restore.worldIdentity=42;
    Api api;api.get=get;unsigned writes=0;
    api.set=[&](uint64_t fact,bool v){CHECK(fact==f.fact&&!v);++writes;return true;};
    CHECK(r.restore(restore,api,42)&&writes==1);
    CHECK(!r.restore(restore,api,43)&&writes==1);
    CHECK(!r.restore(restore,api,0)&&writes==1);
    // A valid cached fact survives in memory, but the loaded node now refers to another object with the same GUID.
    const uint64_t replacement=f.fact+0x1000;
    f.q(replacement,f.base+BoolFactVtable);f.put_bytes(replacement+FactGuid,sc::Demo(firstFact)->play,16);
    f.q(f.node+NodeFact,replacement);CHECK(!r.restore(restore,api,42)&&writes==1);
    f.q(f.node+NodeFact,f.fact);f.q(f.fact,0);CHECK(!r.restore(restore,api,42)&&writes==1);
    f.q(f.fact,f.base+BoolFactVtable);f.put(f.fact+FactGuid,uint8_t(0x55));CHECK(!r.restore(restore,api,42)&&writes==1);
    f.put_bytes(f.fact+FactGuid,sc::Demo(firstFact)->play,16);
    f.put(f.reg,int32_t(0));CHECK(!r.restore(restore,api,42)&&writes==1);f.put(f.reg,int32_t(1));
    value=1;p=r.probe(firstFact,get);CHECK(p.here==Here::Played);
    value=-1;p=r.probe(firstFact,get);CHECK(p.here==Here::Unknown);
    CHECK(r.area()==4);
    // a network that is not started or idle is not running
    Fake g;g.setup(firstFact,false,true);Reader r2(g.sampler);s=r2.read(get);for(auto& x:s.sights)if(x.row==firstFact)CHECK(!x.running);
    g.zero(g.inst+NetBusyA,4);g.put(g.inst+NetBusyA,int32_t(1));g.put(g.inst+NetStarted,uint8_t(0));s=r2.read(get);for(auto& x:s.sights)if(x.row==firstFact)CHECK(!x.running);
    // a row that is not in the registry is Absent; an unreadable registry is unknown, never empty-looking
    Fake h;h.setup(firstFact,true,false);Reader r3(h.sampler);CHECK(r3.probe(secondFact,get).here==Here::Absent||sc::Demo(secondFact)->net==sc::Demo(firstFact)->net);
    h.deny(h.base+NetRegistry,8);CHECK(!r3.read(get).ok&&r3.probe(firstFact,get).here==Here::Unknown);
    // a play fact node whose GUID is not the row's is not taken
    Fake k;k.setup(firstFact,true,false);k.put(k.fact+FactGuid,uint8_t(0x55));Reader r4(k.sampler);CHECK(r4.probe(firstFact,get).here==Here::Absent||r4.probe(firstFact,get).here==Here::Unknown);
    CHECK(r4.probe(firstFact,get).fact==0);
    // a self-starting network
    Fake m;m.setup(idleRow,false,true);Reader r5(m.sampler);CHECK(r5.probe(idleRow,get).here==Here::Ready);
    m.put(m.inst+NetBusyA,int32_t(1));CHECK(r5.probe(idleRow,get).here==Here::Running);
}
void pinned(){
    CHECK(pins().size()==6);   // with the two calls of a script start (scriptStart)
    {   // the Xbox build: only the fact setter's prologue differs (its helper is inlined there); its own bytes pass, the pinned ones are refused
        CHECK(mod::xboxpins::withXbox(pins())==1&&std::string(pins()[5].name)=="FactDatabase bool set");
        const std::string why=mod::xboxpins::problems(pins());
        if(!why.empty())std::fprintf(stderr,"%s\n",why.c_str());
        CHECK(why.empty());
    }
    Fake f;CHECK(!verify(f.sampler).empty());   // fake memory has not this build's code
#ifndef _WIN32
    bool threw=false;try{nativeApi(f.sampler);}catch(const std::exception&){threw=true;}CHECK(threw);
#endif
}
}
// A scene that runs on into the next ones (order 10: cs00_s00300 to Sam's death) and is played behind the order's hand-in is not
// started in a game whose own order is still open: it would be left without its controls (live 2026-12-20).
void openOrder(){
    int chained=-1,alone=-1,heads=0;
    for(int i=0;i<sc::kDemoCount;++i)if(plannable(i)){
        if(std::strcmp(sc::Demo(i)->name,"cs00_s00300")==0)chained=i;
        if(runsOn(i))++heads;else if(alone<0&&hasPlayFact(i))alone=i;}
    CHECK(chained>=0&&alone>=0&&runsOn(chained)&&missionOf(chained)==10&&heads>=15&&heads<=30);
    CHECK(!runsOn(-1)&&!runsOn(sc::kDemoCount)&&!runsOn(sc::kDemoCount-1)&&missionOf(-1)==0);
    {   // the wire: said with the plan, never with its end
        Plan p;p.row=chained;p.handedIn=true;auto e=toEvent(p);e.party=2;CHECK(e.value==5);
        auto h=fromEvent(e);CHECK(h.ok&&h.plan.handedIn&&h.plan.kind==Kind::Fact&&!h.plan.ended);
        Plan i;i.row=idleRow;i.kind=Kind::Idle;i.handedIn=true;e=toEvent(i);e.party=2;CHECK(e.value==4);
        h=fromEvent(e);CHECK(h.ok&&h.plan.handedIn&&h.plan.kind==Kind::Idle);
        e.value=5;CHECK(!fromEvent(e).ok);e.value=6;CHECK(!fromEvent(e).ok);
        p.ended=true;e=toEvent(p);e.party=2;CHECK(e.value==3&&fromEvent(e).plan.ended&&!fromEvent(e).plan.handedIn);}
    auto run=[&](int row,bool handedIn,int done,int* asked=nullptr){
        Follower f;auto h=heard(row,2);h.plan.handedIn=handedIn;f.hear(h,0);
        Env e=env();e.orderDone=[&,done](int m){CHECK(m==missionOf(row));if(asked)++*asked;return done;};
        auto a=f.step(e,100);
        if(a.size()==1&&a[0].kind==Act::StartFact)return 's';
        return f.records().at(row).state==Follower::Held?'h':'w';};
    CHECK(run(chained,true,0)=='h');          // his own order is open
    CHECK(run(chained,true,1)=='s');          // completed here too: watched together
    CHECK(run(chained,true,-1)=='w');         // not read yet
    int asked=0;CHECK(run(chained,false,0,&asked)=='s'&&asked==0);   // in the middle of the leader's order: watched together
    CHECK(run(alone,true,0,&asked)=='s'&&asked==0);                  // a scene that ends by itself: watched together
    {   // the orders are read a moment later
        Follower f;auto h=heard(chained,2);h.plan.handedIn=true;f.hear(h,0);int done=-1;Env e=env();e.orderDone=[&](int){return done;};
        CHECK(f.step(e,100).empty());done=1;auto a=f.step(e,200);CHECK(a.size()==1&&a[0].kind==Act::StartFact);}
    {Follower f;auto h=heard(chained,2);h.plan.handedIn=true;f.hear(h,0);CHECK(f.step(env(),100).empty());}   // nobody to ask: not started
}
int main(){
    table();openOrder();wire();watch();picking();planner();gating();watching();watchingFollower();guardWire();spacing();completion();completionFollower();ownBoss();transitions();follower();worldContext();registry();pinned();
    if(failures)std::printf("%d failures\n",failures);else std::printf("cutfollow ok\n");
    return failures?1:0;
}
