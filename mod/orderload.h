#pragma once
// The cargo of an order (orderload.cpp): the handle of one of its units, the tag and case that describe a unit, and the game's
// own creator of an order's cargo, which the story cases use to make a unit again (storycases.h).
// The game's creator is the cargo creator with the creation record the mission system fills (game_offsets.md, "Order
// cargo"), so the made unit is the order's cargo: the order's id, the unit, and a place in the manager's list of order
// cargo that the mission code walks. The game refuses a second record with the handle of a unit that still exists.
#include "codepins.h"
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
// The functions the creator is called with, checked for this build (every build, not only Windows): "" or why not. The entry
// itself is read separately (creatorEntryOk: the veto's patch may stand there).
std::string sitesWhy(const discovery::Sampler&);
const codepins::Table& sites();
const std::array<uint8_t,16>& creatorOriginal(const discovery::Sampler&);
// The creator's first 16 bytes as the game has them.
constexpr std::array<uint8_t,16> CreatorBytes{{0x4c,0x8b,0xdc,0x53,0x41,0x56,0x48,0x81,0xec,0x58,0x01,0x00,0x00,0x48,0x8b,0x05}};
// Whether the creator's entry as read can be called: the game's own bytes, or the world-cargo creation veto's entry patch
// (worldcargo.cpp: mov rax,imm64; jmp rax; nop) to `hook`, the veto's own function (0: the veto is not installed), followed by
// the game's bytes 13..15. The veto is installed before the world loads, so without this the order cargo creator was refused
// for the whole session and no other game's dropped case could be made here. A call then goes through the veto (which passes
// an order's cargo: no map GUID) to the game's creator, as the game's own calls do.
// The Xbox app's build (docs/design/xbox.md) has the creator at 0x2d389f0 with other first bytes.
constexpr std::array<uint8_t,16> CreatorBytesXbox{{0x48,0x89,0x5c,0x24,0x20,0x55,0x57,0x41,0x56,0x48,0x81,0xec,0x50,0x01,0x00,0x00}};
inline bool creatorEntryOk(const std::array<uint8_t,16>& got,uint64_t hook,const std::array<uint8_t,16>& original=CreatorBytes){
    if(got==original)return true;
#ifndef MUTANT_ORDERLOAD_HOOK_REFUSED
    if(!hook||got[0]!=0x48||got[1]!=0xb8||got[10]!=0xff||got[11]!=0xe0||got[12]!=0x90)return false;
    uint64_t to=0;for(int i=0;i<8;++i)to|=uint64_t(got[2+i])<<(8*i);
#ifndef MUTANT_ORDERLOAD_HOOK_ANY
    if(to!=hook)return false;
#endif
    for(int i=13;i<16;++i)if(got[i]!=original[i])return false;
    return true;
#else
    return false;
#endif
}
}
