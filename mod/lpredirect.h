#pragma once
// Per-AI local-player redirect (research/multi-sam-authority.md "Redirecting the local-player lookup per AI").
// Build 13300582. In development, 2026-11-27: lab command only.
//
// Enemy AI asks the player manager for "the local player" (0x23c60b0(PM, 0), and the typed 0x23c5060(PM, local
// selector)) and chases what it gets. An awake puppet must chase the body of the Sam it engages instead. So:
//   - while a registered AI, MULE actor or MULE component runs one of its updates (the entry points in Slots, each a
//     pointer slot: a vtable entry or an RTTI callback table entry), a per-thread context names a stand-in Player;
//   - both lookups return that stand-in while the context is set (index 0 / the local selector only), the real
//     player otherwise. Everything outside the wrapped updates (UI, camera, the DS AI manager tick, every other AI)
//     keeps the real player.
// The context lives in a Windows TLS slot (TlsAlloc, read in the lookup stubs from the TEB: gs:[0x1480 + 8 * index], or
// past 64 through the expansion block gs:[0x1780]; the game holds over 100 slots, live 2026-11-27); each
// wrapped call pushes {return address, previous context} on a per-thread frame stack and returns through a post stub
// that pops it, so the wrapped functions' arguments (xmm1 frame times, stack arguments) are untouched.
//
// A stand-in Player is a permanent copy of the real PlayerGame (0x6a0 bytes, never freed: the PlayerInfo daemon and
// the MULE CP locator keep the pointer) with +0x70 = the body entity, +0x520 = the body's place, status +0x10c =
// no vehicle. refresh() rewrites those in place.
#include "gamelayout.h"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace mod::lpredirect {
constexpr uint64_t Lookup=game::PlayerManager::NumberLookup,LookupSize=0x2c;
constexpr std::array<uint8_t,LookupSize> LookupBytes{{0x48,0x8b,0x41,0x40,0x48,0x63,0x49,0x38,0x4c,0x8d,0x04,0xc8,0x49,0x3b,0xc0,0x74,0x14,
    0x48,0x8b,0x08,0x39,0x91,0x88,0x00,0x00,0x00,0x74,0x0c,0x48,0x83,0xc0,0x08,0x49,0x3b,0xc0,0x75,0xec,0x33,0xc0,0xc3,0x48,0x8b,0xc1,0xc3}};
constexpr uint64_t Typed=0x23c5060,TypedResume=0x23c506d,LocalSelector=game::PlayerManager::Selection;
constexpr std::array<uint8_t,13> TypedBytes{{0x40,0x57,0x48,0x83,0xec,0x20,0x83,0x7a,0x04,0x01,0x48,0x8b,0xfa}};   // push rdi; sub rsp,0x20; cmp [rdx+4],1; mov rdi,rdx
constexpr uint64_t PlayerManagerSlot=game::PlayerManager::Slot,ManagerCount=game::PlayerManager::Count,
    ManagerList=game::PlayerManager::Players,PlayerIndex=game::Player::Number;
constexpr uint64_t PlayerGameSize=0x6a0,PlayerEntity=game::Player::Entity,PlayerPosition=0x520,PlayerStatus=game::PlayerGame::Info,
    StatusVehicle=0x10c;
