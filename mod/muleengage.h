#pragma once
// A MULE that notices a Sam: what says it is calm, suspicious or fighting, the notice that makes an awake copy fight a
// porter, the sight rule the mod applies to copies without a camp, and the keep-alive that repeats the notice
// (research/mule-engage.md; docs/reference/features/jobs.md "Authority"). Build 13300582.
//
// Why: a MULE made by the open-world spawner has no camp and its visual sensor list is empty, so its own game's porter
// can stand 8 m in front of it and it does not notice him; a copy woken by a hand-over has the same blindness. The game
// feeds a fighting MULE's AI through its notice store (`N = *(AI+0x3ad8)`): a DSKnowledge_PlayerVisual (0x1) from
// perception and a DSKnowledge_InCombat (0x5d) from DSMuleNoPerceptionKnowledgeComponent (0x2ae7c30). This module builds
// those two notices and gives them to the store (0x2ea05a0, DSAINoticeAndKnowledge::AddNotice) when the mod's own sight
// rule says the porter is seen or heard, is hit by him, or the member is handed over while its old authority fought.
//
// Static reading of the build (tags as in the research note): the struct is the one the game's own wrapper 0x2e961a0
// builds [dis] (see buildNotice for the places it differs from the note's table), AddNotice dedupes by kind, +0x68 and
// +0x1c and replaces an entry only when the new +0x40 is LOWER than the stored one [dis] (so +0x40 is 0, not the note's
// 1.0e9), and the pinned prologues are those of the image (the note's lists differ in one byte each) [dis].
//
// Pure (no game, socket or clock; the caller passes ms) except `native`, which calls the game's functions on Windows
// and, off Windows or with other code than the pinned, throws. `bind` takes the calls as functions and is tested.
#include "gamelayout.h"
#include "discovery.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::muleengage {
using Vec3=std::array<double,3>;   // the game's axes: x, y flat, z up
// ---- What a member is doing ---------------------------------------------------------------------------------------
enum class State : uint8_t {Calm=0,Suspicious=1,Fighting=2};   // the byte of the wire (enemyhit Say::engaged)
const char* name(State);                                       // calm, suspicious, fighting
std::optional<State> fromByte(uint8_t);                        // nullopt beyond 2
// actor +0x110 (i32): EDSMulePhase 0 normal, 1 return, 2 pre-caution, 3 caution, 4 evasion, 5 alert; +0x114 its timer (f32);
// +0x374 the target's GameActorID (u32); +0xea0 the life state (3 dead, 4 down, 5 removed) [rec][dis].
constexpr uint64_t ActorPhase=0x110,ActorPhaseTimer=0x114,ActorTarget=0x374,ActorLifeState=0xea0;
constexpr int32_t PhasePreCaution=2,PhaseCaution=3,PhaseEvasion=4,PhaseAlert=5;
constexpr uint32_t NoActor=game::GameActor::NoActor;   // "no target" / "any target" in the game's notice calls
// What was read; an absent value was not readable (it counts for nothing). The animation records are read by name:
// Combat, CombatID, Posture_Alert (bool or float records: a value over 0.5).
struct Fields {std::optional<int32_t> phase,life;std::optional<float> combat,combatId,postureAlert;};
// Fighting: phase 5, Combat or CombatID nonzero. Suspicious: phase 2..4 or Posture_Alert. Calm otherwise, and for a MULE
// that is dead, down or removed.
State stateOf(const Fields&);
// ---- The notice ---------------------------------------------------------------------------------------------------
enum Kind : uint8_t {PlayerVisual=0x1,InCombat=0x5d};   // DSKnowledge_PlayerVisual, DSKnowledge_InCombat
constexpr size_t NoticeBytes=0x80;
using Notice=std::array<uint8_t,NoticeBytes>;
constexpr uint64_t NoticeVtable=0x3daa808;   // MsgDsSharedNotice vtable + 0x20, the pointer the game's builders store
// The 0x80-byte notice of the porter at `place` (the porter's GameActorID is 0 for PlayerVisual, NoActor for the
// position-only InCombat), offsets as the game's wrapper 0x2e961a0 builds it:
//   +0x00 base+NoticeVtable | +0x08 0 | +0x10 u64 -1 | +0x18 u32 kind | +0x1c u32 0xffffffff (the compare key) |
//   +0x20 double[3] place | +0x38 f32 0 and +0x3c f32 0 (no reference object: AddNotice takes the ratio 1.0 then) |
//   +0x40 f32 0 (the age: lower replaces a stored one) | +0x44 f32 -1.0 for PlayerVisual, 0 for InCombat | +0x48..+0x5f 0 |
//   +0x60 u32 0 | +0x64 f32 1.0 | +0x68 u32 target (0 / NoActor) | +0x6c 0 | +0x70 u64 0 | +0x78 u8 1 (active) | rest 0.
// It differs from the research note's table in +0x10 (the wrapper's -1, not 0), +0x1c (-1 for both kinds), +0x38/+0x3c (the
// ratio the store takes is 1.0 as with the wrapper, not FLT_MAX) and +0x40 (0, so a repeated notice replaces the stored
// one instead of being dropped as a duplicate).
Notice buildNotice(Kind,const Vec3& place,mod::ImageBase base);
// ---- The sight rule -----------------------------------------------------------------------------------------------
struct PorterState {bool crouching=false,moving=false,fast=false,down=false,inVehicle=false;};   // moving: walking or running; fast: running
constexpr double ConeDeg=60,FullM=15,NoneM=35,InstantM=4,HearM=6,HearCrouchM=2,HearStillM=1,HearVehicleM=12,CrouchScale=0.5,LoseM=60;
constexpr uint64_t FadeMs=4000,LoseAfterMs=20000,MaxStepMs=2000;
// Distances in front, in the cone (standing): at or under InstantM he is noticed at once, to FullM the suspicion rises
// FullM/d per second (1.0 at FullM: a second), then (NoneM-d)/(NoneM-FullM) per second to none at NoneM. Crouching scales
// every sight distance by CrouchScale. Outside the cone, behind terrain (lineOfSight false) there is only hearing: a Sam
// within HearM (walking or running), HearCrouchM (crouching and moving), HearStillM (standing still) or HearVehicleM (in a
// vehicle) raises it 1.0 per second. A down Sam is neither seen nor heard. Without a stimulus it fades over FadeMs.
struct Options {bool sees=true;      // false: never noticed by sight or sound (aware=calm, target=none); a hit and notice() still count
                bool alert=false;}; // aware=alert: noticed at the first step
