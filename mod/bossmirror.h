#pragma once
// A story boss copy that follows the owner's boss (Cliff and Higgs): in a visitor's game the copy is frozen (the game's own
// Occupied message), placed at the owner's boss every tick, hidden or released as the owner's boss is, and its life and gauge
// follow the owner's. The rules are bossmirror_rules.h; this is the engine that applies them through the game's calls (Ops), so
// a game-free test runs it over a fake copy, and the native Ops (Windows) are the calls themselves, pinned by their bytes.
//
// Ported from Stranded Together (TrollTaylor, pinned commit 937adbe: native/mod/boss_share.cpp Freeze / Release / GuestLife /
// GuestHidden / DefeatHideTick, native/mod/enemy_sync.cpp Post / BossOccupied / BossPlace / BossTeleport / BossSetHidden);
// there it follows one partner, here the owner of the fight. Static only: nothing here has run in OpenStrand.
#include "bossmirror_rules.h"
#include "codepins.h"
#include "discovery.h"
#include "storyboss.h"
#include <array>
#include <cstdint>
#include <functional>
#include <string>

namespace mod::bossmirror {
// The copy as the game has it now.
struct View {
    bool realized=false;       // the actor is there, with the entity the engine knows
    bool dead=false;           // Cliff state 2: his own death ran here
    bool hidden=false,asleep=false;
    bool occupied=false;       // the Occupied bit of the flags word
    std::array<double,3> pos{};// core axes (game x, z, y)
    float yaw=0;
    float life=0,maxLife=0;    // the current phase's life and full life
    int phase=-1;              // Higgs: 0..2 (3 the ending); Cliff: his phase word
    uint8_t state=0;           // Cliff +0x1f4 (2: his death ran); Higgs: 0
    uint32_t flags=0;          // the flags word (Cliff +0x1f8, Higgs +0x150)
    bool immune=false;         // the entity's +0x88 bit 8: his hit handler drops a hit
};
struct Ops {
    std::function<View()> view;
    std::function<bool(bool occupied)> postOccupied;                       // MsgGameActorSequenceOccupied{flag} to the copy
    std::function<bool(const std::array<double,3>&,float yaw,bool teleport)> place;   // vt+0x10 and SetWorldTransform, or the actor teleport
    std::function<bool(bool hidden)> setHidden;                            // vt+0x48
    std::function<bool(float life)> writeLife;
    std::function<bool(int life,int max)> postGauge;                       // Cliff's gauge message
    // Higgs: give the copy the owner's phase (0..2) as the game's own phase setter 0x2fe3320 does: phase +0x154, the
    // phase's full life +0x160+4p, +0x172 cleared (+0x15c from +0x16c in phase 0). Null for Cliff.
    std::function<bool(int phase)> setPhase;
};
// The newest frame of the owner's boss.
struct Frame {
    bool have=false;
    storyboss::Mirror m;
    float lifePercent=-1;      // the owner's life, percent of the phase's full life
    bool bossPhaseKnown=false;
    int bossPhase=-1;          // the owner's Higgs phase
    double ageMs=-1;
};
struct Counters {uint64_t freezes=0,releases=0,refreezes=0,places=0,teleports=0,lifeWrites=0,gauges=0,hides=0,shows=0,holds=0,defeats=0,phases=0;};
class Engine {
public:
    Engine(Kind,Ops,std::function<void(const std::string&)> log);
    // One tick (milliseconds `now`). shared: the fight shares this boss and this game follows the owner.
    GuestOut step(const Frame&,double now,bool shared,bool cutscene,bool connected);
    bool frozen() const {return frozen_;}
    bool defeated() const {return defeated_;}
    // This game's own area changed or the fight ended: let go (without a state check) and forget.
    void leave(const char* why);
    const Counters& counters() const {return counters_;}
private:
    void release(const Frame&,double now,Why why);
    Kind kind_;Ops ops_;std::function<void(const std::string&)> log_;
    Counters counters_;
    bool frozen_=false,defeated_=false,weHid_=false;
    double frozenAt_=0,defeatAt_=0,lastTeleport_=-1e18,retryUntil_=-1e18,phaseBadSince_=-1;
    double teleports_[NotHoldTeleports]={-1e18,-1e18,-1e18};unsigned tHead_=0;
    RefreezeGate gate_;
    int lastGauge_=-1;
};
// The boss gauge message's constructor and release (boss_layout.h BossGauge): the pinned build's copies take the message in rcx, the
// Xbox build's (the RTTI-registered MsgScene constructor and RTTIObject destructor, this second) in rdx.
inline bool msgInRdx(const std::string& build){
#ifndef MUTANT_BOSSMIRROR_MSG_RCX
    return build=="xbox";
#else
    (void)build;return false;
#endif
}
// The pins of the native calls (the Xbox build's own bytes where its compile differs), checked once per image.
const codepins::Table& pinTable();
// The native Ops for one boss actor (Windows): the pinned calls of boss_layout.h on the actor `actor` of the kind. Throws when this
// build differs or the actor is not the boss's. Elsewhere it throws.
Ops nativeOps(discovery::Sampler&,Kind,uint64_t actor,uint64_t entity);
// The copy (or the owner's boss) as the game has it now; View{} (not realized) when the actor is not the pinned boss's. Windows only.
View nativeView(discovery::Sampler&,Kind,uint64_t actor,uint64_t entity);
// The owner's frame of that boss for State: what the copies follow.
storyboss::Mirror mirrorOf(const View&);
}
