#pragma once
// The pure rules of a story boss copy that follows the owner's boss (Cliff and Higgs): when a visitor's game freezes its own
// copy, places it, holds it, releases it; when it posts the gauge; the gates a visitor's hit must pass on the owner's game; the
// life the copy keeps. No game and no link here: bossmirror_test.cpp.
//
// Ported from Stranded Together's pure rules (TrollTaylor, pinned commit 937adbe, native/mod/boss_share_rules.hpp and the
// Band / NotHolding / AttackOk / HitValuesOk rules of native/mod/enemy_rules.hpp), changed for N players: there is no pair, a
// "frame" is the owner's newest mirror block of the fight channel (storyboss.h), the owner is whoever holds the fight, and
// the hit rate is per visitor.
#include <cmath>
#include <cstdint>

namespace mod::bossmirror {

enum class Kind : uint8_t { Cliff, Higgs };

// Which extras a boss takes (Stranded Together's Profile rows).
struct Profile {
    Kind kind;const char* name;
    bool gauge;              // the copy's HUD gauge is posted by the mod (Cliff's life function message; Higgs' HUD reads his own meter)
    bool hiddenFollow;       // the frozen copy is hidden while the owner's is
    bool showAfterRelease;   // Occupied{0} can leave the copy hidden (Higgs in phases 0 and 1): shown once after the release
    int maxPhase;            // phases 0..maxPhase are shared; beyond it the copy is held (3: any)
    uint16_t testAttack;     // the attack a test hit carries
    bool lethalByPhase;      // Higgs: the applier floors at 0 in phases 0 and 1 (a hit ends the phase on the owner), at 1 in phase 2
    bool higgsAttacks;       // only the attacks his hit handler takes
    bool defeatHold;         // the owner's defeat holds the copy to the section's end (Cliff: state 2 is his death)
};
inline constexpr Profile Profiles[]={
    {Kind::Cliff,"cliff",true, true,false,3,0x47, false,false,true},
    {Kind::Higgs,"higgs",false,true,true, 2,0x104,true, true, false},
};
inline constexpr const Profile& profile(Kind k){return Profiles[k==Kind::Cliff?0:1];}

// ---- The attacks and values a hit may carry (Stranded Together enemy_rules.hpp: AttackOk, HitValuesOk) ---------------------
inline constexpr uint16_t AttackMax=0x18c,AttackAim=0x180;
inline constexpr bool attackOk(uint16_t a){return a>=1&&a<=AttackMax&&a!=AttackAim;}
// His hit handler takes only these attacks (partner review r35).
inline constexpr bool higgsAttackOk(uint16_t a){
    return (a>=0x104&&a<=0x106)||a==0x10b||(a>=0x117&&a<=0x119)||(a>=0x11d&&a<=0x11f)||(a>=0x124&&a<=0x129)||a==0x15c;}
inline constexpr bool profileAttackOk(const Profile& p,uint16_t a){return p.higgsAttacks?higgsAttackOk(a)&&attackOk(a):attackOk(a);}
// The point an applier entry carries is a real hit point only when it is finite and not the zero an entry has when its hit had no
// point (live: a hit made through the game's own path left it 0,0,0, which as an offset from the boss's root is 300 m away).
inline bool pointUsable(float x,float y,float z){
#ifndef MUTANT_MIRROR_POINT
    return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)&&!(x==0.f&&y==0.f&&z==0.f);
#else
    return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z);
#endif
}
inline constexpr float HitAmountMax=500.f;
inline bool amountOk(float amount){return amount>=0.f&&amount<=HitAmountMax;}
// The kind the game gives a hit entry only for Higgs's scripted phase-2 finish (MsgDSHiggsTarryDamage kind 6, sent by the
// player's own action 0x2893080): his applier sets the phase-2 life to 0 for it instead of flooring at 1 (0x2fea2e0).
inline constexpr uint8_t HitKindNone=0,HitKindHiggsFinish=6;
inline constexpr bool finishHit(Kind k,uint8_t hitKind){return hitKind==HitKindHiggsFinish&&k==Kind::Higgs;}
// A phase the copy follows (the unknown phase, negative, is held only by a boss that takes any).
inline constexpr bool phaseOk(const Profile& p,int phase){return p.maxPhase>=3||(phase>=0&&phase<=p.maxPhase);}

