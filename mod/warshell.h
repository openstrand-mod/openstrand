#pragma once
// War sections' shell launchers (docs/reference/features/enemies.md "Thrown items and war shells"): the game side of the first
// producer of thrown items (config `war_shells`) and of their drawing in the other games (config `war_shells_draw`). The pure rules
// and the payload stay in throwrules.h, the receiver's props in throwprops.h.
//
// The launcher's fire is `0x2df9460` (one caller: DSShellLauncherGameActor::vfunc_29, the update `0x2dfec00`; game_offsets.md
// "War shells"). A detour on its entry observes every call and calls the original unless the freeze holds that launcher (below);
// it never makes a shell and never writes a game object. It reads only the authoritative actor chain the fire itself uses:
//   actor+0x10 -> DSShellLauncherGameActorUnit (vtable 0x3e03420), whose shell list is the growable vector at +0x248
//   ({u32 count, u32 capacity, u64 data}, the newest shell at data[count-1]); the shell is DSShell or one of its two known
//   derived shells (DSMortarShell, DSPoisonGasShell) and its root is three doubles at +0xC8 (the fire writes +0xC8..+0xD8
//   at 0x2df9c14..0x2df9c1c).
//   actor+0x18 -> the launcher's locator (DSShellLauncherGameActorLocator, vtable 0x3e035a8; the fire reads its shell resource
//   there): its ObjectUUID at +0x8 names the launcher the same way in every game that loaded the section (a hash of it is the
//   launcher's tag on the wire), its ShellResource at +0xB0 is the DSMortarShellResource / DSPoisonGasShellResource the shells
//   are made of. A locator that does not read is no refusal: the fire is taken with tag 0.
// Every pointer is checked against its vtable and every place against throwrules::MaxCoord before anything is taken. The
// fire's target (rdx) and spread (r8) inputs are not needed for the payload and are not read.
//
// The producer: the hook queues a valid fire; the game thread starts tracking that shell, reads its root once a tick and
// queues flight samples (velocity from two positions, as throwrules::velocityFrom does) into the same `TH` channel on SHOT 118
// that tickThrows already sends, each with the launcher's tag. A shell ends when it bursts (DSShell +0x434 turns nonzero: its
// update 0x2dfbfa0 sets it once the fuse at +0x414 ran out, right after adding the explosion effect; End with FlagImpact at
// the burst's place), on its vtable or root becoming unreadable (the game removed it) or after Tracker::MaxLifeMs. The producer
// only observes; the one write the detour ever makes to the game's flow is the freeze below.
//
// The receiver (`war_shells_draw`): every game also learns, from its OWN launchers' fires (the same detour), which shell
// resource each launcher tag uses (Launchers). A received war shell is drawn by throwprops.h as a stand-in carrier prop along
// the streamed arc, and the shell's own effects from that resource are put on the carrier with the game's own effect call
// (`0x2421f50`, the call DSShell itself makes: its init 0x2dfb8e0 adds the drop whistle +0x1d0, its update the explosion
// effect +0x1d8): the trail (+0x100) and the whistle while it flies, the explosion where it burst (readLook). Effects only:
// no shell, explosion entity or damage is made in a receiver's game.
//
// The freeze (`war_shells_freeze`, on with war_shells_draw): every game loads the same launchers, so without it a receiver showed
// its own launcher's shells and the authority's drawn ones, every shell twice. A game that hears another player's shells of a
// launcher tag, while its own authority rule names that player, holds its own launcher with that tag: the detour returns without
// calling the fire ("The freeze" below). A game alone hears none and holds nothing; the authority never hears its own.
//
// Game-free: readFire(), Tracker, readLook(), Launchers, Heard, holdVerdict() and holdFire() run over a reader; the detour is
// checked over a byte map (warshell_test.cpp, mutants).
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
namespace mod::warshell {
// Build 13300582. Static evidence: game_offsets.md, "War shells: the fire's ABI and the shell list".
constexpr uint64_t Fire=0x2df9460;
constexpr uint64_t LauncherActorVtable=0x3e032e0,LauncherUnitVtable=0x3e03420;
// The fire accepts DSShell and the shells derived from it; the known ones are tracked. An unknown shell class is refused.
constexpr uint64_t ShellVtables[]={0x3e01778,0x3e01f08,0x3e01a80};   // DSShell, DSMortarShell, DSPoisonGasShell
bool shellVtable(uint64_t vtable,mod::ImageBase base);
constexpr uint64_t ActorUnit=0x10,UnitShells=0x248,UnitShellsData=0x250,ShellRoot=0xC8;
// The locator (actor+0x18): vtable, ObjectUUID, ShellResource (re.py type DSShellLauncherGameActorLocator).
constexpr uint64_t ActorLocator=0x18,LauncherLocatorVtable=0x3e035a8,LocatorUuid=0x8,LocatorShellResource=0xB0;
// DSShell +0x434: 0 while it flies, nonzero once it burst (0x2dfbfa0: mov [rdi+0x434],1 after the explosion call).
constexpr uint64_t ShellBurst=0x434;
// A launcher's tag: FNV-1a over the locator's 16 UUID bytes, folded to 16 bits; never 0 (0 means "not known").
uint16_t launcherTag(const uint8_t (&uuid)[16]);
constexpr unsigned MaxShells=4096;   // a corrupt count is refused; the game's list is bounded by its own fire rate
// The fire's first 12 bytes: mov r11,rsp ; push rbx ; push rdi ; sub rsp,0x398 (whole instructions, none rip-relative).
extern const std::vector<uint8_t> Entry;
extern const detour::Spec FireSite;
const codepins::Table& pins();
// What the hook read after the original ran.
struct FireRead {
    uint64_t actor=0,unit=0,shell=0;double spawn[3]={};
    uint64_t locator=0,resource=0;uint16_t tag=0;   // 0: the locator did not read (the fire is still taken)
    bool held=false;   // the freeze held this fire: no shell was made (no unit, shell or spawn; valid() is false)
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
// pure rule (throwrules::launcherAuthority); `dist` is this game's porter to the shell. A non-authority only stops sending
// here; whether its own launcher fires at all is the freeze's (holdVerdict), from the shells it hears.
Produce produceVerdict(bool on,bool online,int area,bool known,uint64_t authority,uint64_t self,double dist,unsigned live);
const char* produceText(Produce);
// The flight of the shells this game started. Every sample carries the shell's id and its per-shell sequence.
struct TrackedShell {bool used=false;uint64_t ptr=0;uint16_t id=0,seq=0,tag=0;double pos[3]={},last[3]={};uint64_t startMs=0,lastMs=0;};
class Tracker {
public:
    static constexpr size_t Max=8;static constexpr uint64_t MaxLifeMs=15000;
    using Shell=TrackedShell;
    // The fire's shell is now tracked, and `out` is its first sample (at the spawn, velocity zero). false: invalid, already
    // tracked, or the table is full.
    bool start(const FireRead&,uint64_t now,throwrules::Sample& out);
    // One game-thread step: read every tracked shell's vtable, root and burst word, emit due samples, end the shells that burst
    // (End + FlagImpact at the burst's place), that the game removed (End + FlagGone) or that outlive MaxLifeMs (End). `base`
    // is the image base the vtables are compared against.
    void tick(uint64_t now,const Reader&,mod::ImageBase base,const std::function<void(const throwrules::Sample&)>& emit);
    void clear();
    size_t live() const;
    size_t capacity() const {return Max;}
private:
    std::array<Shell,Max> shells_{};uint16_t nextId_=0;
};
// ---- The receiver: the shell's own look --------------------------------------------------------------------------------------
// DSShellResource (abstract; its objects are DSMortarShellResource 0x3e01da0 or DSPoisonGasShellResource 0x3e019b0): the
// effects the shell entity carries (ThrowableResource TrailEffectComponent +0x100, ExplosionResource +0x160, LifeTimeAfterExplode
// +0x170; DSShellResource DropWhistleEffect +0x1d0, ExplosionEffect +0x1d8). An effect is an EffectComponentResource (vtable
// 0x3cf70a8) or DSEffectComponentResource (0x3cf7178); its LifeTime is at +0x74. When ExplosionEffect is empty, the effect
// components of the ExplosionResource (vtable 0x3f0fc78; EntityComponentResources, the Array<Ref> at +0x90) stand for it: their
// look only, never the explosion entity (whose DamageSettings hurt).
constexpr uint64_t ShellResourceVtables[]={0x3e01da0,0x3e019b0};   // DSMortarShellResource, DSPoisonGasShellResource
constexpr uint64_t EffectResourceVtables[]={0x3cf70a8,0x3cf7178};  // EffectComponentResource, DSEffectComponentResource
constexpr uint64_t ExplosionResourceVtable=0x3f0fc78;
constexpr uint64_t ResTrail=0x100,ResExplosion=0x160,ResLifeAfterExplode=0x170,ResWhistle=0x1d0,ResExplosionEffect=0x1d8;
constexpr uint64_t EntityComponents=0x90,EffectLifeTime=0x74;
constexpr unsigned ComponentsMax=64;            // a corrupt count is refused
constexpr uint32_t HoldMinMs=1500,HoldMaxMs=6000,HoldDefaultMs=3000;   // how long a burst carrier stays for its explosion to play
struct Look {
    uint64_t resource=0;
    std::array<uint64_t,2> flight{};size_t flightN=0;    // the trail and the whistle, while it flies
    std::array<uint64_t,4> impact{};size_t impactN=0;    // the explosion's effects, where it burst
    bool impactFromExplosion=false;                      // ExplosionEffect was empty: the ExplosionResource's effect components stand in
    uint32_t holdMs=HoldDefaultMs;                       // the longest of LifeTimeAfterExplode and the impact effects' LifeTime, bounded
};
enum class LookWhy:uint8_t{Ok=0,NoResource,NotShellResource,NoEffects};
const char* lookWhyText(LookWhy);
bool effectResource(const Reader&,mod::ImageBase base,uint64_t object);
LookWhy readLook(const Reader&,mod::ImageBase base,uint64_t resource,Look&);
// Which shell resource each launcher tag uses, learned from this game's OWN fires (held fires included: the locator names it).
// Bounded; the newest learned resource stands in for a tag this game has not seen fire (find's `exact` says which).
class Launchers {
public:
    static constexpr size_t Max=32;
    void learn(uint16_t tag,uint64_t resource,uint64_t now);
    uint64_t find(uint16_t tag,bool* exact=nullptr) const;   // 0: nothing learned
    void clear(){rows_.clear();latest_=0;}
    size_t size() const {return rows_.size();}
private:
    struct Row{uint16_t tag=0;uint64_t resource=0,at=0;};
    std::vector<Row> rows_;uint64_t latest_=0;
};
// ---- The freeze: one shell per launcher across the games -----------------------------------------------------------------------
// The update 0x2dfec00 counts the shell off (+0xb8) and restarts its interval (+0xb4) BEFORE it calls the fire, and the fire's
// callees only make and launch the shell (its resource's entity, the unit's list, the mover; no sound or effect on the launcher),
// so a fire that is not called leaves the launcher's rhythm as it was and makes nothing. Nothing is held until a shell of that
// launcher was heard from another player's game; a game alone hears none.
struct HeardLauncher {
    uint16_t tag=0;uint64_t source=0;   // the launcher's tag; the player whose game sent its newest shell
    double at[3]={};bool atFirst=false; // where that player's shells start (a first sample: the spawn), else the newest place heard
    uint64_t lastMs=0;                  // the newest sample heard (the game-thread clock)
};
class Heard {
public:
    static constexpr size_t Max=32;
    // A received war shell of `tag` from player `source`, its newest sample heard at rxMs; `first`: pos is its first sample. A tag of
    // 0 or a source of 0 is not taken. A full table forgets the row heard longest ago.
    void hear(uint16_t tag,uint64_t source,const float (&pos)[3],bool first,uint64_t rxMs);
    const HeardLauncher* find(uint16_t tag) const;
    const std::vector<HeardLauncher>& rows() const {return rows_;}
    void clear(){rows_.clear();}
private:
    std::vector<HeardLauncher> rows_;
};
// How long a launcher stays held after its last heard shell: longer than a volley's pause, so a held launcher does not fire the
// first shell of every volley; a sender who leaves, moves away or stops being the authority ends the hold at once (holdVerdict).
constexpr uint64_t HeardHoldMs=60000;
enum class Hold:uint8_t{Fire=0,Off,NotWar,NoTag,NotHeard,Stale,Unknown,NotSender,SenderFar,Hold};
// `on`: war_shells_freeze and the drawing alive; `heard`: the tag's row (null: never heard); `known`: every connected player's place
// was read; `authority`: throwrules::launcherAuthority over every place to the heard start, the sender as the current one;
// `senderDist`: the sender's porter to that start (the sender sends only within ShellSendM). Hold only when the sender is the
// authority this game computes too: two games that both think themselves the authority both fire (as before), never neither.
Hold holdVerdict(bool on,int area,uint16_t tag,const HeardLauncher* heard,uint64_t now,bool known,uint64_t authority,uint64_t self,double senderDist);
const char* holdText(Hold);
// The held tags: the game thread publishes the whole set every tick (setHeld), the detour reads it before each fire (held). Bounded
// and lock-free; a fire racing a publish is judged by either set.
constexpr size_t HeldMax=32;
void setHeld(const uint16_t* tags,size_t n);
bool held(uint16_t tag);
size_t heldCount();
// The detour's question before the fire, read-only: the actor (its vtable checked) and its locator (vtable checked) name the
// launcher's tag and shell resource; no shell exists yet. true: that tag is held and the fire is not to be called; `out` then has
// the actor, locator, tag and resource with `held` set, so the game thread still learns the launcher's look.
bool holdFire(const Reader&,mod::ImageBase base,uint64_t actor,FireRead& out);
// The game's own effect call, the one DSShell makes: 0x2421f50(entity, EffectComponentResource*) makes the EffectComponent of that
// resource (0x22b4fc0), adds it to the entity (0x2348210) and returns it. Pinned with its prologue (the cookie displacement and the
// first call's target are wildcards).
constexpr uint64_t AddEffect=0x2421f50;
const codepins::Table& effectPins();
// Windows, game thread: the pinned call, checked once (throws with the reason when the bytes differ). The caller checks the entity
// is the one it made and the resource with effectResource() before every call.
std::function<uint64_t(uint64_t entity,uint64_t effectResource)> nativeEffect(discovery::Sampler&);
// Windows only: pin the fire entry, put the detour in (all or none, kept in the mod's patch group). The detour stays until
// uninstall()/shutdown; it is never enabled without the config key, and it skips the fire only for a held tag. False and why on refusal.
bool install(discovery::Sampler&,std::string& why);
bool installed();
void uninstall();
}
