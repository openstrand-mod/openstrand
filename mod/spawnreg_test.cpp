// The spawn registry (spawnreg.h) against fake spawners, its lab lines, and its kinds table against the spawners' own.
#include "spawnreg.h"
#include "arenakinds.h"
#include "bossapi.h"
#include "humanload.h"
#include <cmath>
#include <cstdio>
#include <set>
#include "../common/test_support.h"
using namespace mod::spawnreg;
namespace sk=mod::spawnkinds;
namespace {
// The game as the registry sees it through the four backends.
struct Game {
    std::vector<std::string> calls;std::map<std::string,uint32_t> pool;std::map<std::string,bool> in;std::set<uint64_t> actors;uint64_t next=100;
    std::map<uint64_t,life::Life> lives;bool lifeRead=true;   // each member's life as the game would read it (standing when not set)
    int soon=0;std::string soonKind="mule";bool loadRefuses=false,placeWaits=false,releaseRefuses=false,arriveLater=false;size_t madeAtMost=1000;std::set<uint64_t> coming;
    size_t count(const std::string& c)const{size_t n=0;for(const auto& x:calls)if(x==c)++n;return n;}
    Backend make(Family f){Backend b;b.pooled=f==Family::Human||f==Family::Mule;
        b.load=[this](const std::string& k,uint32_t n,std::string& why){calls.push_back("load "+k+" "+std::to_string(n));if(loadRefuses){why="no file";return Result::Refused;}pool[k]=n;in[k]=false;return Result::Ok;};
        b.loaded=[this](const std::string& k,std::string&){if(!pool.count(k))return Result::Refused;if(!in[k]){in[k]=true;return Result::Waiting;}return Result::Ok;};
        b.unload=[this](const std::string& k,std::string&){calls.push_back("unload "+k);pool.erase(k);in.erase(k);return Result::Ok;};
        b.place=[this,f](const Group& g,std::vector<uint64_t>& m,std::string& why){calls.push_back("place "+g.p.kind+" "+std::to_string(g.p.count));
            if(placeWaits){why="streaming";return Result::Waiting;}
            if(soon>0&&g.p.kind==soonKind){--soon;why="streaming";return Result::Soon;}
            if((f==Family::Human||f==Family::Mule)&&(!pool.count(g.p.kind)||!in[g.p.kind])){why="not loaded";return Result::Refused;}
            for(uint32_t i=0;i<g.p.count&&m.size()<madeAtMost;++i){m.push_back(next);if(arriveLater)coming.insert(next++);else actors.insert(next++);}
            if(m.size()<g.p.count){why="the pool is full";}
            return Result::Ok;};
        b.alive=[this](const Group& g){uint32_t n=0;for(auto a:g.members)n+=actors.count(a)?1:0;return n;};
        b.coming=[this](const Group& g){uint32_t n=0;for(auto a:g.members)n+=coming.count(a)?1:0;return n;};
        b.standing=[this](const Group& g)->std::optional<uint32_t>{if(!lifeRead)return std::nullopt;
            std::vector<life::Life> v;for(auto a:g.members)if(actors.count(a)){auto it=lives.find(a);v.push_back(it==lives.end()?life::Life::Standing:it->second);}
            return life::standing(v,life::downCounts(g.p.options));};
        b.release=[this](const Group& g,std::string& why){calls.push_back("release "+g.p.kind);if(releaseRefuses){why="busy";return Result::Refused;}for(auto a:g.members)actors.erase(a);return Result::Ok;};
        return b;}
};
constexpr uint64_t P=0x1000,M=0x2000;
struct Run {Registry r;Game g;uint64_t now=10000;Look look{true,P,M};
    Run(){for(auto f:{Family::Boss,Family::Human,Family::Mule,Family::Bt})r.backend(f,g.make(f));r.lingerMs=0;}
    void steps(int n){for(int i=0;i<n;++i){r.step(look,now);now+=100;}}
    uint32_t place(const std::string& kind,uint32_t n,Behaviour b=Behaviour::Roam,const std::string& owner="lab"){std::string why;Placement p;p.kind=kind;p.count=n;p.behaviour=b;p.at={100,200,30};p.owner=owner;return r.place(p,why);}
    State state(uint32_t key){return r.groups().at(key).state;}
};
void table(){
    std::set<std::string> names;
    for(size_t i=0;i<sk::count();++i){const auto& k=*sk::at(i);CHECK(names.insert(k.name).second);CHECK(sk::find(k.name)==&k&&sk::indexOf(k.name)==i);
        CHECK(k.behaviours&sk::Roam||k.behaviours==sk::AnyBehaviour);
        // The boss family is bossapi's kinds and arenakinds' rows: a kind is ready exactly when its arena row has a verified file.
        if(k.family==Family::Boss){auto a=mod::arenakinds::findByName(k.name);CHECK(a.has_value());
            if(a&&std::string(k.name)!="ghost"){const bool rowReady=mod::arenakinds::refusal(mod::arenakinds::info(*a)).empty();CHECK(rowReady==!*k.refused);
                if(rowReady)CHECK(mod::bossapi::kindNamed(k.name).has_value());}}
        // The human family: a humanload kind whose file is unknown is refused here too.
        if(k.family==Family::Human)if(auto h=mod::humanload::kindNamed(k.name))if(!mod::humanload::unknownWhy(*h).empty())CHECK(*k.refused);}
    for(const auto& h:mod::humanload::kinds())CHECK(sk::find(h.name)!=nullptr);   // every humanload kind is a registry kind
    CHECK(mod::bossapi::kindNamed("ghost").has_value());   // the ghost's route is the mod's own territory, not an arena file
    for(auto n:{"titan","whale","octopus","quad","gazer","jellyfish","btarea","mule","demens","soldier","soldier_ww2","soldier_vn","soldier_afg","mule_friendly","higgs","gun_ww1","gun_demens","gun_rubber","launcher","tank","cliff","cliff_ww2","cliff_vn",
                  "launcher_b","plane_ww1","plane_ww2","plane_vn","launcher_vn","launcher_ww2","hands","ghost"})CHECK(status(n).empty());
    // A kind refused at run time (tests only: every row runs in this build) says why.
    sk::testRefusal()={"ghost","test: refused"};CHECK(status("ghost")=="test: refused");sk::testRefusal()={};
    CHECK(status("dragon").find("no such kind")==0);
}
void registry(){
    // Titans (the boss family loads by itself): placed at once, alive, released, gone; no load asked by the registry.
    {Run t;auto k=t.place("titan",3,Behaviour::Hold);CHECK(k);t.steps(60);CHECK(t.state(k)==State::Alive&&t.r.groups().at(k).alive==3&&t.g.count("load titan 3")==0);
     std::string why;CHECK(t.r.release(k,why));t.steps(10);CHECK(t.state(k)==State::Gone&&t.g.actors.empty()&&!t.r.busy());}
    // Soldiers streamed on demand with room to grow (poolFor): a second group fits beside the first; one too large for
    // the pool waits for none alive, then the load is given back and asked again with a pool for it.
    {Run t;auto a=t.place("soldier",2);t.steps(80);CHECK(t.g.count("load soldier 8")==1&&t.state(a)==State::Alive);
     auto b=t.place("soldier",3);t.steps(40);CHECK(t.g.count("unload soldier")==0&&t.state(b)==State::Alive&&t.state(a)==State::Alive);
     auto c=t.place("soldier",9);t.steps(80);CHECK(t.g.count("unload soldier")==0&&t.state(c)==State::Queued);
     std::string why;t.r.release(a,why);t.r.release(b,why);t.steps(80);
     CHECK(t.g.count("unload soldier")==1&&t.g.count("load soldier 18")==1&&t.state(c)==State::Alive);
     t.r.releaseAll();t.steps(40);CHECK(t.g.count("unload soldier")==2&&!t.r.busy());}
    CHECK(poolFor(1,64)==8&&poolFor(20,64)==40&&poolFor(40,64)==64&&poolFor(3,4)==4&&poolFor(9,8)==9);
    // A refused kind, a behaviour the kind does not take, a count over the kind's ceiling: refused at once, nothing asked.
    {Run t;sk::testRefusal()={"ghost","test: refused"};CHECK(!t.place("ghost",1)&&t.place("cliff_vn",2));sk::testRefusal()={};
     CHECK(t.place("whale",1,Behaviour::Hold)&&!t.place("octopus",1,Behaviour::Toward)&&t.place("titan",1,Behaviour::Toward));
     for(int i=0;i<4;++i){CHECK(t.place("gazer",64));}
     CHECK(!t.place("gazer",1));
     CHECK(!t.place("titan",0)&&!t.place("titan",sk::CountMax+1)&&t.g.calls.empty());}
    // Higgs limit raised to 64 (one private unit per Higgs): lab accepts 2..64 and refuses 65; non-lab is lab-gated above 1 until verified live.
    {Run t;CHECK(sk::find("higgs")->limit==64&&sk::find("higgs")->limit==mod::spawners::MaxHiggsUnits);
     CHECK(t.place("higgs",2)&&t.place("higgs",3)&&t.place("higgs",59)&&!t.place("higgs",1));}
    {Run t;std::string why;Placement p;p.kind="higgs";p.count=2;p.at={100,200,30};p.owner=ownerOfTag(5);
     CHECK(!t.r.place(p,why)&&why.find("lab-only")!=std::string::npos);
     p.count=1;CHECK(t.r.place(p,why)!=0);
     CHECK(!t.r.place(p,why)&&why.find("lab-only")!=std::string::npos);   // a second non-lab Higgs refused while one is live/queued
     Run t2;Placement w;w.kind="higgs";w.count=1;w.at={100,200,30};w.owner=ownerOfTag(6);mod::trapopts::put(w.options,"wave.count","2");
     CHECK(!t2.r.place(w,why)&&why.find("lab-only")!=std::string::npos);}
    // MULEs: more than one group of 40 (live ov2: the second was refused by a ceiling of 64; muleat makes a pool per group).
    {Run t;CHECK(t.place("mule",40)&&t.place("mule",40)&&t.place("demens",40)&&t.place("demens",40));}
    {Run t;std::string why;Placement p;p.kind="btarea";p.spread=5;CHECK(!t.r.place(p,why)&&why.find("radius")!=std::string::npos);p.spread=60;CHECK(t.r.place(p,why));}
    // A refused load refuses the kind's queued groups; a place that waits is asked again, then refused after PlaceMs with why.
    {Run t;t.g.loadRefuses=true;auto k=t.place("mule",4);t.steps(80);CHECK(t.state(k)==State::Refused&&t.g.count("place mule 4")==0);}
    {Run t;t.g.placeWaits=true;auto k=t.place("gazer",2);t.steps(80);CHECK(t.state(k)==State::Placing&&t.g.count("place gazer 2")>=2);
     t.steps(int(PlaceMs/100)+5);CHECK(t.state(k)==State::Refused&&t.r.groups().at(k).why=="streaming");}   // the last reason (hands: needs a hunting gazer)
    // Some made: the group is alive with what was made; all of them gone (beaten): the group is gone without a release.
    // Members still coming (a boss queued behind its arena load, live sc3): not counted alive, the group not gone; one
    // that vanishes is said.
    {Run t;t.g.arriveLater=true;auto k=t.place("titan",2);t.steps(60);const auto& g=t.r.groups().at(k);
     CHECK(t.state(k)==State::Alive&&g.alive==0&&g.coming==2&&t.r.census().find("0/2 alive, 2 coming")!=std::string::npos);
     const uint64_t a=*t.g.coming.begin();t.g.coming.erase(a);t.g.actors.insert(a);t.steps(2);CHECK(g.alive==1&&g.coming==1);
     t.g.coming.clear();t.steps(2);CHECK(t.state(k)==State::Alive&&g.alive==1&&g.why.find("1 of them gone")==0);
     t.g.actors.clear();t.steps(2);CHECK(t.state(k)==State::Gone);}
    {struct O{uint32_t id;uint64_t actor;};std::vector<O> owned{{1,0x10},{2,0x20},{3,0x30}};
     CHECK(stillOwned(owned,{1,2})==2&&stillOwned(owned,{1,2},[](uint64_t actor,uint32_t){return actor!=0x20;})==1);}
    // Speed: a kind's load is kept a while after its last group (the next group placed at once, no second load), then
    // given back; spawnpreload loads a kind ahead of its groups; each group says when it was ready.
    {Run t;t.r.lingerMs=LingerMs;std::vector<std::string> said;t.r.note=[&](const std::string& l){said.push_back(l);};
     auto a=t.place("soldier",2);t.steps(80);CHECK(t.state(a)==State::Alive&&t.g.count("load soldier 8")==1);
     CHECK(!said.empty()&&said[0].find("group "+std::to_string(a)+" soldier ready in ")!=std::string::npos);
     std::string why;t.r.release(a,why);t.steps(80);CHECK(t.g.count("unload soldier")==0&&!t.r.busy());
     auto b=t.place("soldier",2);t.steps(5);CHECK(t.state(b)==State::Alive&&t.g.count("load soldier 8")==1);
     t.r.release(b,why);t.steps(int(LingerMs/100)+20);CHECK(t.g.count("unload soldier")==1);}
    // Soon (a stream a few frames finish): asked again on the next step, not RetryMs later, and without taking the
    // step's turn: a titan asked in the same tick is placed meanwhile (live mx1: MULE groups ready in 1057 ms).
    {Run t;t.r.lingerMs=LingerMs;std::vector<std::string> said;t.r.note=[&](const std::string& l){said.push_back(l);};
     CHECK(t.r.preload("mule",t.now));t.steps(80);said.clear();   // the kind's load is in (spawnmode preload)
     t.g.soon=3;const auto a=t.place("mule",3),b=t.place("titan",1);const uint64_t asked=t.now;
     for(int i=0;i<8&&t.state(a)!=State::Alive;++i){t.r.step(t.look,t.now);t.now+=16;}
     CHECK(t.state(a)==State::Alive&&t.now-asked<=8*16&&t.g.count("place mule 3")==4);t.steps(2);CHECK(t.state(b)==State::Alive);
     bool fast=false;for(const auto& l:said)if(l.find("mule ready in ")!=std::string::npos){const auto ms=std::stoul(l.substr(l.find("ready in ")+9));fast=ms<500;}
     CHECK(fast);}
    // Despawn is instant: every group asked to go is released in the same tick, each saying how long it took.
    {Run t;std::vector<std::string> said;t.r.note=[&](const std::string& l){said.push_back(l);};auto a=t.place("titan",1),b=t.place("soldier",2);t.steps(80);
     std::string why;t.r.release(a,why);t.r.release(b,why);t.steps(1);CHECK(t.state(a)==State::Gone&&t.state(b)==State::Gone);
     size_t n=0;for(auto& l:said)n+=l.find("despawned in 0 ms")!=std::string::npos;CHECK(n==2);}
    // A spawn mode: the kind held with its pool sized up front (no reload for a larger group), its room in the census;
    // released, the idle load goes at once.
    {Run t;t.r.lingerMs=LingerMs;t.r.holdPool=32;CHECK(t.r.hold("soldier")&&!t.r.hold("titan"));t.steps(60);CHECK(t.g.count("load soldier 32")==1&&t.r.loaded("soldier"));
     auto a=t.place("soldier",20);t.steps(5);CHECK(t.state(a)==State::Alive&&t.g.count("unload soldier")==0&&t.r.census().find("room 12")!=std::string::npos);
     std::string why;t.r.release(a,why);t.steps(5);CHECK(t.g.count("unload soldier")==0);   // still held
     t.r.releaseHolds();t.steps(5);CHECK(t.g.count("unload soldier")==1&&!t.r.hasLoad("soldier"));}
    {Run t;CHECK(t.r.preload("soldier",t.now)&&!t.r.preload("titan",t.now)&&!t.r.preload("dragon",t.now));t.steps(60);CHECK(t.g.count("load soldier 8")==1&&t.r.loaded("soldier"));
     auto a=t.place("soldier",3);t.steps(3);CHECK(t.state(a)==State::Alive&&t.g.count("load soldier 8")==1);}
    {Run t;t.g.madeAtMost=2;auto k=t.place("jellyfish",5);t.steps(60);CHECK(t.state(k)==State::Alive&&t.r.groups().at(k).alive==2&&t.r.groups().at(k).why.find("2 of 5")==0);
     t.g.actors.clear();t.steps(2);CHECK(t.state(k)==State::Gone&&t.g.count("release jellyfish")==0);}
    // A release that waits is tried again.
    {Run t;auto k=t.place("demens",1);t.steps(80);t.g.releaseRefuses=true;std::string why;t.r.release(k,why);t.steps(30);CHECK(t.state(k)==State::Releasing&&t.g.count("release demens")>=2);
     t.g.releaseRefuses=false;t.steps(20);CHECK(t.state(k)==State::Gone);}
    // A job's groups (its trap's tag) released at its end, the lab's kept.
    {Run t;auto job=t.place("mule",2,Behaviour::Roam,ownerOfTag(7)),lab=t.place("mule",1);t.steps(120);
     CHECK(t.r.keysOf(ownerOfTag(7)).size()==1&&t.r.releaseOwner(ownerOfTag(7))==1);t.steps(20);CHECK(t.state(job)==State::Gone&&t.state(lab)==State::Alive);}
    // Another world: every group forgotten without a release in it; the old load given back once the world settled.
    {Run t;auto k=t.place("soldier",2);t.steps(80);CHECK(t.state(k)==State::Alive);t.look.manager=M+0x100;t.steps(1);
     CHECK(t.state(k)==State::Gone&&t.g.count("release soldier")==0);
     auto n=t.place("soldier",1);t.steps(120);   // one asked in the new world at once: the old load is given back first
     size_t unload=t.g.calls.size(),load=0;for(size_t i=0;i<t.g.calls.size();++i){if(t.g.calls[i]=="unload soldier"&&unload==t.g.calls.size())unload=i;if(t.g.calls[i]=="load soldier 8"&&i>unload)load=i;}
     CHECK(unload<t.g.calls.size()&&load>unload&&t.state(n)==State::Alive);}
    {Run t;t.place("titan",1);t.look.loaded=false;t.steps(80);CHECK(t.g.calls.empty());}   // nothing while the world is not loaded
    // A Game Over (the world still standing, the same porter and manager): every group forgotten at once, no release in
    // the dying world; a group placed meanwhile waits for the next world; the old load is given back first (live gm1:
    // a whale stayed releasing for minutes and a new titan stayed queued).
    {Run t;auto a=t.place("soldier",2);auto w=t.place("whale",1);t.steps(80);CHECK(t.state(a)==State::Alive&&t.state(w)==State::Alive);
     std::string why;t.r.release(w,why);t.look.loaded=false;t.look.gameOver=true;t.steps(1);
     CHECK(t.state(a)==State::Gone&&t.state(w)==State::Gone&&t.r.groups().at(a).why.find("Game Over")!=std::string::npos&&t.g.count("release soldier")==0&&t.g.count("release whale")==0);
     auto n=t.place("soldier",1);t.steps(100);CHECK(t.state(n)==State::Queued&&t.g.count("load soldier 8")==1);
     t.look.gameOver=false;t.look.loading=true;t.steps(20);CHECK(t.state(n)==State::Queued);   // the load after it
     t.look.loading=false;t.look.loaded=true;t.steps(120);
     size_t unload=t.g.calls.size(),load=0;for(size_t i=0;i<t.g.calls.size();++i){if(t.g.calls[i]=="unload soldier"&&unload==t.g.calls.size())unload=i;if(t.g.calls[i]=="load soldier 8"&&i>unload)load=i;}
     CHECK(unload<t.g.calls.size()&&load>unload&&t.state(n)==State::Alive);}
    // A release that never succeeds ends after ReleaseMs with why, never releasing forever.
    {Run t;auto k=t.place("demens",1);t.steps(80);t.g.releaseRefuses=true;std::string why;t.r.release(k,why);t.steps(int(ReleaseMs/100)+20);
     CHECK(t.state(k)==State::Gone&&t.r.groups().at(k).why.find("timed out")!=std::string::npos);}
}
// One group's actors released alone from a spawner's owned list; the others and what the call left are kept.
void groups(){
    struct Owned{uint32_t id;};
    std::vector<Owned> owned{{0x20ea},{0x20eb},{0x20ec},{0x20ed},{0x20ee}};
    std::vector<uint32_t> called;
    const bool done=releaseOnly(owned,{0x20ed,0x20ee},[&]{for(auto& o:owned)called.push_back(o.id);owned.clear();});
    CHECK(done&&called==std::vector<uint32_t>({0x20ed,0x20ee})&&owned.size()==3&&stillOwned(owned,{0x20ea,0x20eb,0x20ec})==3);
    // A release that leaves one: it stays owned, the call says so.
    const bool partly=releaseOnly(owned,{0x20ea,0x20eb},[&]{owned.erase(owned.begin());});
    CHECK(!partly&&owned.size()==2&&stillOwned(owned,{0x20eb})==1&&stillOwned(owned,{0x20ec})==1);
    CHECK(releaseOnly(owned,{0x9999},[&]{owned.clear();})&&owned.size()==2);   // none of ours: nothing called
    CHECK((newIds(std::vector<Owned>{{1},{2},{3}},{1,2})==std::vector<uint64_t>{3})&&(idsOf(std::vector<Owned>{{4},{5}})==std::vector<uint32_t>{4,5}));
}
// The byte watch: every non-zero word first, then only what changed, bounded.
void watch(){
    ByteWatch w;std::vector<uint8_t> b(16,0);b[4]=7;
    CHECK(w.step(b)=="+0x4 0x7");CHECK(w.step(b).empty());
    b[4]=9;b[12]=1;CHECK(w.step(b)=="+0x4 0x7->0x9 +0xc 0x0->0x1");
    std::vector<uint8_t> big(64,0);for(auto& x:big)x=1;ByteWatch v;v.step(std::vector<uint8_t>(64,0));CHECK(v.step(big,2).find("(14 more)")!=std::string::npos);
}
void lines(){
    {auto c=parse("spawn titan 6 1 2 3 hold spread 25 run","run");CHECK(c&&c->verb==Verb::Spawn&&c->placement.kind=="titan"&&c->placement.count==6&&c->placement.behaviour==Behaviour::Hold&&c->placement.spread==25&&c->placement.at[2]==3&&c->placement.owner=="lab");}
    // Z optional: the point snapped to the ground under it by the caller.
    {auto c=parse("spawn soldier 4 -5.5 6 hold run","run");CHECK(c&&!c->placement.zGiven&&c->placement.at[0]==-5.5&&c->placement.behaviour==Behaviour::Hold);
     c=parse("spawn soldier 4 -5.5 6 run","run");CHECK(c&&!c->placement.zGiven);c=parse("spawn soldier 4 -5.5 6 7 run","run");CHECK(c&&c->placement.zGiven&&c->placement.at[2]==7);}
    {auto c=parse("spawn soldier 4 -5.5 6 7 yaw 90 tag 12 run","run");CHECK(c&&c->placement.yaw==90&&c->tag==12u&&c->placement.owner=="tag:12");}
    {auto c=parse("spawn ghost 1 0 0 0 run","run");CHECK(c&&c->placement.kind=="ghost"&&!c->placement.force);}   // a refused kind parses: place() says why
    {auto c=parse("spawn ghost 1 0 0 0 force run","run");CHECK(c&&c->placement.force);}
    // life: a unit config copy with MaxLife, MaxStamina and MaxSleepiness scaled; a gazer's ten lives.
    {std::array<uint8_t,UnitConfigSize> c{};float l=200,st=100,sl=50,other=7;std::memcpy(c.data()+0x20,&l,4);std::memcpy(c.data()+0x24,&st,4);std::memcpy(c.data()+0x28,&sl,4);std::memcpy(c.data()+0x2c,&other,4);
     auto x=scaledUnitConfig(c,1.5f);float v[4];std::memcpy(v,x.data()+0x20,16);CHECK(v[0]==300&&v[1]==150&&v[2]==75&&v[3]==7);
     std::array<float,GazerLives> g{};g.fill(10);g[0]=40;auto h=scaledGazerLives(g,0.5f);CHECK(h[0]==20&&h[9]==5);}
    // Patrols: a hold loop around the home, a route walked node by node (loop, pingpong, once), a follow ring.
    {auto h=holdLoop({10,20,5},4);CHECK(h.nodes.size()==HoldNodes&&std::abs(std::hypot(h.nodes[1][0]-10,h.nodes[1][1]-20)-4)<1e-9);
     CHECK(*h.target({100,100,5})==h.nodes[0]&&*h.target(h.nodes[0])==h.nodes[1]&&*h.target(h.nodes[1])==h.nodes[2]);
     Patrol r=routePatrol({{0,0,0},{10,0,0},{20,0,0}},RouteMode::PingPong,0,1);r.target({0,0,0});r.target({10,0,0});CHECK(r.next==2);r.target({20,0,0});CHECK(r.next==1);
     Patrol o=routePatrol({{0,0,0},{10,0,0}},RouteMode::Once,0,1);o.target({0,0,0});o.target({10,0,0});CHECK(o.next==1&&*o.target({10,0,0})==(Vec3{10,0,0}));
     // Stuck: put there beyond FarM at once; nearer only after StuckMs of refusals and beyond StuckM.
     CHECK(putThere(FarM+1,0,0)&&!putThere(FarM-1,0,100000)&&!putThere(14.5,1000,1000+StuckMs-1)&&putThere(14.5,1000,1000+StuckMs));
     CHECK(!putThere(StuckM,1000,1000+StuckMs)&&!putThere(14.5,5000,1000)&&!putThere(std::nan(""),1000,1000+StuckMs));
     // Walk first (live ct5: a follow MULE 20 m off stood until put there). With a walk to start: nudged after
     // NudgeAfterMs of refusals, again every NudgeEveryMs, put there only after GiveUpMs or beyond LostM.
     {auto in=[](double off,uint64_t since,uint64_t now,uint64_t last=0){UnstickIn u;u.offM=off;u.refused=true;u.canNudge=true;u.refusedSince=since;u.nowMs=now;u.lastNudgeMs=last;return unstick(u);};
      CHECK(in(14.5,1000,1000+NudgeAfterMs-1)==Unstick::None&&in(14.5,1000,1000+NudgeAfterMs)==Unstick::Nudge);
      CHECK(in(14.5,1000,1000+StuckMs)!=Unstick::PutThere);   // the old 3 s teleport is gone where a walk can be started
      CHECK(in(14.5,1000,1000+StuckMs,1000+NudgeAfterMs)==Unstick::None&&in(14.5,1000,1000+NudgeAfterMs+NudgeEveryMs,1000+NudgeAfterMs)==Unstick::Nudge);
      CHECK(in(14.5,1000,1000+GiveUpMs-1,1000+GiveUpMs-2)==Unstick::None&&in(14.5,1000,1000+GiveUpMs,1000+GiveUpMs-1)==Unstick::PutThere);
      CHECK(in(FarM+1,1000,1000+NudgeAfterMs)==Unstick::Nudge&&in(LostM+1,0,0)==Unstick::PutThere);   // 25 m walks now; lost beyond 60 m
      CHECK(in(StuckM,1000,1000+GiveUpMs)==Unstick::None&&in(14.5,0,5000)==Unstick::None&&in(std::nan(""),1000,1000+GiveUpMs)==Unstick::None);
      UnstickIn u;u.offM=14.5;u.refusedSince=1000;u.nowMs=1000+GiveUpMs;u.canNudge=true;CHECK(unstick(u)==Unstick::None);   // not refused: walking
      u.refused=true;u.nearPorter=true;CHECK(unstick(u)==Unstick::None);   // beside the porter: where a follower should be
      // No walk to start: the old rule (putThere) exactly.
      u.nearPorter=false;u.canNudge=false;u.nowMs=1000+StuckMs;CHECK(unstick(u)==Unstick::PutThere);u.nowMs=1000+StuckMs-1;CHECK(unstick(u)==Unstick::None);
      // Release: a nudged follower arrived (ArriveM) or beside the porter is detached from the path; one not nudged never.
      UnstickIn r;r.nudged=true;r.offM=ArriveM;CHECK(unstick(r)==Unstick::Release);r.offM=ArriveM+0.5;CHECK(unstick(r)==Unstick::None);
      r.refused=r.nearPorter=true;CHECK(unstick(r)==Unstick::Release);r.nudged=false;CHECK(unstick(r)==Unstick::None);
      // A route (or hold) member walks its group's own path: a walk start would re-send or replace it (live: route MULEs
      // nudged read visited null). Never nudged, never released, whatever it holds: the putThere rule alone.
      {UnstickIn o;o.ownPatrol=true;o.canNudge=true;o.refused=true;o.offM=14.5;o.refusedSince=1000;
       o.nowMs=1000+NudgeAfterMs;CHECK(unstick(o)==Unstick::None);o.nowMs=1000+StuckMs-1;CHECK(unstick(o)==Unstick::None);
       o.nowMs=1000+StuckMs;CHECK(unstick(o)==Unstick::PutThere);
       o.nudged=true;o.offM=ArriveM;o.refused=false;CHECK(unstick(o)==Unstick::None);o.refused=o.nearPorter=true;CHECK(unstick(o)==Unstick::None);}
      // Who comes for the porter walks, from however far and however long it takes; never put beside him.
      UnstickIn w;w.walkOnly=w.refused=w.canNudge=true;w.offM=LostM+100;w.refusedSince=1000;w.nowMs=1000+GiveUpMs;w.lastNudgeMs=w.nowMs-NudgeEveryMs;CHECK(unstick(w)==Unstick::Nudge);w.lastNudgeMs=w.nowMs-1;CHECK(unstick(w)==Unstick::None);
      w.canNudge=false;CHECK(unstick(w)==Unstick::None);w.walkOnly=false;CHECK(unstick(w)==Unstick::PutThere);
      // A soldier walks his home loop, so nothing is refused: he is given the way to the porter all the same.
      // He stands though the game takes every destination: sent round, at most every NudgeEveryMs, and only one who comes for the porter.
      UnstickIn d;d.walkOnly=d.canNudge=true;d.offM=37;d.nowMs=90000;d.stoodMs=StoodMs;CHECK(unstick(d)==Unstick::Nudge);d.lastNudgeMs=d.nowMs-NudgeEveryMs+1;CHECK(unstick(d)==Unstick::None);d.lastNudgeMs=0;d.stoodMs=StoodMs-1;CHECK(unstick(d)==Unstick::None);
      d.stoodMs=StoodMs;d.nearPorter=true;CHECK(unstick(d)==Unstick::None);d.nearPorter=false;d.offM=StuckM;CHECK(unstick(d)==Unstick::None);d.offM=37;d.walkOnly=false;CHECK(unstick(d)==Unstick::None);
      {const auto r=wayRound({0,0,10},{40,0,14},14);CHECK(r.size()==3&&r[0][0]==0&&std::fabs(r[1][0]-14)<.01&&std::fabs(r[1][1]-14)<.01&&std::fabs(r[1][2]-11.4)<.01&&r[2][0]==40&&wayRound({0,0,0},{40,0,0},-14)[1][1]<-13.9&&wayRound({0,0,0},{40,0,0},0).size()==2&&std::fabs(wayRound({0,0,0},{10,0,0},42)[1][0]-5)<.01);}
      UnstickIn s;s.canNudge=s.homeLoop=true;s.offM=53;s.nowMs=5000;CHECK(unstick(s)==Unstick::Nudge);s.lastNudgeMs=4000;CHECK(unstick(s)==Unstick::None);s.lastNudgeMs=0;s.offM=StuckM;CHECK(unstick(s)==Unstick::None);s.offM=53;s.homeLoop=false;CHECK(unstick(s)==Unstick::None);
      CHECK(std::string(unstickName(Unstick::Nudge))=="nudge"&&std::string(unstickName(Unstick::PutThere))=="put_there");}
     Patrol a=routePatrol({{0,0,0},{10,0,0}},RouteMode::Loop,0,2),b=routePatrol({{0,0,0},{10,0,0}},RouteMode::Loop,1,2);CHECK(a.nodes[0][1]==-1&&b.nodes[0][1]==1);
     const auto f=followTarget({50,60,7},1,4);CHECK(std::abs(f[0]-50)<1e-9&&std::abs(f[1]-64)<1e-9&&f[2]==7);
     CHECK(!Patrol{}.target({0,0,0}));
     auto c=parse("spawn soldier 3 1 2 3 move.mode=route move.route=r1 route.mode=pingpong route.points=1,2,3/4,5,6 run","run");
     CHECK(c&&c->placement.route.size()==2&&c->placement.route[1][2]==6&&c->placement.routeMode=="pingpong");
     CHECK(!parse("spawn soldier 3 1 2 3 route.points=1,2/4,5,6 run","run")&&!parse("spawn soldier 3 1 2 3 route.mode=zigzag run","run"));}
    {auto g=onGround({{0,0,5},{10,0,5},{20,0,5}},[](double x,double,double)->std::optional<double>{if(x>15)return std::nullopt;return 100+x;});
     CHECK(g[0][2]==100&&g[1][2]==110&&g[2][2]==5&&onGround({{1,2,3}},nullptr)[0][2]==3);}
    {const Vec3 p{100,200,30};const auto far=leash(p,{Vec3{101,200,30},Vec3{120,200,30},std::nullopt,Vec3{100,190,40}});
     CHECK(far.size()==2&&far[0].index==1&&far[1].index==3&&std::abs(std::hypot(far[0].to[0]-100,far[0].to[1]-200)-LeashRingM)<1e-9&&far[0].to[2]==30);
     CHECK(leash(p,{Vec3{110,200,30}}).size()==1&&leash(p,{Vec3{104,200,30}}).empty()&&leashHome(p,0,1)==p);}
    {auto k=parsePreload("spawnpreload titan,soldier_ww2,titan run","run");CHECK(k&&k->size()==2&&(*k)[1]=="soldier_ww2"&&!parsePreload("spawnpreload run","run")&&!parsePreload("spawnpreload , run","run"));}
    CHECK(parseSpawnMode("spawnmode on run","run")==true&&parseSpawnMode("spawnmode off run","run")==false&&!parseSpawnMode("spawnmode maybe run","run")&&!parseSpawnMode("spawnmode on","run"));
    CHECK(parseWalkStart("walkstart on run","run")==true&&parseWalkStart("walkstart off run","run")==false&&!parseWalkStart("walkstart maybe run","run")&&!parseWalkStart("walkstart on","run"));
    CHECK(parseSceneFog("scenefog off run","run")==true&&parseSceneFog("scenefog on run","run")==false&&!parseSceneFog("scenefog dim run","run")&&!parseSceneFog("scenefog off","run"));
    CHECK(parseHuntNear("huntnear run","run")&&!parseHuntNear("huntnear 1 run","run")&&!parseHuntNear("huntnear","run"));
    CHECK(parseHandsWatch("handswatch on run","run")==true&&parseHandsWatch("handswatch off run","run")==false&&!parseHandsWatch("handswatch maybe run","run")&&!parseHandsWatch("handswatch on","run"));
    // force: the lab's own placement of a refused kind (for probes); never a job trap's, never without it.
    {Run t;sk::testRefusal()={"ghost","test: refused"};Placement p;p.kind="ghost";p.at={1,2,3};std::string why;CHECK(!t.r.place(p,why));p.force=true;CHECK(t.r.place(p,why));
     p.owner=ownerOfTag(3);CHECK(!t.r.place(p,why)&&why.find("refused")!=std::string::npos);sk::testRefusal()={};}
    CHECK(parse("spawned run","run")->verb==Verb::Census&&parse("despawn all run","run")->all&&*parse("despawn 17 run","run")->key==17&&*parse("despawn tag 9 run","run")->tag==9);
    for(auto t:{"spawn titan 0 1 2 3 run","spawn titan 8193 1 2 3 run","spawn dragon 1 1 2 3 run","spawn titan 1 1 run","spawn titan 1 1 2 x run",
                "spawn titan 1 1 2 3 sideways run","spawn titan 1 1 2 3 spread run","spawn titan 1 1 2 3 spread 900 run","spawn titan 1 nan 2 3 run",
                "spawn titan 1 1 2 3","despawn 0 run","despawn tag 0 run","despawn x run","spawned 1 run","spawn titan 1 1 2 3 tag 99999999 run"})CHECK(!parse(t,"run"));
    {auto v=points({0,0,5},4,10);CHECK(v.size()==4&&std::abs(v[0][0]-10)<1e-9&&std::abs(v[1][1]-10)<1e-9&&v[2][2]==5);}
}
// Trap options (trapopts.h) on the lab line and in place(): name=value words parse into the placement (yaw= is the facing
// too); a bad one fails the line; place() refuses an option of another kind or one not built, by name, and takes a built
// one; the hold radius widens the walking kinds' leash.
void options(){
    {auto c=parse("spawn quad 2 1 2 3 hold move.radius=25 weather=off tag 4 run","run");
     CHECK(c&&c->placement.options.get("move.radius")=="25"&&c->placement.options.get("weather")=="off"&&c->tag==4u);}
    {auto c=parse("spawn gun_ww1 1 1 2 3 yaw=90 run","run");CHECK(c&&c->placement.yaw==90&&c->placement.options.has("yaw"));}
    for(auto t:{"spawn quad 1 1 2 3 colour=red run","spawn quad 1 1 2 3 move.radius=0 run","spawn quad 1 1 2 3 weather= run","spawn quad 1 1 2 3 =off run"})CHECK(!parse(t,"run"));
    auto place=[](Run& t,const std::string& kind,Behaviour b,const std::string& opts,std::string& why){
        Placement p;p.kind=kind;p.count=1;p.behaviour=b;p.at={100,200,30};
        for(std::string w:{opts}){size_t at=0;while(at<w.size()){const size_t sp=w.find(' ',at);bool was=false;mod::trapopts::word(p.options,w.substr(at,sp==std::string::npos?std::string::npos:sp-at),was);if(sp==std::string::npos)break;at=sp+1;}}
        return t.r.place(p,why);};
    {Run t;std::string why;
     CHECK(place(t,"quad",Behaviour::Hold,"move.radius=25 weather=off",why)!=0);
     CHECK(place(t,"soldier",Behaviour::Hold,"move.radius=12",why)!=0);
     CHECK(place(t,"gazer",Behaviour::Roam,"ground=keep",why)!=0);
     CHECK(place(t,"titan",Behaviour::Roam,"formation=line",why)==0&&why=="not built yet: formation=line");
     // wait: the group, and each of its waves, so much later than it was called.
     {Run w;Placement q;q.kind="mule";q.count=1;mod::trapopts::put(q.options,"wait","20");mod::trapopts::put(q.options,"wave.count","2");mod::trapopts::put(q.options,"wave.every","30");std::string y;CHECK(w.r.place(q,y)!=0);
      std::vector<uint64_t> off;for(auto& g:w.r.groups())off.push_back(g.second.offset);CHECK((off==std::vector<uint64_t>{20000,50000}));}
     // Where the members of a group stand (formation.h): five in a line of 4 are 4 m apart on one line, turned with the group; rows; all over the circle.
     {Placement q;q.kind="mule";q.count=5;q.spread=4;q.at={100,200,7};auto apart=[](const Vec3& a,const Vec3& b){return std::hypot(a[0]-b[0],a[1]-b[1]);};
      auto ring=points(q);for(auto& x:ring)CHECK(std::fabs(apart(x,q.at)-4)<1e-9&&x[2]==7);
      mod::trapopts::put(q.options,"formation","line");auto l=points(q);for(size_t i=0;i+1<l.size();++i)CHECK(std::fabs(apart(l[i],l[i+1])-4)<1e-9&&std::fabs(l[i][1]-200)<1e-9);CHECK(std::fabs(l[2][0]-100)<1e-9);
      q.yaw=90;l=points(q);for(auto& x:l)CHECK(std::fabs(x[0]-100)<1e-9);CHECK(std::fabs(apart(l[0],l[4])-16)<1e-9);q.yaw=0;
      mod::trapopts::put(q.options,"formation","grid");l=points(q);double mx=0;for(size_t i=0;i<l.size();++i)for(size_t j=0;j<i;++j){CHECK(apart(l[i],l[j])>3.9);mx=std::max(mx,apart(l[i],l[j]));}CHECK(mx<9);
      mod::trapopts::put(q.options,"formation","scatter");q.count=30;q.spread=20;l=points(q);for(size_t i=0;i<l.size();++i){CHECK(apart(l[i],q.at)<=20);for(size_t j=0;j<i;++j)CHECK(apart(l[i],l[j])>2);}CHECK(points(q)==l);
      CHECK(place(t,"mule",Behaviour::Roam,"formation=line",why)!=0);
      CHECK(place(t,"mule",Behaviour::Hold,"yaw=90",why)!=0&&place(t,"soldier",Behaviour::Hold,"yaw=180",why)!=0&&place(t,"titan",Behaviour::Hold,"yaw=90",why)==0);}   // whoever walks can be turned, a boss not
     CHECK(place(t,"titan",Behaviour::Hold,"move.radius=25",why)==0&&why=="not built yet: move.radius=25 for titan");
     CHECK(place(t,"gazer",Behaviour::Roam,"weather=off",why)==0&&why=="not built yet: weather=off for gazer");
     CHECK(place(t,"titan",Behaviour::Roam,"until.seconds=60 respawn.times=2 wave.count=2",why)!=0);
     CHECK(place(t,"titan",Behaviour::Roam,"damage=150",why)==0&&why.rfind("not built yet: damage=150 (unknown: ",0)==0);
     CHECK(place(t,"titan",Behaviour::Roam,"life=150",why)!=0&&place(t,"quad",Behaviour::Roam,"tar.encounter=300 weather=on",why)!=0);   // boss options (bossapi TrapOptions)
     CHECK(place(t,"whale",Behaviour::Roam,"kind.dive=false kind.fly=false",why)!=0&&place(t,"whale",Behaviour::Roam,"kind.fly=true",why)==0);
     CHECK(place(t,"titan",Behaviour::Roam,"tar.encounter=300",why)==0&&why.find("not built yet: tar.encounter")==0);
     CHECK(place(t,"quad",Behaviour::Roam,"kind.dive=true",why)==0&&why.find("not an option of quad")!=std::string::npos);
     CHECK(place(t,"quad",Behaviour::Roam,"move.radius=25",why)==0&&why=="move.radius is for hold");
     // The walking kinds' awareness and movement: built; a route needs its points.
     CHECK(place(t,"soldier",Behaviour::Roam,"aware=calm move.engage=30",why)!=0&&place(t,"mule",Behaviour::Roam,"aware=alert move.mode=follow",why)!=0);
     CHECK(place(t,"soldier_ww2",Behaviour::Roam,"move.mode=route move.route=r1",why)==0&&why.find("came without its points")!=std::string::npos);
     CHECK(place(t,"titan",Behaviour::Roam,"aware=calm move.engage=40",why)!=0&&place(t,"titan",Behaviour::Roam,"aware=alert",why)==0&&why.find("not built yet: aware=alert")==0);
     // Weapons for the walking kinds; Higgs's ring, phase and life; life for a titan too.
     CHECK(place(t,"soldier_ww2",Behaviour::Roam,"weapon=69",why)!=0&&place(t,"demens",Behaviour::Roam,"weapon=80",why)!=0);
     CHECK(place(t,"higgs",Behaviour::Roam,"kind.ring=8 kind.phase=1 life=150",why)!=0);
     // Higgs hold is not built (live mx4: he walked 28-30 m to the porter): refused by name, never placed as a roam.
     CHECK(place(t,"higgs",Behaviour::Hold,"kind.ring=8 kind.phase=1",why)==0&&why.find("higgs cannot hold")==0&&why.find("hold is not built")!=std::string::npos);
     CHECK(place(t,"mule",Behaviour::Roam,"speed=150 life=50",why)!=0&&place(t,"gazer",Behaviour::Roam,"life=200",why)!=0);
     CHECK(place(t,"higgs",Behaviour::Roam,"speed=150",why)==0&&why.find("not an option of higgs")!=std::string::npos);
     CHECK(place(t,"mule",Behaviour::Roam,"steal=false",why)!=0&&place(t,"quad",Behaviour::Roam,"kind.reinforce=false mercy=true",why)!=0&&place(t,"soldier",Behaviour::Roam,"target=none",why)!=0);
     CHECK(place(t,"soldier",Behaviour::Roam,"target=point",why)==0&&why.find("not built yet: target=point")==0&&why.find("unknown")!=std::string::npos);
     CHECK(place(t,"titan",Behaviour::Roam,"life=150",why)!=0);
     t.steps(60);CHECK(t.r.census().find("move.engage=30 aware=calm")!=std::string::npos);}
    {const Vec3 p{100,200,30};CHECK(leash(p,{Vec3{110,200,30}},20).empty()&&leash(p,{Vec3{125,200,30}},20).size()==1&&leash(p,{Vec3{110,200,30}},0).size()==1);}
}
// Lifetime (until.seconds from its first member in the world, until.far from the porter), respawn (respawn.times after
// respawn.seconds once beaten), waves (wave.count every wave.every s) and a trap's state: cleared only once every group
// of it, its waves and respawns included, is beaten; a lifetime's end or a release is never a clear.
void lifetimes(){
    auto put=[](Run& t,const std::string& opts,const std::string& owner,uint32_t n=2){
        Placement p;p.kind="titan";p.count=n;p.at={100,200,30};p.owner=owner;std::string why;
        size_t at=0;while(at<opts.size()){const size_t sp=opts.find(' ',at);bool was=false;mod::trapopts::word(p.options,opts.substr(at,sp==std::string::npos?std::string::npos:sp-at),was);if(sp==std::string::npos)break;at=sp+1;}
        const uint32_t k=t.r.place(p,why);CHECK(k);return k;};
    auto alive=[](Run& t,const std::string& owner){size_t n=0;for(auto& [k,g]:t.r.groups())n+=g.p.owner==owner&&g.state==State::Alive;return n;};
    {Run t;const auto k=put(t,"until.seconds=2","tag:1");t.steps(60);CHECK(t.state(k)==State::Alive&&t.g.actors.size()==2);
     t.steps(5);CHECK(t.state(k)==State::Alive);t.steps(25);CHECK(t.state(k)==State::Gone&&t.g.actors.empty()&&t.r.groups().at(k).expired);
     CHECK(t.r.groups().at(k).why.find("lifetime")!=std::string::npos&&!t.r.trapState("tag:1").cleared()&&t.r.trapState("tag:1").gone());}
    // trapsync: a trap's boss members in placement order; the traplife line.
    {Run t;put(t,"","tag:7",2);put(t,"","tag:7",1);t.steps(60);const auto m=t.r.bossMembers("tag:7");
     CHECK(m.size()==3&&m[0]<m[1]&&m[1]<m[2]&&t.r.bossMembers("tag:8").empty()&&!t.r.trapState("tag:7").gone());
     auto l=parseTrapLife("traplife 7 2 40 run","run");CHECK(l&&l->tag==7&&l->member==2&&l->percent==40);
     for(auto x:{"traplife 7 8 40 run","traplife 7 2 101 run","traplife 0 2 40 run","traplife 7 2 run","traplife 7 2 40"})CHECK(!parseTrapLife(x,"run"));}
    {Run t;t.look.porterKnown=true;t.look.porterAt={100,200,30};const auto k=put(t,"until.far=50","tag:2");t.steps(60);CHECK(t.state(k)==State::Alive);
     t.look.porterAt={140,200,30};t.steps(3);CHECK(t.state(k)==State::Alive);
     t.look.porterAt={160,200,30};t.steps(3);CHECK(t.state(k)==State::Gone&&t.g.actors.empty()&&!t.r.trapState("tag:2").cleared());}
    {Run t;const auto k=put(t,"respawn.times=2 respawn.seconds=1","tag:3",1);t.steps(60);CHECK(t.state(k)==State::Alive);
     t.g.actors.clear();t.steps(3);CHECK(t.state(k)==State::Gone&&t.r.groups().at(k).beaten&&alive(t,"tag:3")==0&&t.r.trapState("tag:3").pending==1);
     t.steps(10);CHECK(alive(t,"tag:3")==1);
     t.g.actors.clear();t.steps(15);CHECK(alive(t,"tag:3")==1&&t.r.groups().size()==3);
     t.g.actors.clear();t.steps(15);CHECK(alive(t,"tag:3")==0&&t.r.groups().size()==3&&t.r.trapState("tag:3").cleared());}
    {Run t;put(t,"wave.count=3 wave.every=2","tag:4",1);CHECK(t.r.groups().size()==3);t.steps(55);CHECK(alive(t,"tag:4")==1);
     t.steps(20);CHECK(alive(t,"tag:4")==2);t.steps(20);CHECK(alive(t,"tag:4")==3);
     t.g.actors.clear();t.steps(3);CHECK(t.r.trapState("tag:4").cleared()&&t.r.trapState("tag:4").groups==3);}
    {Run t;put(t,"","tag:5");t.steps(60);CHECK(t.r.releaseOwner("tag:5")==1);t.steps(3);CHECK(!t.r.trapState("tag:5").cleared()&&t.r.trapState("tag:5").other==1);
     put(t,"","tag:6");t.steps(3);t.g.actors.clear();t.steps(3);CHECK(t.r.trapState("tag:6").cleared());}
    // trapsync TrapDespawned: a trap given back by a despawn (releaseOwner, release, releaseAll; queued groups too) reads
    // despawned once none is left; beaten, its lifetime, a load or a Game Over never do.
    {Run t;const auto k=put(t,"","tag:5");t.steps(60);CHECK(!t.r.trapState("tag:5").despawnedAll());
     CHECK(t.r.releaseOwner("tag:5")==1);CHECK(!t.r.trapState("tag:5").despawnedAll());   // still releasing: pending
     t.steps(3);CHECK(t.state(k)==State::Gone&&t.r.groups().at(k).despawned&&t.r.trapState("tag:5").despawnedAll()&&!t.r.trapState("tag:5").gone());
     const auto q=put(t,"wave.count=2 wave.every=30","tag:9",1);t.steps(60);CHECK(alive(t,"tag:9")==1);
     CHECK(t.r.releaseAll()==2);t.steps(3);CHECK(t.state(q)==State::Gone&&t.r.trapState("tag:9").despawned==2&&t.r.trapState("tag:9").despawnedAll());
     const auto b=put(t,"","tag:6");t.steps(60);t.g.actors.clear();t.steps(3);CHECK(t.r.trapState("tag:6").cleared()&&!t.r.trapState("tag:6").despawnedAll()&&!t.r.groups().at(b).despawned);}
    {Run t;const auto k=put(t,"until.seconds=2","tag:1");t.steps(100);CHECK(t.state(k)==State::Gone&&t.r.trapState("tag:1").gone()&&!t.r.trapState("tag:1").despawnedAll());}
    {Run t;const auto k=put(t,"","lab");t.steps(60);CHECK(t.state(k)==State::Alive);
     t.look.loaded=false;t.look.gameOver=true;t.steps(1);CHECK(t.state(k)==State::Gone&&!t.r.groups().at(k).despawned&&!t.r.trapState("lab").despawnedAll());}
    // A job's group whose player is knocked out comes back in the next world, whole, under its own key (the members of a
    // trap are known by their place in it in every game); what was seen beaten stays counted. A wave still to come comes
    // too; one beaten before stays beaten; one being given back does not return.
    {Run t;const auto k=put(t,"","tag:2",3);put(t,"wave.count=2 wave.every=30","tag:3",1);const auto won=put(t,"","tag:4",1),back=put(t,"","tag:5",1);t.steps(80);CHECK(t.state(k)==State::Alive);
     for(auto m:t.r.groups().at(won).members)t.g.actors.erase(m);
     t.g.actors.erase(t.r.groups().at(k).members[0]);t.steps(3);CHECK(t.r.trapState("tag:2").fallen==1&&t.r.trapState("tag:4").cleared());
     t.g.releaseRefuses=true;std::string why;t.r.release(back,why);
     t.look.loaded=false;t.look.gameOver=true;t.steps(1);t.g.releaseRefuses=false;
     CHECK(t.state(k)==State::Queued&&t.r.trapState("tag:2").pending==1&&!t.r.trapState("tag:2").cleared()&&!t.r.trapState("tag:2").despawnedAll()&&t.state(back)==State::Gone);
     t.look.gameOver=false;t.look.loading=true;t.steps(20);t.g.actors.clear();t.look.loading=false;t.look.loaded=true;t.look.manager=M+0x100;t.steps(120);
     CHECK(t.state(k)==State::Alive&&t.r.groups().at(k).alive==3&&t.r.trapState("tag:2").fallen==1&&alive(t,"tag:5")==0&&t.r.trapState("tag:4").cleared()&&alive(t,"tag:4")==0);
     t.steps(300);CHECK(alive(t,"tag:3")==2);
     t.g.actors.clear();t.steps(3);CHECK(t.r.trapState("tag:2").cleared()&&t.r.trapState("tag:2").fallen==3&&t.r.trapState("tag:3").cleared());
     // A job that ends while the world is away takes them with it.
     const auto e=put(t,"","tag:6");t.steps(80);t.look.loading=true;t.steps(1);CHECK(t.state(e)==State::Queued&&t.r.releaseOwner("tag:6")==1&&t.state(e)==State::Gone);}
    {Run t;std::string why;Placement p;p.kind="ghost";p.at={1,2,3};mod::trapopts::put(p.options,"wave.count","2");CHECK(!t.r.place(p,why)&&why.find("waves")!=std::string::npos);}
}
// Beaten in a fight (live 2026-11-27): MULEs and gazers killed in a real fight stay owned by their spawner, so a group
// counted only by what its spawner still holds was never beaten. Each member's life (spawnreg.h life::) decides: the
// group is beaten once none stands (dead, removed, or down unless beaten=dead), while it is still held; one standing
// keeps it; a read that fails keeps it; `killgroup` (its members given back) is still beaten, as gone, not by life.
void lifeBeaten(){
    using life::Life;using life::Body;using life::classify;
    auto mule=[](uint32_t state,uint32_t flags=0){life::Read r;r.live=true;r.read=true;r.state=state;r.flags=flags;return r;};
    CHECK(classify(Body::MuleClass,mule(1))==Life::Standing&&classify(Body::MuleClass,mule(2))==Life::Standing&&classify(Body::MuleClass,mule(3))==Life::Dead);
    CHECK(classify(Body::MuleClass,mule(4,life::Knocked))==Life::Down&&classify(Body::MuleClass,mule(5))==Life::Removed&&classify(Body::MuleClass,mule(0))==Life::Unknown);
    {life::Read r=mule(1);r.live=false;CHECK(classify(Body::MuleClass,r)==Life::Removed&&classify(Body::Gazer,r)==Life::Removed&&classify(Body::Other,r)==Life::Removed);
     r=mule(3);r.read=false;CHECK(classify(Body::MuleClass,r)==Life::Unknown&&classify(Body::Gazer,r)==Life::Unknown);}
    {life::Read g;g.live=true;g.read=true;g.life=40;CHECK(classify(Body::Gazer,g)==Life::Standing&&classify(Body::Other,g)==Life::Standing);
     g.life=0;CHECK(classify(Body::Gazer,g)==Life::Dead);
     g.life=40;g.flags=life::GazerDead;CHECK(classify(Body::Gazer,g)==Life::Dead);}
    CHECK(life::fallen(Life::Down,true)&&!life::fallen(Life::Down,false)&&life::fallen(Life::Dead,false)&&life::fallen(Life::Removed,false));
    CHECK(!life::fallen(Life::Unknown,true)&&!life::fallen(Life::Standing,true));
    {bool seen=false;CHECK(life::seenFirst(Life::Removed,seen)==Life::Unknown&&!seen);CHECK(life::seenFirst(Life::Unknown,seen)==Life::Unknown&&!seen);
     CHECK(life::seenFirst(Life::Standing,seen)==Life::Standing&&seen);CHECK(life::seenFirst(Life::Removed,seen)==Life::Removed);
     bool down=false;CHECK(life::seenFirst(Life::Dead,down)==Life::Dead&&down);}
    {mod::trapopts::Options o;CHECK(life::downCounts(o));mod::trapopts::put(o,"beaten","dead");CHECK(!life::downCounts(o));}
    auto place=[](Run& t,const std::string& owner,uint32_t n,const std::string& beaten=""){Placement p;p.kind="mule";p.count=n;p.at={100,200,30};p.owner=owner;
        if(!beaten.empty())mod::trapopts::put(p.options,"beaten",beaten);std::string why;const auto k=t.r.place(p,why);CHECK(k);return k;};
    auto members=[](Run& t,uint32_t k){return t.r.groups().at(k).members;};
    // One member standing keeps the group; the last one down beats it, by life, with its members still held (no release).
    {Run t;t.r.lifeEveryMs=0;const auto k=place(t,"tag:20",3);t.steps(80);CHECK(t.state(k)==State::Alive);const auto m=members(t,k);CHECK(m.size()==3);
     t.g.lives[m[0]]=Life::Dead;t.g.lives[m[1]]=Life::Removed;t.steps(5);
     CHECK(t.state(k)==State::Alive&&!t.r.groups().at(k).beaten&&!t.r.trapState("tag:20").cleared());
     t.g.lives[m[2]]=Life::Down;t.steps(2);const auto& g=t.r.groups().at(k);
     CHECK(t.state(k)==State::Gone&&g.beaten&&g.byLife&&g.fellAt&&g.why.find("beaten in a fight")!=std::string::npos);
     CHECK(t.g.actors.size()==3&&t.g.count("release mule")==0);   // still held: the bodies stay for the caller (BodyMs)
     const auto st=t.r.trapState("tag:20");CHECK(st.cleared()&&st.byLife==1&&st.beaten==1);
     // the wire keeps how it was beaten (a hot reload)
     Registry back;std::string why;CHECK(back.restore(t.r.save(),why)&&back.groups().at(k).byLife&&back.groups().at(k).beaten);}
    // beaten=dead: a member down keeps the group until it is dead.
    {Run t;t.r.lifeEveryMs=0;const auto k=place(t,"tag:21",2,"dead");t.steps(80);const auto m=members(t,k);CHECK(m.size()==2);
     t.g.lives[m[0]]=Life::Dead;t.g.lives[m[1]]=Life::Down;t.steps(5);CHECK(t.state(k)==State::Alive);
     t.g.lives[m[1]]=Life::Dead;t.steps(2);CHECK(t.state(k)==State::Gone&&t.r.groups().at(k).byLife);}
    // A member whose life cannot be read keeps the group (never cleared on a failed read).
    {Run t;t.r.lifeEveryMs=0;const auto k=place(t,"tag:22",2);t.steps(80);const auto m=members(t,k);
     t.g.lives[m[0]]=Life::Dead;t.g.lives[m[1]]=Life::Unknown;t.steps(5);CHECK(t.state(k)==State::Alive&&!t.r.trapState("tag:22").cleared());}
    // A kind without a life read (standing nullopt): only what its spawner holds counts, as before.
    {Run t;t.r.lifeEveryMs=0;t.g.lifeRead=false;const auto k=place(t,"tag:23",2);t.steps(80);for(auto a:members(t,k))t.g.lives[a]=Life::Dead;
     t.steps(5);CHECK(t.state(k)==State::Alive);}
    // killgroup's way (its members given back outside the registry): still beaten, as gone, not by life.
    {Run t;const auto k=place(t,"tag:24",2);t.steps(80);t.g.actors.clear();t.steps(3);const auto& g=t.r.groups().at(k);
     CHECK(t.state(k)==State::Gone&&g.beaten&&!g.byLife&&g.why.find("all gone")!=std::string::npos);
     const auto st=t.r.trapState("tag:24");CHECK(st.cleared()&&st.byLife==0);}
    // A respawn after a beating by life is timed as after any beating.
    {Run t;t.r.lifeEveryMs=0;Placement p;p.kind="mule";p.count=1;p.at={100,200,30};p.owner="tag:25";mod::trapopts::put(p.options,"respawn.seconds","1");
     std::string why;const auto k=t.r.place(p,why);CHECK(k);t.steps(80);t.g.lives[members(t,k)[0]]=Life::Dead;t.steps(2);
     CHECK(t.state(k)==State::Gone&&t.r.groups().size()==2&&t.r.trapState("tag:25").pending==1);}
    // Read every lifeEveryMs, not every step.
    {Run t;t.r.lifeEveryMs=1000;const auto k=place(t,"tag:26",1);t.steps(80);t.g.lives[members(t,k)[0]]=Life::Dead;
     t.steps(1);t.steps(12);CHECK(t.state(k)==State::Gone);}
}
}
// A boss refused after its place (its arena load refused, live bd1) makes its group Refused with why, never "gone" or stuck;
// a drawn route comes as a route= word and needs move.mode=route.
void refusedRoute(){
    {Run r;std::set<uint64_t> refused;Backend b=r.g.make(Family::Boss);
     b.refused=[&](const Group& g){for(auto m:g.members)if(!refused.count(m))return std::string();return std::string("the arena load was refused: busy");};
     r.r.backend(Family::Boss,b);const auto k=r.place("titan",1,Behaviour::Hold);r.steps(60);CHECK(r.state(k)==State::Alive);
     for(auto m:r.r.groups().at(k).members){refused.insert(m);r.g.actors.erase(m);}
     r.steps(2);CHECK(r.state(k)==State::Refused&&r.r.groups().at(k).why.find("arena load was refused")!=std::string::npos);}
    {auto c=parse("spawn titan 1 100 200 30 roam move.mode=route move.route=r1 route.mode=once route.points=1,2,3/4,5,6/7,8,9 run","run");
     CHECK(c&&c->placement.route.size()==3&&c->placement.route[2][1]==8);
     CHECK(c&&c->placement.routeMode=="once");CHECK(!parse("spawn titan 1 100 200 30 roam route.points=1,2 run","run"));   // a point is three numbers
     Run r;std::string why;Placement p;p.kind="titan";p.count=1;p.at={1,2,3};p.route={{1,2,3},{4,5,6}};
     p.route.clear();CHECK(mod::trapopts::put(p.options,"move.mode","route").empty()&&mod::trapopts::put(p.options,"move.route","r1").empty());
     CHECK(!r.r.place(p,why)&&why.find("came without its points")!=std::string::npos);
     p.route={{1,2,3},{4,5,6}};CHECK(r.r.place(p,why));
     Placement q;q.kind="quad";q.count=1;q.at={1,2,3};q.behaviour=Behaviour::Hold;CHECK(mod::trapopts::put(q.options,"move.mode","follow").empty());CHECK(!r.r.place(q,why)&&why.find("not built yet: move.mode")!=std::string::npos);}
}
static void playerNames(){
    for(const std::string name:{"Ana", "Ana D", "Ana  D", "A\"B", "A=B", "A\\B", "Zoë 山", "😀 D"}){
        mod::trapopts::Options o;CHECK(mod::trapopts::put(o,"games","player").empty());CHECK(mod::trapopts::put(o,"player",name).empty());
        const auto c=parse("spawn quad 1 1 2 3"+mod::trapopts::words(o)+" stamp","stamp");
        CHECK(c&&c->placement.options==o);
    }
    CHECK(parse("spawn quad 1 1 2 3 games=player player=Old_Name stamp","stamp"));
    for(const auto* text:{R"(player="")",R"(player=" Ana")",R"(player="Ana ")",R"(player="Ana D)",R"(player="Ana"D)",R"(player="Ana\q")"})
        CHECK(!parse(std::string("spawn quad 1 1 2 3 games=player ")+text+" stamp","stamp"));
    CHECK(!parse(R"(spawn quad 1 1 2 3 games=player player="Ana stamp" wrong)","stamp"));
}
int main(){
    playerNames();
    {mod::spawnreg::Registry r;r.slots=[]{return int64_t(100);};CHECK(r.census().find("weapon slots 100 free of 288")!=std::string::npos);}
    {mod::spawnreg::Registry r;r.slots=[]{return int64_t(100);};r.slotsText=[]{return std::string("weapon slots 3 free of 288 + overflow 64 (61 in use, 61 handed out)");};
     CHECK(r.census().find("+ overflow 64")!=std::string::npos&&r.census().find("100 free")==std::string::npos);}
table();registry();groups();watch();lines();options();lifetimes();lifeBeaten();refusedRoute();if(failures)return 1;std::puts("spawn registry tests passed");}
