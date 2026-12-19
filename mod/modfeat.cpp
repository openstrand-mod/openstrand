// The reloadable feature module (lab builds; docs/design/hot-reload.md): the lab-command layer the resident mod loads
// with `reload` and replaces in a running game without a restart. Its verbs all start with `feat` (puppet.cargo):
//   feat ver                         its build and generation, and Greeting (edit it to see a reload take effect)
//   feat after SECONDS VERB ARGS..   posts the lab command VERB ARGS (puppet.cargo) once, SECONDS from now
//   feat every SECONDS COUNT VERB..  posts it COUNT times, one every SECONDS (the first one now)
//   feat timers | feat cancel ID|all the timers waiting; drop one or all
//   feat peek RVA N                  N (1..64) bytes of the game image at RVA (hex), as hex
//   feat patch RVA EXPECT NEW        the bytes NEW (hex) at RVA through the resident's patch table, only where the game
//                                    has EXPECT; put back by the resident when this module goes. feat unpatch ID
//   areachange state|go AREA [noaccept]|accept|stop   the area manager and the game's own area change (areachange.h)
//   devact state|faint|gameover|boots|goto|place|stop   the game's own faint, Game Over and boots' life, a ground goto and a
//                                    place by structure (devact.h)
//   actorcensus [kinds=N] [radius=M] [tag=T] [nolines]   bots, carts, cargo and enemies keyed without actor ids (actorcensus.h)
// Timers survive a reload: they are parked with the resident (kind "timer", schema 1) and claimed by the next module.
//
// The spawn registry (spawnfront.h, docs/design/hot-reload.md step 5): while this module is loaded it holds the
// registry the resident lends it (kind "spawnreg"): every place, release, step, preload and census of the resident's
// spawn glue runs here, on the resident's spawners (modfeat_services spawner), and the trap options of a spawn line are
// parsed here (spawnreg::parse, trapopts.h). Its state is parked again when this module goes; the groups and the actors
// they own stay as they are.
//
// The catcher bosses' Director (bossfront.h, step 6) is lent the same way (kind "bossapi"): its queueing, pacing,
// whale order, holds and releases run here on the resident's Exec (modfeat_services boss); the registry's boss groups
// are placed on this module's Director (bossplace.h, the trap options' translation), never through the resident.
//
// Read-only diagnostics (step 2) taken from the resident while a module is loaded:
//   unitcensus [json] [noloc] [lines=N] [muletype=N] [catcher=N] [WORD]   (unitcensus.h, through host->read)
// Rules for code here: modfeat_abi.h (no threads, no game callbacks except through host->patch, nothing parked that
// points into this module).
#include "modfeat_abi.h"
#include "actorcensus.h"
#include "areachange.h"
#include "builds.h"
#include "devact.h"
#include "bossfront.h"
#include "bossplace.h"
#include "spawnfront.h"
#include "unitcensus.h"
#include <cstdio>
#include <cstring>
#include <exception>
#include <sstream>
#include <string>
#include <vector>
#ifndef MODFEAT_BUILD
#define MODFEAT_BUILD "dev"
#endif
namespace {
// The live reload check edits this line, rebuilds and reloads: `feat ver` must then show the new text.
constexpr const char* Greeting="feature module ready";
constexpr uint32_t TimerSchema=1,StateSchema=1;
constexpr size_t MaxTimers=64,MaxCommand=200;
constexpr unsigned PostsPerTick=2;
struct Timer {uint64_t id=0,due=0,interval=0;uint64_t left=0;std::string command;};
const modfeat_host* host=nullptr;
std::vector<Timer> timers;
uint64_t nextId=1;
mod::spawnfront::Held held;   // the spawn registry, while the resident lends it
mod::bossfront::Held boss;    // the catcher bosses' Director, while the resident lends it
std::string callReply;        // modfeat_call's answer, valid until the next call
mod::areachange::Driver areaDriver;   // the running `areachange go`: dropped with the module (the game's own change goes on)
std::vector<mod::discovery::Section> areaSections;
mod::devact::Driver devDriver;        // the running `devact goto|place`: dropped with the module (Sam stays where he is)
void say(const std::string& s){if(host)host->log(host->ctx,("FEAT "+s).c_str());}
// The build the resident runs in (modfeat_host::build, image.h): the game's real load address and, on a build other than
// the pinned one, its map. Every address in this module is a Steam (pinned build) RVA, as in every source of the mod;
// it becomes an address only through `imageBase.at(rva)`, and a place the build does not have (image::unmapped) is refused,
// never read, called or patched. A build name this module does not know leaves `buildKnown` false: nothing that needs an address runs.
mod::ImageBase imageBase;
std::string buildName;
bool buildKnown=false;
bool takeBuild(const modfeat_host* h){
    imageBase=mod::ImageBase();buildName=h->build?h->build:"";buildKnown=false;
    if(buildName=="steam"){imageBase=mod::ImageBase(h->image_base,nullptr);return buildKnown=true;}
    for(const mod::image::Map* m:mod::image::Mapped)
        if(m->name&&buildName==m->name){imageBase=mod::ImageBase(h->image_base,m);return buildKnown=true;}
    return false;
}
// `VERB refused: ...` for a verb that needs addresses, when the build is not one this module has a map for.
int refuseBuild(const char* verb){
    host->log(host->ctx,(std::string(verb)+" refused: this module has no map for the build '"+buildName+"'").c_str());return -1;}
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"%llx",static_cast<unsigned long long>(v));return b;}
// The address of the Steam RVA range [rva, rva+n) of a developer's `feat peek|patch` (and of nothing else): the RVA is a
// Steam RVA, as in the sources and the research record, mapped to this build's place. False, with why: no place on this
// build, or the range runs over a gap of the map (its last byte is not where the first byte's run puts it).
bool placeOf(uint64_t rva,uint64_t n,uint64_t& at,std::string& why){
#ifndef MUTANT_MODFEAT_RAW_RVA
    const uint64_t first=imageBase.at(rva);
#ifndef MUTANT_MODFEAT_UNMAPPED_OK
    if(mod::image::unmapped(first)){why="RVA "+hex(rva)+" has no place on the "+buildName+" build";return false;}
#endif
    if(n>1){
        const uint64_t last=imageBase.at(rva+n-1);
        if(mod::image::unmapped(last)||last-first!=n-1){why="RVA "+hex(rva)+" +"+std::to_string(n)+" runs over a gap of the "+buildName+" build's map";return false;}
    }
    at=first;return true;
#else
    (void)why;at=imageBase.address()+rva;(void)n;return true;   // mutant: the typed number as a raw offset
#endif
}
uint64_t now(){return host->now_ms(host->ctx);}
bool hexBytes(const std::string& t,std::vector<uint8_t>& out){
    if(t.empty()||t.size()%2||t.size()>128||t.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)return false;
    out.clear();
    for(size_t i=0;i<t.size();i+=2)out.push_back(uint8_t(std::stoul(t.substr(i,2),nullptr,16)));
    return true;
}
std::string hexOf(const uint8_t* b,size_t n){std::string s;char x[3];for(size_t i=0;i<n;++i){std::snprintf(x,sizeof x,"%02x",b[i]);s+=x;}return s;}
bool number(const std::string& t,uint64_t& v,int base=10){
    if(t.empty()||t.size()>16){return false;}
    char* end=nullptr;v=std::strtoull(t.c_str(),&end,base);return end&&*end==0;}