// The Higgs phase a visitor's frozen copy is given to follow the owner's boss (0..2, the phase half of the game's state
// word; 3 is the ending and is never written). The copy's game does not advance its own phase from a written life: the game
// changes the phase by its script and the phase setter 0x2fe3320 (actor+0x154, life = the phase's full life). -1: leave it.
inline constexpr int phaseToSet(Kind k,int ownerPhase,int copyPhase){
#ifndef MUTANT_MIRROR_PHASE_FOLLOW
    if(k!=Kind::Higgs)return -1;
    if(ownerPhase<0||ownerPhase>2||copyPhase<0||copyPhase>2||copyPhase==ownerPhase)return -1;
    return ownerPhase;
#else
    (void)k;(void)ownerPhase;(void)copyPhase;return -1;
#endif
}

// ---- Placing (Stranded Together enemy_rules.hpp Band, NotHolding) ----------------------------------------------------------
enum class Drive : uint8_t { None, Set, Teleport };
inline constexpr double BandStillM=0.05,BandStillDeg=3.0,BandSetM=2.0,TeleportGapMs=500.0;
// What to do about an error of `errM` metres and `yawDeg` degrees: nothing when still; set the transform within 2 m; teleport
// the actor beyond it (at most once per 500 ms; between teleports the set is still done).
inline Drive band(double errM,double yawDeg,double now,double lastTeleportMs,double gapMs=TeleportGapMs){
#ifndef MUTANT_MIRROR_BAND
    if(errM<BandStillM&&yawDeg<BandStillDeg)return Drive::None;
    if(errM<=BandSetM)return Drive::Set;
    return now-lastTeleportMs>=gapMs?Drive::Teleport:Drive::Set;
#else
    return Drive::Teleport;
#endif
}
inline constexpr double NotHoldErrM=10.0,NotHoldWindowMs=2000.0,NotHoldRetryMs=5000.0;
inline constexpr unsigned NotHoldTeleports=3;
// The copy is not holding where it is put: more than 10 m off after 3 teleports in 2 s.
inline constexpr bool notHolding(double errM,unsigned teleports2s){return errM>NotHoldErrM&&teleports2s>=NotHoldTeleports;}

