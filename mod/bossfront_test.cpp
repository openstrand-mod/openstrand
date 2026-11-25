// The catcher bosses' Director across a hot reload (bossfront.h, bossplace.h), game-free and in one process: the
// Director's state survives its wire form exactly; a Director lent to a "module" reloaded every few steps behaves step for
// step like the resident's own (the same bosses, loads, Exec calls and log); and a module holding both the spawn registry
// and the Director, its registry's boss groups placed on its own Director, behaves like the resident's pair. Each
// protection has a MUTANT_BOSSFRONT_* / MUTANT_BOSSPLACE_* macro this test must fail on.
#include "bossfront.h"
#include "bossplace.h"
#include "spawnfront.h"
#include "modfeat_abi.h"
#include <cstdio>
#include <memory>
#include <set>
using namespace mod::bossapi;
namespace sr=mod::spawnreg;
namespace {
int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"bossfront oracle line %d: %s\n",__LINE__,#x);++failures;}}while(0)
// The game as the Director sees it through the executor (bossapi_test.cpp's fake, the same in both worlds).
struct Game {
    std::array<uint32_t,Kinds> pool{};std::array<bool,Kinds> loading{},ready{};std::set<uint32_t> fights,entities;std::map<uint32_t,Kind> kinds;
    std::vector<std::string> calls;std::string logged;std::map<uint32_t,int> held;bool throwSpawn=false;
    Exec exec(){Exec x;
        x.load=[this](Kind k,uint32_t n,std::string&){calls.push_back(std::string("load ")+name(k)+" "+std::to_string(n));pool[size_t(k)]=n;loading[size_t(k)]=true;return Result::Ok;};
        x.loaded=[this](Kind k,std::string& why){if(!loading[size_t(k)])return Result::Refused;if(!ready[size_t(k)]){ready[size_t(k)]=true;why="streaming";return Result::Waiting;}return Result::Ok;};
        x.unload=[this](Kind k,std::string&){calls.push_back(std::string("unload ")+name(k));pool[size_t(k)]=0;loading[size_t(k)]=ready[size_t(k)]=false;return Result::Ok;};
        x.spawn=[this](uint32_t key,Kind k,const Vec3& at,Behaviour b,std::string& why){
            calls.push_back(std::string("spawn ")+name(k)+" "+name(b)+" "+std::to_string(int(at[0])));
            if(throwSpawn)throw std::runtime_error("the fight table is unreadable");
            if(!ready[size_t(k)]){why="not loaded";return Result::Refused;}
            fights.insert(key);kinds[key]=k;entities.insert(key);return Result::Ok;};
        x.entity=[this](uint32_t key)->uint64_t{return entities.count(key)?0x1000+key:0;};
        x.fighting=[this](uint32_t key){return fights.count(key)>0;};
        x.end=[this](uint32_t key,std::string&){calls.push_back("end "+std::to_string(key));fights.erase(key);entities.erase(key);return Result::Ok;};
        x.whaleFix=[this](uint32_t key){calls.push_back("fix "+std::to_string(key));return std::string("fixed");};
        x.anchor=[this](uint32_t key,const Vec3&,bool on,std::string&){calls.push_back(on?"anchor on":"anchor off");held[key]=on?1:0;return Result::Ok;};
        x.anchored=[this](uint32_t key){auto it=held.find(key);return it==held.end()?0:it->second;};
        x.log=[this](const std::string& r){logged+=r;};
        return x;}
};
Placement at(Kind k,uint32_t n,Behaviour b=Behaviour::Roam){Placement p;p.kind=k;p.count=n;p.behaviour=b;p.at={100,200,30};return p;}
// The resident with a module beside it, for the Director alone.
struct Lent {
    Director local;Game g;std::vector<std::string> front;mod::bossfront::Front f{local};std::unique_ptr<mod::bossfront::Held> module;std::optional<std::string> parked;
    unsigned reloads=0;
    Lent(){local.lingerMs=0;f.note=[this](const std::string& l){front.push_back(l);};}
    mod::bossfront::Held::Host host(){mod::bossfront::Held::Host h;
        h.exec=[this](uint32_t op,const std::string& in,std::string& out){try{return mod::bossfront::serveExec(f.exec(),op,in,out);}catch(const std::exception& e){out=e.what();return -1;}};
        h.log=[this](const std::string& l){g.logged+=l;};return h;}
    mod::bossfront::Call call(){return [this](const std::string& s,const std::string& in,std::string& out){return module?module->serve(s,in,out):0;};}
    void change(bool load){
        f.beforeChange([this](const std::string& s){parked=s;return true;});
        if(module&&module->holds())parked=module->give();module.reset();
        if(load){module=std::make_unique<mod::bossfront::Held>();std::string why;if(parked&&module->take(*parked,host(),why))parked.reset();}
        auto left=parked;parked.reset();
        const auto line=f.afterChange(left,load,call());if(!line.empty())front.push_back(line);++reloads;}
};
void roundTrip(){
    Director d;Game g;d.lingerMs=0;std::string why;auto x=g.exec();Look look{true,0x1000,0x2000};
    auto p=at(Kind::Titan,2,Behaviour::Hold);p.route={{1,2,3},{4,5,6},{7,8,9}};p.routeMode=1;p.opts.life=250;p.radius=33;d.place(p,why);
    auto w=at(Kind::Whale,1);w.opts.dive=1;w.opts.weather=1;d.place(w,why);d.place(at(Kind::Quad,2,Behaviour::Hold),why);
    for(uint64_t t=10000;t<20000;t+=100)d.step(look,x,t);
    d.hold(Kind::Octopus);d.preload(Kind::Ghost,15000);d.poolHeadroom=12;
    const auto s=d.save();Director back;CHECK(back.restore(s,why));CHECK(back.save()==s);CHECK(back.census()==d.census());
    CHECK(back.bosses().size()==d.bosses().size());
    for(const auto& [k,b]:d.bosses()){const auto& c=back.bosses().at(k);CHECK(c.route==b.route&&c.opts.life==b.opts.life&&c.state==b.state&&c.entity==b.entity&&c.radius==b.radius);}
    const auto before=back.save();
    CHECK(!back.restore(s.substr(0,s.size()-2),why));CHECK(!back.restore(s+"z",why));CHECK(!back.restore("DIR2",why));CHECK(back.save()==before);
    mod::bossfront::Request q;q.kind=1;q.key=0xf00003;q.at={1,2,3};q.on=1;q.why="w";mod::bossfront::Request q2;
    CHECK(mod::bossfront::decode(mod::bossfront::encode(q),q2)&&q2.key==q.key&&q2.at==q.at&&q2.on==1&&q2.why=="w");
    q.kind=9;CHECK(!mod::bossfront::decode(mod::bossfront::encode(q),q2));
}
void sameDirector(){
    Director a;Game ga;a.lingerMs=0;Lent b;std::string wa,wb;
    b.change(true);CHECK(b.f.lent());
    bool diverged=false;int step=0;
    auto same=[&](const char* what){if(diverged)return;
        if(a.save()!=b.local.save()||ga.calls!=b.g.calls||ga.logged!=b.g.logged){diverged=true;++failures;
            std::fprintf(stderr,"bossfront: the lent Director diverged at step %d (%s): calls %zu/%zu\n",step,what,ga.calls.size(),b.g.calls.size());}};
    auto place=[&](const Placement& p){const auto ka=a.place(p,wa);const auto kb=b.f.place(p,wb);CHECK(ka==kb&&wa==wb);same("place");return ka;};
    const auto titans=place(at(Kind::Titan,2,Behaviour::Hold));place(at(Kind::Whale,2));const auto quads=place(at(Kind::Quad,2,Behaviour::Hold));
    CHECK(place(at(Kind::Octopus,1,Behaviour::Toward)).empty());   // refused alike
    Look look{true,0x1000,0x2000};uint64_t now=10000;
    for(step=0;step<260;++step){
        if(step==90){CHECK(a.release(titans[0],wa)==b.f.release(titans[0],wb)&&wa==wb);same("release");}
        if(step==100){ga.fights.erase(quads[1]);b.g.fights.erase(quads[1]);}   // a quad's fight ended in the game
        if(step==110){a.hold(Kind::Octopus);b.f.hold(Kind::Octopus);a.poolHeadroom=10;b.f.poolHeadroom(10);a.preload(Kind::Ghost,now);b.f.preload(Kind::Ghost,now);same("hold");}
        if(step==130){a.releaseHolds();b.f.releaseHolds();}
        if(step==140){ga.throwSpawn=b.g.throwSpawn=true;place(at(Kind::Titan,1));}
        if(step==160){look.gameOver=true;}else if(step==163){look.gameOver=false;look.porter=0x1100;}
        if(step==190)place(at(Kind::Octopus,1,Behaviour::Hold));
        if(step==230){CHECK(a.releaseAll()==b.f.releaseAll());same("releaseAll");}
        std::string ea,eb;auto xa=ga.exec(),xb=b.g.exec();
        try{a.step(look,xa,now);}catch(const std::exception& e){ea=e.what();}
        try{b.f.step(look,xb,now);}catch(const std::exception& e){eb=e.what();}
        CHECK(ea==eb);
        if(!ea.empty()){ga.throwSpawn=b.g.throwSpawn=false;}
        same("step");
        if(step%25==0)CHECK(a.census()==b.f.census());
        if(step%6==2){b.change(true);CHECK(b.f.lent());same("reload");}
        if(step==170){b.change(false);CHECK(!b.f.lent());}
        if(step==175){b.change(true);CHECK(b.f.lent());}
        now+=100;}
    CHECK(b.reloads>40);
    auto called=[&](const std::string& c){for(const auto& x:ga.calls)if(x.rfind(c,0)==0)return true;return false;};
    CHECK(called("load titan"));CHECK(called("spawn whale"));CHECK(called("fix "));CHECK(called("anchor on"));CHECK(called("end "));CHECK(called("unload "));
    CHECK(ga.logged.find("the fight table is unreadable")==std::string::npos);   // thrown, not logged: the caller logs it
    for(const auto& l:b.front)CHECK(l.find("did not answer")==std::string::npos);
}
// The registry and the Director together: the resident's pair (its registry's boss family on its Director) and a module
// holding both (its registry's boss groups on its own Director), reloaded every few steps.
struct PairLent {
    sr::Registry reg;Director dir;Game g;std::vector<std::string> notes,front;
    mod::spawnfront::Front rf{reg};mod::bossfront::Front bf{dir};
    std::unique_ptr<mod::spawnfront::Held> mreg;std::unique_ptr<mod::bossfront::Held> mdir;std::optional<std::string> pr,pd;unsigned reloads=0;
    PairLent(){reg.lingerMs=0;dir.lingerMs=0;reg.note=[this](const std::string& l){notes.push_back(l);};
        mod::bossplace::Director d;   // the resident's boss backend: its Director through the front door
        d.place=[this](const Placement& p,std::string& why){return bf.place(p,why);};
        d.present=[this](uint32_t k){return dir.present(k);};d.coming=[this](uint32_t k){return dir.coming(k);};
        d.release=[this](uint32_t k,std::string& why){return bf.release(k,why);};d.refusedWhy=[this](uint32_t k){return dir.refusedWhy(k);};
        reg.backend(sr::Family::Boss,mod::bossplace::backend(d));
        rf.note=bf.note=[this](const std::string& l){front.push_back(l);};
        rf.companion=[this](const std::string& s){bf.restored(s);};}
    void change(){
        rf.beforeChange([this](const std::string& s){pr=s;return true;});bf.beforeChange([this](const std::string& s){pd=s;return true;});
        if(mreg&&mreg->holds())pr=mreg->give();if(mdir&&mdir->holds())pd=mdir->give();mreg.reset();mdir.reset();
        mdir=std::make_unique<mod::bossfront::Held>();mreg=std::make_unique<mod::spawnfront::Held>();std::string why;
        mod::bossfront::Held::Host hd;hd.exec=[this](uint32_t op,const std::string& in,std::string& out){return mod::bossfront::serveExec(bf.exec(),op,in,out);};
        hd.log=[this](const std::string& l){g.logged+=l;};
        if(pd&&mdir->take(*pd,hd,why))pd.reset();
        mod::spawnfront::Held::Host hr;
        hr.has=[this](uint32_t f){return mod::spawnfront::spawnerHas(reg,f);};
        hr.spawner=[this](uint32_t f,uint32_t op,const std::string& in,std::string& out){return mod::spawnfront::serveSpawner(reg,f,op,in,out);};
        hr.note=[this](const std::string& l){notes.push_back(l);};
        auto* md=mdir.get();
        hr.local=[md](uint32_t f)->std::optional<sr::Backend>{   // the module's own Director for the boss family
            if(f!=uint32_t(sr::Family::Boss)||!md->holds())return std::nullopt;
            auto& D=md->director();mod::bossplace::Director d;
            d.place=[&D](const Placement& p,std::string& why){return D.place(p,why);};d.present=[&D](uint32_t k){return D.present(k);};
            d.coming=[&D](uint32_t k){return D.coming(k);};d.release=[&D](uint32_t k,std::string& why){return D.release(k,why);};
            d.refusedWhy=[&D](uint32_t k){return D.refusedWhy(k);};return mod::bossplace::backend(d);};
        hr.companion=[md]{return md->holds()?md->give():std::string();};
        if(pr&&mreg->take(*pr,hr,why))pr.reset();
        std::optional<std::string> lr=pr,ld=pd;pr.reset();pd.reset();
        bf.afterChange(ld,true,[this](const std::string& s,const std::string& in,std::string& out){return mdir?mdir->serve(s,in,out):0;});
        rf.afterChange(lr,true,[this](const std::string& s,const std::string& in,std::string& out){return mreg?mreg->serve(s,in,out):0;});
        ++reloads;}
};
void samePair(){
    sr::Registry ra;Director da;Game ga;std::vector<std::string> na;ra.lingerMs=0;da.lingerMs=0;ra.note=[&na](const std::string& l){na.push_back(l);};
    {mod::bossplace::Director d;d.place=[&da](const Placement& p,std::string& why){return da.place(p,why);};
     d.present=[&da](uint32_t k){return da.present(k);};d.coming=[&da](uint32_t k){return da.coming(k);};
     d.release=[&da](uint32_t k,std::string& why){return da.release(k,why);};d.refusedWhy=[&da](uint32_t k){return da.refusedWhy(k);};
     ra.backend(sr::Family::Boss,mod::bossplace::backend(d));}
    PairLent b;b.change();CHECK(b.rf.lent()&&b.bf.lent());
    auto group=[](const std::string& kind,uint32_t n,std::vector<std::pair<std::string,std::string>> o,sr::Behaviour be=sr::Behaviour::Roam){
        sr::Placement p;p.kind=kind;p.count=n;p.at={50,60,70};p.behaviour=be;for(auto& [k,v]:o)mod::trapopts::put(p.options,k,v);return p;};
    std::string wa,wb;bool diverged=false;int step=0;
    auto same=[&](const char* what){if(diverged)return;
        if(ra.save()!=b.reg.save()||da.save()!=b.dir.save()||ga.calls!=b.g.calls||na!=b.notes||ga.logged!=b.g.logged){diverged=true;++failures;
            std::fprintf(stderr,"bossfront: the lent pair diverged at step %d (%s): calls %zu/%zu, notes %zu/%zu\n",step,what,ga.calls.size(),b.g.calls.size(),na.size(),b.notes.size());}};
    auto place=[&](const sr::Placement& p){const auto ka=ra.place(p,wa);const auto kb=b.rf.place(p,wb);CHECK(ka==kb&&wa==wb);same("place");return ka;};
    CHECK(place(group("titan",2,{{"life","300"}},sr::Behaviour::Hold)));
    const auto whales=place(group("whale",1,{{"kind.dive","false"},{"weather","off"}}));
    place(group("quad",2,{{"kind.reinforce","false"}},sr::Behaviour::Hold));
    Look look{true,0x1000,0x2000};sr::Look sl{true,0x1000,0x2000};uint64_t now=10000;
    for(step=0;step<200;++step){
        if(step==120){CHECK(ra.release(whales,wa)==b.rf.release(whales,wb));same("release");}
        if(step==150)place(group("octopus",1,{{"aware","calm"}},sr::Behaviour::Hold));
        auto xa=ga.exec(),xb=b.g.exec();
        ra.step(sl,now);b.rf.step(sl,now);same("registry step");
        da.step(look,xa,now);b.bf.step(look,xb,now);same("Director step");
        if(step%5==1){b.change();CHECK(b.rf.lent()&&b.bf.lent());same("reload");}
        now+=100;}
    CHECK(b.reloads>30);
    bool dived=false;for(const auto& [k,x]:da.bosses())dived=dived||x.opts.dive==0;CHECK(dived);   // the whale's trap option reached the Director
    size_t fighting=0;for(const auto& [k,x]:da.bosses())fighting+=x.state==State::Fighting;CHECK(fighting>=4);
}
}
int main(){
    roundTrip();sameDirector();samePair();
    if(failures){std::fprintf(stderr,"bossfront: %d failure(s)\n",failures);return 1;}
    std::puts("bossfront: the Director's wire form round-trips; a Director lent and reloaded 40+ times, and a module holding the registry and the Director together, behave step for step like the resident's");
    return 0;
}
