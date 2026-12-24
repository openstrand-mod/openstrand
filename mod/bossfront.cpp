// The catcher bosses' Director across a hot reload (bossfront.h), and the Director's save/restore (bossapi.h).
#include "bossfront.h"
#include "modfeat_abi.h"
#include <stdexcept>
namespace mod::bossapi {
namespace {
namespace w=mod::spawnreg::wire;
constexpr uint32_t Magic=0x31524944;   // "DIR1": a Director's state
void putV(w::Out& o,const Vec3& v){for(double x:v)o.f64(x);}
Vec3 getV(w::In& i){Vec3 v{};for(auto& x:v)x=i.f64();return v;}
void putOpts(w::Out& o,const TrapOptions& t){o.u32(uint32_t(t.life));o.u32(uint32_t(t.encounter));o.u32(uint32_t(t.weather));o.u32(uint32_t(t.engage));
    o.u32(uint32_t(t.dive));o.u32(uint32_t(t.fly));o.u8(t.calm);o.u8(t.led);}
TrapOptions getOpts(w::In& i){TrapOptions t;t.life=int(i.u32());t.encounter=int(i.u32());t.weather=int(i.u32());t.engage=int(i.u32());
    t.dive=int(i.u32());t.fly=int(i.u32());t.calm=i.u8()!=0;t.led=i.u8()!=0;return t;}
void putRoute(w::Out& o,const std::vector<Vec3>& r){o.u32(uint32_t(r.size()));for(const auto& v:r)putV(o,v);}
std::vector<Vec3> getRoute(w::In& i){std::vector<Vec3> r;const uint32_t n=i.count(4096);for(uint32_t k=0;k<n&&i.ok;++k)r.push_back(getV(i));return r;}
}
void putPlacement(w::Out& o,const Placement& p){
    o.u8(uint8_t(p.kind));putV(o,p.at);o.u8(uint8_t(p.behaviour));o.u32(p.count);o.f64(p.spread);o.f64(p.radius);putOpts(o,p.opts);
    putRoute(o,p.route);o.u8(p.follow);o.u8(p.routeMode);}
bool getPlacement(w::In& i,Placement& p){
    p=Placement{};const uint8_t k=i.u8();if(k>=Kinds)i.ok=false;p.kind=Kind(k);p.at=getV(i);
    const uint8_t b=i.u8();if(b>2)i.ok=false;p.behaviour=Behaviour(b);p.count=i.u32();p.spread=i.f64();p.radius=i.f64();p.opts=getOpts(i);
    p.route=getRoute(i);p.follow=i.u8()!=0;p.routeMode=i.u8();return i.ok;}
void putLook(w::Out& o,const Look& l){o.u8(l.loaded);o.u64(l.porter);o.u64(l.manager);o.u8(l.gameOver);o.u8(l.loading);o.u8(l.porterKnown);putV(o,l.porterAt);}
bool getLook(w::In& i,Look& l){l=Look{};l.loaded=i.u8()!=0;l.porter=i.u64();l.manager=i.u64();l.gameOver=i.u8()!=0;l.loading=i.u8()!=0;l.porterKnown=i.u8()!=0;l.porterAt=getV(i);return i.ok;}
std::string Director::save()const{
    w::Out o;o.u32(Magic);
    o.u32(uint32_t(bosses_.size()));
    for(const auto& [key,b]:bosses_){
        o.u32(b.key);o.u8(uint8_t(b.kind));o.u8(uint8_t(b.behaviour));putV(o,b.at);o.u8(uint8_t(b.state));o.str(b.why);
        o.u64(b.since);o.u64(b.entity);o.u64(b.releasing);o.u64(b.anchorAt);o.u8(b.fixed);o.u8(b.ended);o.u8(b.anchored);o.u32(b.rearms);o.f64(b.radius);
        o.u64(b.asked);putRoute(o,b.route);o.u8(b.follow);o.u8(b.routeMode);putOpts(o,b.opts);}
    for(const auto& l:loads_){o.u8(uint8_t(l.state));o.u32(l.pool);o.u64(l.since);o.u64(l.retry);o.u64(l.idle);o.u8(l.stale);}
    for(auto t:preUntil_)o.u64(t);
    o.u8(dropIdle_);o.u32(next_);o.u64(porter_);o.u64(manager_);o.u64(settled_);o.u64(now_);o.u8(seen_);o.u8(between_);
    o.u32(poolHeadroom);o.u64(lingerMs);
    return o.take();
}
bool Director::restore(const std::string& bytes,std::string& why){
    w::In i(bytes);
    if(i.u32()!=Magic){why="not a boss Director's state";return false;}
    std::map<uint32_t,Boss> bosses;std::array<Load,Kinds> loads{};std::array<uint64_t,Kinds> pre{};
    const uint32_t n=i.count(1u<<16);
    for(uint32_t k=0;k<n&&i.ok;++k){Boss b;b.key=i.u32();
        const uint8_t kind=i.u8();if(kind>=Kinds)i.ok=false;b.kind=Kind(kind);const uint8_t be=i.u8();if(be>2)i.ok=false;b.behaviour=Behaviour(be);
        b.at=getV(i);const uint8_t s=i.u8();if(s>uint8_t(State::Refused))i.ok=false;b.state=State(s);b.why=i.str(1<<16);
        b.since=i.u64();b.entity=i.u64();b.releasing=i.u64();b.anchorAt=i.u64();b.fixed=i.u8()!=0;b.ended=i.u8()!=0;b.anchored=i.u8()!=0;
        b.rearms=i.u32();b.radius=i.f64();
#ifndef MUTANT_BOSSFRONT_ASKED_LOST
        b.asked=i.u64();
#else
        i.u64();   // the mutant: when a boss's release was asked is lost across a reload
#endif
        b.route=getRoute(i);b.follow=i.u8()!=0;b.routeMode=i.u8();b.opts=getOpts(i);
        if(bosses.count(b.key))i.ok=false;bosses[b.key]=b;}
    for(auto& l:loads){const uint8_t s=i.u8();if(s>uint8_t(Load::Unloading))i.ok=false;l.state=Load::S(s);l.pool=i.u32();l.since=i.u64();l.retry=i.u64();l.idle=i.u64();l.stale=i.u8()!=0;}
    for(auto& t:pre)t=i.u64();
    const bool dropIdle=i.u8()!=0;const uint32_t next=i.u32();const uint64_t porter=i.u64(),manager=i.u64(),settled=i.u64(),now=i.u64();
    const bool seen=i.u8()!=0,between=i.u8()!=0;const uint32_t head=i.u32();const uint64_t linger=i.u64();
    if(!i.done()){why="a boss Director's state that does not read (cut short, or another layout)";return false;}
    bosses_=std::move(bosses);loads_=loads;preUntil_=pre;dropIdle_=dropIdle;next_=next;porter_=porter;manager_=manager;settled_=settled;now_=now;
    seen_=seen;between_=between;poolHeadroom=head;lingerMs=linger;
    return true;
}
}
namespace mod::bossfront {
namespace w=mod::spawnreg::wire;
namespace {
std::string answer(bool failed,const std::string& error,const std::string& results,const std::string& state){
    w::Out o;o.u8(failed);o.str(error);o.str(results);o.str(state);return o.take();}
size_t live(const ba::Director& d){size_t n=0;for(const auto& [k,b]:d.bosses())n+=b.state!=ba::State::Gone&&b.state!=ba::State::Refused;return n;}
}
std::string encode(const Request& r){w::Out o;o.u8(r.kind);o.u32(r.pool);o.u32(r.key);for(double v:r.at)o.f64(v);o.u8(r.behaviour);o.u8(r.on);o.str(r.why);return o.take();}
bool decode(const std::string& b,Request& r){
    w::In i(b);r=Request{};r.kind=i.u8();r.pool=i.u32();r.key=i.u32();for(auto& v:r.at)v=i.f64();r.behaviour=i.u8();r.on=i.u8();r.why=i.str(1<<16);
    return i.done()&&r.kind<ba::Kinds&&r.behaviour<=2;}
std::string encode(const Reply& r){w::Out o;o.u8(uint8_t(r.result));o.u64(r.value);o.str(r.text);return o.take();}
bool decode(const std::string& b,Reply& r){w::In i(b);r=Reply{};const uint8_t x=i.u8();if(x>uint8_t(ba::Result::Refused))i.ok=false;r.result=ba::Result(x);r.value=i.u64();r.text=i.str(1<<16);return i.done();}
uint32_t execHas(const ba::Exec& x){
    auto bit=[](bool on,uint32_t v){return on?v:0u;};
    return bit(bool(x.load),1u<<MODFEAT_BOSS_LOAD)|bit(bool(x.loaded),1u<<MODFEAT_BOSS_LOADED)|bit(bool(x.unload),1u<<MODFEAT_BOSS_UNLOAD)|
        bit(bool(x.spawn),1u<<MODFEAT_BOSS_SPAWN)|bit(bool(x.entity),1u<<MODFEAT_BOSS_ENTITY)|bit(bool(x.fighting),1u<<MODFEAT_BOSS_FIGHTING)|
        bit(bool(x.end),1u<<MODFEAT_BOSS_END)|bit(bool(x.whaleFix),1u<<MODFEAT_BOSS_WHALEFIX)|bit(bool(x.anchor),1u<<MODFEAT_BOSS_ANCHOR)|
        bit(bool(x.anchored),1u<<MODFEAT_BOSS_ANCHORED);
}
int serveExec(const ba::Exec* x,uint32_t op,const std::string& in,std::string& out){
    out.clear();
    if(!x)return 0;
    Request q;if(!decode(in,q))return 0;
    Reply y;std::string why=q.why;const auto k=ba::Kind(q.kind);
    switch(op){
        case MODFEAT_BOSS_LOAD:if(!x->load)return 0;y.result=x->load(k,q.pool,why);break;
        case MODFEAT_BOSS_LOADED:if(!x->loaded)return 0;y.result=x->loaded(k,why);break;
        case MODFEAT_BOSS_UNLOAD:if(!x->unload)return 0;y.result=x->unload(k,why);break;
        case MODFEAT_BOSS_SPAWN:if(!x->spawn)return 0;y.result=x->spawn(q.key,k,q.at,ba::Behaviour(q.behaviour),why);break;
        case MODFEAT_BOSS_ENTITY:if(!x->entity)return 0;y.value=x->entity(q.key);break;
        case MODFEAT_BOSS_FIGHTING:if(!x->fighting)return 0;y.value=x->fighting(q.key)?1:0;break;
        case MODFEAT_BOSS_END:if(!x->end)return 0;y.result=x->end(q.key,why);break;
        case MODFEAT_BOSS_WHALEFIX:if(!x->whaleFix)return 0;why=x->whaleFix(q.key);break;
        case MODFEAT_BOSS_ANCHOR:if(!x->anchor)return 0;y.result=x->anchor(q.key,q.at,q.on!=0,why);break;
        case MODFEAT_BOSS_ANCHORED:if(!x->anchored)return 0;y.value=uint64_t(int64_t(x->anchored(q.key)));break;
        default:return 0;}
    y.text=why;out=encode(y);return 1;
}
void Front::beforeChange(const std::function<bool(const std::string&)>& park){
    parked_=false;
    if(lent_)return;
#ifndef MUTANT_BOSSFRONT_LEND_NOTHING
    parked_=park(local_.save());
#else
    (void)park;
#endif
}
std::string Front::afterChange(const std::optional<std::string>& left,bool running,Call call){
    const bool wasLent=lent_;const bool parked=parked_;parked_=false;
    if(left){
        std::string why;lent_=false;call_=nullptr;
        if(!local_.restore(*left,why))return "BOSSAPI the parked Director did not read ("+why+"): the resident runs on its own copy\n";
        if(!wasLent)return "";
        return "BOSSAPI the resident runs the Director again ("+std::to_string(live(local_))+" live boss(es))\n";}
    if(running&&(parked||wasLent)){
        std::string out;
        if(call&&call("bossapi.holds","",out)==1){
            lent_=true;call_=std::move(call);
            if(wasLent)return "";
            return "BOSSAPI the Director is lent to the feature module ("+std::to_string(live(local_))+" live boss(es))\n";}}
    lent_=false;call_=nullptr;
    if(wasLent)return "BOSSAPI the feature module left no Director state the resident reads: the resident runs on its own copy ("+std::to_string(live(local_))+" live boss(es))\n";
    if(parked&&running)return "BOSSAPI the feature module did not take the Director: the resident runs it ("+std::to_string(live(local_))+" live boss(es))\n";
    return "";
}
void Front::restored(const std::string& state){
    std::string why;
#ifndef MUTANT_BOSSFRONT_STALE
    if(lent_&&!state.empty()&&!local_.restore(state,why)&&note)note("BOSSAPI the feature module's Director state does not read: "+why+"\n");
#else
    (void)state;
#endif
}
bool Front::remote(const std::string& service,const std::string& args,std::string& results,std::string& error){
    std::string out;const int r=call_?call_(service,args,out):0;
    error.clear();results.clear();
    auto fail=[&](const std::string& e){error=e;if(note&&e!=told_)note("BOSSAPI "+e+"\n");told_=e;return false;};
    if(r==0||out.empty())return fail("the feature module did not answer "+service);
    w::In i(out);const bool failed=i.u8()!=0;const std::string e=i.str(1<<16);results=i.str();const std::string state=i.str();
    if(!i.done())return fail("the feature module's answer to "+service+" does not read");
    std::string why;
#ifndef MUTANT_BOSSFRONT_STALE
    if(!state.empty()&&!local_.restore(state,why))return fail("the feature module's Director state does not read: "+why);
#endif
    told_.clear();
    if(failed)throw std::runtime_error(e);
    return true;
}
std::vector<uint32_t> Front::place(const ba::Placement& p,std::string& why){
    if(!lent_)return local_.place(p,why);
    w::Out a;ba::putPlacement(a,p);a.str(why);std::string res,err;
    if(!remote("bossapi.place",a.bytes(),res,err)){why=err;return {};}
    w::In i(res);std::vector<uint32_t> keys;const uint32_t n=i.count(4096);for(uint32_t k=0;k<n&&i.ok;++k)keys.push_back(i.u32());why=i.str(1<<16);
    return i.ok?keys:std::vector<uint32_t>{};
}
bool Front::release(uint32_t key,std::string& why){
    if(!lent_)return local_.release(key,why);
    w::Out a;a.u32(key);a.str(why);std::string res,err;
    if(!remote("bossapi.release",a.bytes(),res,err)){why=err;return false;}
    w::In i(res);const bool ok=i.u8()!=0;why=i.str(1<<16);return i.ok&&ok;
}
size_t Front::releaseAll(){
    if(!lent_)return local_.releaseAll();
    std::string res,err;if(!remote("bossapi.releaseall","",res,err))return 0;
    w::In i(res);return size_t(i.u64());
}
void Front::step(const ba::Look& look,const ba::Exec& x,uint64_t now){
    if(!lent_){local_.step(look,x,now);return;}
    w::Out a;ba::putLook(a,look);a.u64(now);a.u32(execHas(x));std::string res,err;
    struct During{const ba::Exec*& p;During(const ba::Exec*& q,const ba::Exec& x):p(q){p=&x;}~During(){p=nullptr;}} during(exec_,x);
    remote("bossapi.step",a.bytes(),res,err);
}
std::string Front::census(){
    if(!lent_)return local_.census();
    std::string res,err;if(!remote("bossapi.census","",res,err))return "BOSSAPI "+err+"\n";
    w::In i(res);return i.str();
}
void Front::preload(ba::Kind k,uint64_t now){
    if(!lent_){local_.preload(k,now);return;}
    w::Out a;a.u8(uint8_t(k));a.u64(now);std::string res,err;remote("bossapi.preload",a.bytes(),res,err);
}
void Front::hold(ba::Kind k){
    if(!lent_){local_.hold(k);return;}
    w::Out a;a.u8(uint8_t(k));std::string res,err;remote("bossapi.hold",a.bytes(),res,err);
}
void Front::releaseHolds(){
    if(!lent_){local_.releaseHolds();return;}
    std::string res,err;remote("bossapi.releaseholds","",res,err);
}
void Front::poolHeadroom(uint32_t n){
    local_.poolHeadroom=n;
    if(!lent_)return;
    w::Out a;a.u32(n);std::string res,err;remote("bossapi.poolheadroom",a.bytes(),res,err);
}

bool Held::take(const std::string& state,Host h,std::string& why){
    drop();host_=std::move(h);
    ba::Director d;
    if(!d.restore(state,why))return false;
    director_=std::move(d);holds_=true;return true;
}
int Held::serve(const std::string& service,const std::string& in,std::string& out){
    out.clear();
    if(!holds_||service.rfind("bossapi.",0)!=0)return 0;
    const std::string s=service.substr(8);
    w::In i(in);w::Out res;bool changes=true;
    try{
        if(s=="place"){ba::Placement p;if(!ba::getPlacement(i,p))return 0;std::string why=i.str(1<<16);if(!i.done())return 0;
            const auto keys=director_.place(p,why);res.u32(uint32_t(keys.size()));for(auto k:keys)res.u32(k);res.str(why);}
        else if(s=="release"){const uint32_t key=i.u32();std::string why=i.str(1<<16);if(!i.done())return 0;const bool ok=director_.release(key,why);res.u8(ok);res.str(why);}
        else if(s=="releaseall"){if(!i.done())return 0;res.u64(director_.releaseAll());}
        else if(s=="step"){ba::Look l;if(!ba::getLook(i,l))return 0;const uint64_t now=i.u64();const uint32_t has=i.u32();if(!i.done())return 0;
            // The resident's Exec, each function it has, one call through the host each.
            ba::Exec x;
            auto ask=[this](uint32_t op,const Request& q,Reply& y){
                std::string o;const int r=host_.exec?host_.exec(op,encode(q),o):0;
                if(r<0)throw std::runtime_error(o);
                if(r==0||!decode(o,y))throw std::runtime_error("the resident refused an Exec call");};
            x.log=[this](const std::string& row){if(host_.log)host_.log(row);};
            if(has&(1u<<MODFEAT_BOSS_LOAD))x.load=[ask](ba::Kind k,uint32_t pool,std::string& why){Request q;q.kind=uint8_t(k);q.pool=pool;q.why=why;Reply y;ask(MODFEAT_BOSS_LOAD,q,y);why=y.text;return y.result;};
            if(has&(1u<<MODFEAT_BOSS_LOADED))x.loaded=[ask](ba::Kind k,std::string& why){Request q;q.kind=uint8_t(k);q.why=why;Reply y;ask(MODFEAT_BOSS_LOADED,q,y);why=y.text;return y.result;};
            if(has&(1u<<MODFEAT_BOSS_UNLOAD))x.unload=[ask](ba::Kind k,std::string& why){Request q;q.kind=uint8_t(k);q.why=why;Reply y;ask(MODFEAT_BOSS_UNLOAD,q,y);why=y.text;return y.result;};
            if(has&(1u<<MODFEAT_BOSS_SPAWN))x.spawn=[ask](uint32_t key,ba::Kind k,const ba::Vec3& at,ba::Behaviour b,std::string& why){
                Request q;q.key=key;q.kind=uint8_t(k);q.at=at;q.behaviour=uint8_t(b);q.why=why;Reply y;ask(MODFEAT_BOSS_SPAWN,q,y);why=y.text;return y.result;};
            if(has&(1u<<MODFEAT_BOSS_ENTITY))x.entity=[ask](uint32_t key){Request q;q.key=key;Reply y;ask(MODFEAT_BOSS_ENTITY,q,y);return y.value;};
            if(has&(1u<<MODFEAT_BOSS_FIGHTING))x.fighting=[ask](uint32_t key){Request q;q.key=key;Reply y;ask(MODFEAT_BOSS_FIGHTING,q,y);return y.value!=0;};
            if(has&(1u<<MODFEAT_BOSS_END))x.end=[ask](uint32_t key,std::string& why){Request q;q.key=key;q.why=why;Reply y;ask(MODFEAT_BOSS_END,q,y);why=y.text;return y.result;};
            if(has&(1u<<MODFEAT_BOSS_WHALEFIX))x.whaleFix=[ask](uint32_t key){Request q;q.key=key;Reply y;ask(MODFEAT_BOSS_WHALEFIX,q,y);return y.text;};
            if(has&(1u<<MODFEAT_BOSS_ANCHOR))x.anchor=[ask](uint32_t key,const ba::Vec3& at,bool on,std::string& why){
                Request q;q.key=key;q.at=at;q.on=on;q.why=why;Reply y;ask(MODFEAT_BOSS_ANCHOR,q,y);why=y.text;return y.result;};
            if(has&(1u<<MODFEAT_BOSS_ANCHORED))x.anchored=[ask](uint32_t key){Request q;q.key=key;Reply y;ask(MODFEAT_BOSS_ANCHORED,q,y);return int(int64_t(y.value));};
            director_.step(l,x,now);}
        else if(s=="census"){if(!i.done())return 0;changes=false;res.str(director_.census());}
        else if(s=="preload"){const uint8_t k=i.u8();const uint64_t now=i.u64();if(!i.done()||k>=ba::Kinds)return 0;director_.preload(ba::Kind(k),now);}
        else if(s=="hold"){const uint8_t k=i.u8();if(!i.done()||k>=ba::Kinds)return 0;director_.hold(ba::Kind(k));}
        else if(s=="releaseholds"){if(!i.done())return 0;director_.releaseHolds();}
        else if(s=="poolheadroom"){const uint32_t n=i.u32();if(!i.done())return 0;director_.poolHeadroom=n;}
        else if(s=="holds"){if(!i.done())return 0;changes=false;res.u8(1);}
        else return 0;
    }catch(const std::exception& e){out=answer(true,e.what(),res.bytes(),director_.save());return -1;}
    catch(...){out=answer(true,"unknown failure",res.bytes(),director_.save());return -1;}
    out=answer(false,"",res.bytes(),changes?director_.save():std::string());
    return 1;
}
}
