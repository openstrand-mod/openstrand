#include "codepins.h"
#include "image.h"
#include "bossapi.h"
#include "spawners.h"
#include "multiboss.h"
#include "census.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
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
    for(auto t:preUntil_)if(t)return true;
    return false;
}
std::vector<uint32_t> Director::place(const Placement& p,std::string& why){
    std::vector<uint32_t> keys;
    if(p.count<1||p.count>MaxBosses){why="count 1.."+std::to_string(MaxBosses);return keys;}
    if(!finite(p.at)||!(p.spread<0||(std::isfinite(p.spread)&&p.spread<=1000))){why="the point or the spread is not a finite place";return keys;}
#ifdef MUTANT_BOSSAPI_WHALE_HOLD
    if(p.kind==Kind::Whale&&p.behaviour==Behaviour::Hold){why="a whale cannot hold";return keys;}   // the old refusal: the hold tests must fail
#endif
#ifndef MUTANT_BOSSAPI_CATCHER_PATH
    // The octopus, the quad and the ghost hold through the clamps (moverclamp.h); toward is the titan path's.
    if(clampHeld(p.kind)&&p.behaviour==Behaviour::Toward){why=std::string("toward is the titan path's: ")+name(p.kind)+" fights roam in their territory (or hold)";return keys;}
#ifdef MUTANT_BOSSAPI_CATCHER_HOLD
    if(clampHeld(p.kind)&&p.behaviour==Behaviour::Hold){why="hold refused";return keys;}
#endif
#endif
    // A drawn route or following the porter: the titan's own path (spawners.h path=route, path=follow) only.
#ifndef MUTANT_BOSSAPI_ROUTE_KIND
    if((!p.route.empty()||p.follow)&&p.kind!=Kind::Titan){why=std::string("a route and follow are the titan's own path: the ")+name(p.kind)+"'s AI has none";return keys;}
#endif
    if(p.route.size()==1||p.route.size()>MaxRouteNodes){why="a route has 2 to "+std::to_string(MaxRouteNodes)+" points";return keys;}
    for(const auto& r:p.route)if(!finite(r)){why="a route point is not a finite place";return keys;}
    if(p.follow&&!p.route.empty()){why="a route or follow, not both";return keys;}
#ifndef MUTANT_BOSSOPT_KINDS
    if((p.opts.dive>=0||p.opts.fly>=0)&&p.kind!=Kind::Whale){why="dive and fly are the whale's";return keys;}
    if(p.opts.encounter&&p.kind==Kind::Titan){why="the titan has no catcher parameter of its own to carry an encounter radius";return keys;}
#endif
    if(p.opts.life<10||p.opts.life>1000){why="life 10..1000 %";return keys;}
#ifndef MUTANT_BOSSAPI_GHOST_ONE
    if(p.kind==Kind::Ghost&&alive(Kind::Ghost)+queued(Kind::Ghost)+p.count>1){why="one ghost at a time: its unit is the area file's own, with a pool of 1";return keys;}
#endif
    size_t total=0;for(size_t i=0;i<Kinds;++i)total+=alive(Kind(i))+queued(Kind(i));
#ifndef MUTANT_BOSSAPI_LIMIT
    if(total+p.count>MaxBosses){why=std::to_string(total)+" boss(es) alive or queued: at most "+std::to_string(MaxBosses)+" at once";return keys;}
#endif
    prune();
    for(const auto& at:points(p)){
        uint32_t key=KeyBase+(next_++%KeySpan);
#ifndef MUTANT_BOSSAPI_KEY_REUSE
        for(uint32_t tries=1;bosses_.count(key);++tries){   // a boss still known keeps its key (bosses_ stays far below KeySpan)
            if(tries>=KeySpan){why="no free boss key";return keys;}
            key=KeyBase+(next_++%KeySpan);}
#endif
        Boss b;b.key=key;b.kind=p.kind;b.behaviour=p.behaviour;b.at=at;b.state=State::Queued;b.radius=p.radius>0?p.radius:HoldRadius;b.route=p.route;b.follow=p.follow;b.routeMode=p.routeMode;b.opts=p.opts;bosses_[key]=b;keys.push_back(key);}
    return keys;
}
void Director::prune(){
    // Gone and Refused bosses are kept for their callers (refusedWhy, present) until more than KeepEnded are, then the
    // oldest placed go first.
    std::vector<std::pair<uint32_t,uint32_t>> ended;   // age (placements since), key
    const uint32_t at=next_%KeySpan;
    for(const auto& [k,b]:bosses_)if(b.state==State::Gone||b.state==State::Refused)ended.push_back({(at+KeySpan-(k-KeyBase))%KeySpan,k});
#ifndef MUTANT_BOSSAPI_ENDED_GROW
    if(ended.size()<=KeepEnded)return;
    std::sort(ended.begin(),ended.end(),[](const auto& a,const auto& b){return a.first>b.first;});
    for(size_t i=0;i+KeepEnded<ended.size();++i)bosses_.erase(ended[i].second);
#endif
}
bool Director::present(uint32_t key)const{
    auto it=bosses_.find(key);
#ifndef MUTANT_BOSSAPI_QUEUED_ALIVE
    return it!=bosses_.end()&&it->second.state==State::Fighting;
#else
    return it!=bosses_.end()&&it->second.state!=State::Gone&&it->second.state!=State::Refused;
#endif
}
std::string Director::refusedWhy(uint32_t key)const{
    auto it=bosses_.find(key);return it!=bosses_.end()&&it->second.state==State::Refused?(it->second.why.empty()?std::string("refused"):it->second.why):std::string();
}
bool Director::coming(uint32_t key)const{
    auto it=bosses_.find(key);return it!=bosses_.end()&&(it->second.state==State::Queued||it->second.state==State::Spawning);
}
bool Director::release(uint32_t key,std::string& why){
    auto it=bosses_.find(key);
    if(it==bosses_.end()){why="no boss with key "+hex(key);return false;}
    auto& b=it->second;
    if(b.state==State::Queued){b.state=State::Gone;b.why="released before it was asked";return true;}
    if(b.state==State::Spawning||b.state==State::Fighting){b.state=State::Releasing;b.since=0;b.releasing=0;b.asked=now_;return true;}
    if(b.state==State::Releasing)return true;
    why="boss "+hex(key)+" is "+name(b.state)+" already";return false;
}
size_t Director::releaseAll(){size_t n=0;std::string why;for(auto& [k,b]:bosses_)if(b.state!=State::Gone&&b.state!=State::Refused&&release(k,why))++n;return n;}
void Director::forget(const std::string& why){
    for(auto& [k,b]:bosses_)if(b.state!=State::Gone&&b.state!=State::Refused){b.state=b.state==State::Queued?State::Refused:State::Gone;b.why=why;}
    for(auto& l:loads_)if(l.state!=Load::None)l.stale=true;
    preUntil_.fill(0);
}
bool Director::stepKind(Kind k,const Exec& x,uint64_t now){
    auto& L=loads_[size_t(k)];std::string why;
    auto refuseQueued=[&](const std::string& w){for(auto& [key,b]:bosses_)if(b.kind==k&&b.state==State::Queued){b.state=State::Refused;b.why=w;
#ifndef MUTANT_BOSSAPI_REFUSE_SILENT
        x.log("BOSSAPI "+hex(key)+" "+name(k)+" refused: "+w+"\n");
#endif
    }};
    const size_t live=alive(k),waiting=queued(k),wanted=live+waiting;
    if(now<L.retry)return false;
    auto unload=[&]{const auto r=x.unload(k,why);
        if(r==Result::Ok){L=Load{};x.log(std::string("BOSSAPI ")+name(k)+": arena load given back\n");}
        else{L.retry=now+RetryMs;x.log(std::string("BOSSAPI ")+name(k)+": give-back waits: "+why+"\n");}
        return true;};
#ifndef MUTANT_BOSSAPI_STALE
    if(L.stale)return unload();   // the old world's: given back before anything else of the kind
#endif
    if(preUntil_[size_t(k)]&&now>=preUntil_[size_t(k)])preUntil_[size_t(k)]=0;
    const bool preloaded=preUntil_[size_t(k)]!=0;
    if(!wanted&&!preloaded){
        if(L.state!=Load::Ready&&L.state!=Load::Loading)return false;
        if(!L.idle)L.idle=now;
#ifndef MUTANT_BOSSAPI_NO_LINGER
#ifndef MUTANT_BOSSAPI_HOLD_KEEPS
        if(L.state==Load::Ready&&now-L.idle<lingerMs&&!dropIdle_)return false;   // kept a while: the next boss of the kind at once
#else
        if(L.state==Load::Ready&&now-L.idle<lingerMs)return false;
#endif
#endif
        return unload();}
    L.idle=0;
    if(L.state==Load::None){
        if(!waiting&&!preloaded)return false;
#ifndef MUTANT_BOSSAPI_POOL_EXACT
        const uint32_t pool=k==Kind::Ghost?uint32_t(std::max<size_t>(wanted,1)):std::max<uint32_t>(uint32_t(wanted),poolHeadroom);
#else
        const uint32_t pool=uint32_t(std::max<size_t>(wanted,1));
#endif
        const auto r=x.load(k,pool,why);
        if(r==Result::Refused){refuseQueued("the arena load was refused: "+why);return true;}
        L.state=Load::Loading;L.pool=pool;L.since=now;
        x.log(std::string("BOSSAPI ")+name(k)+": arena load asked with a pool of "+std::to_string(pool)+" ("+std::to_string(wanted)+" wanted)\n");return true;}
    if(L.state==Load::Loading){
        const auto r=x.loaded(k,why);
        if(r==Result::Ok){L.state=Load::Ready;x.log(std::string("BOSSAPI ")+name(k)+": arena loaded, pool "+std::to_string(L.pool)+"\n");return true;}
        if(r==Result::Refused||now-L.since>LoadMs){refuseQueued("the arena did not load: "+why);L.stale=true;return true;}
        L.retry=now+PollMs;return true;}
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
void Director::step(const Look& look,const Exec& x,uint64_t now){
    now_=now;
    if(look.gameOver||look.loading){
#ifndef MUTANT_BOSSAPI_GAME_OVER
        if(!between_){forget(look.gameOver?"world changed (a Game Over)":"world changed (a load)");x.log("BOSSAPI the world is going: every boss forgotten, the loads given back once the next world settled\n");}
        between_=true;seen_=false;
#endif
        settled_=0;return;}
    if(!look.loaded||!look.porter||!look.manager){settled_=0;return;}
    between_=false;
    if(seen_&&(look.porter!=porter_||look.manager!=manager_)){
#ifndef MUTANT_BOSSAPI_WORLD
        forget("another world (a load, a Game Over): its fight ids name other actors there");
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
        std::string why;
#ifndef MUTANT_BOSSAPI_ANCHOR_RELEASE
        if(b.anchored&&!b.ended&&x.anchor){std::string w;if(x.anchor(key,b.at,false,w)==Result::Ok)x.log("BOSSAPI "+hex(key)+" "+name(b.kind)+" hold cleared\n");b.anchored=false;}
#endif
        const auto r=x.end(key,why);
        if(r==Result::Ok){b.state=State::Gone;b.why=b.ended?"its fight ended (its territory dropped)":"released";
            x.log("BOSSAPI "+hex(key)+" "+name(b.kind)+" "+(b.ended?b.why:"despawned in "+std::to_string(now-(b.asked?b.asked:b.releasing))+" ms")+"\n");}
        else{b.since=now+RetryMs;b.why=why;x.log("BOSSAPI "+hex(key)+" release waits: "+why+"\n");}
#ifndef MUTANT_BOSSAPI_ONE_RELEASE
        continue;}   // every asked release in this step: a despawn is done within the frame (the territory's drop may follow)
#else
        return;}
#endif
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
            const double away=look.porterKnown?std::hypot(look.porterAt[0]-b.at[0],look.porterAt[1]-b.at[1]):0;
            b.why="its fight ended";x.log("BOSSAPI "+hex(key)+" "+name(b.kind)+": its fight ended"+(look.porterKnown?" with the porter "+std::to_string(int(away))+" m from its point":"")+"; its territory is dropped\n");continue;}
        if(b.state==State::Spawning){
            if(const uint64_t e=x.entity(key)){b.entity=e;b.state=State::Fighting;x.log("BOSSAPI "+hex(key)+" "+name(b.kind)+" has its entity "+hex(e)+"\n");}
            else if(now-b.since>SpawnMs&&b.kind==Kind::Titan)b.state=State::Fighting;}   // a titan without an entity slot waits as an actor
        if(b.state==State::Fighting&&!b.fixed){
            if(b.kind!=Kind::Whale||!b.entity){b.fixed=b.kind!=Kind::Whale;continue;}
            const auto r=x.whaleFix(key);
            if(r=="ok"||r=="fixed"){b.fixed=true;x.log("BOSSAPI "+hex(key)+" whale controller: "+r+"\n");}
            else if(now-b.since>SpawnMs){b.fixed=true;b.why="controller: "+r;x.log("BOSSAPI "+hex(key)+" whale controller NOT checked: "+r+"\n");}}
        // A held whale: its own OverridePosition at its point, armed once its controller was checked and re-armed when the
        // game clears it (MsgSetGameActorId does), at most every RetryMs.
        if(b.state==State::Fighting&&b.fixed&&(b.kind==Kind::Whale||clampHeld(b.kind))&&b.behaviour==Behaviour::Hold&&x.anchor&&now>=b.anchorAt){
            const int on=x.anchored?x.anchored(key):-1;
#ifndef MUTANT_BOSSAPI_ANCHOR_REARM
            if(on!=1)
#else
            if(!b.anchored)
#endif
            {std::string why;b.anchorAt=now+RetryMs;
                if(x.anchor(key,b.at,true,why)==Result::Ok){x.log("BOSSAPI "+hex(key)+" "+name(b.kind)+" held at "+where(b.at)+(b.anchored?" again (the game had cleared it)":"")+"\n");if(b.anchored)++b.rearms;b.anchored=true;b.why.clear();}
                else{
#ifndef MUTANT_BOSSAPI_HOLD_LOG_ONCE
                    if(b.why!="hold: "+why)
#endif
                        x.log("BOSSAPI "+hex(key)+" "+name(b.kind)+" hold not set: "+why+"\n");
                    b.why="hold: "+why;}}}}
    for(size_t i=0;i<Kinds;++i)if(stepKind(Kind(i),x,now))return;
}
std::vector<Vec3> titanRoute(const std::vector<Vec3>& pts,bool loop){
    std::vector<Vec3> r;if(pts.size()<2)return pts;
    const bool closed=loop&&pts.front()!=pts.back();
    const size_t most=MaxRouteNodes-(closed?1:0),n=std::min(pts.size(),most);
    for(size_t i=0;i<n;++i)r.push_back(pts[n==pts.size()?i:i*(pts.size()-1)/(n-1)]);
#ifndef MUTANT_BOSSAPI_ROUTE_OPEN
    if(closed)r.push_back(r.front());
#endif
    return r;
}
uint64_t componentOf(const discovery::Sampler& s,uint64_t entity,uint64_t type,std::string& why){
    int32_t n=0;uint64_t array=0;
    if(!rd(s,entity+game::Entity::ComponentCount,n)||n<0||n>512||!rd(s,entity+game::Entity::Components,array)||(n&&!array)){why="the entity's components are unreadable";return 0;}
    uint64_t found=0;size_t count=0;
    for(int32_t i=0;i<n;++i){uint64_t c=0;if(!rd(s,array+8*uint64_t(i),c)||!c)continue;
        if(spawners::reflectedType(s,s.base,c)!=type)continue;
        uint64_t back=0;if(!rd(s,c+game::EntityComponent::Owner,back)||back!=entity)continue;++count;found=c;}
    if(count!=1){why=std::to_string(count)+" component(s) of type "+hex(type)+" on the entity";return 0;}
    return found;
}
size_t paramSize(const discovery::Sampler& s,uint64_t P,std::string& why){
    const uint64_t r=spawners::reflectedType(s,s.base,P);if(!r){why="the parameter's type is unreadable";return 0;}
    const uint64_t d=s.base+r;bool is=r==ParamType;
#ifndef MUTANT_BOSSOPT_TYPE
    if(!is){uint16_t nb=0;uint64_t bases=0;
        if(rd(s,d+6,nb)&&nb<=8&&rd(s,d+0x60,bases)&&bases)for(uint16_t i=0;i<nb&&!is;++i){uint64_t b=0;if(rd(s,bases+0x10*uint64_t(i),b))is=b==s.base+ParamType;}}
#else
    is=true;
#endif
    if(!is){why="the parameter "+hex(P)+" is not a DSCatcherParameterBaseResource";return 0;}
    uint32_t size=0;if(!rd(s,d+0x14,size)||size<0xc0||size>ParamMax){why="the parameter's size "+std::to_string(size)+" is out of range";return 0;}
    return size;
}
std::string privateParam(std::vector<uint8_t>& b,const TrapOptions& o,double atLeast){
    if(b.size()<0xc0)return "too small";
    auto f=[&](uint64_t at){float v;std::memcpy(&v,b.data()+at,4);return v;};auto put=[&](uint64_t at,float v){std::memcpy(b.data()+at,&v,4);};
    std::ostringstream w;w.setf(std::ios::fixed);w.precision(0);
    if(o.life!=100){const float a=f(ParamMaxLife);
#ifndef MUTANT_BOSSOPT_LIFE
        put(ParamMaxLife,a*float(o.life)/100.f);
#endif
        w<<"life "<<o.life<<" %: MaxLife "<<a<<" -> "<<f(ParamMaxLife)<<"; ";}
    const float active=f(ParamActive);float want=o.encounter>0?float(o.encounter):active;
    if(atLeast>0&&want<atLeast)want=float(atLeast);
    if(want!=active){put(ParamActive,want);if(f(ParamMinSpawn)>want)put(ParamMinSpawn,want);w<<"abandon distance (ActiveAreaDistance) "<<active<<" -> "<<want<<" m; ";}
    if(o.weather>=0){b[ParamWeatherOff]=uint8_t(o.weather);w<<"weather "<<(o.weather?"off":"on")<<"; ";}
#ifndef MUTANT_BOSSOPT_EVENT_RAIN
    b[ParamSpawnAtEvent]=0;
#endif
    std::string r=w.str();return r.empty()?"as the kind's":r.substr(0,r.size()-2);
}
float titanScale(float scale,int life){return life>0?scale*100.f/float(life):scale;}
bool clampHeld(Kind k){
#ifndef MUTANT_BOSSAPI_GHOST_HOLD
    return k==Kind::Octopus||k==Kind::Quad||k==Kind::Ghost;
#else
    return k==Kind::Octopus||k==Kind::Quad;
#endif
}
double heldTerritory(double r,bool led){
#ifndef MUTANT_BOSSAPI_TERRITORY
    return std::max(r,led?LedTerritoryM:HeldTerritoryM);
#else
    (void)led;return r;
#endif
}
std::optional<Vec3> putBack(const Vec3& at,const Vec3& body,double radius){
    const double dx=body[0]-at[0],dy=body[1]-at[1],d=std::hypot(dx,dy);
    if(!std::isfinite(d)||!(radius>0)||d<=radius)return std::nullopt;
#ifndef MUTANT_BOSSAPI_PUT_BACK
    return Vec3{at[0]+dx*radius/d,at[1]+dy*radius/d,body[2]};
#else
    return Vec3{at[0],at[1],at[2]};
#endif
}
std::string Director::census()const{
    std::ostringstream o;
    for(size_t i=0;i<Kinds;++i){const Kind k=Kind(i);const auto& L=loads_[i];
        if(i>=2&&L.state==Load::None&&!alive(k)&&!queued(k))continue;   // the octopus and the quad only when used
        static const char* s[]={"none","loading","ready","unloading"};
        o<<"BOSSAPI "<<name(k)<<": load "<<s[L.state]<<(L.stale?" (the old world's)":"")<<" pool "<<L.pool<<", "<<alive(k)<<" alive, "<<queued(k)<<" queued"<<(L.state==Load::Ready?", room "+std::to_string(L.pool>alive(k)?L.pool-alive(k):0):std::string())<<(preUntil_[i]==UINT64_MAX?" (held by the spawn mode)":"")<<"\n";}
    for(const auto& [key,b]:bosses_)o<<"BOSSAPI "<<hex(key)<<" "<<name(b.kind)<<" "<<name(b.state)<<" at "<<where(b.at)<<" ("<<name(b.behaviour)<<")"
        <<(b.entity?" entity "+hex(b.entity):std::string())<<(b.why.empty()?std::string():": "+b.why)<<"\n";
    return o.str();
}

