#pragma once
// The weapon slot overflow pool (game_offsets.md, "Weapon slots beyond the game's 288"). Build 13300582.
// In development, 2026-11-25: fake tests only.
//
// The DSWeaponSystem (*(image+0x7beb0f8)) holds 288 weapon slots of 0x530 bytes inline at +0x70; a slot is free while
// its id byte (+0x12) is 0x5d. Two scans hand slots out: the allocator 0x2919f50(system, u8 id) (five callers, among
// them the MULE weapon component at 0x2bb43b9) and an inline scan in 0x2947371 (0x2947624..0x2947658). Both return or
// use null when the 288 are taken, and the users read the slot untested. Slots go back by pointer (0x2936f60: the
// system's lock, then 0x29156e0 resets the slot to id 0x5d), and no other code computes with a slot's place in the
// system (ds.exe searched for the stride, the count, the lock, the array's end and compiled divisions by 0x530).
//
// install() (game thread) checks every byte it changes and then:
//   - writes `mov rax, allocate; jmp rax` over the allocator's entry: allocate() is the allocator again (the game's
//     lock, the inline scan first, the parameter lookup, 0x293a580) with this pool behind the 288;
//   - turns the inline scan's exhausted branch (0x294765a, `test rbx,rbx; je`) into a jump through 12 bytes of
//     padding (0x29470f2) to a thunk that asks overflowTake(system) (the game's lock is held there) and continues at
//     the found branch (0x294766f) with the slot in r15, or at the original branch when there is none.
// Overflow slots live in chunks of ChunkSlots made with the slot constructor 0x290b700 (its last call resets the slot:
// id 0x5d). A chunk is given back (0x290dcf0 per slot, then freed) only when every slot in it is free, under the
// game's lock, at a world change (trim()). uninstall() puts the original bytes back; chunks with a slot in use stay.
#include "codepins.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace mod::weaponslots {
// What a slot owns, taken down in this order by the Xbox app's build (its slot destructor, inlined).
constexpr uint64_t SlotRecords=0x510,SlotBuffer=0x470,SlotAssets=0x3b0,SlotAmmo=0x320,SlotAmmoFirst=0x308,SlotCues=0x2e8;
constexpr uint64_t SystemSlot=0x7beb0f8,Slots=0x70,Stride=0x530,IdByte=0x12,LockField=0x5d758,TableCount=0x10,TableData=0x18,ParamId=0x20;
constexpr uint32_t Count=0x120,ChunkSlots=64;
constexpr uint8_t FreeId=0x5d;
constexpr uint64_t Allocator=0x2919f50,AllocatorLen=0xbb,InlineSite=0x294765a,InlineFound=0x294766f,InlineResume=0x294765f,
    InlineExhausted=0x294766a,Pad=0x29470f2,LockFn=0x1a03f20,UnlockFn=0x1943a30,SetupFn=0x293a580,CtorFn=0x290b700,DtorFn=0x290dcf0;
const std::array<uint8_t,AllocatorLen>& allocatorBytes();
// The Xbox build's allocator: its length, the offsets of its two imported-call displacements and the setup call's rel32.
constexpr size_t XboxAllocatorLen=188,XboxLockDisp=37,XboxSetupRel=145,XboxUnlockDisp=162;
const std::vector<int16_t>& xboxAllocatorBytes();
// The allocator, the setup and the constructor as pins (pinned build bytes, the Xbox build's own).
const std::vector<mod::codepins::Pin>& pins();
// The Xbox build gives a slot back with five calls it holds inline in its system's destructor (0x2a0f410, one pass per slot; the
// pinned build's 0x290dcf0 is the same sequence): the record list at slot +0x510 (count, pointer: each record's two strings freed,
// then the array), the block at +0x470, the two asset paths at +0x3b0 (one call for both), the two ammo slots at +0x320 and +0x308,
// the cue list at +0x2e8, the block at +0x8. These are the build's own functions (build RVAs, no pinned-build place).
// In the order of XboxDestroy's calls.
const std::vector<mod::codepins::OnlyPin>& xboxDestroyPins();
// Whether all five are this build's (their first bytes).
std::string xboxDestroyWhy(const discovery::Sampler&);
struct XboxDestroy {
    std::function<uint64_t(uint64_t)> read;                   // the qword at an address (the slot's two pointers)
    std::function<void(uint64_t)> records,assets,ammo,cues,release;   // the five calls, rcx
};
// One slot's destruction in the game's own order; a whole chunk's.
void destroySlotXbox(uint64_t slot,const XboxDestroy&);
void destroyChunkXbox(uint64_t chunk,const XboxDestroy&);
// The lock and unlock import slots the Xbox allocator calls (false: not the expected call bytes).
bool xboxImports(const discovery::Sampler&,uint64_t& lock,uint64_t& unlock);
constexpr std::array<uint8_t,5> InlineBytes{{0x48,0x85,0xdb,0x74,0x0b}};   // test rbx,rbx; je 0x294766a
// Why the pinned code differs (empty when every byte checked reads as build 13300582).
std::string verify(const discovery::Sampler&);
// The thunk the inline scan's exhausted branch jumps to (see above), for a given overflowTake address.
std::vector<uint8_t> thunk(mod::ImageBase base,uint64_t take);

// The pool's logic, over memory the caller reads (tests: fake memory; the game: the process).
struct Ops {
    std::function<uint8_t(uint64_t slot)> id;              // the slot's id byte (+0x12)
    std::function<uint64_t()> newChunk;                     // ChunkSlots constructed slots, Stride apart; 0 when none
    std::function<void(uint64_t chunk)> freeChunk;          // every slot destroyed, the memory given back
};
class Pool {
public:
    // The first free slot: the system's 288 first, then the overflow (a new chunk when every one is taken). 0: none.
    uint64_t take(uint64_t system,const Ops&);
    uint64_t overflowTake(const Ops&);                      // the overflow only (the 288 are known to be taken)
    size_t trim(const Ops&);                                // chunks whose slots are all free given back; their number
    uint32_t capacity()const{return uint32_t(chunks_.size())*ChunkSlots;}
    uint32_t inUse(const Ops&)const;
    const std::vector<uint64_t>& chunks()const{return chunks_;}
    bool owns(uint64_t slot)const;
private:
    std::vector<uint64_t> chunks_;
};
uint32_t freeInline(uint64_t system,const Ops&);

// The game side (Windows). install() throws with the reason; nothing is changed then.
void install(discovery::Sampler&);
void uninstall();
bool installed();
struct Stats {bool installed=false;int64_t inlineFree=-1;uint32_t capacity=0,inUse=0,overflowTaken=0;};
Stats stats(const discovery::Sampler&);
// At a world change, on the game thread: chunks with no slot in use given back under the game's lock.
size_t trim(const discovery::Sampler&);
std::string text(const Stats&);   // "weapon slots N free of 288 + overflow M (U in use)"
}
