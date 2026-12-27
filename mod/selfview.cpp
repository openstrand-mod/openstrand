// The self view (selfview.h). The rules are ours; the mechanism and the guard's thresholds follow Stranded Together
// (TrollTaylor/stranded-together@781ee2a, docs/real-partner-body.md 8, 33, 34, 43, 54), used as a reference only.
#include "selfview.h"
#include "image.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#ifdef _WIN32
#include "codepins.h"
#include "gamelayout.h"
#include "looks.h"
#include <windows.h>
#endif
namespace mod::selfview {
const char* whyText(Why w){
    switch(w){
    case Why::Off:return "self_character is off";
    case Why::Sam:return "the own character is Sam (or not offered)";
    case Why::Refused:return "the body was refused (it pushed Sam)";
    case Why::NoPorter:return "no porter";
    case Why::Event:return "a game over";
    case Why::Load:return "a load";
    case Why::Room:return "the private room";
    case Why::Cutscene:return "a long cutscene";
    case Why::Scene:return "a scene";
    case Why::Unknown:return "the game state does not read";
    case Why::Clothes:return "the game is changing Sam's clothes";
    case Why::GameHides:return "the game hides Sam";
    case Why::Hold:return "a hold after Sam was shown";
    case Why::Waiting:return "the body is not ready";
    case Why::Shown:return "shown";
    }
    return "?";}
const char* verdictText(ThrowGuard::Verdict v){
    switch(v){
    case ThrowGuard::Verdict::None:return "none";case ThrowGuard::Verdict::Calm:return "calm";case ThrowGuard::Verdict::Shake:return "shake";
    case ThrowGuard::Verdict::Drag:return "drag";case ThrowGuard::Verdict::Lift:return "lift";case ThrowGuard::Verdict::NotJudged:return "not judged";}
    return "?";}

bool inScene(uint64_t gs){
#ifndef MUTANT_SELFVIEW_TERMINAL_IS_SCENE
    if((gs&GsTerminal)&&(gs&GsScene)==bit(6))return false;
#endif
    return (gs&GsScene)!=0;}
bool onlyCargoMenu(uint64_t gs){
#ifndef MUTANT_SELFVIEW_MENU_ANY
    if(gs&(GsLoad|GsRoom|GsCutscene|GsScene|GsTerminal|GsOver))return false;
#endif
    return (gs&GsCargoMenu)!=0;}
void CalmEvent::step(bool event,bool known,uint64_t gs){
    if(event&&!on_)calm_=true;
    on_=event;if(!event)return;
#ifndef MUTANT_SELFVIEW_EVENT_FORGETS
    calm_=calm_&&known&&!(gs&(GsLoad|GsRoom|GsCutscene|GsOver))&&!inScene(gs);
#else
    calm_=known&&!(gs&(GsLoad|GsRoom|GsCutscene|GsOver))&&!inScene(gs);
#endif
}
// ---- Gate ---------------------------------------------------------------------------------------------------------------------
Decision Gate::step(const Facts& f,uint64_t now){
    Decision d;
    // Who has a self body at all.
    if(!f.setting)d.why=Why::Off;
#ifndef MUTANT_SELFVIEW_SAM_GETS_BODY
    else if(f.pick==characters::SamId||!characters::isOffered(f.pick))d.why=Why::Sam;
#else
    else if(!characters::findById(f.pick))d.why=Why::Sam;   // the mutant: a player who kept Sam gets a body of Sam over Sam
#endif
    else if(refused(f.pick))d.why=Why::Refused;
    else if(!f.porter)d.why=Why::NoPorter;
    else{
        const uint64_t gs=f.gsKnown?f.gs:0;
        // What takes the body away: a load, the room, a cutscene, a game over (even in a pause menu or Photo Mode).
        Why away=Why::Shown;
#ifndef MUTANT_SELFVIEW_LOAD_SHOWS
        if(gs&GsLoad)away=Why::Load;
#endif
#ifndef MUTANT_SELFVIEW_ROOM_SHOWS
        if(away==Why::Shown&&(gs&GsRoom))away=Why::Room;
#endif
#ifndef MUTANT_SELFVIEW_CUTSCENE_SHOWS
        if(away==Why::Shown&&(gs&GsCutscene))away=Why::Cutscene;
#endif
        if(away==Why::Shown&&(gs&GsOver))away=Why::Event;
#ifndef MUTANT_SELFVIEW_SCENE_SHOWS
        const bool scene=inScene(gs);
#else
        const bool scene=false;
#endif
        // Frozen (Photo Mode, the pause menus, an unreadable porter for a tick): the last decision stands, but not into a scene.
        if(away==Why::Shown&&!scene&&(f.frozen||(gs&GsPaused))&&last_.why!=Why::Off&&last_.why!=Why::Sam&&last_.why!=Why::NoPorter&&last_.why!=Why::Refused)return last_;
        Why block=away;
        if(block==Why::Shown&&scene)block=Why::Scene;
#ifndef MUTANT_SELFVIEW_UNKNOWN_OPEN
        if(block==Why::Shown&&!f.gsKnown)block=Why::Unknown;   // fails closed: Sam
#endif
#ifndef MUTANT_SELFVIEW_CLOTHES_SHOWS
        if(block==Why::Shown&&f.clothesKnown&&f.clothesBusy)block=Why::Clothes;
#endif
        if(block==Why::Shown&&f.gameHides)block=Why::GameHides;
        d.keep=away==Why::Shown;
        if(block!=Why::Shown){blocked_=true;blockedBy_=block;d.why=block;}
        else{
            if(blocked_){blocked_=false;
#ifndef MUTANT_SELFVIEW_NO_HOLD
                clearAt_=now+(blockedBy_==Why::Clothes?ClothesHoldMs:HoldMs);
#else
                clearAt_=now;
#endif
            }
            if(now<clearAt_)d.why=Why::Hold;
            else{d.show=true;d.why=Why::Shown;}
        }
        last_=d;return d;
    }
    blocked_=true;blockedBy_=d.why;   // not eligible: when it is again, the hold runs first
    last_=d;return d;}
void Gate::refuse(uint8_t id){
    if(id!=tripId_){tripId_=id;trips_=0;}
    ++trips_;
#ifndef MUTANT_SELFVIEW_TRIP_NEVER_SESSION
    if(trips_>=2)sessionRefused_=id;
#endif
    worldRefused_=id;}

// ---- Ready --------------------------------------------------------------------------------------------------------------------
void Ready::feed(bool registered,uint64_t writes,uint64_t now){
    if(!registered){registered_=false;advanced_=false;return;}
    if(!registered_){registered_=true;base_=writes;last_=writes;advanced_=false;return;}   // counts only writes made since this registration
    if(writes!=last_){last_=writes;advancedAt_=now;advanced_=true;}}
bool Ready::ready(uint64_t now) const {
#ifdef MUTANT_SELFVIEW_READY_UNPOSED
    (void)now;return registered_;   // the mutant: the bind pose stands in for Sam
#else
    return registered_&&advanced_&&last_!=base_&&now-advancedAt_<=FreshMs;
#endif
}

// ---- The mask's order -------------------------------------------------------------------------------------------------------
MaskAct maskAct(bool show,bool bodyStandsIn,bool bitSet){
#ifdef MUTANT_SELFVIEW_MASK_BEFORE_BODY
    if(show&&!bitSet)return MaskAct::Set;   // the mutant: Sam hidden before the body stands in for him
#else
    if(show&&bodyStandsIn&&!bitSet)return MaskAct::Set;
#endif
#ifndef MUTANT_SELFVIEW_NO_REPAIR
    if((!show||!bodyStandsIn)&&bitSet)return MaskAct::Clear;
#else
    if(!show&&bitSet&&bodyStandsIn)return MaskAct::Clear;   // the mutant: a bit left with no body is never cleared
#endif
    return MaskAct::None;}

// ---- The camera inside the body ---------------------------------------------------------------------------------------------
double cameraGap(const std::array<double,3>& c,const std::array<double,3>& feet){
    const double z=std::clamp(c[2],feet[2]+BodyLowM,feet[2]+BodyHighM);
    const double dx=c[0]-feet[0],dy=c[1]-feet[1],dz=c[2]-z;
    return std::sqrt(dx*dx+dy*dy+dz*dz);}
bool cameraNear(bool wasNear,double gap){
    if(!(gap==gap))return false;
#ifdef MUTANT_SELFVIEW_CAMERA_NO_HYSTERESIS
    wasNear=false;   // the mutant: one threshold, the body flickers at the edge
#endif
#ifdef MUTANT_SELFVIEW_CAMERA_NEVER_NEAR
    return false;    // the mutant: the player looks out through the character's head
#endif
    return gap<(wasNear?CameraFarM:CameraNearM);}

bool frameFollows(const FrameFacts& f){
#ifdef MUTANT_SELFVIEW_FRAME_NEVER
    return false;    // the mutant: the body moves 20 times a second beside a world that moves every frame
#endif
#ifndef MUTANT_SELFVIEW_FRAME_UNARMED
    if(!f.armed)return false;
#endif
#ifndef MUTANT_SELFVIEW_FRAME_PAUSED
    if(f.paused)return false;
#endif
#ifndef MUTANT_SELFVIEW_FRAME_OLD_WORLD
    if(!f.porter||f.porter!=f.porterNow)return false;
#endif
#ifndef MUTANT_SELFVIEW_FRAME_STALE
    if(f.now<f.tickAt||f.now-f.tickAt>FrameFreshMs)return false;
#endif
    return f.posed;}

// ---- ThrowGuard ---------------------------------------------------------------------------------------------------------------
namespace {
double len(const std::array<double,3>& a){return std::sqrt(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]);}
std::array<double,3> sub(const std::array<double,3>& a,const std::array<double,3>& b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
bool even(double a,double b){return a>0&&b>0&&a<=b*ThrowGuard::UnevenRatio&&b<=a*ThrowGuard::UnevenRatio;}
}
void ThrowGuard::close(double ms){
    judged_=w_;judged_.secs=(ms-startMs_)/1000.0;
    Verdict v=Verdict::Calm;
    if(w_.excluded||w_.n<MinSamples||judged_.secs<MinSecs)v=Verdict::NotJudged;
    else{
        const double speed=w_.path/judged_.secs,ground=w_.ground/judged_.secs;
#ifndef MUTANT_SELFTHROW_NO_SHAKE
        if(speed>=ShakeSpeed&&w_.jerks>=ShakeJerks)v=Verdict::Shake;
#endif
#ifndef MUTANT_SELFTHROW_NO_DRAG
        if(v==Verdict::Calm&&ground>=DragSpeed)v=Verdict::Drag;
#endif
#ifndef MUTANT_SELFTHROW_NO_LIFT
        if(v==Verdict::Calm&&w_.rise>=LiftM&&w_.end>=LiftKeepM)v=Verdict::Lift;
#endif
        (void)speed;
    }
    verdict_=v;
    if(v==Verdict::Calm||v==Verdict::NotJudged)bad_=0;
    else ++bad_;
#ifdef MUTANT_SELFTHROW_ONE_WINDOW
    if(v!=Verdict::Calm&&v!=Verdict::NotJudged)bad_=TripWindows;   // the mutant: one bad window trips
#endif
    w_=Window{};open_=false;}
bool ThrowGuard::sample(double ms,const std::array<double,3>& at,bool excluded){
    bool closed=false;
    if(open_&&ms-startMs_>=WindowMs){close(ms);closed=true;}
    if(!open_){open_=true;startMs_=ms;first_=at;zMax_=at[2];w_=Window{};}
    if(!std::isfinite(at[0])||!std::isfinite(at[1])||!std::isfinite(at[2])){w_.excluded=true;havePrev_=haveStep_=false;return closed;}
#ifndef MUTANT_SELFTHROW_JUDGES_EXCLUDED
    if(excluded)w_.excluded=true;
#else
    (void)excluded;
#endif
    if(havePrev_){
        const double dtMs=ms-prevMs_;
        if(dtMs<MinGapMs)return closed;   // the same frame
        const auto d=sub(at,prev_);const double step=len(d);
        if(step>TeleportM){w_.excluded=true;haveStep_=false;}
        else{
            const double dt=dtMs/1000.0;
            std::array<double,3> v{d[0]/dt,d[1]/dt,d[2]/dt};
            w_.path+=step;w_.ground+=std::hypot(d[0],d[1]);++w_.n;
            if(haveStep_&&even(dt,dt1_)&&(dt2_<=0||even(dt,dt2_))){
                const double change=len(sub(d,step_)),before=len(step_);
                const double vchange=len(sub(v,vel_)),vbefore=len(vel_);
                if(change>JerkFloorM&&change>JerkRatio*before&&vchange>JerkFloorMps&&vchange>JerkRatio*vbefore)++w_.jerks;}
            step_=d;vel_=v;haveStep_=true;dt2_=dt1_;dt1_=dt;
        }
        zMax_=std::max(zMax_,at[2]);w_.rise=zMax_-first_[2];w_.end=at[2]-first_[2];
    }else ++w_.n;
    prev_=at;prevMs_=ms;havePrev_=true;
    return closed;}

// ---- The game's side ----------------------------------------------------------------------------------------------------------
Api nativeApi(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the self view's mask needs Windows");
#else
    // SetPartVisible's opening (part < 0x59; part 0 writes the Root word +0x338), ApplyMeshControl's prologue and its test of
    // the part-0 word +0x348, the controller update's call site (the controller at +0xa60 of the player), IsRootVisible (the
    // Root word, then the scene counter's rip-relative dword: masked). The Xbox build's own bytes: SetPartVisible saves rbx and
    // keeps the bit in r10 (same tests, same words), ApplyMeshControl opens with push rbx (the same +0x3a98 bit and Root word
    // tests follow), its update call has the player in rbp (the call is inlined in the rep update 0x27b7980 there), and
    // IsRootVisible ends in sete (its counter's cmp is at the same +0xa, the same encoding).
    static const codepins::Table pins={
        {"SetPartVisible",SetPartVisible,{0x45,0x0f,0xb6,0xd9,0x4c,0x8b,0xd1,0x80,0xfa,0x59,0x0f,0x83,0xa3,0x00,0x00,0x00,0x41,0x0f,0xb6,0xc9,0xb8,0x01,0x00,0x00,0x00,0x48,0xd3,0xe0,0x84,0xd2,0x75,0x25,0x49,0x8b,0x92,0x38,0x03,0x00,0x00},
            {{"xbox",{0x40,0x53,0x41,0x0f,0xb6,0xd8,0x4c,0x8b,0xd9,0x80,0xfa,0x59,0x0f,0x83,0xc1,0x00,0x00,0x00,0x41,0x0f,0xb6,0xc9,0x41,0xba,0x01,0x00,0x00,0x00,0x49,0xd3,0xe2,0x84,0xd2,0x75,0x26,0x49,0x8b,0x83,0x38,0x03,0x00,0x00}}}},
        {"ApplyMeshControl",ApplyMeshControl,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x33,0xff,0x48,0x8b,0xd9},
            {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x50,0xf6,0x81,0x98,0x3a,0x00,0x00,0x02,0x48,0x8b,0xd9}}}},
        {"ApplyMeshControl part-0 test",ApplyGlobalTest,{0x48,0x83,0xbb,0x48,0x03,0x00,0x00,0x00}},
        {"mesh controller update call",ControllerUpdateSite,{0x48,0x8d,0x8f,0x60,0x0a,0x00,0x00},{{"xbox",{0x48,0x8d,0x8d,0x60,0x0a,0x00,0x00}}}},
        {"IsRootVisible",IsRootVisible,{0x48,0x83,0xb9,0x38,0x03,0x00,0x00,0x00,0x75,0x0c,0x83,0x3d,-1,-1,-1,-1,0x00,0x75,0x03,0xb0,0x01,0xc3},
            {{"xbox",{0x48,0x83,0xb9,0x38,0x03,0x00,0x00,0x00,0x75,0x0b,0x83,0x3d,-1,-1,-1,-1,0x00,0x0f,0x94,0xc0,0xc3,0x32,0xc0,0xc3}}}},
    };
    static codepins::Once checked;checked.require(s,pins,"self view mesh controller");
    int32_t disp=0;
    if(!s.read(s.base+IsRootVisible+IsRootVisibleCounter+2,&disp,4))throw std::runtime_error("IsRootVisible's counter does not read");
    const uint64_t counter=s.base+IsRootVisible+IsRootVisibleCounter+7+int64_t(disp);
    {int32_t probe=0;if(!s.read(counter,&probe,4))throw std::runtime_error("the scene counter does not read");}
    auto* sp=&s;
    auto q=[sp](uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&sp->read(a,&v,8);};
    // The porter is a DSPlayerEntity and its controller points back at it.
    auto porterOk=[sp,q](uint64_t p){uint64_t vt=0,back=0;
        return q(p,vt)&&vt==sp->base+game::DSPlayerEntity::Vtable&&q(p+MeshController,back)&&back==p;};
    auto writable=[](uint64_t at){MEMORY_BASIC_INFORMATION info{};
        return at&&!(at&7)&&at<0x800000000000ULL&&VirtualQuery(reinterpret_cast<void*>(at),&info,sizeof info)==sizeof info
            &&info.State==MEM_COMMIT&&(info.Protect==PAGE_READWRITE)&&at+8<=reinterpret_cast<uint64_t>(info.BaseAddress)+info.RegionSize;};
    Api a;
    a.read=[q,porterOk](uint64_t p){MaskRead r;
        if(!porterOk(p))return r;
        r.ok=q(p+MeshController+RootMask,r.root)&&q(p+MeshController+GlobalMask,r.global);return r;};
    a.reason=[porterOk,writable](uint64_t p,bool on){
        if(!porterOk(p))return false;
        const uint64_t at=p+MeshController+GlobalMask;
        if(!writable(at))return false;
        auto* w=reinterpret_cast<volatile LONG64*>(at);
        if(on)InterlockedOr64(w,LONG64(ReasonBit));else InterlockedAnd64(w,LONG64(~ReasonBit));
        return true;};
    a.clothes=[sp,q](uint64_t p)->int{
        uint64_t c=0,vt=0,owner=0;int32_t st=0;uint8_t cur=0,want=0;
        if(!q(p+game::DSPlayerEntity::StreamingControlComponent,c)||!c||!q(c,vt)||vt!=sp->base+looks::StreamingVtable||!q(c+looks::ComponentOwner,owner)||owner!=p)return -1;
        if(!sp->read(c+StreamingState,&st,4)||!sp->read(c+StreamingCurrent,&cur,1)||!sp->read(c+StreamingWanted,&want,1))return -1;
        return st!=0||cur!=want?1:0;};
    a.sceneHide=[sp,counter]()->int{int32_t n=0;return sp->read(counter,&n,4)?n:-1;};
    return a;
#endif
}
}
