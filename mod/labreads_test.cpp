// The Strandbox live matrix's lab reads and commands (labreads.h) without a game: the gate (a release build refuses
// first), the lines, killgroup against the real spawn registry with a fake spawner (the group counted beaten, its respawn
// timed and its trap cleared, as after a fight; a despawn would not be), jobdoc over a real Strandbox draft, boardstate
// over a real job board and memstate's mark. One mutant per protection (Makefile LABREADS_MUTANTS).
#include "labreads.h"
#include "mstate.h"
#include "../world/json.h"
#include <cstdio>
#include <set>
using namespace mod::labreads;
namespace sr=mod::spawnreg;
namespace {
int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"labreads oracle line %d: %s\n",__LINE__,#x);++failures;}}while(0)
std::map<std::string,std::string> words(const std::string& line,const char* prefix="KILLGROUP"){
    std::map<std::string,std::string> m;auto p=mod::mstate::parseLine(line,prefix);if(!p)return m;for(auto& [k,v]:*p)m[k]=v;return m;}
// A spawner whose members stay until released (a beating in the game: the members gone without a release).
struct Fake {
    std::set<uint64_t> in;uint64_t next=100;unsigned releases=0;
    sr::Backend make(){sr::Backend b;
        b.place=[this](const sr::Group& g,std::vector<uint64_t>& m,std::string&){for(uint32_t i=0;i<g.p.count;++i){m.push_back(next);in.insert(next++);}return sr::Result::Ok;};
        b.alive=[this](const sr::Group& g){uint32_t n=0;for(auto a:g.members)n+=in.count(a)?1:0;return n;};
        b.release=[this](const sr::Group& g,std::string&){++releases;for(auto a:g.members)in.erase(a);return sr::Result::Ok;};
        return b;}
};
struct Run {
    sr::Registry r;Fake f;uint64_t now=10000;sr::Look look{true,0x1000,0x2000};
    Run(){for(auto fam:{sr::Family::Boss,sr::Family::Human,sr::Family::Mule,sr::Family::Bt})r.backend(fam,f.make());r.lingerMs=0;}
    void steps(int n){for(int i=0;i<n;++i){r.step(look,now);now+=100;}}
    uint32_t place(const std::string& line){auto c=sr::parse(line+" S","S");if(!c)return 0;std::string why;return r.place(c->placement,why);}
    sr::State state(uint32_t k)const{return r.groups().at(k).state;}
};
mod::jobeditor::Here at(double x,double z,double y=5){mod::jobeditor::Here h;h.known=true;h.at={x,y,z};return h;}

void gate(){
    CHECK(std::string(refusal({true,true})).find("release build")!=std::string::npos);   // a release build, lab or not
    CHECK(std::string(refusal({false,true})).find("release build")!=std::string::npos);
    CHECK(std::string(refusal({false,false})).find("puppet_probe")!=std::string::npos);
    CHECK(std::string(refusal({true,false})).empty());
}
void lines(){
    CHECK(parseWord("lastrun S","S","lastrun")&&!parseWord("lastrun","S","lastrun")&&!parseWord("lastrun T","S","lastrun")&&!parseWord("lastrun x S","S","lastrun")&&!parseWord("jobdoc S","S","lastrun"));
    CHECK(!parseWord("jobdoc S","","jobdoc"));
    {auto a=parseKill("killgroup 3 S","S");CHECK(a&&a->by==KillAsk::Key&&a->n==3&&askText(*a)=="3");}
    {auto a=parseKill("killgroup tag 33 S","S");CHECK(a&&a->by==KillAsk::Tag&&a->n==33&&askText(*a)=="tag 33");}
    {auto a=parseKill("killgroup trap t1 S","S");CHECK(a&&a->by==KillAsk::Trap&&a->trap=="t1"&&askText(*a)=="trap t1");}
    CHECK(!parseKill("killgroup S","S")&&!parseKill("killgroup 0 S","S")&&!parseKill("killgroup tag S","S")&&!parseKill("killgroup tag 0 S","S")
          &&!parseKill("killgroup tag 99999999 S","S")&&!parseKill("killgroup all S","S")&&!parseKill("killgroup 3 T","S")&&!parseKill("killgroup trap a\"b S","S")
          &&!parseKill("killgroup 3 4 S","S")&&!parseKill("killgroup 3","S"));
    {auto m=parseMem("memstate S","S");CHECK(m&&!*m);m=parseMem("memstate mark S","S");CHECK(m&&*m);CHECK(!parseMem("memstate now S","S")&&!parseMem("memstate","S"));}
}
// lifestate: what the registry reads of each member's life, a group's verdict and how it was beaten.
void lifestate(){
    {auto a=parseLife("lifestate 3 S","S");CHECK(a&&a->by==KillAsk::Key&&a->n==3);a=parseLife("lifestate tag 7 S","S");CHECK(a&&a->by==KillAsk::Tag&&a->n==7);
     CHECK(!parseLife("killgroup 3 S","S")&&!parseLife("lifestate S","S")&&!parseKill("lifestate 3 S","S"));}
    namespace lf=sr::life;
    Run t;const uint32_t k=t.place("spawn mule 2 1176 336 151 tag 40");CHECK(k);t.steps(60);CHECK(t.state(k)==sr::State::Alive);
    auto seen=[](uint32_t id,uint32_t state,bool live=true){LifeSeen m;m.id=id;m.actor=0x5000+id;m.body=lf::Body::MuleClass;m.read.live=live;m.read.read=live;m.read.state=state;m.hp=state==3?0.f:300.f;return m;};
    LifeGroup lg;lg.group=&t.r.groups().at(k);lg.lives=true;lg.members={seen(1,3),seen(2,1)};
    auto ls=lifeLines("tag 40",{lg});CHECK(ls.size()==4);
    auto m0=words(ls[0],"LIFESTATE"),m1=words(ls[1],"LIFESTATE"),g=words(ls[2],"LIFESTATE"),e=words(ls[3],"LIFESTATE");
    CHECK(m0["row"]=="member"&&m0["id"]=="1"&&m0["actor"]=="0x5001"&&m0["body"]=="mule"&&m0["state"]=="3"&&m0["life"]=="dead"&&m0["fallen"]=="1");
    CHECK(m1["life"]=="standing"&&m1["fallen"]=="0");
    CHECK(g["row"]=="group"&&g["key"]==std::to_string(k)&&g["kind"]=="mule"&&g["lives"]=="read"&&g["standing"]=="1"&&g["fallen"]=="1"&&g["beaten"]=="0"&&g["by"]=="none"&&g["down"]=="beaten");
    CHECK(e["row"]=="end"&&e["ask"]=="tag_40"&&e["groups"]=="1");
    // Not live (freed, or reused by another actor): removed, fallen, its state not shown.
    lg.members={seen(3,1,false)};ls=lifeLines("x",{lg});m0=words(ls[0],"LIFESTATE");CHECK(m0["life"]=="removed"&&m0["fallen"]=="1"&&m0["state"]=="-");
    // killgroup's beating reads `by=gone`.
    kill(t.r,{k});t.steps(1);lg.group=&t.r.groups().at(k);lg.members.clear();g=words(lifeLines("x",{lg})[0],"LIFESTATE");CHECK(g["beaten"]=="1"&&g["by"]=="gone");
}
void killgroup(){
    // A lab group with one respawn: killed, it is beaten at the next step and placed again 10 s later.
    {Run t;const uint32_t k=t.place("spawn mule 1 1176 336 151 tag 33 respawn.times=1 respawn.seconds=10");CHECK(k);t.steps(60);CHECK(t.state(k)==sr::State::Alive);
     KillAsk a;a.by=KillAsk::Tag;a.n=33;const auto keys=killKeys(t.r.groups(),a,33);CHECK(keys.size()==1&&keys[0]==k);
     const auto v=kill(t.r,keys);CHECK(v.size()==1&&v[0].result=="released"&&t.f.in.empty());
     t.steps(1);const auto& g=t.r.groups().at(k);CHECK(g.state==sr::State::Gone&&g.beaten&&!g.byLife);   // killgroup: beaten as gone, not by life
     auto ls=killLines(askText(a),v);CHECK(ls.size()==2);
     auto w=words(ls[0]);CHECK(w["row"]=="group"&&w["key"]==std::to_string(k)&&w["kind"]=="mule"&&w["owner"]=="tag:33"&&w["state"]=="alive"&&w["members"]=="1"&&w["result"]=="released"&&w["why"]=="-");
     auto e=words(ls[1]);CHECK(e["row"]=="end"&&e["ask"]=="tag_33"&&e["groups"]=="1"&&e["killed"]=="1"&&e["method"]=="released_as_beaten"&&e["death"]=="not_native");
     // The respawn: a new group of the same trap, placed 10 s after the beating.
     uint32_t again=0;for(auto& [key,x]:t.r.groups())if(key!=k&&x.p.owner=="tag:33")again=key;
     CHECK(again&&!t.r.trapState("tag:33").cleared());t.steps(50);CHECK(t.state(again)!=sr::State::Alive);t.steps(60);CHECK(t.state(again)==sr::State::Alive);
     kill(t.r,{again});t.steps(1);CHECK(t.r.trapState("tag:33").cleared());}
    // A key: that group only; another group of the trap stays; a group not alive yet is skipped, nothing released.
    {Run t;const uint32_t a=t.place("spawn soldier 2 100 200 30 tag 5"),b=t.place("spawn soldier 1 120 200 30 tag 5");t.steps(60);
     KillAsk ask;ask.by=KillAsk::Key;ask.n=b;const auto keys=killKeys(t.r.groups(),ask,0);CHECK(keys.size()==1&&keys[0]==b);
     kill(t.r,keys);t.steps(1);CHECK(t.state(b)==sr::State::Gone&&t.r.groups().at(b).beaten&&t.state(a)==sr::State::Alive&&!t.r.trapState("tag:5").cleared());
     KillAsk none;none.by=KillAsk::Key;none.n=999;CHECK(killKeys(t.r.groups(),none,0).empty());
     const uint32_t c=t.place("spawn soldier 1 140 200 30");const unsigned before=t.f.releases;
     const auto v=kill(t.r,{c});CHECK(v.size()==1&&v[0].result=="skipped"&&v[0].why=="not alive (queued)"&&t.f.releases==before);
     CHECK(words(killLines("x",v)[0])["why"]=="not_alive_(queued)");}
    // The loaded job's trap by its trigger id: the tag of that trigger's open trap.
    {mod::jobs::Job j;j.triggers.resize(3);j.triggers[0].id="t1";j.triggers[1].id="t2";j.triggers[2].id="t3";
     const std::vector<std::pair<unsigned,uint32_t>> traps{{1,7},{2,9}};
     CHECK(trapTag(j,traps,"t2")==7u&&trapTag(j,traps,"t3")==9u&&!trapTag(j,traps,"t1")&&!trapTag(j,traps,"t9"));}
}
void jobdoc(){
    CHECK(jobdocJson(nullptr)=="{\"open\":false}");
    mod::jobeditor::Editor e([](const std::string&){return true;});
    CHECK(json::parse(jobdocJson(&e)).get("open").boolean(true)==false);
    CHECK(e.apply("new",at(0,0),1).ok);
    {auto v=json::parse(jobdocJson(&e));CHECK(v.get("open").boolean()&&!v.get("valid").boolean(true)&&!v.get("errors").items().empty());}
    CHECK(e.apply("cp 10",at(100,0)).ok&&e.valid());
    {const auto text=jobdocJson(&e);auto v=json::parse(text);const auto back=mod::jobs::parse(e.document());CHECK(back.has_value());
     CHECK(v.get("valid").boolean()&&v.get("errors").items().empty()&&v.get("format").integer()==1&&back&&v.get("digest").string()==mod::jobs::digestHex(*back));
     CHECK(v.get("doc").get("format").integer()==1&&v.get("doc").get("checkpoints").items().size()==1&&v.get("doc").get("modes").items().size()==1);
     CHECK(text.find(",\"doc\":"+e.document()+"}")!=std::string::npos);   // the canonical document itself, unchanged
     const auto& cp=v.get("doc").get("checkpoints").items()[0].get("at").items();CHECK(cp.size()==3&&cp[0].real()==100&&cp[1].real()==5&&cp[2].real()==0);}   // presence axes
    const auto quad=std::to_string(mod::spawnkinds::indexOf("quad"));
    CHECK(e.apply("spawn "+quad+" 2 0 0 3 0 60 0",at(10,4)).ok);
    CHECK(json::parse(jobdocJson(&e)).get("format").integer()==2);
    CHECK(e.apply("spawnopt 0 move.radius 25",at(0,0)).ok);
    {auto v=json::parse(jobdocJson(&e));CHECK(v.get("format").integer()==3&&v.get("doc").get("triggers").items().size()==1&&v.get("tier").string()=="boss");}
    CHECK(e.apply("mode 1",at(0,0)).ok);
    {auto v=json::parse(jobdocJson(&e));const auto& m=v.get("doc").get("modes").items();CHECK(m.size()==1&&m[0].string()=="race");}
}
void boardstate(){
    CHECK(boardJson(nullptr,false)=="{\"on\":false}");
    mod::jobboard::Board b([](const std::string&){return true;});
    b.open(true);
    const std::string listing=R"({"jobs":[{"id":"ab12cd34ef56","version":2,"digest":"00ff","name":"Socket line","tier":"weather","runs":3,"likes":1,"modes":["race"],"traps":[]},
        {"id":"cd34ef56ab12","version":1,"digest":"11aa","name":"Hill convoy","tier":"message","runs":0,"likes":0,"modes":["coop"],"traps":[]},
        {"id":"ef56ab12cd34","version":5,"digest":"22bb","name":"Both ways","tier":"enemies","runs":0,"likes":0,"modes":["coop","race"],"traps":[]}]})";
    b.community(mod::jobclient::listOf(listing));
    {auto v=json::parse(boardJson(&b,true));const auto& rows=v.get("rows").items();
     CHECK(v.get("on").boolean()&&v.get("open").boolean()&&v.get("drawn").boolean()&&v.get("source").string()=="community"&&v.get("filter").string()=="all modes"&&v.get("level").integer()==0);
     CHECK(rows.size()==3&&rows[0].get("id").string()=="ab12cd34ef56"&&rows[0].get("name").string()=="Socket line"&&rows[0].get("mode").string()=="race"
           &&rows[1].get("mode").string()=="convoy"&&rows[2].get("mode").string()=="both"&&rows[2].get("version").integer()==5);
     CHECK(v.get("row").integer()==0&&v.get("selected").get("id").string()=="ab12cd34ef56"&&v.get("community").integer()==3);}
    b.key(mod::jobboard::Key::Down);b.key(mod::jobboard::Key::Down);
    {auto v=json::parse(boardJson(&b,false));CHECK(v.get("row").integer()==2&&v.get("selected").get("name").string()=="Both ways"&&!v.get("drawn").boolean(true));}
    b.key(mod::jobboard::Key::PageDown);b.key(mod::jobboard::Key::PageDown);   // the race filter: the convoy-only job is not shown
    {auto v=json::parse(boardJson(&b,false));const auto& rows=v.get("rows").items();
     CHECK(v.get("filter").string()=="race"&&rows.size()==2&&rows[0].get("name").string()=="Socket line"&&rows[1].get("name").string()=="Both ways");}
    b.close();CHECK(!json::parse(boardJson(&b,false)).get("open").boolean(true));
    mod::jobboard::Board empty;CHECK(json::parse(boardJson(&empty,false)).get("row").isNull()&&json::parse(boardJson(&empty,false)).get("selected").isNull());
}
void memstate(){
    MemMark m;Memory now;now.workingSet=uint64_t(200)<<20;now.privateBytes=uint64_t(100)<<20;
    {auto v=json::parse(m.json(now,1000,0));CHECK(v.get("working_set_mb").real()==200&&v.get("private_mb").real()==100&&v.get("peak_mb").isNull()
                                                  &&v.get("mark_mb").isNull()&&v.get("since_mark_mb").isNull()&&v.get("mark_ago_ms").isNull()&&v.get("spawn_mode_mb").isNull());}
    m.mark(now,1000);now.privateBytes=uint64_t(1400)<<20;
    {auto v=json::parse(m.json(now,61000,100.5));CHECK(v.get("mark_mb").real()==100&&v.get("since_mark_mb").real()==1300&&v.get("mark_ago_ms").integer()==60000&&v.get("spawn_mode_mb").real()==100.5);}
    now.privateBytes=uint64_t(50)<<20;CHECK(json::parse(m.json(now,61000,0)).get("since_mark_mb").real()==-50);
    Memory unread;CHECK(json::parse(m.json(unread,61000,0)).get("since_mark_mb").isNull());
}
}
int main(){
    gate();lines();killgroup();lifestate();jobdoc();boardstate();memstate();
    if(failures){std::fprintf(stderr,"%d labreads failures\n",failures);return 1;}
    std::puts("labreads tests passed");return 0;
}
