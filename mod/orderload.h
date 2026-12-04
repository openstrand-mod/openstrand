#pragma once
// The cargo of an order (orderload.cpp): the handle of one of its units, the tag and case that describe a unit, and the game's
// own creator of an order's cargo, which the story cases use to make a unit again (storycases.h).
// The game's creator is the cargo creator with the creation record the mission system fills (game_offsets.md, "Order
// cargo"), so the made unit is the order's cargo: the order's id, the unit, and a place in the manager's list of order
// cargo that the mission code walks. The game refuses a second record with the handle of a unit that still exists.
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
namespace mod::orderload {
constexpr uint64_t UnitMask=0x003f000000000000ull;               // the unit's bits in a handle
// The handle of an order's cargo unit: the record's +18, and the key of the order's unit table.
inline uint64_t handle(uint64_t mission,uint8_t unit){return (mission&~UnitMask)|(uint64_t(unit&0x3f)<<48);}
// What a case keeps of its record's flag words: +204 bit 20 (a main or sub order's cargo), bit 21 (a standard
// order's), +208 bits 1 and 12 (two bytes of the order's cargo resource).
constexpr uint8_t FlagStory=1,FlagStandard=2,FlagResourceA=4,FlagResourceB=8;
constexpr uint8_t TypeStory=1,TypeStandard=2;                    // record +104 of a main or sub order's cargo, of a standard order's
// item: the item's own hash (what the creator looks the item up by). life: the two condition values, -1 = the item's.
struct Tag { uint64_t mission=0; uint8_t unit=0,type=0,flags=0; uint32_t item=0; float life[2]{-1,-1}; };
// A case to make here: the tag, the order's name for the case (record +c8, the placement's item), the id and
// the place (game axes; rotation as the game's 3x3).
struct Case { Tag tag; uint32_t name=0; uint64_t id=0; std::array<double,3> position{}; std::array<float,9> rotation{}; };
// The game's cargo creator 0x2c470e0(manager, creation record) with the record's own constructor 0x277fc90, filled as
// the mission system fills it for an order's cargo (0x33a3a50). Game thread. False when the game refused (the unit's
// handle is in use, or the manager is absent).
std::function<bool(const Case&)> nativeCreate(discovery::Sampler&);
}
