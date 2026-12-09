#pragma once
// A MULE puppet's layout for the pinned build (13300582), one definition each: the sequence bits the game's Occupied message sets, the actor
// calls that place, hide and sleep a copy, the weapon flag the freeze sets, the hold the game itself puts on a copy in a cutscene. Every
// address is an image RVA; the pins that check them are in enemypuppet.cpp (codepins.h). boss_layout.h has the calls the bosses share
// (PostToActor, the Occupied message, the actor teleport, Entity_ExportedSetWorldTransform).
//
// Evidence: first published by Stranded Together (TrollTaylor, pinned commit 937adbe: native/mod/enemy_sync.cpp kMuleVt, kVtSet, kVtPlace,
// kVtHidden, kVtSleep, kRequiredVt, kNpcWeaponUpdate, kMuleWeaponOcc, kVtCutsceneRel, kActSave) and checked against this executable
// (mod/game_offsets.md, "Stranded Together addresses (batch 1, static)" and "Enemy puppets (batch 3, static)"). Static: nothing here has run in
// OpenStrand yet.
#include "gamelayout.h"
#include <cstdint>
namespace mod::game {
namespace PuppetMule {
// The actor's flags word +0x88: bit 0 hidden (vt+0x48), bit 1 asleep (vt+0x50).
constexpr uint64_t Flags=0x88;
constexpr uint32_t HiddenBit=1,AsleepBit=2;
// The sequence word DSMuleGameActor::LifeFlags (+0xea4): bit 13 the game's Required, bit 14 Occupied. Occupied{1} sets bit 14, Occupied{0}
// clears it; Required{0} clears bit 13 (never clear a bit 13 the game set: the freeze notes it before).
constexpr uint32_t SeqRequired=1u<<13,SeqOccupied=1u<<14;
// The message vtable of Required (the Occupied one is BossCalls::OccupiedVtable); same layout, flag byte +0x10.
constexpr uint64_t RequiredVtable=0x3cfc0a0;
// The MULE actor's vtable slots (the MULE's own functions where it has them): set place (vt+0x10), actor teleport (vt+0x40, the one
// enemyposes::nativeTeleport calls), hidden (vt+0x48), asleep (vt+0x50), the cutscene hold Occupied{0} ends with (vt+0x138: hides and sleeps
// the actor).
constexpr uint64_t SlotSetPlace=0x10,SlotTeleport=0x40,SlotHidden=0x48,SlotSleep=0x50,SlotCutsceneHold=0x138;
constexpr uint64_t FnSetPlace=0x2acfeb0,FnTeleport=0x2ad20a0,FnHidden=0x2ab1090,FnSleep=0x22f7fe0,FnCutsceneHold=0x2dca0f0;
// The actor's place +0x28 (a WorldTransform) and the bytes the game's own far placement saves around vt+0x40 and puts back (0x2b5bae0).
constexpr uint64_t TransformRotation=0x18,PlaceAt=0x28,FarSave=0xd0,FarSaveBytes=0x3c;
// The NPC weapon component's flag: the weapon update (0x2bb5c70) returns at once while it is set; Occupied{1} sets it through the weapon's own
// Occupied handler (0x2b07fb0), so a frozen MULE cannot shoot. Put back after a release that left it set (a MULE that is not down, dead or hidden).
constexpr uint64_t WeaponComponentVtable=0x3dba588;
constexpr uint64_t FnWeaponUpdate=0x2bb5c70,FnWeaponOccupied=0x2b07fb0,WeaponFlag=0x268;
}
}
