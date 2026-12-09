#pragma once
// A camp's say in who holds its members (docs/reference/features/enemies.md "Camps"). authority.h decides per member; a MULE camp
// changes hands as a whole, so the members of a camp get the same answer: the camp's spread scales how near a Sam must be and how much
// nearer than the authority's Sam it must be, an alerted camp is not handed to a Sam that is merely nearer, a camp just handed over (or
// that flapped) is held, a camp whose authority paused its game stays its, and a camp that is not loaded here is decided by distance
// alone. The result is a CampGate for Table::decide.
//
// Ported from Stranded Together's pure camp rules (TrollTaylor, pinned commit 937adbe, native/mod/enemy_rules.hpp: CampR, CampEngage,
// CampMargin, CampLeft, CampTakeBlock, CampDecide, CampChangeWindow, PauseKeeps, ClampPauseKeepS, Calm, CampAlerted), changed for N
// players: there is no host and guest, the camp's authority is whichever Sam's game holds it and any other Sam may be the one that takes
// it, so the rules become a gate on the existing member-level decision instead of a second protocol (no OWN/OWNACK: the epoch in each
// pose still settles who holds a member).
//
// Pure: no game, socket or clock.
#include "authority.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
namespace mod::authority::camp {
// EDSMulePhase (the game's enum): 0 Normal, 1 Return, 2 PreCaution, 3 Caution, 4 Evasion, 5 Alert (actor +0x110, muleengage.h).
constexpr uint8_t PhaseUnknown=0xff,PhaseCaution=3,PhaseMax=5;
// Calm: normal, returning to its post or pre-caution (suspicious: a camp's push never escalates its members with it). Caution and above, and an
// unreadable phase, are not calm.
inline constexpr bool calm(uint8_t phase){
#ifndef MUTANT_CAMP_UNKNOWN_CALM
    return phase<=2;
#else
    return phase<=2||phase==PhaseUnknown;   // the mutant: an unreadable phase counts as calm
#endif
}
// The spread of the camp's members (the farthest from their centre) scales the distances: r 10..120 m, a Sam engages within r + 30 of the
// nearest standing member (40..150 m), must be a margin nearer than the authority's Sam (0.3 r + 10, 15..40 m) and has left beyond engage + 20.
constexpr double RMinM=10,RMaxM=120,EngageMinM=40,EngageAddM=30,EngageMaxM=150,MarginMinM=15,MarginK=0.3,MarginAddM=10,MarginMaxM=40,LeftAddM=20;
inline constexpr double clamp(double v,double lo,double hi){return v<lo?lo:v>hi?hi:v;}
inline double rOf(double spreadM){
#ifndef MUTANT_CAMP_NO_R_CLAMP
    return clamp(spreadM,RMinM,RMaxM);
#else
    return spreadM;
#endif
}
inline double engageOf(double r){return clamp(r+EngageAddM,EngageMinM,EngageMaxM);}
inline double marginOf(double r){
#ifndef MUTANT_CAMP_FLAT_MARGIN
    return clamp(MarginK*r+MarginAddM,MarginMinM,MarginMaxM);
#else
    (void)r;return HysteresisM;   // the mutant: the member-level margin whatever the camp's spread
#endif
}
inline double leftOf(double r){return engageOf(r)+LeftAddM;}
// A camp is held this long after its last change (a hand-over, or a refusal) before another by proximity; one at most this often. A camp
// that changed hands more than FlipMax times in FlipWindowMs is flapping and holds still: threat hand-overs wait too.
constexpr uint64_t HoldMs=15000,FlipWindowMs=60000;
constexpr unsigned FlipMax=2,FlipRing=8;
// The camp's recent hand-overs (a ring of the newest FlipRing).
struct FlipWindow {
    uint64_t t[FlipRing]={};unsigned total=0;
    void add(uint64_t now){t[total%FlipRing]=now;++total;}
    unsigned within(uint64_t now,uint64_t windowMs=FlipWindowMs) const {
        unsigned k=0;for(unsigned i=0;i<std::min(total,FlipRing);++i)if(now>=t[i]&&now-t[i]<windowMs)++k;return k;}
};
// The authority's game is stopped (its pause menu, the map, the system pause: presence says so): a camp of its stays its for at most the cap
// of one stopped run (default 120 s; 0 off: the ordinary rules, where a pause over 3 s could hand a fight away; at most 600 s).
constexpr double PauseKeepDefaultS=120,PauseKeepMaxS=600;
inline constexpr double clampPauseKeepS(double s){return !(s>0)?0.0:s>PauseKeepMaxS?PauseKeepMaxS:s;}
inline constexpr bool pauseKeeps(bool fresh,double runMs,double capMs){return capMs>0&&fresh&&runMs>=0&&runMs<=capMs;}
struct Member {Vec3 at{};uint8_t phase=PhaseUnknown;bool standing=true;};
struct Env {
    std::vector<Member> members;
    bool loaded=true;              // a member of the camp is realized in this game (its phases are live; unloaded: its AI does not run here, its phase is stale)
    uint64_t sinceChangeMs=~uint64_t(0);   // since the camp's last hand-over (Table::lastChange) or refusal; never: large
    unsigned flips=0;              // FlipWindow::within
    bool authorityPaused=false;    // pauseKeeps for the authority's game
    bool memberDown=false;         // a member is down on the authority's side
    bool outcomesCarried=true;     // the conditions of its members reach every game (enemyhit Say); false: a down member's state would be lost on a hand-over
};
// The spread of the standing members (the farthest from their centre, 3-D); all members when none stands.
inline double spreadOf(const std::vector<Member>& m){
    std::vector<const Member*> use;for(const auto& x:m)if(x.standing)use.push_back(&x);
    if(use.empty())for(const auto& x:m)use.push_back(&x);
    if(use.empty())return 0;
    Vec3 c{0,0,0};for(auto* x:use)for(int i=0;i<3;++i)c[size_t(i)]+=x->at[size_t(i)];
    for(auto& v:c)v/=double(use.size());
    double s=0;for(auto* x:use){double d=0;for(int i=0;i<3;++i)d+=(x->at[size_t(i)]-c[size_t(i)])*(x->at[size_t(i)]-c[size_t(i)]);s=std::max(s,std::sqrt(d));}
    return s;
}
// The camp's alert: a loaded camp with a standing member that is not calm. Unloaded camps are decided by distance alone (an unloaded camp's
// phase is stale: its AI does not run here).
inline bool alerted(const Env& e){
#ifndef MUTANT_CAMP_UNLOADED_PHASE
    if(!e.loaded)return false;
#endif
#ifndef MUTANT_CAMP_DOWN_ALERTS
    for(const auto& m:e.members)if(m.standing&&!calm(m.phase))return true;
#else
    for(const auto& m:e.members)if(!calm(m.phase))return true;   // the mutant: a member that lies down still alerts the camp
#endif
    return false;
}
inline CampGate gateFor(const Env& e){
    CampGate g;
    const double r=rOf(spreadOf(e.members));
    g.engageM=engageOf(r);g.marginM=marginOf(r);g.keepMs=HoldMs;
    for(const auto& m:e.members)if(m.standing)g.at.push_back(m.at);
    if(g.at.empty())for(const auto& m:e.members)g.at.push_back(m.at);   // none standing: every member counts
#ifndef MUTANT_CAMP_NO_PAUSE
    if(e.authorityPaused){g.holdStale=true;g.blockNearer=true;g.why="its authority's game is stopped (the pause keep)";return g;}
#endif
#ifndef MUTANT_CAMP_NO_FLIP
    if(e.flips>=FlipMax){g.blockNearer=g.blockThreat=true;g.why="the camp flapped (2 hand-overs a minute)";return g;}
#endif
#ifndef MUTANT_CAMP_NO_HOLD
    if(e.sinceChangeMs<HoldMs){g.blockNearer=true;g.why="the camp's hold (15 s since its last change)";return g;}
#endif
#ifndef MUTANT_CAMP_NO_ALERT
    if(alerted(e)){g.blockNearer=true;g.why="a member is in caution or alert";return g;}
#endif
#ifndef MUTANT_CAMP_NO_DOWN_HOLD
    if(e.memberDown&&!e.outcomesCarried){g.blockNearer=true;g.why="a member is down and its outcome would not carry";return g;}
#endif
    return g;
}
// What the gate comes to for the authority's Sam beyond the camp's reach (left): the Sam has left the camp; the rules above still keep it
// with the authority (nobody else near), the caller may let it go to nobody when this is true.
inline bool left(const Env& e,double samDistanceM){return samDistanceM>leftOf(rOf(spreadOf(e.members)));}
}