constexpr uint32_t NoActor=game::GameActor::NoActor;
constexpr uint64_t EntityPosition=game::Entity::Position,ComponentOwner=game::EntityComponent::Owner,WeaponBaseOffset=0x50;
// How an entry's `this` names the thing registered: itself (an AI or an actor), a component's owner entity
// (*(this + 0x48)), or a weapon component's secondary base (this - 0x50 is the component).
enum class Owner : uint8_t {Self,Component,WeaponBase,Field};   // Field: *(this + Slot::off)
struct Slot {const char* name;uint64_t slot,fn;Owner owner;uint64_t off=0;};
constexpr std::array<Slot,9> Slots{{
    {"ai",0x3e118e0,0x2e6ae80,Owner::Self},             // DSAIIndividual vt 0x3e11880 + 0x60 (live: called once in 45 s)
    {"ai+18",0x3e118f8,0x22edb80,Owner::Self},          // + 0x18: the sensors (visual filter stack, live 2026-11-27)
    // + 0x198: the HTN planner (PlayerInfo, GroupMuleCombat daemons). Live lp12: called on three other objects per MULE,
    // each holding the MULE's AI at +0x180 (never on the AI itself).
    {"ai+198",0x3e11a18,0x2e828c0,Owner::Field,0x180},
    {"mule+e0",0x3db7158,0x2ae1c70,Owner::Self},        // DSMuleGameActor vt + 0xe0
    {"mule+e8",0x3db7160,0x2add790,Owner::Self},        // DSMuleGameActor vt + 0xe8
    {"mulecp+e8",0x3dbe878,0x2b60cc0,Owner::Self},      // DSMuleCPGameActor vt + 0xe8
    {"hunter",0x4c0b768,0x2ae6fd0,Owner::Component},    // DSHunterComponent callback (-> 0x2ac6140)
    {"weapon",0x3dba8c8,0x2b2ae60,Owner::WeaponBase},   // DSMuleWeaponComponent vt + 0x340 (this - 0x50 = the component)
    {"weaponcb",0x4c126d8,0x2b2d710,Owner::Component},  // DSMuleWeaponComponent callback (-> 0x2b0a460)
}};
constexpr size_t MaxKeys=256,MaxStandins=16,MaxDepth=32;
// Lab bisection (`lpredirect force NAME on|off`): a whole function run in the stand-in context for every caller (an
// inline wrap: its first `len` bytes, checked against `bytes`, moved to a trampoline). The DS AI manager's two entries
// from the frame (0x263ea0f, 0x263ea45) and the subsystems of its tick that read the local player (live lp17 watches).
// reloc: the last instruction of the prologue is position-dependent and is rewritten in the trampoline: RipLoad
// (`mov rax,[rip+d32]`, 7 bytes) becomes `mov rax,[abs64]`; RelCall (`call rel32`, 5 bytes) becomes
// `mov rax,abs64; call rax`. target: the RVA it reads or calls.
enum class Reloc : uint8_t {None,RipLoad,RelCall};
struct Forced {const char* name;uint64_t rva;size_t len;std::array<uint8_t,24> bytes;Reloc reloc=Reloc::None;uint64_t target=0;};
constexpr std::array<Forced,10> ForcedFns{{
    {"mgr",0x2e10800,13,{{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0xf9}}},
    {"mgr2",0x2e108b0,15,{{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x40}}},
    {"aimgr19fb0",0x2e19fb0,16,{{0x40,0x53,0x48,0x83,0xec,0x20,0xc7,0x81,0x0d,0x06,0x00,0x00,0x00,0x00,0x00,0x00}}},
    {"mulemgr",0x2b21640,16,{{0x4c,0x8b,0xdc,0x55,0x57,0x49,0x8d,0x6b,0xa1,0x48,0x81,0xec,0xd8,0x00,0x00,0x00}}},
    {"aimgr834b0",0x2e834b0,16,{{0x40,0x55,0x41,0x54,0x41,0x55,0x41,0x57,0x48,0x8d,0xac,0x24,0xe8,0xfe,0xff,0xff}}},
    {"aimgr17cf0",0x2e17cf0,15,{{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0xd9}}},
    {"cbb750",0x2cbb750,16,{{0x4c,0x8b,0xdc,0x53,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0x59,0x18}}},
    {"93fcc0",0x293fcc0,14,{{0x40,0x55,0x48,0x83,0xec,0x30,0xc5,0xf8,0x57,0xc0,0xc5,0xf8,0x2e,0xc8}}},
    {"aimgr82cc0",0x2e82cc0,18,{{0x4c,0x8b,0xdc,0x53,0x48,0x81,0xec,0x40,0x01,0x00,0x00,0x48,0x8b,0x05,0x5e,0xe3,0x0d,0x02}},Reloc::RipLoad,0x4f61030},
    {"aimgr168b0",0x2e168b0,16,{{0x40,0x53,0x41,0x56,0x48,0x83,0xec,0x28,0x4c,0x8b,0xf1,0xe8,0x20,0x52,0x00,0x00}},Reloc::RelCall,0x2e1bae0},
}};
// The trampoline for forced function f at fn (image base `base`): its prologue (relocated), then jmp [rip] to fn+len.
std::vector<uint8_t> trampoline(const Forced& f,uint64_t fn,uint64_t base);
constexpr size_t Entries=Slots.size()+ForcedFns.size();   // enter's index space: the slots, then the forced functions
std::atomic<uint64_t>& forcedStandin();
void force(size_t i,uint64_t fn,uint64_t base);   // wrap function i (at fn; base: the image, for a relocated prologue); throws when not installed or its bytes differ
void unforce(size_t i);
bool forced(size_t i);
// The GameActor resolver 0x22fa980(manager, id) (785 callers: the visual filter's stimuli, knowledge, targets). In a
// puppet context the porter's id may resolve to a stand-in actor (a copy of the porter's GameActor with the body's
// entity at +0x68 and the body's place at +0x28). The hook learns the porter's id from the first resolve whose actor's
// +0x68 is the porter's weak entity pointer. Prologue (14 bytes, no rip-relative) copied to a trampoline.
constexpr uint64_t Resolve=game::GameActorManager::ActorById,ResolveResume=0x22fa98e,ActorManagerSlot=game::GameActorManager::Slot,
    ActorEntityWeak=game::GameActor::EntityWeak,ActorPlace=game::GameActor::Place,NoId=0xffffffff;
