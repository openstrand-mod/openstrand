// The story fact mirror (storyfacts.h): the list against the server's, the wire, the rules for one fact, the per-game state over
// scenarios (rising facts, scene conditions, success facts, followed cutscenes, falling edges, a game far behind, a game that
// puts a value back, a lost say), several games and the server's merge together (the same world/storyfacts.h merge the server
// runs), and the resolver over fake memory.
#include "storyfacts.h"
#include "../world/storyfacts.h"
#include "../data/story/native/story_catalogue.hpp"
#include "../common/test_support.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
using namespace mod::storyfacts;
namespace wsf=world::storyfacts;
namespace {
int firstWhere(const std::function<bool(const Info&)>& want,int skip=0){
    for(int i=0;i<count();++i)if(want(info(i))&&skip--==0)return i;
    CHECK(false);return 0;
}
int firstC(int skip=0){return firstWhere([](const Info& f){return f.cls==C&&!f.isInt;},skip);}
int firstP(int skip=0){return firstWhere([](const Info& f){return f.cls==P&&!f.isInt&&!f.success;},skip);}
int firstF(int skip=0){return firstWhere([](const Info& f){return f.cls==F&&!f.isInt;},skip);}
int firstSuccess(){return firstWhere([](const Info& f){return f.success&&f.mission>0&&!f.isInt;});}

void list(){
    CHECK(count()==158&&info(-1).idx==-1&&info(158).idx==-1);
    // The mod's list is the server's, row for row: the same ids, kinds, classes and rising flags.
    const auto& rows=wsf::rows();CHECK(size_t(count())==rows.size());
    for(int i=0;i<count()&&size_t(i)<rows.size();++i){
        const Info& f=info(i);const wsf::Row& r=rows[size_t(i)];
        CHECK(f.idx==i&&f.id==r.id&&f.isInt==(r.kind==wsf::Int)&&f.cls==int(r.cls)&&f.rising==r.rising&&std::strcmp(f.name,r.name)==0);
        CHECK(indexOfId(f.id)==i&&indexOfGuid(f.guid.data())==i);
        CHECK(f.rising==(f.cls!=C));
    }
    CHECK(indexOfId(0)==-1&&indexOfId(99)==-1);
    // Names: the success class (including the game's _sucsses spelling), multi-mission names, folder numbers and catalogue DisplayNos.
    CHECK(successName("ldfp_00270_success")&&successName("ldfp_00370_sucsses")&&successName("ldfp_00085_cleared")&&successName("ldfp_00820_mission_success")&&successName("ldfp_01010_nxt_porter_rescued"));
    CHECK(!successName("ldfp_00020_progress")&&!successName(nullptr));
    CHECK(missionOfName("ldfp_00130_success")==130&&missionOfName("ldf_00010_Cs00S00100_AlreadyPlaying")==10&&missionOfName("ldf_story_progression_int")==-1&&missionOfName("ldfp_after_ending")==-1&&missionOfName(nullptr)==-1);
    CHECK(multiMissionName("ldfp_00590_530_540_560_cleared")&&multiMissionName("ldfp_00100_00200_success"));
    CHECK(!multiMissionName("ldfp_00020_success")&&!multiMissionName("ldfp_00060_tmn_event_02_end")&&!multiMissionName("ldfp_00500_finished_radio_020")&&!multiMissionName(nullptr));
    CHECK(catalogueOrderForMission(20)==2&&catalogueOrderForMission(85)==10&&catalogueOrderForMission(270)==38&&catalogueOrderForMission(615)==65&&catalogueOrderForMission(660)==70&&catalogueOrderForMission(820)==79);
    CHECK(catalogueOrderForMission(370)==0&&catalogueOrderForMission(1010)==0&&catalogueOrderForMission(-1)==0);
    int successes=0,verified=0,multi=0;
    for(int i=0;i<count();++i){
        const Info& f=info(i);
        if(f.success){
            ++successes;
            CHECK(f.cls!=C&&f.mission>0);
            if(f.multiMission){++multi;CHECK(f.orderId==0);}
            else if(f.orderId>0){++verified;CHECK(std::strcmp(f.name,"ldfp_00020_success")==0&&f.orderId==20&&f.catalogueOrder==2);}
        }
    }
    CHECK(successes==13&&verified==1&&multi==1);
    // No play fact is on the list (play facts are never mirrored): none of a demo row's play fact GUIDs is.
    for(int i=0;i<st::storycat::kDemoCount;++i){const auto* d=st::storycat::Demo(i);if(!st::storycat::GuidZero(d->play))CHECK(indexOfGuid(d->play)==-1);}
}
void wire(){
    const int p=firstP();
    auto e=toEvent(p,1);CHECK(e.kind=="fact"&&e.key==info(p).id&&e.value==1&&e.party==0&&e.data.empty());
    mod::groupevents::Event in=e;in.name="ann";in.age=3;in.own=true;in.leader=true;
    auto h=fromEvent(in);CHECK(h.ok&&h.idx==p&&h.value==1&&h.own&&h.leader&&h.name=="ann"&&h.ageMs==3000);
    CHECK(!toEvent(-1,1).kind.size()&&!toEvent(999,1).kind.size());
    in.value=2;CHECK(!fromEvent(in).ok);                                   // a bool of 2
    in.value=-1;CHECK(!fromEvent(in).ok);
    in.value=1;in.key=12345;CHECK(!fromEvent(in).ok);                       // not on the list
    in.key=0;CHECK(!fromEvent(in).ok);
    in.key=info(p).id;in.kind="cutplan";CHECK(!fromEvent(in).ok);
    const int g=firstWhere([](const Info& f){return f.isInt;});
    in.kind="fact";in.key=info(g).id;in.value=40;CHECK(fromEvent(in).ok);in.value=wsf::ValueMax+1;CHECK(!fromEvent(in).ok);
    // Through the courier's parser: what the server says is what the mod reads.
    auto a=mod::groupevents::parse(R"({"format":1,"version":"v","events":[{"kind":"fact","key":)"+std::to_string(info(p).id)+R"(,"value":1,"age":2,"stamp":5,"name":"bob","own":false,"leader":true},{"kind":"fact","key":0,"value":1}]})");
    CHECK(a.read&&a.events.size()==1&&a.events[0].leader&&a.events[0].age==2&&a.events[0].name=="bob"&&a.events[0].stamp==5);
    CHECK(mod::groupevents::body(toEvent(p,1))==std::string(R"({"kind":"fact","key":)")+std::to_string(info(p).id)+R"(,"value":1})");
}
void rules(){
    auto in=[](int cls,bool rising,int srv,int loc){DecideIn d;d.cls=cls;d.rising=rising;d.srv=srv;d.loc=loc;d.missionHere=-1;return d;};
    CHECK(decide(in(P,true,1,1)).act==Act::None);
    CHECK(decide(in(P,true,1,0)).act==Act::Set);                            // a rise
    CHECK(decide(in(P,true,0,1)).act==Act::Refuse);                         // a rising fact never falls
    {auto d=in(G,true,9,5);d.isInt=true;CHECK(decide(d).act==Act::Set);d.srv=3;CHECK(decide(d).act==Act::Refuse);}
    {auto d=in(P,true,1,0);d.success=true;d.missionHere=1;CHECK(decide(d).act==Act::Refuse);d.missionHere=-1;CHECK(decide(d).act==Act::Refuse);d.missionHere=0;CHECK(decide(d).act==Act::Set);}
    {auto d=in(P,true,1,0);d.ownerFollowed=true;CHECK(decide(d).act==Act::Defer);}
    {auto d=in(F,true,1,0);d.ownerRunning=true;CHECK(decide(d).act==Act::Defer);d.ownerRunning=false;CHECK(decide(d).act==Act::Set);}
    {auto d=in(C,false,1,0);CHECK(decide(d).act==Act::Defer);d.readerFollowed=true;CHECK(decide(d).act==Act::Set);   // a scene condition: only for a followed cutscene that reads it
     d=in(C,false,0,1);d.readerFollowed=true;CHECK(decide(d).act==Act::Set);d.readerBusy=true;CHECK(decide(d).act==Act::Defer);   // a falling edge waits for a busy scene
     d.readerBusy=false;d.ownerFollowed=true;CHECK(decide(d).act==Act::Defer);}
}

// ---- several games and the server
struct Game {
    Mirror m;std::map<int,int> world;std::set<int> ownerFollowed,readerFollowed,ownerRunning,readerBusy;std::map<int,int> missions;
    bool apply=true,inWorld=true;std::vector<std::string> log;std::vector<int> setOrder;
    std::optional<Reach> reach;                                               // how far this game's own story is; unset: not asked
    std::map<int,int> putBack;                                                // idx -> value the game's own code puts back after a set
    Step tick(double now){
        Env env;env.inWorld=inWorld;env.apply=apply;
        env.read=[&](int i){auto f=world.find(i);return f==world.end()?Look{}:Look{true,f->second};};
        env.ownerFollowed=[&](int i){return ownerFollowed.count(i)>0;};env.readerFollowed=[&](int i){return readerFollowed.count(i)>0;};
        env.ownerRunning=[&](int i){return ownerRunning.count(i)>0;};env.readerBusy=[&](int i){return readerBusy.count(i)>0;};
        env.missionHere=[&](int mission){auto f=missions.find(mission);return f==missions.end()?-1:f->second;};
        if(reach)env.ahead=[&](int i){return !passed(*reach,storyOf(info(i).name));};
        auto s=m.step(env,now);
        for(auto& l:s.log)log.push_back(l);
        for(auto& x:s.set){world[x.idx]=x.value;m.applied(x.idx,true,now);setOrder.push_back(x.idx);}
        return s;
    }
    void afterSet(int idx){auto f=putBack.find(idx);if(f!=putBack.end())world[idx]=f->second;}
};
struct Group {
    std::vector<Game> games;std::map<int,wsf::Held> held;double now=1000;bool drop=false;size_t leader=size_t(-1);std::vector<int> saidCount;
    explicit Group(size_t n):games(n),saidCount(n,0){}
    // One round: every game looks, its says reach the server in game order, then every game hears the whole set.
    void round(double dt=250){
        now+=dt;
        std::vector<std::pair<size_t,Say>> said;
        for(size_t g=0;g<games.size();++g){auto s=games[g].tick(now);for(auto& x:s.say){said.push_back({g,x});++saidCount[g];}
            for(auto& x:s.set)games[g].afterSet(x.idx);}
        if(!drop)for(auto& [g,x]:said){
            const Info& f=info(x.idx);const wsf::Row* row=wsf::find(f.id);wsf::Held cur;auto it=held.find(x.idx);if(it!=held.end())cur=it->second;
            auto v=wsf::merge(row,cur,x.value,g==leader,int64_t(now/1000));
            if(v.take){wsf::Held h;h.have=true;h.value=x.value;h.leader=g==leader;h.at=int64_t(now/1000);held[x.idx]=h;sets[x.idx]=now;}
        }
        for(auto& [idx,h]:held)for(size_t g=0;g<games.size();++g){
            Heard hd;hd.ok=true;hd.idx=idx;hd.value=int(h.value);hd.leader=h.leader;hd.ageMs=now-sets[idx];games[g].m.hear(hd,now);}
    }
    void rounds(int n,double dt=250){for(int i=0;i<n;++i)round(dt);}
    std::map<int,double> sets;
    int total(){int n=0;for(int c:saidCount)n+=c;return n;}
};

void convergence(){
    const int p0=firstP(0),p1=firstP(1),f0=firstF(0);
    Group g(3);
    g.games[0].world={{p0,1},{p1,1},{f0,0}};g.games[1].world={{p0,0},{p1,1},{f0,1}};g.games[2].world={{p0,0},{p1,0},{f0,0}};
    g.rounds(40);
    for(auto& x:g.games)CHECK(x.world[p0]==1&&x.world[p1]==1&&x.world[f0]==1);
    // Quiet: nothing more is said or set.
    const int said=g.total();size_t sets=0;for(auto& x:g.games)sets+=x.setOrder.size();
    g.rounds(80);size_t sets2=0;for(auto& x:g.games)sets2+=x.setOrder.size();
    CHECK(g.total()==said&&sets==sets2);
    // Progress made later in one game reaches the others once, and nobody says it back.
    const int p2=firstP(2);for(auto& x:g.games)x.world[p2]=0;g.rounds(4);
    g.games[1].world[p0]=1;g.games[1].world[p2]=1;g.rounds(40);
    for(auto& x:g.games)CHECK(x.world[p2]==1);
    CHECK(g.saidCount[0]==g.saidCount[0]);                                         // (said counts are per game; the next check is the echo)
    const int before=g.total();g.rounds(60);CHECK(g.total()==before);
    // A rising fact that falls in one game's own code is not said (and the group keeps its value); the game is not forced back
    // (a rising fact it holds lower than the group is applied again).
    g.games[0].world[p2]=0;g.rounds(40);CHECK(g.held[p2].value==1&&g.games[0].world[p2]==1);
    // The first game with progress and the server never told: it is said once the game starts to look.
    Group late(2);late.games[1].world={{p0,1}};late.rounds(20);CHECK(late.held[p0].value==1);
}
void sceneConditions(){
    const int c=firstC();
    Group g(3);g.leader=0;
    for(auto& x:g.games)x.world[c]=0;
    g.games[1].readerFollowed={c};                                               // game 1 follows a cutscene that reads it
    g.rounds(8);
    g.games[0].world[c]=1;g.rounds(12);                                           // the leader's world turns it on
    CHECK(g.held[c].value==1&&g.games[1].world[c]==1&&g.games[2].world[c]==0);    // only the follower takes it
    int said2=g.saidCount[2];g.rounds(60);CHECK(g.saidCount[2]==said2);            // the game that did not take it does not say it back
    bool told=false;for(auto& l:g.games[2].log)if(l.find("applied only for a cutscene followed here")!=std::string::npos)told=true;CHECK(told);
    int logs=int(g.games[2].log.size());g.rounds(40);CHECK(int(g.games[2].log.size())==logs);   // told once
    // A falling edge waits for a busy scene.
    g.games[1].readerBusy={c};g.games[0].world[c]=0;g.rounds(12);CHECK(g.held[c].value==0&&g.games[1].world[c]==1);
    g.games[1].readerBusy.clear();g.rounds(12);CHECK(g.games[1].world[c]==0);
    // The leader's change stands against another player's opposite change at once; the loser does not say it again.
    g.games[0].world[c]=1;g.round();g.games[2].world[c]=0;g.round(100);
    g.rounds(120);CHECK(g.held[c].value==1);
    const int said3=g.saidCount[2];g.rounds(120);CHECK(g.saidCount[2]==said3);
}
void successFacts(){
    const int s=firstSuccess();const int mission=info(s).mission;
    Group g(3);
    g.games[0].world[s]=1;for(int i=1;i<3;++i)g.games[size_t(i)].world[s]=0;
    g.games[1].missions[mission]=1;                                               // in progress there
    g.games[2].missions[mission]=0;                                               // not in progress here
    g.rounds(20);
    CHECK(g.games[1].world[s]==0&&g.games[2].world[s]==1);
    g.games[1].missions[mission]=0;g.rounds(10);CHECK(g.games[1].world[s]==1);
    Group u(2);u.games[0].world[s]=1;u.games[1].world[s]=0;u.rounds(20);CHECK(u.games[1].world[s]==0);   // not known: kept
}
void followed(){
    const int f=firstF();
    Group g(2);g.games[0].world[f]=0;g.games[1].world[f]=0;g.games[1].ownerFollowed={f};
    g.games[0].world[f]=1;g.rounds(20);CHECK(g.held[f].value==1&&g.games[1].world[f]==0);   // its cutscene is followed in game 1: the fact waits
    g.games[1].ownerFollowed.clear();g.rounds(12);CHECK(g.games[1].world[f]==1);
    // The own change of a followed row is said only after it ends.
    Group h(2);h.games[0].world[f]=0;h.games[1].world[f]=0;h.rounds(4);h.games[0].ownerFollowed={f};h.games[0].world[f]=1;h.rounds(20);
    CHECK(h.held.count(f)==0);h.games[0].ownerFollowed.clear();h.rounds(10);CHECK(h.held[f].value==1);
    // A network that runs here holds a rising F fact.
    Group r(2);r.games[0].world[f]=1;r.games[1].world[f]=0;r.games[1].ownerRunning={f};r.rounds(20);CHECK(r.games[1].world[f]==0);
    r.games[1].ownerRunning.clear();r.rounds(10);CHECK(r.games[1].world[f]==1);
}
// A friend hands in order 10 first (live 2026-12-19): the facts of the cutscenes behind it, and of order 20, rise in the group
// while this game still has order 10 to finish. Set here, its story skipped them all and order 20 never began.
void ownStoryFirst(){
    using mod::orders::Order;
    auto order=[](uint64_t id,uint16_t state,uint8_t result,uint8_t detail){Order o;o.id=id;o.state=state;o.result=result;o.detail=detail;return o;};
    const std::vector<Order> open={order(10,4,2,0),order(20,1,1,0),order(30,1,1,0),order(20615,4,4,0),order(601003,4,4,2)};
    CHECK(storyOf("ldfp_00020_progress")==20&&storyOf("ldfp_scn_00600_demo_pr_01_unload")==600&&storyOf("scn_00010_unload_demo_cs00s00300")==10&&
          storyOf("ldfp_00590_530_540_560_cleared")==590&&storyOf("ldf_story_progression_int")==-1&&storyOf("ldfp_after_ending")==-1&&storyOf(nullptr)==-1);
    auto r=reachOf(open);CHECK(r.known&&r.furthest==10&&!passed(r,10)&&!passed(r,20));
    // Between two orders (10 handed in, its cutscenes playing, 20 not begun) nothing of either is over yet.
    auto between=open;between[0]=order(10,1,4,0);r=reachOf(between);CHECK(r.completed.count(10)&&!passed(r,10)&&!passed(r,20));
    auto next=between;next[1]=order(20,4,2,0);r=reachOf(next);CHECK(passed(r,10)&&!passed(r,20));
    // A sub order taken early says nothing about the main row; the Director's Cut orders count by themselves; no table, no fact.
    auto sub=open;sub.push_back(order(85,4,2,1));CHECK(!passed(reachOf(sub),10));
    auto dc=open;dc.push_back(order(1010,1,4,1));CHECK(passed(reachOf(dc),1010)&&!passed(reachOf(dc),1020)&&!passed(reachOf(dc),10));
    CHECK(!reachOf({}).known&&!passed(reachOf({}),10)&&!passed(reachOf(next),-1));
    const auto named=[](const char* n){return firstWhere([&](const Info& f){return std::strcmp(f.name,n)==0;});};
    const int seen=named("ldf_00010_Cs00S00300_AlreadyPlaying"),unload=named("scn_00010_unload_demo_cs00s00300"),later=named("ldfp_00020_play_sqCs01S00100_AlreadyPlayed"),c=firstC();
    Group g(2);g.games[1].reach=reachOf(open);g.games[1].readerFollowed={c};
    g.games[0].world[c]=0;g.games[1].world[c]=0;g.rounds(4);g.games[0].world[c]=1;
    for(int i:{seen,unload,later}){g.games[0].world[i]=1;g.games[1].world[i]=0;}
    g.rounds(40);
    for(int i:{seen,unload,later})CHECK(g.held[i].value==1&&g.games[1].world[i]==0);
    CHECK(g.games[1].world[c]==1);                                                 // a followed cutscene still gets its conditions
    g.games[1].reach=reachOf(between);g.rounds(40);CHECK(g.games[1].world[seen]==0&&g.games[1].world[later]==0);
    g.games[1].reach=reachOf(next);g.rounds(40);CHECK(g.games[1].world[seen]==1&&g.games[1].world[unload]==1&&g.games[1].world[later]==0);   // past it: a fact that was missed is made up
    bool told=false;for(auto& l:g.games[1].log)if(l.find("not past its order yet")!=std::string::npos)told=true;CHECK(told);
}
void farBehind(){
    std::vector<int> fs;for(int i=0;i<count()&&int(fs.size())<FarBehind+1;++i)if(info(i).cls==F&&!info(i).isInt)fs.push_back(i);
    CHECK(int(fs.size())==FarBehind+1);
    const int c=firstC();
    Group g(2);g.games[1].readerFollowed={c};
    g.games[0].world[c]=0;g.games[1].world[c]=0;g.rounds(4);
    for(int i:fs){g.games[0].world[i]=1;g.games[1].world[i]=0;}
    g.games[0].world[c]=1;
    g.rounds(30);
    int set=0;for(int i:fs)if(g.games[1].world[i]==1)++set;
    CHECK(set==0&&g.games[1].m.status().farBehind);                                // far behind: none is set
    CHECK(g.games[1].world[c]==1);                                                  // a scene condition for a followed cutscene is not progress
    int told=0;for(auto& l:g.games[1].log)if(l.find("far behind")!=std::string::npos)++told;CHECK(told==1);
    // The boundary: exactly FarBehind facts differ: they are set.
    Group h(2);for(int k=0;k<FarBehind;++k){h.games[0].world[fs[size_t(k)]]=1;h.games[1].world[fs[size_t(k)]]=0;}h.rounds(40);
    int set2=0;for(int k=0;k<FarBehind;++k)if(h.games[1].world[fs[size_t(k)]]==1)++set2;CHECK(set2==FarBehind&&!h.games[1].m.status().farBehind);
    // Sets are made at most SetsPerTick at a time.
    Group i(2);for(int k=0;k<FarBehind;++k){i.games[0].world[fs[size_t(k)]]=1;i.games[1].world[fs[size_t(k)]]=0;}
    i.games[0].tick(1);i.games[1].tick(1);i.round();   // everything said and heard
    size_t before=i.games[1].setOrder.size();i.round();CHECK(i.games[1].setOrder.size()-before<=size_t(SetsPerTick));
}
void echoAndPutBack(){
    const int p=firstP();
    Group g(2);g.games[0].world[p]=1;g.games[1].world[p]=0;
    g.games[1].putBack[p]=0;                                                        // the game's own code undoes the set
    g.rounds(60);
    CHECK(g.held[p].value==1&&g.saidCount[1]==0);                                   // not said back
    CHECK(g.games[1].setOrder.size()<=size_t(RetryMax)+1);                          // and not set for ever
    bool told=false;for(auto& l:g.games[1].log)if(l.find("puts it back")!=std::string::npos||l.find("kept")!=std::string::npos)told=true;CHECK(told);
    // A scene condition put back by the game in the settle window is not said either.
    const int c=firstC();
    Group h(2);h.leader=0;h.games[0].world[c]=0;h.games[1].world[c]=0;h.games[1].readerFollowed={c};h.rounds(4);
    h.games[0].world[c]=1;h.games[1].putBack[c]=0;h.rounds(40);
    CHECK(h.saidCount[1]==0&&h.held[c].value==1);
}
void settled(){
    // A game said a scene condition; a later entry from another writer won: the game does not say its value again.
    const int c=firstC();Game g;g.world[c]=0;g.tick(0);g.world[c]=1;auto s=g.tick(250);CHECK(s.say.size()==1);
    Heard h;h.ok=true;h.idx=c;h.value=0;h.ageMs=100;g.m.hear(h,2000);       // newer than the say
    int said=0;for(double t=2250;t<40000;t+=250)said+=int(g.tick(t).say.size());CHECK(said==0);
    // An entry older than the say (the say is lost or on its way) does not settle it: said again.
    Game k;k.world[c]=0;k.tick(0);k.world[c]=1;k.tick(5000);Heard o=h;o.ageMs=5000;k.m.hear(o,6000);
    said=0;for(double t=6250;t<40000;t+=250)said+=int(k.tick(t).say.size());CHECK(said>=1);
}
void lostSay(){
    const int p=firstP();
    Group g(2);g.games[0].world[p]=1;g.games[1].world[p]=0;g.drop=true;g.rounds(8);CHECK(g.held.count(p)==0&&g.saidCount[0]==1);
    g.rounds(30);CHECK(g.saidCount[0]==1);                                           // not before ResayMs
    g.rounds(10);CHECK(g.saidCount[0]>=2);                                           // said again
    g.drop=false;g.rounds(40);CHECK(g.held[p].value==1&&g.games[1].world[p]==1);
    // A game that is not in the world, or has the feature off, does nothing.
    Group h(1);h.games[0].world[p]=1;h.games[0].inWorld=false;h.rounds(20);CHECK(h.total()==0);
    Group o(2);o.games[0].world[p]=1;o.games[1].world[p]=0;o.games[1].apply=false;o.rounds(20);CHECK(o.games[1].world[p]==0&&o.games[1].m.status().pending>=1);   // the writes off: counted, not made
    // A new world: the old reads are not edges; progress held there is said.
    Group w(2);w.games[0].world[p]=0;w.games[1].world[p]=0;w.rounds(10);
    w.games[0].m.newWorld();w.games[0].world[p]=1;w.rounds(10);CHECK(w.held[p].value==1);
}
// ---- the resolver over fake memory
struct Fake : testsup::Memory {
    const uint64_t base=0x140000000,reg=0x101000,arr=0x102000,inst=0x103000,res=0x104000,nodes=0x105000,node=0x106000,fact=0x107000;
    const uint64_t db=0x108000,ctxTable=0x109000,ctx=0x10a000,boolMap=0x10b000,intMap=0x10c000;
    mod::discovery::Sampler sampler;
    Fake():sampler([this](uint64_t a,void* o,size_t n){return read(a,o,n);},base){}
    void q(uint64_t a,uint64_t v){put(a,v);}
    void setup(int idx){
        using namespace mod::cutfollow;
        q(base+NetRegistry,reg);put(reg,int32_t(1));q(reg+8,arr);q(arr,inst);
        q(inst+NetRes,res);zero(res+ResGuid,16);put(inst+NetBusyA,int32_t(0));q(inst+NetBusyB,0);q(inst+NetBusyC,0);put(inst+NetStarted,uint8_t(1));
        put(res+ResNodesN,uint32_t(1));q(res+ResNodes,nodes);q(nodes,node);q(node,base+BoolNodeVtable);q(node+NodeFact,fact);q(fact,base+BoolFactVtable);
        put_bytes(fact+FactGuid,info(idx).guid.data(),16);
    }
    // The documented FactDatabase global-context maps over the same fake image (mod/game_offsets.md, "Story progress"):
    // the context table at db+0x20 (0x20-byte rows), the Global context record, then its bool map at ctx+0xb0 and int
    // map at ctx+0x50 (0x18-byte rows, GUID at +4, value at +0x14). One bool fact and one integer fact are held.
    void mapBool(const uint8_t* guid,int value,uint32_t slot=1){
        uint64_t row=boolMap+size_t(slot)*0x18;put(row,uint32_t(0x80000000u|slot));
        put_bytes(row+4,guid,16);put(row+0x14,uint8_t(value));
    }
    void setupMaps(int boolIdx,int boolValue,int intIdx,int intValue){
        using namespace mod::cutfollow;
        std::array<uint8_t,16> key{};for(int i=0;i<16;++i)key[i]=uint8_t(0x40+i);
        q(base+FactDatabase,db);put_bytes(base+FactContext,key.data(),16);
        zero(db,0x30);q(db+0x20,ctxTable);put(db+0x2c,uint32_t(4));
        zero(ctxTable,4*0x20);
        put(ctxTable,uint32_t(0x80000001));put_bytes(ctxTable+8,key.data(),16);q(ctxTable+0x18,ctx);
        q(ctx+0xb0,boolMap);put(ctx+0xbc,uint32_t(4));q(ctx+0x50,intMap);put(ctx+0x5c,uint32_t(4));
        zero(boolMap,4*0x18);zero(intMap,4*0x18);
        if(boolIdx>=0){put(boolMap,uint32_t(0x80000002));put_bytes(boolMap+4,info(boolIdx).guid.data(),16);put(boolMap+0x14,uint8_t(boolValue));}
        if(intIdx>=0){put(intMap,uint32_t(0x80000003));put_bytes(intMap+4,info(intIdx).guid.data(),16);put(intMap+0x14,int32_t(intValue));}
    }
};
void resolver(){
    namespace cf=mod::cutfollow;using cf::Reader;
    const int p=firstP();
    Fake f;f.setup(p);Reader reader(f.sampler);int value=0;uint64_t setTo=99;
    Api api;api.getBool=[&](uint64_t a){return a==f.fact?value:-1;};api.setBool=[&](uint64_t a,bool v){if(a!=f.fact)return false;value=v;setTo=v;return true;};
    Resolver r(reader,api,f.sampler);
    r.refresh();CHECK(r.resolved()==1);
    auto l=r.read(p);CHECK(l.known&&l.value==0);value=1;l=r.read(p);CHECK(l.known&&l.value==1);
    CHECK(!r.read(firstP(1)).known);                                                // another fact of the list is not here
    CHECK(r.set(p,0)&&setTo==0&&!r.set(p,2)&&!r.set(firstP(1),1));
    // A fact object that no longer has its class or GUID is never read or set.
    f.put(f.fact+cf::FactGuid,uint8_t(0x55));CHECK(!r.read(p).known&&!r.set(p,1));
    Fake g;g.setup(p);Reader reader2(g.sampler);Resolver r2(reader2,api,g.sampler);r2.refresh();g.q(g.fact,g.base+0x1234);CHECK(!r2.read(p).known);
    // An unreadable registry resolves nothing; a network-only integer fact is not resolved.
    Fake h;h.setup(p);Reader reader3(h.sampler);Resolver r3(reader3,api,h.sampler);h.deny(h.base+cf::NetRegistry,8);r3.refresh();CHECK(r3.resolved()==0);
    const int gi=firstWhere([](const Info& x){return x.isInt;});Fake k;k.setup(gi);Reader reader4(k.sampler);Resolver r4(reader4,api,k.sampler);r4.refresh();CHECK(r4.resolved()==0);
    // The FactDatabase's global-context maps are the second source: a bool fact no loaded network references and the
    // integer fact resolve from them; the network's own object still wins; a rising boolean the map does not hold has not
    // risen (0), any other absent fact stays unknown, and without a fact object of our own nothing is set.
    Api anyApi;anyApi.getBool=[&](uint64_t a){return a?0:-1;};anyApi.setBool=[&](uint64_t,uint64_t){return false;};
    const int absent=firstP(1);
    {Fake m;m.setup(p);m.setupMaps(p,1,gi,7);Reader rd(m.sampler);Resolver rm(rd,anyApi,m.sampler);rm.refresh();
     CHECK(rm.resolved()==2);
     auto x=rm.read(p);CHECK(x.known&&x.value==0);                                  // the network BooleanFact wins over the map
     x=rm.read(gi);CHECK(x.known&&x.value==7);                                      // the integer map resolves an integer fact
     x=rm.read(absent);CHECK(x.known&&x.value==0&&!rm.set(absent,1));}
    {Fake m;m.setup(p);m.setupMaps(absent,1,gi,7);Reader rd(m.sampler);Resolver rm(rd,anyApi,m.sampler);rm.refresh();
     auto x=rm.read(absent);CHECK(x.known&&x.value==1);                             // a fact no loaded network references
     x=rm.read(firstP(2));CHECK(x.known&&x.value==0);
     const int scene=firstWhere([](const Info& y){return y.cls==C;});CHECK(!rm.read(scene).known);      // a two-way fact's default is not known
     auto d=rm.diagnose(false);CHECK(d.database&&d.context&&d.mapResolved==2&&d.boolEntries==1&&d.intEntries==1);
     CHECK(d.detail.find("FactDatabase global maps")!=std::string::npos);}
    {Fake m;m.setupMaps(absent,1,gi,7);Reader rd(m.sampler);Resolver rm(rd,anyApi,m.sampler);rm.refresh();
     CHECK(rm.resolved()==2);
     auto d=rm.diagnose(false);CHECK(d.category==std::string("resolved")&&!d.manager&&d.mapResolved==2);}
    // A fact no loaded network holds is raised through our own object, in the constructor's layout, and read back from the map.
    {Fake m;m.setup(p);m.setupMaps(-1,0,gi,7);Reader rd(m.sampler);StandIn last{};int calls=0;bool stores=true;
     Api own;own.getBool=[&](uint64_t){return 0;};
     own.standIn=[&](const Info& y){last=standIn(m.base,y);return uint64_t(0xabc0);};
     own.setBool=[&](uint64_t a,bool v){++calls;if(a!=0xabc0)return false;if(stores){m.put(m.boolMap,uint32_t(0x80000002));m.put_bytes(m.boolMap+4,last.data()+8,16);m.put(m.boolMap+0x14,uint8_t(v));}return true;};
     Resolver rm(rd,own,m.sampler);CHECK(!rm.set(absent,1)&&calls==0);                                  // the map was not read yet
     rm.refresh();
     const int scene=firstWhere([](const Info& y){return y.cls==C;});
     CHECK(!rm.set(absent,0)&&!rm.set(scene,1)&&!rm.set(gi,1)&&!rm.set(-1,1)&&!rm.set(count(),1)&&calls==0);   // never lowered, never a scene condition or an integer
     stores=false;CHECK(!rm.set(absent,1)&&calls==1);                                                  // the game did not take it: not set
     stores=true;CHECK(rm.set(absent,1)&&calls==2&&rm.read(absent).value==1);
     uint64_t vt=0,text=0;uint32_t refs=0;std::memcpy(&vt,last.data(),8);std::memcpy(&refs,last.data()+0x18,4);std::memcpy(&text,last.data()+0x20,8);
     CHECK(vt==m.base+cf::BoolFactVtable&&text==m.base+EmptyString&&(refs&StandInRefMask)>1000000&&(refs&StandInRefMask)+1000000<StandInRefMask&&(refs&~StandInRefMask)==0&&last[0x29]==1&&last[0x30]==0);
     CHECK(std::memcmp(last.data()+8,info(absent).guid.data(),16)==0);
     int saved=0,kept=0;for(int i=0;i<count();++i){const auto o=standIn(m.base,info(i));CHECK(o[0x28]==(info(i).persistent?1:0));++(info(i).persistent?saved:kept);}
     CHECK(saved>0&&kept>0);}
    // A broken map header, a missing database and an empty (hash zero) slot resolve nothing extra.
    {Fake m;m.setup(p);m.setupMaps(absent,1,gi,7);m.put(m.db+0x2c,uint32_t(3));Reader rd(m.sampler);Resolver rm(rd,anyApi,m.sampler);rm.refresh();
     CHECK(rm.resolved()==1&&!rm.read(absent).known&&!rm.read(gi).known);}
    {Fake m;m.setup(p);m.setupMaps(absent,1,gi,7);m.deny(m.db+0x20,8);Reader rd(m.sampler);Resolver rm(rd,anyApi,m.sampler);rm.refresh();
     CHECK(rm.resolved()==1&&!rm.read(absent).known);}
    {Fake m;m.setupMaps(absent,1,gi,7);m.put(m.boolMap,uint32_t(0));Reader rd(m.sampler);Resolver rm(rd,anyApi,m.sampler);rm.refresh();
     CHECK(rm.resolved()==1&&rm.read(absent).value==0&&rm.read(gi).known);}   // the emptied slot's 1 is not read
    {Fake m;m.setupMaps(-1,0,-1,0);m.put(m.intMap,uint32_t(0x80000004));m.put_bytes(m.intMap+4,info(absent).guid.data(),16);m.put(m.intMap+0x14,uint32_t(1));
     Reader rd(m.sampler);Resolver rm(rd,anyApi,m.sampler);rm.refresh();CHECK(rm.resolved()==0&&rm.read(absent).value==0);}   // a boolean in the integer map is not taken
    // The pins: the cutscene follow's six, the integer pair and the two fact constructors.
    CHECK(pins().size()==10);Fake z;CHECK(!verify(z.sampler).empty());
#ifndef _WIN32
    bool threw=false;try{nativeApi(z.sampler);}catch(const std::exception&){threw=true;}CHECK(threw);
#endif
}
// The exact-GUID read cs02_s03300's completion uses: only the wanted 16-byte fact key, from the FactDatabase global
// context's bool map, with no allow-list entry and no loaded network needed.
void guidRead(){
    const int p=firstP();
    const uint8_t wanted[16]={0xde,0xf0,0x11,0x88,0x43,0x17,0x46,0x48,0xae,0xf4,0x4b,0x0d,0x10,0xd6,0xbc,0x07};
    const uint8_t other[16]={0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff,0x01};
    const uint8_t absent[16]={0xab,0xab,0xab,0xab,0xab,0xab,0xab,0xab,0xab,0xab,0xab,0xab,0xab,0xab,0xab,0xab};
    Fake f;f.setupMaps(p,0,-1,0);f.mapBool(other,1,1);f.mapBool(wanted,1,2);
    CHECK(readBoolFact(f.sampler,wanted,0)==1);
    CHECK(readBoolFact(f.sampler,other,0)==1);
    // A key a readable map does not hold reads the exact resource default the caller passes (the static table's
    // DefaultValue), as the game itself does; that is the false baseline the completion needs.
    CHECK(readBoolFact(f.sampler,absent,0)==0);
    CHECK(readBoolFact(f.sampler,absent,1)==1);
    CHECK(readBoolFact(f.sampler,nullptr,0)==-1);
    // A malformed or unreadable map is unknown too, even for a key that was present.
    {Fake g;g.setupMaps(p,0,-1,0);g.mapBool(wanted,1,1);g.put(g.ctx+0xbc,uint32_t(3));
     CHECK(readBoolFact(g.sampler,wanted,0)==-1);}
    {Fake h;h.setupMaps(p,0,-1,0);h.mapBool(wanted,1,1);h.deny(h.boolMap,4*0x18);
     CHECK(readBoolFact(h.sampler,wanted,0)==-1);}
    {Fake k;k.setupMaps(p,0,-1,0);k.mapBool(wanted,0,1);
     CHECK(readBoolFact(k.sampler,wanted,0)==0);}
    // A stored value outside a bool stays unknown rather than becoming true.
    {Fake v;v.setupMaps(p,0,-1,0);v.mapBool(wanted,2,1);CHECK(readBoolFact(v.sampler,wanted,0)==-1);}
    // The integer read (cutfollow.h's transition integers): the integer map only, a key not held reads the caller's default,
    // an unreadable map is nothing; a bool of the same key is not taken for it.
    {   const int gi=firstWhere([](const Info& x){return x.isInt;});
        Fake n;n.setupMaps(p,1,gi,5);
        auto v=readIntFact(n.sampler,info(gi).guid.data(),0);CHECK(v&&*v==5);
        v=readIntFact(n.sampler,info(p).guid.data(),0);CHECK(v&&*v==0);            // held in the bool map only
        v=readIntFact(n.sampler,absent,-7);CHECK(v&&*v==-7);
        CHECK(!readIntFact(n.sampler,nullptr,0));
        n.put(n.intMap+0x14,int32_t(-3));v=readIntFact(n.sampler,info(gi).guid.data(),0);CHECK(v&&*v==-3);
        Fake d;d.setupMaps(p,1,gi,5);d.deny(d.intMap,4*0x18);CHECK(!readIntFact(d.sampler,info(gi).guid.data(),0));
        Fake c;c.setupMaps(p,1,gi,5);c.put(c.ctx+0x5c,uint32_t(3));CHECK(!readIntFact(c.sampler,info(gi).guid.data(),0));}
    // The IntegerFact of the mod's own: the constructor's layout with the integer vtable, the GUID, a lasting reference count.
    {   const uint64_t base=0x140000000;const auto o=intStandIn(base,wanted,false);
        uint64_t vt=0,text=0;uint32_t refs=0,def=7;std::memcpy(&vt,o.data(),8);std::memcpy(&refs,o.data()+0x18,4);std::memcpy(&text,o.data()+0x20,8);std::memcpy(&def,o.data()+0x30,4);
        CHECK(vt==base+IntFactVtable&&text==base+EmptyString&&refs==StandInRefs&&o[0x28]==0&&o[0x29]==1&&def==0);
        CHECK(std::memcmp(o.data()+8,wanted,16)==0&&intStandIn(base,wanted,true)[0x28]==1);
        const auto b=guidStandIn(base,wanted,false,false);uint64_t bvt=0;std::memcpy(&bvt,b.data(),8);
        CHECK(bvt==base+mod::cutfollow::BoolFactVtable&&std::memcmp(b.data()+8,wanted,16)==0&&b[0x29]==1&&b[0x30]==0);}
}

// The read-only diagnosis: the manager/list are there, then each way a pass finds nothing (the open world and the
// order facts, a wrong-typed first match) and the mission context the caller reports.
void diagnosis(){
    namespace cf=mod::cutfollow;using cf::Reader;
    const int p=firstP();Api api;
    Fake f;f.setup(p);Reader reader(f.sampler);Resolver r(reader,api,f.sampler);r.refresh();
    auto d=r.diagnose(false);
    CHECK(d.category==std::string("resolved")&&d.manager&&d.networks==1&&d.resources==1&&d.nodes==1&&d.factObjects==1);
    CHECK(d.resolved==1&&d.matched==1&&d.typeMismatches==0&&d.firstMatch==p&&d.firstMatchBoolean&&!d.missionContext);
    CHECK(!d.database&&!d.context&&d.mapResolved==0&&d.boolEntries==0&&d.intEntries==0);
    CHECK(d.detail.find(info(p).name)!=std::string::npos&&d.detail.find("FactDatabase global maps are unreadable")!=std::string::npos&&d.detail.find("mission context unavailable")!=std::string::npos);
    CHECK(r.diagnose(true).missionContext&&r.diagnose(true).detail.find("mission context available")!=std::string::npos);
    // The network registry (the manager) is unreadable.
    Fake h;h.setup(p);Reader reader2(h.sampler);Resolver r2(reader2,api,h.sampler);h.deny(h.base+cf::NetRegistry,8);
    d=r2.diagnose(false);CHECK(d.category==std::string("missing-manager")&&!d.manager&&d.networks==0);
    // The registry is readable but empty: the list is missing.
    Fake e;e.q(e.base+cf::NetRegistry,e.reg);e.put(e.reg,int32_t(0));e.zero(e.reg+8,8);
    Reader reader3(e.sampler);Resolver r3(reader3,api,e.sampler);
    d=r3.diagnose(false);CHECK(d.category==std::string("missing-list")&&d.manager&&d.networks==0);
    // A loaded network whose resource has no node list.
    Fake l;l.setup(p);l.put(l.res+cf::ResNodesN,uint32_t(0));
    Reader reader4(l.sampler);Resolver r4(reader4,api,l.sampler);
    d=r4.diagnose(false);CHECK(d.category==std::string("missing-list")&&d.manager&&d.networks==1&&d.resources==1&&d.nodes==0);
    // The node list is loaded but none of its facts is on the allow-list (the open world and the order facts).
    Fake nf;nf.setup(p);cf::Guid zero{};nf.put_bytes(nf.fact+cf::FactGuid,zero.data(),16);
    Reader reader5(nf.sampler);Resolver r5(reader5,api,nf.sampler);
    d=r5.diagnose(false);CHECK(d.category==std::string("no-facts")&&d.factObjects==1&&d.matched==0);
    // The first matching entry has the wrong type (not a BooleanFact).
    Fake w;w.setup(p);w.q(w.fact,w.base+0x1234);
    Reader reader6(w.sampler);Resolver r6(reader6,api,w.sampler);
    d=r6.diagnose(false);CHECK(d.category==std::string("type-mismatch")&&d.firstMatch==p&&!d.firstMatchBoolean&&d.typeMismatches==1&&d.resolved==0);
    CHECK(d.detail.find("wrong type")!=std::string::npos);
}
int factByName(const char* name){
    for(int i=0;i<count();++i)if(std::strcmp(info(i).name,name)==0)return i;
    CHECK(false);return -1;
}
OrderMeta storyOrder(uint64_t id,uint32_t displayNo,uint16_t state,uint8_t result,bool hasInstance,uint8_t detail=0){
    OrderMeta m;m.id=id;m.resourceId=id;m.displayNo=displayNo;m.state=state;m.result=result;m.detail=detail;m.hasInstance=hasInstance;m.resourceKnown=true;return m;
}
// Read-only mission context classification: exact verified IDs, refusals (unavailable, missing, multi-mission, unverified,
// duplicate, ambiguous detail/DisplayNo/resource/state-result-instance conflict, unknown state) and write-gate safety.
void missionContext(){
    const int f20=factByName("ldfp_00020_success");
    const int f85=factByName("ldfp_00085_cleared");
    const int f270=factByName("ldfp_00270_success");
    const int f370=factByName("ldfp_00370_sucsses");
    const int f590=factByName("ldfp_00590_530_540_560_cleared");
    CHECK(info(f20).success&&info(f20).orderId==20&&info(f20).catalogueOrder==2&&!info(f20).multiMission);
    CHECK(info(f370).success&&info(f370).orderId==0);
    CHECK(info(f590).success&&info(f590).multiMission&&info(f590).orderId==0);
    // Unavailable table and missing record must refuse (never NotInProgress).
    {
        auto c=classifyFact(f20,false,{storyOrder(20,2,OrderStateAvailable,OrderResultNotStarted,false)});
        CHECK(c.verdict==MissionVerdict::Unavailable&&missionHereValue(c.verdict)==-1);
        auto ctx=buildMissionContext(false,{});
        CHECK(!ctx.available()&&ctx.missionHere(f20)==-1&&ctx.refusedFacts==13&&ctx.classifiedFacts==0);
    }
    {
        // C1 live regression: firing-range detail-9 record 4010201 (display 14) and main order 120 (display 14) do not match order 20.
        std::vector<OrderMeta> recs={
            storyOrder(4010201,14,OrderStateAvailable,OrderResultNotStarted,false,9),
            storyOrder(120,14,OrderStateProgress,OrderResultRunningOrFailed,true,0),
        };
        auto c=classifyFact(f20,true,recs);
        CHECK(c.verdict==MissionVerdict::Missing&&missionHereValue(c.verdict)==-1);
    }
    // Multi-mission and unverified facts must always refuse even when a matching folder-number/display record exists.
    {
        std::vector<OrderMeta> recs={
            storyOrder(20,2,OrderStateAvailable,OrderResultNotStarted,false,0),
            storyOrder(85,10,OrderStateAvailable,OrderResultNotStarted,false,0),
            storyOrder(270,38,OrderStateAvailable,OrderResultNotStarted,false,0),
            storyOrder(370,0,OrderStateAvailable,OrderResultNotStarted,false,0),
            storyOrder(590,0,OrderStateAvailable,OrderResultNotStarted,false,0),
        };
        CHECK(classifyFact(f20,true,recs).verdict==MissionVerdict::NotInProgress);
        CHECK(classifyFact(f85,true,recs).verdict==MissionVerdict::Unverified&&missionHereValue(classifyFact(f85,true,recs).verdict)==-1);
        CHECK(classifyFact(f270,true,recs).verdict==MissionVerdict::Unverified&&missionHereValue(classifyFact(f270,true,recs).verdict)==-1);
        CHECK(classifyFact(f370,true,recs).verdict==MissionVerdict::Unverified&&missionHereValue(classifyFact(f370,true,recs).verdict)==-1);
        CHECK(classifyFact(f590,true,recs).verdict==MissionVerdict::MultiMission&&missionHereValue(classifyFact(f590,true,recs).verdict)==-1);
    }
    // Clean verified classifications for f20 (main detail 0 and sub detail 1).
    CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateProgress,OrderResultRunningOrFailed,true,0)}).verdict==MissionVerdict::InProgress);
    CHECK(missionHereValue(MissionVerdict::InProgress)==1);
    CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateAvailable,OrderResultNotStarted,false,0)}).verdict==MissionVerdict::NotInProgress);
    CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateNotAvailable,OrderResultNotStarted,false,0)}).verdict==MissionVerdict::NotInProgress);
    CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateSuccess,OrderResultCompleted,false,0)}).verdict==MissionVerdict::NotInProgress);
    CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateFailed,OrderResultRunningOrFailed,false,1)}).verdict==MissionVerdict::NotInProgress);
    CHECK(missionHereValue(MissionVerdict::NotInProgress)==0);
    // Duplicate order-record IDs must refuse (even when both rows look Available).
    {
        std::vector<OrderMeta> dup={
            storyOrder(20,2,OrderStateAvailable,OrderResultNotStarted,false,0),
            storyOrder(20,2,OrderStateAvailable,OrderResultNotStarted,false,0),
        };
        auto c=classifyFact(f20,true,dup);
        CHECK(c.verdict==MissionVerdict::Duplicate&&c.matches==2&&missionHereValue(c.verdict)==-1);
        auto ctx=buildMissionContext(true,dup);
        CHECK(ctx.duplicateIds==1&&ctx.missionHere(f20)==-1);
    }
    // Ambiguous category/resource/display/dynamic-key cases must refuse.
    {
        CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateAvailable,OrderResultNotStarted,false,9)}).verdict==MissionVerdict::Ambiguous);  // firing range
        CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateAvailable,OrderResultNotStarted,false,2)}).verdict==MissionVerdict::Ambiguous);  // standard delivery
        auto noRes=storyOrder(20,2,OrderStateAvailable,OrderResultNotStarted,false,0);noRes.resourceKnown=false;
        CHECK(classifyFact(f20,true,{noRes}).verdict==MissionVerdict::Ambiguous);
        auto badResId=storyOrder(20,2,OrderStateAvailable,OrderResultNotStarted,false,0);badResId.resourceId=99;
        CHECK(classifyFact(f20,true,{badResId}).verdict==MissionVerdict::Ambiguous);
        auto badDisp=storyOrder(20,14,OrderStateAvailable,OrderResultNotStarted,false,0);
        CHECK(classifyFact(f20,true,{badDisp}).verdict==MissionVerdict::Ambiguous);
    }
    // Contradictory state/result/instance combinations must refuse as Ambiguous (never NotInProgress).
    {
        CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateAvailable,OrderResultRunningOrFailed,false,0)}).verdict==MissionVerdict::Ambiguous);
        CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateAvailable,OrderResultNotStarted,true,0)}).verdict==MissionVerdict::Ambiguous);
        CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateNotAvailable,OrderResultCompleted,false,0)}).verdict==MissionVerdict::Ambiguous);
        CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateSuccess,OrderResultRunningOrFailed,false,0)}).verdict==MissionVerdict::Ambiguous);
        CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateSuccess,OrderResultCompleted,true,0)}).verdict==MissionVerdict::Ambiguous);
        CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateFailed,OrderResultNotStarted,false,0)}).verdict==MissionVerdict::Ambiguous);
        CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateFailed,OrderResultRunningOrFailed,true,0)}).verdict==MissionVerdict::Ambiguous);
        CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateProgress,OrderResultCompleted,true,0)}).verdict==MissionVerdict::Ambiguous);
        CHECK(classifyFact(f20,true,{storyOrder(20,2,OrderStateProgress,OrderResultRunningOrFailed,false,0)}).verdict==MissionVerdict::Ambiguous);
    }
    // Unknown states and unknown results must refuse as UnknownState (never NotInProgress).
    {
        for(uint16_t st:{uint16_t(0),uint16_t(2),uint16_t(32),uint16_t(128),uint16_t(999)}){
            auto c=classifyFact(f20,true,{storyOrder(20,2,st,OrderResultNotStarted,false,0)});
            CHECK(c.verdict==MissionVerdict::UnknownState&&missionHereValue(c.verdict)==-1);
        }
        for(uint8_t res:{uint8_t(0),uint8_t(3),uint8_t(9)}){
            auto c=classifyFact(f20,true,{storyOrder(20,2,OrderStateAvailable,res,false,0)});
            CHECK(c.verdict==MissionVerdict::UnknownState&&missionHereValue(c.verdict)==-1);
        }
    }
    // Write-gate safety inside Mirror::step: an unverified, typo or multi-mission success fact NEVER gets set even if
    // a caller passes a buggy callback claiming NotInProgress; a verified fact sets ONLY on verified NotInProgress.
    {
        auto runGate=[&](int idx,MissionVerdict v,bool& setMade,std::string& logLine){
            Mirror m;
            Heard h;h.ok=true;h.idx=idx;h.value=1;m.hear(h,100);
            Env env;env.inWorld=true;env.apply=true;
            env.read=[&](int i){return i==idx?Look{true,0}:Look{};};
            env.missionCheck=[&](int){return v;};
            auto step=m.step(env,200);
            setMade=!step.set.empty();
            logLine=step.log.empty()?"":step.log.front();
        };
        bool set=false;std::string log;
        runGate(f20,MissionVerdict::InProgress,set,log);CHECK(!set&&log.find("in progress")!=std::string::npos);
        runGate(f20,MissionVerdict::Unavailable,set,log);CHECK(!set&&log.find("unavailable")!=std::string::npos);
        runGate(f20,MissionVerdict::Missing,set,log);CHECK(!set&&log.find("absent")!=std::string::npos);
        runGate(f20,MissionVerdict::Duplicate,set,log);CHECK(!set&&log.find("duplicate")!=std::string::npos);
        runGate(f20,MissionVerdict::Ambiguous,set,log);CHECK(!set&&log.find("ambiguous")!=std::string::npos);
        runGate(f20,MissionVerdict::UnknownState,set,log);CHECK(!set&&log.find("unknown")!=std::string::npos);
        runGate(f20,MissionVerdict::NotInProgress,set,log);CHECK(set);
        // Unverified, typo (_sucsses) and multi-mission facts refuse even if callback lies with NotInProgress!
        runGate(f270,MissionVerdict::NotInProgress,set,log);CHECK(!set&&log.find("verified")!=std::string::npos);
        runGate(f370,MissionVerdict::NotInProgress,set,log);CHECK(!set&&log.find("verified")!=std::string::npos);
        runGate(f590,MissionVerdict::NotInProgress,set,log);CHECK(!set&&log.find("multiple missions")!=std::string::npos);
    }
}
// Read-only memory reader + evidence capture over a fake DSMissionSystem static order table (never writes memory).
void missionMemoryAndEvidence(){
    namespace cf=mod::cutfollow;using cf::Reader;
    const int f20=factByName("ldfp_00020_success");
    const int f20Prog=factByName("ldfp_00020_progress");
    const int f270=factByName("ldfp_00270_success");
    const int f270Prog=factByName("ldfp_00270_progress");
    const int f590=factByName("ldfp_00590_530_540_560_cleared");
    Fake f;
    f.setup(f20Prog);
    const uint64_t sys=0x200000,arr=0x201000,recs=0x202000;
    const uint64_t resBase=0x210000,pfBase=0x220000,instBase=0x230000;
    f.q(f.base+mod::game::DSMissionSystem::Slot,sys);
    f.q(sys+0x108,arr);
    f.put(arr,int32_t(4));
    f.q(arr+8,recs);
    auto putOrder=[&](int i,uint64_t id,uint32_t no,uint8_t detail,uint16_t state,uint8_t result,bool inst,int pfactIdx){
        const uint64_t rec=recs+uint64_t(i)*mod::orders::RecordBytes;
        const uint64_t res=resBase+uint64_t(i)*0x200;
        f.zero(rec,mod::orders::RecordBytes);
        f.zero(res,0x200);
        f.q(rec+0x0,res);
        f.q(rec+0x8,inst?(instBase+uint64_t(i)*0x80):0);
        f.put(rec+0x2a,result);
        f.put(rec+0x2c,state);
        f.q(rec+0x38,id);
        f.q(res+0x38,id);
        f.put(res+0x40,no);
        f.put(res+0x46,detail);
        if(pfactIdx>=0){
            const uint64_t pf=pfBase+uint64_t(i)*0x40;
            f.zero(pf,0x40);
            f.q(pf,f.base+cf::BoolFactVtable);
            f.put_bytes(pf+cf::FactGuid,info(pfactIdx).guid.data(),16);
            f.q(res+0x130,pf);
        }
    };
    putOrder(0,20,2,0,OrderStateProgress,OrderResultRunningOrFailed,true,f20Prog);
    putOrder(1,4010201,14,9,OrderStateAvailable,OrderResultNotStarted,false,-1);     // C1 firing-range collision (detail 9)
    putOrder(2,120,14,0,OrderStateProgress,OrderResultRunningOrFailed,true,-1);       // real main order 14 (native id 120)
    putOrder(3,270,38,0,OrderStateAvailable,OrderResultNotStarted,false,f270Prog);    // unverified success fact with live ProgressFact

    const auto table=mod::orders::readTable(f.sampler,f.base);
    CHECK(table.ok&&table.count==4);
    const auto ctx=readMissionContext(f.sampler,table,true);
    CHECK(ctx.available()&&ctx.tableReadable&&ctx.totalRecords==4&&ctx.verifiedFacts==1&&ctx.classifiedFacts==1&&ctx.refusedFacts==12);
    CHECK(ctx.check(f20).verdict==MissionVerdict::InProgress&&ctx.missionHere(f20)==1);
    CHECK(ctx.check(f270).verdict==MissionVerdict::Unverified&&ctx.missionHere(f270)==-1);
    CHECK(ctx.check(f590).verdict==MissionVerdict::MultiMission&&ctx.missionHere(f590)==-1);
    // Diagnose overload includes structured mission context summary.
    {
        Api api;Reader rd(f.sampler);Resolver r(rd,api,f.sampler);r.refresh();
        const auto d=r.diagnose(ctx);
        CHECK(d.missionContext&&d.detail.find("mission context available (1/13 success facts verified")!=std::string::npos);
        const auto dOff=r.diagnose(readMissionContext(f.sampler,table,false));
        CHECK(!dOff.missionContext&&dOff.detail.find("mission context unavailable (")!=std::string::npos);
    }
    // Transition order 20 to completed (state 16, result 4, no instance): now verified NotInProgress (0).
    putOrder(0,20,2,0,OrderStateSuccess,OrderResultCompleted,false,f20Prog);
    const auto table2=mod::orders::readTable(f.sampler,f.base);
    const auto ctx2=readMissionContext(f.sampler,table2,true);
    CHECK(ctx2.check(f20).verdict==MissionVerdict::NotInProgress&&ctx2.missionHere(f20)==0);
    CHECK(ctx2.check(f270).verdict==MissionVerdict::Unverified&&ctx2.missionHere(f270)==-1);
    // Out-of-world always refuses as Unavailable.
    const auto ctxOut=readMissionContext(f.sampler,table2,false);
    CHECK(!ctxOut.available()&&ctxOut.check(f20).verdict==MissionVerdict::Unavailable&&ctxOut.missionHere(f20)==-1);
    // Read-only evidence capture (puppet.storyview facts 1): reports summary, all 13 success facts with candidates
    // (including ProgressFact proof links), and story orders (excluding detail-9 record 4010201 from story-order list).
    const auto ev=captureMissionEvidence(f.sampler,table2,true);
    auto hasLine=[&](const std::string& sub){
        for(const auto& l:ev)if(l.find(sub)!=std::string::npos)return true;
        return false;
    };
    CHECK(hasLine("mission-evidence: table=readable records=4 story=3 duplicates=0 verified=1/13 classified=1 refused=12"));
    CHECK(hasLine("ldfp_00020_success")&&hasLine("verifiedId=0x14(20)")&&hasLine("pfact=ldfp_00020_progress"));
    CHECK(hasLine("ldfp_00270_success")&&hasLine("verdict=unverified gate=-1")&&hasLine("by=id+display+pfact id=0x10e(270)")&&hasLine("pfact=ldfp_00270_progress"));
    CHECK(hasLine("ldfp_00590_530_540_560_cleared")&&hasLine("multi=1")&&hasLine("verdict=multi-mission gate=-1"));
    CHECK(hasLine("mission-story: id=0x14(20)")&&hasLine("mission-story: id=0x78(120)")&&hasLine("mission-story: id=0x10e(270)"));
    CHECK(!hasLine("mission-story: id=0x3d30d9(4010201)"));
    // Unreadable table evidence capture still reports unreadable summary and refused per-fact lines.
    const auto evOff=captureMissionEvidence(f.sampler,mod::orders::Table{},false);
    CHECK(!evOff.empty()&&evOff[0].find("mission-evidence: table=unreadable")!=std::string::npos);
    bool hasRefused20=false;for(const auto& l:evOff)if(l.find("ldfp_00020_success")!=std::string::npos&&l.find("verdict=unavailable gate=-1")!=std::string::npos)hasRefused20=true;
    CHECK(hasRefused20);
}
}
static void labSet(){
    // The lab's exact setter: only a name on the allow-list and a value in its range; an unknown name (a play fact) is
    // refused, never mapped to a fact. The live command is the same call (puppet.storyview "set NAME VALUE").
    LabSet s;std::string why;
    const std::string first=info(0).name;
    CHECK(parseLabSet((first+" 1").c_str(),s,why)&&s.idx==0&&s.value==1&&why.empty());
    CHECK(parseLabSet((first+" 0").c_str(),s,why)&&s.idx==0&&s.value==0);
    CHECK(!parseLabSet((first+" 2").c_str(),s,why)&&why.find("outside 0..1")!=std::string::npos);   // a bool fact
    CHECK(!parseLabSet((first+" x").c_str(),s,why)&&!why.empty());
    CHECK(!parseLabSet(first.c_str(),s,why)&&!why.empty());
    CHECK(!parseLabSet((first+" 1 extra").c_str(),s,why)&&!why.empty());
    CHECK(!parseLabSet(nullptr,s,why)&&!why.empty());
    // A play fact is not on the list (the allow-list's build excludes every row's play fact).
    CHECK(!parseLabSet("ldfp_00270_progress_nuclear_event 1",s,why)&&why.find("not on the allow-list")!=std::string::npos);
    // The integer fact's larger range, and its boundary.
    int intFact=-1;for(int i=0;i<count();++i)if(info(i).isInt){intFact=i;break;}
    CHECK(intFact>=0);
    const std::string intName=info(intFact).name;
    CHECK(parseLabSet((intName+" 1000000").c_str(),s,why)&&s.idx==intFact&&s.value==1000000);
    CHECK(!parseLabSet((intName+" 100000001").c_str(),s,why)&&why.find("outside 0..100000000")!=std::string::npos);
    CHECK(!parseLabSet((intName+" -1").c_str(),s,why)&&!why.empty());
}
int main(){
    list();wire();rules();convergence();sceneConditions();successFacts();followed();ownStoryFirst();farBehind();echoAndPutBack();settled();lostSay();resolver();guidRead();diagnosis();missionContext();missionMemoryAndEvidence();labSet();
    if(failures)std::printf("%d failures\n",failures);else std::printf("storyfacts ok\n");
    return failures?1:0;
}
