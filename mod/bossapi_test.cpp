// The boss API's Director against a fake executor, and the whale controller fix against fake memory.
#include "bossapi.h"
#include "spawners.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
using namespace mod::bossapi;
namespace {
int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"bossapi oracle line %d: %s\n",__LINE__,#x);++failures;}}while(0)
// The game as the Director sees it through the executor.
struct Game {
    std::array<uint32_t,Kinds> pool{};std::array<bool,Kinds> loading{},ready{};std::set<uint32_t> fights,entities;std::map<uint32_t,Kind> kinds;
    std::vector<std::string> calls;std::string logged;bool spawnRefuses=false,loadRefuses=false,endRefuses=false;std::map<uint32_t,std::string> fixes;std::map<uint32_t,Vec3> held,places;
    Exec exec(){Exec x;
        x.load=[this](Kind k,uint32_t n,std::string& why){calls.push_back(std::string("load ")+name(k)+" "+std::to_string(n));if(loadRefuses){why="no";return Result::Refused;}
            pool[size_t(k)]=n;loading[size_t(k)]=true;return Result::Ok;};
        x.loaded=[this](Kind k,std::string&){if(!loading[size_t(k)])return Result::Refused;ready[size_t(k)]=true;return Result::Ok;};
        x.unload=[this](Kind k,std::string&){calls.push_back(std::string("unload ")+name(k));pool[size_t(k)]=0;loading[size_t(k)]=ready[size_t(k)]=false;return Result::Ok;};
        x.spawn=[this](uint32_t key,Kind k,const Vec3&,Behaviour b,std::string& why){calls.push_back(std::string("spawn ")+name(k)+" "+name(b));
            if(spawnRefuses){why="outside the territory";return Result::Refused;}
            if(!ready[size_t(k)]){why="not loaded";return Result::Refused;}
            size_t n=0;for(auto f:fights)if(kinds[f]==k)++n;
            if(n>=pool[size_t(k)]){why="no free actor";return Result::Refused;}
            fights.insert(key);kinds[key]=k;return Result::Ok;};
        x.entity=[this](uint32_t key)->uint64_t{return entities.count(key)?0x1000+key:0;};
        x.fighting=[this](uint32_t key){return fights.count(key)>0;};
        x.end=[this](uint32_t key,std::string& why){calls.push_back("end");if(endRefuses){why="busy";return Result::Refused;}fights.erase(key);entities.erase(key);return Result::Ok;};
        x.whaleFix=[this](uint32_t key){calls.push_back("fix");auto it=fixes.find(key);return it==fixes.end()?std::string("fixed"):it->second;};
        x.whaleHold=[this](uint32_t key,const Vec3& at){calls.push_back("hold");held[key]=at;return std::string("held");};
        x.whaleUnhold=[this](uint32_t key){calls.push_back("unhold");held.erase(key);};
        x.whalePlace=[this](uint32_t key)->std::optional<Vec3>{auto it=places.find(key);if(it==places.end())return std::nullopt;return it->second;};
        x.whaleMove=[this](uint32_t key,const Vec3& to){calls.push_back("move");places[key]=to;return true;};
        x.log=[this](const std::string& r){logged+=r;};
        return x;}
    size_t count(const std::string& c)const{size_t n=0;for(const auto& x:calls)if(x==c)++n;return n;}
};
constexpr uint64_t P=0x1000,M=0x2000;
struct Run {Director d;Game g;uint64_t now=10000;Look look{true,P,M};
    void steps(int n){auto x=g.exec();for(int i=0;i<n;++i){d.step(look,x,now);now+=100;}}
    std::vector<uint32_t> place(Kind k,uint32_t n,Behaviour b=Behaviour::Roam){std::string why;Placement p;p.kind=k;p.count=n;p.behaviour=b;p.at={100,200,30};return d.place(p,why);}
    size_t in(State s){size_t n=0;for(const auto& [k,b]:d.bosses())if(b.state==s)++n;return n;}
};
// A fake whale entity with its controller component.
struct Mem {
    std::map<uint64_t,uint8_t> m;
    template<class T> void put(uint64_t a,T v){for(size_t i=0;i<sizeof v;++i)m[a+i]=reinterpret_cast<uint8_t*>(&v)[i];}
    template<class T> T get(uint64_t a){T v{};for(size_t i=0;i<sizeof v;++i)reinterpret_cast<uint8_t*>(&v)[i]=m[a+i];return v;}
    mod::discovery::Sampler sampler(){return mod::discovery::Sampler([this](uint64_t a,void* o,size_t n){for(size_t i=0;i<n;++i){auto it=m.find(a+i);if(it==m.end())return false;static_cast<uint8_t*>(o)[i]=it->second;}return true;},B);}
    static constexpr uint64_t B=0x140000000,G=B+0x1100000,E=0x30000000,A=E+0x1000,C=E+0x2000,X=E+0x3000,PO=E+0x4000,PT=E+0x5000,PQ=E+0x6000;
    void type(uint64_t vt,uint64_t d){uint64_t fn=G+(vt&0xffff);put<uint64_t>(B+vt,fn);uint8_t b[8]={0x48,0x8d,0x05,0,0,0,0,0xc3};int32_t x=int32_t(B+d-(fn+7));std::memcpy(b+3,&x,4);for(int i=0;i<8;++i)m[fn+uint64_t(i)]=b[i];}
    void object(uint64_t at,uint64_t vt){for(uint64_t i=0;i<0x100;++i)m[at+i]=0;put<uint64_t>(at,B+vt);}
    Mem(){type(0x3e00000,ControllerType);type(0x3e00100,0x4c00000);type(0x3e00200,0x4d00000);
        object(E,0x3f00000);put<int32_t>(E+0x90,2);put<uint64_t>(E+0x98,A);put<uint64_t>(A,X);put<uint64_t>(A+8,C);
        object(X,0x3f00010);object(C,0x3e00000);put<uint64_t>(C+0x48,E);put<uint8_t>(C+ControllerPending,0);put<uint64_t>(C+ControllerParameter,PT);
        object(PO,0x3e00100);object(PT,0x3e00100);object(PQ,0x3e00200);}
    std::string fix(uint64_t own){auto s=sampler();return whaleFix(s,E,own,[this](uint64_t at,uint64_t v){put(at,v);});}
};
void checks(){
    // Three titans that hold: one load with a pool of three, then one spawn per tick, each fighting once it has an entity.
    {Run r;auto keys=r.place(Kind::Titan,3,Behaviour::Hold);CHECK(keys.size()==3&&keys[0]==KeyBase);
     r.steps(80);CHECK(r.g.count("load titan 3")==1&&r.g.count("spawn titan hold")==3&&r.in(State::Spawning)==3);
     for(auto k:keys)r.g.entities.insert(k);
     r.steps(2);CHECK(r.in(State::Fighting)==3);
     // Released: ended by id, then the load given back once none is left.
     CHECK(r.d.releaseAll()==3);r.steps(10);CHECK(r.g.count("end")==3&&r.in(State::Gone)==3&&r.g.count("unload titan")==1&&!r.d.loaded(Kind::Titan));}
    // A larger group while bosses of the kind live: no reload while one is alive; then the pool is raised by a reload.
    {Run r;auto first=r.place(Kind::Titan,2);r.steps(80);for(auto k:first)r.g.entities.insert(k);r.steps(2);
     r.place(Kind::Titan,3);r.steps(40);CHECK(r.g.count("unload titan")==0&&r.in(State::Queued)==3);   // 5 wanted, pool 2, two alive
     std::string why;for(auto k:first)r.d.release(k,why);r.steps(80);
     CHECK(r.g.count("unload titan")==1&&r.g.count("load titan 3")==1&&r.in(State::Spawning)==3);}
    // Whales one at a time: the second is asked only after the first has its entity and its controller was checked.
    {Run r;auto keys=r.place(Kind::Whale,2);r.steps(80);CHECK(r.g.count("spawn whale roam")==1&&r.in(State::Queued)==1);
     r.g.entities.insert(keys[0]);r.steps(3);CHECK(r.g.count("fix")==1&&r.g.count("spawn whale roam")==2);
     r.g.fixes[keys[1]]="its setup has not run yet (+0x69 set)";r.g.entities.insert(keys[1]);r.steps(3);CHECK(r.g.count("fix")>=2&&r.in(State::Fighting)==2);
     r.g.fixes.erase(keys[1]);r.steps(2);CHECK(r.d.bosses().at(keys[1]).fixed);}
    // A whale does not hold; the count is bounded; a refused spawn retries, then is refused for good.
    {Run r;CHECK(r.place(Kind::Titan,MaxBosses).size()==MaxBosses);CHECK(r.place(Kind::Titan,1).empty());}
    // A whale held at its point: once it fights with its entity and its controller checked, its anchor is set; taken
    // out when it is released, and at a Game Over.
    {Run r;auto w=r.place(Kind::Whale,2,Behaviour::Hold);CHECK(w.size()==2);r.steps(80);for(auto k:w)r.g.entities.insert(k);r.steps(20);
     CHECK(r.g.count("hold")==2&&r.g.held.size()==2&&r.g.held.count(w[0])&&r.d.bosses().at(w[0]).held);
     std::string why;r.d.release(w[0],why);r.steps(3);CHECK(r.g.count("unhold")==1&&!r.g.held.count(w[0])&&r.g.held.count(w[1]));
     r.look.loaded=false;r.look.gameOver=true;r.steps(1);CHECK(r.g.held.empty()&&r.g.count("unhold")==2);}
    {Run r;auto w=r.place(Kind::Whale,1,Behaviour::Roam);r.steps(80);r.g.entities.insert(w[0]);r.steps(10);CHECK(r.g.count("hold")==0);
     r.g.places[w[0]]={5000,5000,0};r.steps(50);CHECK(r.g.count("move")==0);}   // roaming: never held, never put back
    // The leash: a held whale that wandered (live wh1: 500 m north, then to the porter) is put back at its anchor,
    // keeping its height; never while a catch runs or the porter is near it; not more than once every 3 s.
    {Run r;auto w=r.place(Kind::Whale,1,Behaviour::Hold);r.steps(80);r.g.entities.insert(w[0]);r.steps(20);CHECK(r.d.bosses().at(w[0]).held);
     const Vec3 a=r.d.bosses().at(w[0]).at;r.g.places[w[0]]={a[0]+30,a[1],a[2]+5};r.steps(40);CHECK(r.g.count("move")==0);   // within the leash
     r.g.places[w[0]]={a[0],a[1]+500,a[2]+7};r.look.caught=true;r.steps(40);CHECK(r.g.count("move")==0);   // a catch runs
     r.look.caught=false;r.look.porterAt=Vec3{a[0]+10,a[1]+520,a[2]};r.steps(1);CHECK(r.g.count("move")==1&&r.g.places[w[0]]==a);   // at the anchor's height
     r.g.places[w[0]]={a[0],a[1]+500,a[2]};r.steps(5);CHECK(r.g.count("move")==1);r.steps(30);CHECK(r.g.count("move")==2);}
    // The anchor: the game's computation (porter + 200 m toward the whale's point) given the mod's porter ends at it.
    for(auto [q,a]:{std::pair<Vec3,Vec3>{{100,50,7},{-300,20,40}},{{5,5,5},{5,5,9}},{{-1e4,3e3,0},{2,-8,150}}}){
        const Vec3 t=waitPosition(heldPorter(q,a),q);CHECK(std::abs(t[0]-a[0])<1e-6&&std::abs(t[1]-a[1])<1e-6&&t[2]==a[2]);}
    {HoldTable t;Vec3 q{10,20,30};CHECK(!t.porterFor(0x1000,q)&&t.hold(0x1000,{50,60,70})&&t.size()==1);
     const uint64_t f=t.porterFor(0x1000,q);Vec3 p{};std::memcpy(p.data(),reinterpret_cast<const void*>(f+PorterPlace),24);CHECK(f&&p==heldPorter(q,{50,60,70}));
     CHECK(!t.porterFor(0x2000,q));t.release(0x1000);CHECK(!t.porterFor(0x1000,q)&&!t.size());
     t.hold(0x1,{0,0,0});t.hold(0x2,{0,0,0});t.clear();CHECK(!t.size());}
    {Run r;r.g.spawnRefuses=true;r.place(Kind::Titan,1);r.steps(50);CHECK(r.in(State::Queued)==1);r.steps(400);CHECK(r.in(State::Refused)==1&&r.g.count("unload titan")==1);}
    {Run r;r.g.loadRefuses=true;r.place(Kind::Titan,2);r.steps(60);CHECK(r.in(State::Refused)==2&&r.g.count("spawn titan roam")==0);}
    // A release that is refused is tried again (at most ReleaseMs); a fight the game ended is still released once, so its
    // territory is dropped and the load can be given back (live wh2).
    {Run r;auto k=r.place(Kind::Titan,1);r.steps(80);r.g.endRefuses=true;std::string why;r.d.release(k[0],why);r.steps(20);CHECK(r.g.count("end")>=2&&r.in(State::Releasing)==1);
     r.g.endRefuses=false;r.steps(20);CHECK(r.in(State::Gone)==1);}
    {Run r;auto k=r.place(Kind::Titan,1);r.steps(80);r.g.fights.clear();r.steps(5);CHECK(r.in(State::Gone)==1&&r.g.count("end")==1);
     r.steps(40);CHECK(r.g.count("unload titan")==1);}
    {Run r;auto k=r.place(Kind::Titan,1);r.steps(80);r.g.endRefuses=true;std::string why;r.d.release(k[0],why);r.steps(int(ReleaseMs/100)+20);
     CHECK(r.in(State::Gone)==1&&r.d.bosses().at(k[0]).why.find("timed out")!=std::string::npos);}
    // Another world: every boss forgotten (no end in the new world), the old load given back once it settled.
    {Run r;r.place(Kind::Titan,2);r.steps(80);CHECK(r.in(State::Spawning)==2);r.look.manager=M+0x100;r.steps(3);
     CHECK(r.in(State::Gone)==2&&r.g.count("end")==0);r.steps(80);CHECK(r.g.count("unload titan")==1);}
    {Run r;r.place(Kind::Titan,2);r.steps(80);r.look.manager=M+0x100;r.g.fights.clear();r.steps(1);r.place(Kind::Titan,1);r.steps(120);   // a boss asked in the new world: the old load first
     size_t unload=r.g.calls.size(),load=0;for(size_t i=0;i<r.g.calls.size();++i){if(r.g.calls[i]=="unload titan"&&unload==r.g.calls.size())unload=i;if(r.g.calls[i]=="load titan 1")load=i;}
     CHECK(unload<r.g.calls.size()&&load>unload&&r.in(State::Spawning)==1);}
    {Run r;r.place(Kind::Titan,1);r.look.loaded=false;r.steps(80);CHECK(r.g.calls.empty());}   // nothing while the world is not loaded
    // A Game Over with the world standing (live gm1): the whale releasing is forgotten at once, no end in the dying
    // world; a titan asked meanwhile waits for the next world, after the old load is given back.
    {Run r;auto w=r.place(Kind::Whale,1);r.steps(80);r.g.entities.insert(w[0]);r.steps(3);std::string why;r.d.release(w[0],why);
     r.g.endRefuses=true;r.steps(2);r.look.loaded=false;r.look.gameOver=true;r.steps(1);
     CHECK(r.in(State::Gone)==1&&r.d.bosses().at(w[0]).why.find("Game Over")!=std::string::npos);
     const size_t ends=r.g.count("end");auto t=r.place(Kind::Titan,2);r.steps(50);CHECK(r.in(State::Queued)==2&&r.g.count("end")==ends);
     r.look.gameOver=false;r.look.loaded=true;r.g.endRefuses=false;r.g.fights.clear();r.steps(150);
     CHECK(r.g.count("unload whale")==1&&r.g.count("load titan 2")==1&&r.in(State::Spawning)==2);}
    // The whale controller: set to the fight's own parameter only when its setup ran and +0xd8 names a parameter of its class.
    {Mem m;CHECK(m.fix(Mem::PO)=="fixed"&&m.get<uint64_t>(Mem::C+ControllerParameter)==Mem::PO);CHECK(m.fix(Mem::PO)=="ok");}
    {Mem m;m.type(0x3e00300,WhaleComponentType);m.object(Mem::X,0x3e00300);auto s=m.sampler();std::string why;
     CHECK(!whaleComponent(s,Mem::E,why)&&why.find("0 DSCatcherWhale")==0);   // not naming the entity
     m.put<uint64_t>(Mem::X+0x48,Mem::E);s=m.sampler();CHECK(whaleComponent(s,Mem::E,why)==Mem::X);}
    {Mem m;m.put<uint8_t>(Mem::C+ControllerPending,1);CHECK(m.fix(Mem::PO).find("setup")!=std::string::npos&&m.get<uint64_t>(Mem::C+ControllerParameter)==Mem::PT);}
    {Mem m;m.put<uint64_t>(Mem::C+ControllerParameter,Mem::PQ);CHECK(m.fix(Mem::PO).find("left alone")!=std::string::npos&&m.get<uint64_t>(Mem::C+ControllerParameter)==Mem::PQ);}
    {Mem m;m.put<uint64_t>(Mem::X,Mem::B+0x3e00000);m.put<uint64_t>(Mem::X+0x48,Mem::E);CHECK(m.fix(Mem::PO).find("2 DSStrandObject")!=std::string::npos&&m.get<uint64_t>(Mem::C+ControllerParameter)==Mem::PT);}
    // The lab lines.
    {auto c=parse("bossplace titan 10 1 2 3 hold spread 25 run","run");CHECK(c&&c->verb==Verb::Place&&c->placement.count==10&&c->placement.behaviour==Behaviour::Hold&&c->placement.spread==25&&c->placement.at[2]==3);}
    {auto c=parse("bossplace whale 2 -5.5 6 7 run","run");CHECK(c&&c->placement.kind==Kind::Whale&&c->placement.behaviour==Behaviour::Roam&&c->placement.spread<0);}
    CHECK(parse("bossrelease all run","run")->all&&*parse("bossrelease 0xf00003 run","run")->key==0xf00003&&parse("bosses run","run")->verb==Verb::Census);
    for(auto t:{"bossplace titan 0 1 2 3 run","bossplace titan 65 1 2 3 run","bossplace dragon 1 1 2 3 run","bossplace titan 1 1 2 run","bossplace titan 1 1 2 x run",
                "bossplace titan 1 1 2 3 sideways run","bossplace titan 1 1 2 3 spread run","bossplace titan 1 nan 2 3 run","bossplace titan 1 1 2 3","bossrelease 12 run","bosses 1 run"})CHECK(!parse(t,"run"));
    // The octopus and the quad: their own arena loads (pool by kind), roaming only (hold and toward are the titan path's).
    {Run r;CHECK(r.place(Kind::Octopus,1,Behaviour::Hold).empty()&&r.place(Kind::Quad,1,Behaviour::Toward).empty());
     auto o=r.place(Kind::Octopus,2);auto q=r.place(Kind::Quad,3);CHECK(o.size()==2&&q.size()==3);r.steps(120);
     CHECK(r.g.count("load octopus 2")==1&&r.g.count("load quad 3")==1&&r.g.count("spawn octopus roam")==2&&r.g.count("spawn quad roam")==3);
     CHECK(r.d.releaseAll()==5);r.steps(40);CHECK(r.g.count("unload octopus")==1&&r.g.count("unload quad")==1&&r.in(State::Gone)==5);}
    {auto c=parse("bossplace octopus 2 1 2 3 spread 50 run","run");CHECK(c&&c->placement.kind==Kind::Octopus&&c->placement.count==2&&c->placement.spread==50);
     CHECK(kindNamed("quad")==Kind::Quad&&catcherType(Kind::Octopus)==0&&catcherType(Kind::Quad)==1&&kindNamed("ghost")==Kind::Ghost&&catcherType(Kind::Ghost)==4);}
    // The ghost: one at a time (its unit's pool is 1), roaming.
    {Run r;CHECK(r.place(Kind::Ghost,2).empty()&&r.place(Kind::Ghost,1,Behaviour::Hold).empty());CHECK(r.place(Kind::Ghost,1).size()==1&&r.place(Kind::Ghost,1).empty());
     r.steps(80);CHECK(r.g.count("load ghost 1")==1&&r.g.count("spawn ghost roam")==1);}
    // The group's points: a ring of the spread around the point.
    {Placement p;p.count=4;p.at={0,0,5};p.spread=10;auto v=points(p);CHECK(v.size()==4&&std::abs(v[0][0]-10)<1e-9&&std::abs(v[1][1]-10)<1e-9&&v[2][2]==5);}
}
}
int main(){checks();if(failures)return 1;std::puts("boss API tests passed");}
