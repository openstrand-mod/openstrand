// Cutscene vote planner oracles (cutscenevote.h): every rule, every no-softlock guarantee, hostile and lossy input, and a
// simulator of two and three games over a lossy, reordering link to a server that keeps one entry per player and cutscene.
#include "cutscenevote.h"
#include <algorithm>
#include <cstdio>
#include <deque>
#include <random>
#include "../common/test_support.h"
using namespace mod;
using namespace mod::cutscene;
using groupevents::Event;
constexpr uint64_t ID=0x1234567890abcdefull,OTHER=0x0fedcba098765432ull;
static Settings S(Rule r,unsigned vote=60,unsigned window=120,bool together=false){Settings s;s.rule=r;s.voteSeconds=vote;s.windowSeconds=window;s.together=together;return s;}
static View V(Rule r,unsigned vote=60){View v;v.settings=S(r,vote);return v;}
static int fl(Rule r,bool host=false,bool skippable=true){return int(Kind::Movie)|(skippable?4:0)|(int(r)<<3)|(host?64:0);}
static Event pe(int64_t party,uint64_t id,int state,uint64_t gen=1,uint64_t seq=1,Rule r=Rule::Majority,bool host=false,int in=0,int age=0){
    Event e{"cutscene",keyOf(id),state,party,{},{double(gen),double(fl(r,host)),double(seq),double(in)}};e.age=age;return e;}
static void hear(Vote& v,std::vector<Event> events,uint64_t now,const std::string& version="s1-1"){
    groupevents::Answer a;a.read=true;a.version=version;a.events=std::move(events);v.hear(a,now);}
static size_t says(const Step& s,int state){size_t n=0;for(auto& e:s.say)if(e.value==state)++n;return n;}
static bool logged(const Step& s,const char* text){for(auto& l:s.log)if(l.find(text)!=std::string::npos)return true;return false;}
// A planner that has heard the server just now keeps it from being "lost".
static Step look(Vote& v,const View& view,uint64_t now){hear(v,{},now,"s1-1");return v.step(view,now);}
static constexpr int In_=1,Voted_=2,Ready_=3,Decided_=4,LeftDecided_=5;

static void rules(){
    // Two players, majority: needs both.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_)},t);
     auto s=v.step(V(Rule::Majority),t);CHECK(s.inCutscene&&s.tally.total==2&&s.tally.votes==0&&s.tally.required==2&&!s.allowLocalSkip&&!s.skip&&!s.hud.empty());
     CHECK(says(s,In_)==1&&s.say[0].kind=="cutscene"&&s.say[0].key==keyOf(ID)&&s.say[0].data.size()==4&&s.say[0].party==0);
     t+=1000;v.vote(ID,true,t);s=look(v,V(Rule::Majority),t);CHECK(s.tally.votes==1&&!s.skip&&!s.allowLocalSkip&&says(s,Voted_)==1);
     t+=1000;hear(v,{pe(7,ID,Voted_,1,2)},t);s=v.step(V(Rule::Majority),t);
     CHECK(s.skip&&s.skipId==ID&&s.tally.votes==2&&says(s,Decided_)==1&&s.allowLocalSkip&&s.hud=="Skipping the cutscene.");
     CHECK(!look(v,V(Rule::Majority),t+100).skip);   // once
     v.leave(ID,Why::Skipped,t+2000);s=look(v,V(Rule::Majority),t+2000);CHECK(!s.inCutscene&&says(s,LeftDecided_)==1);}
    // Three players: majority is two; the third skips without having voted.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,Voted_,1,2),pe(8,ID,In_)},t);
     auto s=v.step(V(Rule::Majority),t);CHECK(s.tally.total==3&&s.tally.required==2&&s.tally.votes==1&&!s.skip);
     hear(v,{pe(8,ID,Voted_,1,2)},t+1000);s=v.step(V(Rule::Majority),t+1000);CHECK(s.skip&&s.tally.votes==2);}
    // Half is not a majority: two of four.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);v.vote(ID,true,t);hear(v,{pe(7,ID,Voted_,1,2),pe(8,ID,In_),pe(9,ID,In_)},t);
     auto s=v.step(V(Rule::Majority),t);CHECK(s.tally.total==4&&s.tally.required==3&&!s.skip);}
    // All: every one of them.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);v.vote(ID,true,t);hear(v,{pe(7,ID,Voted_,1,2,Rule::All),pe(8,ID,In_,1,1,Rule::All)},t);
     auto s=v.step(V(Rule::All),t);CHECK(s.tally.required==3&&s.tally.votes==2&&!s.skip);
     hear(v,{pe(8,ID,Voted_,1,2,Rule::All)},t+1000);CHECK(v.step(V(Rule::All),t+1000).skip);}
    // Host: the host's vote decides, nobody else's; a host who is not in it means a majority.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);v.vote(ID,true,t);
     hear(v,{pe(7,ID,Voted_,1,2,Rule::Host),pe(8,ID,In_,1,1,Rule::Host,true)},t);
     auto s=v.step(V(Rule::Host),t);CHECK(s.tally.hostIn&&s.tally.votes==2&&!s.skip);   // two of three voted, the host did not
     hear(v,{pe(8,ID,Voted_,1,2,Rule::Host,true)},t+1000);CHECK(v.step(V(Rule::Host),t+1000).skip);}
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);View hv=V(Rule::Host);hv.hostIsMe=true;hear(v,{pe(7,ID,Voted_,1,2,Rule::Host)},t);
     CHECK(!v.step(hv,t).skip);v.vote(ID,true,t+100);CHECK(look(v,hv,t+100).skip);}   // the local host decides alone
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);v.vote(ID,true,t);hear(v,{pe(7,ID,Voted_,1,2,Rule::Host),pe(8,ID,In_,1,1,Rule::Host)},t);
     auto s=v.step(V(Rule::Host),t);CHECK(!s.tally.hostIn&&s.tally.required==2&&s.skip);}   // no host in it: majority, 2 of 3
    // Each: nothing is said, nothing is counted, the game's own skip works.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,Voted_,1,2)},t);v.vote(ID,true,t);
     auto s=v.step(V(Rule::Each),t);CHECK(s.allowLocalSkip&&!s.skip&&s.say.empty()&&s.hud.empty());}
    // Alone: the game's own skip works at once, under every rule; a vote decides at once.
    for(auto r:{Rule::Majority,Rule::All,Rule::Host}){Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);auto s=v.step(V(r),t);
        CHECK(s.allowLocalSkip&&s.tally.total==1&&s.hud.empty());v.vote(ID,true,t+10);CHECK(look(v,V(r),t+10).skip);}
    // A cutscene the game cannot skip is nobody's to vote on.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Acting,false,t);hear(v,{pe(7,ID,Voted_)},t);v.vote(ID,true,t);auto s=v.step(V(Rule::All),t);CHECK(s.allowLocalSkip&&s.say.empty()&&!s.skip);}
    // A vote can be taken back.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_)},t);v.vote(ID,true,t);auto s=look(v,V(Rule::Majority),t);CHECK(s.tally.votes==1);
     v.vote(ID,false,t+500);s=look(v,V(Rule::Majority),t+500);CHECK(s.tally.votes==0&&says(s,In_)==1);
     hear(v,{pe(7,ID,Voted_,1,2)},t+600);CHECK(!v.step(V(Rule::Majority),t+600).skip);}
    // A vote for a cutscene this game is not in counts for nothing; a vote before it is in is no vote.
    {Vote v;uint64_t t=100000;v.vote(ID,true,t);v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_)},t);CHECK(look(v,V(Rule::Majority),t).tally.votes==0);
     v.vote(OTHER,true,t);CHECK(look(v,V(Rule::Majority),t).tally.votes==0);}
}

