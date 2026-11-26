// The spawn registry across a hot reload (spawnfront.h, spawnwire.h), game-free and in one process: the registry's
// state survives its wire form exactly, and a registry lent to a "module" (spawnfront::Held, reloaded every few steps)
// behaves exactly like the resident's own: the same keys, states, notes, census, parse results and spawner calls, step
// by step, through placing, streaming, lifetimes, respawns, waves, releases, a Game Over, spawn-mode holds and a
// spawner that throws. Each protection has a MUTANT_SPAWNFRONT_* / MUTANT_SPAWNWIRE_* macro this test must fail on.
#include "spawnfront.h"
#include "modfeat_abi.h"
#include <cstdio>
#include <memory>
#include <set>
#include <stdexcept>
using namespace mod::spawnreg;
using mod::spawnfront::Front;using mod::spawnfront::Held;
namespace {
int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"spawnfront oracle line %d: %s\n",__LINE__,#x);++failures;}}while(0)
// The game as the registry sees it through the four backends (the same fake in both worlds).
struct Game {
    std::vector<std::string> calls;std::map<std::string,uint32_t> pool;std::map<std::string,bool> in;std::set<uint64_t> actors;uint64_t next=100;
    bool throwPlace=false;
    Backend make(Family f){Backend b;b.pooled=f==Family::Human||f==Family::Mule;
        b.load=[this](const std::string& k,uint32_t n,std::string&){calls.push_back("load "+k+" "+std::to_string(n));pool[k]=n;in[k]=false;return Result::Ok;};
        b.loaded=[this](const std::string& k,std::string& why){if(!pool.count(k))return Result::Refused;if(!in[k]){in[k]=true;why="streaming";return Result::Waiting;}return Result::Ok;};
        b.unload=[this](const std::string& k,std::string&){calls.push_back("unload "+k);pool.erase(k);in.erase(k);return Result::Ok;};
        b.place=[this,f](const Group& g,std::vector<uint64_t>& m,std::string& why){
            calls.push_back("place "+std::to_string(g.key)+" "+g.p.kind+" "+std::to_string(g.p.count)+trapopts_words(g));
            if(throwPlace)throw std::runtime_error("the spawner's memory is unreadable");
            if((f==Family::Human||f==Family::Mule)&&(!pool.count(g.p.kind)||!in[g.p.kind])){why="not loaded";return Result::Refused;}
            for(uint32_t i=0;i<g.p.count;++i){m.push_back(next);actors.insert(next++);}
            return Result::Ok;};
        b.alive=[this](const Group& g){uint32_t n=0;for(auto a:g.members)n+=actors.count(a)?1:0;return n;};
        if(f==Family::Boss)b.coming=[](const Group&){return uint32_t(0);};
        b.release=[this](const Group& g,std::string&){calls.push_back("release "+std::to_string(g.key));for(auto a:g.members)actors.erase(a);return Result::Ok;};
        if(f==Family::Boss)b.refused=[](const Group&){return std::string();};
        return b;}
    static std::string trapopts_words(const Group& g){std::string s;for(auto& [n,v]:g.p.options.set)s+=" "+n+"="+v;return s;}
};
void setUp(Registry& r,Game& g,std::vector<std::string>& notes){
    for(auto f:{Family::Boss,Family::Human,Family::Mule,Family::Bt})r.backend(f,g.make(f));
    r.lingerMs=0;r.note=[&notes](const std::string& l){notes.push_back(l);};
    r.slotsText=[]{return std::string("weapon slots 200 free of 288");};
}
// The resident's world with a module beside it: the resident's Registry (local, its backends real here), the Front,
// the module's Held (a new one at every reload), the hand-over (one parked state).
struct Lent {
    Registry local;Game g;std::vector<std::string> notes,front;Front f{local};std::unique_ptr<Held> module;std::optional<std::string> parked;
    unsigned reloads=0;
    Lent(){setUp(local,g,notes);f.note=[this](const std::string& l){front.push_back(l);};}
    Held::Host host(){Held::Host h;
        h.has=[this](uint32_t fam){return mod::spawnfront::spawnerHas(local,fam);};
        h.spawner=[this](uint32_t fam,uint32_t op,const std::string& in,std::string& out){   // as Host::cSpawner: the resident's failure as -1
            try{return mod::spawnfront::serveSpawner(local,fam,op,in,out);}catch(const std::exception& e){out=e.what();return -1;}};
        h.weaponSlots=[]{return int64_t(INT64_MIN);};
        h.slotsText=[this](std::string& t){if(!local.slotsText)return false;t=local.slotsText();return true;};
        h.note=[this](const std::string& l){notes.push_back(l);};
        return h;}
    mod::spawnfront::Call call(){return [this](const std::string& s,const std::string& in,std::string& out){return module?module->serve(s,in,out):0;};}
    void detach(){if(module&&module->holds())parked=module->give();module.reset();}
    void attach(){module=std::make_unique<Held>();std::string why;if(parked&&module->take(*parked,host(),why))parked.reset();}
    void change(bool load){
        f.beforeChange([this](const std::string& s){parked=s;return true;});
        detach();if(load)attach();
        auto left=parked;parked.reset();
        const auto line=f.afterChange(left,load,call());if(!line.empty())front.push_back(line);
        ++reloads;}
};
struct Direct {Registry r;Game g;std::vector<std::string> notes;Direct(){setUp(r,g,notes);}};
Placement at(const std::string& kind,uint32_t n,std::vector<std::pair<std::string,std::string>> opts={},const std::string& owner="lab"){
    Placement p;p.kind=kind;p.count=n;p.at={100,200,30};p.owner=owner;
    for(auto& [k,v]:opts){const auto w=mod::trapopts::put(p.options,k,v);if(!w.empty())std::fprintf(stderr,"option %s: %s\n",k.c_str(),w.c_str());}
    return p;}
void wireRoundTrip(){
    Direct d;std::string why;
    auto r1=d.r.place(at("titan",2),why);auto r2=d.r.place(at("soldier",3,{{"until.seconds","5"}},"tag:4"),why);
    auto p=at("mule",2,{{"move.mode","route"}});p.route={{1,2,3},{4.5,5.25,6}};p.routeMode="pingpong";p.yaw=33.5f;p.zGiven=false;
    d.r.place(p,why);d.r.place(at("gazer",1,{{"respawn.times","2"},{"wave.count","2"}}),why);CHECK(r1&&r2);
    Look l{true,0x1000,0x2000};l.porterKnown=true;l.porterAt={1.5,-2.25,3};
    for(uint64_t t=10000;t<20000;t+=100)d.r.step(l,t);
    d.r.preload("soldier_ww2",15000);d.r.hold("soldier_vn");d.r.holdPool=48;
    const auto s=d.r.save();
    Registry back;CHECK(back.restore(s,why));CHECK(back.save()==s);CHECK(back.census()!="");
    CHECK(back.groups().size()==d.r.groups().size());
    for(const auto& [k,g]:d.r.groups()){const auto& h=back.groups().at(k);
        CHECK(h.members==g.members&&h.state==g.state&&h.born==g.born&&h.despawned==g.despawned&&h.expired==g.expired&&h.beaten==g.beaten&&h.notBefore==g.notBefore&&h.offset==g.offset&&h.p.route==g.p.route&&h.p.options==g.p.options&&h.p.yaw==g.p.yaw);}
    // Cut short, another layout, garbage: refused, nothing changed.
    const auto before=back.save();
    CHECK(!back.restore(s.substr(0,s.size()-1),why));CHECK(!back.restore(s+"x",why));CHECK(!back.restore("SRG2",why));CHECK(!back.restore("",why));
    CHECK(back.save()==before);
    // A request and a reply of the spawner service.
    wire::Request q;q.kind="soldier";q.pool=16;q.hasGroup=true;q.group=d.r.groups().at(r2);q.why="w";wire::Request q2;
    CHECK(wire::decode(wire::encode(q),q2)&&q2.kind=="soldier"&&q2.pool==16&&q2.group.members==q.group.members&&q2.why=="w");
    wire::Reply y;y.result=Result::Waiting;y.value=3;y.members={7,8};y.text="t";wire::Reply y2;
    CHECK(wire::decode(wire::encode(y),y2)&&y2.result==Result::Waiting&&y2.value==3&&y2.members==y.members&&y2.text=="t");
    CHECK(!wire::decode(wire::encode(y).substr(1),y2));
    // A parsed spawn line.
    Command c;c.verb=Verb::Spawn;c.placement=p;c.tag=9;wire::Out o;wire::put(o,c);wire::In i(o.bytes());Command c2;
    CHECK(wire::get(i,c2)&&i.done()&&c2.tag==9u&&!c2.key&&c2.placement.route==p.route&&c2.placement.routeMode=="pingpong");
}
// The same script on the resident's own registry and on one lent to a module that is reloaded every few steps.
void sameBehaviour(){
    Direct a;Lent b;std::string wa,wb;
    b.change(true);CHECK(b.f.lent());CHECK(b.module&&b.module->holds());
    bool diverged=false;int step=0;
    auto same=[&](const char* what){
        if(diverged)return;
        const bool ok=a.r.save()==b.local.save()&&a.g.calls==b.g.calls&&a.notes==b.notes&&a.g.actors==b.g.actors;
        if(!ok){diverged=true;std::fprintf(stderr,"spawnfront: the lent registry diverged at step %d (%s): calls %zu/%zu notes %zu/%zu\n",step,what,a.g.calls.size(),b.g.calls.size(),a.notes.size(),b.notes.size());++failures;}};
    auto place=[&](const Placement& p){const auto ka=a.r.place(p,wa);const auto kb=b.f.place(p,wb);if(ka!=kb||wa!=wb)std::fprintf(stderr,"place %s: %u/%u %s / %s\n",p.kind.c_str(),ka,kb,wa.c_str(),wb.c_str());CHECK(ka==kb&&wa==wb);same("place");return ka;};
    const auto titans=place(at("titan",2));
    const auto soldiers=place(at("soldier",3,{{"until.seconds","4"}},"tag:4"));
    place(at("mule",2,{{"steal","false"}},"tag:4"));
    const auto gazer=place(at("gazer",1,{{"respawn.times","1"},{"respawn.seconds","2"}}));
    place(at("soldier_ww2",2,{{"wave.count","2"},{"wave.every","3"}}));
    CHECK(!a.r.place(at("dragon",1),wa)&&!b.f.place(at("dragon",1),wb)&&wa==wb);   // refused alike
    {auto big=at("titan",1,{{"kind.dive","true"}});CHECK(a.r.place(big,wa)==b.f.place(big,wb)&&wa==wb);}   // an option of another kind
    Look look{true,0x1000,0x2000};look.porterKnown=true;look.porterAt={0,0,0};uint64_t now=10000;
    for(step=0;step<320;++step){
        if(step==80){std::vector<uint64_t> kill;for(auto m:a.r.groups().at(titans).members)kill.push_back(m);   // the titans beaten
            for(auto m:kill){a.g.actors.erase(m);b.g.actors.erase(m);}}
        if(step==85){for(auto m:a.r.groups().at(gazer).members){a.g.actors.erase(m);b.g.actors.erase(m);}}   // the gazer beaten: respawns
        if(step==130){CHECK(a.r.releaseOwner("tag:4")==b.f.releaseOwner("tag:4"));same("releaseOwner");}
        if(step==140){CHECK(a.r.hold("soldier_vn")==b.f.hold("soldier_vn"));a.r.holdPool=24;b.f.holdPool(24);
                     CHECK(a.r.preload("launcher",now)==b.f.preload("launcher",now));same("hold");}
        if(step==150){a.r.releaseHolds();b.f.releaseHolds();same("releaseHolds");}
        if(step==160){CHECK(a.r.release(soldiers,wa)==b.f.release(soldiers,wb)&&wa==wb);CHECK(a.r.release(99999,wa)==b.f.release(99999,wb)&&wa==wb);}
        if(step==165){a.g.throwPlace=b.g.throwPlace=true;place(at("titan",1));}
        if(step>=175&&step<178){look.gameOver=true;}else look.gameOver=false;
        if(step==180){look.porter=0x1100;}   // the next world
        if(step==210)place(at("mule_friendly",3));
        if(step==240){CHECK(a.r.releaseAll()==b.f.releaseAll());same("releaseAll");}
        std::string ea,eb;
        try{a.r.step(look,now);}catch(const std::exception& e){ea=e.what();}
        try{b.f.step(look,now);}catch(const std::exception& e){eb=e.what();}
        CHECK(ea==eb);
        if(step==166){CHECK(ea=="the spawner's memory is unreadable");a.g.throwPlace=b.g.throwPlace=false;}
        same("step");
        if(step%20==0){CHECK(a.r.census()==b.f.census());CHECK(mod::trapwants::of(a.r.groups())==b.f.wants());}
        if(step%7==3){b.change(true);CHECK(b.f.lent());same("reload");}
        if(step==190){b.change(false);CHECK(!b.f.lent());same("unload");}   // featunload: the resident runs it
        if(step==195){b.change(true);CHECK(b.f.lent());}                    // and lends it again
        now+=100;}
    CHECK(b.reloads>30);
    CHECK(mod::trapwants::of(a.r.groups())==b.f.wants());
    // The script reached what it is about (in both worlds alike, checked above).
    auto called=[&](const std::string& c){for(const auto& x:a.g.calls)if(x.rfind(c,0)==0)return true;return false;};
    auto noted=[&](const std::string& c){for(const auto& x:a.notes)if(x.find(c)!=std::string::npos)return true;return false;};
    CHECK(called("load soldier "));CHECK(called("unload "));CHECK(called("release "));CHECK(called("place "+std::to_string(titans)+" titan"));
    CHECK(noted("ready in"));CHECK(noted("a respawn"));CHECK(noted("lifetime"));CHECK(noted("despawned"));
    // The lab line goes to the module's parser while it holds the registry, with the same result.
    for(const char* line:{"spawn soldier 3 10 20 30 hold spread 4 tag 7 life=200 S","spawned S","despawn 12 S","despawn tag 3 S","despawn all S",
                          "spawn titan 2 1 2 S","spawn titan 2 1 2 kind.bogus=1 S","spawn dragon 1 0 0 0 S","spawnmode on S","spawn soldier 0 1 2 3 S"}){
        const auto x=parse(line,"S");const auto y=b.f.parse(line,"S");
        CHECK(x.has_value()==y.has_value());
        if(x&&y){wire::Out o1,o2;wire::put(o1,*x);wire::put(o2,*y);CHECK(o1.bytes()==o2.bytes());}}
    CHECK(b.front.size()<=b.reloads+2);   // no failure lines, one lend line at most per change
    for(const auto& l:b.front)CHECK(l.find("did not answer")==std::string::npos&&l.find("does not read")==std::string::npos);
}
// The boss options' policy: weather off while a group of it is not gone, mercy and quiet quads only for alive groups.
void wants(){
    std::map<uint32_t,Group> gs;
    auto add=[&](uint32_t k,const std::string& kind,State st,std::vector<std::pair<std::string,std::string>> o){Group g;g.key=k;g.p=at(kind,1,o);g.state=st;gs[k]=g;};
    add(1,"titan",State::Queued,{{"weather","off"}});add(2,"quad",State::Alive,{{"kind.reinforce","false"},{"mercy","true"}});
    add(3,"quad",State::Placing,{{"kind.reinforce","false"},{"mercy","true"}});add(4,"whale",State::Gone,{{"weather","off"}});add(5,"titan",State::Alive,{});
    auto w=mod::trapwants::of(gs);
    CHECK(w.weatherOff);CHECK(w.mercy==std::vector<uint32_t>{2});CHECK(w.quiet==std::vector<uint32_t>{2});
    gs.erase(1);CHECK(!mod::trapwants::of(gs).weatherOff);
    mod::trapwants::Wants back;CHECK(mod::trapwants::decode(mod::trapwants::encode(w),back)&&back==w);
}
// Hand-over edges: a module that cannot read the state, no module after an unload, a module gone without parking.
void edges(){
    {Lent b;std::string why;b.local.place(at("titan",1),why);
     Held h;CHECK(!h.take("garbage",b.host(),why));CHECK(!h.holds());
     // featunload with nothing lent: the resident keeps it, nothing said
     b.change(false);CHECK(!b.f.lent());CHECK(b.local.groups().size()==1);
     b.change(true);CHECK(b.f.lent());CHECK(b.module->registry().groups().size()==1);
     // the module vanishes without parking (it never should): the resident runs on its own copy and says so
     b.module.reset();b.f.beforeChange([](const std::string&){return true;});
     const auto line=b.f.afterChange(std::nullopt,false,nullptr);
     CHECK(!b.f.lent());CHECK(line.find("runs on its own copy")!=std::string::npos);CHECK(b.local.groups().size()==1);
     // a module that does not answer: refused with why, the resident's copy untouched
     b.change(true);b.module.reset();const auto s=b.local.save();
     CHECK(!b.f.place(at("titan",1),why));CHECK(why.find("did not answer")!=std::string::npos);CHECK(b.local.save()==s);
     b.f.step(Look{true,1,2},1);CHECK(b.front.size()>=1);}
    // The spawner service: unknown family or op, a request that does not read.
    {Registry r;Game g;std::vector<std::string> n;setUp(r,g,n);std::string out;
     CHECK(mod::spawnfront::serveSpawner(r,7,MODFEAT_SPAWN_PLACE,"",out)==0);
     CHECK(mod::spawnfront::serveSpawner(r,0,99,wire::encode(wire::Request{}),out)==0);
     CHECK(mod::spawnfront::serveSpawner(r,0,MODFEAT_SPAWN_PLACE,wire::encode(wire::Request{}),out)==0);   // place without a group
     CHECK(mod::spawnfront::serveSpawner(r,0,MODFEAT_SPAWN_PLACE,"x",out)==0);
     CHECK(mod::spawnfront::spawnerHas(r,0)&MODFEAT_HAS_COMING);CHECK(!(mod::spawnfront::spawnerHas(r,1)&MODFEAT_HAS_COMING));
     CHECK(mod::spawnfront::spawnerHas(r,1)&MODFEAT_POOLED);CHECK(mod::spawnfront::spawnerHas(r,4)==0);}
}
}
int main(){
    wireRoundTrip();sameBehaviour();wants();edges();
    if(failures){std::fprintf(stderr,"spawnfront: %d failure(s)\n",failures);return 1;}
    std::puts("spawnfront: the wire form round-trips exactly; a registry lent to a module and reloaded 30+ times behaves step for step like the resident's own");
    return 0;
}
