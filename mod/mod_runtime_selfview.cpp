// The self view (selfview.h, docs/design/character-choice.md 3.8 and stage 9): with self_character on and a character other than
// Sam picked, this player sees themself as that character. Every game-thread tick, after the other players' bodies:
//   1. the facts (the game state, the clothes change, whether the game hides Sam itself) go through the gate;
//   2. when the body does not stand in for Sam any more, our bit leaves the porter's mask FIRST (and a bit left over is repaired);
//   3. charbody.h keeps one body for the own pick: made 60 m under the porter with its collision off and checked, left there and
//      visible while it is put in the animate hook and gets its first poses (so its bind pose is never seen), then placed on the
//      porter every tick while the gate shows, hidden while the gate only hides, removed for a load, the room, a cutscene or a
//      game over (and made again after the quiet time);
//   4. the porter's own pose of this frame (the model's current pose record, the one the game made last frame) is published for
//      the body, which the animate hook writes in the body's next update (the latch and fit of charpose.h for another skeleton);
//   5. only then, when the body is on the porter, visible and posed lately, our bit goes on the porter's mask: Sam's meshes are
//      hidden, his gear keeps drawing on his (invisible) skeleton;
//   6. the throw guard watches the porter while the body stands in; two bad seconds take the body away (Sam shown) for this world,
//      a second trip of the same body for the session.
// Stage 7's seam: selfBodyOf() is the self body's entity while it stands in for the porter (0 otherwise); gear placed for the
// self body follows it from there (see the comment at the end of tickSelfView).
#include "runtime_selfview.h"
#include "runtime_enemyanim.h"
#include "runtime_chargear.h"
#include "character_rules.h"
#include "collide.h"
#include "cutstate.h"
#include "double.h"
#include "skeleton.h"
#include "carry_place.h"
#include "chargear.h"
#include <cmath>
#include <sstream>
namespace mod_runtime {
namespace {
namespace sv=mod::selfview;
constexpr uint64_t StatsMs=5000;
bool readPtr(mod::discovery::Sampler& s,uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&s.read(at,&v,8);}
// An entity's SkinnedModel, its skeleton and its current pose record (the local joints the game made last).
bool modelOf(mod::discovery::Sampler& s,uint64_t entity,uint64_t& model,uint64_t& skeleton,uint64_t* joints=nullptr){
    int32_t k=0;model=skeleton=0;
    if(!entity||!readPtr(s,entity+mod::game::Entity::Model,model)||!model||!s.read(model+mod::game::SkinnedModel::PoseIndex,&k,4)||k<0||k>1
       ||!readPtr(s,model+mod::game::SkinnedModel::skeletonOf(k),skeleton)||!skeleton)return false;
    if(joints&&(!readPtr(s,model+mod::game::SkinnedModel::jointsOf(k),*joints)||!*joints))return false;
    return true;}
bool jointNames(mod::discovery::Sampler& s,uint64_t skeleton,uint16_t joints,std::vector<std::string>& names){
    uint64_t list=0;names.clear();
    if(!readPtr(s,skeleton+mod::game::Skeleton::Joints,list)||!list)return false;
    for(uint16_t j=0;j<joints;++j){uint64_t at=0;char text[mod::charbody::MaxName+1]{};
        if(!readPtr(s,list+mod::charbody::JointStride*j,at)||!s.read(at,text,mod::charbody::MaxName))return false;
        names.push_back(text);}
    return true;}
double gap(const std::array<double,3>& a,const std::array<double,3>& b){return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
}
namespace {
using SelfState=Runtime::SelfViewState;
}
// The porter's own pose of this frame on the board for body `e` (p.posed), and the body's identity for the poser.
void selfPose(Runtime& r,uint64_t porter,uint64_t e,mod::charpose::Player& p){
    auto& st=*r.selfState;auto& s=*r.sampler;
    const auto* samShape=r.poseShape(porter);const auto* bodyShape=r.poseShape(e);
    uint64_t sm=0,ss=0,sj=0,bm=0,bs=0;
    if(!samShape||!bodyShape||!modelOf(s,porter,sm,ss,&sj)||!modelOf(s,e,bm,bs))return;
    p.body.entity=e;p.body.model=bm;p.body.skeleton=bs;p.body.joints=bodyShape->joints;p.sameSkeleton=bs==ss;
    if(ss!=st.samSkeleton){std::vector<std::string> names;if(jointNames(s,ss,samShape->joints,names)){st.samNames=std::move(names);st.samSkeleton=ss;}}
    std::vector<float> rec(size_t(samShape->joints)*12);
    if(bodyShape->layout!=samShape->layout||bodyShape->joints!=samShape->joints||!s.read(sj,rec.data(),rec.size()*sizeof(float))){++st.unreadable;return;}
    if(auto pose=mod::skeleton::fromRecords(rec.data(),samShape->joints,samShape->layout,samShape->hips,samShape->importance,size_t(1)<<20)){
        mod::enemypose::Snapshot snap;
        if(mod::skeleton::toSnapshot(*pose,e,1.0f,snap)&&r.characterPoseBoard().publish(e,snap)){p.posed=true;++st.published;}}}
// The latch, the fit and the hook registration of a body of this player (charpose.h).
std::unique_ptr<mod::charpose::Poser> selfPoser(Runtime& r,const char* tag){
    mod::charpose::Settings cs;cs.poseWaitMs=r.config.characterPoseWaitMs;cs.params.latchFrames=r.config.characterLatchFrames;
    mod::charpose::Api api;
    api.add=[](const mod::animpose::Registration& r){auto* hk=mod::animpose::hook();return hk&&hk->add(r);};
    api.remove=[&r](uint64_t model){auto* hk=mod::animpose::hook();if(!hk)return true;const bool ok=hk->remove(model);if(!ok)r.animState->animLeft.insert(model);return ok;};
    api.counts=[](uint64_t model,uint64_t& w,uint64_t& r){if(auto* hk=mod::animpose::hook())hk->bodyCounters(model,w,r);};
    api.names=[&r](const mod::charpose::Target& t,std::vector<std::string>& n){return r.sampler&&jointNames(*r.sampler,t.skeleton,t.joints,n);};
    api.readLocal=[&r](const mod::charpose::Target& t,mod::charfit::Frame& fr){
        uint64_t b=0;int32_t k=0;
        if(!r.sampler||!t.model||!r.sampler->read(t.model+mod::game::SkinnedModel::PoseIndex,&k,4)||k<0||k>1||!readPtr(*r.sampler,t.model+mod::game::SkinnedModel::jointsOf(k),b)||!b)return false;
        std::vector<float> rec(size_t(t.joints)*12);
        if(!r.sampler->read(b,rec.data(),rec.size()*sizeof(float)))return false;
        fr.assign(t.joints,mod::charfit::Joint{});
        for(size_t j=0;j<t.joints;++j){const float* x=&rec[12*j];fr[j].q={x[0],x[1],x[2],x[3]};fr[j].t={x[4],x[5],x[6]};fr[j].s={x[8],x[9],x[10]};}
        return true;};
    api.log=[&r,tag=std::string(tag)](const std::string& s){r.note((tag+s).c_str());};
    return std::make_unique<mod::charpose::Poser>(std::move(api),cs);}
namespace {
// Where the backpack's copy sits against the body, both as the last frame drew them: read before the body is moved.
void packSeen(Runtime& r){
    r.selfState->packRel=r.packAgainst(mod::chargear::SelfGearKey,r.selfBodyOf());}
// The cases go with the body, where it stands now: the copy itself moves only in the game's next update.
void casesFollow(Runtime& r,const mod::puppet::Transform& at){
    auto& st=*r.selfState;
    if(st.packRel&&r.stacks)r.stacks->follow(mod::chargear::SelfGearKey,mod::carryplace::compose(at,*st.packRel));}
}
uint64_t Runtime::selfBodyOf() const {
    const auto& st=*selfState;
    return st.onSam&&st.masked&&!st.camNear&&st.bodies?st.bodies->shownEntity(SelfViewState::Key):0;}
uint64_t Runtime::selfBodyLive() const {
    const auto& st=*selfState;
    return st.bodies&&st.bodies->state(SelfViewState::Key)==mod::charbody::State::Live?st.bodies->entity(SelfViewState::Key):0;}
void Runtime::selfViewDrop(const char* why){
    menuFigureDrop();
    auto& st=*selfState;
    if(st.masked&&st.api&&st.api->reason){st.api->reason(st.masked,false);++st.clears;}   // checked: a porter that does not read as one is not written
    st.masked=0;st.onSam=false;st.camNear=false;st.armed=false;selfViewWantCamera=false;
    if(st.poser)st.poser->forget();
    if(st.bodies&&st.bodies->size()){st.bodies->clear();note((std::string("SELFVIEW Sam shown again and the body taken away: ")+why+"\n").c_str());}
    st.ready.reset();st.guard.clear();}
void Runtime::tickSelfView(uint64_t now){
    struct GearGuard{Runtime& r;~GearGuard(){charGearSelfHide(r);}} gearGuard{*this};   // on every way out: the own gear follows selfBodyOf() of the final state
    auto& st=*selfState;
    st.armed=false;
    if(!sampler)return;
    packSeen(*this);
    // The own pick, once: the same reading of my_character and the server's rule as the character event others get.
    if(!st.started){st.started=true;
        characters::Rule rule;std::string why;
        if(!characters::parseRule(config.characters,rule,why))rule.kind=characters::Rule::Kind::SamOnly;
        st.pick=mod::characterrules::chooseOwn(config.myCharacter.c_str(),rule).id;
        const auto* b=characters::findById(st.pick);
        if(config.selfCharacter&&st.pick!=characters::SamId)note(("SELFVIEW on: this player sees themself as "+std::string(b?b->key:"?")+" (self_character)\n").c_str());
        else note((std::string("SELFVIEW off: ")+(config.selfCharacter?"the own character is Sam":"self_character is off")+"\n").c_str());}
    const bool wanted=config.selfCharacter&&st.pick!=characters::SamId;
    if(!wanted&&!st.masked&&!(st.bodies&&st.bodies->size()))return;   // a player who kept Sam: nothing is read or written
    if(!st.apiTried){st.apiTried=true;
        try{st.api=mod::selfview::nativeApi(*sampler);note("SELFVIEW mesh controller checked: Sam is hidden through his global part mask (reason 63)\n");}
        catch(const std::exception& e){note((std::string("SELFVIEW unavailable: ")+e.what()+" (you see yourself as Sam)\n").c_str());
            health.unavailable("self_character","you see yourself as Sam: this game's mesh controller differs",mod::nowMs());}}
    if(!st.api)return;
    const bool hook=animHookUp();
    if(!hook&&!st.toldHook){st.toldHook=true;note("SELFVIEW waits: the animate hook is not installed (partner_skeleton off or skeleton_backend handlers); you see yourself as Sam\n");}
    const auto anchor=anchorNow();
    const uint64_t porter=anchor.entity;
    // A new porter is a new world: our bit is cleared on the old one if it still reads as a porter, the refusal of this world ends.
    if(porter!=st.porter){
        if(st.masked&&st.masked!=porter){st.api->reason(st.masked,false);++st.clears;st.masked=0;}
        if(porter)st.gate.newWorld();
        st.ready.reset();st.guard.clear();st.onSam=false;st.porter=porter;}
    // ---- 1. the facts and the gate
    sv::Facts f;f.setting=config.selfCharacter&&hook;f.pick=st.pick;f.porter=porter!=0;
    {const auto r=mod::cutstate::read(*sampler,0);f.gsKnown=r.gsKnown;f.gs=r.gs;}
    // Frozen: Photo Mode, the porter unreadable for now, the pause menus. Nothing is placed, the bit and the body stay as they are.
    const bool stopped=photoGuard.paused()||cache.gated||!anchor.pose.available||(f.gsKnown&&(f.gs&sv::GsPaused));
    f.frozen=stopped;
    sv::MaskRead m;
    if(porter){
        const int c=st.api->clothes(porter);f.clothesKnown=c>=0;f.clothesBusy=c==1;
        m=st.api->read(porter);
        uint64_t flags=0;const bool visible=sampler->read(porter+mod::game::Entity::Flags,&flags,8)&&(flags&mod::puppet::FlagVisible);
        const int scene=st.api->sceneHide();
        f.gameHides=!m.ok||m.root!=0||(m.global&~sv::ReasonBit)!=0||!visible||scene>0;
        if(!m.ok)f.porter=false;}
    const sv::Decision d=st.gate.step(f,now);
    // ---- 2. the bit off first, whenever the body does not stand in (and a bit left over: the repair)
    const bool bitSet=m.ok&&(m.global&sv::ReasonBit);
    if(stopped)st.ready.hold(now);
    if(!stopped||!d.show){const bool standing=d.show&&st.onSam&&st.ready.ready(now);
     if(sv::maskAct(d.show,standing,bitSet)==sv::MaskAct::Clear){
         if(st.api->reason(porter,false)){++st.clears;if(!st.masked){++st.repairs;note("SELFVIEW our bit was still on Sam's mask with no body standing in (a lost clear): cleared\n");}}
         st.masked=0;}}
    if(st.masked&&!bitSet&&m.ok)st.masked=0;   // the game wrote over it: set again below when the body still stands in
    // ---- 3. the body
    if(!st.bodies&&!st.bodiesTried&&d.keep){st.bodiesTried=true;
        try{auto api=mod::charbody::nativeApi(*sampler,[this]{return selfState->porter;},[this](const std::string& r){note(("SELFVIEW "+r).c_str());},[]{return processMb();});
            api.detach=[this](uint64_t entity){charGearDetach(*this,entity);if(selfState->poser)selfState->poser->detach(entity);};   // its gear copies come off first (stage 7)
            auto forget=api.forgetWorld;
            api.forgetWorld=[this,forget]{if(selfState->poser)selfState->poser->forget();if(forget)forget();};
            mod::characterrules::Settings s;s.loadMs=config.characterLoadMs;s.retries=config.characterRetries;s.retryS=config.characterRetryS;s.hideS=config.characterHideS;
            st.bodies=std::make_unique<mod::charbody::Bodies>(std::move(api),s,[this](const std::string& r){note(("SELFVIEW "+r).c_str());});}
        catch(const std::exception& e){note((std::string("SELFVIEW unavailable: ")+e.what()+" (you see yourself as Sam)\n").c_str());
            health.unavailable("self_character","you see yourself as Sam: the game's spawner calls differ",mod::nowMs());}}
    if(!st.bodies)return;
    mod::puppet::Transform sam;if(porter)sam=mod::puppet::transform(anchor.pose);
    // A new body's first stand-in also waits for the copies of the porter's gear on it (chargear.h SelfWait): meanwhile it stays latched
    // under the ground and Sam shows with his own pieces, never the character with the porter's pack drawing beside it.
    const bool ready=st.ready.ready(now)&&charGearSelfReady(*this,d.show&&st.ready.ready(now)&&!stopped&&porter,now);
    // The camera inside the body (selfview.h): the HUD's camera, wanted while the body may stand in; read in game axes, as Sam.
    selfViewWantCamera=d.keep&&porter!=0;
    {bool near=false;
        if(selfViewWantCamera&&!stopped&&porter){mod::hudmarkers::Camera cam;bool got=false;
#ifndef MOD_FAKE_NETWORK
            got=mod::hudmarkers::camera(cam);
#else
            if(fakeCamera){cam=*fakeCamera;got=true;}
#endif
            if(got)near=sv::cameraNear(st.camNear,sv::cameraGap(cam.at,sam.position));}
        else if(stopped)near=st.camNear;   // frozen: as it was
        if(near&&!st.camNear)++st.camNears;
        st.camNear=near;}
    std::vector<mod::charbody::Want> wants;
    bool onSam=false;
    if(d.keep&&porter){
        mod::charbody::Want w;w.player=SelfViewState::Key;w.id=st.pick;w.at=sam;
        if(stopped&&st.onSam)onSam=true;                                                  // frozen where it stands
        else if(d.show&&ready){onSam=true;                                               // stands in: on the porter
            if(st.camNear)w.at.position[2]-=mod::charbody::SpawnBelowMetres;}             // the camera inside it: under the ground, still posed
        else if(!ready)w.at.position[2]-=mod::charbody::SpawnBelowMetres;                 // not posed yet: visible, under the ground, while it latches
        else w.shown=false;                                                               // posed but not to be shown: hidden, kept
        wants.push_back(w);}
    mod::charbody::Context ctx;ctx.now=now;ctx.world=porter;
    ctx.stopped=stopped||!porter;
    ctx.event=sv::Gate::away(d.why)||d.why==sv::Why::Scene;   // (in a scene none is made; the one there is stays, hidden)
    st.bodies->tick(ctx,wants);
    const uint64_t body=st.bodies->shownEntity(SelfViewState::Key);
    if(const uint64_t e=st.bodies->entity(SelfViewState::Key);e!=st.poseEntity){if(st.poseEntity)characterPoseBoard().clear(st.poseEntity);st.poseEntity=e;}
    st.onSam=onSam&&body!=0;
    // ---- 4. the pose: the porter's own, for the body's next update
    if(const uint64_t e=st.bodies->entity(SelfViewState::Key);e&&st.bodies->state(SelfViewState::Key)==mod::charbody::State::Live&&hook){
        mod::charpose::Player p;p.player=SelfViewState::Key;p.shown=true;p.armSpreadDeg=characters::fitFor(st.bodies->id(SelfViewState::Key)).arm_spread_deg;
        if(porter&&anchor.pose.available)selfPose(*this,porter,e,p);
        if(!p.posed)characterPoseBoard().clear(e);
        if(!st.poser)st.poser=selfPoser(*this,"SELFVIEW ");
        st.poser->tick(now,{p},st.samNames);
        uint64_t writes=0,refused=0;
        if(auto* hk=mod::animpose::hook();hk&&st.poser->registered(SelfViewState::Key))hk->bodyCounters(p.body.model,writes,refused);
        if(!stopped)st.ready.feed(st.poser->registered(SelfViewState::Key),writes,now);
        if(auto* hk=mod::animpose::hook())hk->tick(now,!(d.why==sv::Why::Load||cache.gated),config.characterForceMs);   // forced updates (also in solo play, where the others' tick does not run)
    }else{
        if(st.poser&&st.poser->size())st.poser->tick(now,{},st.samNames);
        st.ready.feed(false,0,now);}
    // ---- 5. the bit on, once the body stands in
    bool standing=d.show&&st.onSam&&st.ready.ready(now);
    if(!stopped&&porter&&m.ok&&sv::maskAct(d.show,standing,st.masked!=0||bitSet)==sv::MaskAct::Set){
        if(st.api->reason(porter,true)){st.masked=porter;st.everSet=true;++st.sets;}}
    if(stopped)standing=standing||(d.show&&st.onSam&&st.masked);
    if(standing&&!st.toldShown){st.toldShown=true;++st.shows;
        const auto* b=characters::findById(st.pick);
        note(("SELFVIEW showing "+std::string(b?b->key:"?")+" in place of Sam (show "+std::to_string(st.shows)+", "+mod::charpose::modeText(st.poser?st.poser->mode(SelfViewState::Key):mod::charpose::Mode::Unposed)+")\n").c_str());}
    if(!standing&&st.toldShown){st.toldShown=false;note((std::string("SELFVIEW Sam shown again: ")+sv::whyText(d.show?sv::Why::Waiting:d.why)+"\n").c_str());}
    if(d.why!=st.told&&!(d.why==sv::Why::Shown||d.why==sv::Why::Hold)){note((std::string("SELFVIEW body not shown: ")+sv::whyText(d.why)+(d.keep?" (kept)":" (taken away)")+"\n").c_str());}
    st.told=d.why;
    if(standing&&body&&!st.camNear){auto bp=mod::puppet::readEntityPose(*sampler,body);if(bp.available)st.gapMax=std::max(st.gapMax,gap(mod::puppet::transform(bp).position,sam.position));}
    // ---- 6. the throw guard
    if(standing){
        bool excluded=ctx.stopped||cache.local.vehicle!=0;
#ifndef MOD_FAKE_NETWORK
        excluded=excluded||!mod::collide::samCapsuleInWorld(*sampler,porter);
#endif
        if(st.guard.sample(double(mod::nowUs())/1000.0,sam.position,excluded)){
            const auto v=st.guard.verdict();const auto& w=st.guard.window();
            if(v!=sv::ThrowGuard::Verdict::Calm&&v!=sv::ThrowGuard::Verdict::NotJudged){std::ostringstream o;o.precision(3);
                o<<"SELFVIEW throw watch: "<<sv::verdictText(v)<<" (path "<<(w.secs>0?w.path/w.secs:0)<<" m/s, ground "<<(w.secs>0?w.ground/w.secs:0)<<" m/s, rise "<<w.rise<<" m, "<<w.jerks<<" jerks), bad windows "<<st.guard.badRun()<<"\n";note(o.str().c_str());}
            if(st.guard.tripped()){++st.trips;
                st.gate.refuse(st.pick);const bool session=st.gate.trips(st.pick)>=2;
                if(st.api->reason(porter,false))++st.clears;
                st.masked=0;st.onSam=false;st.guard.clear();
                note((std::string("SELFVIEW Sam is being thrown: the body goes (Sam shown) ")+(session?"for the session":"until a new world loads")+"\n").c_str());
                health.fail("self_character","your character's body was pushing Sam, so you see yourself as Sam here",mod::nowMs());}}}
    else st.guard.clear();
    // ---- 7. between the ticks: the body updates in every frame the game draws, and the frames until the next tick follow Sam
    if(st.bodies->state(SelfViewState::Key)==mod::charbody::State::Live)updateEveryFrame(st.bodies->entity(SelfViewState::Key),st.rateEntity,"your own body");
    st.tickAt=now;st.armed=standing&&!stopped&&st.masked&&!st.camNear&&body!=0;
#ifndef MOD_LIVE_BODIES_TICK_ONLY
    if(st.armed)casesFollow(*this,sam);
#endif
    // Stage 7's gear on the self body: the copies are made by tickGear (the self wearer, charGearWearers) on the live body (kept while it is hidden
    // or under the ground, chargear::selfGearBody), and a new body waits for them before it stands in (charGearSelfReady above); here, after the
    // body was placed and posed this tick, the porter's own pieces that have a copy are hidden, and shown again the tick the body stops standing in.
    // (the guard at the top of this function runs it on every way out, so a return before here cannot leave a piece hidden)
    if(wanted&&now>=st.statsAt+StatsMs){st.statsAt=now;std::ostringstream o;o.precision(3);
        o<<"SELFVIEW stats: "<<sv::whyText(d.why)<<(standing?", standing in":"")<<", body "<<(st.bodies->size()?(st.bodies->live()?"live":"loading"):"none")
         <<", pose "<<(st.poser?mod::charpose::modeText(st.poser->mode(SelfViewState::Key)):"-")<<", ready "<<int(st.ready.ready(now))
         <<", mask root 0x"<<std::hex<<m.root<<" global 0x"<<m.global<<std::dec<<", sets "<<st.sets<<", clears "<<st.clears<<", repairs "<<st.repairs
         <<", published "<<st.published<<", unreadable "<<st.unreadable<<", gap max "<<st.gapMax<<" m, throw "<<sv::verdictText(st.guard.verdict())<<", trips "<<st.trips<<", camera inside "<<st.camNears
         <<", frames between ticks "<<st.frames<<" (followed "<<st.followed<<", body from Sam mean "<<(st.frames?st.frameGap/double(st.frames):0)<<" max "<<st.frameGapMax<<" m)"
         <<", clothes "<<(f.clothesKnown?(f.clothesBusy?"busy":"idle"):"?")<<", gs 0x"<<std::hex<<f.gs<<std::dec<<"\n";
        note(o.str().c_str());st.gapMax=0;st.frames=st.followed=0;st.frameGap=st.frameGapMax=0;}
}
// Every game frame between two ticks (mod_game_thread_frame; game thread): the tick moves the body about 20 times a second, while
// the camera and Sam move in every frame. Nothing is decided here (selfview.h FrameFacts): the body goes where Sam stands now, his
// pose of this frame is published for its next update, his own pieces the game showed again are hidden, the cases go along.
void Runtime::selfViewFrame(){
    auto& st=*selfState;
    if(!st.armed||!sampler||!st.bodies)return;
    sv::FrameFacts f;f.armed=st.armed;f.paused=photoGuard.paused();f.porter=st.porter;f.tickAt=st.tickAt;f.now=mod::nowMs();
    const auto anchor=mod::puppet::readLocalAnchor(*sampler);   // read again: the tick's is up to 50 ms old
    f.porterNow=anchor.entity;f.posed=anchor.pose.available;
    if(!sv::frameFollows(f))return;
    const uint64_t body=st.bodies->shownEntity(SelfViewState::Key);
    if(!body)return;
    const auto sam=mod::puppet::transform(anchor.pose);
    ++st.frames;
    if(const auto was=mod::puppet::readEntityPose(*sampler,body);was.available){   // where the last frame drew the body
        const double g=gap(mod::puppet::transform(was).position,sam.position);st.frameGap+=g;st.frameGapMax=std::max(st.frameGapMax,g);}
#ifndef MOD_LIVE_BODIES_TICK_ONLY   // the build of the live "before" run (dskit smoke smooth must fail it): measured, not moved
    packSeen(*this);
    if(!st.bodies->follow(SelfViewState::Key,sam))return;
    ++st.followed;
    mod::charpose::Player p;selfPose(*this,st.porter,body,p);
    charGearSelfHide(*this,true);
    casesFollow(*this,sam);
#endif
}
}  // namespace mod_runtime