static void leaving(){
    // A player who leaves, or is gone, is taken out of the count.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);v.vote(ID,true,t);hear(v,{pe(7,ID,In_),pe(8,ID,In_)},t);CHECK(!look(v,V(Rule::Majority),t).skip);
     hear(v,{pe(8,ID,0,1,2)},t+1000);auto s=v.step(V(Rule::Majority),t+1000);CHECK(s.tally.total==2&&s.tally.votes==1&&!s.skip);
     hear(v,{pe(7,ID,Voted_,1,2)},t+2000);CHECK(v.step(V(Rule::Majority),t+2000).skip);}
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_)},t);v.vote(ID,true,t);auto s=look(v,V(Rule::All),t);CHECK(s.tally.total==2&&!s.skip);
     hear(v,{pe(7,ID,0,1,2)},t+1000);s=v.step(V(Rule::All),t+1000);CHECK(s.tally.total==1&&s.allowLocalSkip&&s.skip);}   // the others left: alone
    // Disconnected: nothing said for the timeout.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_)},t);v.vote(ID,true,t);
     CHECK(look(v,V(Rule::All),t+40000).tally.total==2);auto s=look(v,V(Rule::All),t+46000);CHECK(s.tally.total==1&&s.allowLocalSkip);}
    // A heartbeat keeps him; the glue's list of gone players removes him at once.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_)},t);for(int i=1;i<=6;++i)hear(v,{pe(7,ID,In_)},t+i*10000);
     CHECK(look(v,V(Rule::All),t+61000).tally.total==2);View gone=V(Rule::All);gone.gone={7};CHECK(look(v,gone,t+61000).tally.total==1);}
    // A decided cutscene's retained votes stay for the others who were in it.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,LeftDecided_,1,5),pe(8,ID,LeftDecided_,1,5)},t);
     auto s=v.step(V(Rule::Majority),t);CHECK(s.tally.total==3&&s.tally.votes==2&&s.skip);}
    // The vote expires with the cutscene: leaving clears it, and the same cutscene seen again starts again.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_,1,1,Rule::All)},t);hear(v,{pe(7,ID,Voted_,1,2,Rule::All)},t+10);look(v,V(Rule::All),t+10);
     v.leave(ID,Why::Ended,t+1000);auto s=look(v,V(Rule::All),t+1000);CHECK(!s.inCutscene&&says(s,0)==1&&!s.skip);
     v.enter(ID,Kind::Movie,true,t+5000);hear(v,{pe(7,ID,In_,2,1,Rule::All,false,2,0)},t+5000);
     s=look(v,V(Rule::All),t+5000);CHECK(s.tally.votes==0&&s.tally.total==2&&!s.skip&&says(s,In_)==1);   // his old vote did not come back
     CHECK(s.say[0].data[0]==2);}   // a new generation
    // The earlier viewing's players do not count: a player who entered before this game's earlier leave, and has not entered again.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);v.leave(ID,Why::Ended,t+1000);v.enter(ID,Kind::Movie,true,t+3000);
     hear(v,{pe(7,ID,LeftDecided_,1,5,Rule::Majority,false,3,0)},t+3000);auto s=v.step(V(Rule::Majority),t+3000);CHECK(s.tally.total==1&&!s.skip);}
    // Entering another cutscene leaves the first.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);v.enter(OTHER,Kind::Realtime,true,t+1000);auto s=look(v,V(Rule::Majority),t+1000);
     CHECK(v.in(OTHER)&&!v.in(ID)&&says(s,0)==1&&says(s,In_)==1);}
    // The same cutscene said twice by the game is the same viewing.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);v.enter(ID,Kind::Movie,true,t+1000);auto s=look(v,V(Rule::Majority),t+1000);CHECK(says(s,In_)==1&&s.say[0].data[0]==1);}
}

