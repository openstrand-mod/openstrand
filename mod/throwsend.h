#pragma once
// The player's own throwables (docs/reference/features/enemies.md "Thrown items and war shells"): the game side of the
// second producer of thrown items, opt-in (config `throw_send`, off by default). The pure rules and the payload stay in
// throwrules.h; the receiver's props stay in throwprops.h.
//
// Native source (build 13300582; static evidence in game_offsets.md "Thrown items"):
//   `0x291a750` is the only function in the pinned executable that writes `DSThrowable+0x430` (the EDSWeaponId; the byte
//   store at `0x291a868`, "the weapon id to kind table" below). It creates and returns a DSThrowable or DSJavelin: writes
//   `+0x430` the weapon id and `+0x431` the ammo byte, sets `+0x358` to the thrower reference (`thrower+0x20`;
//   Throwable_ExportedGetThrower 0x35fcdb0 returns `[this+0x358]-0x20`) and the root at `+0xC8`, then returns the entity
//   in rax. Its signature, from the decompile and the call sites, is
//   (rcx owner, rdx target/origin, r8 spread, xmm3 float, [rsp+0x28] char, [rsp+0x30] int).
//   Entry: 13 bytes `4c 8b dc 55 53 57 49 8d ab b8 fe ff ff` (mov r11,rsp; push rbp; push rbx; push rdi;
//   lea rbp,[r11-0x148]). Whole instructions, none rip-relative: the R11_13 detour copies them to its trampoline, which the
//   hook calls once; the game's own epilogue then returns to the hook and the hook returns the entity.
//   A detour on DSThrowable::OnMsgEntityInit 0x292cb20 was not used: its 11-byte prologue starts `mov rax,rsp` and the
//   following stores are rax-relative, so it cannot be moved into a trampoline with a different stack. The ejector below is
//   also the one writer of `+0x430` and returns the entity after setting the fields; the init handler has neither.
//
// Observes only: the detour always calls the original and never writes a game object. It reads the returned entity (vtable
// must be DSThrowable 0x3d9c520 or DSJavelin 0x3e026c8), its weapon/ammo, thrower and root. The runtime queues only this
// game's own Sam's throws (thrower == the local porter), only online and settled, for the five exact receiver kinds
// (`propKey(...,&exact)` true), within throwrules::SendRangeM and under the live cap. Every other thrower (an enemy, an AI,
// a puppet), every unknown class and every non-exact kind fails closed and is never sent. Flight samples go out on the same
// `TH` channel as throwrules.h's other producer; a throw ends on its vtable/root becoming unreadable or after
// Tracker::MaxLifeMs. No prop is created here and no damage, ownership or game field is written.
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
#include <vector>
namespace mod::throwsend {
// Build 13300582. Static evidence: game_offsets.md, "Thrown items".
constexpr uint64_t Eject=0x291a750;
constexpr uint64_t ThrowableVtable=0x3d9c520,JavelinVtable=0x3e026c8;
// The entity fields the ejector writes (all read-only here).
constexpr uint64_t WeaponAt=0x430,AmmoAt=0x431,ThrowerAt=0x358,RootAt=0xC8,ThrowerBias=0x20;
// The ejector's first 13 bytes: mov r11,rsp ; push rbp ; push rbx ; push rdi ; lea rbp,[r11-0x148] (whole instructions,
// none rip-relative): an R11_13 detour steals exactly them.
extern const std::vector<uint8_t> Entry;
extern const detour::Spec EjectSite;
// The Xbox app's ejector starts `mov [rsp+0x20],rbx; push rbp; push rsi; push rdi; push r12; push r13; push r14` (14 bytes, whole
// instructions, none rip-relative): the same R11_13 detour steals those. The site for `build` (codepins::buildName).
extern const std::vector<uint8_t> XboxEntry;
const detour::Spec& ejectSite(const std::string& build);
const codepins::Table& pins();
// The entity the ejector returned, after the original ran.
struct EjectRead {
    uint64_t entity=0,thrower=0;
    uint8_t weapon=0,ammo=0;
    bool javelin=false;
    double spawn[3]={};
};
bool valid(const EjectRead&);
enum class ReadWhy:uint8_t{Ok=0,Entity,Vtable,Thrower,Spawn};
constexpr unsigned ReadWhyMax=5;
const char* readWhyText(ReadWhy);
using Reader=std::function<bool(uint64_t,void*,size_t)>;
// Read the fields the ejector set. false: not a valid DSThrowable/DSJavelin eject and nothing is taken.
ReadWhy readEject(const Reader&,mod::ImageBase base,uint64_t entity,EjectRead&);
throwrules::Kind kindOf(const EjectRead&);
// The five kinds the receiver has exact cinematic props for (Lethal, Hematic, Electric, Smoke, Spear): propKey's exact flag.
bool sendable(throwrules::Kind);
// The opt-in hook's queue (the detour writes, the game thread drains; bounded and lock-free). offer() is the producer
// side (the hook; the tests use it too): false when the bounded queue is full, which is counted by ejectsLost().
constexpr size_t EjectsMax=64;
bool offer(const EjectRead&);
bool take(EjectRead&);
void clearEjects();
uint64_t ejectsLost();
uint64_t ejectsRefused(ReadWhy);
// What this game does with a valid eject before it is tracked. `self` is this game's local Sam entity and `thrower` the entity
// the ejector named: only this game's own Sam's throws are sent (own-authoritative; enemy, AI and puppet throws stay local).
enum class Produce:uint8_t{Send=0,Off,Offline,NoSam,NotOurs,NoKind,Unsupported,TooFar,Full};
constexpr unsigned ProduceMax=9;
Produce verdict(bool on,bool online,bool samKnown,uint64_t self,uint64_t thrower,throwrules::Kind,double distFromSamM,unsigned live);
const char* produceText(Produce);
// The flight of the throws this game started. Every sample carries the throw's id and its per-throw sequence.
struct TrackedThrow {bool used=false;uint64_t entity=0;throwrules::Kind kind=throwrules::Kind::None;uint8_t weapon=0,ammo=0;bool javelin=false;
    uint16_t id=0,seq=0;double pos[3]={},last[3]={};uint64_t startMs=0,lastMs=0;};
class Tracker {
public:
    static constexpr size_t Max=16;static constexpr uint64_t MaxLifeMs=15000;
    using Throw=TrackedThrow;
    // The eject is now tracked, and `out` is its first sample (at the spawn, velocity zero). false: invalid, already
    // tracked, or the table is full.
    bool start(const EjectRead&,uint64_t now,throwrules::Sample& out);
    // One game-thread step: read every tracked throw's vtable and root, emit due samples, end the throws the game removed
    // (End + FlagGone) or that outlive MaxLifeMs (End). `base` is the image base the vtables are compared against.
    void tick(uint64_t now,const Reader&,mod::ImageBase base,const std::function<void(const throwrules::Sample&)>& emit);
    void clear();
    size_t live() const;
    size_t capacity() const {return Max;}
private:
    std::array<Throw,Max> throws_{};uint16_t nextId_=0;
};
// Windows only: pin the ejector entry, put the observation detour in (all or none, kept in the mod's patch group). The
// detour stays until uninstall()/shutdown; it is never enabled without the config key and never writes. False and why on refusal.
bool install(discovery::Sampler&,std::string& why);
bool installed();
void uninstall();
}
