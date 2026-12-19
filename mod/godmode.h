#pragma once
// Lab invulnerability for the porter: `godmode on|off|state STAMP` in puppet.cargo, or config `lab_godmode` (lab only,
// needs puppet_probe). For screenshots in a lab showcase without dying. game_offsets.md, "Porter invulnerability for
// the lab (godmode)", has the evidence for every address below (build 13300582).
//
// What it holds, on the game thread, every tick while on, in the world it was switched on in:
//   1. the game's own per-porter action-state flags NO_DAMAGE, NO_DAMAGE_HIT and NEVER_DEAD (EDSPlayerActionState-
//      Exported 0xd7, 0xd8, 0xd9): bits 23, 24 and 25 of the word at Params+0x5c8, Params = *(E+0x54c0), the porter's
//      DSPlayerParamComponent (the bitset starts at Params+0x5b0). The blood setter skips any lowering under NO_DAMAGE and
//      floors blood at 1 under NEVER_DEAD; the damage handler skips a whole MsgDamage (blood loss and hit reaction) under
//      NO_DAMAGE_HIT. Some player states clear NO_DAMAGE and NO_DAMAGE_HIT, so the bits are set again whenever missing.
//   2. the game's debug god mode, EGodMode On (1) at *(image+0x7be6a50)+0x24, which the engine's IsGodMode reads for the
//      local player's entity (humanoid lethal-damage handlers skip the death). Its value before is put back at off.
//   3. backup: blood below its maximum (and above zero) set to the maximum with the game's setter.
//   4. a BT drag (slot 16 sub-state 4, internal phase 3; rescue.h "Assisting the BT struggle"): the drag's progress set
//      to its release threshold, the value the game itself adds when the drag path ends; the game releases and cleans up.
//   5. a catch by any catcher (titan grab, whale, BT catcher): the porter's state slot 16 holds the catcher's handle in
//      its drag context, and a catcher counts the porter as caught (and may ask the annihilation at its eat event) only
//      while it reads its own handle there (0x26eb610 -> 0x28c6770). With a catcher handle there, the slot's exit is
//      requested (bit 2 of T+8), which the game's state scheduler runs at its next pass with the state's own cleanup.
// Not covered: a mission's own failure that asks Game Over or Annihilation without a catch, scripted deaths. Off at any world change (another porter entity or parameter component, or a load); with the
// config key it is switched on again in each settled world.
#include "bt_layout.h"
#include "discovery.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
namespace mod::godmode {
constexpr uint64_t LifeParams=0x98;
constexpr uint64_t FlagWord=0x5c8;
constexpr uint32_t NoDamage=1u<<23,NoDamageHit=1u<<24,NeverDead=1u<<25,Held=NoDamage|NoDamageHit|NeverDead;
constexpr uint64_t GodSlot=0x7be6a50,GodField=0x24;
constexpr int32_t GodOff=0,GodOn=1,GodInvulnerable=2;
constexpr float GaugeCeiling=1e6f;

enum class Verb { On,Off,State };
std::optional<Verb> parse(const std::string& line,const std::string& stamp);   // "godmode on|off|state STAMP"
// loaded: a settled world (needed to switch on); loading: the game shows a load or area change (the world goes away).
// An Annihilation or Game Over screen is neither: the porter is the same until a load.
struct Gate { bool lab=false,thread=false,loaded=false,loading=false; };
std::string refusal(const Gate&);   // "" when allowed

// The pinned code this relies on: the blood setter, the damage handler's NO_DAMAGE_HIT test, the flag helper's
// bitset and the engine's god-mode compare. False when any differs (nothing is written then).
bool pins(const discovery::Sampler&);

// The porter's parts, each by its vtable and owner; the life component's own route to the parameters (the setter's
// *(S+0x98)) must be the parameter component. Nothing when any link differs.
struct Porter { uint64_t entity=0,params=0,life=0;uint32_t flags=0;float blood=0,full=0; };
std::optional<Porter> porter(const discovery::Sampler&,uint64_t entity);
// The god-mode field's address and value (0..2), or nothing.
struct God { uint64_t at=0;int32_t value=0; };
std::optional<God> god(const discovery::Sampler&);

// A BT drag let go: rescue::struggle (the whole chain by vtables and back links, sub-state 4, internal phase 3) read
// twice and the same, then the drag's progress float set to its release threshold. False when there is no such drag,
// the progress is already there, or anything changed between the reads.
using FloatWrite=std::function<bool(uint64_t at,float value)>;
bool release(const discovery::Sampler&,uint64_t entity,const FloatWrite&);

// A catch: the porter's player state slot 16 (T, the drag state) active, not already asked to end, and its drag context
// (*(T+0xd8)+0x4a0) holding an actor handle (+0xc, 0x1fffff: none) -- what a catcher reads to know it holds him. The
// chain E -> C -> P -> T is checked by vtables and back links (rescue.h). letGo reads it twice the same and sets the
// exit request bit 2 in T+8; false when there is no catch or anything changed.
struct Catch { uint64_t state=0;uint32_t handle=0;uint8_t flags=0; };
constexpr uint64_t DragContext=0xd8,ContextOffset=0x4a0,ContextHandle=0xc;
std::optional<Catch> caught(const discovery::Sampler&,uint64_t entity);
using ByteWrite=std::function<bool(uint64_t at,uint8_t value)>;
bool letGo(const discovery::Sampler&,uint64_t entity,const ByteWrite&);

// The catcher's eat event (0x2a2cb91, text event 0x1f3aa0f8 in the catcher base's handler) asks the Annihilation when
// the catcher holds the porter (its byte +0x262). A catch ended one tick later can still be held at that event in the
// same frame (seen live: a whale grabbing again at once). Lab only, while godmode is on, the branch after the test is
// made unconditional, to the handler's own "holds nobody" exit: `je` 0f 84 63 09 00 00 -> `jmp` e9 64 09 00 00 90, one
// aligned 8-byte store, put back at off or a world change. Only the exact original or patched bytes are ever replaced.
constexpr uint64_t EatTest=0x2a2cb91,EatBranch=0x2a2cb98;
constexpr unsigned char EatOriginal[6]={0x0f,0x84,0x63,0x09,0x00,0x00},EatPatched[6]={0xe9,0x64,0x09,0x00,0x00,0x90};
// The Xbox build's test and branch are the same instructions at its own place (still inside one aligned word, at +1 of
// it), to its own exit 0x956 past them: `je` 0f 84 56 09 00 00 -> `jmp` e9 57 09 00 00 90.
constexpr unsigned char XboxEatOriginal[6]={0x0f,0x84,0x56,0x09,0x00,0x00},XboxEatPatched[6]={0xe9,0x57,0x09,0x00,0x00,0x90};
const unsigned char* eatOriginal(const discovery::Sampler&);
const unsigned char* eatPatched(const discovery::Sampler&);
enum class Branch { Original,Patched,Other };
Branch eatBranch(const discovery::Sampler&);
// The game state words (*(image+0x7bf6e88): current +8, requests +0x10) and the catcher manager's annihilation fields
// (*(image+0x7bee060): +0x2c0, written 0x3a83126f just before the catcher's own request, +0x2c4, +0x2cc), read when the
// Annihilation bit (17) rises, to tell which path asked it.
constexpr uint64_t AnnihilationBit=1ull<<17,GameOverBit=1ull<<13;
std::string annihilationSource(const discovery::Sampler&);

// The game's side (godmode.cpp nativeApi on Windows; fakes in the tests). Each returns whether it wrote.
struct Api {
    std::function<bool(uint64_t at,uint32_t value)> word;    // the flag word
    std::function<bool(uint64_t at,int32_t value)> setGod;   // the god-mode field
    std::function<bool(uint64_t life,float value)> blood;    // the game's blood setter (mode 0)
    std::function<bool(uint64_t entity)> release;            // a BT drag let go at its threshold (false: none)
    std::function<bool(uint64_t entity)> letGo;              // a catch ended through the slot's own exit (false: none)
    // A catch to keep (true: not let go): live gt2, a placed ghost's fight is its catch (the ghost holds the porter from
    // its first frames); letting go of it ended the fight within 0.25 s. Empty: every catch is let go.
    std::function<bool(uint32_t handle)> spare;
    std::function<bool(uint64_t at,const unsigned char* bytes)> eat;   // the six branch bytes at `at` (code write)
};

class Holder {
public:
    using Log=std::function<void(const std::string&)>;
    // `godmode on`: refused (the reason) or on; the bits and god value found are remembered for off.
    std::string on(const discovery::Sampler&,uint64_t entity,const Gate&,const Api&);
    std::string off(const discovery::Sampler&,const Api&,const std::string& why);
    std::string state(const discovery::Sampler&) const;
    // Every game-thread tick. Switches off at a world change: a load (`loading`) or another porter or parameter
    // component (an unreadable porter only skips the tick); with `automatic` (the config key, until `godmode off`)
    // switches on again in the next settled world.
    void tick(const discovery::Sampler&,uint64_t entity,const Gate&,const Api&,const Log&);
    void automatic(bool v){auto_=v;}
    bool automaticOn() const {return auto_;}
    bool isOn() const {return on_;}
    std::string json(const discovery::Sampler&) const;
    unsigned reasserts=0,refills=0,releases=0,godWrites=0,deaths=0,letGos=0,eatPatches=0,annihilations=0,spared=0;
    std::string lastOff;
private:
    bool on_=false,auto_=false,dead_=false;uint64_t entity_=0,params_=0;uint32_t had_=0;
    std::optional<int32_t> godBefore_;std::string autoWhy_;bool patched_=false,annihilating_=false;uint32_t sparedHandle_=game::GameActor::NoActor;
    void stop(const discovery::Sampler&,const Api&);
    void patch(const discovery::Sampler&,const Api&);   // god mode and the eat branch back; the flags are off's
};
#ifdef _WIN32
Api nativeApi(discovery::Sampler&);   // throws when the pinned code differs
#endif
}
