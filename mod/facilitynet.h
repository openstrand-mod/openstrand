#pragma once
// The shelters' and cities' connection to the chiral network, one state per facility (game_offsets.md, "A facility's
// connection"). An order handed in at its terminal connects the place in the scenes that follow; an order finished without the
// terminal (delivery.h) leaves it as it was, so a friend whose order was finished for them has to be given the state too, with
// the function the game's own story scripts call. Only ever raised: a place a player has connected stays connected.
#include "codepins.h"
#include "discovery.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::facilitynet {
// ---- where the game keeps it (build 13300582, RVAs) ---------------------------------------------------------------------
constexpr uint64_t Manager=0x7bfdff0,SetState=0x2f45d90;
// The manager: an open-addressed table of entries (a zero hash is a free one). Entry: the facility's unit id (the delivery
// point ids the orders use, 201 the Engineer), its own state, a flag that keeps the setter off it, and the place whose state it
// follows instead of its own (null: its own).
constexpr uint64_t TableData=0,TableCount=8,TableCapacity=0xc,EntrySize=0x80,EntryHash=0,EntryUnit=8,EntryState=0x4e,EntryFollows=0x70,EntryFixed=0x79;
constexpr unsigned CapacityMax=4096;
enum State:uint8_t{Undiscovered=0,NotConnected=1,Bridges=2,Uca=3};
const char* stateName(uint8_t);
struct Place { int32_t unit=0;uint8_t state=0;bool follows=false,fixed=false; };
// Every facility of the table, by unit id. Throws std::runtime_error with the reason when the table cannot be read.
std::vector<Place> places(const discovery::Sampler&);
std::optional<Place> find(const std::vector<Place>&,int32_t unit);
// What to do for a facility that should be at least at `want`: empty when it is to be raised, else why nothing is done.
std::string refusal(const std::optional<Place>&,int32_t unit,uint8_t want);
// ---- the game -----------------------------------------------------------------------------------------------------------
const codepins::Table& pinTable();
std::string verify(const discovery::Sampler&);
using Setter=std::function<void(uint64_t manager,int32_t unit,uint8_t state)>;
// The game's setter (Windows, game thread). Throws with the reason when its bytes differ.
Setter nativeSetter(const discovery::Sampler&);
struct Raised { bool done=false;std::string why;uint8_t before=0,after=0; };
// Raises a facility to `want` and reads it back: done only when the game holds the state afterwards (or held it before).
Raised raise(const discovery::Sampler&,int32_t unit,uint8_t want,const Setter&);
// The lab verb's line after `facility`: list | verify | raise UNIT STATE. Returns the reply.
std::string lab(const discovery::Sampler&,const std::string& args);
}