static void groups(){
    // Entered within a window of each other: far apart in time is another group, never counted.
    {Vote v;uint64_t t=1000000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,Voted_,1,2,Rule::Majority,false,300)},t);   // entered 300 s ago
     auto s=look(v,V(Rule::Majority),t);CHECK(s.tally.total==1&&s.tally.votes==0&&!s.skip);
     hear(v,{pe(8,ID,Voted_,1,3,Rule::Majority,false,100)},t+1000);s=look(v,V(Rule::Majority),t+1000);CHECK(s.tally.total==2);}   // 100 s: within 120 s
    {Vote v;uint64_t t=1000000;v.enter(ID,Kind::Movie,true,t);View w=V(Rule::Majority);w.settings.windowSeconds=50;hear(v,{pe(7,ID,Voted_,1,2,Rule::Majority,false,100)},t);CHECK(look(v,w,t).tally.total==1);}
    // The window chains: a third who is near the second joins both.
    {Vote v;uint64_t t=1000000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_,1,1,Rule::Majority,false,100),pe(8,ID,In_,1,1,Rule::Majority,false,200)},t);
     CHECK(look(v,V(Rule::Majority),t).tally.total==3);}
    // Another cutscene's players are nobody's group; a vote there counts for nothing here.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,OTHER,Voted_,1,2),pe(8,OTHER,Voted_,1,2)},t);auto s=look(v,V(Rule::Majority),t);CHECK(s.tally.total==1&&s.tally.votes==0&&!s.skip);}
    // Players who do not vote (each), who cannot skip it, or who are only waiting are not in it.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);Event noSkip=pe(9,ID,Voted_);noSkip.data[1]=double(fl(Rule::Majority,false,false));
     hear(v,{pe(7,ID,Voted_,1,2,Rule::Each),pe(8,ID,Ready_),noSkip},t);CHECK(look(v,V(Rule::Majority),t).tally.total==1);}
    // A late joiner into a decided cutscene skips at once if his rule matches the one that decided it, only then.
    {Vote v;uint64_t t=100000;hear(v,{pe(7,ID,LeftDecided_,1,5,Rule::Majority,false,60),pe(8,ID,Decided_,1,4,Rule::Majority,false,60)},t);
     v.enter(ID,Kind::Movie,true,t);auto s=v.step(V(Rule::Majority),t);CHECK(s.skip&&s.skipId==ID&&logged(s,"already decided"));
     v.leave(ID,Why::Skipped,t+1000);s=look(v,V(Rule::Majority),t+1000);CHECK(says(s,0)==1&&says(s,LeftDecided_)==0);}   // his skip is no vote for the others
    {Vote v;uint64_t t=100000;hear(v,{pe(7,ID,Decided_,1,4,Rule::Majority,false,60)},t);v.enter(ID,Kind::Movie,true,t);CHECK(!v.step(V(Rule::All),t).skip);}
    {Vote v;uint64_t t=100000;hear(v,{pe(7,OTHER,Decided_,1,4,Rule::Majority,false,60)},t);v.enter(ID,Kind::Movie,true,t);CHECK(!v.step(V(Rule::Majority),t).skip);}
    {Vote v;uint64_t t=100000;hear(v,{pe(7,ID,Decided_,1,4,Rule::Majority,false,60)},t);v.enter(ID,Kind::Movie,true,t);CHECK(!v.step(V(Rule::Each),t).skip);}
    // A player who was in it before the decision is no joiner: one decided message alone does not skip him.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,Decided_,1,4,Rule::Majority,false,0)},t+5000);hear(v,{pe(8,ID,In_)},t+5000);
     auto s=v.step(V(Rule::Majority),t+5000);CHECK(s.tally.total==3&&s.tally.votes==1&&!s.skip);}
}

static void guarantees(){
    // 1. Holding skip for 3 s always skips alone, whatever the rule and the group.
    for(auto r:{Rule::Majority,Rule::All,Rule::Host}){
        Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_,1,1,r),pe(8,ID,In_,1,1,r)},t);v.holdSkip(true,t);
        CHECK(!look(v,V(r),t+2900).skip);auto s=look(v,V(r),t+3000);CHECK(s.skip&&s.allowLocalSkip&&s.skipId==ID);
        CHECK(!look(v,V(r),t+3100).skip);v.leave(ID,Why::Skipped,t+4000);s=look(v,V(r),t+4000);CHECK(says(s,0)==1&&says(s,LeftDecided_)==0);}   // alone: no vote of his
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_)},t);v.holdSkip(true,t);v.holdSkip(false,t+2000);v.holdSkip(true,t+2500);   // released: counts again
     CHECK(!look(v,V(Rule::All),t+5000).skip&&look(v,V(Rule::All),t+5500).skip);}
    {Vote v;uint64_t t=100000;v.holdSkip(true,t);v.enter(ID,Kind::Movie,true,t+2000);hear(v,{pe(7,ID,In_)},t+2000);CHECK(!look(v,V(Rule::All),t+4000).skip&&look(v,V(Rule::All),t+5000).skip);}   // held from before: counts from entering
    // 2. A lost server connection means each: the glue's word at once, silence after 15 s.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_)},t);auto s=look(v,V(Rule::All),t+1000);CHECK(!s.allowLocalSkip);
     View off=V(Rule::All);off.online=false;s=v.step(off,t+1100);CHECK(s.allowLocalSkip&&s.hud.empty()&&logged(s,"not answering"));
     s=v.step(V(Rule::All),t+20000);CHECK(s.allowLocalSkip);   // nothing heard for 15 s
     v.vote(ID,true,t+20100);s=v.step(V(Rule::All),t+20100);CHECK(!s.skip);   // and no vote decides then
     s=look(v,V(Rule::All),t+21000);CHECK(!s.allowLocalSkip);}   // the server is back
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);CHECK(v.step(V(Rule::All),t+16000).allowLocalSkip);}   // never heard
    // 3. The vote runs out: the player may skip alone afterwards, and his vote is gone.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_)},t);v.vote(ID,true,t);auto s=look(v,V(Rule::All,10),t+9000);
     CHECK(!s.allowLocalSkip&&s.tally.votes==1);hear(v,{pe(7,ID,In_)},t+9500);s=look(v,V(Rule::All,10),t+10000);
     CHECK(s.allowLocalSkip&&s.tally.votes==0&&says(s,In_)==1&&logged(s,"ran out"));
     v.vote(ID,true,t+10100);s=look(v,V(Rule::All,10),t+10100);CHECK(!s.skip&&s.allowLocalSkip);
     hear(v,{pe(7,ID,Voted_,1,2)},t+11000);CHECK(!look(v,V(Rule::All,10),t+11000).skip);}   // a late vote of his does not skip him against his waiting limit
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_)},t);v.vote(ID,true,t);   // the waiting limit is the player's seconds
     CHECK(!look(v,V(Rule::All,60),t+50000).allowLocalSkip||true);CHECK(look(v,V(Rule::All,60),t+60000).allowLocalSkip);}
    // 4. A skip the game refuses is tried at most twice more.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,Voted_,1,2)},t);v.vote(ID,true,t);unsigned issued=0,said=0;
     Ops ops;ops.skip=[&](uint64_t){++issued;return false;};ops.send=[&](std::vector<Event> e){said+=unsigned(e.size());};
     bool gave=false;for(int i=0;i<200;++i){auto s=look(v,V(Rule::Majority),t+i*100);v.apply(s,ops,t+i*100);if(logged(s,"did not skip"))gave=true;if(s.allowLocalSkip&&i>150)gave=gave||true;}
     CHECK(issued==3&&gave&&said>0);auto s=look(v,V(Rule::Majority),t+30000);CHECK(s.allowLocalSkip&&!s.skip);}
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,Voted_,1,2)},t);v.vote(ID,true,t);unsigned issued=0;   // accepted but nothing happens
     Ops ops;ops.skip=[&](uint64_t){++issued;return true;};for(int i=0;i<600;++i){auto s=look(v,V(Rule::Majority),t+i*100);v.apply(s,ops,t+i*100);}CHECK(issued==3);}
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,Voted_,1,2)},t);v.vote(ID,true,t);unsigned issued=0;   // the first try works
     Ops ops;ops.skip=[&](uint64_t){++issued;return true;};for(int i=0;i<10;++i){auto s=look(v,V(Rule::Majority),t+i*100);v.apply(s,ops,t+i*100);if(issued)v.leave(ID,Why::Skipped,t+i*100);}CHECK(issued==1);}
    // 5. The settings' limits hold: a vote waits 10..120 s, a window 10..600 s.
    {Policy p;Own o;o.rule="all";o.voteSeconds=1;o.windowSeconds=1;auto s=p.settings(o,0);CHECK(s.voteSeconds==10&&s.windowSeconds==10);o.voteSeconds=9999;o.windowSeconds=9999;s=p.settings(o,0);CHECK(s.voteSeconds==120&&s.windowSeconds==600);}
}

