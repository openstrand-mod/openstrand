#pragma once
// The game's memory layout for the pinned build (13300582): one definition per global, vtable and field, named after
// the game's own classes (the Decima RTTI names; where a class has no RTTI the name its strings or exports give, said
// so). A feature names game memory through these namespaces (`game::DSPlayerEntity::InventoryComponent`) rather than a
// literal or a private constant of its own. Code pins (the bytes a native call checks) stay in codepins.h.
//
// Evidence: mod/game_offsets.md and the RE atlas. Addresses are image RVAs: a global is a pointer slot (read
// *(image+Slot)), a vtable is compared with image+Vtable. Offsets are bytes from the object's start.
//
// The BT and catcher layouts are in bt_layout.h. layout_audit.py (make test) holds the line: raw addresses and offsets
// in mod/*.cpp may only go down, and a value defined here may not be defined again elsewhere.
#include "../core/core.h"
#include <cstdint>

namespace mod::game {

// ---- Engine helpers ------------------------------------------------------------------------------------------------
namespace Engine {
constexpr uint64_t Free=0x19d5870;              // the game's allocator free (0x19d5870(ptr))
}
// The application object (vtable 0x3ba6488, no RTTI; ctor 0x1a16c20). TextLanguage: ELanguage of every text the game shows (its getter, slot +0xb0,
// is asked by each LocalizedTextResource); the speech's is at +0xb4.
namespace Application {
constexpr uint64_t Slot=0x577d3f0,TextLanguage=0xb0;
}
// Weak pointers (WeakPtrRTTITarget) point 0x20 into the object: subtract Bias for the object itself.
namespace WeakPtrRTTITarget {
constexpr uint64_t Bias=0x20;
}
// A reflected type descriptor: u16 type id +0x0 and its range +0x2 (given at start-up), name +0x40.
namespace RTTI {
constexpr uint64_t TypeId=0x0,TypeRange=0x2,TypeName=0x40;
}

// ---- Entity (RTTI Entity, vtable 0x3d04050) ------------------------------------------------------------------------
// subsystem-entity map 2.1: tree +0x70/+0x78/+0x80, flags +0x88, components +0x90/+0x98, transform +0xc8 (3 x f64
// position) and +0xe0 (3x3 f32 rows), GameActor id +0x314 (NoActor when none).
namespace Entity {
constexpr uint64_t Vtable=0x3d04050;
constexpr uint64_t UUID=0x8,Resource=0x58,Parent=0x70,FirstChild=0x78,NextSibling=0x80,Flags=0x88,
    ComponentCount=0x90,Components=0x98,Mover=0xb0,Model=0xb8,Destructibility=0xc0,Position=0xc8,Rotation=0xe0,
    Faction=0x178,ActorId=0x314,
    UpdateRate=0x204;                            // a byte, 0..6 = 10/15/30/60/120/144/240 Hz
constexpr uint64_t SetUpdateRate=0x235f5a0;      // Entity::SetUpdateFrequency(entity, step): the code checked by Runtime::perfCallsUsable
constexpr uint64_t TransformSize=60;            // position (24) + rotation (36)
}
// A component's owning entity (+0x48) and its resource (+0x30).
namespace EntityComponent {
constexpr uint64_t Resource=0x30,Owner=0x48;
}

// ---- The player ----------------------------------------------------------------------------------------------------
// DSPlayerEntity (0x55a0): the porter. Component pointers cached by DSPlayerEntity::OnMsgEntityInit 0x271fa60
// (subsystem-entity map 2.5). +0x54c8 is the INVENTORY component (the battery and scan state live inside it).
namespace DSPlayerEntity {
constexpr uint64_t Vtable=0x3d7d0d8,GetRTTI=0x2711b40,Descriptor=0x4bc6e00;
constexpr uint64_t Controller=0x5460,ParamComponent=0x54c0,InventoryComponent=0x54c8,CarrierComponent=0x54d0,
    PadOperatorComponent=0x54d8,LifeComponent=0x54e0,SoundComponent=0x54e8,PaintEffectComponent=0x54f0,
    StreamingControlComponent=0x54f8,UIComponent=0x5500;
}
namespace DSPlayerMover { constexpr uint64_t Vtable=0x3d6f018; }
// An animation manager's exported setters, one for each kind of control (manager, index, value).
namespace AnimationVariables { constexpr uint64_t SetBool=0x23971e0,SetFloat=0x2397220,SetVec3=0x2397260,SetVec4=0x23972c0; }
namespace DSOdradekArmEntity { constexpr uint64_t Vtable=0x3da2ee8; }   // the scanner on the shoulder: a child of the body that puts itself there
// DSPlayerController (+0x5460): the control array +0x5370, the DSPlayerState +0x54a0.
namespace DSPlayerController {
constexpr uint64_t Vtable=0x3d6f488,Controls=0x5370,State=0x54a0;
}
// DSPlayerState: back pointer to the porter +0x30, the DSPlayerParamComponent +0x428, the states' slots from +0x820 (one pointer
// each; a state's byte +8 bit 0: running, +0x50: the DSPlayerState), the walking state in slot 36, the rest state in slot 22 (the part
// that runs +0x108, the part asked for next +0x10a).
namespace DSPlayerState { constexpr uint64_t Vtable=0x3d82348,Owner=0x30,Params=0x428,Slots=0x820,SlotRunning=0x8,SlotOwner=0x50,RestPart=0x108,RestAsk=0x10a;constexpr unsigned WalkingSlot=36,RestSlot=22; }
namespace DSPlayerParamComponent { constexpr uint64_t Vtable=0x3d7cb10; }
// DSPlayerLifeComponent (+0x54e0): blood +0xc0 of +0xc4, stamina +0x110 of +0x104 (ceiling +0x108), the air in his lungs +0x140 of +0x144;
// the byte +0x168: bit 2 he holds his breath (what the game's own fact BreathHold is set to), bit 4 his lungs are empty.
namespace DSPlayerLifeComponent {
constexpr uint64_t Vtable=0x3d7cbb0,Blood=0xc0,BloodMax=0xc4,StaminaMax=0x104,StaminaCeiling=0x108,Stamina=0x110,Lungs=0x140,LungsMax=0x144,Breath=0x168;
constexpr uint8_t BreathHeld=4,LungsEmpty=0x10;
}
// DSPlayerInventoryComponent (+0x54c8): back pointer to the entity +0x60; boots +0x4d80/+0x4d88; battery +0x4810 of
// +0x4814 (+0x47f8 cleared); scan state +0x4850, scan count +0x4874.
namespace DSPlayerInventoryComponent {
constexpr uint64_t Vtable=0x3d81a88;
constexpr uint64_t Owner=0x60,Boots=0x4d80,BootsComponent=0x4d88,BatteryClear=0x47f8,Battery=0x4810,BatteryMax=0x4814,
    ScanState=0x4850,ScanCount=0x4874;
}
// The resident double: a DSPlayerAKukanEntity, child of the porter's camera entity.
namespace DSPlayerAKukanEntity { constexpr uint64_t Vtable=0x3d7de48; }

// Player (0x150, RTTI): the player record. Player_ExportedIsLocalHuman 0x23ca080 is Local (+0x78) set and NotHuman
// (+0x79) clear; Number (+0x88) is the player number the game's lookup 0x23c60b0(manager, number) matches.
namespace Player {
constexpr uint64_t Vtable=0x3d0f1c0;
constexpr uint64_t Entity=0x70,Local=0x78,NotHuman=0x79,Number=0x88;
}
// PlayerGame (0x6a0, derives Player): view +0xd0, teleport mode +0x16c, the info block +0x2b0 (copies of the gauges).
namespace PlayerGame {
constexpr uint64_t Vtable=0x3d5c860,GetRTTI=0x262b920;
constexpr uint64_t View=0xd0,TeleportMode=0x16c,Info=0x2b0;
}
// The player manager (0x68, vtable 0x3d5d2f0, no RTTI; made in 0x262d330). Four player lists: count +0x8+0x10*i,
// items +0x10+0x10*i; a cached pick per list +0x48+8*i. The game's player-number lookup 0x23c60b0(manager, n) walks
// list 3 (Count/Players) for the record whose Number is n; its local porter getter 0x283ec30 is number 0's entity.
// Player_sExportedGetLocalPlayer (0x23ca2e0) instead reads the selection record at image+Selection (a constant .data
// record {list 0, local, human, no filter}, never written by code) and returns the cached pick +0x48.
namespace PlayerManager {
constexpr uint64_t Slot=0x7bc7568,Vtable=0x3d5d2f0;
constexpr uint64_t Count=0x38,Players=0x40,Cached=0x48;
constexpr uint64_t Selection=0x4b1acb8;
constexpr uint64_t NumberLookup=0x23c60b0,LocalEntity=0x283ec30;
}
// The DS player system (not a Player): scan range, room facility, model table.
namespace DSPlayerSystem { constexpr uint64_t Slot=0x7be7980; }

// ---- Game actors (simulation layer above entities) -----------------------------------------------------------------
// The game actor manager M = *(image+Slot) (no RTTI; made 0x2e0d090): units +0x440 (count) / +0x448 (array), the
// locator map +0x4c0. ActorById 0x22fa980(M, id) resolves an actor id (subsystem-entity map 2.3).
namespace GameActorManager {
constexpr uint64_t Slot=0x7bbb8c0;
constexpr uint64_t UnitCount=0x440,Units=0x448,LocatorMap=0x4c0;
constexpr uint64_t ActorById=0x22fa980,ActorByLocator=0x22faa50;
}
// GameActorUnit (0x220, RTTI base of every unit): resource +0x80, first actor id +0x30, actors +0x40 (count) / +0x48.
namespace GameActorUnit {
constexpr uint64_t Descriptor=0x4af0d60;
constexpr uint64_t FirstId=0x30,ActorCount=0x40,Actors=0x48,Bodies=0x50,BodyArray=0x58,Resource=0x80;
}
// GameActor (RTTI): id +0x8, unit +0x10, locator +0x18, live +0x20, LOD +0x24, place +0x28, the body's entity as a
// weak pointer +0x68 (entity = *(actor+EntityWeak) - WeakPtrRTTITarget::Bias). NoActor: the game's "no actor" id.
namespace GameActor {
constexpr uint64_t Id=0x8,Unit=0x10,Locator=0x18,Live=0x20,Lod=0x24,Place=0x28,Rotation=0x40,EntityWeak=0x68;
constexpr uint32_t NoActor=0x1fffff;
}
// GameActorLocator (RTTIRefObject): the level object that places an actor; its ObjectUUID +0x8 names the actor in every
// player's game (subsystem-entity map: equal across copies for MULEs and gazers, live 2026-11-12).
namespace GameActorLocator { constexpr uint64_t UUID=0x8; }
// The MULE manager (0xc50, no RTTI; made with the actor manager).
namespace MuleManager { constexpr uint64_t Slot=0x7bf09d8; }
namespace DSMuleGameActorUnit { constexpr uint64_t Vtable=0x3db71b8; }
// DSMuleGameActor: life state +0xea0 (1, 2 up; 4 down; 3 dead; 5 removed), its flags +0xea4 (the down kind in bits 19-21).
namespace DSMuleGameActor {
constexpr uint64_t Vtable=0x3db7078;
constexpr uint64_t LifeState=0xea0,LifeFlags=0xea4,Head=0xea8;    // Head: the bytes up to and including the flags
}
// A MULE camp (CP: checkpoint): its unit and the camp actor's phase (EDSMulePhase, 0 normal .. 5 alert) +0x214.
namespace DSMuleCPGameActorUnit { constexpr uint64_t Vtable=0x3dbe8d0; }
namespace DSMuleCPGameActor { constexpr uint64_t Phase=0x214; }
// The porter's GameActor id global.
namespace PorterActor { constexpr uint64_t IdSlot=0x7bfcfc8; }

// ---- AI chain ------------------------------------------------------------------------------------------------------
// entity components -> DSAIIndividualComponent (or its base AIIndividualComponent) -> +Ai / +AiAgain -> DSAIIndividual.
namespace AIIndividualComponent {
constexpr uint64_t Vtable=0x3dc9c10;
constexpr uint64_t Ai=0x50,AiAgain=0x80;
}
namespace DSAIIndividualComponent { constexpr uint64_t Vtable=0x3dca218; }
// DSAIIndividual: state +0x48, threats +0xe50 (stride 0xf0: state +0xc), alert +0x2d70, target +0x2dd0.
namespace DSAIIndividual {
constexpr uint64_t Vtable=0x3e11880;
constexpr uint64_t State=0x48,Threats=0xe50,ThreatStride=0xf0,Alert=0x2d70,Target=0x2dd0;
}
namespace AIThreat { constexpr uint64_t Object=0x0,State=0xc; }
// AIManagerGame (RTTI, 0xcb0f0): the same object behind two slots.
namespace AIManagerGame { constexpr uint64_t Slot=0x7be0d38,SlotAgain=0x7c2abc8; }

// ---- The world -----------------------------------------------------------------------------------------------------
// The world / entity manager: UUID map +0x2c0, listeners +0x420, ControlledEntity list +0x438.
// Its lock (a critical section) +0x30; the listeners {count +0x420, data +0x428} (slot 0 OnAdded(this,
// entity), slot 1 OnRemoved(this, entity)); a pointer array's append 0x1904030(array, value), the listener's removal
// 0x237b7f0(world, listener) (it takes the lock). The DS world class: bosstrap.h leave::WorldClass.
namespace World { constexpr uint64_t Slot=0x7bc4e70,Lock=0x30,Listeners=0x420,ListenerArray=0x428,ArrayAppend=0x1904030,RemoveListener=0x237b7f0; }
// GameModule (0xc90, RTTI): pause counter +0x20, time scale +0xc4, UI clock (f64) +0xd0, save system +0x2a0, movie +0x880.
namespace GameModule {
constexpr uint64_t Slot=0x7be6318,Vtable=0x3d5ca18;
constexpr uint64_t PauseCounter=0x20,TimeScale=0xc4,UiClock=0xd0,SaveSystem=0x2a0,Movie=0x880;
constexpr uint64_t AreaId=0x262a860;            // u16 area id getter (0x262a860(module))
}
// DSGameState (0x28, RTTI vtable, no reflected members): +0x8, the state bits +0x10.
namespace DSGameState { constexpr uint64_t Slot=0x7bf6e88,Vtable=0x3dfedb0,Bits=0x10; }
// The menu object: exists only while a menu is open.
namespace Menu { constexpr uint64_t Slot=0x57965f8; }
// The UI hub U = *(image+Slot): a StateObject-derived object with no RTTI of its own (vtable 0x3e37280 is one of
// StateObject's); getter 0x30125a0. Action source +0x58, the device +0x150, menu data +0x318, menu stack +0x390/+0x398.
namespace UIHub {
constexpr uint64_t Slot=0x7c00128,Vtable=0x3e37280,Getter=0x30125a0;
constexpr uint64_t ActionSource=0x58,Device=0x150,MenuData=0x318,MenuStack=0x390,MenuStackItems=0x398;
constexpr uint64_t FadeObject=0x3e8;   // the screen fade object the mission scripts' FadeOutScreen / FadeInScreen use (movefade.h)
// The input-lock state the title screen's New Game start and flow end take/release (0x300e240/0x300e270): the held
// lock sets bit 3 of the 64-bit flags at [*(U+InputLock) + InputLockFlags]; MenuActionDisableNavigation uses the same
// flag. Read-only.
constexpr uint64_t InputLock=0x158,InputLockFlags=0x20,InputLockHeld=0x8;
}
// The screen fade the UI node graph bindings FadeOutScreen / FadeInScreen call (movefade.h): both take (u8 color, u8 time, float) and
// get the fade object by ObjectGetter (UIHub::Slot, UIHub::FadeObject), then jump to the bodies OutBody / InBody, which read player 0's
// PlayerGame::View through the player-number lookup. State(object): 0 none, 1 fading out, 2 black, 3 fading in.
namespace ScreenFade {
constexpr uint64_t FadeOut=0x30549a0,FadeIn=0x3054950,ObjectGetter=0x3012450,State=0x2fffcc0,OutBody=0x2fff260,InBody=0x2fff0f0;
}
// The Steam login manager (vtable 0x3ede370, from Stranded Together): +0x38 the login state (2 asked Steam for a ticket, 3 ticket ready,
// 7 signed in, 8 failed), +0x764 the handle its own GetAuthSessionTicket got. Its ticket-answer callback object is +0x338 in it
// (callback vtable 0x3ede350, slot 1 = the handler 0x34714a0: rcx the callback object, rdx the answer {u32 handle, i32 result}).
namespace SteamLogin {
constexpr uint64_t Vtable=0x3ede370,CallbackVtable=0x3ede350,Handler=0x34714a0,Ask=0x3471590;
constexpr uint64_t TicketAt=0x34715be,SizeAt=0x34715ca,HandleAt=0x347161a;   // in Ask: where it takes the ticket's bytes, their count and the handle
constexpr uint64_t State=0x38,TicketHandle=0x764,CallbackAt=0x338,CallbackRun=0x8,AskSlot=0x50;
constexpr uint64_t Settings=0x4dfa138;   // the game's pointer to the network settings object's pointer (its +0x59: play offline)
constexpr uint8_t Asked=2,AnswerResult=1;
}
// DSMissionSystem (0x81718, RTTI, no reflected members): the order records; +0xa8 the allocator's counter.
namespace DSMissionSystem {
constexpr uint64_t Slot=0x7c0aff8;
constexpr uint64_t Records=0xa8;
// The terminal's delivery (delivery.h): the delivery object +0x68 every call of the chain takes first, and six event lists
// of {i32 count, i32 capacity, data} 0x10 apart from +0x814f0. The autosave step waits until every count is below 1
// (0x3356c80, and the save processor's 0x34204b0).
constexpr uint64_t Delivery=0x68,Lists=0x814f0,ListStride=0x10;
constexpr unsigned ListCount=6;
}
namespace FactDatabase { constexpr uint64_t Slot=0x5794720; }
// DSConstructionPointManager (0x573250, RTTI): structures, delivery points, pavers, posts. Object list +0x56a258
// (count) / +0x56a260; the player's own record counter +0x572d34 (saved).
namespace DSConstructionPointManager {
constexpr uint64_t Slot=0x7bf4960;
constexpr uint64_t ObjectCount=0x56a258,Objects=0x56a260,OwnCounter=0x572d34;
}

// ---- Cargo ---------------------------------------------------------------------------------------------------------
// DSBaggage2Manager (0x46e0e0, RTTI): RecordCount inline DSBaggage2 records at +Records, RecordStride bytes each (the
// game scans all 0x1e98, 0x2c55180); the carrier table +0x46d280 (count) / +0x46d288.
namespace DSBaggage2Manager {
constexpr uint64_t Slot=0x7bf4968,Vtable=0x3dd9338;
constexpr uint64_t Records=0x20,RecordStride=0x240,CarrierCount=0x46d280,Carriers=0x46d288;
constexpr unsigned RecordCount=0x1e98;
}
// DSBaggage2 (0x240, RTTI): one cargo record. Handle +0x18 (the 64-bit slot), holder +0x1c, the kind byte +0x20
// (EDSBaggage2Type; +0x21 is where the cargo is), item definition +0x28, position +0x38 (3 x f64), carrier type +0x80
// (EDSBaggage2CarrierType), carrier slot object +0x90, mission +0xb0, item hash +0xc8, unit +0xdc, amount +0x100,
// category +0x104.
namespace DSBaggage2 {
constexpr uint64_t Vtable=0x3dd8f60;
constexpr uint64_t Handle=0x18,Holder=0x1c,Kind=0x20,Where=0x21,Item=0x28,Position=0x38,CarrierType=0x80,CarrierSlot=0x90,
    Mission=0xb0,Hash=0xc8,Unit=0xdc,Amount=0x100,Category=0x104;
// Fields the cargo reader copies (no reflected members: named by what they hold).
constexpr uint64_t Life=0x30,Rotation=0x50,CarrierId=0x84,CarrierName=0x88,Point=0xa0,Origin=0xde,Source=0xf0,ActorName=0xf4,
    OriginActor=0xf8,OriginName=0xfc,Flags=0x204,Flags2=0x208;
}
// DSBaggage2CarrierComponent: the porter's is DSPlayerEntity::CarrierComponent; its carrier +0x50.
namespace DSBaggage2CarrierComponent {
constexpr uint64_t Vtable=0x3dd9750;
constexpr uint64_t Carrier=0x50;
}
// A carrier slot object (DSBaggage2::CarrierSlot): its carrier type +0 (EDSBaggage2CarrierType, 9 a MULE post), its slot type +1
// (19 private, 20 public ...), its carrier +0x28.
namespace DSBaggage2CarrierSlot { constexpr uint64_t CarrierType=0x0,SlotType=0x1,Carrier=0x28; }
// A carrier (the one a carrier slot or a carrier component names): its slot count +0x10 (i32) and its slot array +0x18 (pointers).
namespace DSBaggage2Carrier { constexpr uint64_t SlotCount=0x10,Slots=0x18; }
// DSGameBaggageListItem (0x70, RTTI), a record's item definition: NameCode +0x34, TypeOfCase +0x3b, TypeOfVolume +0x3e,
// Amount +0x48, MissionId +0x64.
namespace DSGameBaggageListItem { constexpr uint64_t NameCode=0x34,TypeOfCase=0x3b,TypeOfVolume=0x3e,Amount=0x48,DurabilityOfContents=0x54,DurabilityOfCase=0x58,MissionId=0x64; }
namespace DSHoveringCartEntity { constexpr uint64_t Vtable=0x3d5fed0; }
namespace MsgDSBaggage2SetWorldTransform { constexpr uint64_t Vtable=0x3dd96b8; }

// ---- Vehicles ------------------------------------------------------------------------------------------------------
// The vehicle manager (0x1a8, no RTTI): one VehicleGameActorUnit per EVehicleType at +Units+8*type.
namespace VehicleManager {
constexpr uint64_t Slot=0x7bfecc0;
constexpr uint64_t Units=0x28;
}
// The parking menu (DSParkingMenuInfo, 0x7a0, RTTI) at *(image+0x7bf5798). The game's own read-only accessors, both
// resolved in this session's static pass (2026-12-12; 0x2d6db60 and 0x2d6dbb0 disassembly):
//   GetStoringVehicleToParking 0x2d6db60: null unless [manager+0xc0] & 1; then actor [manager+0x470], body
//   *(actor+0x68)-0x20. GetVehicleOnParkingLift 0x2d6dbb0: actor [manager+0x460], body *(actor+0x68)-0x20.
// StoreVehicleToParking 0x2d6eea0 reads the state byte +0xc8 before its two branches. Nothing here writes.
namespace ParkingManager {
constexpr uint64_t Slot=0x7bf5798,Status=0xc0,State=0xc8,LiftActor=0x460,StoringActor=0x470;
constexpr uint32_t StatusStoring=0x1;
}
// A vehicle entity: its EVehicleType +0x4c4, variant +0x4c8, appearance +0x664, and the real vehicle's GameActor at
// +0x8a8 (0 on the pooled display vehicle, which bypasses the actor layer; subsystem-vehicles 2.4 and the game's ride
// path 0x279de00, which reads it before offering the ride prompt).
namespace VehicleEntity {
constexpr uint64_t Type=0x4c4,Variant=0x4c8,Appearance=0x664,Actor=0x8a8;
}
// A vehicle actor's persistent identity and save flags (subsystem-vehicles 2.3): the 16-byte GUID +0x188 (spawn/load
// copy it; zero on the garage truck and online bike, live H2) and the flags +0x198 (bits 11-12 source, bit 31 driven).
namespace VehicleGameActor { constexpr uint64_t Guid=0x188,Flags=0x198; }
namespace DSVehicleMotorbike { constexpr uint64_t Vtable=0x3e25db8,GetRTTI=0x2f6bb60,Descriptor=0x4ca65a0; }
namespace DSVehicleTruck { constexpr uint64_t Vtable=0x3e26790,GetRTTI=0x2f6bcb0,Descriptor=0x4ca6d60; }
namespace DSVehicleSpeedCar { constexpr uint64_t Vtable=0x3e274d8,GetRTTI=0x2f6bc10,Descriptor=0x4ca7660; }
namespace DSVehicleMotorbikeGameActorUnit { constexpr uint64_t Vtable=0x3e261c0; }
namespace DSVehicleTruckGameActorUnit { constexpr uint64_t Vtable=0x3e26b98; }
namespace DSVehicleMotorbikeGameActor { constexpr uint64_t Vtable=0x3e26070; }
namespace DSVehicleTruckGameActor { constexpr uint64_t Vtable=0x3e26a48; }
namespace DSVehicleSpeedCarGameActor { constexpr uint64_t Vtable=0x3e27790; }

// EVehicleType (RTTI enum): the game's numbering, at VehicleEntity::Type and in the vehicle manager's unit table.
// The wire numbering is ds::VehicleKind (core.h: Motorbike 1, Truck 2, Car 3); convert only through these.
enum class EVehicleType : uint32_t { None=0, SpeedCar=1, Truck=2, Motorbike=3 };
constexpr EVehicleType vehicleType(ds::VehicleKind k) {
    return k==ds::Motorbike?EVehicleType::Motorbike:k==ds::Truck?EVehicleType::Truck:k==ds::Car?EVehicleType::SpeedCar:EVehicleType::None;
}
constexpr ds::VehicleKind vehicleKind(EVehicleType t) {
    return t==EVehicleType::Motorbike?ds::Motorbike:t==EVehicleType::Truck?ds::Truck:t==EVehicleType::SpeedCar?ds::Car:ds::OnFoot;
}
constexpr uint32_t vehicleTypeValue(ds::VehicleKind k) {return uint32_t(vehicleType(k));}
static_assert(vehicleKind(vehicleType(ds::Motorbike))==ds::Motorbike&&vehicleKind(vehicleType(ds::Truck))==ds::Truck
              &&vehicleKind(vehicleType(ds::Car))==ds::Car&&vehicleType(ds::OnFoot)==EVehicleType::None,"vehicle kinds round-trip");

// A SkinnedModel (vtable 0x3d0adb8): two poses of PoseBytes from Poses, PoseIndex says which one is being made (0 or 1);
// a pose holds its skeleton at +0x20 and its joint transforms at +0x30. A skeleton: joint count +0x20, joints +0x28.
// (From Stranded Together; checked against this build: mod/game_offsets.md, "SkinnedModel animate hook".)
namespace SkinnedModel {
constexpr uint64_t Poses=0x170,PoseBytes=0x70,PoseIndex=0x250,PoseSkeleton=0x20,PoseJoints=0x30,PoseMatrices=0x40,MatrixBytes=0x40;
constexpr uint64_t skeletonOf(int64_t k){return Poses+PoseBytes*uint64_t(k)+PoseSkeleton;}
constexpr uint64_t jointsOf(int64_t k){return Poses+PoseBytes*uint64_t(k)+PoseJoints;}
static_assert(skeletonOf(0)==0x190&&jointsOf(0)==0x1a0&&jointsOf(1)==0x210,"pose fields");
}
namespace Skeleton { constexpr uint64_t JointCount=0x20,Joints=0x28,JointBytes=0x10; }   // Joint: Name +0

// ---- Online answers ---------------------------------------------------------------------------------------------------
// The handler of the game's JSON reader for gateway answers (no RTTI name; game_offsets.md, "Online answers: the JSON
// reader"). Depth: entries on the stack of
// objects being read. Skip: above 0 the events are ignored, and only `{` `[` (+1) and `}` `]` (-1) counted.
namespace AnswerReader {
constexpr uint64_t Vtable=0x3ba2f38,ObjectEndSlot=0x10,ValueSlot=0x28;
constexpr uint64_t Depth=0x28,Skip=0x38;
}

}
