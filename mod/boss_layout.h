#pragma once
// The story boss copy's layout for the pinned build (13300582), one definition each: the two human bosses' actors (Cliff,
// Higgs), the calls that freeze, place, hide and gauge a boss copy, the two damage appliers, and the game's own damage path
// (an attack context, a DamageInfo, the entity's OnHit). Every address here is an image RVA; the pins that check them are in
// bossmirror.cpp and damageapply.cpp (codepins.h). layout_audit.py holds the line, as for gamelayout.h.
//
// Evidence: the addresses and the way to use them were first published by Stranded Together (TrollTaylor, pinned commit
// 937adbe: native/mod/boss_share.cpp, enemy_sync.cpp, boss_buff.cpp, enemy_combat.cpp, bt_catlink.cpp) and checked against
// this executable (mod/game_offsets.md, "Stranded Together addresses (batch 1, static)"; the same RVA as their VA minus
// 0x140000000). Static: nothing here has run in OpenStrand yet.
#include "gamelayout.h"
#include <cstdint>

namespace mod::game {

// Both bosses are GameActors with their own vtables. Flags at GameActor +0x88: bit 0 hidden (vt+0x48), bit 1 asleep (vt+0x50).
namespace BossActor {
constexpr uint64_t Flags=0x88;
constexpr uint32_t Hidden=1,Asleep=2;
constexpr uint64_t SlotSetPlace=0x10,SlotTeleport=0x40,SlotHidden=0x48,SlotSleep=0x50;   // vtable offsets
}
// DSCliffGameActor (vtable 0x3e2c958): life +0x160 of [+0xb8]+0x20, state +0x1f4 (2: his death 0x2fbcb20 ran), phase +0x1fc,
// flags +0x1f8 (bit 14 Occupied: the game's own sequence hold; bit 12: damage x0.1, life floored at 1).
namespace DSCliffGameActor {
constexpr uint64_t Vtable=0x3e2c958,UnitVtable=0x3e2a8b0,SetPlace=0x2fe3550,Hidden=0x2fc58b0,Sleep=0x22f7fe0;
constexpr uint64_t Life=0x160,Config=0xb8,ConfigMaxLife=0x20,State=0x1f4,Phase=0x1fc,Flags=0x1f8;
// Sections he has ended (his life function 0x2fe9c10: the next line is max - max*[config+0x3c]*(sections+1); static 2026-12-17).
constexpr uint64_t Sections=0x210,ConfigSectionShare=0x3c;
constexpr uint32_t Occupied=1u<<14,NoDamage=1u<<12;
constexpr uint8_t StateDead=2;
}
// DSCliffDamageComponent (vtable 0x3e2c8e0): actor = [comp+0x60]; the entity's component list finds it.
namespace DSCliffDamageComponent { constexpr uint64_t Vtable=0x3e2c8e0,Actor=0x60,Hud=0x58,HudId=0x314,HudLock=0x318; }
// DSHiggsGameActor (vtable 0x3e2b738): phase u8 +0x154 (0..2; 3 is a one-update reset to the script's initial phase, and what
// the reader sees past his last phase), life +0x158, the full life of phase p at +0x160 + 4p, the phase-2 "down" latch u8 +0x174,
// flags +0x150 (0x20: Occupied, handler 0x2fd57f0 behind the thunk 0x2ff2a40).
namespace DSHiggsGameActor {
constexpr uint64_t Vtable=0x3e2b738,UnitVtable=0x3e2b878,SetPlace=0x22f8aa0,Hidden=0x2fc58e0,Sleep=0x2fdd890;
constexpr uint64_t Phase=0x154,Life=0x158,PhaseFull=0x160,Down=0x174,Flags=0x150;
// The phase setter 0x2fe3320 clears +0x172 and, in phase 0, copies +0x16c to +0x15c (the phase's difficulty word).
constexpr uint64_t PhaseRelease=0x172,PhaseDifficulty=0x16c,PhaseDifficultyOut=0x15c;
constexpr uint32_t Occupied=0x20;
}
// OnMsgDamage stamps LastSerial after appending to the queue (0x2fc8ce0).
namespace DSHiggsDamageComponent { constexpr uint64_t Vtable=0x3e291f0,QueueCount=0xb0,LastSerial=0x1a0; }
// The common actor calls: the actor teleport (vt+0x40), Entity_ExportedSetWorldTransform, PostToActor (registry, actor id,
// message, immediate) and the Occupied message (constructor 0x22fd130, vtable 0x3cfc0b8, flag byte +0x10).
namespace BossCalls {
constexpr uint64_t Teleport=0x22f8d90,SetWorldTransform=0x2361ea0,PostToActor=0x22fb870;
constexpr uint64_t OccupiedCtor=0x22fd130,OccupiedVtable=0x3cfc0b8;
constexpr uint64_t MessageFlag=0x10;
}
// The boss gauge the life function 0x2fe9c10 posts (MsgMissionGameActorNotify, size 0x38, built by 0x240b760): sender type
// +0x18 = 0x17, sender id +0x1c (the HUD id, 0x1fffff when none), identifier +0x20 = 0x34d394f, life +0x24, max life +0x28 (ints),
// +0x30 = 0; posted to the mission system with 0x33bacf0(manager, message, 0, 0) and destroyed with 0x19f0360.
namespace BossGauge {
constexpr uint64_t LifeFunction=0x2fe9c10,Ctor=0x240b760,Vtable=0x3da5df0,VtableFirst=0x299ded0,Post=0x33bacf0,Manager=0x7c0afd8,Dtor=0x19f0360;
constexpr uint64_t MessageBytes=0x80,SenderType=0x18,SenderId=0x1c,Identifier=0x20,Life=0x24,MaxLife=0x28,Tail=0x30;
constexpr uint32_t Type=0x17,Hash=0x34d394f,NoId=0x1fffff;
}
// The two damage appliers (one caller each: the damage components' OnMsgEntityUpdate). The queue entry: Cliff floats +0 (life
// damage), +4, +8 (stamina), attack u16 +0xc, the hit point +0x50 (4 floats); Higgs life damage float +0x40, kind +0x68 (6: his
// phase-2 special), attack u16 +0x5c (read by the caller 0x2fdb010, not by the applier).
namespace BossApplier {
constexpr uint64_t Cliff=0x2fb6fb0,Higgs=0x2fea2e0;
constexpr uint64_t CliffSerial=0x60,HiggsSerial=0x48; // attack parameters +8, copied by the two MsgDamage handlers
constexpr uint64_t CliffDamage=0x0,CliffStamina=0x8,CliffAttack=0xc,CliffPoint=0x50;
constexpr uint64_t HiggsDamage=0x40,HiggsKind=0x68,HiggsAttack=0x5c,HiggsComponentEntity=0x48;
constexpr uint32_t HiggsKindSpecial=6;
constexpr uint64_t EntryBytes=0x74;   // what a synthesized entry holds (the Cliff applier reads up to +0x70)
}
// The game's damage path for one hit: an attack context (owner entity or none, u16 attack) whose parameter block P = ctx+0x120
// holds the attack's resource (+0x18, from the attack registry), serial (+0x08) and the attacker id (+0x20); a DamageInfo
// built by 0x2314190 and handed to the receiver's vt+0x10, which for every entity is OnHit 0x2349a10 (entity+0x38 is the
// receiver). The attack registry (+0x60 count, +0x68 list, entry +0x20 u16 attack). DamageInfo: part +0x68, amount +0x78,
// multiplier +0x48, normal +0x50, point +0x80 (3 f64), byte +0x98 = 1, handle +0x28 released by 0x2463390.
namespace DamageApply {
constexpr uint64_t CtxCreate=0x298ac90,CtxParams=0x294ddf0,DamageInfoInit=0x2314190,Release=0x2463390,OnHit=0x2349a10;
constexpr uint64_t Sixteen=0x7bc3b80,AttackRegistry=0x7beb0f8;
constexpr uint64_t ReceiverOfEntity=0x38,ReceiverVt=0x10,ReceiverTag=8;
constexpr uint64_t ParamsFromCtx=0x120,ParamAttack=0x0c,ParamResource=0x18,ParamSerial=0x08,ParamB12e=0x0e,ParamV130=0x10,ParamB180=0x60,
    ParamPower=0x64,ParamV188=0x68,ParamCredit=0x20,CtxRef=0xe8;
constexpr uint64_t RegistryCount=0x60,RegistryList=0x68,AttackId=0x20,AttackFlags=0x90,RegistryPlayerSlot=0x40;
constexpr uint64_t DamageInfoBytes=0xb0,DiPart=0x68,DiMult=0x48,DiNormal=0x50,DiHandle=0x28,DiPoint=0x80,DiFlag=0x98,DiZero=0x60;
}

}
