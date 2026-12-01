// The live matrix's state lines (mstate.h) without a game: the line format (every key, in order, unread as "-", no
// space in a value), the lab lines, the groups a read shows, the timings kept from the spawn registry (against the real
// registry with a fake spawner), and mreset's bookkeeping.
#include "mstate.h"
#include <cmath>
#include <cstdio>
#include <set>
using namespace mod::mstate;
namespace sr=mod::spawnreg;
namespace {
int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"mstate oracle line %d: %s\n",__LINE__,#x);++failures;}}while(0)
std::map<std::string,std::string> words(const std::string& line,const char* prefix="MSTATE"){
    std::map<std::string,std::string> m;auto p=parseLine(line,prefix);if(!p)return m;for(auto& [k,v]:*p)m[k]=v;return m;}
// Every key of the row, in the row's order, once each.
bool shaped(const std::string& line,const std::string& row){
    auto p=parseLine(line);if(!p)return false;
    const auto& k=keys(row);if(k.empty()||p->size()!=k.size())return false;
    for(size_t i=0;i<k.size();++i)if((*p)[i].first!=k[i])return false;
    return (*p)[0].second==row;}
// A spawner whose members may come later (arrive) and stay in the world a while after their release (linger).
struct Fake {
    std::set<uint64_t> in,coming;uint64_t next=100;bool arriveLater=false;
    sr::Backend make(){sr::Backend b;
        b.place=[this](const sr::Group& g,std::vector<uint64_t>& m,std::string&){for(uint32_t i=0;i<g.p.count;++i){m.push_back(next);(arriveLater?coming:in).insert(next++);}return sr::Result::Ok;};
        b.alive=[this](const sr::Group& g){uint32_t n=0;for(auto a:g.members)n+=in.count(a)?1:0;return n;};
        b.coming=[this](const sr::Group& g){uint32_t n=0;for(auto a:g.members)n+=coming.count(a)?1:0;return n;};
        b.release=[this](const sr::Group& g,std::string&){for(auto a:g.members){in.erase(a);coming.erase(a);}return sr::Result::Ok;};
        return b;}
    void arrive(){for(auto a:coming)in.insert(a);coming.clear();}
};
struct Run {
    sr::Registry r;Fake f;Timings t;uint64_t now=10000;sr::Look look{true,0x1000,0x2000};uint32_t lingering=0;
    Run(){for(auto fam:{sr::Family::Boss,sr::Family::Human,sr::Family::Mule,sr::Family::Bt})r.backend(fam,f.make());r.lingerMs=0;}
    void steps(int n){for(int i=0;i<n;++i){r.step(look,now);t.observe(r.groups(),now,[this](const sr::Group&){return lingering;});now+=100;}}
    uint32_t place(const std::string& kind,uint32_t n,const std::string& opts=""){
        auto c=sr::parse("spawn "+kind+" "+std::to_string(n)+" 100 200 30 "+opts+" S","S");if(!c)return 0;std::string why;return r.place(c->placement,why);}
};
void format(){
    CHECK(clean("a b=c")=="a_b_c"&&clean("")=="-"&&clean("x\ty")=="x_y");
    Words w;w.put("a",std::nullopt).put("b",std::string("two words")).put("c",num(1.25,1)).put("d",num(std::nan(""))).put("e",whole(-3));
    const auto line=w.line();
    CHECK(line=="MSTATE a=- b=two_words c=1.2 d=- e=-3"||line=="MSTATE a=- b=two_words c=1.3 d=- e=-3");
    auto m=words(line);CHECK(m.size()==5&&m["a"]=="-"&&m["b"]=="two_words"&&m["e"]=="-3");
    CHECK(!parseLine("MSTATE a=1 b")&&!parseLine("MSTATEX a=1")&&!parseLine("MSTATE a=1=2")&&!parseLine("MSTATE =1")&&parseLine("MSTATE"));
    CHECK(ratioPct(150.0,100.0)&&std::fabs(*ratioPct(150.0,100.0)-150)<1e-9);
    CHECK(ratioPct(2.0,1.0)&&std::fabs(*ratioPct(2.0,1.0)-200)<1e-9);   // a titan's damage scale halved: life 200 %
    CHECK(!ratioPct(1.0,0.0)&&!ratioPct(std::nullopt,1.0)&&!ratioPct(1.0,std::nan("")));
    CHECK(std::fabs(flat({0,0,0},{3,4,50})-5)<1e-9);   // on the ground plane: a member on a slope is not farther
}
void rows(){
    Timings t;World w;w.porter=Vec3{1.04,2,3};w.spawnMode=true;w.kinds=23;w.loaded=20;w.firstKey=7;w.reset="clean";w.groupsLive=1;w.godmode=true;w.patrolPaths=12;w.modPaths=1;
    w.pathsMade=2;w.pathsTorn=1;w.pathsBorrowed=0;
    CHECK(words(worldLine(w,t))["paths_delta"]=="-");   // no base read yet: unread, never the whole count
    w.pathsBase=11;
    const auto wl=worldLine(w,t);CHECK(shaped(wl,"world"));
    auto m=words(wl);CHECK(m["porter_x"]=="1.0"&&m["spawnmode"]=="on"&&m["preload_ms"]=="-"&&m["mercy"]=="-"&&m["godmode"]=="on"&&m["first_key"]=="7"&&m["patrol_paths"]=="12"&&m["mod_paths"]=="1"
          &&m["paths_made"]=="2"&&m["paths_torn"]=="1"&&m["paths_delta"]=="1"&&m["paths_borrowed"]=="0");
    {World z=w;z.patrolPaths=std::nullopt;CHECK(words(worldLine(z,t))["paths_delta"]=="-");}
    {World z=w;z.patrolPaths=9;CHECK(words(worldLine(z,t))["paths_delta"]=="-2");}
    // patrol: stalled wins over ours (it walks by the forced destination); refused only without a path of its own.
    CHECK(patrolOf(true,false,false)=="ours"&&patrolOf(true,true,false)=="stalled"&&patrolOf(false,false,true)=="refused"&&patrolOf(false,false,false)=="-");
    CHECK(patrolOf(true,false,false,true)=="leashed"&&patrolOf(true,true,false,true)=="stalled");
    CHECK(patrolOf(true,false,false,false,true)=="engaged"&&patrolOf(false,false,true,false,true)=="engaged"&&patrolOf(true,true,false,true,true)=="engaged");
    CHECK(patrolOf(false,false,false,false,true)=="-");   // nothing planned for it: not an engaged plan either
    // A member nothing could be read of: every reading "-", never 0.
    Member b;b.group=3;b.index=1;b.kind="mule";
    const auto bl=memberLine(b,t);CHECK(shaped(bl,"member"));
    m=words(bl);
    for(auto k:{"x","dist","home_dist","porter_dist","life","life_pct","hp_pct","aware","ai_alert","ai_target","held","steer","patrol","path","node","visited","speed_pct","weather_off","dive","ready_ms","despawn_ms","walks","forced","puts"})CHECK(m[k]=="-");
    CHECK(m["alive"]=="0"&&m["member"]=="1");
    // A member read: distances on the ground plane from the group's point, its own ring point and the porter.
    Member a=b;a.alive=true;a.at=Vec3{106,208,40};a.point={100,200,30};a.home={103,204,30};a.porter=Vec3{106,200,0};a.life=75;a.lifeFull=150;a.lifePct=150;a.aware="calm";a.held=1;a.patrol="ours";a.path="ours";a.node=2;a.visited=3;
    m=words(memberLine(a,t));
    CHECK(m["dist"]=="10.0"&&m["home_dist"]=="5.0"&&m["porter_dist"]=="8.0"&&m["hp_pct"]=="50.0"&&m["life_pct"]=="150.0"&&m["aware"]=="calm"&&m["held"]=="1"&&m["patrol"]=="ours"&&m["path"]=="ours"&&m["node"]=="2"&&m["visited"]=="3"&&m["life"]=="75.0");
    // A group line: its options, its why (spaces cleaned), every key in order.
    Run r;const uint32_t k=r.place("mule",2,"hold life=150 move.radius=5");CHECK(k);
    const auto gl=groupLine(r.r.groups().at(k),r.t,0);CHECK(shaped(gl,"group"));
    m=words(gl);CHECK(m["kind"]=="mule"&&m["state"]=="queued"&&m["move"]=="hold"&&m["opts"]=="move.radius:5,life:150"&&m["ready_ms"]=="-"&&m["target"]=="porter"&&m["aware"]=="normal");
    CHECK(shaped(endLine(2,5),"end")&&words(endLine(2,5))["members"]=="5");
    // homes: the ring spawnreg::points puts a group's members on.
    sr::Placement p;p.at={0,0,0};p.count=4;p.spread=10;CHECK(std::fabs(homeOf(p,1)[1]-10)<1e-9&&std::fabs(homeOf(p,0)[0]-10)<1e-9);
    p.count=1;CHECK(homeOf(p,0)==p.at);
    p.options={};sr::Placement q;q.behaviour=sr::Behaviour::Hold;CHECK(moveOf(q)=="hold");
    CHECK(mod::trapopts::put(q.options,"move.mode","follow").empty()&&moveOf(q)=="follow");
}
void lines(){
    CHECK(parseState("mstate all S","S")&&parseState("mstate all S","S")->all);
    CHECK(parseState("mstate S","S")&&parseState("mstate S","S")->all);
    auto a=parseState("mstate 12 S","S");CHECK(a&&!a->all&&a->key==12);
    CHECK(!parseState("mstate all","S")&&!parseState("mstate 0 S","S")&&!parseState("mstate x S","S")&&!parseState("mstate 1 2 S","S")&&!parseState("mstat S","S"));
    CHECK(parseReset("mreset S","S")==ResetMs&&parseReset("mreset 30 S","S")==30000u);
    CHECK(!parseReset("mreset","S")&&!parseReset("mreset 601 S","S")&&!parseReset("mreset 0 S","S")&&!parseReset("mreset 1 2 S","S"));
}
void selection(){
    Run r;const uint32_t a=r.place("titan",1),b=r.place("mule",2);CHECK(a&&b);
    CHECK(nextKey(r.r.groups())==b+1&&nextKey({})==1);
    const uint32_t first=nextKey(r.r.groups());const uint32_t c=r.place("soldier",1);
    Ask all;CHECK(selected(r.r.groups(),all,1)==std::vector<uint32_t>({a,b,c}));
    CHECK(selected(r.r.groups(),all,first)==std::vector<uint32_t>{c});   // a row sees only its own groups
    Ask one;one.all=false;one.key=a;CHECK(selected(r.r.groups(),one,first)==std::vector<uint32_t>{a});
    one.key=999;CHECK(selected(r.r.groups(),one,1).empty());
}
void timings(){
    // Ready: from the registry's first step on the group to its first member in the world, not to its members coming.
    {Run r;r.f.arriveLater=true;r.steps(60);const uint32_t k=r.place("mule",3);r.steps(3);
     const auto& g=r.r.groups().at(k);CHECK(g.state==sr::State::Alive&&g.alive==0&&g.coming==3);
     CHECK(!r.t.readyMs(k));
     const uint64_t asked=g.asked;r.steps(4);r.f.arrive();const uint64_t at=r.now;r.steps(2);
     CHECK(r.t.readyMs(k)&&*r.t.readyMs(k)==at-asked);
     // Despawned: from the release to none of it left in the world (a boss's fight still ending: present).
     std::string why;r.lingering=2;CHECK(r.r.release(k,why));r.steps(1);const uint64_t released=r.r.groups().at(k).releasing;
     CHECK(r.r.groups().at(k).state==sr::State::Gone&&!r.t.despawnMs(k));
     r.steps(5);CHECK(!r.t.despawnMs(k));r.lingering=0;const uint64_t gone=r.now;r.steps(1);
     CHECK(r.t.despawnMs(k)&&*r.t.despawnMs(k)==gone-released);
     auto m=words(groupLine(r.r.groups().at(k),r.t,0));CHECK(m["despawn_ms"]==std::to_string(gone-released)&&m["ready_ms"]==std::to_string(at-asked)&&m["state"]=="gone");}
    // A group released before it was placed was never in the world: no despawn time.
    {Run r;const uint32_t k=r.place("mule",1);std::string why;CHECK(r.r.release(k,why));r.steps(70);CHECK(!r.t.despawnMs(k)&&!r.t.readyMs(k));}
    // The spawn mode's preload: every kind in, from the mode's start; a new mode starts over.
    {Timings t;t.mode(true,1000,5,23,3000);CHECK(!t.preloadMs());t.mode(true,1000,23,23,15000);CHECK(t.preloadMs()==14000u);
     t.mode(true,1000,23,23,20000);CHECK(t.preloadMs()==14000u);
     t.mode(false,0,0,0,21000);CHECK(t.preloadMs()==14000u);
     t.mode(true,30000,1,23,30500);CHECK(!t.preloadMs());t.mode(true,30000,0,0,31000);CHECK(!t.preloadMs());}
}
void reset(){
    Reset r;Census dirty;dirty.groups=1;Census clean;
    CHECK(!r.step(clean,0)&&r.state()=="-");   // none asked
    r.ask(1000,9);CHECK(r.active()&&r.state()=="pending"&&r.firstKey()==9);
    CHECK(!r.step(clean,1100));CHECK(!r.step(dirty,1300));CHECK(!r.step(clean,1400));CHECK(!r.step(clean,1800));   // clean, then dirty: the wait starts again
    auto done=r.step(clean,1900);CHECK(done&&done->rfind("MRESET row=done state=clean ms=900 first_key=9 ",0)==0&&!r.active()&&r.state()=="clean");
    CHECK(done&&words(*done,"MRESET")["spheres"]=="0");
    // Spheres at the points, mod-owned patrol paths remaining, a world not loaded: not clean.
    Census s;s.spheres=1;CHECK(!s.clean());Census w;w.world=false;CHECK(!w.clean());
    Census p;p.paths=1;CHECK(!p.clean()&&words("MRESET "+p.words(),"MRESET")["paths"]=="1");
    for(auto c:{Census{0,1,0,0,0,0,0,true},Census{0,0,1,0,0,0,0,true},Census{0,0,0,1,0,0,0,true},Census{0,0,0,0,1,0,0,true},Census{0,0,0,0,0,1,0,true}})CHECK(!c.clean());
    CHECK(clean.clean());
    // A world that never comes clean: the timeout says what is left.
    r.ask(5000,12,3000);CHECK(!r.step(s,6000));auto t=r.step(s,8000);
    CHECK(t&&t->rfind("MRESET row=done state=timeout ms=3000 first_key=12",0)==0&&words(*t,"MRESET")["spheres"]=="1"&&r.state()=="timeout");
    CHECK(!r.step(s,9000));
}

bool has(const std::string& s,const std::string& part){return s.find(part)!=std::string::npos;}
void members(){
    Timings t;Member m;m.group=4;m.index=0;m.kind="mule";m.id=77;m.alive=true;m.at=Vec3{3,4,9};m.point={0,0,0};m.home={3,0,0};m.porter=Vec3{3,10,0};
    m.life=50;m.lifeFull=6000;m.aware="alert";m.speedPct=200;m.muleType=2;m.patrol="stalled";m.path="ours";m.node=1;m.visited=3;m.state="alive";
    const auto j=memberJson(m,t);
    CHECK(has(j,"\"id\":77")&&has(j,"\"position\":[3,4,9]")&&has(j,"\"dist_m\":5")&&has(j,"\"home_m\":4")&&has(j,"\"porter_m\":6"));
    CHECK(has(j,"\"life\":{\"current\":50,\"full\":6000}")&&has(j,"\"ai\":\"alert\"")&&has(j,"\"speed\":2,")&&has(j,"\"mule_type\":2")&&has(j,"\"patrol\":\"stalled\"")&&has(j,"\"path\":\"ours\"")&&has(j,"\"node\":1")&&has(j,"\"visited\":3"));
    CHECK(has(j,"\"yaw\":null")&&has(j,"\"weapon\":null")&&has(j,"\"ready_ms\":null"));
    // The walker's counters: walks started, forced destinations written, times put there (a live row asserts puts 0).
    {Member w=m;w.walks=2;w.forced=40;w.puts=0;const auto wj=memberJson(w,t);CHECK(has(wj,"\"walks\":2")&&has(wj,"\"forced\":40")&&has(wj,"\"puts\":0"));
     auto wl=words(memberLine(w,t));CHECK(wl["walks"]=="2"&&wl["forced"]=="40"&&wl["puts"]=="0");
     CHECK(wl["auth"]=="-"&&has(wj,"\"auth\":null"));
     Member a=w;a.auth=7;a.authEpoch=2;a.authMine=0;a.puppet=1;a.puppetSteps=30;const auto aj=memberJson(a,t);auto al=words(memberLine(a,t));
     CHECK(al["auth"]=="7"&&al["auth_epoch"]=="2"&&al["auth_mine"]=="0"&&al["puppet"]=="1"&&al["puppet_steps"]=="30"&&has(aj,"\"auth\":7")&&has(aj,"\"puppet\":1")&&has(aj,"\"auth_mine\":0"));
     CHECK(has(memberJson(m,t),"\"puts\":null"));
     CHECK(wl["engaged"]=="-"&&wl["noticed"]=="-"&&wl["suspicion"]=="-"&&has(wj,"\"engaged\":null")&&has(wj,"\"suspicion\":null"));
     Member k=w;k.engaged="fighting";k.noticed="yes";k.suspicion=0.5;auto kl=words(memberLine(k,t));const auto kj=memberJson(k,t);
     CHECK(kl["engaged"]=="fighting"&&kl["noticed"]=="yes"&&kl["suspicion"]=="0.50"&&has(kj,"\"engaged\":\"fighting\"")&&has(kj,"\"noticed\":\"yes\"")&&has(kj,"\"suspicion\":0.5"));
     CHECK(wl["cond"]=="-"&&has(wj,"\"cond\":null"));Member c=w;c.cond="knocked";CHECK(words(memberLine(c,t))["cond"]=="knocked"&&has(memberJson(c,t),"\"cond\":\"knocked\""));}
    m.aware="calm";CHECK(has(memberJson(m,t),"\"ai\":\"asleep\""));m.aware="woken";CHECK(has(memberJson(m,t),"\"ai\":\"awake\""));
    Member u;u.kind="titan";const auto uj=memberJson(u,t);   // nothing read: null, never a value
    CHECK(has(uj,"\"ai\":null")&&has(uj,"\"position\":null")&&has(uj,"\"life\":null")&&has(uj,"\"speed\":null")&&has(uj,"\"aware\":null"));
    CHECK(mod::mstate::json("a\"b\\c\n")=="\"a\\\"b\\\\c\\u000a\"");
    const auto line=membersLine("tag 5",{3,4},{m,u},t);
    CHECK(line.rfind("SPAWNMEMBERS {\"ask\":\"tag 5\",\"groups\":[3,4],\"members\":[{",0)==0&&line.back()=='}'&&line.find('\n')==std::string::npos);
    // The lab line and the groups of a job trap.
    CHECK(parseMembers("spawnmembers S","S")&&parseMembers("spawnmembers S","S")->by==MembersAsk::All);
    auto k=parseMembers("spawnmembers 7 S","S");CHECK(k&&k->by==MembersAsk::Key&&k->n==7);
    auto g=parseMembers("spawnmembers tag 82 S","S");CHECK(g&&g->by==MembersAsk::Tag&&g->n==82);
    CHECK(!parseMembers("spawnmembers tag S","S")&&!parseMembers("spawnmembers tag 0 S","S")&&!parseMembers("spawnmembers 7","S")&&!parseMembers("spawnmembers x 7 S","S"));
    Run r;const uint32_t a=r.place("mule",1,"tag 82"),b=r.place("mule",1),c=r.place("titan",1,"tag 82");CHECK(a&&b&&c);
    MembersAsk tag;tag.by=MembersAsk::Tag;tag.n=82;CHECK(selected(r.r.groups(),tag,1)==std::vector<uint32_t>({a,c}));
    tag.n=83;CHECK(selected(r.r.groups(),tag,1).empty());
}
void porter(){
    PorterWatch w;CHECK(parsePorter("porterstate S","S")&&!parsePorter("porterstate","S")&&!parsePorter("porterstate x S","S"));
    w.observe(false,false,1000);w.observe(true,false,1100);w.observe(false,false,1200);CHECK(w.caughtSeen());   // a catch between two reads is seen
    for(uint64_t at=1300;at<2000;at+=100)w.observe(std::nullopt,true,at);   // one Game Over over many ticks: one
    w.observe(false,false,2000);w.observe(false,true,2100);CHECK(w.annihilations()==2);
    Porter p;p.at=Vec3{1134,301,150};p.blood=80;p.bloodFull=100;p.dead=false;p.caught=false;
    const auto line=porterLine(p,w,3000);
    CHECK(line.rfind("PORTER {\"position\":[1134,301,150],\"blood\":{\"current\":80,\"full\":100},\"alive\":true,\"down\":false,\"caught\":false,\"caught_seen\":true,\"annihilations\":2,\"since_ms\":2000}",0)==0);
    w.read();CHECK(!w.caughtSeen()&&has(porterLine(Porter{},w,3000),"\"position\":null,\"blood\":null,\"alive\":null"));
}
}
int main(){
    format();rows();lines();selection();timings();reset();members();porter();
    {namespace sr=mod::spawnreg;   // a gone or refused group's members are never looked up (live mx4)
     CHECK(readsActor(sr::State::Alive)&&readsActor(sr::State::Releasing));
     CHECK(!readsActor(sr::State::Gone)&&!readsActor(sr::State::Refused)&&readsActor(sr::State::Placing));}
    if(failures){std::fprintf(stderr,"%d mstate oracle(s) failed\n",failures);return 1;}
    std::puts("mstate: format, lab lines, selection, timings and reset ok");
    return 0;
}
