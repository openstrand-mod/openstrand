#pragma once
// The shelters' and cities' connection to the chiral network, one state per facility (game_offsets.md, "A facility's
// connection"). An order handed in at its terminal connects the place in the scenes that follow; an order finished without the
// terminal (delivery.h) leaves it as it was, so a friend whose order was finished for them has to be given the state too, with
// the function the game's own story scripts call. Only ever raised: a place a player has connected stays connected.
#include "codepins.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::facilitynet {
// ---- where the game keeps it (build 13300582, RVAs) ---------------------------------------------------------------------
constexpr uint64_t Manager=0x7bfdff0,SetState=0x2f45d90,SetLevel=0x2f45c30;
// The manager: an open-addressed table of entries (a zero hash is a free one). Entry: the facility's unit id (the delivery
// point ids the orders use, 201 the Engineer), its own state, a flag that keeps the setter off it, and the place whose state it
// follows instead of its own (null: its own). The level picks the chiral bandwidth the place gives from the six amounts at
// +0x50; the scripts keep it at the player's stars there.
constexpr uint64_t TableData=0,TableCount=8,TableCapacity=0xc,EntrySize=0x80,EntryHash=0,EntryUnit=8,EntryState=0x4e,EntryLevel=0x68,EntryFollows=0x70,EntryFixed=0x79;
constexpr unsigned CapacityMax=4096;
constexpr uint8_t LevelMax=5;
// The player's stars: the residents system's records by the household's name hash; the household of an order's resource
// (null: none) is the game's own answer (game_offsets.md, "Delivery rewards").
constexpr uint64_t Residents=0x7bfd948,ResidentsRecords=0x18,RecordsData=0x28,RecordsCapacity=0x34,HouseholdName=0x40;
constexpr uint64_t RecordSize=0x30,RecordHash=0,RecordName=8,RecordStars=0x1c,HouseholdOf=0x33cd880;
// How many stars the story lets a household give: an integer fact of the household, in the residents' own context of the fact
// database (its GUID at this place of the image). The scenes raise it (the Engineer 2 to 4 as he joins).
constexpr uint64_t HouseholdLimit=0x58,FactGuid=8,FactDefault=0x30,ResidentsContext=0x7bfd980;
enum State:uint8_t{Undiscovered=0,NotConnected=1,Bridges=2,Uca=3};
const char* stateName(uint8_t);
struct Place { int32_t unit=0;uint8_t state=0,level=0;bool follows=false,fixed=false; };
// Every facility of the table, by unit id. Throws std::runtime_error with the reason when the table cannot be read.
std::vector<Place> places(const discovery::Sampler&);
std::optional<Place> find(const std::vector<Place>&,int32_t unit);
// What to do for a facility that should be at least at `want`: empty when it is to be raised, else why nothing is done.
std::string refusal(const std::optional<Place>&,int32_t unit,uint8_t want);
// The same for its level: only a connected place gives bandwidth.
std::string levelRefusal(const std::optional<Place>&,int32_t unit,uint8_t want);
// The player's stars at a household, 0..5; empty when it has no record or cannot be read.
std::optional<uint8_t> stars(const discovery::Sampler&,uint64_t household);
// The fact that limits them; empty when the household has none (no limit) or it cannot be read.
struct Limit { uint64_t fact=0;std::array<uint8_t,16> guid{};int32_t least=0; };
std::optional<Limit> limitOf(const discovery::Sampler&,uint64_t household);
using ReadFact=std::function<std::optional<int64_t>(const Limit&)>;
using SetFact=std::function<bool(const Limit&,int32_t)>;
// ---- the game -----------------------------------------------------------------------------------------------------------
const codepins::Table& pinTable();
std::string verify(const discovery::Sampler&);
using Setter=std::function<void(uint64_t manager,int32_t unit,uint8_t state)>;
// The game's setter (Windows, game thread). Throws with the reason when its bytes differ.
Setter nativeSetter(const discovery::Sampler&);
Setter nativeLevelSetter(const discovery::Sampler&);
using Household=std::function<uint64_t(uint64_t orderResource)>;
Household nativeHousehold(const discovery::Sampler&);
struct Raised { bool done=false;std::string why;uint8_t before=0,after=0; };
// Raises a facility to `want` and reads it back: done only when the game holds the state afterwards (or held it before).
Raised raise(const discovery::Sampler&,int32_t unit,uint8_t want,const Setter&);
Raised raiseLevel(const discovery::Sampler&,int32_t unit,uint8_t want,const Setter&);
Raised raiseLimit(const Limit&,uint8_t want,const ReadFact&,const SetFact&);
// The lab verb's line after `facility`: list | verify | raise UNIT STATE | level UNIT LEVEL. Returns the reply.
std::string lab(const discovery::Sampler&,const std::string& args);
}
