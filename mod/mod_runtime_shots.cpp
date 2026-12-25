#include "runtime.h"
#include "runtime_shots.h"
#include "overlay.h"
#include <sstream>
#include "runtime_others.h"
#include <cmath>
#include <cstdio>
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
     if(jobGlue&&config.hostile){const auto h=jobGlue->hostile();on=h.optedIn&&h.hostileRun;f.optedIn=h.optedIn;f.hostileRun=h.hostileRun;f.running=h.running;f.inWorld=h.inWorld;f.down=h.down;f.safeZone=h.safeZone;}   // what a round costs is judged by shothit.h, not by where the game's own bullet went
     ss::setHostile(on,f);
     if(on&&jobGlue->shoots()&&f.running&&f.inWorld&&anchor.pose.available&&anchor.pose.coherent)st.trail.put(ss::clock(),anchor.pose.position,(cache.local.flags&ds::Crouch)!=0);else st.trail.clear();
     shotBlood(now);}
    // The aim at other players' bodies (shotaim.h): the camera and the bodies of the runners who can be hurt, published every tick while this
    // player's hostile run with full damage is under way (else withdrawn: ordinary play and co-op gunfire are never bent).
    {ss::AimView av;av.maxDegrees=double(config.hostileAimDegrees);bool want=false;size_t bodies=0;bool camera=false;
     if(jobGlue&&config.hostile&&otherBodies){
         const auto h=jobGlue->hostile();
         mod::shotaim::Gate g;g.optedIn=h.optedIn;g.hostileRun=h.hostileRun;g.running=h.running;g.inWorld=h.inWorld;g.down=h.down;g.safeZone=h.safeZone;g.level=h.damage;
         want=mod::shotaim::active(g);
         if(want){
             mod::hudmarkers::Camera cam;bool got=false;
#ifdef MOD_FAKE_NETWORK
             if(fakeCamera){cam=*fakeCamera;got=true;st.aimFrameAt=ss::clock();}
#else
             got=mod::hudmarkers::camera(cam);
             if(got&&cam.frame!=st.aimFrame){st.aimFrame=cam.frame;st.aimFrameAt=ss::clock();}   // the shot's clock when the HUD's camera last moved on
#endif
             double fwd[3]={};
             if(got&&mod::shotaim::forward(cam.rot,fwd)){
                 camera=true;
                 {static uint64_t camLoggedAt=0;   // one line a second while the aim has a camera: the lab reads where the player looks (the placement of a rival in the smoke)
                  if(now>=camLoggedAt+1000){camLoggedAt=now;char b[240];std::snprintf(b,sizeof b,"SHOTAIM camera at %.3f %.3f %.3f fwd %.4f %.4f %.4f frame %llu\n",cam.at[0],cam.at[1],cam.at[2],fwd[0],fwd[1],fwd[2],(unsigned long long)cam.frame);note(b);}}
                 av.t=st.aimFrameAt;st.looks=std::atan2(fwd[0],fwd[1]);for(int k=0;k<3;++k){av.cam.at[k]=cam.at[size_t(k)];av.cam.fwd[k]=fwd[k];}
                 for(uint64_t id:jobGlue->rivalIds()){
                     const uint64_t body=otherBodies->entity(id);uint64_t flags=0;
                     if(!body||!sampler->read(body+mod::gear::Flags,&flags,8)||!(flags&mod::gear::FlagVisible))continue;
                     const auto pose=mod::puppet::readEntityPose(*sampler,body);if(!(pose.available&&pose.coherent))continue;
                     mod::shotaim::Body b;b.id=id;for(int k=0;k<3;++k)b.base[k]=b.top[k]=pose.position[size_t(k)];b.base[2]+=mod::shotaim::BaseUpM;
                     const auto* seen=shownOf(id);b.top[2]+=seen&&(seen->render.state.flags&ds::Crouch)?mod::shothit::CrouchedMetres:mod::shotaim::TopUpM;   // over a wall they fire at nothing
                     av.bodies.push_back(b);}
                 const double cx=av.cam.at[0],cy=av.cam.at[1],cz=av.cam.at[2];
                 std::sort(av.bodies.begin(),av.bodies.end(),[&](const mod::shotaim::Body& a,const mod::shotaim::Body& b){
                     auto d=[&](const mod::shotaim::Body& x){const double dx=x.base[0]-cx,dy=x.base[1]-cy,dz=x.base[2]-cz;return dx*dx+dy*dy+dz*dz;};return d(a)<d(b);});
                 if(av.bodies.size()>mod::shotaim::MaxBodies)av.bodies.resize(mod::shotaim::MaxBodies);
                 bodies=av.bodies.size();}
             else ++st.aimNoCamera;}}
     {   // one line when the state behind the aim changes: why it is on or off (the first blocking reason)
         const auto h=jobGlue?jobGlue->hostile():mod::hostile::Facts{};
         mod::shotaim::Gate g;g.optedIn=h.optedIn;g.hostileRun=h.hostileRun;g.running=h.running;g.inWorld=h.inWorld;g.down=h.down;g.safeZone=h.safeZone;g.level=h.damage;
         const std::string w=!config.hostile?"hostile is off in the config":!jobGlue?"no job runner":!otherBodies?"no bodies for other players":mod::shotaim::why(g);
         char b[320];std::snprintf(b,sizeof b,"HOSTILE state: level %s, opted in %s, hostile run %s, running %s, in world %s, down %s, safe zone %s; aim %s%s%s\n",
             mod::hostiledmg::levelName(h.damage),h.optedIn?"yes":"no",h.hostileRun?"yes":"no",h.running?"yes":"no",h.inWorld?"yes":"no",h.down?"yes":"no",h.safeZone?"yes":"no",
             w.empty()?"on":"off: ",w.c_str(),"");
         if(w!=aimWhy_||h.damage!=aimLevel_){aimWhy_=w;aimLevel_=h.damage;note(b);}}
     shotAimWantCamera=want;ss::setAim(av);
     const int state=!want?0:camera?2:1;
     if(state!=st.aimState){
         st.aimState=state;
         note(want?(camera?("SHOTAIM on: our rounds are aimed at the bodies of "+std::to_string(bodies)+" rival(s) the camera ray passes within 0.3 m of\n").c_str():"SHOTAIM on, but no camera read yet (the HUD's camera call)\n"):"SHOTAIM off\n");}
     for(const auto& l:ss::takeAimLines()){
         if(l.verdict==mod::shotaim::Verdict::none){
             std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"SHOTAIM not at a body: ";
             if(l.missId)o<<"the nearest is "<<l.missId<<", its axis "<<l.miss<<" m from the camera ray (the ray's nearest point to it is "<<l.missAlong<<" m along; a body counts within "<<mod::shotaim::RadiusM<<" m)\n";
             else o<<"no body in the view (no rival drawn, or none between "<<mod::shotaim::MinM<<" and "<<mod::shotaim::MaxM<<" m along the ray)\n";
             note(o.str().c_str());continue;}
         std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"SHOTAIM "<<mod::shotaim::name(l.verdict)<<" at "<<l.target<<" (the camera ray passes it at "<<l.along<<" m; the game's round met it at "<<(l.meet>1e8?-1.0:l.meet)<<" m, "<<l.gap<<" m apart)";
         if(l.verdict==mod::shotaim::Verdict::fixed)o<<": turned "<<std::setprecision(1)<<l.degrees<<" deg onto the body";
         if(l.verdict==mod::shotaim::Verdict::tooBig){if(l.measured>=0)o<<": the turn would be "<<std::setprecision(1)<<l.measured<<" deg, the limit "<<l.limit<<" deg (hostile_aim_degrees)";else o<<": the muzzle is at the body";}
         if(l.hits&&l.verdict!=mod::shotaim::Verdict::fixed)o<<"; it hits "<<l.hits<<" as it is";
         o<<"\n";note(o.str().c_str());}}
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
        s.id=++st.nextId;s.weapon=weapon;s.magazine=magazine;s.target=c.target;if(c.target)st.atClock=mod::overlay::clock();
        if(weapon&&st.pull.first(c.ms,weapon))s.flags|=sr::Muzzle;
        const double age=clock-c.ms;s.ageMs=uint16_t(age<0?0:age>60000?60000:age);
        if(haveMe)ss::anchorShot(s,myRoot,myYaw);
        if(st.capNoted++<8){   // D4: the shot as this game sends it (origin, direction, the anchor from the drawn root)
            std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"SHOTCAP id "<<s.id<<" attack 0x"<<std::hex<<s.attack<<std::dec
                <<" weapon "<<int(s.weapon)<<" mag "<<int(s.magazine)<<" origin "<<s.origin[0]<<" "<<s.origin[1]<<" "<<s.origin[2]
                <<" dir "<<s.dir[0]<<" "<<s.dir[1]<<" "<<s.dir[2]<<" speed "<<s.speed<<" anchor "<<s.anchor[0]<<" "<<s.anchor[1]<<" "<<s.anchor[2]
                <<" yaw "<<s.yaw<<" flags "<<int(s.flags)<<"\n";note(o.str().c_str());}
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
            if(s.target==config.playerId)shotAt(n.player,s,now);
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
        if(ss::replay(p,it.source,why)){
            ++st.replayed;
            if(st.replayNoted++<8){   // D4: where the tracer was made: the drawn body root, its yaw, the origin actually used
                std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"SHOTR from "<<it.source<<" id "<<it.shot.id<<" attack 0x"<<std::hex<<it.shot.attack<<std::dec
                    <<" origin "<<p.origin[0]<<" "<<p.origin[1]<<" "<<p.origin[2]<<" dir "<<it.shot.dir[0]<<" "<<it.shot.dir[1]<<" "<<it.shot.dir[2]
                    <<" body "<<root[0]<<" "<<root[1]<<" "<<root[2]<<" bodyyaw "<<yaw<<" anchor "<<it.shot.anchor[0]<<" "<<it.shot.anchor[1]<<" "<<it.shot.anchor[2]
                    <<" have_body "<<(in.haveBody?"yes":"no")<<"\n";note(o.str().c_str());}}
        else refuse(why);}
    if(now>=st.notedAt+30000&&(st.sent||st.heard||(config.puppetProbe&&online))){
        st.notedAt=now;const auto s=ss::stats();
        std::string r;for(const auto& [k,v]:st.refusals)r+=" ["+k+" "+std::to_string(v)+"]";
        note(("SHOTS sent "+std::to_string(st.sent)+" heard "+std::to_string(st.heard)+" replayed "+std::to_string(st.replayed)+" refused "+std::to_string(st.refused)+r
            +" dupes "+std::to_string(st.dupes)+" rate-dropped "+std::to_string(st.rateDropped)+"; hits dropped "+std::to_string(s.droppedHits)+", BT reactions "+std::to_string(s.btDropped)
            +", on our Sam dropped "+std::to_string(s.samDropped)
            +"; on our Sam: landed "+std::to_string(s.samWhy[0])+" not at him "+std::to_string(s.samWhy[1])+" no position for him "+std::to_string(s.samWhy[7])+" off "+std::to_string(s.samWhy[2])+" level "+std::to_string(s.samWhy[3])+" run state "+std::to_string(s.samWhy[4])+" budget "+std::to_string(s.samWhy[5])+" unread "+std::to_string(s.samWhy[6])+" landed with the game's own amount "+std::to_string(s.samWhy[8])+" last amount "+std::to_string(s.samAmount)+", last hit "+(s.samKnown?std::to_string(s.samMissM)+" m from his centre":std::string("never judged"))
            +"; aim re-aimed "+std::to_string(s.aim[0])+" not at a body "+std::to_string(s.aim[1])+" nearer "+std::to_string(s.aim[2])+" not along camera "+std::to_string(s.aim[3])+" too big "+std::to_string(s.aim[4])+" stale "+std::to_string(s.aimStale)+" no camera "+std::to_string(st.aimNoCamera)+"\n").c_str());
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
// A round of that player's was turned onto this one's body when it was fired: did it hit him here?
void Runtime::shotAt(uint64_t player,const mod::shotrules::Shot& s,uint64_t now){
    namespace sh=mod::shothit;auto& st=*shotsState;const auto* run=jobGlue?jobGlue->runner():nullptr;if(!run)return;
    if(!mod::shotsync::attackListed(mod::shotsync::liveReader(),mod::shotsync::registry(),s.attack))return;   // no weapon of the game fires such a round
    const auto h=jobGlue->hostile();sh::Facts f;f.on=jobGlue->shoots()&&h.running&&h.inWorld&&!h.down&&!inEvent&&!jobBack.left(now)&&!godmode.isOn()&&!picksGive(mod::pickkinds::Id::Shield);f.foe=run->foe(player);f.safe=h.safeZone||(st.backAt&&now<st.backAt+sh::ShelterMs);f.hitCap=h.hitCap;f.budget=h.budget;f.each=h.roundBlood;
    sh::Round r;r.weapon=s.weapon;for(size_t i=0;i<3;++i){r.from[i]=s.origin[i];r.way[i]=double(s.dir[i]);}
    if(const auto* o=shownOf(player)){const auto at=mod::puppet::fromState(o->render.state.position,o->render.state.yaw).position;r.shooter=at;f.shooterSafe=run->sheltered(player,{at[0],at[2],at[1]});}
    const auto ray=rays();const auto v=sh::judge(r,st.trail,f,st.hitBudget,mod::shotsync::clock(),[&](const sh::Vec3& a,const sh::Vec3& b){if(!ray)return true;const auto hit=ray(a,b,mod::groundz::WalkLayer);return !hit||hit->empty();});
    ++st.judged[size_t(v.why)];
    if(v.why==sh::Why::Hit){st.owed+=v.blood;st.hitBy=player;st.hitAt=now;st.hitFrom=r.from;}
    if(const uint64_t of=run->startedMs();st.notedOf!=of){st.notedOf=of;st.claimsNoted=0;}   // the first of every match, not of the evening
    if(++st.claimsNoted<=24||st.claimsNoted%50==0){char b[220];std::snprintf(b,sizeof b,"SHOTAT round of %llu, weapon %u: %s, %.2f m from him, %.0f m away, blood %.0f\n",(unsigned long long)player,unsigned(s.weapon),sh::name(v.why),v.metres,v.along,double(v.blood));note(b);}}
// Who hit him last, a moment ago: his knock-out is that one's.
uint64_t Runtime::shotLast(uint64_t now){auto& st=*shotsState;const uint64_t by=st.hitAt&&now<st.hitAt+8000?st.hitBy:0;st.hitAt=0;st.outBy=by;return by;}
uint64_t Runtime::shotOutBy() const {return shotsState->outBy;}
void Runtime::shotBy(uint64_t player,uint64_t now){auto& st=*shotsState;st.hitBy=player;st.hitAt=now;}
// Whether another player's monster or giant can do anything to him now, as with a round: not in a base, not while he is out or has only just come back, and never one of his own side's.
bool Runtime::blowReaches(uint64_t by,const std::array<double,3>& at,uint64_t now) const {
    const auto* run=jobGlue?jobGlue->runner():nullptr;if(!by||!run)return true;
    return !run->ally(by)&&!jobBack.left(now)&&!(shotsState->backAt&&now<shotsState->backAt+mod::shothit::ShelterMs)&&!run->sheltered(jobGlue->self(),{at[0],at[2],at[1]});}
void Runtime::shotBack(uint64_t now){shotsState->backAt=now;}
// The lab: rounds sent as his own weapon's are, at the nearest foe that is drawn here, whom they are turned onto; no bullet of the game flies in this game.
void Runtime::shotTest(unsigned what){
    auto& st=*shotsState;const auto* run=jobGlue?jobGlue->runner():nullptr;const auto me=anchorNow();if(!run||!me.pose.available||!otherBodies){note("SHOTTEST nobody to shoot at\n");return;}
    double least=1e9,to[3]={};uint64_t who=0;for(const auto id:run->players()){if(!run->foe(id))continue;double root[3]={};float yaw=0;if(!bodyAt(*sampler,otherBodies->entity(id),root,yaw))continue;
        const double d=std::hypot(root[0]-me.pose.position[0],root[1]-me.pose.position[1]);if(d<least){least=d;who=id;for(int i=0;i<3;++i)to[i]=root[i];}}
    if(!who){note("SHOTTEST nobody to shoot at\n");return;}
    const unsigned weapon=what/1000%256,beside=what%1000>=500,rounds=std::min(40u,what%500);const double from[3]={me.pose.position[0],me.pose.position[1],me.pose.position[2]+1.4};
    double way[3]={to[0]-from[0],to[1]-from[1],to[2]+1.1-from[2]};const double n=std::sqrt(way[0]*way[0]+way[1]*way[1]+way[2]*way[2]);if(beside){way[0]-=way[1]/n*1.5;way[1]+=way[0]/n*1.5;}
    double myRoot[3]={};float myYaw=0;bodyAt(*sampler,me.entity,myRoot,myYaw);
    for(unsigned i=0;i<rounds;++i){mod::shotrules::Shot s;s.id=++st.nextId;s.attack=1;s.weapon=uint8_t(weapon);s.speed=900;s.target=who;for(int k=0;k<3;++k){s.origin[k]=from[k];s.dir[k]=float(way[k]/n);}mod::shotsync::anchorShot(s,myRoot,myYaw);if(st.out.size()<ShotsState::OutMax)st.out.push_back(s);}
    st.atClock=mod::overlay::clock();char b[160];std::snprintf(b,sizeof b,"SHOTTEST %u rounds of weapon %u at %llu, %.0f m away%s\n",rounds,weapon,(unsigned long long)who,least,beside?", beside him":"");note(b);}
// For the picture: his hits and theirs.
bool Runtime::shotPaint(mod::overlay::Scene& scene) const {
    const auto& st=*shotsState;const double t=mod::overlay::clock();scene.fire={st.atClock,st.hurtClock,st.hurtTurn,st.hurtPart};return (st.atClock>0&&t<st.atClock+.4)||(st.hurtClock>0&&t<st.hurtClock+1.3);}
// What they cost him, by the game's own setter. In a match he is brought back from the floor (comeback.h); anywhere else a fifth stays.
void Runtime::shotBlood(uint64_t now){
    auto& st=*shotsState;const float loss=st.owed;st.owed=0;(void)now;if(!(loss>0))return;
    const auto me=anchorNow();if(!cache.available||cache.gated||inEvent||!me.entity||!rescueReady())return;
    const uint64_t status=rescueApi->status(me.entity);float v=0,m=0;if(!status||!rescueApi->read(status,v,m)||!(m>1)||!(v>0))return;
    const auto* run=jobGlue?jobGlue->runner():nullptr;const auto* p=run?mod::jobs::pointsOf(run->job(),run->stage()):nullptr;
    const auto left=p&&p->back&&run->state()==mod::jobs::State::Running?std::optional<float>(std::max(1.f,v-loss)):mod::hostiledmg::bloodAfter(v,m,loss);if(!left){++st.bloodSkipped;return;}
    const bool ok=rescueApi->set(status,*left);++st.bloodTaken;
    if(me.pose.available){const double way=std::atan2(st.hitFrom[0]-me.pose.position[0],st.hitFrom[1]-me.pose.position[1])-st.looks;st.hurtTurn=float(std::atan2(std::sin(way),std::cos(way)));st.hurtPart=loss/m;st.hurtClock=mod::overlay::clock();}
    if(st.bloodTaken<=24){char b[200];std::snprintf(b,sizeof b,"SHOTAT blood %.0f -> %.0f%s\n",double(v),double(*left),ok?"":"; the game's setter refused");note(b);}}
void Runtime::tickThrows(uint64_t now){
    if(!config.shotSync||!crowd)return;
    auto& st=*shotsState;auto& th=st.throws;
    th.expire(double(now));   // the bounded receiver lifecycle on the game-thread clock: stale ends, retained ends retire, owners leave
    const bool online=crowd->client().online();
    // The lab's test war shell (`warshelltest`): received from a test source as if another player's, on this tick's clock.
    if(st.warTest.on)warTestStep(now);
    // Receiver-only visual placement and cleanup (throwprops.h): exact throw props (throw_props_apply, opt-in) and the other
    // players' war shells (war_shells_draw: a stand-in carrier with the shell's own effects).
    const bool drawWar=config.warShellsDraw;
    if((config.throwPropsApply||drawWar)&&config.gameThread&&sampler){
        const auto anchor=anchorNow();
        const bool settled=online&&inWorldNow()&&anchor.entity!=0&&anchor.pose.available&&!inEvent&&!photoGuard.paused();
        st.throwPropsPorter=anchor.entity;
        if(!st.throwProps&&!st.throwPropsFailed){
            mod::throwprops::Api api;
#ifdef MOD_FAKE_NETWORK
            {uint64_t next=0x60000000;
             api.begin=[next](const mod::held::Prop&,const mod::puppet::Transform&)mutable->uint64_t{return next+=0x10;};
             api.poll=[](uint64_t tok,uint64_t& e)->mod::held::Poll{e=tok+8;return mod::held::Poll::Ready;};
             api.place=[](uint64_t,const mod::puppet::Transform&){return true;};
             api.visible=[](uint64_t,bool){};
             api.end=[](uint64_t,uint64_t){};
             api.alive=[](uint64_t){return true;};
             st.throwProps=std::make_unique<mod::throwprops::Manager>(std::move(api));}
#else
            try{
                api=mod::throwprops::nativeApi(*sampler,[this]{return shotsState->throwPropsPorter;},[this](const std::string& row){note(row.c_str());});
                if(drawWar)warShellEffects(api);
                st.throwProps=std::make_unique<mod::throwprops::Manager>(std::move(api));
                note(config.throwPropsApply?"THROWPROPS on: exact cinematic props placed for received throws (unsupported kinds fail closed)\n"
                                           :"THROWPROPS on for war shells only: a stand-in carrier with the shell's own effects\n");
            }catch(const std::exception& e){
                st.throwPropsFailed=true;
                note((std::string("THROWPROPS off: ")+e.what()+"\n").c_str());
            }
#endif
        }
        if(st.throwProps){
            mod::throwprops::Frame f;
            f.settled=settled;f.world=anchor.entity;f.self=config.playerId;f.nowMs=now;f.warShells=drawWar;
            if(anchor.pose.available)f.sam=anchor.pose.position;
            st.throwProps->tick(config.throwPropsApply,f,th.table());
            const auto& pc=st.throwProps->counters();
            if(now>=st.throwPropsNotedAt+30000&&(pc.begun||pc.unsupported||pc.badOwner||pc.tooFar||pc.expired||pc.capFull||pc.failed||pc.lost)){
                st.throwPropsNotedAt=now;
                note(("THROWPROPS active "+std::to_string(st.throwProps->active())+" ready "+std::to_string(st.throwProps->ready())
                    +" begun "+std::to_string(pc.begun)+" realized "+std::to_string(pc.realized)+" placed "+std::to_string(pc.placed)
                    +" ended "+std::to_string(pc.ended)+" unsupported "+std::to_string(pc.unsupported)+" bad_owner "+std::to_string(pc.badOwner)
                    +" far "+std::to_string(pc.tooFar)+" expired "+std::to_string(pc.expired)+" cap_full "+std::to_string(pc.capFull)
                    +" failed "+std::to_string(pc.failed)+" lost "+std::to_string(pc.lost)
                    +" | war drawn "+std::to_string(pc.warDrawn)+" flights "+std::to_string(pc.flights)+" bursts "+std::to_string(pc.impacts)
                    +" burst_done "+std::to_string(pc.burstsDone)+" bursting "+std::to_string(st.throwProps->bursting())
                    +" effects "+std::to_string(st.warEffects)+" looks "+std::to_string(st.warLooks)+" (exact "+std::to_string(st.warLooksExact)+")"
                    +" no_look "+std::to_string(st.warLookMissing)+"\n").c_str());
            }
        }
    } else if(st.throwProps){
        const auto anchor=anchorNow();
        mod::throwprops::Frame f;f.settled=false;f.world=anchor.entity;f.self=config.playerId;f.nowMs=now;
        st.throwProps->tick(false,f,th.table());
    }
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

#ifndef MOD_FAKE_NETWORK
// The shell's own effects on a war shell's carrier (warshell.h "The receiver"): the look of the shell resource this game's own
// launcher with that tag uses (or the newest learned), the game's own effect call on our carrier, each effect checked first.
void Runtime::warShellEffects(mod::throwprops::Api& api){
    namespace ws=mod::warshell;
    auto& st=*shotsState;
    if(!st.warEffectTried){
        st.warEffectTried=true;
        try{st.warEffect=ws::nativeEffect(*sampler);note("WARSHELLS draw: the shell's own effects are put on the carriers (the game's effect call)\n");}
        catch(const std::exception& e){st.warEffectWhy=e.what();note(("WARSHELLS draw: effects off ("+st.warEffectWhy+"); the carriers are drawn bare\n").c_str());}}
    if(!st.warEffect)return;
    auto look=[this](uint16_t tag,ws::Look& l)->bool{
        auto& st=*shotsState;bool exact=false;
        const uint64_t res=st.warLaunchers.find(tag,&exact);
        const auto why=ws::readLook([this](uint64_t a,void* p,size_t n){return sampler->read(a,p,n);},sampler->base,res,l);
        if(why!=ws::LookWhy::Ok){
            ++st.warLookMissing;
            if(st.warLookNoted<8){++st.warLookNoted;std::ostringstream o;o<<"WARSHELLS draw: tag 0x"<<std::hex<<tag<<std::dec<<" drawn bare: "<<ws::lookWhyText(why)<<" (launchers "<<st.warLaunchers.size()<<")\n";note(o.str().c_str());}
            return false;}
        ++st.warLooks;if(exact)++st.warLooksExact;
        if(st.warLookNoted<8){++st.warLookNoted;std::ostringstream o;o<<"WARSHELLS draw: tag 0x"<<std::hex<<tag<<" resource 0x"<<l.resource<<std::dec<<" ("<<(exact?"its launcher's":"the newest learned")
            <<") flight effects "<<l.flightN<<" impact effects "<<l.impactN<<(l.impactFromExplosion?" (from the explosion's components)":"")<<" hold "<<l.holdMs<<" ms\n";note(o.str().c_str());}
        return true;};
    auto put=[this](uint64_t entity,uint64_t effect){
        auto& st=*shotsState;
        if(!mod::warshell::effectResource([this](uint64_t a,void* p,size_t n){return sampler->read(a,p,n);},sampler->base,effect))return false;
        if(!st.warEffect(entity,effect))return false;
        ++st.warEffects;return true;};
    api.flight=[look,put](uint64_t entity,uint16_t tag){
        ws::Look l;if(!look(tag,l))return;
        for(size_t i=0;i<l.flightN;++i)put(entity,l.flight[i]);};
    api.impact=[look,put](uint64_t entity,uint16_t tag)->uint32_t{
        ws::Look l;if(!look(tag,l))return 0;
        size_t n=0;for(size_t i=0;i<l.impactN;++i)n+=put(entity,l.impact[i])?1:0;
        return n?l.holdMs:0;};
}
#else
void Runtime::warShellEffects(mod::throwprops::Api&){}
#endif
// The lab's test war shell: straight down from `from` to `to` in durMs, one sample every 100 ms, then an End that says it burst.
void Runtime::warTestStep(uint64_t now){
    namespace tr=mod::throwrules;
    auto& st=*shotsState;auto& w=st.warTest;
    if(now<w.lastMs+100)return;
    w.lastMs=now;
    const double t=now>=w.start?double(now-w.start)/double(w.durMs):0.0;
    tr::Sample s;s.kind=tr::Kind::WarShell;s.id=w.id;s.seq=++w.seq;s.flags=tr::FlagTest;s.ageMs=tr::ageOf(double(now-w.start));
    const double k=t>1?1:t;
    for(int i=0;i<3;++i){s.pos[i]=float(w.from[i]+(w.to[i]-w.from[i])*k);s.vel[i]=float((w.to[i]-w.from[i])/(double(w.durMs)/1000.0));}
    if(t>=1){s.type=tr::Type::End;s.flags|=tr::FlagImpact;for(float& v:s.vel)v=0;w.on=false;}
    const auto payload=tr::encode(&s,1);
    const bool taken=!payload.empty()&&st.throws.receive(ShotsState::WarTestSource,payload.data(),payload.size(),double(now));
    if(!taken||!w.on){std::ostringstream o;o<<"WARSHELLS test shell "<<w.id<<(taken?(w.on?" sample":" burst"):" refused")<<" at "<<s.pos[0]<<","<<s.pos[1]<<","<<s.pos[2]<<"\n";note(o.str().c_str());if(!taken)w.on=false;}
}
}
