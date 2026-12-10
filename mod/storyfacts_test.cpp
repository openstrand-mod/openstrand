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
    // Names: the success class and the mission in a name.
    CHECK(successName("ldfp_00270_success")&&successName("ldfp_00085_cleared")&&successName("ldfp_00820_mission_success")&&successName("ldfp_01010_nxt_porter_rescued"));
    CHECK(!successName("ldfp_00020_progress")&&!successName(nullptr));
    CHECK(missionOfName("ldfp_00130_success")==130&&missionOfName("ldf_00010_Cs00S00100_AlreadyPlaying")==10&&missionOfName("ldf_story_progression_int")==-1&&missionOfName("ldfp_after_ending")==-1&&missionOfName(nullptr)==-1);
    int successes=0;for(int i=0;i<count();++i){const Info& f=info(i);if(f.success){++successes;CHECK(f.cls!=C&&f.mission>0);}}
    CHECK(successes>=8);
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
    std::map<int,int> putBack;                                                // idx -> value the game's own code puts back after a set
    Step tick(double now){
        Env env;env.inWorld=inWorld;env.apply=apply;
        env.read=[&](int i){auto f=world.find(i);return f==world.end()?Look{}:Look{true,f->second};};
        env.ownerFollowed=[&](int i){return ownerFollowed.count(i)>0;};env.readerFollowed=[&](int i){return readerFollowed.count(i)>0;};
        env.ownerRunning=[&](int i){return ownerRunning.count(i)>0;};env.readerBusy=[&](int i){return readerBusy.count(i)>0;};
        env.missionHere=[&](int mission){auto f=missions.find(mission);return f==missions.end()?-1:f->second;};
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
    // integer fact resolve from them; the network's own object still wins; an absent key stays unknown (its default is not
    // guessed) and the maps are read-only.
    Api anyApi;anyApi.getBool=[&](uint64_t a){return a?0:-1;};anyApi.setBool=[&](uint64_t,uint64_t){return false;};
    const int absent=firstP(1);
    {Fake m;m.setup(p);m.setupMaps(p,1,gi,7);Reader rd(m.sampler);Resolver rm(rd,anyApi,m.sampler);rm.refresh();
     CHECK(rm.resolved()==2);
     auto x=rm.read(p);CHECK(x.known&&x.value==0);                                  // the network BooleanFact wins over the map
     x=rm.read(gi);CHECK(x.known&&x.value==7);                                      // the integer map resolves an integer fact
     CHECK(!rm.read(absent).known&&!rm.set(absent,1));}
    {Fake m;m.setup(p);m.setupMaps(absent,1,gi,7);Reader rd(m.sampler);Resolver rm(rd,anyApi,m.sampler);rm.refresh();
     auto x=rm.read(absent);CHECK(x.known&&x.value==1);                             // a fact no loaded network references
     CHECK(!rm.read(firstP(2)).known);
     auto d=rm.diagnose(false);CHECK(d.database&&d.context&&d.mapResolved==2&&d.boolEntries==1&&d.intEntries==1);
     CHECK(d.detail.find("FactDatabase global maps")!=std::string::npos);}
    {Fake m;m.setupMaps(absent,1,gi,7);Reader rd(m.sampler);Resolver rm(rd,anyApi,m.sampler);rm.refresh();
     CHECK(rm.resolved()==2);
     auto d=rm.diagnose(false);CHECK(d.category==std::string("resolved")&&!d.manager&&d.mapResolved==2);}
    // A broken map header, a missing database and an empty (hash zero) slot resolve nothing extra.
    {Fake m;m.setup(p);m.setupMaps(absent,1,gi,7);m.put(m.db+0x2c,uint32_t(3));Reader rd(m.sampler);Resolver rm(rd,anyApi,m.sampler);rm.refresh();
     CHECK(rm.resolved()==1&&!rm.read(absent).known&&!rm.read(gi).known);}
    {Fake m;m.setup(p);m.setupMaps(absent,1,gi,7);m.deny(m.db+0x20,8);Reader rd(m.sampler);Resolver rm(rd,anyApi,m.sampler);rm.refresh();
     CHECK(rm.resolved()==1&&!rm.read(absent).known);}
    {Fake m;m.setupMaps(absent,1,gi,7);m.put(m.boolMap,uint32_t(0));Reader rd(m.sampler);Resolver rm(rd,anyApi,m.sampler);rm.refresh();
     CHECK(rm.resolved()==1&&!rm.read(absent).known&&rm.read(gi).known);}
    {Fake m;m.setupMaps(-1,0,-1,0);m.put(m.intMap,uint32_t(0x80000004));m.put_bytes(m.intMap+4,info(absent).guid.data(),16);m.put(m.intMap+0x14,uint32_t(1));
     Reader rd(m.sampler);Resolver rm(rd,anyApi,m.sampler);rm.refresh();CHECK(rm.resolved()==0&&!rm.read(absent).known);}
    // The pins: the cutscene follow's four and the integer pair.
    CHECK(pins().size()==6);Fake z;CHECK(!verify(z.sampler).empty());
#ifndef _WIN32
    bool threw=false;try{nativeApi(z.sampler);}catch(const std::exception&){threw=true;}CHECK(threw);
#endif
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
}
int main(){
    list();wire();rules();convergence();sceneConditions();successFacts();followed();farBehind();echoAndPutBack();settled();lostSay();resolver();diagnosis();
    if(failures)std::printf("%d failures\n",failures);else std::printf("storyfacts ok\n");
    return failures?1:0;
}