std::string rest(std::istringstream& in){std::string w,out;while(in>>w){if(!out.empty())out+=' ';out+=w;}return out;}
bool printable(const std::string& s){for(char c:s)if(c<0x20||c>0x7e)return false;return true;}
int schedule(uint64_t secs,uint64_t count,const std::string& command){
    if(command.empty()||command.size()>MaxCommand||!printable(command)){say("timer refused: no command, or longer than 200");return -1;}
    if(!count||count>1000||secs>86400){say("timer refused: COUNT 1..1000, SECONDS 0..86400");return -1;}
    if(timers.size()>=MaxTimers){say("timer refused: 64 timers wait already");return -1;}
    Timer t;t.id=nextId++;t.interval=secs*1000;t.due=now()+(count>1?0:t.interval);t.left=count;t.command=command;
    timers.push_back(t);
    say("timer "+std::to_string(t.id)+" set: `"+command+"` x"+std::to_string(count)+" every "+std::to_string(secs)+" s");
    return 1;
}
// unitcensus (unitcensus.h) on the module's own reader of game memory: the same lines the resident's verb writes.
int unitCensus(const std::string& line){
    static const std::string stamp="0-0000000000000000";
    const auto c=mod::unitcensus::parse(line+" "+stamp,stamp);
    if(!c)return 0;
    modfeat_world w{};w.size=sizeof w;
    const bool known=host->services&&host->services->world&&host->services->world(host->ctx,&w)==1;
    const mod::unitcensus::Gate g{known&&w.lab,known&&w.thread,known&&w.settled};
    if(auto why=mod::unitcensus::refusal(g);!why.empty()){host->log(host->ctx,("UNITCENSUS refused: "+why+"\n").c_str());return 1;}
    if(!buildKnown)return refuseBuild("UNITCENSUS");
    mod::discovery::Sampler sampler([](uint64_t a,void* o,size_t n){return host->read(host->ctx,a,o,n)==1;},imageBase);
    try{
        const auto census=mod::unitcensus::read(sampler,c->locations);
        if(c->json){host->log(host->ctx,mod::unitcensus::json(census,*c).c_str());return 1;}
        for(const auto& l:mod::unitcensus::text(census,*c))host->log(host->ctx,l.c_str());
    }catch(const std::exception& e){host->log(host->ctx,(std::string("UNITCENSUS failed: ")+e.what()+"\n").c_str());}
    return 1;
}
// areachange (areachange.h): the reads go through the host's guarded reader, the calls into the game are the module's own
// on the game thread (each is pinned by its bytes first; a different build refuses before any call).
mod::discovery::Sampler areaSampler(){
    mod::discovery::Sampler s([](uint64_t a,void* o,size_t n){return host->read(host->ctx,a,o,n)==1;},imageBase);
    if(areaSections.empty())areaSections=mod::areachange::imageSections(s);
    s.sections=areaSections;
    return s;
}
// The game function at a Steam RVA of this build, or null when the build has no place for it (never called then).
#ifdef _WIN32
template<class F> F* gameFn(uint64_t rva){const uint64_t a=imageBase.at(rva);return mod::image::unmapped(a)?nullptr:reinterpret_cast<F*>(a);}
#endif
mod::areachange::Api areaApi(){
    mod::areachange::Api a;
#ifdef _WIN32
    // RequestAreaChange has no function of its own on the Xbox build: areachange's own request (nativeRequest) takes its steps there.
    a.request=[](uint64_t session,int area){const auto s=areaSampler();return mod::areachange::nativeRequest(s)(session,area);};
    a.busy=[](uint64_t session){auto f=gameFn<uint8_t(uint64_t)>(mod::areachange::BusyPredicate);return f?(f(session)?1:0):-1;};
    a.loadBusy=[](uint64_t ls){auto f=gameFn<uint8_t(uint64_t)>(mod::areachange::LoadBusy);return f?(f(ls)?1:0):-1;};
    a.accept=[]{auto f=gameFn<void(void*)>(mod::areachange::PressAccept);if(!f)return false;f(nullptr);return true;};
#endif
    return a;
}
bool areaWorldSettled(){
    modfeat_world w{};w.size=sizeof w;
    return host->services&&host->services->world&&host->services->world(host->ctx,&w)==1&&w.lab&&w.thread&&w.settled;
}
void areaLog(const std::string& l){host->log(host->ctx,l.c_str());}
int areaChange(const std::string& line){
    const auto c=mod::areachange::parse(line);
    if(!c){areaLog("AREACHANGE usage: areachange state | go AREA(0.."+std::to_string(mod::areachange::MaxArea)+") [noaccept] | accept | stop");return -1;}
    if(!buildKnown)return refuseBuild("AREACHANGE");
    const auto sampler=areaSampler();
    return areaDriver.command(*c,sampler,areaApi(),areaWorldSettled(),now(),areaLog);
}
// devact (devact.h): the same guarded reads and pinned calls; the gate is the resident's world service, the placements are lines
// posted to the resident's puppet.ride command file.
mod::devact::World devWorld(){
    mod::devact::World d;modfeat_world w{};w.size=sizeof w;
    if(host->services&&host->services->world&&host->services->world(host->ctx,&w)==1){
        d.lab=w.lab;d.thread=w.thread;d.settled=w.settled;d.porterKnown=w.porter_known&&w.porter;d.porter=w.porter;
        for(int i=0;i<3;++i)d.at[i]=w.porter_at[i];
    }
    return d;
}
mod::devact::Api devApi(){
    mod::devact::Api a;
#ifdef _WIN32
    using mod::devact::Xf;
    a.faintSpot=[](uint64_t system,Xf* out){
        auto f=gameFn<uint64_t(uint64_t,Xf*,uint8_t)>(mod::devact::FaintSpot);if(!f)return -1;
        return int(f(system,out,1)&0xff)?1:0;};
    a.faintReq=[](uint64_t flow,const Xf& at,const Xf& wake){
        auto f=gameFn<void(uint64_t,Xf*,Xf*)>(mod::devact::FaintReq);if(!f)return false;
        Xf x=at,y=wake;f(flow,&x,&y);return true;};
    a.gameOver=[](int reason){
        auto f=gameFn<void(uint8_t,uint8_t,uint64_t,uint8_t,uint8_t)>(mod::devact::GameOverCmd);if(!f)return false;
        f(1,uint8_t(reason),0,1,0);return true;};
    a.shoes=[](uint64_t status,float rate){
        auto f=gameFn<void(uint64_t,float,bool)>(mod::devact::ShoesByRate);if(!f)return false;
        f(status,rate,false);return true;};
#endif
    a.post=[](const std::string& file,const std::string& line){return host->post(host->ctx,file.c_str(),line.c_str())==1;};
    return a;
}
mod::discovery::Sampler devSampler(){return areaSampler();}
void devLog(const std::string& l){host->log(host->ctx,l.c_str());}
int devAct(const std::string& line){
    const auto c=mod::devact::parse(line);
    if(!c){devLog("DEVACT usage: devact state | faint [X Y [Z]] | gameover [REASON 1..255] | boots PERCENT(0..100)|log | goto X Y [Z] | place ID | stop");return -1;}
    if(!buildKnown)return refuseBuild("DEVACT");
    const auto sampler=devSampler();
    return devDriver.command(*c,sampler,devWorld(),devApi(),now(),devLog);
}
int actorCensus(const std::string& line){
    const auto c=mod::actorcensus::parse(line);
    if(!c){devLog("ACTORCENSUS usage: actorcensus [kinds=N(1..15)] [radius=M] [tag=T] [nolines]");return -1;}
    if(!buildKnown)return refuseBuild("ACTORCENSUS");
    modfeat_world w{};w.size=sizeof w;mod::actorcensus::World world;
    if(host->services&&host->services->world&&host->services->world(host->ctx,&w)==1){
        world.lab=w.lab;world.thread=w.thread;world.settled=w.settled;world.porterKnown=w.porter_known;for(int i=0;i<3;++i)world.at[i]=w.porter_at[i];}
    if(auto why=mod::actorcensus::refusal(world);!why.empty()){devLog("ACTORCENSUS refused: "+why);return -1;}
    const auto sampler=devSampler();
    try{for(const auto& l:mod::actorcensus::text(mod::actorcensus::read(sampler,c->kinds,world),*c))devLog(l);}
    catch(const std::exception& e){devLog(std::string("ACTORCENSUS failed: ")+e.what());return -1;}
    return 1;
}
int run(const std::string& line){
    std::istringstream in(line);std::string verb,sub;in>>verb;
    if(verb=="unitcensus")return unitCensus(line);
    if(verb=="areachange")return areaChange(line);
    if(verb=="devact")return devAct(line);
    if(verb=="actorcensus")return actorCensus(line);
    if(verb!="feat")return 0;
    in>>sub;
    if(sub=="ver"){
        say(std::string("ver build ")+MODFEAT_BUILD+" generation "+std::to_string(host->generation)+": "+Greeting);return 1;}
    if(sub=="after"||sub=="every"){
        std::string s,c;uint64_t secs=0,count=1;in>>s;
        if(!number(s,secs)){say("usage: feat after SECONDS VERB ARGS.. | feat every SECONDS COUNT VERB ARGS..");return -1;}
        if(sub=="every"){in>>c;if(!number(c,count)){say("usage: feat every SECONDS COUNT VERB ARGS..");return -1;}}
        return schedule(secs,count,rest(in));
    }
    if(sub=="timers"){
        say("timers "+std::to_string(timers.size()));
        const uint64_t t=now();
        for(const auto& x:timers)say("timer "+std::to_string(x.id)+" in "+std::to_string(x.due>t?(x.due-t)/1000:0)+" s, "+
                                     std::to_string(x.left)+" left: `"+x.command+"`");
        return 1;
    }
    if(sub=="cancel"){
        std::string w;in>>w;uint64_t id=0;
        if(w=="all"){say("cancelled "+std::to_string(timers.size())+" timer(s)");timers.clear();return 1;}
        if(!number(w,id)){say("usage: feat cancel ID|all");return -1;}
        for(auto it=timers.begin();it!=timers.end();++it)if(it->id==id){timers.erase(it);say("cancelled timer "+w);return 1;}
        say("no timer "+w);return -1;
    }
    if(sub=="peek"){
        std::string r,n;uint64_t rva=0,len=0;in>>r>>n;
        if(!number(r,rva,16)||!number(n,len)||!len||len>64){say("usage: feat peek RVA(hex) N(1..64)   (a Steam RVA: mapped to the running build)");return -1;}
        uint8_t b[64];uint64_t at=0;std::string why;
        if(!buildKnown)return refuseBuild("FEAT peek");
        if(!placeOf(rva,len,at,why)){say("peek "+r+" refused: "+why);return -1;}
        if(!host->read(host->ctx,at,b,len)){say("peek "+r+" unreadable");return -1;}
        say("peek "+r+" "+hexOf(b,size_t(len)));return 1;
    }
    if(sub=="patch"){
        std::string r,e,n;uint64_t rva=0;std::vector<uint8_t> expect,bytes;in>>r>>e>>n;
        if(!number(r,rva,16)||!hexBytes(e,expect)||!hexBytes(n,bytes)||expect.size()!=bytes.size()){
            say("usage: feat patch RVA(hex) EXPECT(hex) NEW(hex), the same length   (a Steam RVA: mapped to the running build)");return -1;}
        uint64_t at=0;std::string why;
        if(!buildKnown)return refuseBuild("FEAT patch");
        if(!placeOf(rva,bytes.size(),at,why)){say("patch "+r+" refused: "+why);return -1;}
        const uint32_t id=host->patch(host->ctx,"feat patch",at,bytes.data(),uint32_t(bytes.size()),expect.data());
        if(!id)return -1;
        say("patch "+std::to_string(id)+" at "+r+": "+e+" -> "+n);return 1;
    }
    if(sub=="unpatch"){
        std::string w;uint64_t id=0;in>>w;
        if(!number(w,id)||!host->unpatch(host->ctx,uint32_t(id))){say("unpatch "+w+" refused");return -1;}
        say("unpatched "+w);return 1;
    }
#ifdef MODFEAT_TEST
    // The game-free host test (hotload_host_test.cpp): an absolute jump into this module's own code at ADDRESS.
    if(sub=="hook"){
        std::string a;uint64_t at=0;in>>a;if(!number(a,at,16))return -1;
        uint8_t b[14]={0xFF,0x25,0,0,0,0};const uint64_t target=reinterpret_cast<uint64_t>(&run);std::memcpy(b+6,&target,8);
        const uint32_t id=host->patch(host->ctx,"feat hook",at,b,sizeof b,nullptr);
        if(!id)return -1;
        say("hook "+std::to_string(id));return 1;
    }
#endif
    say("unknown: "+line);
    return -1;
}
// A parked state of `kind` and `schema` (the resident's or the last module's), claimed; false: none.
bool claimState(const char* kind,uint32_t schema,std::string& state){
    bool got=false;std::pair<std::string*,bool*> into{&state,&got};
    if(!host->claim_data)return false;
    host->claim_data(host->ctx,kind,schema,[](void* u,uint64_t,const void* d,uint64_t n){
        auto* p=static_cast<std::pair<std::string*,bool*>*>(u);p->first->assign(static_cast<const char*>(d),size_t(n));*p->second=true;},&into);
    return got;
}
// The Director the resident (or the last module) parked, with the resident's Exec; one that does not read is parked again.
void takeDirector(){
    std::string state;if(!claimState(mod::bossfront::Kind,mod::bossfront::Schema,state))return;
    mod::bossfront::Held::Host h;const modfeat_services* sv=host->services;
    if(sv&&sv->boss)h.exec=[sv](uint32_t op,const std::string& in,std::string& out){
        const void* o=nullptr;uint64_t n=0;const int r=sv->boss(host->ctx,op,in.data(),in.size(),&o,&n);
        out.assign(o?static_cast<const char*>(o):"",o?size_t(n):0);return r;};
    h.log=[](const std::string& row){host->log(host->ctx,row.c_str());};
    std::string why;
    if(boss.take(state,std::move(h),why))return;
    say("the boss Director's state did not read here ("+why+"): parked again for the resident");
    host->park_data(host->ctx,mod::bossfront::Kind,mod::bossfront::Schema,0,state.data(),state.size());
}
// The registry the resident (or the module before this one) parked: taken with the resident's spawners (the boss family
// on this module's Director when it holds it). One that does not read here (another schema is never claimed; a broken
// one) is parked again for the resident to take back.
void takeRegistry(){
    std::string state;
    if(!claimState(mod::spawnreg::wire::Kind,mod::spawnreg::wire::Schema,state))return;
    mod::spawnfront::Held::Host h;
    const modfeat_services* sv=host->services;
    if(sv&&sv->spawner_has)h.has=[sv](uint32_t f){return sv->spawner_has(host->ctx,f);};
    if(sv&&sv->spawner)h.spawner=[sv](uint32_t f,uint32_t op,const std::string& in,std::string& out){
        const void* o=nullptr;uint64_t n=0;const int r=sv->spawner(host->ctx,f,op,in.data(),in.size(),&o,&n);
        out.assign(o?static_cast<const char*>(o):"",o?size_t(n):0);return r;};
    if(sv&&sv->weapon_slots)h.weaponSlots=[sv]{return sv->weapon_slots(host->ctx);};
    if(sv&&sv->slots_text)h.slotsText=[sv](std::string& t){
        const int32_t n=sv->slots_text(host->ctx,nullptr,0);if(n<0)return false;
        t.assign(size_t(n)+1,'\0');const int32_t k=sv->slots_text(host->ctx,&t[0],uint32_t(t.size()));t.resize(k>0?size_t(k):0);return true;};
    h.note=[](const std::string& row){host->log(host->ctx,row.c_str());};
    h.local=[](uint32_t f)->std::optional<mod::spawnreg::Backend>{
        if(f!=uint32_t(mod::spawnreg::Family::Boss)||!boss.holds())return std::nullopt;
        mod::bossplace::Director d;
        d.place=[](const mod::bossapi::Placement& p,std::string& why){return boss.director().place(p,why);};
        d.present=[](uint32_t k){return boss.director().present(k);};d.coming=[](uint32_t k){return boss.director().coming(k);};
        d.release=[](uint32_t k,std::string& why){return boss.director().release(k,why);};
        d.refusedWhy=[](uint32_t k){return boss.director().refusedWhy(k);};
        return mod::bossplace::backend(d);};
    h.companion=[]{return boss.holds()?boss.give():std::string();};
    std::string why;
    if(held.take(state,std::move(h),why))return;
    say("the spawn registry's state did not read here ("+why+"): parked again for the resident");
    host->park_data(host->ctx,mod::spawnreg::wire::Kind,mod::spawnreg::wire::Schema,0,state.data(),state.size());
}
void claimTimers(){
    host->claim(host->ctx,"state",StateSchema,[](void*,uint64_t,const uint64_t* w,const char*){if(w[0]>nextId)nextId=w[0];},nullptr);
    host->claim(host->ctx,"timer",TimerSchema,[](void*,uint64_t key,const uint64_t* w,const char* text){
        Timer t;t.id=key;t.due=w[0];t.interval=w[1];t.left=w[2];t.command=text?text:"";
        if(t.id>=nextId)nextId=t.id+1;
        if(t.left&&!t.command.empty())timers.push_back(t);},nullptr);
}
}
extern "C" {
MODFEAT_API const modfeat_info* modfeat_describe(void) {
#ifdef MODFEAT_TEST_BAD_ABI   // hotload_host_test.cpp: a build of another ABI
    static const modfeat_info info{sizeof(modfeat_info),MODFEAT_ABI+98,"labfeat",MODFEAT_BUILD};
#else
    static const modfeat_info info{sizeof(modfeat_info),MODFEAT_ABI,"labfeat",MODFEAT_BUILD};
#endif
    return &info;
}
MODFEAT_API int modfeat_attach(const modfeat_host* h) {
    try {
        if(!h||h->size!=sizeof(modfeat_host)||h->abi!=MODFEAT_ABI)return 0;
#ifdef MODFEAT_TEST_NOATTACH   // hotload_host_test.cpp: a module that refuses to attach (and so holds nothing)
        return 0;
#endif
        host=h;takeBuild(h);timers.clear();nextId=1;held.drop();boss.drop();areaDriver=mod::areachange::Driver();areaSections.clear();devDriver=mod::devact::Driver();
        claimTimers();
        takeDirector();   // first: the registry's boss family uses it
        takeRegistry();
        say(std::string("labfeat attached: build ")+MODFEAT_BUILD+", game build "+(buildKnown?buildName:"'"+buildName+"' (no map here)")+", generation "+std::to_string(h->generation)+", "+
            std::to_string(timers.size())+" timer(s) taken over"+
            (held.holds()?", the spawn registry with "+std::to_string(held.registry().groups().size())+" group(s)":std::string())+
            (boss.holds()?", the boss Director with "+std::to_string(boss.director().bosses().size())+" boss(es)":std::string()));
        return 1;
    } catch(...) {
        // Nothing may stay with a module that refuses: the registry goes back to the hand-over (the resident takes it).
        if(held.holds()){const auto st=held.give();h->park_data(h->ctx,mod::spawnreg::wire::Kind,mod::spawnreg::wire::Schema,0,st.data(),st.size());held.drop();}
        if(boss.holds()){const auto st=boss.give();h->park_data(h->ctx,mod::bossfront::Kind,mod::bossfront::Schema,0,st.data(),st.size());boss.drop();}
        host=nullptr;timers.clear();return 0;}
}
MODFEAT_API int modfeat_command(const char* line) {
    try {return host&&line?run(line):0;} catch(...) {return -1;}
}
MODFEAT_API void modfeat_tick(uint64_t t) {
    try {
        if(!host)return;
        if(buildKnown){const auto sampler=areaSampler();areaDriver.tick(sampler,areaApi(),areaWorldSettled(),t,areaLog);
         if(devDriver.running())devDriver.tick(sampler,devWorld(),devApi(),t,devLog);}
        unsigned posted=0;
        for(auto it=timers.begin();it!=timers.end()&&posted<PostsPerTick;){
            if(it->due>t){++it;continue;}
            if(!host->post(host->ctx,"puppet.cargo",it->command.c_str())){say("timer "+std::to_string(it->id)+" waits: the command queue is full");break;}
            ++posted;--it->left;
            say("timer "+std::to_string(it->id)+" posted `"+it->command+"`, "+std::to_string(it->left)+" left");
            if(!it->left){it=timers.erase(it);continue;}
            it->due=t+it->interval;++it;
        }
    } catch(...) {}
}
MODFEAT_API int modfeat_quiesce(void) {return 1;}   // nothing in flight between two calls
MODFEAT_API int modfeat_call(const char* service, const void* in, uint64_t n, const void** out, uint64_t* out_n) {
    try {
        if(!host||!service||!out||!out_n||(n&&!in))return 0;
        callReply.clear();
        const std::string args(static_cast<const char*>(in),size_t(n));
        int r=held.serve(service,args,callReply);
        if(!r)r=boss.serve(service,args,callReply);
        *out=callReply.data();*out_n=callReply.size();
        return r;
    } catch(...) {return -1;}
}
MODFEAT_API int modfeat_detach(void) {
    try {
        if(!host)return 1;
        auto unpark=[](const char* kind,uint32_t schema){host->claim_data(host->ctx,kind,schema,[](void*,uint64_t,const void*,uint64_t){},nullptr);};
#ifndef MUTANT_MODFEAT_REGISTRY_NOT_PARKED
        if(held.holds()){   // the registry first: a module that cannot park it keeps it and runs on
            const auto st=held.give();
            if(!host->park_data(host->ctx,mod::spawnreg::wire::Kind,mod::spawnreg::wire::Schema,0,st.data(),st.size())){
                say("labfeat cannot detach: the hand-over refused the spawn registry");return 0;}}
#endif
        if(boss.holds()){
            const auto st=boss.give();
            if(!host->park_data(host->ctx,mod::bossfront::Kind,mod::bossfront::Schema,0,st.data(),st.size())){
                if(held.holds())unpark(mod::spawnreg::wire::Kind,mod::spawnreg::wire::Schema);
                say("labfeat cannot detach: the hand-over refused the boss Director");return 0;}}
        const uint64_t s[4]={nextId,0,0,0};
        int ok=host->park(host->ctx,"state",StateSchema,0,s,"");
        for(const auto& t:timers){const uint64_t w[4]={t.due,t.interval,t.left,0};ok&=host->park(host->ctx,"timer",TimerSchema,t.id,w,t.command.c_str());}
        if(!ok){   // not all parked: take back what was, and run on (the resident keeps this module)
            auto drop=[](void*,uint64_t,const uint64_t*,const char*){};
            host->claim(host->ctx,"state",StateSchema,drop,nullptr);host->claim(host->ctx,"timer",TimerSchema,drop,nullptr);
            if(held.holds())unpark(mod::spawnreg::wire::Kind,mod::spawnreg::wire::Schema);
            if(boss.holds())unpark(mod::bossfront::Kind,mod::bossfront::Schema);
            say("labfeat cannot detach: the hand-over refused a timer");return 0;}
        say("labfeat detached: "+std::to_string(timers.size())+" timer(s) parked"+
            (held.holds()?", the spawn registry with "+std::to_string(held.registry().groups().size())+" group(s)":std::string())+
            (boss.holds()?", the boss Director with "+std::to_string(boss.director().bosses().size())+" boss(es)":std::string()));
        timers.clear();held.drop();boss.drop();host=nullptr;
        return 1;
    } catch(...) {return 0;}
}
}