// ---- The guest side: freeze, place, hold, release --------------------------------------------------------------------------
inline constexpr double FreshMs=500.0;          // entry needs a frame this young; a frozen copy places only while it is
inline constexpr double LostMs=3000.0;          // a frozen copy with no frame for 3 s is released
inline constexpr double EntryMaxDistM=250.0;    // the owner's boss within 250 m of the copy at entry
inline constexpr double PhaseHoldMs=5000.0;     // a copy held this long for a phase that is not shared is released
inline constexpr double DefeatHoldMaxMs=300000.0;
enum class Verdict : uint8_t { None, Freeze, Place, Hold, Refreeze, Release };
enum class Why : uint8_t {
    Ok,NotShared,Unrealized,Dead,Cutscene,NoFrame,Stale,TooFar,NotHolding,RetryWait,RefreezeGivenUp,Hidden,Occupied,Phase,
    Defeated,LinkLost,DefeatMax,Count
};
inline const char* text(Verdict v){static const char* const k[]={"none","freeze","place","hold","refreeze","release"};return k[unsigned(v)<6?unsigned(v):0];}
inline const char* text(Why w){
    static const char* const k[]={"ok","not shared","the copy is not realized","the copy is dead","a cutscene","no frame from the owner",
        "the owner's frames are late","the owner's boss is beyond 250 m","not holding (10 m after 3 teleports in 2 s)","the not-holding retry wait (5 s)",
        "Occupied dropped too often (3 re-freezes in 10 s)","the copy or the owner's is hidden or asleep","the copy is already Occupied (the game's own sequence)",
        "a phase the share does not hold","the owner's boss is defeated (held to the section's end)","the link is down","the defeat hold ran 5 min"};
    static_assert(sizeof k/sizeof k[0]==unsigned(Why::Count),"Why text");
    return unsigned(w)<unsigned(Why::Count)?k[unsigned(w)]:"?";
}
struct GuestIn {
    bool frozen=false;           // the mod holds the copy now
    bool shared=false;           // the fight shares this boss and this game follows the owner
    bool realized=false;         // the copy realized, and the entity the one known
    bool dead=false;             // the copy's own state 2
    bool cutscene=false;
    double frameAgeMs=-1;        // the newest frame's age (-1 none)
    double ownerDistM=-1;        // the owner's boss (newest frame) to the copy (-1 unknown)
    bool notHolding=false,retryWait=false;
    bool occupied=true;          // flags bit now (frozen only)
    bool refreezeOk=true;        // RefreezeGate allows one now
    bool hidden=false;           // entry: the copy's +0x88 bits 0/1, or the owner's (hidden/asleep): Occupied{1} would show and wake the copy
    bool gameOccupied=false;     // entry: the Occupied bit is set already and not by the mod: our Occupied{0} would end the game's hold
    bool phaseOk=true;
    double phaseBadMs=0;
    bool connected=true;
    bool defeated=false;         // frozen and the defeat hold latched
    double defeatMs=0;
};
struct GuestOut {Verdict v=Verdict::None;Why why=Why::Ok;};
inline GuestOut guestStep(const GuestIn& in){
    if(!in.frozen){
        const Why w=!in.shared?Why::NotShared:!in.realized?Why::Unrealized:in.dead?Why::Dead:in.cutscene?Why::Cutscene:
            in.gameOccupied?Why::Occupied:in.hidden?Why::Hidden:!in.phaseOk?Why::Phase:in.frameAgeMs<0?Why::NoFrame:
            in.frameAgeMs>=FreshMs?Why::Stale:(in.ownerDistM<0||in.ownerDistM>EntryMaxDistM)?Why::TooFar:in.retryWait?Why::RetryWait:Why::Ok;
        return {w==Why::Ok?Verdict::Freeze:Verdict::None,w};
    }
    // a cutscene defers everything (Occupied{0} runs vt+0x138, which hides and sleeps the boss while one plays)
    if(in.cutscene)return {Verdict::Hold,Why::Cutscene};
    // the owner's boss defeated: held to the section's end; released only on the link's loss, the copy's unload or the 5 min
    if(in.defeated){
        if(!in.connected)return {Verdict::Release,Why::LinkLost};
        if(!in.realized)return {Verdict::Release,Why::Unrealized};
        if(in.defeatMs>=DefeatHoldMaxMs)return {Verdict::Release,Why::DefeatMax};
        if(!in.occupied)return {in.refreezeOk?Verdict::Refreeze:Verdict::Hold,Why::Defeated};
        if(in.notHolding)return {Verdict::Hold,Why::Defeated};
        if(in.shared&&in.frameAgeMs>=0&&in.frameAgeMs<FreshMs)return {Verdict::Place,Why::Defeated};
        return {Verdict::Hold,Why::Defeated};
    }
    if(!in.shared)return {Verdict::Release,Why::NotShared};
    if(!in.realized)return {Verdict::Release,Why::Unrealized};
    if(in.frameAgeMs<0||in.frameAgeMs>=LostMs)return {Verdict::Release,in.frameAgeMs<0?Why::NoFrame:Why::Stale};
    if(!in.phaseOk)return in.phaseBadMs>=PhaseHoldMs?GuestOut{Verdict::Release,Why::Phase}:GuestOut{Verdict::Hold,Why::Phase};
    if(in.notHolding)return {Verdict::Release,Why::NotHolding};
    if(!in.occupied)return in.refreezeOk?GuestOut{Verdict::Refreeze,Why::Ok}:GuestOut{Verdict::Release,Why::RefreezeGivenUp};
    if(in.frameAgeMs>=FreshMs)return {Verdict::Hold,Why::Stale};
    return {Verdict::Place,Why::Ok};
}
// Re-freezes (Occupied posted again after the bit dropped while frozen): at most one a second and three in 10 s.
struct RefreezeGate {
    static constexpr unsigned N=3;static constexpr double GapMs=1000.0,WindowMs=10000.0;
    double t[N]={-1e18,-1e18,-1e18};unsigned head=0;
    void reset(){for(double& x:t)x=-1e18;head=0;}
    bool ok(double now) const {
        unsigned in=0;double newest=-1e18;
        for(double x:t){if(x>-1e17&&now-x<WindowMs)++in;if(x>newest)newest=x;}
        return in<N&&now-newest>=GapMs;}
    void note(double now){t[head]=now;head=(head+1)%N;}
};
// A frame is newer when its sequence is past the last one taken (serial order, wrap-safe); an older one is a reorder while it
// is close (64) and recent; otherwise the owner restarted its sequence and the frame is taken.
inline constexpr uint32_t ReorderSpan=64;
inline bool frameAccept(bool haveLast,uint32_t last,uint32_t seq,double sinceLastMs){
    if(!haveLast)return true;
    if(int32_t(seq-last)>0)return true;
    return !(last-seq<ReorderSpan&&sinceLastMs>=0.0&&sinceLastMs<LostMs);
}
// The owner's life on the copy: [1, max]; a bad value gives -1 (nothing written). The copy never dies by this write.
inline constexpr float LifeMax=1.0e7f;
inline float clampLife(float life,float max){
    if(!std::isfinite(life)||!std::isfinite(max)||max<1.f||max>LifeMax)return -1.f;
#ifndef MUTANT_MIRROR_CLAMP
    if(life<1.f)return 1.f;
#endif
    return life>max?max:life;
}
// The HUD gauge is posted only when its integer value changes.
inline constexpr bool gaugeDue(int lastPosted,float life){return life>=0.f&&int(life)!=lastPosted;}
// The owner's boss is defeated in its frame (flag, or Cliff's state 2). A life of 0 alone is not a defeat.
inline constexpr bool ownerDefeated(bool flag,uint8_t state){return flag||state==2;}
inline constexpr bool defeatLatch(const Profile& p,bool frozen,bool latched,bool frameOfBoss,bool flag,uint8_t state){
    return p.defeatHold&&frozen&&!latched&&frameOfBoss&&ownerDefeated(flag,state);}
