#include "runtime.h"
#include "runtime_shots.h"
#include "runtime_others.h"
#include <cmath>
namespace mod_runtime {
namespace {
// A body's root and heading (entity +0xC8: three doubles, then the rotation's rows; the second row is forward).
bool bodyAt(mod::discovery::Sampler& s,uint64_t entity,double (&root)[3],float& yaw){
    if(!entity)return false;
    uint8_t b[0x3C];
    if(!s.read(entity+mod::shotsync::EntityRoot,b,sizeof b))return false;
    std::memcpy(root,b,24);float rot[9];std::memcpy(rot,b+mod::shotsync::RotationAt,36);
    for(int i=0;i<3;++i)if(!std::isfinite(root[i])||std::fabs(root[i])>1e7)return false;
    const float fwd[3]={rot[3],rot[4],rot[5]};
    if(!std::isfinite(fwd[0])||!std::isfinite(fwd[1]))return false;
    yaw=mod::shotrules::yawOf(fwd);return true;}
double dist3(const double (&a)[3],const double (&b)[3]){return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
}
void Runtime::tickShots(uint64_t now){
    namespace ss=mod::shotsync;namespace sr=mod::shotrules;
    if(!config.shotSync||!sampler||!config.gameThread)return;
    auto& st=*shotsState;
    if(!st.tried){
        st.tried=true;
        st.on=ss::install(*sampler,st.why);
        note((st.on?std::string("SHOTS installed: capture, replay and the drops on the bullet's hits\n"):"SHOTS off: "+st.why+"\n").c_str());}
    if(!st.on)return;
    const auto anchor=anchorNow();
    ss::tick(sampler->base,anchor.entity);
    const bool online=crowd&&crowd->client().online();
    ss::setCapture(online);
    // Hostile mode's facts for the damage filter on our Sam: the filter drops every replayed hit unless hostile mode is on here.
    {mod::hostiledmg::Facts f;bool on=false;
     if(jobGlue&&config.hostile){const auto h=jobGlue->hostile();on=h.optedIn&&h.hostileRun;f.optedIn=h.optedIn;f.hostileRun=h.hostileRun;f.running=h.running;f.inWorld=h.inWorld;f.down=h.down;f.safeZone=h.safeZone;}
     ss::setHostile(on,f);}
    const auto rd=ss::liveReader();
    double me[3]={},myRoot[3]={};float myYaw=0;const bool haveMe=bodyAt(*sampler,anchor.entity,myRoot,myYaw);
    std::memcpy(me,myRoot,sizeof me);
    // ---- Ours: the captured rounds, as shots, in at most one payload a tick ----
    auto caps=ss::takeCaptured();
    if(!online)caps.clear();
    uint8_t weapon=0,magazine=0;
    if(!caps.empty())ss::currentWeapon(rd,sampler->base,anchor.entity,weapon,magazine);
    const double clock=ss::clock();
    for(auto& c:caps){
        sr::Shot s;
        if(!ss::makeShot(rd,ss::registry(),c.rec,s))continue;
        if(!st.sendCap.take(c.ms))continue;
        s.id=++st.nextId;s.weapon=weapon;s.magazine=magazine;
        if(weapon&&st.pull.first(c.ms,weapon))s.flags|=sr::Muzzle;
        const double age=clock-c.ms;s.ageMs=uint16_t(age<0?0:age>60000?60000:age);
        if(haveMe)ss::anchorShot(s,myRoot,myYaw);
        if(st.out.size()>=ShotsState::OutMax)st.out.erase(st.out.begin());
        st.out.push_back(s);}
    if(online&&!st.out.empty()&&mod::throwrules::shotMaySend(st.throws.waiting(),st.lastSent)){
        const size_t n=std::min<size_t>(st.out.size(),sr::MaxShots);
        const auto payload=sr::encode(st.out.data(),n);
        if(payload.empty())st.out.erase(st.out.begin(),st.out.begin()+long(n));   // a shot that does not encode never will
        else if(crowd->client().shot(payload.data(),payload.size(),now)){st.sent+=n;st.lastSent=mod::throwrules::Sent::Shot;st.out.erase(st.out.begin(),st.out.begin()+long(n));}}
    // ---- Theirs: heard, deduped, rate capped and queued per source ----
    if(online)for(auto& n:crowd->client().takeShots()){
        if(mod::throwrules::isThrowPayload(n.payload.data(),n.payload.size())){st.throws.receive(n.player,n.payload.data(),n.payload.size(),double(now));continue;}   // a thrown item's samples
        std::vector<sr::Shot> shots;
        if(!sr::decode(n.payload.data(),n.payload.size(),shots)){++st.badPayload;continue;}
        if(st.sources.size()>=ShotsState::SourcesKept&&!st.sources.count(n.player))continue;
        auto& src=st.sources[n.player];
        for(const auto& s:shots){
            ++st.heard;
            if(!src.dedupe.accept(s.id)){++st.dupes;continue;}
            if(!src.cap.take(double(now))){++st.rateDropped;continue;}
            st.pending.push(n.player,s,double(now));}}
    if(!online){st.pending=sr::Pending{};st.out.clear();}
    // ---- Replayed here: a few a tick, in turn, each from its shooter's drawn body ----
    const bool can=haveMe&&ss::installed();
    for(const auto& it:st.pending.take(double(now),can?ShotsState::ReplaysPerTick:0)){
        auto refuse=[&](const std::string& why){++st.refused;++st.refusals[why];};
        double root[3]={};float yaw=0;
        const uint64_t body=otherBodies?otherBodies->entity(it.source):0;
        ss::PrepareIn in;in.registry=ss::registry();in.dummy=ss::dummy();in.setRoom=ss::setHasRoom();in.ageMs=0;
        in.haveBody=bodyAt(*sampler,body,root,yaw);
        double origin[3]={it.shot.origin[0],it.shot.origin[1],it.shot.origin[2]};
        if(in.haveBody){
            sr::anchored(it.shot,root,yaw,origin);
            in.bodyToUsM=dist3(root,me);
            const double sent[3]={it.shot.origin[0],it.shot.origin[1],it.shot.origin[2]};in.originToBodyM=dist3(sent,root);}
        const auto p=ss::prepare(rd,it.shot,origin,in);
        if(!p.ok){refuse(sr::name(p.why));continue;}
        std::string why;
        if(ss::replay(p,it.source,why))++st.replayed;else refuse(why);}
    if(now>=st.notedAt+30000&&(st.sent||st.heard||(config.puppetProbe&&online))){
        st.notedAt=now;const auto s=ss::stats();
        std::string r;for(const auto& [k,v]:st.refusals)r+=" ["+k+" "+std::to_string(v)+"]";
        note(("SHOTS sent "+std::to_string(st.sent)+" heard "+std::to_string(st.heard)+" replayed "+std::to_string(st.replayed)+" refused "+std::to_string(st.refused)+r
            +" dupes "+std::to_string(st.dupes)+" rate-dropped "+std::to_string(st.rateDropped)+"; hits dropped "+std::to_string(s.droppedHits)+", BT reactions "+std::to_string(s.btDropped)
            +", on our Sam dropped "+std::to_string(s.samDropped)+"\n").c_str());
        if(config.puppetProbe){
            const auto wire=crowd?crowd->client().counters():ds::broadcast::Counters{};
            note(("SHOTS capture online "+std::to_string(online)+" porter "+std::to_string(anchor.entity!=0)
                +" captured "+std::to_string(s.captured)+" other owners "+std::to_string(s.others)
                +" ring full "+std::to_string(s.captureFull)+", wire received "+std::to_string(wire.shotted)
                +" refused "+std::to_string(wire.shotRefused)+", payload refused "+std::to_string(st.badPayload)
                +", socket sent "+std::to_string(othersState->shotSocketSent)
                +" errors "+std::to_string(othersState->shotSocketErrors)
                +" last error "+std::to_string(othersState->shotSocketLastError)+"\n").c_str());
        }
    }
}
void Runtime::tickThrows(uint64_t now){
    if(!config.shotSync||!crowd)return;
    auto& st=*shotsState;auto& th=st.throws;
    th.expire(double(now));   // the bounded receiver lifecycle on the game-thread clock: stale ends, retained ends retire, owners leave
    const bool online=crowd->client().online();
    if(!online){th.clearOut();return;}
    if(th.waiting()){
        size_t n=0;const auto payload=th.peek(n);
        if(payload.empty())th.dropUnencodable();   // samples that do not encode never will
        else if(crowd->client().shot(payload.data(),payload.size(),now)){th.sent(n);st.lastSent=mod::throwrules::Sent::Throw;}}
    const auto& c=th.counters();
    if(now>=st.throwsNotedAt+30000&&(c.sentSamples||c.heardSamples||c.badPayload)&&c.heardSamples+c.badPayload!=st.throwsNotedHeard){
        st.throwsNotedAt=now;st.throwsNotedHeard=c.heardSamples+c.badPayload;
        note(("THROWS sent "+std::to_string(c.sentSamples)+" heard "+std::to_string(c.heardSamples)+" (started "+std::to_string(c.started)+", ended "+std::to_string(c.ended)+", dupes "+std::to_string(c.dups)
            +", stale "+std::to_string(c.stale)+") live "+std::to_string(th.table().live())+" sources "+std::to_string(th.table().sources())+" bad payloads "+std::to_string(c.badPayload)+"\n").c_str());}
}
}