WhaleController whaleController(const discovery::Sampler& s,uint64_t entity,uint64_t own){
    WhaleController w;w.own=own;int32_t n=0;uint64_t array=0;
    if(!rd(s,entity+game::Entity::ComponentCount,n)||n<0||n>512||!rd(s,entity+game::Entity::Components,array)||(n&&!array)){w.why="the whale entity's components are unreadable";return w;}
    size_t found=0;
    for(int32_t i=0;i<n;++i){uint64_t c=0;
        if(!rd(s,array+8*uint64_t(i),c)||!c)continue;
        if(spawners::reflectedType(s,s.base,c)!=ControllerType)continue;
        uint64_t back=0;if(!rd(s,c+game::EntityComponent::Owner,back)||back!=entity)continue;   // the component's entity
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

uint64_t whaleComponent(const discovery::Sampler& s,uint64_t entity,std::string& why){
    int32_t n=0;uint64_t array=0;
    if(!rd(s,entity+game::Entity::ComponentCount,n)||n<0||n>512||!rd(s,entity+game::Entity::Components,array)||(n&&!array)){why="the whale entity's components are unreadable";return 0;}
    uint64_t found=0;size_t count=0;
    for(int32_t i=0;i<n;++i){uint64_t c=0;if(!rd(s,array+8*uint64_t(i),c)||!c)continue;
#ifndef MUTANT_BOSSAPI_ANCHOR_TYPE
        if(spawners::reflectedType(s,s.base,c)!=WhaleType)continue;
#endif
        uint64_t back=0;if(!rd(s,c+game::EntityComponent::Owner,back)||back!=entity)continue;++count;found=c;}
    if(count!=1){why=std::to_string(count)+" DSCatcherWhaleComponent(s) on the entity";return 0;}
    return found;
}
// The pinned code of the whale's hold (build 13300582) with the Xbox app's own bytes (docs/design/xbox.md): the whale
// component's OverridePosition case (the same compare, store and flag, the displacements moved) and the engine's notify
// sender (its entry compiled with other saved registers; mode 0 asks the message's own class for its RTTI before the
// component's handler, where the pinned build passes the message itself).
const codepins::Table& anchorTable(){
    static const codepins::Table t={
        {"override handler",OverrideHandler,{0x3d,0x54,0x0a,0x13,0x7e,0x0f,0x85,0x75,0x03,0x00,0x00,0x80,0x7a,0x18,0x00,0x74,0x55,0x48,0x8b,0x52,0x20},
#ifndef MUTANT_BOSSAPI_PIN_STEAM_BYTES
            {{"xbox",{0x3d,0x54,0x0a,0x13,0x7e,0x0f,0x85,-1,-1,-1,-1,0x80,0x7a,0x18,0x00,0x74,0x47,0x48,0x8b,0x52,0x20}}}
#endif
        },
        {"notify sender",SendNotify,{0x4c,0x8b,0xdc,0x53,0x55,0x57,0x48,0x83,0xec,0x50},
#ifndef MUTANT_BOSSAPI_PIN_STEAM_BYTES
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20}}}
#endif
        }};
    return t;
}
// The entity transform setter: the same body on the Xbox build (the store at +0xc8, the lock at +0x288), saved registers
// at other stack slots.
const codepins::Table& placeTable(){
    static const codepins::Table t={
        {"transform setter",SetTransform,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0x88,0x02,0x00,0x00},
#ifndef MUTANT_BOSSAPI_PIN_STEAM_BYTES
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0x88,0x02,0x00,0x00}}}
#endif
        }};
    return t;
}
std::string anchorPins(const discovery::Sampler& s){
#ifndef MUTANT_BOSSAPI_ANCHOR_PIN
    if(!mod::codepins::differs(s,anchorTable()[0]).empty())return "the whale's OverridePosition handler differs from build 13300582";
    if(!mod::codepins::differs(s,anchorTable()[1]).empty())return "the notify sender 0x235c990 differs";
    uint64_t vt0=0;if(!rd(s,s.base+NotifyVtable,vt0)||vt0!=s.base+NotifyType)return "the MsgDsNotify vtable differs";
#else
    (void)s;
#endif
    return {};
}
int whaleAnchored(const discovery::Sampler& s,uint64_t entity){std::string why;const auto w=whaleComponent(s,entity,why);uint8_t on=0;if(!w||!rd(s,w+WhaleOverrideOn,on))return -1;return on?1:0;}
std::string whaleAnchor(const discovery::Sampler& s,uint64_t entity,const Vec3& at,bool on,const std::function<void(uint64_t,NotifyMessage*)>& send){
    if(auto why=anchorPins(s);!why.empty())return why;
    std::string why;const auto w=whaleComponent(s,entity,why);if(!w)return why;
    for(double v:at)if(!std::isfinite(v)||std::fabs(v)>100000)return "the point is out of range";
    Transform t{};if(!s.readStrict(entity+game::Entity::Position,t.position,24)||!s.readStrict(entity+game::Entity::Rotation,t.basis,36))return "the entity's transform is unreadable";
    for(size_t i=0;i<3;++i)t.position[i]=at[i];
    NotifyMessage m;m.vtable=s.base+NotifyVtable;m.hash=OverridePosition;m.payload=on?1:0;m.transform=on?reinterpret_cast<uint64_t>(&t):0;
    send(entity,&m);
#ifndef MUTANT_BOSSAPI_ANCHOR_VERIFY
    if(!m.consumed)return "the whale did not take the message (+0x8 still 0)";
    uint8_t flag=2;if(!rd(s,w+WhaleOverrideOn,flag)||flag!=(on?1:0))return "W+0x158 reads "+std::to_string(flag)+" after the message";
    if(on){double xy[2]{};if(!s.readStrict(w+WhaleOverride,xy,16)||std::fabs(xy[0]-at[0])>0.01||std::fabs(xy[1]-at[1])>0.01)return "W+0xa0 does not read the point back";}
#endif
    return {};
}
std::string placeAt(const discovery::Sampler& s,uint64_t entity,const Vec3& at,const std::function<void(uint64_t,const Transform*)>& set){
#ifndef MUTANT_BOSSAPI_PLACE_PIN
    if(!mod::codepins::differs(s,placeTable()[0]).empty())return "the entity transform setter 0x22dff80 differs from build 13300582";
#endif
    for(double v:at)if(!std::isfinite(v)||std::fabs(v)>100000)return "the point is out of range";
    Transform t{};if(!s.readStrict(entity+game::Entity::Position,t.position,24)||!s.readStrict(entity+game::Entity::Rotation,t.basis,36))return "the entity's transform is unreadable";
    for(size_t i=0;i<3;++i)t.position[i]=at[i];
    set(entity,&t);
    double back[2]{};if(!s.readStrict(entity+game::Entity::Position,back,16)||std::fabs(back[0]-at[0])>0.01||std::fabs(back[1]-at[1])>0.01)return "the entity does not read the point back";
    return {};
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
            if((w[i]=="radius"||(w[i]=="hold"&&i+1<w.size()&&std::isdigit(static_cast<unsigned char>(w[i+1][0]))))&&i+1<w.size()){   // hold R / radius M
                if(w[i]=="hold")p.behaviour=Behaviour::Hold;
                p.radius=std::stod(w[i+1],&used);if(used!=w[i+1].size()||!(p.radius>0&&p.radius<=500))return std::nullopt;++i;}
            else if(w[i]=="hold")p.behaviour=Behaviour::Hold;else if(w[i]=="roam")p.behaviour=Behaviour::Roam;else if(w[i]=="toward")p.behaviour=Behaviour::Toward;
            else if(w[i]=="spread"&&i+1<w.size()){p.spread=std::stod(w[i+1],&used);if(used!=w[i+1].size()||!(p.spread>=0&&p.spread<=1000))return std::nullopt;++i;}
            else return std::nullopt;}
    }catch(const std::exception&){return std::nullopt;}
    if(!finite(p.at))return std::nullopt;
    return c;
}
namespace {
template<class T> bool rdv(const discovery::Sampler& s,uint64_t at,T& v){return at&&s.read(at,&v,sizeof v);}
std::string hexs(uint64_t v){std::ostringstream o;o<<"0x"<<std::hex<<v;return o.str();}
}
std::vector<CatcherSeen> catchersSeen(const discovery::Sampler& s){
    namespace mb=multiboss;std::vector<CatcherSeen> v;
    const auto list=census::Census::take(s,s.base);   // the actor census's one walk and bound (census.h)
    for(const auto& e:list.units()){const uint64_t u=e.address;uint64_t R=0,actors=0;uint8_t t=0xff;uint32_t pool=0;
        if(!u||e.kind!=census::Kind::Catcher||!rdv(s,u+mb::UnitResource,R)||!rdv(s,R+mb::ResourceType,t))continue;
        if(!rdv(s,u+mb::UnitPool,pool)||pool>64||!rdv(s,u+mb::UnitActors,actors)||!actors)continue;
        for(uint32_t k=0;k<pool;++k){uint64_t a=0;uint32_t id=0;if(rdv(s,actors+8*uint64_t(k),a)&&a&&rdv(s,a+game::GameActor::Id,id))v.push_back({t,id,a});}}
    return v;
}
uint64_t actorIn(const std::vector<CatcherSeen>& v,uint32_t id,uint8_t type){
    for(const auto& a:v)if(a.type==type&&(a.id&multiboss::NoActor)==(id&multiboss::NoActor))return a.actor;
    return 0;
}
uint64_t catcherActor(const discovery::Sampler& s,uint32_t id,uint8_t type){return actorIn(catchersSeen(s),id,type);}
QuadFrame readQuadFrame(const discovery::Sampler& s,uint64_t entity,uint32_t id,const Vec3& porter,uint64_t clamp){
    namespace mb=multiboss;QuadFrame f;f.clamp=clamp;for(int i=0;i<3;++i)f.porter[i]=porter[size_t(i)];
    if(entity&&s.readStrict(entity+game::Entity::Position,f.pos,24))f.entity=true;
    if(entity){int32_t n=0;uint64_t comps=0;
        if(rdv(s,entity+mb::EntityComponents,n)&&n>0&&n<=int32_t(mb::MaxComponents)&&rdv(s,entity+mb::EntityComponentArray,comps)&&comps)
            for(int32_t i=0;i<n;++i){uint64_t c=0;if(!rdv(s,comps+8*uint64_t(i),c)||!c)continue;
                if(spawners::reflectedType(s,s.base,c)!=QuadComponentType)continue;
                f.comp.resize(QuadComponentBytes/8);if(s.readStrict(c,f.comp.data(),QuadComponentBytes))f.component=true;else f.comp.clear();break;}}
    uint64_t C=0,array=0;int32_t records=0;
    if(rdv(s,s.base+mb::CatcherSlot,C)&&C&&rdv(s,C+mb::Records,records)&&records>0&&records<=int32_t(mb::MaxRecords)&&rdv(s,C+mb::RecordArray,array)&&array)
        for(int32_t i=0;i<records;++i){const uint64_t r=array+uint64_t(i)*mb::RecordSize;uint32_t rid=0;
            if(!rdv(s,r+mb::RecordId,rid)||(rid&mb::NoActor)!=(id&mb::NoActor))continue;
            f.rec.resize(mb::RecordSize/8);if(s.readStrict(r,f.rec.data(),mb::RecordSize))f.record=true;else f.rec.clear();break;}
    {const auto list=census::Census::take(s,s.base);   // census.h
        for(size_t i=0;i<list.units().size()&&!f.actor;++i){const uint64_t u=list.units()[i].address;uint64_t R=0,actors=0;uint8_t type=0xff;uint32_t pool=0;
            if(!u||list.units()[i].kind!=census::Kind::Catcher||!rdv(s,u+mb::UnitResource,R)||!rdv(s,R+mb::ResourceType,type)||type!=mb::Quad)continue;
            if(!rdv(s,u+mb::UnitPool,pool)||pool>64||!rdv(s,u+mb::UnitActors,actors)||!actors)continue;
            for(uint32_t k=0;k<pool;++k){uint64_t a=0;uint32_t aid=0;if(!rdv(s,actors+8*uint64_t(k),a)||!a||!rdv(s,a+game::GameActor::Id,aid)||(aid&mb::NoActor)!=(id&mb::NoActor))continue;
                if(s.readStrict(a+game::GameActor::Place,f.actorPos,24))f.actor=true;break;}}}
    return f;
}
std::vector<std::string> QuadTrace::step(const QuadFrame& f,uint64_t now){
    std::vector<std::string> out;if(done_)return out;
    if(!armed_){if(!f.entity)return out;armed_=true;start_=now;last_=f;
        out.push_back("QUADTRACE armed at "+where({f.pos[0],f.pos[1],f.pos[2]})+(f.component?", quad component found":", no quad component")+(f.record?", fight record found":", no fight record")+(f.actor?", actor found":", no actor")+"\n");return out;}
    ++frames_;
    const double d=std::hypot(f.pos[0]-last_.pos[0],f.pos[1]-last_.pos[1]);
    if(f.entity&&d>MoveM){++moves_;
        const bool clampMoved=f.clamp!=last_.clamp;if(clampMoved)++clampMoves_;
        const bool actorLed=f.actor&&std::hypot(f.actorPos[0]-f.pos[0],f.actorPos[1]-f.pos[1])<0.05;if(actorLed)++actorLed_;
        std::ostringstream o;o<<std::fixed<<std::setprecision(2);
        o<<"QUADTRACE +"<<(now-start_)<<" ms moved "<<d<<" m: "<<last_.pos[0]<<","<<last_.pos[1]<<","<<last_.pos[2]<<" -> "<<f.pos[0]<<","<<f.pos[1]<<","<<f.pos[2]
         <<" clamp "<<f.clamp<<(clampMoved?" (moved this frame)":"")<<" porter "<<std::hypot(f.pos[0]-f.porter[0],f.pos[1]-f.porter[1])<<" m";
        if(f.actor)o<<" actor+0x28 "<<f.actorPos[0]<<","<<f.actorPos[1]<<(actorLed?" (= entity)":"");
        unsigned shown=0;
        if(f.component&&last_.component&&f.comp.size()==last_.comp.size()){o<<"; component:";for(size_t i=0;i<f.comp.size();++i)if(f.comp[i]!=last_.comp[i]){++compHits_[i*8];if(shown++<10)o<<" +0x"<<std::hex<<i*8<<std::dec;}}
        shown=0;
        if(f.record&&last_.record&&f.rec.size()==last_.rec.size()){o<<"; record:";for(size_t i=0;i<f.rec.size();++i)if(f.rec[i]!=last_.rec[i]){++recHits_[i*8];if(shown++<8)o<<" +0x"<<std::hex<<i*8<<std::dec;}}
        if(lines_<MaxLines){++lines_;out.push_back(o.str()+"\n");}}
    last_=f;
    if(now-start_>=WindowMs){done_=true;out.push_back(verdict());}
    return out;
}
std::string QuadTrace::verdict() const{
    std::ostringstream o;o<<"QUADTRACE verdict: "<<frames_<<" frames, "<<moves_<<" moves over "<<MoveM<<" m, the clamp counted during "<<clampMoves_<<"; ";
    if(!moves_){o<<"it did not move in the window\n";return o.str();}
    if(clampMoves_*2>=moves_)o<<"the clamp sites saw its writes (the clamp's circle is wider than it moves, or it sits by its point); ";
    else o<<"its writer is outside both clamp sites (the mover's commit 0x23b5bfe, the setter 0x22dff80); ";
    if(actorLed_*2>=moves_)o<<"the actor's +0x28 equals the entity's place at each move: the actor's transform (0x22f8aa0 and its callers) drives it; ";
    auto top=[&](const std::map<uint64_t,unsigned>& h,const char* what){std::vector<std::pair<unsigned,uint64_t>> v;for(auto& [k,n]:h)v.push_back({n,k});
        std::sort(v.rbegin(),v.rend());o<<what<<" fields changing with the moves:";for(size_t i=0;i<v.size()&&i<6;++i)o<<" +0x"<<std::hex<<v[i].second<<std::dec<<" ("<<v[i].first<<")";o<<"; ";};
    top(compHits_,"quad component");top(recHits_,"fight record");
    o<<"\n";return o.str();
}
GhostFrame readGhostFrame(const discovery::Sampler& s,uint32_t id){
    namespace mb=multiboss;GhostFrame f;uint64_t C=0,array=0;
    if(!rdv(s,s.base+mb::CatcherSlot,C)||!C)return f;
    rdv(s,C+mb::Records,f.records);rdv(s,C+mb::Running,f.running);rdv(s,C+ManagerFlag,f.managerFlag);
    if(f.records>0&&f.records<=int32_t(mb::MaxRecords)&&rdv(s,C+mb::RecordArray,array)&&array)
        for(int32_t i=0;i<f.records;++i){const uint64_t r=array+uint64_t(i)*mb::RecordSize;uint32_t rid=0;
            if(!rdv(s,r+mb::RecordId,rid)||(rid&mb::NoActor)!=(id&mb::NoActor))continue;
            uint64_t weak=0;f.record=true;rdv(s,r+mb::RecordEntity,weak);f.entity=weak?weak-game::WeakPtrRTTITarget::Bias:0;rdv(s,r+mb::RecordTerritory,f.territory);
            rdv(s,r+mb::RecordEnded,f.ended);rdv(s,r+mb::RecordSlot,f.slot);rdv(s,r+mb::RecordPercent,f.percent);
            if(f.territory)rdv(s,f.territory+game::DSCatcherTerritoryLocator::Scene,f.scene);
            break;}
    if(f.entity){int32_t n=0;uint64_t comps=0;
        if(rdv(s,f.entity+mb::EntityComponents,n)&&n>0&&n<=int32_t(mb::MaxComponents)&&rdv(s,f.entity+mb::EntityComponentArray,comps)&&comps)
            for(int32_t i=0;i<n;++i){uint64_t c=0,vt=0,owner=0;
                if(!rdv(s,comps+8*uint64_t(i),c)||!rdv(s,c,vt)||vt!=s.base+game::DSCatcherBaseComponent::Vtable||!rdv(s,c+mb::ComponentEntity,owner)||owner!=f.entity)continue;
                f.component=true;rdv(s,c+game::DSCatcherBaseComponent::Fight,f.componentFight);rdv(s,c+game::DSCatcherBaseComponent::Id,f.componentId);rdv(s,c+game::DSCatcherBaseComponent::TimerDone,f.timerDone);
                rdv(s,c+game::DSCatcherBaseComponent::EndSent,f.endSent);rdv(s,c+game::DSCatcherBaseComponent::Annihilation,f.timer);break;}}
    // The ghost unit (the one catcher unit whose resource's type byte is 4): its first actor and that actor's entity slot.
    const auto list=census::Census::take(s,s.base);   // census.h
    for(const auto& e:list.units()){const uint64_t u=e.address;uint64_t R=0,actors=0;uint8_t type=0xff;
            if(!u||e.kind!=census::Kind::Catcher||!rdv(s,u+mb::UnitResource,R)||!rdv(s,R+mb::ResourceType,type)||type!=mb::Ghost)continue;
            if(rdv(s,u+mb::UnitActors,actors)&&actors&&rdv(s,actors,f.actor)&&f.actor){rdv(s,f.actor+mb::ActorLive,f.actorLive);rdv(s,f.actor+ActorFlags,f.actorFlags);}
            int32_t slots=0;uint64_t sa=0;uint8_t st=0;
            if(rdv(s,u+mb::UnitSlots,slots)&&slots>0&&rdv(s,u+mb::UnitSlotArray,sa)&&sa&&rdv(s,sa+mb::SlotState,st))f.slotState=st;
            break;}
    return f;
}
std::vector<std::string> GhostTrace::step(const GhostFrame& f,uint64_t now){
    std::vector<std::string> out;
    if(done_)return out;
    auto say=[&](const std::string& t){if(lines_<MaxLines){++lines_;out.push_back("GHOSTTRACE "+t+"\n");}};
    if(!armed_){
        if(!f.record||!f.entity)return out;
        armed_=true;start_=now;last_=f;
        std::ostringstream o;o<<"entity "<<hexs(f.entity)<<" appeared: record ended "<<int(f.ended)<<", territory "<<hexs(f.territory)<<" (scene record "<<hexs(f.scene)
            <<"), records "<<f.records<<", component "<<(f.component?"found":"not found")<<" (+0x50 "<<hexs(f.componentFight)<<", +0x58 "<<hexs(f.componentId)
            <<", +0x265 "<<int(f.timerDone)<<", +0x274 "<<int(f.endSent)<<", +0x290 "<<f.timer<<"), actor "<<hexs(f.actor)<<" live "<<int(f.actorLive)
            <<" flags "<<hexs(f.actorFlags)<<", slot state "<<f.slotState<<", C+0x2cc "<<int(f.managerFlag);
        say(o.str());return out;}
    ++frames_;
    const uint64_t ms=now-start_;std::ostringstream o;bool any=false;
    auto diff=[&](const char* what,auto a,auto b){if(a==b)return;o<<(any?", ":"")<<what<<" "<<a<<" -> "<<b;any=true;};
    auto diffh=[&](const char* what,uint64_t a,uint64_t b){if(a==b)return;o<<(any?", ":"")<<what<<" "<<hexs(a)<<" -> "<<hexs(b);any=true;};
    diff("record",last_.record,f.record);diffh("entity",last_.entity,f.entity);diff("ended",int(last_.ended),int(f.ended));diffh("territory",last_.territory,f.territory);
    diffh("scene record",last_.scene,f.scene);diff("records",last_.records,f.records);diff("C+0xa0",last_.running,f.running);diff("C+0x2cc",int(last_.managerFlag),int(f.managerFlag));
    diff("component",last_.component,f.component);diffh("+0x50",last_.componentFight,f.componentFight);diffh("+0x58",last_.componentId,f.componentId);
    diff("+0x265",int(last_.timerDone),int(f.timerDone));diff("+0x274",int(last_.endSent),int(f.endSent));
    diff("actor live",int(last_.actorLive),int(f.actorLive));diffh("actor flags",last_.actorFlags,f.actorFlags);diff("slot state",last_.slotState,f.slotState);
    if(f.timer<last_.timer-0.25f||f.timer>last_.timer)diff("+0x290",last_.timer,f.timer);
    // What each end path leaves (read before the record goes, or with it).
    if(f.ended)sawEnded_=true;
    if(f.component&&f.endSent)endSent_=true;
    if(f.component&&f.timerDone)timerDone_=true;
    if(f.managerFlag&&!last_.managerFlag)managerFlag_=true;
    if(last_.component&&last_.componentId&&(!f.component||!f.componentId)&&f.record&&!f.ended)entityFirst_=true;   // the entity's exit, the record still running
    if(last_.componentId&&f.component&&!f.componentId)idZeroed_=true;
    if(last_.actorLive&&!f.actorLive)actorDead_=true;
    if(last_.slotState>=2&&(f.slotState==5||f.slotState==0))slotBack_=true;
    if(any&&f.timer!=last_.timer)o<<" (+0x290 "<<f.timer<<")";
    if(any){std::ostringstream h;h<<"frame "<<frames_<<" +"<<ms<<" ms: "<<o.str();say(h.str());}
    if(!f.record&&!gone_){gone_=true;goneAt_=now;std::ostringstream g;g<<"record gone at +"<<ms<<" ms (frame "<<frames_<<", records "<<f.records<<")";say(g.str());}
    last_=f;
    if((gone_&&now-goneAt_>=AfterMs)||(!gone_&&ms>=WindowMs)){done_=true;say(gone_?"verdict: "+verdict():"the record still runs after "+std::to_string(WindowMs)+" ms: trace ended");}
    return out;
}
std::string GhostTrace::verdict() const {
#ifndef MUTANT_BOSSAPI_TRACE_VERDICT
    if(endSent_&&timerDone_)return "the catcher component's update ended it: its timer +0x290 ran out (0x2a56d30 at 0x2a57de0; +0x265, C+0x2cc"+std::string(managerFlag_?" seen":"")+" and +0x274 set)";
#endif
    if(endSent_)return "a catcher component message ended it (+0x274 set): 0x2a287e0 (message 0x4c61410) or 0x2a2c860 (message 0x4c60f70, 0x503b6505)";
    if(entityFirst_||idZeroed_)return std::string("the entity went first: the component's exit (0x2a51370, message 0x4b032a0) ended the record")
        +(slotBack_?"; the unit gave the actor's entity slot back (0x2a85f30, state 5)":"")+(actorDead_?"; the actor was released":"");
    if(actorDead_)return "the actor went: its vt[+0xb0] (0x2a27e80, its unit destroyed) or vt[+0xc8] (0x29ff390) ended the record, the component untouched";
    if(sawEnded_)return "+0xf0 set with no component trace: the actor's vt[+0xb0] (0x2a27e80) or vt[+0xc8] (0x29ff390)";
    return "the record went between two frames with no trace read (no +0xf0, +0x274, +0x58 or actor change seen)";
}
void PlacedSpheres::mark(const Vec3& c,uint64_t now){
    for(auto& [at,when]:marks_)if(std::hypot(at[0]-c[0],at[1]-c[1])<=SphereNear){at=c;when=now;return;}
    marks_.push_back({c,now});
}
std::vector<Vec3> PlacedSpheres::centres(uint64_t now){
#ifndef MUTANT_BOSSAPI_SPHERE_FOREVER
    marks_.erase(std::remove_if(marks_.begin(),marks_.end(),[&](const auto& m){return now>m.second+SphereKeepMs;}),marks_.end());
#endif
    std::vector<Vec3> out;for(const auto& m:marks_)out.push_back(m.first);return out;
}
size_t removeSpheresAt(const discovery::Sampler& s,const std::vector<Vec3>& centres,const std::function<void(uint64_t,const void*,size_t)>& poke){
    namespace sp=spawners;
    if(centres.empty()||!poke)return 0;
    uint64_t C=0,data=0;int32_t n=0;
    if(!rdv(s,s.base+game::DSCatcherManager::Slot,C)||!C||!rdv(s,C+game::DSCatcherManager::ClearedCount,n)||n<=0||n>256||!rdv(s,C+game::DSCatcherManager::Cleared,data)||!data)return 0;
    const auto now=sp::clearedSpheres(s,s.base);
    if(now.size()!=size_t(n))return 0;   // unread entries: the list is left alone
    std::vector<sp::Sphere> keep;
    for(const auto& v:now){
        bool ours=false;
        for(const auto& c:centres)ours=ours||std::hypot(double(v[0])-c[0],double(v[1])-c[1])<=SphereNear;
#ifdef MUTANT_BOSSAPI_SPHERE_ANY
        ours=true;
#endif
        if(!ours)keep.push_back(v);}
    if(keep.size()==now.size())return 0;
    for(size_t i=0;i<keep.size();++i)poke(data+16*i,keep[i].data(),16);
    const int32_t k=int32_t(keep.size());poke(C+game::DSCatcherManager::ClearedCount,&k,4);
    return now.size()-keep.size();
}
std::vector<std::string> SceneFog::step(const std::vector<uint64_t>& params,const std::function<bool(uint64_t,uint8_t&)>& read,const std::function<void(uint64_t,uint8_t)>& write){
    std::vector<std::string> out;
    // Put back what no placed fight uses now (or everything when on again): only a byte that still reads 1.
    for(auto it=set_.begin();it!=set_.end();){
        const bool used=off_&&std::find(params.begin(),params.end(),*it)!=params.end();
#ifdef MUTANT_BOSSAPI_FOG_KEEP
        ++it;continue;
#endif
        if(used){++it;continue;}
        uint8_t v=0;
        if(read(*it+ParameterNoWeather,v)&&v==1){write(*it+ParameterNoWeather,0);out.push_back("BOSSAPI scenefog: parameter "+hex(*it)+" has its own weather again (+0xb7 0)\n");}
        it=set_.erase(it);}
    if(!off_)return out;
    for(uint64_t p:params){
        if(!p||std::find(set_.begin(),set_.end(),p)!=set_.end())continue;
        uint8_t v=0xff;if(!read(p+ParameterNoWeather,v))continue;
#ifndef MUTANT_BOSSAPI_FOG_ANY
        if(v!=0)continue;   // set already (the game's own choice): left alone, never put back by us
#endif
        write(p+ParameterNoWeather,1);uint8_t back=0;
        if(read(p+ParameterNoWeather,back)&&back==1){set_.push_back(p);out.push_back("BOSSAPI scenefog: parameter "+hex(p)+" weather control off (+0xb7 1, read back): its fights renew no rain\n");}}
    return out;
}
bool ParamPatch::set(uint64_t at,uint32_t value,const Read& read,const Write& write){
    for(const auto& x:saved_)if(x.at==at)return false;
    uint32_t was=0;if(!read(at,was))return false;
    saved_.push_back({at,was,value});if(was!=value)write(at,value);return true;
}
size_t ParamPatch::keep(const std::vector<uint64_t>& ats,const Read& read,const Write& write){
    size_t n=0;
    for(auto it=saved_.begin();it!=saved_.end();){
        if(std::find(ats.begin(),ats.end(),it->at)!=ats.end()){++it;continue;}
        uint32_t now=0;
#ifndef MUTANT_BOSSAPI_PATCH_BLIND
        if(read(it->at,now)&&now==it->now)
#endif
            write(it->at,it->was);
        ++n;it=saved_.erase(it);}
    return n;
}
std::vector<std::pair<uint64_t,uint32_t>> quadNoReinforce(uint64_t p,const std::function<bool(uint64_t,uint64_t&)>& readPointer){
    std::vector<std::pair<uint64_t,uint32_t>> v;if(!p)return v;
    v.push_back({p+AppearingCount,1});
    for(size_t i=0;i<Difficulties;++i){uint64_t d=0;if(readPointer(p+DifficultyFirst+8*i,d)&&d)v.push_back({d+QuadAdditional,0});}
    return v;
}
MercyStep mercyStep(bool wanted,bool original,bool patched,bool ours,bool godmodeOn){
    if(wanted)return original?MercyStep::Patch:MercyStep::None;
#ifndef MUTANT_BOSSAPI_MERCY_GOD
    if(godmodeOn)return MercyStep::None;   // godmode's patch: its own to put back
#endif
    return ours&&patched?MercyStep::Restore:MercyStep::None;
}
}