// A visitor's copy given the owner's defeat (the glue's hits through the game's own path): done when the game's own death
// ran (Cliff's state 2, Higgs past his last phase), this game's AfterBeatBoss rose, or the copy is gone. A life of 0 is not
// it: Cliff's sections and Higgs's phases 0 and 1 end there and the next starts (live 2026-12-17: a Cliff copy hit once to 0
// went to his next section at 75 %, and the visitor's game kept the fight).
inline constexpr bool copyDefeatDone(Kind k,bool realized,bool dead,int phase,bool beatenHere){
#ifndef MUTANT_MIRROR_COPY_DEFEAT_LIFE
    return !realized||beatenHere||(k==Kind::Cliff?dead:phase>=3);
#else
    return !realized||beatenHere||dead||phase>=3||true;
#endif
}
// Before each of those hits the copy's life is the owner's beaten one, the floor (one point: the hit ends his section, phase or
// life); tries 1 s apart, enough for Cliff's four sections with his staggers between.
inline constexpr float CopyDefeatLife=1.f;
inline constexpr unsigned CopyDefeatTries=40;
inline constexpr bool copyDefeatLower(float life,float maxLife){return maxLife>0.f&&life>CopyDefeatLife;}
// Whether a copy that cannot be read now (this game's own cutscene hides it) is kept for the owner's defeat: only while this
// visitor is still in that human boss's fight. Kept longer, a later catcher's defeat would go to the old boss instead.
inline constexpr bool holdUnreadCopy(bool joinedVisitor,bool humanFight){
#ifndef MUTANT_MIRROR_HOLD_ANY
    return joinedVisitor&&humanFight;
#else
    (void)humanFight;return joinedVisitor;
#endif
}
// The copy's death needs the game's own scripted finish where its normal hit only floors: Higgs's phase 2 (his applier's
// kind-6 entry, MsgDSHiggsTarryDamage from the player's action). Elsewhere the pinned reference attack's hit ends a phase.
inline constexpr uint8_t copyDefeatKind(Kind k,int phase){
#ifndef MUTANT_MIRROR_COPY_FINISH
    return k==Kind::Higgs&&phase==2?HitKindHiggsFinish:HitKindNone;
#else
    (void)k;(void)phase;return HitKindNone;
#endif
}
// Cliff's last section index from his config's share of life per section (0.25: four sections, the last index 3); 0 when unreadable.
// His life function puts the next section line at max - max*share*(sections+1): at the last index the line is at 0, so a blow kills.
inline constexpr uint32_t cliffLastSection(float share){
    if(!(share>0.f&&share<=1.f))return 0;
    const float n=1.f/share;const uint32_t whole=uint32_t(n+0.5f);
    return whole>=1&&whole<=16?whole-1:0;}
