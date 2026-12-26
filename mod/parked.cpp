#include "parked.h"
#include "codepins.h"
#include "gamelayout.h"
#include "vehiclebody.h"
#include "vehicleextra.h"
#include "fast_timers.h"
#include "../world/json.h"
#include "discovery.h"
#include "ride.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace mod::parked {
Answer parse(const std::string& text){
    Answer a;
    try{
        auto d=json::parse(text);
        if(d.get("format").integer()!=1||!d.get("version").isString())return a;
        a.version=d.get("version").string();a.full=d.get("full").boolean();a.on=d.get("on").boolean(true);a.more=d.get("more").boolean();
        const auto& t=mod::activeTimers();
        a.waitMs=uint64_t(std::clamp<int64_t>(d.get("wait_ms").integer(),int64_t(t.parkedWaitMinMs),int64_t(t.parkedWaitMaxMs)));
        for(auto& v:d.get("vehicles").items()){
            Vehicle k;k.id=v.get("id").string();const int64_t kind=v.get("kind").integer();
            const int64_t variant=v.get("variant").integer(),paint=v.get("paint").integer();
            if(k.id.empty()||k.id.size()>64||(kind!=1&&kind!=2)||variant<0||variant>63||paint<0||paint>0xfff)continue;
            k.kind=uint8_t(kind);k.look={uint8_t(variant),uint16_t(paint)};
            k.at.position={v.get("x").real(),v.get("y").real(),v.get("z").real()};
            bool ok=std::isfinite(k.at.position[0])&&std::isfinite(k.at.position[1])&&std::isfinite(k.at.position[2]);
            const auto& rot=v.get("rot").items();ok=ok&&rot.size()==9;
            for(size_t i=0;ok&&i<9;++i){const double r=rot[i].real(2);ok=std::isfinite(r)&&std::fabs(r)<=1.01;k.at.rotation[i]=float(r);}
            if(!ok)continue;
            k.area=v.get("area").integer();const int64_t owner=v.get("pid").integer();k.owner=owner>0?uint64_t(owner):0;
            a.vehicles.push_back(k);}
        for(auto& v:d.get("removed").items())if(v.isString()&&!v.string().empty()&&v.string().size()<=64)a.removed.push_back(v.string());
        a.read=true;
    }catch(const std::exception&){a=Answer{};}
    return a;
}
uint64_t delayAfter(const Answer& a,unsigned& failures){
    if(a.read){failures=0;return a.waitMs;}
    const auto& t=mod::activeTimers();
    failures=std::min(failures+1,6u);return std::min<uint64_t>(t.parkedFailWaitMs<<(failures-1),t.parkedWaitMaxMs);
}
std::string body(const Say& s){
    json::Value v=json::Value::object();
    if(s.op!=Op::Park){v.set("op",s.op==Op::Take?"take":"back");v.set("id",s.id);return v.dump();}
    v.set("op","park");v.set("kind",int64_t(s.kind));v.set("variant",int64_t(s.look.variant));v.set("paint",int64_t(s.look.paint));
    v.set("x",s.at.position[0]);v.set("y",s.at.position[1]);v.set("z",s.at.position[2]);
    json::Value r=json::Value::array();for(float x:s.at.rotation)r.push(double(x));v.set("rot",r);
    v.set("area",s.area);v.set("pid",int64_t(s.owner));
    return v.dump();
}
std::vector<uint64_t> Plan::wanted() const {std::vector<uint64_t> out;for(auto& o:own_)out.push_back(o.first);return out;}
// The game's own save decision (0x2f70020): driven, the carrier record's +0xc read as f32 > 0, or a validated
// place whose squared 3D distance is strictly below 150^2. `carrierKnown` false makes a far copy unknown, never
// "the game drops it": the game's carrier branch could still keep it and that branch was not read.
std::optional<bool> saveKeeps(const Copy& c,const std::array<double,3>& porter){
    if(c.used)return true;   // the game writes a driven online vehicle whatever its distance
#ifdef MUTANT_PARKED_PERSIST_CARRIER_IGNORED
    (void)c;   // wrong: ignores the carrier branch
#else
    if(c.carrierPositive)return true;   // the game: f32 at [actor+0x140]+0xc > 0
#endif
    if(!c.atKnown)return std::nullopt;
#ifdef MUTANT_PARKED_PERSIST_ANY
    (void)porter;return true;
#else
    const auto squared=vehicleextra::persistDistanceSquared(c.at.position,porter);
    if(!squared)return std::nullopt;
#ifndef MUTANT_PARKED_PERSIST_NONSTRICT
    if(*squared<vehicleextra::PersistDistanceSquaredM2)return true;
#else
    if(*squared<=vehicleextra::PersistDistanceSquaredM2)return true;
#endif
#ifdef MUTANT_PARKED_PERSIST_CARRIER_UNKNOWN_AS_DROP
    return false;   // wrong: an unread carrier branch could keep it
#else
    return c.carrierKnown?std::optional<bool>(false):std::nullopt;
#endif
#endif
}
PersistRow persistRow(uint8_t kind,const UnitActor& a,bool porterKnown,const std::array<double,3>& porter){
    PersistRow r;r.kind=kind;r.actor=a;r.carrier=a.carrier;r.live=a.live;r.releasePending=a.releasePending.value_or(false);
    if(porterKnown){
        if(auto squared=vehicleextra::persistDistanceSquared(a.at,porter)){
            r.distanceKnown=true;r.squaredDistanceM2=*squared;}}
#ifndef MUTANT_PARKED_PERSIST_UNREAD
    if(!a.readable||!a.releasePending.has_value())return r;
#endif
    vehicleextra::PersistFacts facts;facts.live=r.live;facts.releasePending=r.releasePending;facts.flags=a.flags;
    facts.carrier=r.carrier;facts.distanceKnown=r.distanceKnown;facts.squaredDistanceM2=r.squaredDistanceM2;
    r.keep=vehicleextra::classifyPersist(facts);
    return r;
}
std::vector<PersistRow> persistCensus(const std::vector<UnitActor>& actors,uint8_t kind,bool porterKnown,
                                      const std::array<double,3>& porter){
    std::vector<PersistRow> out;out.reserve(actors.size());
    for(const auto& a:actors)out.push_back(persistRow(kind,a,porterKnown,porter));
    return out;
}
bool validActorId(uint32_t id){
    return id>0&&id<game::GameActor::NoActor;
}
bool readCopyPlace(const discovery::Sampler& s,uint64_t actor,uint64_t entity,Place& out){
    if(!actor||!entity)return false;
    uint32_t actorId=game::GameActor::NoActor,entityActor=game::GameActor::NoActor;
    if(!s.read(actor+game::GameActor::Id,&actorId,4)||!s.read(entity+game::Entity::ActorId,&entityActor,4))return false;
#ifdef MUTANT_PARKED_ACTOR_PTR_COMPARE
    if(uint64_t(entityActor)!=actor)return false;
#else
#ifndef MUTANT_PARKED_ACTOR_ID_SENTINEL
    if(!validActorId(actorId)||!validActorId(entityActor))return false;
#endif
#ifndef MUTANT_PARKED_ACTOR_ID_MISMATCH
    if(entityActor!=actorId)return false;
#endif
#endif
    Place p;
    if(!s.read(entity+game::Entity::Position,p.position.data(),24))return false;
    for(double v:p.position)if(!std::isfinite(v))return false;
    out=p;
    return true;
}
std::vector<Plan::OwnedCopy> Plan::copiesOf(uint64_t owner) const {
    std::vector<OwnedCopy> out;
    if(!owner)return out;
    for(auto& m:made_){
        if(!m.second.actor||!m.second.entity)continue;   // asked for but not made by the game yet
        auto l=listed_.find(m.first);
        if(l==listed_.end()||l->second.owner!=owner)continue;
        out.push_back({m.first,l->second.kind});}
    return out;
}
std::optional<Copy> followerCopy(const std::map<std::string,Copy>& copies,uint64_t player){
    if(!player)return std::nullopt;
    auto c=copies.find("ydrive-"+std::to_string(player));
    if(c==copies.end()||!c->second.actor||!c->second.entity)return std::nullopt;
    return c->second;
}
bool fromServer(const std::string& id){
#ifndef MUTANT_PARKED_JOB_VEHICLES
    return id.find('-')==std::string::npos;
#else
    return id.compare(0,7,"ydebug-")!=0&&id.compare(0,7,"ydrive-")!=0;
#endif
}
void onlyShared(Seen& s){
    for(auto it=s.copies.begin();it!=s.copies.end();){
#ifndef MUTANT_PARKED_JOB_RIDE
        if(s.riding&&it->second.entity==s.riding&&it->first.compare(0,5,"yjob-")==0){s.riding=0;s.kind=0;s.look={};}
#endif
        it=fromServer(it->first)?std::next(it):s.copies.erase(it);}
}
std::array<float,9> standing(double yaw,double ahead,double right){
    const double a=yaw*3.14159265358979/180,s=std::sin(a),c=std::cos(a);std::array<double,3> f{s,c,ahead},r{c,-s,right};
    const auto unit=[](std::array<double,3>& v){const double n=std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);for(auto& x:v)x/=n;};
    unit(f);const double d=f[0]*r[0]+f[1]*r[1]+f[2]*r[2];for(size_t i=0;i<3;++i)r[i]-=f[i]*d;
    unit(r);return {float(r[0]),float(r[1]),float(r[2]),float(f[0]),float(f[1]),float(f[2]),float(r[1]*f[2]-r[2]*f[1]),float(r[2]*f[0]-r[0]*f[2]),float(r[0]*f[1]-r[1]*f[0])};
}
std::vector<std::string> leftOver(const std::map<std::string,Copy>& copies,const std::set<std::string>& mine,uint64_t riding){
    std::vector<std::string> out;
    for(auto& c:copies){
        if(c.first.compare(0,5,"yjob-")!=0||!c.second.actor||mine.count(c.first))continue;
#ifndef MUTANT_PARKED_SWEEP_RIDDEN
        if(riding&&c.second.entity==riding)continue;
#endif
        out.push_back(c.first);}
    return out;
}
void Plan::forget(){own_.clear();riding_=0;made_.clear();givenUp_.clear();persistNoted_.clear();}
std::vector<Say> Plan::answered(uint64_t local,const std::string& id){
    auto o=own_.find(local);
    if(o==own_.end())return {};   // gone from this world before the answer: the vehicle stays on the server as left
    o->second.inFlight=false;
    if(id.empty()){o->second.refused=true;o->second.backWhenAnswered=false;return {};}
    if(o->second.backWhenAnswered){o->second.backWhenAnswered=false;Say s;s.op=Op::Back;s.id=id;return {s};}
    o->second.id=id;return {};
}
void Plan::take(const Answer& a){
    if(!a.read)return;
    if(a.full){listed_.clear();fullRead_=true;}
    for(auto& v:a.vehicles)if(!takenHere_.count(v.id))listed_[v.id]=v;
    for(auto& id:a.removed)listed_.erase(id);
    if(!a.on)listed_.clear();
    for(auto it=givenUp_.begin();it!=givenUp_.end();)it=listed_.count(*it)?std::next(it):givenUp_.erase(it);
}
Step Plan::step(const Seen& s,uint64_t now){
    Step out;
    // 1. This porter's ride. Getting into a copy takes it; getting into his own parked vehicle brings it back.
    if(s.rideKnown){
        if(s.riding){
            for(auto it=made_.begin();it!=made_.end();++it){
                if(!it->second.entity||it->second.entity!=s.riding)continue;
                const std::string id=it->first;
#ifndef MUTANT_PARKED_TAKE_LOST
                Say t;t.op=Op::Take;t.id=id;out.say.push_back(t);
#endif
                takenHere_.insert(id);listed_.erase(id);made_.erase(it);
                out.notes.push_back("PARKED this porter took the vehicle "+id+": it is theirs now");
                break;}
            auto& o=own_[s.riding];
            if(!o.since)o.since=now;
            if(s.kind)o.kind=s.kind;
            o.look=s.look;o.outSince=0;o.refused=false;
            if(!o.id.empty()){
#ifndef MUTANT_PARKED_NO_BACK
                Say b;b.op=Op::Back;b.id=o.id;out.say.push_back(b);
#endif
                out.notes.push_back("PARKED this porter drives their vehicle "+o.id+" again: it goes from the others' worlds");o.id.clear();}
            else if(o.inFlight)o.backWhenAnswered=true;
            riding_=s.riding;
        }else if(riding_){
            if(auto o=own_.find(riding_);o!=own_.end())o->second.outSince=now;
            riding_=0;}
    }
    // 2. His vehicles left long enough are told; one gone from this world is forgotten (stored, destroyed, a load).
    for(auto it=own_.begin();it!=own_.end();){
        auto& o=it->second;const auto at=s.own.find(it->first);
        if(at==s.own.end()&&it->first!=riding_){it=own_.erase(it);continue;}
#ifndef MUTANT_PARKED_AT_ONCE
        const bool long_enough=o.outSince&&now>=o.outSince+mod::activeTimers().parkedParkAfterMs;
#else
        const bool long_enough=o.outSince!=0;
#endif
        if(long_enough&&o.id.empty()&&!o.inFlight&&!o.refused&&at!=s.own.end()&&o.kind){
            Say p;p.op=Op::Park;p.local=it->first;p.kind=o.kind;p.look=o.look;p.at=at->second;p.area=s.area;p.owner=s.me;out.say.push_back(p);
            o.inFlight=true;out.notes.push_back("PARKED this porter left their vehicle: told to the server");}
        ++it;}
    while(own_.size()>MaxOwn){   // the oldest he is out of and that is not on the server goes
        auto oldest=own_.end();
        for(auto it=own_.begin();it!=own_.end();++it)if(it->first!=riding_&&it->second.id.empty()&&!it->second.inFlight&&(oldest==own_.end()||it->second.since<oldest->second.since))oldest=it;
        if(oldest==own_.end())break;
        own_.erase(oldest);}
    // 3. The copies asked for: made, still coming, asked again, or given up; one the game dropped is not made again.
    for(auto it=made_.begin();it!=made_.end();){
        auto& m=it->second;auto c=s.copies.find(it->first);
        if(c!=s.copies.end()&&c->second.actor){m.actor=c->second.actor;m.entity=c->second.entity;++it;continue;}
        if(m.actor){out.notes.push_back("PARKED the copy of "+it->first+" is gone from the game (destroyed or released by it): not made again");
            givenUp_.insert(it->first);it=made_.erase(it);continue;}
        if(now<m.askedAt+mod::activeTimers().parkedAppearMs){++it;continue;}
        auto l=listed_.find(it->first);
#ifndef MUTANT_PARKED_RETRY_FOREVER
        const bool again=m.tries<TriesPerVehicle;
#else
        const bool again=true;
#endif
        if(again&&l!=listed_.end()){m.askedAt=now;++m.tries;out.make.push_back(l->second);++it;continue;}
        if(l!=listed_.end())out.notes.push_back("PARKED given up: the game did not make "+it->first+" after "+std::to_string(m.tries)+" asks");
        givenUp_.insert(it->first);it=made_.erase(it);}
    // 4. What the server no longer lists goes (never the one this porter sits in); a copy far away goes until he is near.
    for(auto it=made_.begin();it!=made_.end();){
        auto& m=it->second;
        if(m.entity&&m.entity==s.riding){++it;continue;}
        if(auto c=s.copies.find(it->first);c!=s.copies.end()&&c->second.used){it=made_.erase(it);continue;}   // driven by him: his, left alone
        bool far=false;
        if(m.actor&&s.porterKnown){auto l=listed_.find(it->first);
            if(l!=listed_.end())far=(s.area&&l->second.area&&l->second.area!=s.area)||std::hypot(l->second.at.position[0]-s.porter[0],l->second.at.position[1]-s.porter[1])>FarMetres;}
#ifndef MUTANT_PARKED_KEEP_REMOVED
        const bool gone=!listed_.count(it->first);
#else
        const bool gone=false;
#endif
        if(!gone&&!far){++it;continue;}
        if(m.actor){out.remove.push_back(it->first);out.notes.push_back("PARKED removed the copy of "+it->first+(gone?": gone from the server":": far away"));persistNoted_.erase(it->first);}
        it=made_.erase(it);}   // one asked for and not made yet goes when it appears (below)
    // A copy the game holds that this plan does not follow: still listed, it is followed again (a save kept it, or it
    // appeared late); no longer listed (after a whole list was read), never driven by this porter and not under him, it
    // goes (left over from an earlier session, or removed before it appeared).
    const std::set<std::string> removedNow(out.remove.begin(),out.remove.end());
    for(auto& c:s.copies){
        // Read-only: the game's own save rule (0x2f70020), said once per copy when the place and carrier record are
        // validated. It does not change what this plan does: the server's list and FarMetres still decide. A copy
        // whose carrier record could not be read yields no note: the game's carrier branch might still keep it.
        if(c.second.actor&&s.porterKnown&&!removedNow.count(c.first))
            if(auto keep=saveKeeps(c.second,s.porter);keep&&!*keep&&persistNoted_.insert(c.first).second)
                out.notes.push_back("PARKED copy "+c.first+" is beyond 150 m, not driven here, and the carrier record at actor+0x140 has +0xc not above 0: the game's save drops it");
        if(!c.second.actor||made_.count(c.first)||takenHere_.count(c.first)||removedNow.count(c.first))continue;
#ifndef MUTANT_PARKED_REMOVE_USED
        if(c.second.used||(c.second.entity&&c.second.entity==s.riding)){   // his: he drove it (a take not told yet is told now)
            if(listed_.count(c.first)){Say t;t.op=Op::Take;t.id=c.first;out.say.push_back(t);takenHere_.insert(c.first);listed_.erase(c.first);
                out.notes.push_back("PARKED this porter drove the vehicle "+c.first+": it is theirs now");}
            continue;}
#endif
        if(listed_.count(c.first)){
            if(givenUp_.count(c.first))continue;
            Made m;m.askedAt=now;m.tries=1;m.actor=c.second.actor;m.entity=c.second.entity;made_[c.first]=m;
            out.notes.push_back("PARKED found the copy of "+c.first+" in the game: followed again");continue;}
        if(!fullRead_)continue;
        out.remove.push_back(c.first);out.notes.push_back("PARKED removed the copy of "+c.first+": no longer on the server");persistNoted_.erase(c.first);}
    // 5. Others' vehicles near the porter, nearest first, a few at a time.
    if(s.porterKnown){
        std::vector<std::pair<double,std::string>> order;
        for(auto& l:listed_){
            const auto& v=l.second;
            if(made_.count(l.first)||s.copies.count(l.first)||removedNow.count(l.first)||givenUp_.count(l.first)||takenHere_.count(l.first))continue;
#ifndef MUTANT_PARKED_OWN
            if(v.owner&&v.owner==s.me)continue;   // never his own (the server does not list them; a second game of his might)
#endif
#ifndef MUTANT_PARKED_AREA
            if(s.area&&v.area&&v.area!=s.area)continue;   // another map (regions reuse coordinates)
#endif
            const double d=std::hypot(v.at.position[0]-s.porter[0],v.at.position[1]-s.porter[1]);
#ifndef MUTANT_PARKED_FAR
            if(d>NearMetres)continue;
#endif
            order.push_back({d,l.first});}
        std::sort(order.begin(),order.end());
        unsigned made=0;
        for(auto& o:order){
#ifndef MUTANT_PARKED_UNCAPPED
            if(made_.size()>=MaxCopies||made>=MakesPerStep)break;
#endif
            Made m;m.askedAt=now;m.tries=1;made_[o.second]=m;out.make.push_back(listed_.at(o.second));++made;}
    }
    // 6. The owners whose vehicle stands here as a copy: their display vehicle is hidden.
    std::set<uint64_t> hide;
    for(auto& m:made_){
#ifndef MUTANT_PARKED_HIDE_EARLY
        if(!m.second.actor)continue;
#endif
        auto l=listed_.find(m.first);if(l!=listed_.end()&&l->second.owner)hide.insert(l->second.owner);}
    out.hide.assign(hide.begin(),hide.end());
    return out;
}
Courier::Courier(Get get,Post post,std::function<void(const std::string&)> log):get_(std::move(get)),post_(std::move(post)),log_(std::move(log)){thread_=std::thread([this]{run();});}
Courier::~Courier(){{std::lock_guard<std::mutex> g(lock_);stop_=true;}wake_.notify_all();thread_.join();}
void Courier::send(std::vector<Say> says){
    if(says.empty())return;
    {std::lock_guard<std::mutex> g(lock_);for(auto& s:says)out_.push_back(std::move(s));}
    wake_.notify_all();
}
std::vector<Courier::Answered> Courier::answered(){std::lock_guard<std::mutex> g(lock_);std::vector<Answered> out;out.swap(answered_);return out;}
std::vector<Answer> Courier::reads(){std::lock_guard<std::mutex> g(lock_);std::vector<Answer> out;out.swap(reads_);return out;}
void Courier::run(){
    unsigned failures=0;std::string since;bool told=false;
    auto next=std::chrono::steady_clock::now();
    std::unique_lock<std::mutex> g(lock_);
    while(!stop_){
        while(!out_.empty()&&!stop_){
            Say s=out_.front();out_.pop_front();g.unlock();
            Result r;try{r=post_(body(s));}catch(const std::exception&){r=Result{};}
            sent_.fetch_add(1,std::memory_order_relaxed);
            std::string id;
            if(s.op==Op::Park&&r.status==200){try{id=json::parse(r.body).get("id").string();}catch(const std::exception&){}}
            if(s.op!=Op::Park&&r.status==409){lost_.fetch_add(1,std::memory_order_relaxed);
                log_(std::string("PARKED ")+(s.op==Op::Take?"take":"back")+" of "+s.id+": someone was first, or it is gone (409)\n");}
            else if(r.status!=200)log_(std::string("PARKED ")+(s.op==Op::Park?"park":s.op==Op::Take?"take":"back")+" refused: status "+std::to_string(r.status)+"\n");
            g.lock();
            if(s.op==Op::Park)answered_.push_back({s.local,id});}
        if(stop_)break;
        if(std::chrono::steady_clock::now()>=next){
            g.unlock();
            Result r;try{r=get_(since);}catch(const std::exception&){r=Result{};}
            Answer a;if(r.status==200)a=parse(r.body);
            if(a.read&&!told){told=true;log_("PARKED the server lists "+std::to_string(a.vehicles.size())+" vehicles of other players"+(a.on?"":" (vehicles are not shared there)")+"\n");}
            const uint64_t wait=delayAfter(a,failures);
            g.lock();
            if(a.read){if(reads_.size()>=16){reads_.clear();since.clear();}else{since=a.version;reads_.push_back(std::move(a));}}
            next=std::chrono::steady_clock::now()+std::chrono::milliseconds(wait);}
        wake_.wait_until(g,next,[&]{return stop_||!out_.empty();});
    }
}
// --- The game's side (game_offsets.md, "Vehicles left by other players"). Pinned build 13300582; every routine and
// table is compared with the pinned bytes before the first call.
std::optional<UnitActor> arrival(const std::vector<UnitActor>& now,const std::set<uint64_t>& before,const std::array<double,3>& asked,bool body){
    std::optional<UnitActor> best;double nearest=ArrivalMetres;
    for(auto& a:now){
#ifndef MUTANT_PARKED_ARRIVAL_OLD
        if(before.count(a.actor))continue;
#endif
#ifndef MUTANT_PARKED_ARRIVAL_BODY
        if(body&&!a.entity)continue;
#endif
        double d=0;for(size_t k=0;k<3;++k)d+=(a.at[k]-asked[k])*(a.at[k]-asked[k]);d=std::sqrt(d);
#ifndef MUTANT_PARKED_ARRIVAL_FAR
        if(!std::isfinite(d)||d>nearest)continue;
#endif
        nearest=d;best=a;}
    return best;
}
// The unit's request queue (unit rcx, request rdx; the request copied to the unit's next of four entries of 0x68 bytes under its lock:
// the same code in the Xbox app's build, 0x34eea80, with the unit-kind call 8 bytes into it, a bigger frame and no stack cookie), the
// actor release (0x34e9030: the same fields +0x10, +0x18, +0x68, +0x198, +0x1c4, the string free inlined) and the engine strings'
// copy and free (the same bytes; the free's displacement moved).
const codepins::Table& requestCode(){static const codepins::Table t=[]{codepins::Table x={
    {"vehicle request",0x2f654e0,{0x40,0x53,0x57,0x48,0x83,0xec,0x48,0x48,0x8b,0x05},{{"xbox",{0x40,0x53,0x56,0x57,0x48,0x83,0xec,0x50}}}},
    {"vehicle request unit kind",0x2f654f6,{0x48,0x8b,0x01,0x48,0x8b,0xfa,0x48,0x8b,0xd9,0xff,0x90,0x50,0x01,0x00,0x00},
        {{"xbox",{0x48,0x8b,0x01,0x48,0x8b,0xfa,0x48,0x8b,0xd9,0xff,0x90,0x50,0x01,0x00,0x00}}}},
    {"vehicle release",0x2f69a70,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x20}}}},
    {"engine string from",0x190aa00,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9}},
    {"engine string free",0x190ad20,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x19}}};
    return x;}();return t;}