enum class Event : uint8_t {None,Noticed,Lost};
struct Input {Vec3 member{},porter{};double heading=0;   // heading: the member's facing, radians, atan2(y,x)
              PorterState porterState{};std::optional<bool> lineOfSight;bool hit=false;};   // lineOfSight nullopt: unknown, taken as clear; hit: this porter hit it
struct Stimulus {double rate=0;bool instant=false,heard=false,seen=false;};   // per second
Stimulus stimulus(const Input&);
class Sight {
public:
    Sight():o_(){}   // not explicit: Engage{} lists it
    explicit Sight(Options o):o_(o){}
    // One step at `now`: Noticed once when the suspicion reaches 1.0 (or at a hit, or the alert option); Lost once when
    // noticed and neither seen nor heard beyond LoseM for LoseAfterMs.
    Event step(const Input&,uint64_t now);
    // Noticed from outside (a hand-over after a fight, a claim by threat): Event::Noticed when it was not already.
    Event notice(uint64_t now);
    void calm();   // forget everything (a calm reset)
    void options(Options o){o_=o;}
    double suspicion() const {return suspicion_;}
    bool noticed() const {return noticed_;}
private:
    Options o_;double suspicion_=0;bool noticed_=false,alerted_=false;uint64_t last_=0,unseenMs_=0;bool started_=false;
};
// Whether terrain stands between two eyes: `ground(x,y,hintZ)` is the height of the ground at a point (nullopt: not found);
// the segment from..to is sampled every StepM and blocked when a sample's ground is MarginM above the line. nullopt when no
// sample could be read. (The mod passes groundz's vertical casts; a hook, not a claim about buildings or vegetation.)
constexpr double EyeM=1.6,SampleStepM=4,MarginM=0.3;
std::optional<bool> terrainBlocks(const std::function<std::optional<double>(double x,double y,double hintZ)>& ground,const Vec3& from,const Vec3& to);
// ---- The keep-alive -----------------------------------------------------------------------------------------------
// While noticed and the member not fighting its notice is injected again every ReinjectMs with the porter's current place; while
// it fights, every FightingMs (a fighting MULE must not forget him); nothing once not noticed. kick(): at a hand-over, due at
// once and again KickGapMs later.
constexpr uint64_t ReinjectMs=1000,FightingMs=3000,KickGapMs=200;
class Keeper {
public:
    bool due(bool noticed,State native,uint64_t now);
    void kick(uint64_t now);
    void reset();
private:
    bool have_=false;uint64_t last_=0,kickAt_=0;
};
// What a copy does when it wakes at a hand-over: noticed when its old authority said suspicious or fighting, or the claim was
// made by a threat (a hit by this game's Sam); calm (a reset of what survived the sleep) otherwise.
enum class AtWake : uint8_t {Calm,Noticed};
AtWake atWake(std::optional<State> said,bool threatClaim);
// ---- Lab verbs (puppet.cargo) ---------------------------------------------------------------------------------------
// `muleengage notice tag K member M STAMP`: the notice to that member now (its own game's porter); `muleengage calm tag K
// member M STAMP`: its calm reset; `muleengage off|on STAMP`: the sight rule off or on (hits, hand-overs and the notice verb
// stay). tag 0..0xffffff, member 0..255.
struct Ask {enum Verb : uint8_t {Notice,Calm,Off,On} verb=Notice;uint32_t tag=0;unsigned member=0;};
std::optional<Ask> parse(const std::string& line,const std::string& stamp);
// ---- The game's calls ---------------------------------------------------------------------------------------------
// 0x2ea05a0 AddNotice(N, notice) and 0x2e981c0 (N, kind, pos 0, radius 0, NoActor, key 0), N = *(AI+0x3ad8), a
// DSAINoticeAndKnowledge (vtable image+0x3e13028 whose slot +0x88 is 0x2e8f050).
constexpr uint64_t AddNotice=0x2ea05a0,RemoveNotice=0x2e981c0,AiNotices=0x3ad8,NoticeStoreVtable=0x3e13028,StoreCreateSlot=0x88,StoreCreate=0x2e8f050;
constexpr uint8_t AddPin[13]={0x48,0x89,0x5c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x60};
constexpr uint8_t RemovePin[17]={0x4c,0x89,0x4c,0x24,0x20,0x55,0x57,0x41,0x54,0x41,0x55,0x41,0x57,0x48,0x83,0xec,0x20};
// The kinds a calm reset removes: PlayerVisual, PlayerLastKnown 0x55, 0x57, InCombat, 0x5e. (Cargo and behaviour-tree notices stay.)
constexpr uint8_t CalmKinds[5]={0x1,0x55,0x57,0x5d,0x5e};
struct Calls {std::function<void(uint64_t store,const uint8_t* notice)> add;std::function<void(uint64_t store,uint64_t kind)> remove;
              std::function<bool(uint64_t at,size_t n)> writable;std::function<void(uint64_t at,const void* from,size_t n)> poke;};