// The gauge's value: 0 once defeated (the game's own post at the boss's death), else the copy's life.
inline constexpr float gaugeValue(bool defeated,float life){return defeated?0.f:life;}
// In the defeat hold the copy is hidden once the owner's frames stop and kept hidden.
inline constexpr bool defeatHide(bool defeated,double frameAgeMs,bool hersHidden){return defeated&&!hersHidden&&(frameAgeMs<0||frameAgeMs>=LostMs);}
enum class Hide : uint8_t { None, Hide, Show };
// The frozen copy hidden while the owner's is, shown again when the owner's shows, but only when the mod hid it.
inline constexpr Hide hiddenFollow(bool ownerHidden,bool hersHidden,bool weHid){
    return ownerHidden&&!hersHidden?Hide::Hide:!ownerHidden&&hersHidden&&weHid?Hide::Show:Hide::None;}
inline constexpr bool showAfterRelease(const Profile& p,bool hersHidden,bool ownerKnown,bool ownerHidden){
    return p.showAfterRelease&&hersHidden&&ownerKnown&&!ownerHidden;}
// The +0x88 bits a release undoes at once (bit 0 hidden, bit 1 asleep); a hide the release set stays while the owner's is hidden.
inline constexpr uint32_t releaseUndoBits(const Profile& p,bool ownerKnown,bool ownerHidden){
    return p.showAfterRelease&&ownerKnown&&ownerHidden?2u:3u;}

