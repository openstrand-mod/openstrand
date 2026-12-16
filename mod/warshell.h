#pragma once
// War sections' shell launchers (docs/reference/features/enemies.md "Thrown items and war shells"): the game side of the first
// producer of thrown items, opt-in (config `war_shells`, off by default). The pure rules and the payload stay in throwrules.h.
//
// The launcher's fire is `0x2df9460` (one caller: DSShellLauncherGameActor::vfunc_29, the update `0x2dfec00`; game_offsets.md
// "War shells"). A detour on its entry observes every call and ALWAYS calls the original: it never freezes a launcher, never
// makes a shell and never writes a game object. It reads only the authoritative actor chain the fire itself uses:
//   actor+0x10 -> DSShellLauncherGameActorUnit (vtable 0x3e03420), whose shell list is the growable vector at +0x248
//   ({u32 count, u32 capacity, u64 data}, the newest shell at data[count-1]); the shell is DSShell or one of its two known
//   derived shells (DSMortarShell, DSPoisonGasShell) and its root is three doubles at +0xC8 (the fire writes +0xC8..+0xD8
//   at 0x2df9c14..0x2df9c1c).
// Every pointer is checked against its vtable and every place against throwrules::MaxCoord before anything is taken. The
// fire's target (rdx) and spread (r8) inputs are not needed for the payload and are not read.
//
// The producer: the hook queues a valid fire; the game thread starts tracking that shell, reads its root once a tick and
// queues flight samples (velocity from two positions, as throwrules::velocityFrom does) into the same `TH` channel on SHOT 118
// that tickThrows already sends. A shell ends on its vtable or root becoming unreadable (the game removed it) or after
// Tracker::MaxLifeMs. This only observes: the other games' launchers still fire natively until a freeze is evidenced, so a
// screen may show its own shells and the authority's. Freeze/apply is deliberately not built. The sample's orientation is the
// payload default (identity): the shell's +0xE0 transform is not converted, and the receiver-side prop is not built yet: no
// validated prop path supports an exact shell model (docs/reference/features/enemies.md, "Receiver props are not built"). The
// receiver table (throwrules.h Table) retires its own rows without a prop drawer.
//
// Game-free: readFire() and Tracker run over a reader; the detour is checked over a byte map (warshell_test.cpp, mutants).
#include "codepatch.h"
#include "codepins.h"
#include "detour.h"
#include "discovery.h"
#include "throwrules.h"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
namespace mod::warshell {
// Build 13300582. Static evidence: game_offsets.md, "War shells: the fire's ABI and the shell list".
constexpr uint64_t Fire=0x2df9460;
constexpr uint64_t LauncherActorVtable=0x3e032e0,LauncherUnitVtable=0x3e03420;
// The fire accepts DSShell and the shells derived from it; the known ones are tracked. An unknown shell class is refused.
constexpr uint64_t ShellVtables[]={0x3e01778,0x3e01f08,0x3e01a80};   // DSShell, DSMortarShell, DSPoisonGasShell
bool shellVtable(uint64_t vtable,mod::ImageBase base);
constexpr uint64_t ActorUnit=0x10,UnitShells=0x248,UnitShellsData=0x250,ShellRoot=0xC8;
constexpr unsigned MaxShells=4096;   // a corrupt count is refused; the game's list is bounded by its own fire rate
// The fire's first 12 bytes: mov r11,rsp ; push rbx ; push rdi ; sub rsp,0x398 (whole instructions, none rip-relative).
extern const std::vector<uint8_t> Entry;
extern const detour::Spec FireSite;
const codepins::Table& pins();
// What the hook read after the original ran.
struct FireRead {
    uint64_t actor=0,unit=0,shell=0;double spawn[3]={};
};
bool valid(const FireRead&);   // nonzero pointers and a finite, in-bound place
enum class ReadWhy:uint8_t{Ok=0,Actor,Unit,Vector,Shell,Spawn,Off};
constexpr unsigned ReadWhyMax=6;
const char* readWhyText(ReadWhy);
using Reader=std::function<bool(uint64_t,void*,size_t)>;
// The authoritative chain, read-only. false: not a valid launcher fire and nothing is taken.
ReadWhy readFire(const Reader&,mod::ImageBase base,uint64_t actor,FireRead&);
// The opt-in hook's queue (the detour writes, the game thread drains; bounded and lock-free). offer() is the producer side
// (the hook; the test uses it too): false when the bounded queue is full, which is counted by firesLost().
constexpr size_t FiresMax=64;
bool offer(const FireRead&);
bool take(FireRead&);
void clearFires();
uint64_t firesLost();
uint64_t firesRefused(ReadWhy);
// What this game does with a valid fire, before a shell is tracked.
enum class Produce:uint8_t{Send=0,Off,Offline,NotWar,NoAuthority,NotAuthority,TooFar,Full};
// `known`: this game's own place and every other connected player's place were read; `authority` is the launcher's by the
// pure rule (throwrules::launcherAuthority); `dist` is this game's porter to the shell. No freeze: a non-authority only
// stops sending here, the game's own launcher is untouched.
Produce produceVerdict(bool on,bool online,int area,bool known,uint64_t authority,uint64_t self,double dist,unsigned live);
const char* produceText(Produce);
// The flight of the shells this game started. Every sample carries the shell's id and its per-shell sequence.
struct TrackedShell {bool used=false;uint64_t ptr=0;uint16_t id=0,seq=0;double pos[3]={},last[3]={};uint64_t startMs=0,lastMs=0;};
class Tracker {
public:
    static constexpr size_t Max=8;static constexpr uint64_t MaxLifeMs=15000;
    using Shell=TrackedShell;
    // The fire's shell is now tracked, and `out` is its first sample (at the spawn, velocity zero). false: invalid, already
    // tracked, or the table is full.
    bool start(const FireRead&,uint64_t now,throwrules::Sample& out);
    // One game-thread step: read every tracked shell's vtable and root, emit due samples, end the shells the game removed
    // (End + FlagGone) or that outlive MaxLifeMs (End). `base` is the image base the vtables are compared against.
    void tick(uint64_t now,const Reader&,mod::ImageBase base,const std::function<void(const throwrules::Sample&)>& emit);
    void clear();
    size_t live() const;
    size_t capacity() const {return Max;}
private:
    std::array<Shell,Max> shells_{};uint16_t nextId_=0;
};
// Windows only: pin the fire entry, put the observation detour in (all or none, kept in the mod's patch group). The detour
// stays until uninstall()/shutdown; it is never enabled without the config key and never freezes. False and why on refusal.
bool install(discovery::Sampler&,std::string& why);
bool installed();
void uninstall();
}