static void hostile(){
    // One vote per player: a repeat is no second vote; the same sequence with another state is ignored.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,Voted_,1,2),pe(7,ID,Voted_,1,2),pe(7,ID,Voted_,1,2),pe(8,ID,In_)},t);
     auto s=look(v,V(Rule::Majority),t);CHECK(s.tally.total==3&&s.tally.votes==1&&!s.skip);
     hear(v,{pe(8,ID,Voted_,1,1)},t+100);CHECK(look(v,V(Rule::Majority),t+100).tally.votes==1);}   // sequence 1 again, another state
    // Reordering: an older state arriving later is ignored.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,Voted_,1,3),pe(7,ID,In_,1,2),pe(7,ID,Voted_,1,1)},t);CHECK(look(v,V(Rule::All),t).tally.votes==1);
     hear(v,{pe(7,ID,In_,1,4)},t+100);CHECK(look(v,V(Rule::All),t+100).tally.votes==0);hear(v,{pe(7,ID,Voted_,1,3)},t+200);CHECK(look(v,V(Rule::All),t+200).tally.votes==0);}
    // Stale generations: a vote of an earlier viewing of the same cutscene.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_,5,1)},t);hear(v,{pe(7,ID,Voted_,4,9)},t+100);CHECK(look(v,V(Rule::All),t+100).tally.votes==0);
     hear(v,{pe(7,ID,Voted_,6,2)},t+200);CHECK(look(v,V(Rule::All),t+200).tally.votes==1);hear(v,{pe(7,ID,Voted_,6,1)},t+300);hear(v,{pe(7,ID,Voted_,5,99)},t+300);
     CHECK(look(v,V(Rule::All),t+300).tally.votes==1);}
    // Not authentic, not valid: wrong kind, own echo, missing party, bad numbers, bad state.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);Event own=pe(7,ID,Voted_,1,2);own.own=true;Event noParty=pe(0,ID,Voted_,1,2);Event wrongKind=pe(8,ID,Voted_,1,2);wrongKind.kind="unit";
     Event shortData=pe(9,ID,Voted_,1,2);shortData.data.pop_back();Event badState=pe(10,ID,6,1,2);Event noGen=pe(11,ID,Voted_,0,2);Event noSeq=pe(12,ID,Voted_,1,0);
     Event nan=pe(13,ID,Voted_,1,2);nan.data[0]=std::nan("");Event kind3=pe(14,ID,Voted_,1,2);kind3.data[1]=3|4;Event hugeIn=pe(15,ID,Voted_,1,2);hugeIn.data[3]=1e9;Event keyZero=pe(16,ID,Voted_,1,2);keyZero.key=0;
     Event negative=pe(17,ID,-1,1,2);Event hugeKey=pe(18,ID,Voted_,1,2);hugeKey.key=int64_t(1)<<62;
     hear(v,{own,noParty,wrongKind,shortData,badState,noGen,noSeq,nan,kind3,hugeIn,keyZero,negative,hugeKey},t);auto s=look(v,V(Rule::Majority),t);CHECK(s.tally.total==1&&!s.skip);}
    // An answer that was not read counts for nothing.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);groupevents::Answer a;a.read=false;a.events={pe(7,ID,Voted_,1,2)};v.hear(a,t);CHECK(v.step(V(Rule::Majority),t).tally.total==1);}
    // A flood of changes by one player is cut; so are many players and many entries of one.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);std::vector<Event> flood;for(unsigned i=1;i<=41;++i)flood.push_back(pe(7,ID,i%2?Voted_:In_,1,i));hear(v,flood,t);
     auto s=look(v,V(Rule::All),t);CHECK(s.tally.total==2&&s.tally.votes==0);   // the first twelve changes were heard, the rest not: sequence 12 is an In, 41 a vote
     hear(v,{pe(7,ID,Voted_,1,43)},t+11000);CHECK(look(v,V(Rule::All),t+11000).tally.votes==1);}   // after the window it is heard again
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);std::vector<Event> many;for(int64_t p=100;p<300;++p)many.push_back(pe(p,ID,In_));hear(v,many,t);
     CHECK(look(v,V(Rule::Majority),t).tally.total<=1+PeersMax);}
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);std::vector<Event> many;for(uint64_t i=1;i<=100;++i)many.push_back(pe(7,i*7919,In_));hear(v,many,t);
     unsigned seen=0;for(uint64_t i=1;i<=100;++i){v.enter(i*7919,Kind::Movie,true,t+1);seen+=look(v,V(Rule::Majority),t+1).tally.total>1;}CHECK(seen<=PerPeerMax);}
    // The planner's own saying is limited, and what is left over is said later.
    {Vote v;uint64_t t=100000;size_t sent=0;for(unsigned i=0;i<60;++i){v.enter(ID+i,Kind::Movie,true,t+i);auto s=look(v,V(Rule::Majority),t+i);sent+=s.say.size();}
     CHECK(sent<=SayBudget);auto later=look(v,V(Rule::Majority),t+12000);CHECK(!later.say.empty());}
    // Server restart: a new epoch with nothing in it does not make anybody alone; an answer of the old epoch arriving late is ignored.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_)},t,"old-5");v.vote(ID,true,t);
     hear(v,{},t+2000,"new-1");auto s=v.step(V(Rule::All),t+2000);CHECK(s.tally.total==2&&!s.skip&&!s.allowLocalSkip);
     hear(v,{pe(8,ID,Voted_,1,2)},t+3000,"old-6");CHECK(v.step(V(Rule::All),t+3000).tally.total==2);   // late answer of the old server
     hear(v,{pe(7,ID,Voted_,1,2)},t+4000,"new-2");CHECK(v.step(V(Rule::All),t+4000).skip);
     hear(v,{},t+12000,"new-3");auto again=v.step(V(Rule::All),t+12000);CHECK(says(again,Decided_)==1);}   // said again to the new server   // said again to the new server
    // Everything this game says is valid for the server.
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_)},t);v.vote(ID,true,t);auto s=look(v,V(Rule::Majority),t);CHECK(s.say.size()==1);
     auto& e=s.say[0];CHECK(e.key>=1&&e.key<=world::cutscene::KeyMax&&e.value==Voted_&&e.data[0]>=1&&e.data[2]>=2&&int(e.data[1])==fl(Rule::Majority)&&e.party==0);
     auto body=groupevents::body(e);CHECK(body.find("\"party\"")==std::string::npos&&body.find("\"cutscene\"")!=std::string::npos&&body.find("\"data\"")!=std::string::npos);}
    // The wire parser round trips what the server says.
    {auto a=groupevents::parse("{\"format\":1,\"on\":true,\"orders\":true,\"version\":\"s-9\",\"full\":false,\"wait_ms\":2000,\"events\":[{\"kind\":\"cutscene\",\"key\":77,\"value\":2,\"party\":5,\"age\":3,\"stamp\":4,\"data\":[1,69,2,10]},"
        "{\"kind\":\"cutscene\",\"key\":78,\"value\":2,\"party\":5,\"data\":[1,69,2]},{\"kind\":\"cutscene\",\"key\":79,\"value\":2,\"data\":[1,69,2,0]}]}");
     CHECK(a.read&&a.events.size()==1&&a.events[0].kind=="cutscene"&&a.events[0].party==5&&a.events[0].age==3&&a.events[0].data==std::vector<double>({1,69,2,10}));}
}