constexpr std::array<uint8_t,14> ResolveBytes{{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56}};
constexpr size_t IdSlots=64;
// "Who is the porter" by id (static research 2026-11-28): GameActorManager vt+0x40 0x2f0fe20(mgr, u32* out) writes
// the porter's GameActorID (0, from the global 0x7bfcfc8) to *out; 34 MULE sites and 7 DS AI sites (two in the visual
// filter) store or compare it. `lpredirect id on`: in a puppet context the getter answers FakeId (player kind, index
// 1: no such actor natively) and the resolver turns FakeId into the body's stand-in actor in any context.
constexpr uint64_t IdGetterSlot=0x3e1b448,IdGetterFn=0x2f0fe20,PorterIdGlobal=game::PorterActor::IdSlot;constexpr uint32_t FakeId=1;
struct Actors {
    std::atomic<uint64_t> porterWeak{0},porterActor{0},standin{0};std::atomic<uint32_t> porterId{NoId};std::atomic<bool> replace{false},fakeId{false};
    std::atomic<uint64_t> inContext{0},porterHits{0},replaced{0},idAsked{0},idFaked{0},fakeResolved{0},filtered{0},blinded{0};std::atomic<bool> blind{false};
    std::array<std::atomic<uint32_t>,IdSlots> ids{};std::array<std::atomic<uint64_t>,IdSlots> counts{};   // ids resolved in a context
};
Actors& actors();
void countId(uint32_t id);
// The resolver hook's decision and learning, pure (the Windows hook calls these around the original).
uint64_t resolveBefore(uint32_t id,bool inContext);           // the stand-in to return, or 0: run the original
void resolveAfter(uint32_t id,uint64_t actor,uint64_t weak);  // weak: *(actor + 0x68) when actor != 0
uint32_t porterIdFor(uint32_t real,bool inContext);           // the id getter's answer
// The visual filter 0x2e5fa40(sensor, stimulus, kinds, out, entityOut) (DSAIVisualSensor vt+0x20's): `lpredirect blind on`
// rejects, in a puppet context, every stimulus whose GameActorID (stimulus +0x88, low 21 bits) is the porter's.
constexpr uint64_t Filter=0x2e5fa40,FilterResume=0x2e5fa4e,StimulusId=0x88;
constexpr std::array<uint8_t,14> FilterBytes{{0x40,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x8b,0xec}};
bool blindReject(uint32_t stimulusId,bool inContext);         // true: the filter answers "not seen"

// What a wrapped entry is mapped to: key -> stand-in. Written by one thread (the mod's), read by every game thread.
class Table {
public:
    bool add(uint64_t key,uint64_t standin);   // false: full
    void remove(uint64_t key);
    void clear();
    uint64_t find(uint64_t key) const;         // 0: not registered
    size_t size() const;
private:
    std::array<std::atomic<uint64_t>,MaxKeys> keys_{},values_{};
    std::atomic<size_t> used_{0};
};
// The key an entry's `this` names (read: an 8-byte read that may fail).
template<class Read> uint64_t keyOf(Owner o,uint64_t self,const Read& read,uint64_t off=0){
    uint64_t v=0;
    switch(o){
    case Owner::Self:return self;
    case Owner::Component:return read(self+ComponentOwner,v)?v:0;
    case Owner::WeaponBase:return self>WeaponBaseOffset&&read(self-WeaponBaseOffset+ComponentOwner,v)?v:0;
    case Owner::Field:return read(self+off,v)?v:0;}
    return 0;
}
// A per-thread stack of wrapped calls. push: the call is wrapped (its return address and the context before it kept);
// pop: the frame back, the context restored. Pure: the context is passed in and out.
struct Frames {
    struct Frame {uint64_t ret=0,prev=0;};
    std::array<Frame,MaxDepth> f{};size_t depth=0;uint64_t overflows=0;
    bool push(uint64_t ret,uint64_t prev){if(depth>=MaxDepth){++overflows;return false;}f[depth++]={ret,prev};return true;}
    Frame pop(){return depth?f[--depth]:Frame{};}
};
// enter's decision: wrap the call when this entry maps to a stand-in, or when a context is set (a nested non-puppet
// update must see the real player); pass it through untouched otherwise.
inline bool wrap(uint64_t standin,uint64_t current){return standin||current;}
// The selector of the typed lookup is the local one ({0, 1, 2, null}).
bool localSelector(const uint32_t* sel);