std::string verifyRequestCode(const discovery::Sampler& s){
    for(auto p:requestCode()){
#ifdef MUTANT_PARKED_XBOX_BYTES
        p.builds.clear();   // the mutant: every build is held to the pinned build's bytes
#endif
        if(auto why=codepins::differs(s,p);!why.empty())return why;}
    return {};}
#ifndef _WIN32
Api nativeApi(discovery::Sampler&){throw std::runtime_error("the game's vehicle requests need Windows");}
#else
namespace {
constexpr uint64_t QueueRequest=0x2f654e0,ReleaseActor=0x2f69a70,StringFrom=0x190aa00,StringFree=0x190ad20;
// The unit's actors (GameActorUnit: count +0x40, array +0x48), an actor's live byte +0x20, source bits +0x198 (0x1800:
// 0x1000 an online vehicle), its online id (engine string) +0x1b8, its entity reference +0x68 (the entity's +0x20).
constexpr uint64_t ActorFlags=0x198,ActorId=0x1b8;
constexpr uint32_t SourceMask=0x1800,SourceOnline=0x1000,UsedBit=0x80000000u;   // used: set by the driver registration (0x2f7c729)
// The request (0x68 bytes, game_offsets.md): world transform +0, id string +0x40, parking controller +0x48, user handle
// +0x50, paint +0x54, flags +0x60: (variant << 4) | 0xc0a, the online path's (0x34b4fa1..0x34b4fbd).
constexpr uint32_t OnlineFlags=0xc0a;
constexpr unsigned MaxActors=512;
bool q(const discovery::Sampler& s,uint64_t a,uint64_t& v){return s.read(a,&v,8);}
std::string text(const discovery::Sampler& s,uint64_t p){
    uint32_t n=0;if(!p||!s.read(p-8,&n,4)||!n||n>64)return {};
    std::string out(n,'\0');if(!s.read(p,out.data(),n))return {};
    return out;}
}
Api nativeApi(discovery::Sampler& s){
    const mod::ImageBase b=s.base;
    if(auto why=verifyRequestCode(s);!why.empty())throw std::runtime_error("the game's vehicle request or release differs from the pinned build ("+why+")");
    const bool persistPinned=vehicleextra::verify(s).empty();
    uint64_t g=0;
    if(!q(s,b+game::DSVehicleMotorbike::Vtable,g)||g!=b+game::DSVehicleMotorbike::GetRTTI||!q(s,b+game::DSVehicleTruck::Vtable,g)||g!=b+game::DSVehicleTruck::GetRTTI||!q(s,b+game::DSVehicleMotorbikeGameActorUnit::Vtable,g)||g!=b+0x2f6bbb0||!q(s,b+game::DSVehicleTruckGameActorUnit::Vtable,g)||g!=b+0x2f6bd00)
        throw std::runtime_error("vehicle tables differ from the pinned build");
    auto* sp=&s;
    auto unit=[sp,b](uint8_t kind)->uint64_t{   // the game's vehicle unit of this kind, its class checked
        uint64_t manager=0,u=0,vt=0;const bool bike=kind==ds::Motorbike;
        if(kind!=ds::Motorbike&&kind!=ds::Truck)return 0;
        if(!q(*sp,b+game::VehicleManager::Slot,manager)||!manager||!q(*sp,manager+game::VehicleManager::Units+8ull*game::vehicleTypeValue(bike?ds::Motorbike:ds::Truck),u)||!u||!q(*sp,u,vt)||vt!=b+(bike?game::DSVehicleMotorbikeGameActorUnit::Vtable:game::DSVehicleTruckGameActorUnit::Vtable))return 0;
        return u;};
    auto entityOf=[sp,b](uint64_t ref)->std::pair<uint64_t,uint8_t>{   // the entity behind a reference, if a bike or truck
        if(ref<0x10000||(ref&7))return {0,0};
        uint64_t vt=0;const uint64_t e=ref-game::WeakPtrRTTITarget::Bias;
        if(!q(*sp,e,vt))return {0,0};
        if(vt==b+game::DSVehicleMotorbike::Vtable)return {e,ds::Motorbike};
        if(vt==b+game::DSVehicleTruck::Vtable)return {e,ds::Truck};
        return {0,0};};
    // Every online vehicle of this unit with an id the mod gave: id -> actor.
    auto actors=[sp,unit](uint8_t kind){
        std::map<std::string,std::pair<uint64_t,uint32_t>> out;const uint64_t u=unit(kind);uint32_t count=0;uint64_t array=0;   // id -> actor, flags
        if(!u||!sp->read(u+game::GameActorUnit::ActorCount,&count,4)||count>MaxActors||!q(*sp,u+game::GameActorUnit::Actors,array)||!array)return out;
        std::vector<uint64_t> list(count);if(count&&!sp->read(array,list.data(),8ull*count))return out;
        for(auto a:list){uint8_t live=0;uint32_t flags=0;uint64_t id=0;
            if(!a||!sp->read(a+game::GameActor::Live,&live,1)||!live||!sp->read(a+ActorFlags,&flags,4)||(flags&SourceMask)!=SourceOnline||!q(*sp,a+ActorId,id))continue;
            auto t=text(*sp,id);if(!t.empty()&&t[0]=='y')out[t]={a,flags};}
        return out;};
    Api api;
    api.promote=[sp,b](const Vehicle& v,const UnitActor& a,const std::function<void(const std::string&)>& log){
        return vehiclebody::promote(*sp,v,a,vehiclebody::nativeCalls(b),log);};
    // The actor's place +0x28 (3 f64), as the actor manager's readers read it (kit actor reader, live gn192).
    api.unitActors=[sp,unit,entityOf,persistPinned](uint8_t kind){
        std::vector<UnitActor> out;const uint64_t u=unit(kind);uint32_t count=0;uint64_t array=0;
        if(!u||!sp->read(u+game::GameActorUnit::ActorCount,&count,4)||count>MaxActors||!q(*sp,u+game::GameActorUnit::Actors,array)||!array)return out;
        std::vector<uint64_t> list(count);if(count&&!sp->read(array,list.data(),8ull*count))return out;
        for(auto a:list){uint8_t live=0;UnitActor r;r.actor=a;uint64_t ref=0,id=0;
            if(!a||!sp->read(a+game::GameActor::Live,&live,1)||!live||!sp->read(a+game::GameActor::Place,r.at.data(),24))continue;
            r.live=true;
            r.readable=sp->read(a+game::GameActor::Lod,&r.lod,4);
            uint8_t release=0;
            if(persistPinned&&sp->read(a+vehicleextra::ReleasePendingOffset,&release,1))r.releasePending=(release&8)!=0;
            if(q(*sp,a+game::GameActor::EntityWeak,ref)){r.reference=ref;r.entity=entityOf(ref).first;}else r.readable=false;
            if(!sp->read(a+ActorFlags,&r.flags,4))r.readable=false;
            if(q(*sp,a+ActorId,id))r.id=text(*sp,id);else r.readable=false;
            if(persistPinned)r.carrier=vehicleextra::readCarrierState(*sp,a,kind);
            out.push_back(r);}
        return out;};
    api.spawn=[sp,b,unit](const Vehicle& v)->bool{
        const uint64_t u=unit(v.kind);uint64_t res=0;if(!u||!q(*sp,u+game::GameActorUnit::Resource,res)||!res||v.id.empty()||v.id.size()>64)return false;
        const auto look=ride::paint(v.kind,{v.look.variant,v.look.paint});
        alignas(16) unsigned char request[0x70]{};
        std::memcpy(request,v.at.position.data(),24);std::memcpy(request+0x18,v.at.rotation.data(),36);
        reinterpret_cast<void(*)(void*,const char*)>(b+StringFrom)(request+0x40,v.id.c_str());
        const uint16_t paint=look.paint;std::memcpy(request+0x54,&paint,2);
        const uint32_t flags=(uint32_t(look.variant&0x3f)<<4)|OnlineFlags;std::memcpy(request+0x60,&flags,4);
        reinterpret_cast<void(*)(uint64_t,void*)>(b+QueueRequest)(u,request);
        reinterpret_cast<void(*)(void*)>(b+StringFree)(request+0x40);
        (void)sp;return true;};
    api.copies=[sp,actors,entityOf,persistPinned](){
        std::map<std::string,Copy> out;
        for(uint8_t kind:{uint8_t(ds::Motorbike),uint8_t(ds::Truck)})for(auto& [id,actor]:actors(kind)){
            uint64_t ref=0;Copy c;c.actor=actor.first;c.used=(actor.second&UsedBit)!=0;if(q(*sp,actor.first+game::GameActor::EntityWeak,ref))c.entity=entityOf(ref).first;
            // The place is this copy's only when the entity's own GameActor id (Entity +0x314) matches this actor's
            // GameActor::Id (+0x8), both valid and non-sentinel: a reused pointer or another class leaves it unknown.
            if(c.entity&&readCopyPlace(*sp,c.actor,c.entity,c.at))c.atKnown=true;
            const auto carrier=persistPinned?vehicleextra::readCarrierState(*sp,c.actor,kind):vehicleextra::CarrierState{};
            c.carrierKnown=carrier.read!=vehicleextra::CarrierRead::Unknown;
            c.carrierPositive=carrier.read==vehicleextra::CarrierRead::Known&&carrier.usedPositive;
            out[id]=c;}
        return out;};
    api.remove=[b,actors](const std::string& id){
        for(uint8_t kind:{uint8_t(ds::Motorbike),uint8_t(ds::Truck)}){auto all=actors(kind);auto f=all.find(id);
            if(f!=all.end()){reinterpret_cast<void(*)(uint64_t)>(b+ReleaseActor)(f->second.first);return true;}}
        return false;};
    api.where=[sp,entityOf](uint64_t e)->std::optional<Where>{
        auto [entity,kind]=entityOf(e+game::WeakPtrRTTITarget::Bias);if(!entity)return std::nullopt;
        Where w;w.kind=kind;uint32_t variant=0;uint16_t paint=0;
        if(!sp->read(e+game::Entity::Position,w.at.position.data(),24)||!sp->read(e+game::Entity::Rotation,w.at.rotation.data(),36)||!sp->read(e+game::VehicleEntity::Variant,&variant,4)||!sp->read(e+game::VehicleEntity::Appearance,&paint,2))return std::nullopt;
        for(double p:w.at.position)if(!std::isfinite(p))return std::nullopt;
        for(float r:w.at.rotation)if(!std::isfinite(r)||std::fabs(r)>1.01f)return std::nullopt;
        auto look=ride::paint(kind,{uint8_t(variant&0x3f),paint});w.look={look.variant,look.paint};
        return w;};
    return api;
}
#endif
}
