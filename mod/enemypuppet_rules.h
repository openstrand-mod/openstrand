#pragma once
// The pure rules of a frozen, driven enemy puppet (docs/reference/features/enemies.md "Puppets"): when a game freezes its copy of a member
// another game holds (the game's own Occupied message), what it refuses to freeze, where it puts the copy, when it gives it back, what a
// cutscene does to all of that, which copies a game follows at all (interest and a slot cap), and how an unloaded copy is parked at its place.
// The authority's pose stream (enemypose.h, enemyanim.h) drives the joints; these rules say when the copy is a puppet and where it stands.
//
// Ported from Stranded Together's pure rules (TrollTaylor, pinned commit 937adbe, native/mod/enemy_rules.hpp: Eligible, Refusal, Lease,
// LeaseVerdict, CutsceneHold, KeepHostHidden, DeadRelease, PoseSlots; Band, NotHolding, RefreezeGate are bossmirror_rules.h's, ported from the
// same file), changed for N players: there is no host and guest, the "owner" of a copy is the member's authority (authority.h), the vehicle and
// V3 truck rules are left out (a MULE in a vehicle is given back to its own game), and the slot book follows the nearest members of every
// game's own porter, not one partner.
//
// Pure: no game, socket or clock (the caller passes ms and metres).
#include "bossmirror_rules.h"
#include <algorithm>
#include <cstdint>
#include <vector>
namespace mod::enemypuppet {
using bossmirror::Drive;using bossmirror::band;using bossmirror::RefreezeGate;using bossmirror::notHolding;using bossmirror::frameAccept;
// ---- What may be frozen ------------------------------------------------------------------------------------------------------
enum class Refusal : uint8_t {
    Ok,Mine,Cutscene,OwnerDown,Stale,NotRealized,Dead,HiddenOrAsleep,HeldHere,InVehicle,OwnerUnrealized,OwnerHidden,EntryFar,OwnerFar,OutOfInterest,SlotsFull,RetryWait,Count
};
inline constexpr double FreshMs=1500.0;      // an entry needs an authority frame this young
inline constexpr double EntryErrMaxM=250.0;  // the authority's copy within this of ours at entry (a copy far from its authority is not worth freezing)
struct EligibleIn {
    bool mine=false;           // this game holds the member (its authority is this game): never a puppet
    bool cutscene=false;       // a cutscene here: nothing is posted
    bool ownerDown=false;      // the authority's player is down or dead (the authority's game may have hidden its copy)
    bool fresh=true;           // a frame of the authority no older than FreshMs
    bool realized=true;        // our copy is realized (actor in use, entity known)
    bool dead=false;           // our copy is dead here (+0xea0 3 or 5)
    bool hiddenOrAsleep=false; // our copy's +0x88 bits 0 / 1: Occupied{1} would show and wake it
    bool heldHere=false;       // +0xea4 bit 14 is set and we did not set it: the game's own sequence holds it (never end that hold)
    bool inVehicle=false;      // our copy or the authority's rides a vehicle
    bool ownerRealized=true;   // the authority's newest frame: realized there
    bool ownerHidden=false;    // ... hidden or asleep there
    double entryErrM=0;        // distance from our copy to the authority's place
    double ownerSamM=-1;       // the authority's Sam to our copy (-1 unknown); its copy unloads there when the Sam is far
    double ownerFarM=0;        // the cap on ownerSamM (0: off)
    bool interested=true;      // the copy is within the interest radius of this game's own porter (Slots::has)
    bool slotFree=true;        // a slot is free for it (Slots::has)
    bool retryWait=false;      // a copy that did not hold where it was put is left alone for NotHoldRetryMs
};
inline Refusal eligible(const EligibleIn& e){
    if(e.mine)return Refusal::Mine;
    if(e.cutscene)return Refusal::Cutscene;
    if(e.ownerDown)return Refusal::OwnerDown;
    if(!e.fresh)return Refusal::Stale;
    if(!e.realized)return Refusal::NotRealized;
#ifndef MUTANT_PUPPET_DEAD
    if(e.dead)return Refusal::Dead;
#endif
#ifndef MUTANT_PUPPET_HIDDEN
    if(e.hiddenOrAsleep)return Refusal::HiddenOrAsleep;
#endif
#ifndef MUTANT_PUPPET_HELD
    if(e.heldHere)return Refusal::HeldHere;
#endif
    if(e.inVehicle)return Refusal::InVehicle;
    if(!e.ownerRealized)return Refusal::OwnerUnrealized;
    if(e.ownerHidden)return Refusal::OwnerHidden;
    if(e.entryErrM>EntryErrMaxM)return Refusal::EntryFar;
    if(e.ownerFarM>0&&e.ownerSamM>e.ownerFarM)return Refusal::OwnerFar;
    if(!e.interested)return Refusal::OutOfInterest;
    if(!e.slotFree)return Refusal::SlotsFull;
    if(e.retryWait)return Refusal::RetryWait;
    return Refusal::Ok;
}
inline const char* text(Refusal r){
    static const char* const k[]={"ok","this game holds it","a cutscene","the authority's player is down","no fresh frame","not realized here","dead here",
        "hidden or asleep here","a game sequence holds it","in a vehicle","not realized on the authority's side","hidden or asleep on the authority's side",
        "the authority's place is too far from ours","the authority's Sam is too far from it","outside this game's interest","no free puppet slot","waiting after a copy that did not hold"};
    static_assert(sizeof k/sizeof k[0]==unsigned(Refusal::Count),"Refusal text");
    return unsigned(r)<unsigned(Refusal::Count)?k[unsigned(r)]:"?";
}
// ---- The lease: when a frozen copy is given back ---------------------------------------------------------------------------------
inline constexpr double SilenceNearMs=1500.0,SilenceFarMs=3000.0,NearM=120.0,RangeSlackM=20.0,RadiusM=250.0;
struct LeaseIn {
    bool frozenByUs=false;
    bool hold=false;           // a cutscene (CutsceneHold says hold): nothing is posted
    bool off=false;            // the world, the link or the switch: give everything back
    bool mine=false;           // the member's authority is this game now (a hand-over to us): the copy wakes and runs its own AI
    bool bit14Now=true;        // +0xea4 bit 14 still set (cleared: the game's own sequence took it)
    bool realized=true;
    bool ownerGuard=false;     // the authority's frame bits below are read
    bool ownerRealized=true,ownerHidden=false;
    bool inVehicle=false;
    double ownerSamM=-1,ownerFarM=0;
    double frameAgeMs=0;
    double distM=0;            // from this game's porter
    double radiusM=RadiusM;
};
enum class Lease : uint8_t {
    None,Keep,Hold,ForgetTaken,ReleaseOff,ReleaseMine,ReleaseUnrealized,ReleaseSilence,ReleaseVehicle,ReleaseOwnerUnrealized,ReleaseOwnerHidden,ReleaseOwnerFar,ReleaseRange,ReleaseNotHolding
};
inline Lease lease(const LeaseIn& l){
    if(!l.frozenByUs)return Lease::None;                          // never touch what we did not freeze
    if(l.hold)return Lease::Hold;
#ifndef MUTANT_PUPPET_FORGET
    if(!l.bit14Now)return Lease::ForgetTaken;                     // a game sequence took it: nothing is posted (Occupied{0} would end its hold)
#endif
    if(l.off)return Lease::ReleaseOff;
    if(l.mine)return Lease::ReleaseMine;
    if(!l.realized)return Lease::ReleaseUnrealized;
    if(l.frameAgeMs>(l.distM<=NearM?SilenceNearMs:SilenceFarMs))return Lease::ReleaseSilence;
    if(l.inVehicle)return Lease::ReleaseVehicle;
    if(l.ownerGuard&&!l.ownerRealized)return Lease::ReleaseOwnerUnrealized;
    if(l.ownerGuard&&l.ownerHidden)return Lease::ReleaseOwnerHidden;
    if(l.ownerFarM>0&&l.ownerSamM>l.ownerFarM)return Lease::ReleaseOwnerFar;
    if(l.distM>l.radiusM+RangeSlackM)return Lease::ReleaseRange;
    return Lease::Keep;
}
inline bool releases(Lease v){return v>=Lease::ReleaseOff;}
inline const char* text(Lease v){
    static const char* const k[]={"none","keep","hold","taken","off","this game holds it now","unrealized","silence","in a vehicle","authority unrealized","authority hidden",
        "authority's Sam far","range","not holding"};
    return unsigned(v)<sizeof k/sizeof k[0]?k[unsigned(v)]:"?";
}
// The authority's copy is hidden or asleep: a copy hidden here because of that is shown again once the newest frame is fresh (3 s) and says
// realized and not hidden, or the frames stop (its own game takes it back), or on off.
inline constexpr double OwnerHiddenStaleMs=3000.0;
inline constexpr bool keepOwnerHidden(bool haveFrame,double frameAgeMs,bool ownerRealized,bool ownerHidden){
    return haveFrame&&frameAgeMs<=OwnerHiddenStaleMs&&ownerRealized&&ownerHidden;
}
// How a copy is given back. The authority's copy is dead: ours is never given back alive (it would stand up beside the players), it is hidden and
// asleep (eligible then refuses it: hidden or asleep). Down or alive: given back as it is.
enum class ReleaseAs : uint8_t { Alive, HideSleep };
inline constexpr ReleaseAs releaseAs(bool ownerDead){
#ifndef MUTANT_PUPPET_DEAD_RELEASE
    return ownerDead?ReleaseAs::HideSleep:ReleaseAs::Alive;
#else
    (void)ownerDead;return ReleaseAs::Alive;
#endif
}
// ---- Cutscenes ---------------------------------------------------------------------------------------------------------------------
// A cutscene: every puppet is held (nothing posted, nothing driven) while it plays and for 2 s after; then everything held is released once.
// Occupied{0} runs the actor's cutscene hold (vt+0x138), which hides and sleeps the copy, so a release during a cutscene would hide the MULE.
struct CutsceneHold {
    static constexpr double AfterMs=2000.0;
    bool in=false,pending=false;double endMs=0;
    // 0 normal, 1 hold, 2 release what is held, now (once, AfterMs after the end).
    int step(bool cutscene,double now){
        if(cutscene){in=true;pending=false;return 1;}
        if(in){in=false;pending=true;endMs=now;}
#ifndef MUTANT_PUPPET_CUT_AFTER
        if(pending){if(now-endMs>=AfterMs){pending=false;return 2;}return 1;}
#else
        if(pending){pending=false;return 2;}
#endif
        return 0;
    }
};
// ---- The weapon flag ----------------------------------------------------------------------------------------------------------------
// Occupied{1} sets the weapon's +0x268 (the weapon update returns at once while it is set). A release that leaves it set puts it back, but only
// when it was clear before our freeze and the MULE is not down, dead or hidden now (the game sets it itself then; never re-armed by us).
inline constexpr bool restoreWeapon(uint8_t pre,uint8_t now,uint32_t state,uint32_t flags88){
    if(pre!=0||now!=1)return false;
#ifndef MUTANT_PUPPET_WEAPON_DOWN
    if(state==3||state==4||state==5||(flags88&3u))return false;
#endif
    return true;
}
// ---- Which copies a game follows ----------------------------------------------------------------------------------------------------
// The slot book of one game: the nearest realized members within InterestM of this game's own porter, at most `cap`, each in a stable slot (a member
// keeps its slot to InterestM + HystM and ranks HystM nearer). The rest are left to their own AI (asleep puppets as before, or not followed at all).
inline constexpr double InterestM=120.0,HystM=10.0;
inline constexpr unsigned SlotsDefault=12,SlotsMax=64;
struct SlotCand {uint64_t key=0;double distM=-1;bool realized=true;};
class Slots {
public:
    void reset(){id_.clear();}
    // cap: at most this many (0..SlotsMax).
    void update(const std::vector<SlotCand>& c,unsigned cap,double radiusM=InterestM,double hystM=HystM){
        if(cap>SlotsMax)cap=SlotsMax;
        struct R {const SlotCand* c;double score;};
        std::vector<R> r;
        for(const auto& x:c){
            if(!x.key||!x.realized||!(x.distM>=0))continue;
            const bool member=has(x.key);
#ifndef MUTANT_SLOTS_NO_HYST
            const double reach=radiusM+(member?hystM:0.0),score=x.distM-(member?hystM:0.0);
#else
            const double reach=radiusM,score=x.distM;
#endif
            if(x.distM>reach)continue;
            r.push_back({&x,score});
        }
        std::sort(r.begin(),r.end(),[](const R& a,const R& b){return a.score!=b.score?a.score<b.score:a.c->key<b.c->key;});
        if(r.size()>cap)r.resize(cap);
        std::vector<uint64_t> next;
        for(const auto& x:r)next.push_back(x.c->key);
        id_=std::move(next);
    }
    bool has(uint64_t key) const {return std::find(id_.begin(),id_.end(),key)!=id_.end();}
    unsigned used() const {return unsigned(id_.size());}
    const std::vector<uint64_t>& keys() const {return id_;}
private:
    std::vector<uint64_t> id_;
};
// The authority's side: a member is sent to the other games only while some game's porter is within InterestM + HystM of it; the nearer the
// nearest porter, the sooner and the more often (Encoder::setPriority's weight: 4 within 30 m, 2 within 60 m, 1 within InterestM, 0 beyond).
inline double priorityFor(double nearestReceiverM){
    if(!(nearestReceiverM>=0)||nearestReceiverM>InterestM+HystM)return 0.0;
#ifndef MUTANT_PUPPET_PRIORITY
    return nearestReceiverM<=30?4.0:nearestReceiverM<=60?2.0:1.0;
#else
    return 1.0;
#endif
}
// ---- An unloaded copy ------------------------------------------------------------------------------------------------------------------
// A copy that is not realized here has no entity to freeze; the game's own far placement (vt+0x40 with the bytes +0xd0..+0x10b put back, as
// 0x2b5bae0 does) puts its actor at the authority's place so it is there when it realizes. The first original place is kept; it goes back when the
// frames stop or the world changes, and only while the copy is still unrealized (a realized copy is the freeze's).
inline constexpr double FarEveryMs=500.0,FarErrMinM=1.0,FarRestoreSilenceMs=3000.0;
inline constexpr bool farDue(bool realized,double frameAgeMs,double errM,double sinceLastMs){
    return !realized&&frameAgeMs>=0&&frameAgeMs<FreshMs&&errM>=FarErrMinM&&sinceLastMs>=FarEveryMs;
}
inline constexpr bool farRestore(bool realized,bool haveOriginal,double frameAgeMs,bool off){
    return !realized&&haveOriginal&&(off||frameAgeMs<0||frameAgeMs>=FarRestoreSilenceMs);
}
}