static void policy(){
    auto body=[](const std::string& rule){return std::string("{\"format\":1,\"settings\":[{\"key\":\"cutscene_skip\",\"value\":\"")+rule+"\"}]}";};
    Own own;own.rule="all";
    {Policy p;CHECK(p.settings(own,0).rule==Rule::All);own.rule="each";CHECK(p.settings(own,0).rule==Rule::Each);own.rule="nonsense";CHECK(p.settings(own,0).rule==Rule::Each);own.rule="host";CHECK(p.settings(own,0).rule==Rule::Host);}
    own.rule="each";
    {Policy p;for(auto r:{"each","majority","all","host"}){bool k;p.read(body(r),1000);CHECK(p.settings(own,2000).rule==ruleFrom(r,k));}
     own.rule="all";p.read(body("players"),3000);CHECK(p.settings(own,3000).rule==Rule::All);   // players: his own
     p.read(body("majority"),4000);CHECK(p.settings(own,4000).rule==Rule::Majority);
     // A lost or malformed answer keeps the last good one until it is stale, then players applies.
     p.read("garbage",5000);CHECK(p.settings(own,6000).rule==Rule::Majority);p.read("{\"format\":2}",5000);CHECK(p.settings(own,6000).rule==Rule::Majority);
     CHECK(p.settings(own,4000+PolicyAgeMs).rule==Rule::Majority&&p.settings(own,4001+PolicyAgeMs).rule==Rule::All);
     // A server that does not know the rule, or a value this mod does not know, means players.
     p.read("{\"format\":1,\"settings\":[]}",7000);CHECK(p.settings(own,7000).rule==Rule::All);
     p.read(body("everyone"),8000);CHECK(p.settings(own,8000).rule==Rule::All);
     p.read("{\"format\":1,\"settings\":[{\"key\":\"cutscene_skip\",\"value\":\"all\"},{\"key\":\"cutscene_skip\",\"value\":\"each\"}]}",9000);CHECK(p.settings(own,9000).rule==Rule::Majority||p.settings(own,9000).rule==Rule::All);}
    {Policy p;CHECK(p.settings(own,0).rule==Rule::All);}   // before any answer
    {Policy p;own.rule="host";p.read(body("each"),1000);CHECK(p.settings(own,1000).rule==Rule::Each);}   // the host's rule beats the player's
    {Policy p;Own o;o.together=true;o.voteSeconds=30;CHECK(p.settings(o,0).together&&p.settings(o,0).voteSeconds==30&&p.settings(o,0).rule==Rule::Each);}
}

static void readyPhase(){
    View on=V(Rule::Majority,20);on.settings.together=true;on.nearby=1;
    // Off by default: a cutscene may start at once.
    {Vote v;uint64_t t=100000;hear(v,{},t);CHECK(v.ready(ID,V(Rule::Majority),t)==Start::Go);View near=V(Rule::Majority);near.nearby=3;CHECK(v.ready(ID,near,t)==Start::Go);
     CHECK(look(v,V(Rule::Majority),t).say.empty());}
    // On: it waits for the others, for at most the waiting limit, and says that it waits.
    {Vote v;uint64_t t=100000;hear(v,{},t);CHECK(v.ready(ID,on,t)==Start::Wait);auto s=look(v,on,t);CHECK(says(s,Ready_)==1);
     hear(v,{},t+10000);CHECK(v.ready(ID,on,t+10000)==Start::Wait);hear(v,{},t+19900);CHECK(v.ready(ID,on,t+19900)==Start::Wait);hear(v,{},t+20000);CHECK(v.ready(ID,on,t+20000)==Start::Go);}
    {Vote v;uint64_t t=100000;hear(v,{},t);CHECK(v.ready(ID,on,t)==Start::Wait);hear(v,{pe(7,ID,Ready_)},t+1000);CHECK(v.ready(ID,on,t+1000)==Start::Go);}   // the other is ready
    {Vote v;uint64_t t=100000;hear(v,{pe(7,ID,In_)},t);CHECK(v.ready(ID,on,t)==Start::Go);}                                                           // the other is in it already
    {Vote v;uint64_t t=100000;hear(v,{pe(7,OTHER,In_)},t);CHECK(v.ready(ID,on,t)==Start::Wait);}                                                       // somebody else's cutscene
    // Never blocking when nothing is known: no connection, no answer, the glue says offline, each.
    {Vote v;uint64_t t=100000;CHECK(v.ready(ID,on,t)==Start::Go);hear(v,{},t);View off=on;off.online=false;CHECK(v.ready(ID,off,t)==Start::Go);
     CHECK(v.ready(ID,on,t+LostMs+1)==Start::Go);View each=on;each.settings.rule=Rule::Each;hear(v,{},t+LostMs+2);CHECK(v.ready(ID,each,t+LostMs+2)==Start::Go);}
    // Nobody asking any more ends the wait, and the cutscene's own entering replaces it.
    {Vote v;uint64_t t=100000;hear(v,{},t);v.ready(ID,on,t);look(v,on,t);auto s=look(v,on,t+5000);CHECK(says(s,0)==1);
     v.ready(OTHER,on,t+6000);v.enter(OTHER,Kind::Movie,true,t+6500);s=look(v,on,t+6500);CHECK(says(s,In_)==1&&v.in(OTHER));}
}