struct Api {
    // The notice (PlayerVisual then InCombat) of the porter at `place` into the AI's store; the reason when refused ("" = done).
    std::function<std::string(uint64_t ai,const Vec3& place)> inject;
    // The calm reset (research note section 4): the combat kinds removed from the store, the actor's phase 0, its timer 0 and
    // its target NoActor. The reason when refused.
    std::function<std::string(uint64_t ai,uint64_t actor)> calm;
    std::function<std::string(uint64_t ai,uint8_t kind)> drop;   // every notice of one kind out of the store
};
// The Xbox app's build (docs/design/xbox.md) has no removal function: every caller has it inlined, as the same walk over the
// store's per-kind lists (store+0x568): the kind's list from 0x2e98ec0(lists, kind) ({i32 count, notices of 0x80 bytes}),
// each active notice (+0x78 bit 0) handed to the store's vt+0x70 and then dropped by its id (+0x10) with 0x2e98310(lists,
// id). removeKind does that walk; it is what the removal does for our arguments (no place, any actor, no key).
constexpr uint64_t KindList=0x2e98ec0,DropNotice=0x2e98310,NoticeLists=0x568,ForgetSlot=0x70,NoticeId=0x10,NoticeFlags=0x78;
constexpr int32_t MaxKindNotices=0x10000;
struct Walk {std::function<uint64_t(uint64_t lists,uint32_t kind)> list;std::function<void(uint64_t store,uint64_t notice)> forget;
             std::function<void(uint64_t lists,uint64_t id)> drop;};
size_t removeKind(const discovery::Sampler&,uint64_t store,uint8_t kind,const Walk&);
// What an AI knows now, read only: every active notice of the store's lists (their number at +0x28 of the lists, the lists
// {i32 count, notices} at +0x30), its kind (EDSKnowledgeType, +0x18), whom it is about (GameActorID, +0x68) and where (+0x20).
constexpr uint64_t ListCount=0x28,ListItems=0x30,ListBytes=0x10,NoticeKind=0x18,NoticePlace=0x20,NoticeActor=0x68;
constexpr int32_t MaxLists=256;
struct Known {uint8_t kind=0;uint32_t actor=0;Vec3 at{};};
std::vector<Known> known(const discovery::Sampler&,uint64_t store,size_t max=64);
// Checks the two prologues against the image and returns the api; throws when they differ. Each call checks that the AI's
// store has the DSAINoticeAndKnowledge vtable with the pinned create function before it calls anything.
std::string check(const discovery::Sampler&);   // "" when the calls are the pinned (or this build's own) code, else why
Api bind(const discovery::Sampler&,const Calls&);
Api native(const discovery::Sampler&);   // bind with the game's functions; throws off Windows
}
