#pragma once
// Chiral crystals lying in the world, read from the game's collectible manager (lab: `wcargo crystals [near R] STAMP`,
// worldlab.h). Static reading of build 13300582 (game_offsets.md, "Chiral crystals in the world"); read only, no game
// code is called and nothing is written. Game-free here: a Sampler in crystals_test.cpp.
//
// The manager M = *(image+0x7bf5f68) (vtable image+0x3dec020, made by 0x2d79e30) keeps every collectible the streamed
// world placed or a BT dropped as a 0x80-byte entry in a fixed table at M+0xcc0 (0x480 entries): +0x0 vtable
// image+0x3debfb0, +0x12 EDSCollectibleType (0-2 Crystal_S/M/L, 14-16 the same NotRandom, 17-19 Crystal_Drop_S/M/L; the
// others are cryptobiosis, grass and collector's items), +0x13 state (0 free, 1 in the world, 2 taken or destroyed),
// +0x14 flags, +0x1a the realization slot (int16, -1 none), +0x20 position (3 doubles, game axes), +0x60 id. Near the
// porter an entry gets one of 50 slots at M+0x2ddd8 (stride 0x108): +0x10 the entry, +0xb0 a weak reference to the
// entity the game made from the collectible config's CrystalStoneResource (entity = reference - 0x20; a DSCrystalEntity,
// vtable image+0x3dec128, its Orientation position at +0xc8). The collectible the porter is picking up is *(M+0x32440).
// The amount is not stored: a pick-up rolls it between the config's CrystalValueS/M/L (config *(M+0xcb8), Vec2 at
// +0x1a0/+0x1b0/+0x1c0).
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::crystals {
constexpr uint64_t ManagerRva=0x7bf5f68,ManagerVtable=0x3dec020,EntryVtable=0x3debfb0,CrystalVtable=0x3dec128;
constexpr uint64_t Config=0xcb8,Entries=0xcc0,EntrySize=0x80,Slots=0x2ddd8,SlotSize=0x108,PickTarget=0x32440;
constexpr unsigned MaxEntries=0x480,MaxSlots=50;
constexpr uint64_t EntryType=0x12,EntryState=0x13,EntryFlags=0x14,EntrySlot=0x1a,EntryPosition=0x20,EntryId=0x60;
constexpr uint64_t SlotEntry=0x10,SlotEntity=0xb0,EntityWeak=0x20,EntityPosition=0xc8,EntityState=0x334;
constexpr uint64_t ConfigValue=0x1a0,ConfigValueStride=0x10;
constexpr uint8_t StateFree=0,StateInWorld=1,StateGone=2;

// A crystal type's size (0 S, 1 M, 2 L) and kind (placed, fixed: NotRandom, drop); nullopt for a type that is no crystal.
struct Kind { unsigned size=0; const char* kind=""; };
std::optional<Kind> classify(uint8_t type);

struct Crystal {
    unsigned index=0;                          // the entry's index in the table (stable while it lives)
    uint8_t type=0;uint32_t flags=0,id=0;int16_t slot=-1;
    std::array<double,3> spot{};               // the entry's position
    bool realized=false;                       // a slot holds this entry
    bool entityRef=false;                      // the slot's weak reference is set
    std::optional<uint64_t> vtable;            // the slot's entity's vtable (absolute); nullopt: no entity or unreadable
    std::optional<std::array<double,3>> body;  // the crystal entity's own position (only when its vtable is the crystal's)
    uint32_t entityState=0;
    bool target=false;                         // the collectible the porter is picking up
};
struct Census {
    std::string why;                           // empty: read; else why not ("collectible manager unreadable", ...)
    std::vector<Crystal> crystals;             // state 1 crystal entries, table order
    unsigned used=0,gone=0,unreadable=0,odd=0; // entries in use (any type), crystals taken/destroyed, entries unreadable, in use with another vtable
    std::array<std::optional<std::array<float,2>>,3> value{};  // the config's amount range per size
    int target=-1;                             // the picked-up entry's index, -1 none (any type)
};
Census read(const discovery::Sampler&,mod::ImageBase base);

using Log=std::function<void(const std::string&)>;   // one complete line, with its newline
// One `WCARGO row=crystal ...` line per crystal (nearest first when the porter is known; within radius when given), then
// `WCARGO row=end crystals=N shown=M radius=R|all centre=X,Y,Z|? ...`. A radius without a porter is refused.
void report(const Census&,std::optional<double> radius,const std::optional<std::array<double,3>>& porter,mod::ImageBase base,const Log&);
}