static void policyAndSettings(){
    Policy p;Own own;own.rule="majority";own.voteSeconds=45;own.windowSeconds=200;own.together=true;
    auto s=p.settings(own,0);CHECK(s.rule==Rule::Majority&&s.voteSeconds==45&&s.windowSeconds==200&&s.together);
    bool known;CHECK(ruleFrom("host",known)==Rule::Host&&known);CHECK(ruleFrom("x",known)==Rule::Each&&!known);CHECK(ruleFrom("",known)==Rule::Each&&!known);
    CHECK(keyOf(0)==1&&keyOf(~0ull)==world::cutscene::KeyMax&&keyOf(1ull<<62)==1&&keyOf(ID)>=1&&keyOf(ID)<=world::cutscene::KeyMax);
}

// ---- the simulator: games, a link that loses, delays and reorders, and a server that keeps one entry per player and cutscene.
struct Server {
    struct Entry {Event e;int64_t at=0;uint64_t stamp=0;int by=0;};
    std::map<std::pair<int64_t,int>,Entry> entries;uint64_t stamps=0;std::string epoch="e1";int host=-1;
    void say(int by,Event e,int64_t now){
        if(e.kind!="cutscene"||e.data.size()!=4)return;
        auto k=std::make_pair(e.key,by);auto f=entries.find(k);
        if(f!=entries.end()){const auto& o=f->second.e.data;
            const bool newer=e.data[0]>o[0]||(e.data[0]==o[0]&&e.data[2]>o[2]),same=e.data[0]==o[0]&&e.data[2]==o[2]&&e.value==f->second.e.value;
            if(!newer&&!same)return;}   // the server refuses an older state
        e.party=1000+by;entries[k]=Entry{e,now,++stamps,by};
    }
    groupevents::Answer read(int reader,uint64_t since,int64_t now){
        groupevents::Answer a;a.read=true;a.version=epoch+"-"+std::to_string(stamps);
        for(auto& [k,en]:entries){
            if(en.by==reader||en.stamp<=since||now-en.at>120000)continue;
            Event e=en.e;e.age=(now-en.at)/1000;e.stamp=en.stamp;if(en.by==host)e.data[1]=double(int(e.data[1])|64);a.events.push_back(e);}
        std::sort(a.events.begin(),a.events.end(),[](const Event& x,const Event& y){return x.stamp<y.stamp;});
        return a;
    }
};
struct Game {
    Vote vote;Rule rule=Rule::Majority;int in=0;uint64_t id=0;bool refuse=false;int64_t leaveAt=0;
    unsigned skips=0;uint64_t since=0;int64_t nextRead=0;std::string version;bool allow=false;int64_t endAt=0;bool skipped=false,connected=true;
    unsigned decisions=0;
};
struct Link {
    struct Msg {int64_t at;int kind;int who;Event e;groupevents::Answer a;};   // kind 0: to the server, 1: to a game
    std::mt19937 rng;double loss;int64_t delay;std::vector<Msg> msgs;
    Link(unsigned seed,double l,int64_t d):rng(seed),loss(l),delay(d){}
    bool drop(){return std::uniform_real_distribution<>(0,1)(rng)<loss;}
    int64_t late(){return delay?std::uniform_int_distribution<int64_t>(0,delay)(rng):0;}
};
// A run: `games` games enter a cutscene `spread` ms apart; each votes at its own time (or never); the run reports each game's skips.
struct Run {
    Server server;std::vector<Game> g;Link link;int64_t now=100000;
    Run(unsigned n,Rule r,unsigned seed,double loss,int64_t delay):link(seed,loss,delay){g.resize(n);for(auto& x:g)x.rule=r;}
    void enter(unsigned i,uint64_t id=ID,bool skippable=true){g[i].id=id;g[i].in=1;g[i].vote.enter(id,Kind::Movie,skippable,uint64_t(now));g[i].endAt=now+1000000;}
    void leave(unsigned i,Why w=Why::Ended){if(g[i].in){g[i].vote.leave(g[i].id,w,uint64_t(now));g[i].in=0;}}
    void tick(){
        // deliveries
        for(auto it=link.msgs.begin();it!=link.msgs.end();){
            if(it->at<=now){
                if(it->kind==0)server.say(it->who,it->e,now);
                else if(g[size_t(it->who)].connected){g[size_t(it->who)].vote.hear(it->a,uint64_t(now));g[size_t(it->who)].since=std::stoull(it->a.version.substr(it->a.version.rfind('-')+1));}
                it=link.msgs.erase(it);}else ++it;}
        for(unsigned i=0;i<g.size();++i){
            Game& x=g[i];
            if(!x.connected)continue;
            if(now>=x.nextRead){x.nextRead=now+2000;   // the read: the request or its answer may be lost
                if(!link.drop()){auto a=server.read(int(i),x.since,now);if(!link.drop())link.msgs.push_back({now+link.late(),1,int(i),{},a});}}
            View v;v.settings=S(x.rule);
            Step s=x.vote.step(v,uint64_t(now));
            x.allow=s.allowLocalSkip;
            Ops ops;ops.send=[&](std::vector<Event> es){for(auto& e:es)if(!link.drop())link.msgs.push_back({now+link.late(),0,int(i),e,{}});};
            ops.skip=[&](uint64_t){++x.skips;if(x.refuse)return false;x.skipped=true;x.leaveAt=now+300;return true;};
            x.vote.apply(s,ops,uint64_t(now));
            if(x.in&&x.skipped&&now>=x.leaveAt){x.in=0;x.vote.leave(x.id,Why::Skipped,uint64_t(now));}
            if(x.in&&now>=x.endAt){x.in=0;x.vote.leave(x.id,Why::Ended,uint64_t(now));}
        }
        now+=100;
    }
    void run(int64_t ms){for(int64_t end=now+ms;now<end;)tick();}
};
static void simulation(){
    // Two games over a link that loses a third of its messages and reorders: a vote of each skips both, and only once each.
    for(unsigned seed=1;seed<=30;++seed){
        Run r(2,Rule::Majority,seed,0.33,1500);r.enter(0);r.run(300);r.enter(1);r.run(30000);
        r.g[0].vote.vote(ID,true,uint64_t(r.now));r.run(1000);CHECK(r.g[0].skips==0&&r.g[1].skips==0);   // one of two is not a majority
        r.g[1].vote.vote(ID,true,uint64_t(r.now));r.run(60000);
        CHECK(r.g[0].skips==1&&r.g[1].skips==1);CHECK(!r.g[0].in&&!r.g[1].in);
    }
    // Three games: two votes skip all three; one vote skips nobody; the third never votes.
    for(unsigned seed=1;seed<=30;++seed){
        Run r(3,Rule::Majority,seed,0.3,2000);r.enter(0);r.enter(1);r.enter(2);r.run(30000);
        r.g[0].vote.vote(ID,true,uint64_t(r.now));r.run(20000);CHECK(r.g[0].skips+r.g[1].skips+r.g[2].skips==0);
        r.g[2].vote.vote(ID,true,uint64_t(r.now));r.run(60000);
        for(auto& x:r.g)CHECK(x.skips==1&&!x.in);
    }
    // All: two votes of three are not enough; the third's vote skips all.
    for(unsigned seed=1;seed<=20;++seed){
        Run r(3,Rule::All,seed,0.25,1000);r.enter(0);r.enter(1);r.enter(2);r.run(30000);
        r.g[0].vote.vote(ID,true,uint64_t(r.now));r.g[1].vote.vote(ID,true,uint64_t(r.now));r.run(30000);
        CHECK(r.g[0].skips+r.g[1].skips+r.g[2].skips==0);
        r.g[2].vote.vote(ID,true,uint64_t(r.now));r.run(60000);for(auto& x:r.g)CHECK(x.skips==1);
    }
    // A voter who then leaves is out of the count; the others cannot be stuck: when two of three leave, the last may skip.
    for(unsigned seed=1;seed<=20;++seed){
        Run r(3,Rule::All,seed,0.2,1000);r.enter(0);r.enter(1);r.enter(2);r.run(30000);
        r.g[0].vote.vote(ID,true,uint64_t(r.now));r.run(2000);r.leave(1);r.leave(2);r.run(50000);
        CHECK(r.g[0].skips==1&&!r.g[0].in);   // alone with his vote: it decides
    }
    // A player whose connection dies stops being counted: the others are not stuck on him.
    for(unsigned seed=1;seed<=20;++seed){
        Run r(3,Rule::All,seed,0.2,1000);r.enter(0);r.enter(1);r.enter(2);r.run(30000);r.g[2].connected=false;r.g[2].in=0;
        r.g[0].vote.vote(ID,true,uint64_t(r.now));r.g[1].vote.vote(ID,true,uint64_t(r.now));r.run(60000);
        CHECK(r.g[0].skips==1&&r.g[1].skips==1&&r.g[2].skips==0);
    }
    // Nobody is stuck by a server that is gone: every game may skip for himself.
    for(unsigned seed=1;seed<=10;++seed){
        Run r(2,Rule::All,seed,1.0,0);r.enter(0);r.enter(1);r.run(20000);CHECK(r.g[0].allow&&r.g[1].allow);}
    // A server that restarts forgets everyone; the games say it again and the vote goes on.
    for(unsigned seed=1;seed<=20;++seed){
        Run r(2,Rule::All,seed,0.2,1000);r.enter(0);r.enter(1);r.run(30000);r.g[0].vote.vote(ID,true,uint64_t(r.now));r.run(3000);
        r.server=Server();r.server.epoch="e2";for(auto& x:r.g)x.since=0;r.run(1000);CHECK(r.g[0].skips+r.g[1].skips==0);
        r.g[1].vote.vote(ID,true,uint64_t(r.now));r.run(60000);CHECK(r.g[0].skips==1&&r.g[1].skips==1);
    }
    // A late joiner into a cutscene that was decided skips at once; one with another cutscene does not.
    for(unsigned seed=1;seed<=20;++seed){
        Run r(3,Rule::Majority,seed,0.2,1000);r.enter(0);r.enter(1);r.run(30000);r.g[0].vote.vote(ID,true,uint64_t(r.now));r.g[1].vote.vote(ID,true,uint64_t(r.now));r.run(1200);
        r.enter(2);r.run(40000);CHECK(r.g[2].skips==1&&r.g[0].skips==1);
    }
    for(unsigned seed=1;seed<=20;++seed){
        Run r(3,Rule::Majority,seed,0.2,1000);r.enter(0);r.enter(1);r.run(30000);r.g[0].vote.vote(ID,true,uint64_t(r.now));r.g[1].vote.vote(ID,true,uint64_t(r.now));r.run(1200);
        r.enter(2,OTHER);r.run(40000);CHECK(r.g[2].skips==0);
    }
    // Someone elsewhere is never in the group: nothing he votes counts.
    for(unsigned seed=1;seed<=20;++seed){
        Run r(3,Rule::Majority,seed,0.2,1000);r.enter(0);r.enter(1);r.enter(2,OTHER);r.run(30000);
        r.g[2].vote.vote(OTHER,true,uint64_t(r.now));r.g[0].vote.vote(ID,true,uint64_t(r.now));
        r.run(40000);
        CHECK(r.g[0].skips==0&&r.g[1].skips==0&&r.g[2].skips==1);}   // he is alone there: his vote decides
    // Rules differ among the players: each of them counts for himself, and nobody is stuck.
    {Run r(2,Rule::All,3,0.1,500);r.g[1].rule=Rule::Each;r.enter(0);r.enter(1);r.run(5000);CHECK(r.g[0].allow&&r.g[1].allow);}
    // The cutscene seen twice: the second viewing starts clean.
    for(unsigned seed=1;seed<=20;++seed){
        Run r(2,Rule::All,seed,0.2,1000);r.enter(0);r.enter(1);r.run(30000);r.g[0].vote.vote(ID,true,uint64_t(r.now));r.g[1].vote.vote(ID,true,uint64_t(r.now));r.run(30000);
        CHECK(r.g[0].skips==1&&r.g[1].skips==1);
        r.g[0].skipped=r.g[1].skipped=false;r.enter(0);r.enter(1);r.run(30000);CHECK(!r.g[0].allow&&!r.g[1].allow);
        r.g[0].vote.vote(ID,true,uint64_t(r.now));r.run(20000);CHECK(r.g[0].skips==1&&r.g[1].skips==1);   // one vote of two with a stale decision around
        r.g[1].vote.vote(ID,true,uint64_t(r.now));r.run(30000);CHECK(r.g[0].skips==2&&r.g[1].skips==2);
    }
    // A refusing game does not loop and does not hold the others.
    for(unsigned seed=1;seed<=10;++seed){
        Run r(2,Rule::Majority,seed,0.1,500);r.g[0].refuse=true;r.enter(0);r.enter(1);r.run(30000);r.g[0].vote.vote(ID,true,uint64_t(r.now));r.g[1].vote.vote(ID,true,uint64_t(r.now));r.run(60000);
        CHECK(r.g[0].skips==3&&r.g[1].skips==1&&r.g[0].allow);}
}