// ---- The owner side: the gates for a hit a visitor landed ------------------------------------------------------------------
enum class HitR : uint8_t { Applied, NotShared, WrongId, Unrealized, Dead, Phase3, Asleep, TooFar, Attack, Values, Rate, Lethal, Finish, Failed, Immune, NoChange, Count };
inline const char* text(HitR r){
    static const char* const k[]={"applied","not shared","not this boss","not realized here","dead","phase 3","asleep or hidden","the point is beyond 8 m of its root",
        "an attack a hit cannot carry","values out of range","over 10 hits a second","lethal (the target's life <= 1, group_boss_hits_lethal off)",
        "a finish that is not Higgs's phase 2","the apply did not deliver",
        "immune (its handler drops the hit)","no change (its life did not move)"};
    static_assert(sizeof k/sizeof k[0]==unsigned(HitR::Count),"HitR text");
    return unsigned(r)<unsigned(HitR::Count)?k[unsigned(r)]:"?";
}
inline constexpr double ApplyMaxM=8.0;     // the hit point from the boss's root
inline constexpr unsigned HitsPerSecond=10;
// One visitor's hits in the last second.
struct HitRate {
    double t[HitsPerSecond]={};unsigned n=0,head=0;
    void reset(){n=0;head=0;}
    bool ok(double now) const {
#ifndef MUTANT_MIRROR_RATE
        return n<HitsPerSecond||now-t[head]>=1000.0;
#else
        return true;
#endif
    }
    void note(double now){t[head]=now;head=(head+1)%HitsPerSecond;if(n<HitsPerSecond)++n;}
};
// The lethal rule: refused when the boss's life is at 1 or less (Higgs in phases 0 and 1 floors at 0 and may end the phase).
inline bool lethalRefused(const Profile& p,bool lethalAllowed,float life,int phase){
    if(p.lethalByPhase&&(phase==0||phase==1))return !(life>0.f);
    return !lethalAllowed&&!(life>1.f);
}
struct HitIn {
    Kind kind=Kind::Cliff;
    bool shared=false,idOk=false,realized=false;
    int state=0,phase=0;
    bool asleep=false,immune=false;
    double distM=0;
    uint16_t attack=0;
    float amount=0;
    bool rateOk=true,lethalAllowed=false;
    bool finish=false;         // a kind-6 finish (Higgs's phase-2 special hit)
    float life=0;
};
inline HitR hitGate(const HitIn& h){
    const Profile& p=profile(h.kind);
    if(!h.shared)return HitR::NotShared;
    if(!h.idOk)return HitR::WrongId;
    if(!h.realized)return HitR::Unrealized;
    if(h.state==2)return HitR::Dead;
    if(h.phase==3||!phaseOk(p,h.phase))return HitR::Phase3;
    if(h.asleep)return HitR::Asleep;
    if(h.immune)return HitR::Immune;
    if(!(h.distM>=0.0&&h.distM<=ApplyMaxM))return HitR::TooFar;
#ifndef MUTANT_MIRROR_ATTACK
    if(!profileAttackOk(p,h.attack))return HitR::Attack;
#endif
    if(!amountOk(h.amount))return HitR::Values;
    if(!h.rateOk)return HitR::Rate;
#ifndef MUTANT_MIRROR_FINISH
    if(h.finish){
        // Higgs's scripted finish exists only in his last story phase (his applier floor is lifted by kind 6 there); it is
        // the ending, not damage, so the lethal guard (the floor of his phase-2 life) does not refuse it.
        if(p.kind!=Kind::Higgs||h.phase!=2)return HitR::Finish;
        return HitR::Applied;
    }
#endif
#ifndef MUTANT_MIRROR_LETHAL
    if(lethalRefused(p,h.lethalAllowed,h.life,h.phase))return HitR::Lethal;
#endif
    return HitR::Applied;
}
// A4: what one hit counts for when `players` fight the boss (the owner and the visitors still in the fight): the boss's life
// is one for all of them, so a crowd must not end it as fast as a lone player. 1 for one player, 1/(1+k(n-1)) after (k 0.5:
// two players 0.67, three 0.5, ten 0.18); never below 0.1.
inline constexpr float ScaleStep=0.5f,ScaleMin=0.1f;
inline float damageScale(unsigned players){
#ifndef MUTANT_MIRROR_SCALE
    if(players<=1)return 1.f;
    const float s=1.f/(1.f+ScaleStep*float(players-1));
    return s<ScaleMin?ScaleMin:s;
#else
    (void)players;return 1.f;
#endif
}
// Sanitizes an applier damage scale: a valid reduction stays in [ScaleMin, 1.0]; non-finite, <= 0 or >= 1 becomes a no-op (1.0).
inline float sanitizeScale(float s){
#ifndef MUTANT_MIRROR_SCALE_CLAMP
    if(!std::isfinite(s)||s<=0.f||s>=1.f)return 1.f;
    return s<ScaleMin?ScaleMin:s;
#else
    return s;
#endif
}
// Scales one positive finite life-damage value by a sanitized scale in (0, 1]; non-positive, non-finite, scale >= 1, or
// underflow to zero returns the original unchanged (a positive hit never vanishes).
inline float scaleDamage(float damage,float scale){
    const float s=sanitizeScale(scale);
    if(s>=1.f||!std::isfinite(damage)||!(damage>0.f))return damage;
    const float out=damage*s;
    return std::isfinite(out)&&out>0.f?out:damage;
}
// With the lethal guard on, the most life damage one hit may do so that the boss's life stays at 1 or more (the applier detour caps
// the entry to it). coef: the life function's largest multiplier (100 when unreadable).
inline double lethalRoom(float life,double coef){
    if(!std::isfinite(life)||life<=1.f)return 0.0;
    if(!std::isfinite(coef)||coef<1.0)coef=100.0;
    return (double(life)-1.0)/coef;
}
inline double lifeCoef(float c34,float c38){
    if(!std::isfinite(c34)||!std::isfinite(c38)||c34<0.f||c38<0.f||c34>=100.f||c38>=100.f)return 100.0;
    double m=1.0;const double a=c34,b=c38,ab=a*b;
    if(a>m)m=a;
    if(b>m)m=b;
    if(ab>m)m=ab;
    return m;
}
}
