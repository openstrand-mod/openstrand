#include "bossapi.h"
#include "spawners.h"
#include <algorithm>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#endif
#include <cmath>
#include <iomanip>
#include <sstream>
namespace mod::bossapi {
namespace {
std::string hex(uint64_t v){std::ostringstream o;o<<"0x"<<std::hex<<v;return o.str();}
std::string where(const Vec3& v){std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<v[0]<<" "<<v[1]<<" "<<v[2];return o.str();}
bool finite(const Vec3& v){return std::all_of(v.begin(),v.end(),[](double x){return std::isfinite(x)&&std::fabs(x)<100000;});}
template<class T> bool rd(const discovery::Sampler& s,uint64_t a,T& v){return a&&s.read(a,&v,sizeof v);}
}
const char* name(Kind k){static const char* const n[]={"titan","whale","octopus","quad","ghost"};return n[size_t(k)];}
std::optional<Kind> kindNamed(const std::string& t){for(size_t i=0;i<Kinds;++i)if(t==name(Kind(i)))return Kind(i);return std::nullopt;}
double defaultSpread(Kind k){static const double r[]={TitanSpread,WhaleSpread,OctopusSpread,QuadSpread,GhostSpread};return r[size_t(k)];}
const char* name(Behaviour b){return b==Behaviour::Hold?"hold":b==Behaviour::Toward?"toward":"roam";}
const char* name(State s){static const char* n[]={"queued","spawning","fighting","releasing","gone","refused"};return n[size_t(s)];}
uint8_t catcherType(Kind k){static const uint8_t t[]={3,2,0,1,4};return t[size_t(k)];}
std::vector<Vec3> points(const Placement& p){
    std::vector<Vec3> out;const double r=p.spread>=0?p.spread:defaultSpread(p.kind);
    for(uint32_t i=0;i<p.count;++i){Vec3 v=p.at;
        if(p.count>1){const double a=6.283185307179586*double(i)/double(p.count);v[0]+=r*std::cos(a);v[1]+=r*std::sin(a);}
        out.push_back(v);}
    return out;
}
size_t Director::alive(Kind k)const{return size_t(std::count_if(bosses_.begin(),bosses_.end(),[&](const auto& b){
    return b.second.kind==k&&(b.second.state==State::Spawning||b.second.state==State::Fighting||b.second.state==State::Releasing);}));}
size_t Director::queued(Kind k)const{return size_t(std::count_if(bosses_.begin(),bosses_.end(),[&](const auto& b){return b.second.kind==k&&b.second.state==State::Queued;}));}
bool Director::busy()const{
    for(const auto& [k,b]:bosses_)if(b.state!=State::Gone&&b.state!=State::Refused)return true;
    for(const auto& l:loads_)if(l.state!=Load::None)return true;
    return false;
}
std::vector<uint32_t> Director::place(const Placement& p,std::string& why){
    std::vector<uint32_t> keys;
    if(p.count<1||p.count>MaxBosses){why="count 1.."+std::to_string(MaxBosses);return keys;}
    if(!finite(p.at)||!(p.spread<0||(std::isfinite(p.spread)&&p.spread<=1000))){why="the point or the spread is not a finite place";return keys;}
#ifndef MUTANT_BOSSAPI_CATCHER_PATH
    if((p.kind==Kind::Octopus||p.kind==Kind::Quad||p.kind==Kind::Ghost)&&p.behaviour!=Behaviour::Roam){why=std::string("hold and toward are the titan path's: ")+name(p.kind)+" fights roam in their territory";return keys;}
#endif
#ifndef MUTANT_BOSSAPI_GHOST_ONE
    if(p.kind==Kind::Ghost&&alive(Kind::Ghost)+queued(Kind::Ghost)+p.count>1){why="one ghost at a time: its unit is the area file's own, with a pool of 1";return keys;}
#endif
    size_t total=0;for(size_t i=0;i<Kinds;++i)total+=alive(Kind(i))+queued(Kind(i));
#ifndef MUTANT_BOSSAPI_LIMIT
    if(total+p.count>MaxBosses){why=std::to_string(total)+" boss(es) alive or queued: at most "+std::to_string(MaxBosses)+" at once";return keys;}
#endif
    for(const auto& at:points(p)){
        const uint32_t key=KeyBase+(next_++%0xfff0);
        Boss b;b.key=key;b.kind=p.kind;b.behaviour=p.behaviour;b.at=at;b.state=State::Queued;bosses_[key]=b;keys.push_back(key);}
    return keys;
}
bool Director::release(uint32_t key,std::string& why){
    auto it=bosses_.find(key);
    if(it==bosses_.end()){why="no boss with key "+hex(key);return false;}
    auto& b=it->second;
    if(b.state==State::Queued){b.state=State::Gone;b.why="released before it was asked";return true;}
    if(b.state==State::Spawning||b.state==State::Fighting){b.state=State::Releasing;b.since=0;b.releasing=0;return true;}
    if(b.state==State::Releasing)return true;
    why="boss "+hex(key)+" is "+name(b.state)+" already";return false;
}
size_t Director::releaseAll(){size_t n=0;std::string why;for(auto& [k,b]:bosses_)if(b.state!=State::Gone&&b.state!=State::Refused&&release(k,why))++n;return n;}
void Director::forget(const std::string& why){
    for(auto& [k,b]:bosses_)if(b.state!=State::Gone&&b.state!=State::Refused){b.state=b.state==State::Queued?State::Refused:State::Gone;b.why=why;}
    for(auto& l:loads_)if(l.state!=Load::None)l.stale=true;
}
bool Director::stepKind(Kind k,const Exec& x,uint64_t now){
    auto& L=loads_[size_t(k)];std::string why;
    auto refuseQueued=[&](const std::string& w){for(auto& [key,b]:bosses_)if(b.kind==k&&b.state==State::Queued){b.state=State::Refused;b.why=w;}};
    const size_t live=alive(k),waiting=queued(k),wanted=live+waiting;
    if(now<L.retry)return false;
    auto unload=[&]{const auto r=x.unload(k,why);
        if(r==Result::Ok){L=Load{};x.log(std::string("BOSSAPI ")+name(k)+": arena load given back\n");}
        else{L.retry=now+RetryMs;x.log(std::string("BOSSAPI ")+name(k)+": give-back waits: "+why+"\n");}
        return true;};
#ifndef MUTANT_BOSSAPI_STALE
    if(L.stale)return unload();   // the old world's: given back before anything else of the kind
#endif
    if(!wanted){if(L.state==Load::Ready||L.state==Load::Loading)return unload();return false;}
    if(L.state==Load::None){
        if(!waiting)return false;
        const auto r=x.load(k,uint32_t(wanted),why);
        if(r==Result::Refused){refuseQueued("the arena load was refused: "+why);return true;}
        L.state=Load::Loading;L.pool=uint32_t(wanted);L.since=now;
        x.log(std::string("BOSSAPI ")+name(k)+": arena load asked with a pool of "+std::to_string(wanted)+"\n");return true;}
    if(L.state==Load::Loading){
        const auto r=x.loaded(k,why);
        if(r==Result::Ok){L.state=Load::Ready;x.log(std::string("BOSSAPI ")+name(k)+": arena loaded, pool "+std::to_string(L.pool)+"\n");return true;}
        if(r==Result::Refused||now-L.since>LoadMs){refuseQueued("the arena did not load: "+why);L.stale=true;return true;}
        L.retry=now+RetryMs;return true;}
    if(L.state!=Load::Ready||!waiting)return false;
    // A pool too small: the unit is made once from R+0x20, and one resource never gets a second unit.
    if(wanted>L.pool){
#ifndef MUTANT_BOSSAPI_RELOAD_BUSY
        if(live)return false;   // waits until no boss of the kind is alive
#endif
        x.log(std::string("BOSSAPI ")+name(k)+": "+std::to_string(wanted)+" wanted, pool "+std::to_string(L.pool)+": the load is given back and asked again with the larger pool\n");
        return unload();}
#ifndef MUTANT_BOSSAPI_WHALE_ORDER
    // Whales one at a time: the next one only once the last one's fight has an entity and its controller was checked.
    if(k==Kind::Whale)for(const auto& [key,b]:bosses_)if(b.kind==k&&(b.state==State::Spawning||(b.state==State::Fighting&&!b.fixed)))return false;
#endif
    for(auto& [key,b]:bosses_){
        if(b.kind!=k||b.state!=State::Queued)continue;
        if(!b.since)b.since=now;
        const auto r=x.spawn(key,k,b.at,b.behaviour,why);
        if(r==Result::Ok){b.state=State::Spawning;b.since=now;b.why.clear();x.log("BOSSAPI "+hex(key)+" "+name(k)+" asked at "+where(b.at)+" ("+name(b.behaviour)+")\n");}
        else if(now-b.since>SpawnMs){b.state=State::Refused;b.why=why;x.log("BOSSAPI "+hex(key)+" "+name(k)+" refused: "+why+"\n");}
        else{b.why=why;L.retry=now+RetryMs;}
        return true;}
    return false;
}
void Director::unholdGone(const Exec& x){
    for(auto& [key,b]:bosses_)if(b.held&&(b.state==State::Gone||b.state==State::Refused||b.state==State::Releasing)){
        b.held=false;if(x.whaleUnhold)x.whaleUnhold(key);}
}
void Director::step(const Look& look,const Exec& x,uint64_t now){
    unholdGone(x);
    if(look.gameOver||look.loading){
#ifndef MUTANT_BOSSAPI_GAME_OVER
        if(!between_){forget(look.gameOver?"world changed (a Game Over)":"world changed (a load)");unholdGone(x);x.log("BOSSAPI the world is going: every boss forgotten, the loads given back once the next world settled\n");}
        between_=true;seen_=false;
#endif
        settled_=0;return;}
    if(!look.loaded||!look.porter||!look.manager){settled_=0;return;}
    between_=false;
    if(seen_&&(look.porter!=porter_||look.manager!=manager_)){
#ifndef MUTANT_BOSSAPI_WORLD
        forget("another world (a load, a Game Over): its fight ids name other actors there");unholdGone(x);
#endif
        x.log("BOSSAPI another world: every boss forgotten, the loads given back once it settled\n");settled_=0;}
    porter_=look.porter;manager_=look.manager;seen_=true;
    if(!settled_)settled_=now;
    if(now-settled_<SettleMs)return;
    // Releases first, then what the fights became, then one load or spawn step.
    for(auto& [key,b]:bosses_){
        if(b.state!=State::Releasing)continue;
        if(now<b.since)continue;
        if(!b.releasing)b.releasing=now;
#ifndef MUTANT_BOSSAPI_RELEASE_FOREVER
        if(now-b.releasing>ReleaseMs){b.state=State::Gone;b.why="release timed out: "+b.why;x.log("BOSSAPI "+hex(key)+" "+b.why+"\n");continue;}
#endif
        std::string why;const auto r=x.end(key,why);
        if(r==Result::Ok){b.state=State::Gone;b.why=b.ended?"its fight ended (its territory dropped)":"released";x.log("BOSSAPI "+hex(key)+" "+b.why+"\n");}
        else{b.since=now+RetryMs;b.why=why;x.log("BOSSAPI "+hex(key)+" release waits: "+why+"\n");}
        return;}
    for(auto& [key,b]:bosses_){
        if(b.state!=State::Spawning&&b.state!=State::Fighting)continue;
        if(!x.fighting(key)){
            // Ended by the game (the porter left its territory, it was beaten): still released, so its keyed territory is
            // dropped and the arena can be given back (live wh2: a kept territory stayed held forever).
#ifndef MUTANT_BOSSAPI_ENDED_KEPT
            b.state=State::Releasing;b.since=0;b.releasing=0;b.ended=true;
#else
            b.state=State::Gone;
#endif
            b.why="its fight ended";x.log("BOSSAPI "+hex(key)+" "+name(b.kind)+": its fight ended; its territory is dropped\n");continue;}
        if(b.state==State::Spawning){
            if(const uint64_t e=x.entity(key)){b.entity=e;b.state=State::Fighting;x.log("BOSSAPI "+hex(key)+" "+name(b.kind)+" has its entity "+hex(e)+"\n");}
            else if(now-b.since>SpawnMs&&b.kind==Kind::Titan)b.state=State::Fighting;}   // a titan without an entity slot waits as an actor
        if(b.state==State::Fighting&&b.fixed&&b.kind==Kind::Whale&&b.behaviour==Behaviour::Hold&&!b.held&&b.entity&&x.whaleHold){
#ifndef MUTANT_BOSSAPI_WHALE_HOLD
            const auto r=x.whaleHold(key,b.at);
            if(r=="held"){b.held=true;x.log("BOSSAPI "+hex(key)+" whale held at "+where(b.at)+"\n");}
            else if(now-b.since>SpawnMs){b.held=true;b.why="not held: "+r;x.log("BOSSAPI "+hex(key)+" whale NOT held: "+r+"\n");}
#endif
        }
        if(b.state==State::Fighting&&b.held&&x.whalePlace&&x.whaleMove&&now>=b.pulled+LeashEveryMs){
            if(const auto at=x.whalePlace(key))if(const auto to=leash(*at,b.at,look.porterAt,look.caught)){
                b.pulled=now;
                if(x.whaleMove(key,*to)){++b.pulls;x.log("BOSSAPI "+hex(key)+" whale "+std::to_string(int(std::hypot((*at)[0]-b.at[0],(*at)[1]-b.at[1])))+" m from its anchor: put back at "+where(*to)+"\n");}}}
        if(b.state==State::Fighting&&!b.fixed){
            if(b.kind!=Kind::Whale||!b.entity){b.fixed=b.kind!=Kind::Whale;continue;}
            const auto r=x.whaleFix(key);
            if(r=="ok"||r=="fixed"){b.fixed=true;x.log("BOSSAPI "+hex(key)+" whale controller: "+r+"\n");}
            else if(now-b.since>SpawnMs){b.fixed=true;b.why="controller: "+r;x.log("BOSSAPI "+hex(key)+" whale controller NOT checked: "+r+"\n");}}}
    for(size_t i=0;i<Kinds;++i)if(stepKind(Kind(i),x,now))return;
}
std::string Director::census()const{
    std::ostringstream o;
    for(size_t i=0;i<Kinds;++i){const Kind k=Kind(i);const auto& L=loads_[i];
        if(i>=2&&L.state==Load::None&&!alive(k)&&!queued(k))continue;   // the octopus and the quad only when used
        static const char* s[]={"none","loading","ready","unloading"};
        o<<"BOSSAPI "<<name(k)<<": load "<<s[L.state]<<(L.stale?" (the old world's)":"")<<" pool "<<L.pool<<", "<<alive(k)<<" alive, "<<queued(k)<<" queued\n";}
    for(const auto& [key,b]:bosses_)o<<"BOSSAPI "<<hex(key)<<" "<<name(b.kind)<<" "<<name(b.state)<<" at "<<where(b.at)<<" ("<<name(b.behaviour)<<")"
        <<(b.entity?" entity "+hex(b.entity):std::string())<<(b.why.empty()?std::string():": "+b.why)<<"\n";
    return o.str();
}

Vec3 heldPorter(const Vec3& q,const Vec3& a){
    double dx=q[0]-a[0],dy=q[1]-a[1];const double d=std::hypot(dx,dy);
    if(!(d>1e-6)){dx=1;dy=0;}else{dx/=d;dy/=d;}
#ifndef MUTANT_BOSSAPI_HOLD_SIDE
    return {a[0]-WhaleReach*dx,a[1]-WhaleReach*dy,a[2]};
#else
    return {a[0]+WhaleReach*dx,a[1]+WhaleReach*dy,a[2]};
#endif
}
std::optional<Vec3> leash(const Vec3& w,const Vec3& a,const std::optional<Vec3>& porter,bool caught){
    (void)porter;
#ifndef MUTANT_BOSSAPI_LEASH_CATCH
    if(caught)return std::nullopt;
#endif
#ifndef MUTANT_BOSSAPI_LEASH
    if(std::hypot(w[0]-a[0],w[1]-a[1])<=LeashMetres)return std::nullopt;
#else
    return std::nullopt;
#endif
#ifndef MUTANT_BOSSAPI_LEASH_HEIGHT
    return a;
#else
    return Vec3{a[0],a[1],w[2]};
#endif
}
Vec3 waitPosition(const Vec3& p,const Vec3& q){
    double dx=q[0]-p[0],dy=q[1]-p[1];const double d=std::hypot(dx,dy);if(d>1e-9){dx/=d;dy/=d;}
    return {p[0]+WhaleReach*dx,p[1]+WhaleReach*dy,p[2]};
}
bool HoldTable::hold(uint64_t c,const Vec3& a){
    if(!c)return false;
    for(auto& s:slots_)if(s.component.load(std::memory_order_acquire)==c){s.anchor[0]=a[0];s.anchor[1]=a[1];s.anchor[2]=a[2];return true;}
    for(auto& s:slots_)if(!s.component.load(std::memory_order_acquire)){s.anchor[0]=a[0];s.anchor[1]=a[1];s.anchor[2]=a[2];
        uint64_t none=0;if(s.component.compare_exchange_strong(none,c,std::memory_order_release))return true;}
    return false;
}
void HoldTable::release(uint64_t c){for(auto& s:slots_){uint64_t mine=c;s.component.compare_exchange_strong(mine,0,std::memory_order_release);}}
void HoldTable::clear(){for(auto& s:slots_)s.component.store(0,std::memory_order_release);}
size_t HoldTable::size()const{size_t n=0;for(auto& s:slots_)n+=s.component.load(std::memory_order_acquire)!=0;return n;}
uint64_t HoldTable::porterFor(uint64_t c,const Vec3& q){
    if(!c)return 0;
    for(auto& s:slots_)if(s.component.load(std::memory_order_acquire)==c){
        const Vec3 p=heldPorter(q,{s.anchor[0],s.anchor[1],s.anchor[2]});
        std::memcpy(reinterpret_cast<uint8_t*>(s.fake)+PorterPlace,p.data(),24);
        return uint64_t(s.fake);}
    return 0;
}
HoldTable& holdTable(){static HoldTable t;return t;}
uint64_t whaleComponent(const discovery::Sampler& s,uint64_t entity,std::string& why){
    int32_t n=0;uint64_t array=0,found=0;size_t count=0;
    if(!rd(s,entity+0x90,n)||n<0||n>512||!rd(s,entity+0x98,array)||(n&&!array)){why="the whale entity's components are unreadable";return 0;}
    for(int32_t i=0;i<n;++i){uint64_t c=0;if(!rd(s,array+8*uint64_t(i),c)||!c)continue;
        if(spawners::reflectedType(s,s.base,c)!=WhaleComponentType)continue;
        uint64_t back=0;if(!rd(s,c+0x48,back)||back!=entity)continue;
        ++count;found=c;}
    if(count!=1){why=std::to_string(count)+" DSCatcherWhaleComponent(s) on the whale entity";return 0;}
    return found;
}
#ifdef _WIN32
namespace {uint64_t gImage=0;}
extern "C" uint64_t bossapiWhaleHook(uint64_t component){
    const uint64_t real=reinterpret_cast<uint64_t(*)()>(gImage+PlayerGetter)();
    if(!holdTable().size())return real;
    Vec3 q{};std::memcpy(q.data(),reinterpret_cast<const void*>(component+WhalePoint),24);
    const uint64_t fake=holdTable().porterFor(component,q);
    return fake?fake:real;
}
std::string installWhaleHold(const discovery::Sampler& s){
    static bool done=false;if(done)return {};
    std::array<uint8_t,10> site{};std::array<uint8_t,WhaleStubBytes> pad{};
    if(!s.read(s.base+WhaleTargetCall,site.data(),site.size())||site!=WhaleTargetBytes)return "the whale target call 0x2a67fe8 differs from the pinned image";
    if(!s.read(s.base+WhaleHoldPad,pad.data(),pad.size()))return "the padding 0x2a681dc is unreadable";
    for(auto b:pad)if(b!=0xcc)return "the padding 0x2a681dc is in use";
    gImage=s.base;
    // mov rcx,rbx; mov rax,imm64; jmp rax (the hook returns to the call site's return address)
    uint8_t stub[WhaleStubBytes]={0x48,0x89,0xd9,0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
    const uint64_t hook=uint64_t(&bossapiWhaleHook);std::memcpy(stub+5,&hook,8);
    auto write=[](uint64_t at,const void* bytes,size_t n){DWORD old=0,ignored=0;
        if(!VirtualProtect(reinterpret_cast<void*>(at),n,PAGE_EXECUTE_READWRITE,&old))return false;
        if(n==4){uint32_t v=0;std::memcpy(&v,bytes,4);*reinterpret_cast<volatile uint32_t*>(at)=v;}else std::memcpy(reinterpret_cast<void*>(at),bytes,n);
        VirtualProtect(reinterpret_cast<void*>(at),n,old,&ignored);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(at),n);return true;};
    if(!write(s.base+WhaleHoldPad,stub,sizeof stub))return "the padding cannot be written";
    const int32_t to=int32_t(int64_t(WhaleHoldPad)-int64_t(WhaleTargetCall+5));
    if(!write(s.base+WhaleTargetCall+1,&to,4))return "the call site cannot be written";
    done=true;return {};
}
#else
std::string installWhaleHold(const discovery::Sampler&){return "the whale hold needs the game (Windows)";}
#endif
WhaleController whaleController(const discovery::Sampler& s,uint64_t entity,uint64_t own){
    WhaleController w;w.own=own;int32_t n=0;uint64_t array=0;
    if(!rd(s,entity+0x90,n)||n<0||n>512||!rd(s,entity+0x98,array)||(n&&!array)){w.why="the whale entity's components are unreadable";return w;}
    size_t found=0;
    for(int32_t i=0;i<n;++i){uint64_t c=0;
        if(!rd(s,array+8*uint64_t(i),c)||!c)continue;
        if(spawners::reflectedType(s,s.base,c)!=ControllerType)continue;
        uint64_t back=0;if(!rd(s,c+0x48,back)||back!=entity)continue;   // the component's entity
        ++found;w.component=c;}
#ifndef MUTANT_BOSSAPI_CONTROLLER_ONE
    if(found!=1){w.component=0;w.why=std::to_string(found)+" DSStrandObjectControllerComponent(s) on the whale entity";return w;}
#else
    if(!found){w.why="none";return w;}
#endif
    uint8_t pending=1;
    if(!rd(s,w.component+ControllerPending,pending)||!rd(s,w.component+ControllerParameter,w.parameter)){w.why="the controller is unreadable";w.component=0;return w;}
    w.pending=pending!=0;return w;
}
std::string whaleFix(const discovery::Sampler& s,uint64_t entity,uint64_t own,const std::function<void(uint64_t,uint64_t)>& poke){
    const auto w=whaleController(s,entity,own);
    if(!w.component)return w.why;
#ifndef MUTANT_BOSSAPI_PENDING
    if(w.pending)return "its setup has not run yet (+0x69 set)";
#endif
    if(w.parameter==own)return "ok";
    if(!own||!spawners::reflectedType(s,s.base,own))return "the fight's own parameter is unknown";
#ifndef MUTANT_BOSSAPI_FIX_CLASS
    if(w.parameter&&spawners::reflectedType(s,s.base,w.parameter)!=spawners::reflectedType(s,s.base,own))
        return "+0xd8 names "+hex(w.parameter)+", not a parameter of the class of its own "+hex(own)+": left alone";
#endif
    poke(w.component+ControllerParameter,own);
    uint64_t back=0;rd(s,w.component+ControllerParameter,back);
    if(back!=own)return "+0xd8 does not read back "+hex(own)+" ("+hex(back)+")";
    return "fixed";
}

std::optional<Command> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
    if(w.empty()||stamp.empty()||w.back()!=stamp)return std::nullopt;
    w.pop_back();Command c;
    if(w.size()==1&&w[0]=="bosses"){c.verb=Verb::Census;return c;}
    if(w.size()==2&&w[0]=="bossrelease"){c.verb=Verb::Release;
        if(w[1]=="all"){c.all=true;return c;}
        if(w[1].size()<3||w[1].size()>8||w[1].compare(0,2,"0x")||w[1].find_first_not_of("0123456789abcdef",2)!=std::string::npos)return std::nullopt;
        c.key=uint32_t(std::stoul(w[1].substr(2),nullptr,16));return c;}
    if(w[0]!="bossplace"||w.size()<6)return std::nullopt;
    c.verb=Verb::Place;auto& p=c.placement;
    if(auto k=kindNamed(w[1]))p.kind=*k;else return std::nullopt;
    try{
        size_t used=0;const unsigned long n=std::stoul(w[2],&used);if(used!=w[2].size()||n<1||n>MaxBosses)return std::nullopt;p.count=uint32_t(n);
        for(int i=0;i<3;++i){p.at[size_t(i)]=std::stod(w[size_t(3+i)],&used);if(used!=w[size_t(3+i)].size())return std::nullopt;}
        for(size_t i=6;i<w.size();++i){
            if(w[i]=="hold")p.behaviour=Behaviour::Hold;else if(w[i]=="roam")p.behaviour=Behaviour::Roam;else if(w[i]=="toward")p.behaviour=Behaviour::Toward;
            else if(w[i]=="spread"&&i+1<w.size()){p.spread=std::stod(w[i+1],&used);if(used!=w[i+1].size()||!(p.spread>=0&&p.spread<=1000))return std::nullopt;++i;}
            else return std::nullopt;}
    }catch(const std::exception&){return std::nullopt;}
    if(!finite(p.at))return std::nullopt;
    return c;
}
}
