#pragma once
// The BT (gazer, hunter, catcher, jellyfish) layout for the pinned build (13300582), one definition each, named after
// the game's classes (RTTI where it has them; the managers have no RTTI and are named by their strings). Evidence: the
// BT subsystem map's object model (sections 1-2 and 5.6) and mod/game_offsets.md. The actor manager and game actor
// layout (units, actors, NoActor) are in gamelayout.h. layout_audit.py holds the line (see gamelayout.h).
#include "gamelayout.h"
#include <cstdint>

namespace mod::game {

// The four BT managers, ticked back to back by the DS game-system update 0x2e108b0.
// Gazer manager G (0x19a0, vtable 0x3da5e08, no RTTI): voidout resource +0x68, ids +0x78/+0x80, concentration +0x230,
// timefall +0x238, areas +0x320/+0x328, active +0x330, field map +0x1750.
namespace GazerManager {
constexpr uint64_t Slot=0x7bebec0,Vtable=0x3da5e08;
constexpr uint64_t VoidoutResource=0x68,IdCount=0x78,Ids=0x80,Concentration=0x230,Timefall=0x238,AreaCount=0x320,
    Areas=0x328,Active=0x330,FieldMap=0x1750;
}
// Hunter manager H (0x250, built inline, no vtable): hands +0x00, strength +0x04, dir +0x08, level +0x10, grab +0x14,
// crowd list +0x50/+0x58, tar list +0xc0/+0xd0 (cap 10), hunt SRW lock +0x128, tar SRW lock +0x130, resource +0x138,
// active hunter area +0x140 (8-byte weak link), gold +0x244.
namespace HunterManager {
constexpr uint64_t Slot=0x7becbd0;
constexpr uint64_t Hands=0x00,Strength=0x04,Dir=0x08,Level=0x10,Grab=0x14,CrowdCount=0x50,Crowds=0x58,TarCount=0xc0,
    Tars=0xd0,HuntLock=0x128,TarLock=0x130,Resource=0x138,CrowdWeak=0x140,Gold=0x244;
constexpr int TarCapacity=10;
}
// One hunter crowd component (comp = hm+0x58[i] - 0x230), a DSHunterCrowdComponent (RTTI vtable 0x3da7f58). Local when
// comp+0x48 == area - 0x20. Field types come from the start request handler 0x29beb50, the hunt requests 0x29b8b50 /
// 0x29b8d60 / 0x29b8f80 and the crowd callbacks 0x29e29e0 / 0x29e5d50 (build 13300582):
//   +0x108 u8  crowd state (0 start, 1 follow, 2 waiting, 3 removal; removal sets 2);
//   +0x140 u32 target actor id from the start request. The game tests it with TargetActorMask, not against NoActor:
//         (id & 0x1fe000) == 0 means "no target actor" (0 included), 0x1fffff is the ctor's NoActor sentinel;
//   +0x150 u8  kind: the DSHunterManagerResource resource selector 0 Normal, 1 Blocker, 2 Gold, 3 Catcher, 4 Hideo.
//         It is ONE byte: +0x151 is the request flag and +0x152 another flag, so a 32-bit read at +0x150 includes
//         bytes the ctor does not initialise (0x153) and is meaningless;
//   +0x151 u8  start-request flag (0x29b8d60 writes 1 for the blocker/forced request path);
//   +0x228 u8  outside bool: 0x29e29e0 sets it when the centre is farther than radius from the target actor;
//   +0x260 f64[3] centre; +0x278 f32 radius; +0x280 f32 maximum/outside radius (ctor 1e6);
//   +0x288 TarRecord the crowd's own tar record: 0x29e29e0 fills pos/radius/height from the component's
//         StaticMeshInstance and 0x29beb50 appends it to hm+0xc0/+0xd0. The release path 0x29b9660 leaves it in the
//         list; the component's PrepareForRemoval handler 0x29d1290 swap-removes it, so a row can be seen between a
//         release and the component's destruction;
//   +0x2b0 i32 member count; +0x2c0 array of member component pointers;
//   +0x90 f64[3] where its update puts the area (state 0: 0x29e5d50 chases with it once the seconds at +0xd0 are over; state 1: the
//         player's place, only when he is its target); +0x110 f32 / +0x114 f32 the tar's size and height, +0x120 u8 what the tar does
//         (0 comes up at hands near him, 1 all of it, 2 goes down); +0x8b8 u32 what it does at all (from the kind): bit 0 it ends when no
//         gazer of this world hunts, bit 6 it speaks to the player, bit 7 tar, bit 8 rain round it.
namespace HunterCrowd {
constexpr uint64_t Vtable=0x3da7f58;   // DSHunterCrowdComponent RTTI vtable; the component itself has a class check
constexpr uint64_t EntryOffset=0x230,AreaRef=0x48,AreaRefOffset=0x20,State=0x108,Target=0x140,Kind=0x150,
    Flag=0x151,Place=0x90,PlaceHold=0xd0,TarSize=0x110,TarHeight=0x114,TarDoes=0x120,Does=0x8b8,Outside=0x228,Centre=0x260,Radius=0x278,MaxRadius=0x280,OwnTar=0x288,Members=0x2b0;
constexpr uint32_t TargetActorMask=0x1fe000;
constexpr uint8_t Hunts=0,Holds=1,Leaves=2;constexpr uint32_t EndsAlone=1,SpeaksToPlayer=1u<<6;
constexpr uint8_t KindNormal=0,KindBlocker=1,KindGold=2,KindCatcher=3,KindHideo=4,KindMax=KindHideo;
}
// One tar record in HunterManager::Tars (stride 0x20): f64 pos[3] +0x00, f32 radius +0x18, f32 height +0x1c.
namespace TarRecordLayout {
constexpr uint64_t Stride=0x20,Pos=0x00,Radius=0x18,Height=0x1c;
}
// Hunter manager native functions (pinned in huntertar.cpp).
namespace HunterNative {
constexpr uint64_t AreaMake=0x29b9180,HuntStart=0x29b8d60,TarRead=0x29be1f0,FoundHandler=0x29c49d0,HunterTick=0x29e1370,
    AreaReader=0x27ad2f0,TarAddSite=0x29beeb4,CrowdCtorTarget=0x29b44f0,LocoHmLoad=0x280aebb,LocoTarRead=0x280aedd;
}
// "DSCatcherJellyfishManager" J (0x120, vtable 0x3e09388, no RTTI).
namespace DSCatcherJellyfishManager { constexpr uint64_t Slot=0x7becbc0,Vtable=0x3e09388; }
// "DSCatcherManager" C (0x4f0, vtable 0x3daf258, no RTTI; ctor 0x29f12c0): fight records +0x88 (count) / +0x90,
// running +0xa0, cleared +0xa8 (count) / +0xac (capacity) / +0xb0 (data), first parameter +0xc0, lock +0xe8, craters +0x280, pending +0x290, crater
// resource +0x2a0, counter +0x2a8, dirty +0x2ac, territory lock +0x300, territories +0x308 (count) / +0x310, picked
// +0x328, eligible +0x330 (count) / +0x338.
namespace DSCatcherManager {
constexpr uint64_t Slot=0x7bee060,Vtable=0x3daf258;
constexpr uint64_t RecordCount=0x88,Records=0x90,Running=0xa0,ClearedCount=0xa8,ClearedCapacity=0xac,Cleared=0xb0,FirstParam=0xc0,Lock=0xe8,
    Craters=0x280,Pending=0x290,CraterResource=0x2a0,CraterCounter=0x2a8,CraterDirty=0x2ac,TerritoryLock=0x300,
    TerritoryCount=0x308,Territories=0x310,Picked=0x328,EligibleCount=0x330,Eligible=0x338;
}
// One catcher fight record (stride 0x110): entity +0x0, id +0x20 / +0x24, type +0x28, flags +0x2c, territory +0x30,
// ended +0xf0, percent +0xf4, slot +0x104.
namespace CatcherRecord {
constexpr uint64_t Stride=0x110;
constexpr uint64_t Entity=0x0,Id=0x20,Id2=0x24,Type=0x28,Flags=0x2c,Territory=0x30,Ended=0xf0,Percent=0xf4,Slot=0x104;
}
// DSCatcherTerritoryLocator: UUID +0x8, centre +0x20, resource +0x70, radius +0x80, annihilation radius +0x84,
// parameter +0x88, scene +0x1e0.
namespace DSCatcherTerritoryLocator {
constexpr uint64_t Vtable=0x3daf128;
constexpr uint64_t UUID=0x8,Centre=0x20,Resource=0x70,Radius=0x80,AnnihilationRadius=0x84,Param=0x88,Scene=0x1e0;
}
// A gazer actor (DSGazerGameActor): id +0x08, cause +0xcc, killer +0xd0, state +0xe8, life +0x180, detect +0x1a8,
// flags +0x1b4, prevLife +0x2b0, trigger config ptr +0x388 (trigger radius f32 at +0x98), scene +0x3a8.
// Update method: vfunc_28 at 0x2995210 (vtable slot 0x3da5848).
namespace DSGazerGameActor {
constexpr uint64_t Vtable=0x3da5768,UpdateVtableSlot=0x3da5848,UpdateRva=0x2995210;
constexpr uint64_t Id=0x08,Cause=0xcc,Killer=0xd0,State=0xe8,Life=0x180,Detect=0x1a8,Flags=0x1b4,PrevLife=0x2b0,
    TriggerConfig=0x388,TriggerRadiusInConfig=0x98,Scene=0x3a8;
}
namespace DSGazerGameActorUnit { constexpr uint64_t Vtable=0x3da58a8; }
namespace DSCatcherJellyfishGameActorUnit { constexpr uint64_t Vtable=0x3da81d8; }
namespace DSCatcherGameActor { constexpr uint64_t Vtable=0x3daf3e8; }
namespace DSCatcherGameActorUnit { constexpr uint64_t Vtable=0x3daf530; }
// DSCatcherBaseComponent: full +0x138, life +0x13c, bar +0x140, target +0x200, holds +0x262, annihilation +0x290.
namespace DSCatcherBaseComponent {
constexpr uint64_t Vtable=0x3daf340;
constexpr uint64_t Full=0x138,Life=0x13c,Bar=0x140,Target=0x200,Holds=0x262,Annihilation=0x290;
constexpr uint64_t Fight=0x50,Id=0x58,TimerDone=0x265,EndSent=0x274;
}
namespace DSCatcherTitanComponent { constexpr uint64_t Vtable=0x3dae7a0; }
namespace DSCatcherTitanDamageComponent { constexpr uint64_t Vtable=0x3dac080; }
namespace DSCatcherTitanPath { constexpr uint64_t Slot=0x7befe48,Vtable=0x3db4d88; }
// A BT unit's resource: pool +0x20, entities +0x24, body +0x38, original +0x40, catcher type byte +0x58 (catchers only:
// a gazer's +0x58 is its DefaultConfig pointer), parameter +0x60.
namespace BtUnitResource {
constexpr uint64_t Pool=0x20,Entities=0x24,Body=0x38,Original=0x40,CatcherType=0x58,Param=0x60;
}
// The catcher natives (DSCatcherManager methods; prologues pinned in codepins.h where called).
// The catcher start the mod makes (bts::nativeBring): the actor's flag word bit, the manager's start, prepared and go bytes, and
// the default rotation the command copies (36 bytes).
// A gazer's kill cause value (+0xcc) the mod maps (bts::causeCode).
namespace GazerCause { constexpr uint32_t Second=0x1322187; }
namespace CatcherBring {
constexpr uint64_t ActorFlags=0xe0,Start=0x112,Prepared=0x110,Go=0x111,DefaultRotation=0x4591d70;
}
namespace CatcherNative {
constexpr uint64_t Request=0x29fafb0,Notify=0x2a1c0e0,RecordEnd=0x2a6ad30,EndReason=0x2a6cf20,Command=0x2a928c0,
    FightRuns=0x2a15050,InSphere=0x2a158e0,Eligible=0x2a15c00,InEligibleTerritory=0x2a15b40,List=0x2a1cc50,
    Unlist=0x2a270c0,CraterGrow=0x2a6a260,GazerSetup=0x2994b40,JellySetup=0x29aad00;
}

// One crater record of the catcher manager's lists DSCatcherManager::Craters / Pending (no RTTI; named by its use,
// game_offsets.md "Voidout craters"): position +0x18 (3 x f64), radius +0x30, activated byte +0x3c, id +0x48, area +0x50,
// yaw +0x54, flags +0x58 (bit 0 disabled crater, bit 1 remove).
namespace CatcherCrater {
constexpr uint64_t Stride=0x60;
constexpr uint64_t Position=0x18,Radius=0x30,Activated=0x3c,Id=0x48,Area=0x50,Yaw=0x54,Flags=0x58;
}
}