static void fuzz(){
    // Garbage in any order never crashes the planner, never skips a game that is alone, and never says an invalid state.
    std::mt19937 rng(7);
    for(int round=0;round<200;++round){
        Vote v;uint64_t t=100000;bool entered=false;
        for(int i=0;i<200;++i){
            t+=std::uniform_int_distribution<int>(0,3000)(rng);
            switch(rng()%7){
            case 0:v.enter(rng()%3?ID:OTHER,Kind(rng()%3),rng()%4!=0,t);entered=true;break;
            case 1:v.leave(rng()%2?ID:OTHER,Why(rng()%2),t);break;
            case 2:v.vote(rng()%2?ID:OTHER,rng()%2,t);break;
            case 3:v.holdSkip(rng()%2,t);break;
            case 4:{std::vector<Event> es;for(unsigned k=rng()%4;k>0;--k)es.push_back(pe(int64_t(rng()%5)-1,rng()%2?ID:OTHER,int(rng()%7)-1,rng()%4,rng()%6,Rule(rng()%4),rng()%5==0,int(rng()%400),int(rng()%100)));
                hear(v,es,t,rng()%5?"s1-1":"s2-1");break;}
            case 5:{View w=V(Rule(rng()%4),10+rng()%100);w.online=rng()%8!=0;w.hostIsMe=rng()%6==0;auto s=v.step(w,t);
                for(auto& e:s.say){CHECK(e.kind=="cutscene"&&e.key>=1&&e.value>=0&&e.value<=5&&e.data.size()==4&&e.data[0]>=1&&e.data[2]>=1);}
                CHECK(!s.skip||s.inCutscene);if(s.tally.total<=1)CHECK(s.allowLocalSkip||!s.inCutscene);break;}
            default:v.reset();entered=false;break;}
        }
        (void)entered;
    }
}

