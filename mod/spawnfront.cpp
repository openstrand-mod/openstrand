// The spawn registry's front door across a hot reload (spawnfront.h).
#include "spawnfront.h"
#include "modfeat_abi.h"
#include <climits>
#include <sstream>
#include <stdexcept>
namespace mod::spawnfront {
namespace wire=mod::spawnreg::wire;
namespace {
// A module's answer: failed (an exception: error is its text), error, the service's results, the state ("" unchanged).
std::string answer(bool failed,const std::string& error,const std::string& results,const std::string& state,const std::string& companion){
    wire::Out o;o.u8(failed);o.str(error);o.str(results);o.str(state);o.str(companion);return o.take();}
size_t live(const sr::Registry& r){size_t n=0;for(const auto& [k,g]:r.groups())n+=g.state==sr::State::Queued||g.state==sr::State::Placing||g.state==sr::State::Alive||g.state==sr::State::Releasing;return n;}
}
void Front::beforeChange(const std::function<bool(const std::string&)>& park){
    parked_=false;
    if(lent_)return;   // the module holds it: it parks it itself when it goes
#ifndef MUTANT_SPAWNFRONT_LEND_NOTHING
    parked_=park(local_.save());
#else
    (void)park;
#endif
}
std::string Front::afterChange(const std::optional<std::string>& left,bool running,Call call){
    const bool wasLent=lent_;const bool parked=parked_;parked_=false;
    if(left){   // nobody claimed it: the resident runs the registry again, from that state
        std::string why;lent_=false;call_=nullptr;
        if(!local_.restore(*left,why))return "SPAWNREG the parked registry did not read ("+why+"): the resident runs on its own copy\n";
        if(!wasLent)return "";   // it never left
        return "SPAWNREG the resident runs the spawn registry again ("+std::to_string(live(local_))+" live group(s))\n";}
    if(running&&(parked||wasLent)){
        // The module now loaded says it holds it (a module that never got it answers no spawnreg.* service at all).
        std::string out;
        if(call&&call("spawnreg.holds","",out)==1){
            lent_=true;call_=std::move(call);
            if(wasLent)return "";
            return "SPAWNREG lent to the feature module ("+std::to_string(live(local_))+" live group(s))\n";}}
    // Nothing left to take and no module holding it: the module took the state with it in a form the resident cannot read
    // (or never parked it). The resident's copy is the module's state after its last call: the resident runs on with it.
    lent_=false;call_=nullptr;
    if(wasLent)return "SPAWNREG the feature module left no state the resident reads: the resident runs on its own copy ("+std::to_string(live(local_))+" live group(s))\n";
    if(parked&&running)return "SPAWNREG the feature module did not take the spawn registry: the resident runs it ("+std::to_string(live(local_))+" live group(s))\n";
    return "";
}
bool Front::remote(const std::string& service,const std::string& args,std::string& results,std::string& error){
    std::string out;const int r=call_?call_(service,args,out):0;
    error.clear();results.clear();
    // A failure is logged once until a call succeeds again (step runs every tick).
    auto fail=[&](const std::string& e){error=e;if(note&&e!=told_)note("SPAWNREG "+e+"\n");told_=e;return false;};
    if(r==0||out.empty())return fail("the feature module did not answer "+service);
    wire::In i(out);const bool failed=i.u8()!=0;const std::string e=i.str(1<<16);results=i.str();const std::string state=i.str(),with=i.str();
    if(!i.done())return fail("the feature module's answer to "+service+" does not read");
    if(!with.empty()&&companion)companion(with);
#ifndef MUTANT_SPAWNFRONT_STALE
    std::string why;
    if(!state.empty()&&!local_.restore(state,why))return fail("the feature module's registry state does not read: "+why);
#endif
    told_.clear();
    if(failed)throw std::runtime_error(e);
    return true;
}
uint32_t Front::place(const sr::Placement& p,std::string& why){
    if(!lent_)return local_.place(p,why);
    wire::Out a;wire::put(a,p);a.str(why);std::string res,err;   // why as the caller hands it in (left as it was on success)
    if(!remote("spawnreg.place",a.bytes(),res,err)){why=err;return 0;}
    wire::In i(res);const uint32_t key=i.u32();why=i.str(1<<16);return i.ok?key:0;
}
bool Front::release(uint32_t key,std::string& why){
    if(!lent_)return local_.release(key,why);
    wire::Out a;a.u32(key);a.str(why);std::string res,err;
    if(!remote("spawnreg.release",a.bytes(),res,err)){why=err;return false;}
    wire::In i(res);const bool ok=i.u8()!=0;why=i.str(1<<16);return i.ok&&ok;
}
size_t Front::releaseOwner(const std::string& owner){
    if(!lent_)return local_.releaseOwner(owner);
    wire::Out a;a.str(owner);std::string res,err;
    if(!remote("spawnreg.releaseowner",a.bytes(),res,err))return 0;
    wire::In i(res);return size_t(i.u64());
}
size_t Front::releaseAll(){
    if(!lent_)return local_.releaseAll();
    std::string res,err;
    if(!remote("spawnreg.releaseall","",res,err))return 0;
    wire::In i(res);return size_t(i.u64());
}
void Front::step(const sr::Look& look,uint64_t now){
    if(!lent_){local_.step(look,now);return;}
    wire::Out a;wire::put(a,look);a.u64(now);std::string res,err;
    remote("spawnreg.step",a.bytes(),res,err);
}
bool Front::preload(const std::string& kind,uint64_t now){
    if(!lent_)return local_.preload(kind,now);
    wire::Out a;a.str(kind);a.u64(now);std::string res,err;
    if(!remote("spawnreg.preload",a.bytes(),res,err))return false;
    wire::In i(res);return i.u8()!=0;
}
bool Front::hold(const std::string& kind){
    if(!lent_)return local_.hold(kind);
    wire::Out a;a.str(kind);std::string res,err;
    if(!remote("spawnreg.hold",a.bytes(),res,err))return false;
    wire::In i(res);return i.u8()!=0;
}
void Front::releaseHolds(){
    if(!lent_){local_.releaseHolds();return;}
    std::string res,err;remote("spawnreg.releaseholds","",res,err);
}
void Front::holdPool(uint32_t n){
    local_.holdPool=n;
    if(!lent_)return;
    wire::Out a;a.u32(n);std::string res,err;remote("spawnreg.holdpool",a.bytes(),res,err);
}
std::string Front::census(){
    if(!lent_)return local_.census();
    std::string res,err;
    if(!remote("spawnreg.census","",res,err))return "SPAWNREG "+err+"\n";
    wire::In i(res);return i.str();
}
mod::trapwants::Wants Front::wants(){
    if(!lent_)return mod::trapwants::of(local_.groups());
    std::string res,err;mod::trapwants::Wants w;
    if(!remote("spawnreg.wants","",res,err))return mod::trapwants::of(local_.groups());   // the resident's own policy then
    wire::In i(res);if(!mod::trapwants::decode(i.str(),w))return mod::trapwants::of(local_.groups());
    return w;
}
std::optional<sr::Command> Front::parse(const std::string& line,const std::string& stamp){
    if(!lent_)return sr::parse(line,stamp);
    // Only the front door's own verbs go to the module (every puppet.cargo line passes here).
    std::istringstream in(line);std::string verb;in>>verb;
    if(verb!="spawn"&&verb!="spawned"&&verb!="despawn")return std::nullopt;
    wire::Out a;a.str(line);a.str(stamp);std::string res,err;
    if(!remote("spawnreg.parse",a.bytes(),res,err))return sr::parse(line,stamp);
    wire::In i(res);if(!i.u8())return std::nullopt;
    sr::Command c;if(!wire::get(i,c))return std::nullopt;
    return c;
}

uint32_t spawnerHas(const sr::Registry& local,uint32_t family){
    if(family>uint32_t(sr::Family::Bt))return 0;
    const auto& b=local.backendOf(sr::Family(family));
    if(!b.place)return 0;
    auto bit=[](bool on,uint32_t v){return on?v:0u;};
    return uint32_t(MODFEAT_HAS_PLACE)|bit(bool(b.alive),MODFEAT_HAS_ALIVE)|bit(bool(b.coming),MODFEAT_HAS_COMING)|bit(bool(b.release),MODFEAT_HAS_RELEASE)|
        bit(bool(b.refused),MODFEAT_HAS_REFUSED)|bit(bool(b.load),MODFEAT_HAS_LOAD)|bit(bool(b.loaded),MODFEAT_HAS_LOADED)|bit(bool(b.unload),MODFEAT_HAS_UNLOAD)|
        bit(b.pooled,MODFEAT_POOLED);
}
int serveSpawner(const sr::Registry& local,uint32_t family,uint32_t op,const std::string& in,std::string& out){
    out.clear();
    if(family>uint32_t(sr::Family::Bt))return 0;
    const auto& b=local.backendOf(sr::Family(family));
    wire::Request q;if(!wire::decode(in,q))return 0;
    wire::Reply y;std::string why=q.why;
    const bool group=op==MODFEAT_SPAWN_PLACE||op==MODFEAT_SPAWN_ALIVE||op==MODFEAT_SPAWN_COMING||op==MODFEAT_SPAWN_RELEASE||op==MODFEAT_SPAWN_REFUSED;
    if(group&&!q.hasGroup)return 0;
    switch(op){
        case MODFEAT_SPAWN_LOAD:if(!b.load)return 0;y.result=b.load(q.kind,q.pool,why);break;
        case MODFEAT_SPAWN_LOADED:if(!b.loaded)return 0;y.result=b.loaded(q.kind,why);break;
        case MODFEAT_SPAWN_UNLOAD:if(!b.unload)return 0;y.result=b.unload(q.kind,why);break;
        case MODFEAT_SPAWN_PLACE:if(!b.place)return 0;y.result=b.place(q.group,y.members,why);break;
        case MODFEAT_SPAWN_ALIVE:if(!b.alive)return 0;y.value=b.alive(q.group);break;
        case MODFEAT_SPAWN_COMING:if(!b.coming)return 0;y.value=b.coming(q.group);break;
        case MODFEAT_SPAWN_RELEASE:if(!b.release)return 0;y.result=b.release(q.group,why);break;
        case MODFEAT_SPAWN_REFUSED:if(!b.refused)return 0;why=b.refused(q.group);break;
        default:return 0;}
    y.text=why;out=wire::encode(y);return 1;
}

bool Held::take(const std::string& state,Host h,std::string& why){
    drop();host_=std::move(h);
    sr::Registry r;
    for(uint32_t f=0;f<=uint32_t(sr::Family::Bt);++f){
        if(host_.local)if(auto own=host_.local(f)){r.backend(sr::Family(f),*own);continue;}
        const uint32_t has=host_.has?host_.has(f):0;if(!(has&MODFEAT_HAS_PLACE))continue;
        sr::Backend b;b.pooled=(has&MODFEAT_POOLED)!=0;
        // One spawner call through the resident: the request, its reply; the resident's failure thrown here as there.
        auto ask=[this,f](uint32_t op,wire::Request q,wire::Reply& y){
            std::string out;const int r=host_.spawner?host_.spawner(f,op,wire::encode(q),out):0;
            if(r<0)throw std::runtime_error(out);
            if(r==0||!wire::decode(out,y))throw std::runtime_error("the resident refused a spawner call");};
        auto withGroup=[](const sr::Group& g,const std::string& why){wire::Request q;q.hasGroup=true;q.group=g;q.why=why;return q;};
        if(has&MODFEAT_HAS_LOAD)b.load=[ask](const std::string& kind,uint32_t pool,std::string& why){
            wire::Request q;q.kind=kind;q.pool=pool;q.why=why;wire::Reply y;ask(MODFEAT_SPAWN_LOAD,q,y);why=y.text;return y.result;};
        if(has&MODFEAT_HAS_LOADED)b.loaded=[ask](const std::string& kind,std::string& why){
            wire::Request q;q.kind=kind;q.why=why;wire::Reply y;ask(MODFEAT_SPAWN_LOADED,q,y);why=y.text;return y.result;};
        if(has&MODFEAT_HAS_UNLOAD)b.unload=[ask](const std::string& kind,std::string& why){
            wire::Request q;q.kind=kind;q.why=why;wire::Reply y;ask(MODFEAT_SPAWN_UNLOAD,q,y);why=y.text;return y.result;};
        b.place=[ask,withGroup](const sr::Group& g,std::vector<uint64_t>& m,std::string& why){
            wire::Reply y;ask(MODFEAT_SPAWN_PLACE,withGroup(g,why),y);m=y.members;why=y.text;return y.result;};
        if(has&MODFEAT_HAS_ALIVE)b.alive=[ask,withGroup](const sr::Group& g){wire::Reply y;ask(MODFEAT_SPAWN_ALIVE,withGroup(g,""),y);return y.value;};
        if(has&MODFEAT_HAS_COMING)b.coming=[ask,withGroup](const sr::Group& g){wire::Reply y;ask(MODFEAT_SPAWN_COMING,withGroup(g,""),y);return y.value;};
        if(has&MODFEAT_HAS_RELEASE)b.release=[ask,withGroup](const sr::Group& g,std::string& why){
            wire::Reply y;ask(MODFEAT_SPAWN_RELEASE,withGroup(g,why),y);why=y.text;return y.result;};
        if(has&MODFEAT_HAS_REFUSED)b.refused=[ask,withGroup](const sr::Group& g){wire::Reply y;ask(MODFEAT_SPAWN_REFUSED,withGroup(g,""),y);return y.text;};
        r.backend(sr::Family(f),b);}
    if(host_.note)r.note=[this](const std::string& row){host_.note(row);};
    if(host_.weaponSlots&&host_.weaponSlots()!=INT64_MIN)r.slots=[this]{return host_.weaponSlots();};
    {std::string t;if(host_.slotsText&&host_.slotsText(t))r.slotsText=[this]{std::string x;host_.slotsText(x);return x;};}
    if(!r.restore(state,why))return false;
    registry_=std::move(r);holds_=true;
    return true;
}
int Held::serve(const std::string& service,const std::string& in,std::string& out){
    out.clear();
    if(!holds_||service.rfind("spawnreg.",0)!=0)return 0;
    const std::string s=service.substr(9);
    wire::In i(in);wire::Out res;bool changes=true;
    try{
        if(s=="place"){sr::Placement p;if(!wire::get(i,p))return 0;std::string why=i.str(1<<16);if(!i.done())return 0;const uint32_t key=registry_.place(p,why);res.u32(key);res.str(why);}
        else if(s=="release"){const uint32_t key=i.u32();std::string why=i.str(1<<16);if(!i.done())return 0;const bool ok=registry_.release(key,why);res.u8(ok);res.str(why);}
        else if(s=="releaseowner"){const auto owner=i.str(256);if(!i.done())return 0;res.u64(registry_.releaseOwner(owner));}
        else if(s=="releaseall"){if(!i.done())return 0;res.u64(registry_.releaseAll());}
        else if(s=="step"){sr::Look l;if(!wire::get(i,l))return 0;const uint64_t now=i.u64();if(!i.done())return 0;registry_.step(l,now);}
        else if(s=="preload"){const auto kind=i.str(256);const uint64_t now=i.u64();if(!i.done())return 0;res.u8(registry_.preload(kind,now));}
        else if(s=="hold"){const auto kind=i.str(256);if(!i.done())return 0;res.u8(registry_.hold(kind));}
        else if(s=="releaseholds"){if(!i.done())return 0;registry_.releaseHolds();}
        else if(s=="holdpool"){const uint32_t n=i.u32();if(!i.done())return 0;registry_.holdPool=n;}
        else if(s=="wants"){if(!i.done())return 0;changes=false;res.str(mod::trapwants::encode(mod::trapwants::of(registry_.groups())));}
        else if(s=="holds"){if(!i.done())return 0;changes=false;res.u8(1);}
        else if(s=="census"){if(!i.done())return 0;changes=false;res.str(registry_.census());}
        else if(s=="parse"){const auto line=i.str(1<<20),stamp=i.str(256);if(!i.done())return 0;changes=false;
            const auto c=sr::parse(line,stamp);res.u8(c.has_value());if(c)wire::put(res,*c);}
        else return 0;
    }catch(const std::exception& e){out=answer(true,e.what(),res.bytes(),registry_.save(),host_.companion?host_.companion():std::string());return -1;}
    catch(...){out=answer(true,"unknown failure",res.bytes(),registry_.save(),host_.companion?host_.companion():std::string());return -1;}
    out=answer(false,"",res.bytes(),changes?registry_.save():std::string(),changes&&host_.companion?host_.companion():std::string());
    return 1;
}
}