// Stand-in Players: a copy of the real PlayerGame per body, rewritten in place.
struct Standin {uint64_t body=0;uint8_t* block=nullptr;};
// Fill a fresh block from the real player's bytes, then the body's fields.
void fill(uint8_t* block,const uint8_t* real,uint64_t body,const double* bodyAt);
void refresh(uint8_t* block,uint64_t body,const double* bodyAt);

// Counters (lab: `lpredirect`).
struct Stats {
    std::array<std::atomic<uint64_t>,Entries> calls{},wrapped{},matched{},lastTid{};
    std::atomic<uint64_t> lookups{0},typed{0},overflows{0};
};
Stats& stats();
// Lab sampling: the distinct `this` values each slot was called with (up to SeenMax per slot, first come), to find how
// an entry's object relates to a registered AI when a slot never matches.
constexpr size_t SeenMax=512;
struct Seen {std::array<std::array<std::atomic<uint64_t>,SeenMax>,Slots.size()> v{};std::atomic<bool> on{false};};
Seen& seen();
void see(size_t slot,uint64_t self);   // lock-free insert (hash, linear probing); ignored when full or off
Table& table();
uint32_t tlsIndex();   // 0xffffffff before install

// Thunk bytes (exposed for the Windows test).
std::vector<uint8_t> lookupStub(uint32_t tlsIndex,uint64_t counter);
std::vector<uint8_t> typedStub(uint32_t tlsIndex,uint64_t counter,uint64_t resume);
std::vector<uint8_t> entryThunk(uint64_t enterFn,uint32_t index,uint64_t post,uint64_t original);
std::vector<uint8_t> postThunk(uint64_t leaveFn);

// Install on explicit addresses (the game: image + RVAs; the test: its own fakes).
struct Targets {uint64_t lookup=0,typed=0,typedResume=0,resolve=0,resolveResume=0,idSlot=0,porterId=0,idSlotExpected=0,filter=0,filterResume=0;std::array<uint64_t,Slots.size()> slots{};};   // resolve 0: not hooked
Targets gameTargets(uint64_t base);
std::string verify(const Targets&,const std::array<uint64_t,Slots.size()>& expectedFns);   // empty: the bytes are the expected ones
void install(const Targets&);   // throws on failure
void uninstall();               // the game's bytes back; the code page stays (a thread may still return through it)
bool installed();
uint64_t gameThreadContext();   // this thread's context (test)

// Lab: `lpredirect GROUP|last BODY STAMP` (members of a registry group chase body BODY of the last targetinfo),
// `lpredirect watch GROUP|last BODY STAMP` (the same distances logged, nothing redirected: the control),
// `lpredirect sample STAMP` (start sampling every slot's `this`), `lpredirect seen STAMP` (relate them to the keys),
// `lpredirect actor on|off STAMP` (the porter's GameActor id resolves to the body's stand-in actor in a context),
// `lpredirect scan STAMP` (where the watched members hold the porter), `lpredirect swap on|off STAMP` (their AI+0x30
// entity list: the porter's entry written as the body's each tick), `lpredirect id on|off STAMP` (the porter-id getter), `lpredirect blind on|off STAMP` (the visual filter), `lpredirect force NAME|all on|off STAMP` (ForcedFns), `lpredirect free on|off STAMP` (the watched group is not steered by the mod), `lpredirect off STAMP`, `lpredirect STAMP`.
struct Ask {enum Kind {Status,On,Off,Watch,Sample,Seen,ActorOn,ActorOff,FreeOn,FreeOff,ForceOn,ForceOff,IdOn,IdOff,BlindOn,BlindOff,Scan,SwapOn,SwapOff} kind=Status;std::string name;uint32_t group=0;bool last=false;size_t body=0;};
std::optional<Ask> parse(const std::string&,const std::string& stamp);
std::string describeStats();
}
