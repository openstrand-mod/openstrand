#pragma once
// What the players see of each other's state (game_offsets.md "Shout, scan and vitals"): the vitals value type and the
// name tag's text and pacing, the porter's scan counter (read-only) and the native voice line. The group wire for the
// gauges, lines and tags is groupsignals.h; the two CARGO wire types below are the ones the core reserves for them.
// Everything here but the native factory is game-free and pinned by signals_test.cpp.
#include "discovery.h"
#include "gamelayout.h"
#include "../core/core.h"
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
namespace mod::signals {
constexpr uint8_t EventWireType=20,VitalsWireType=21;
// The porter's scan counter, read-only: the player's state object S = *(entity + 0x54c8), checked by its back pointer
// (*(S + 0x60) == entity) and its scan state (u32 S + 0x4850, 0..8); the counter is the u32 at S + 0x4874, which the
// game's scan state machine (ds.exe 0x282b530) increments when a pulse is fired (0x282c528).
// PlayerState is the porter's DSPlayerEntity::InventoryComponent (the name stays: groupscan reads through it).
constexpr uint64_t PlayerState=game::DSPlayerEntity::InventoryComponent,StateOwner=game::DSPlayerInventoryComponent::Owner;
std::optional<uint32_t> readScanCount(const discovery::Sampler&,uint64_t porterEntity);

// What a friend wants to see. blood, stamina: percent 0..100, Unknown when not read.
constexpr uint8_t Unknown=255;
struct Vitals { uint8_t blood=Unknown,stamina=Unknown;bool overloaded=false,unsteady=false;
    bool operator==(const Vitals& o) const {return blood==o.blood&&stamina==o.stamina&&overloaded==o.overloaded&&unsteady==o.unsteady;}
    bool operator!=(const Vitals& o) const {return !(*this==o);} };
// As read this tick: rates 0..1 (nullopt: not read), and the two states as the porter's animation controls have them.
struct Raw { std::optional<float> blood,stamina;bool overloaded=false,unsteady=false; };
// Off balance: the porter's Unbalance_Rate control at or over this (its range is 0..1 by its name; unverified live).
constexpr float UnsteadyFrom=0.5f;

// The name tag's text: the name, then what is known: "Sam  B90 S60 heavy unsteady" (B blood, S stamina, percent).
std::u16string label(const std::u16string& name,const Vitals*);
// The tag is one of the game's label records and a new text makes a new record: whatever arrives, the text changes
// at most once every GapMs (a new name at once).
class LabelPacer {
public:
    static constexpr uint64_t GapMs=2000;
    const std::u16string& text(uint64_t now,const std::u16string& name,const Vitals*);
private:
    std::u16string name_,text_;uint64_t at_=0;bool have_=false;
};

// --- Native calls (Windows, pinned build; signatures checked; both UNVERIFIED live: off unless asked for). ---
// A voice line from the partner body: the game's own "play this body's sentence" (ds.exe 0x273bb10, what the script
// export DSPlayerEntity_sExportedPlayAkukanVoice calls for the resident double): it picks a sentence at random from
// container `index` of the body's resource (DSPlayerAKukanEntityResource.SentenceResourceContainers) and sends the
// body the engine's sound message on its head joint. Which container holds what is not in the executable.
constexpr unsigned VoiceContainers=16;
struct VoiceApi { std::function<bool(uint64_t body,unsigned index)> play; };   // false: not the body class, or index out of range
VoiceApi nativeVoiceApi(discovery::Sampler&);
}
