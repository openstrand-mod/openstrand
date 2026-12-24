#pragma once
#include "image.h"
// Shots in group play, the game side (docs/reference/features/shot-sync.md; the rules are shotrules.h). From Stranded Together's
// shot_sync.cpp (same build): a capture-only detour on the bullet queue's Enqueue sees our own Sam's rounds; other players' rounds
// come back through the server and are replayed with the game's own CreateBullet, owned by the bullet system's dummy entity, from the
// shooter's drawn body. Four more detours keep a replay harmless: BulletDamageA and B drop its hit before anything of this world sees
// it (except on our own Sam, whose damage message goes on to the Sam filter: hostile mode may keep it, capped), and the BT reaction
// is skipped for it. A replay is identified exactly (shotrules.h: the owner is the dummy AND its attack reference is in the bounded
// replay set); a game that cannot tell replays nothing.
//
// No exception handling exists here (MinGW): every game read goes through the fault-safe copy, every value the game reads under the
// bullet system's lock (the category, the weapon and magazine ids) is checked against the registry first, and a replay is built only
// from what passed.
//
// Everything that reads the game does so through a Reader, so the pure side (registry reads, record to shot, the replay's arguments,
// the bullet judge, the Sam filter's decision) runs in the tests on a byte map. Windows only: install, hooks, capture, replay.
#include "buildsel.h"
#include "codepins.h"
#include "detour.h"
#include "hostiledmg.h"
#include "samdamage.h"
#include "shotaim.h"
#include "shotrules.h"
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace mod::shotsync {
using Reader=samdamage::Reader;
// ---- The game (RVAs of build 13300582; the atlas and the pins above each are in game_offsets.md) ----------------------------------
constexpr uint64_t RvaEnqueue=0x2916860,RvaCreate=0x294AD40,RvaBulletA=0x2912120,RvaBulletB=0x2912380,RvaHitProc=0x291CBC0,RvaBtReact=0x2992D80,
    RvaBtReturn=0x291D653,RvaRegGlobal=0x7BEB0F8,RvaSysGlobal=0x7BEB108,RvaPlayerVtable=game::DSPlayerEntity::Vtable;
constexpr uint64_t RegDummy=0x5D718,RegWeaponCount=0x10,RegWeaponList=0x18,RegMagCount=0x20,RegMagList=0x28,RegCatCount=0x30,RegCatList=0x38,RegAttackCount=0x60,RegAttackList=0x68,EntryKey=0x20,
    CatAttack=0x38,CatAttackAlt=0x3A,WeaponChild=0x80,ChildCount=0x90,ChildList=0x98;
// Owner chain (Sam at +0x300, its instance at +0x338), the inventory slot (size, id, param), magazines, the record's fields.
constexpr uint64_t RotationAt=0x18;   // the shot's rotation after its 24-byte root in a wire block
constexpr uint64_t OwnerSam=0x300,OwnerInstance=0x338,InvSlotSize=0x70,InstId=0x12,InstParam=0x18,InstMagIndex=0x2F8,InstMagSize=0x40,InstMagParam=0x38;
constexpr uint64_t RecOrigin=0x60,RecVelocity=0x70,RecAttack=0x5C,Rec84=0x84,Rec94=0x94,RefSecond=0x18,RefDelta=shotrules::RefDelta;
constexpr uint64_t RecSize=0xF0,SlotSerial=0xEC,SlotRefs=0x48,SlotRecord=0x10,RecOwner=0x20,RecRef=0x38,BulletRef=0x38,BulletOwner=0x20,BulletHitFlag=0x16C,BulletState=0x164,
    EntityReceiver=0x38,EntityRoot=0xC8,InvSlot=0x1C78,InvInstances=0xD0,PlayerInventory=0x54C8,InvOwner=0x48;
constexpr unsigned Slots=16;
extern const detour::Spec EnqueueSite,BulletASite,BulletBSite,HitProcSite,BtSite;
// The bullet system an Enqueue works on: its rcx on the pinned build; on the Xbox app's build the Enqueue takes none and reads
// [base+RvaSysGlobal] itself (0: unreadable).
uint64_t enqueueSystem(const Reader&,mod::ImageBase base,uint64_t rcx);
extern const codepins::Table Pins;   // everything else the replay and the judges read, by its bytes
// ---- Reading the game (pure over a Reader) --------------------------------------------------------------------------------------------
uint64_t registryOf(const Reader&,mod::ImageBase base);                       // [base+RegGlobal]: the weapon, magazine and category registry (0: unreadable)
uint64_t dummyOf(const Reader&,uint64_t registry);                      // the bullet system's dummy owner entity, 0 when unknown
bool category(const Reader&,uint64_t registry,uint8_t cat,uint16_t& at38,uint16_t& at3A);   // the registry lists it, with both attack words readable
// The registry has what this attack does (its DSAttackParameter). The game looks it up for every bullet (0x2925630), takes whatever lies before the list when it is not there, and a bullet
// without one ends the game when it hits anybody (live 2026-12-25): a round from another player's game is never replayed without this check.
bool attackListed(const Reader&,uint64_t registry,uint16_t attack);
shotrules::IdCheck weaponCheck(const Reader&,uint64_t registry,uint8_t id);
shotrules::IdCheck magazineCheck(const Reader&,uint64_t registry,uint8_t id);
// 0: not ours; 1: the record's owner is our Sam; 2: an object whose +0x300 is our Sam (a weapon instance); 3: a weapon entity whose instance's (+0x338) +0x300 is.
int ownedBySam(const Reader&,uint64_t owner,uint64_t sam);
void currentWeapon(const Reader&,mod::ImageBase base,uint64_t sam,uint8_t& weapon,uint8_t& magazine);   // the inventory's: the registry keys CreateBullet takes (0: none)
// A captured record (0xF0 bytes) as a shot: origin +0x60, velocity +0x70, the attack its own or its category's, the fields a replay
// puts back. false when the record is no shot a replay may make (no speed, not finite, an attack that may not be replayed). id, weapon,
// magazine, flags, age and anchor are the caller's.
bool makeShot(const Reader&,uint64_t registry,const uint8_t (&rec)[0xF0],shotrules::Shot& out);
// The anchor: the origin from the shooter's own root, in his yaw frame (the replay's body is another character: its place is the
// shooter's, the muzzle is not). Sets Anchored when the origin is within 3 m of the root.
void anchorShot(shotrules::Shot&,const double (&root)[3],float yaw);
// What CreateBullet gets, and what the Enqueue detour puts back on its record (CreateBullet builds the record on its own stack and
// cannot set these).
struct Prepared {
    bool ok=false;shotrules::Admit why=shotrules::Admit::yes;
    double origin[3]={},target[3]={};uint32_t actor=0xFFFFFFFFu;float speed=0;uint32_t a5=0;uint16_t attack=0;uint8_t a7=0;shotrules::D0Args d0;uint8_t weapon=0,magazine=0;
    uint8_t r05=0,r58=0,r5A=0,rD0=0,rD1=0;float r94=0;double ttlMs=shotrules::TtlMinMs;
    bool weaponDropped=false,magazineDropped=false;
};
struct PrepareIn {uint64_t registry=0,dummy=0;bool muzzle=true,sound=true;bool haveBody=true;double bodyToUsM=0,originToBodyM=0;bool setRoom=true,duplicate=false;double ageMs=0;bool on=true;};
// Every refusal of shotrules::admit, with the registry's checks (the category listed, the ids listed); the weapon and magazine fall back to
// 0 (the bullet still flies). An attack the registry does not list, or one above 0x18C, is never replayed.
Prepared prepare(const Reader&,const shotrules::Shot&,const double (&origin)[3],const PrepareIn&);
// ---- The judges (worker threads; pure over a Reader) ----------------------------------------------------------------------------------
struct BulletFacts {bool replay=false,ownerDummy=false,ourSam=false;uint64_t ref=0,owner=0;uint8_t kind=0;uint64_t who=0;};
// A bullet handed to BulletDamageA/B: its owner, then (only for the dummy's) its reference against the set.
BulletFacts judgeBullet(const Reader&,uint64_t bullet,uint64_t receiver,uint64_t dummy,uint64_t sam,const shotrules::ReplaySet&,double now);
// The hit processor works on a bullet with a pending hit (+0x16C set, state +0x164 == 2): is it a replay's?
bool hitProcReplay(const Reader&,uint64_t bullet,uint64_t dummy,const shotrules::ReplaySet&,double now);
// The Sam MsgDamage filter's decision: a message that is not a replay's (its reference or context in the set AND its attacker the dummy)
// is the game's own and kept untouched.
struct SamIn {uint64_t dummy=0;double now=0;bool hostileOn=false;hostiledmg::Facts facts;bool haveSam=false;double samRoot[3]={};};
samdamage::Result samDecision(const samdamage::View&,const shotrules::ReplaySet&,const SamIn&,hostiledmg::Budget&,uint8_t* reason=nullptr,double* missM=nullptr,float* blood=nullptr);   // blood: what hostile_round_blood takes on top (hostiledmg::Out::blood)   // reason: hostiledmg::Reason of a replay on our Sam; missM: its hit point's distance from his centre
// ---- The aim at other players' bodies (shotaim.h) -------------------------------------------------------------------------------------
// The camera and the bodies the game thread publishes every tick (empty bodies, or t < 0: nothing to aim at); the Enqueue detour uses them
// while they are at most shotaim::FreshMs old.
struct AimView {double t=-1;double maxDegrees=shotaim::MaxDegrees;shotaim::Camera cam;std::vector<shotaim::Body> bodies;};
struct AimResult {bool used=false,stale=false,wrote=false;shotaim::Out out;double degrees=0;float velocity[3]={};};
// One of our records' floats at +0x60 (origin x, y, z, one more, velocity x, y, z, one more): re-aimed when the view is fresh at `nowMs` and
// the rule says so (`wrote`, with the new `velocity` of the same speed). Nothing is changed when the view is empty or stale, the speed is
// not a speed, or the rule leaves the round alone.
AimResult reaim(const float (&ov)[8],const AimView&,double nowMs);
// ---- Windows ----------------------------------------------------------------------------------------------------------------------------
struct Captured {uint8_t rec[0xF0]={};uint64_t owner=0;double ms=0;uint64_t target=0;};   // target: the player whose body it was turned onto
struct Stats {uint64_t captured=0,captureFull=0,others=0,replayed=0,replayRefused=0,noEnqueue=0,droppedHits=0,samHits=0,samDropped=0,samKept=0,btDropped=0,faults=0;
    uint64_t aim[5]={},aimStale=0;uint64_t samWhy[hostiledmg::ReasonCount]={};double samMissM=-1;float samAmount=0;bool samKnown=false;};   // samWhy: replays on our Sam by hostiledmg::Reason; samMissM: the last hit point's distance from his centre (-1 none)   // aim: by shotaim::Verdict (fixed, none, nearer, notRay, tooBig)
bool install(discovery::Sampler&,std::string& why);   // pins, five detours, the Sam filter: all or none; idempotent
bool installed();
bool uninstall(std::string& why);
void setCapture(bool on);                             // our own rounds are copied into the ring while on
void setHostile(bool on,const hostiledmg::Facts&);    // hostile mode's facts, every tick
void setAim(const AimView&);                          // the camera and the bodies our rounds may be aimed at, every tick (t < 0 withdraws them)
// The blood the filter has promised since the last call (hostile_round_blood, under the budget); the game thread takes it and lowers the victim's own blood.
float takePendingBlood();
struct AimLine {shotaim::Verdict verdict=shotaim::Verdict::none;uint64_t target=0;double along=0,meet=0,gap=0,degrees=0,measured=-1,limit=0,miss=-1,missAlong=-1;uint64_t missId=0,hits=0;};
std::vector<AimLine> takeAimLines();                  // the first re-aims and refusals of the rule (bounded), for the log
void tick(mod::ImageBase base,uint64_t samEntity);   // the registry's dummy (a change clears the replay set), our Sam
std::vector<Captured> takeCaptured();
// The replay set's room and the dummy, for prepare().
uint64_t registry();uint64_t dummy();bool setHasRoom();
// Replays one prepared shot (game thread). `who`: the shooter's player id, kept with the set entry. false and why on a refusal.
bool replay(const Prepared&,uint64_t who,std::string& why);
Stats stats();
Reader liveReader();
double clock();   // the clock of Captured::ms (steady, ms)
}