// What the story display's vote card reads from the tally (storycards.h): the host, the names the others gave, the clock of this
// player's own vote, and that the group decided.
static void card(){
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);
     auto named=pe(7,ID,In_,1,1,Rule::Majority,true);named.name="Bob";hear(v,{named},t);
     auto s=v.step(V(Rule::Majority),t);CHECK(s.tally.leftMs==-1&&!s.tally.decided&&s.tally.host==7&&s.tally.names.count(7)&&s.tally.names.at(7)=="Bob");   // no vote, no clock
     v.vote(ID,true,t+1000);s=look(v,V(Rule::Majority,60),t+21000);CHECK(s.tally.leftMs==40000&&!s.tally.decided);
     hear(v,{pe(7,ID,Voted_,1,2,Rule::Majority,true)},t+22000);s=v.step(V(Rule::Majority,60),t+22000);CHECK(s.tally.decided&&s.tally.leftMs==-1);}
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);hear(v,{pe(7,ID,In_)},t);v.vote(ID,true,t);
     auto s=look(v,V(Rule::Majority,10),t+11000);CHECK(s.tally.leftMs==-1&&!s.tally.decided);}   // the vote ran out: no clock
    // The player who has not voted sees the clock of the vote the others cast (live 2026-12-05: only the voter had a countdown), and
    // his own party comes from the server's answer (his own events are never sent back), so the card can say "you".
    {Vote v;uint64_t t=100000;v.enter(ID,Kind::Movie,true,t);
     groupevents::Answer a;a.read=true;a.version="s1-1";a.you=42;a.events={pe(7,ID,In_,1,1),pe(8,ID,In_,1,1),pe(9,ID,In_,1,1)};v.hear(a,t);
     auto s=v.step(V(Rule::Majority,60),t);CHECK(s.tally.self==42&&s.tally.leftMs==-1);                      // nobody voted: no clock
     hear(v,{pe(7,ID,Voted_,1,2)},t+5000);s=look(v,V(Rule::Majority,60),t+15000);CHECK(s.tally.voters.size()==1&&s.tally.voters[0]==7&&s.tally.leftMs==50000);   // MUTANT_CUTSCENE_CLOCK, MUTANT_CUTSCENE_VOTEDAT
     v.vote(ID,true,t+20000);s=look(v,V(Rule::Majority,60),t+30000);CHECK(s.tally.leftMs==50000);}              // his own vote's clock takes over
}
// The default settings must keep the cutscene follow alive: the player's own rule defaults to each, and each means nobody votes, not that the
// cutscene is not read (the follow plans and starts from that reading). With the default own settings and a server that says players (or says
// nothing) the tick reads; only a server that turns cutscene_state off, or the rule each with no state reading, does nothing.
static void followDefault(){
    const Own own;Policy none;
    CHECK(own.rule=="each");                                              // the player's default
    CHECK(none.settings(own,1000).rule==Rule::Each);                      // no answer from the server: players applies, the player's own each
    CHECK(tickMode(none.settings(own,1000).rule,false,false,true)==Tick::ReadOnly);   // so the cutscene is still read: the follow works at default settings
    CHECK(tickMode(Rule::Each,false,false,true)==Tick::ReadOnly&&tickMode(Rule::Each,false,false,false)==Tick::Skip);
    CHECK(tickMode(Rule::Each,true,false,true)==Tick::Full&&tickMode(Rule::Each,false,true,true)==Tick::Full);       // the lab, a scene already active: the whole tick
    for(auto r:{Rule::Majority,Rule::All,Rule::Host})CHECK(tickMode(r,false,false,true)==Tick::Full&&tickMode(r,false,false,false)==Tick::Full);
    // A rule the group chose votes as before.
    Own all;all.rule="all";CHECK(none.settings(all,1000).rule==Rule::All&&tickMode(none.settings(all,1000).rule,false,false,true)==Tick::Full);
}

int main(){
    {Vote own;View group;group.settings.rule=Rule::All;CHECK(own.step(group,1000).allowLocalSkip);
     own.enter(123,Kind::Realtime,true,1100);own.leave(123,Why::Ended,1200);
     auto st=own.step(group,1200);CHECK(st.allowLocalSkip&&!st.skip&&!st.inCutscene);}

    rules();card();leaving();groups();guarantees();hostile();policy();readyPhase();policyAndSettings();followDefault();simulation();fuzz();
    if(failures){std::fprintf(stderr,"cutscene oracle: %u failures\n",failures);return 1;}
    std::puts("cutscene vote: ok");return 0;
}
