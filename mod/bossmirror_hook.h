#pragma once
// The two boss damage appliers (Cliff 0x2fb6fb0, Higgs 0x2fea2e0), detoured:
// - While a visitor's boss copy is frozen to follow the owner's boss (watch), the local damage its game would apply to the
//   copy is dropped and the hit is captured to go to the owner instead (a visitor's hit must not hurt a copy that is only a picture).
// - On the owner when group_boss_scale is active with >= 2 players (scale), the applier entry's native life damage (+0x00 Cliff,
//   +0x40 Higgs unless kind +0x68 == 6 phase-2 finish) is scaled by damageScale(players) before the game's applier runs, because
//   both bosses ignore DamageInfo.amount and derive damage from the attack id (game_offsets.md).
// Pins and patch use codepins.h / codepatch.h (docs/design/hot-reload.md).
#include "bossmirror_rules.h"
#include "codepins.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>
namespace mod::bossmirror::hook {
struct Captured {
    Kind kind=Kind::Cliff;
    uint16_t attack=0;
    float amount=0;                        // the life damage the applier would have taken, capped at the gate's most
    uint8_t hitKind=0;                     // the entry's kind (Higgs: 6 is his phase-2 scripted finish, MsgDSHiggsTarryDamage)
    bool hasPoint=false;
    std::array<float,3> point{};           // world, game axes (the hit point of the entry), when it has one
};
// What the applier detour decided for one call (shared between the Windows detours and the game-free fake oracle).
enum class Action : uint8_t { Pass, Drop, Scaled };
// The last applier entry the detours saw for a boss that is not a watched copy: the native read a live acceptance uses to
// prove the pinned attack and its life damage, and what the detour did to it. Read only; a watched copy's dropped call is not
// recorded (it captures instead). `targetMatch`: the component's actor (Cliff) or entity (Higgs) is the armed scale target.
struct ApplierRead {
    bool valid=false;
    Kind kind=Kind::Cliff;
    uint16_t attack=0;
    float raw=0,out=0,factor=1.f;          // the entry's life damage before/after the detour's write
    bool targetMatch=false,scaled=false;
    bool finish=false;                      // the detour marked this entry as Higgs's kind-6 phase-2 finish (matched serial)
    uint64_t calls=0;                       // recorded non-watched applier calls (a new call raises it)
};
// The last recorded ApplierRead (zeroed valid=false before the detours first run).
ApplierRead lastApplier();
// Verify the pinned prologues of both appliers in `s` (portable, read-only; returns false and fills `why` on unknown builds).
bool verifyPins(discovery::Sampler&,std::string& why);
// The two appliers' pins: the pinned prologues and the Xbox build's own bytes.
const codepins::Table& pinTable();
// Install both detours (throws when this build differs); idempotent. uninstall() puts the code back.
void install(discovery::Sampler&);
void uninstall();
bool installed();
// Watch the copy whose actor is `actor` (0: none): its damage is dropped and captured. One per kind.
void watch(Kind,uint64_t actor);
// Scale the owner's active boss at the applier (target: Cliff actor at comp+0x60; Higgs entity at comp+0x48; 0: off).
// `factor` is sanitized into [ScaleMin, 1.0]; >= 1.0 or target 0 disables scaling.
void scale(Kind,uint64_t target,float factor);
// Sent before OnHit. Closing a missing serial and accepting it in dispatch are mutually exclusive.
// Only a matching target and serial can mark a finish. A late cancelled entry must never reach capture or native damage.
void expect(uint32_t serial,Kind,uint64_t target,bool finish,bool copy);
enum class Arrival { Waiting, Arrived, Missing };
Arrival receipt(uint32_t serial,bool close);
void worldChanged(); // old world queues no longer exist
// The pointer value the applier compares without dereferencing the stored target (Cliff: actor; Higgs: entity).
inline constexpr uint64_t scaleTargetOf(Kind k,uint64_t actor,uint64_t entity){return k==Kind::Cliff?actor:entity;}
// Portable applier dispatch used by both the Windows detours and the game-free fake oracle.
// `watchedMatch` is checked first: a watched visitor copy always drops without scaling or calling the original applier.
Action dispatchCliff(uint64_t actualActor,bool watchedMatch,uint8_t* entry);
Action dispatchHiggs(uint64_t actualEntity,bool watchedMatch,uint8_t* entry);
// What was captured since the last call (oldest first); at most 64 are kept.
std::vector<Captured> take();
uint64_t dropped();                        // calls dropped for a watched copy
uint64_t scaled();                         // calls scaled on the owner's boss
// Clears watch/scale state, captured queue, counters and the last applier read (does not touch code patches; for tests).
void resetState();
}
