#pragma once
// A MULE post (and a locker or a camp store built as one) is a holder, not a cargo origin: its contents keep the family of
// whatever made them (docs/design/world-cargo.md, phase 5). A record on a MULE post carries carrier type 9 at +0x80 and a
// local carrier id at +0x84; that id is a per-game index into the construction manager's object array, not stable across
// copies. The stable holder is the construction's id at object +0x30, with the carrier slot kind at slot +1 (19 private,
// 20 public, 22 supply). Reading it follows the game's own postbox path (0x2c692c0: manager + 0x80 + (id & 0x1fff)*0x710,
// id at +0x30). Read only; game-free against a sampler.
#include "cargo.h"
#include "gamelayout.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::worldpost {
constexpr uint8_t CarrierMulePost=9;            // EDSBaggage2CarrierType::MulePost
constexpr uint8_t CarrierTerminal=7;            // ... and a facility terminal: its lockers and shelves are slots of it (shelfmove.h names their kinds)
constexpr uint32_t CarrierIdNone=0x1fffff;      // +0x84 when the record is on no carrier
constexpr uint8_t SlotBack=1,SlotPrivate=19,SlotPublic=20,SlotSupply=22;   // the slot object's type byte at +1
constexpr uint64_t Stride=0x710,ArrayBase=0x80,ConstructionIdAt=0x30;
// The ledger's carrier text for a record on a MULE post: "post-<construction>-<slot kind>", so two slots of one post are not
// conflated and the local carrier id is never sent. Empty when the construction is not known: the caller keeps its own
// storage text (a terminal shelf still says `locker`).
std::string carrier(const cargo::Record&);
// A facility's locker by the same rule: "term-<construction>-<slot kind>" (19 the private one). Empty when the facility is not known.
std::string locker(const cargo::Record&);
bool lockerName(const std::string&);
// Fill postConstruction and postSlot on every record on a MULE post or in a facility's terminal whose construction can be read, and the place
// on Sam's body (postSlot alone) of what he carries. `why` gets the reason
// when the construction manager itself cannot be read. Returns how many records were named.
size_t annotate(const discovery::Sampler&,std::vector<cargo::Record>&,std::string* why=nullptr);
// The MULE posts that stand in this game: every object of the construction manager's list (count +0x56a258, pointers +0x56a260)
// whose carrier (object +0xc8, made by 0x2cd4c80 with its type in its first byte) is a MULE post's (type 9), with the construction id
// (+0x30) and its place (object +0x40, the record's world transform at record +0x28, record = object + 0x18; game axes). Where a
// MULE that kept a stolen case too long takes it home (caseledger.h, Tick::posts). Empty with `why` when the manager is not readable.
constexpr uint64_t ObjectCarrierAt=0xc8,ObjectPlaceAt=0x40;
constexpr uint32_t ObjectsMax=20000;
struct Point { uint32_t construction=0; std::array<double,3> at{}; uint64_t object=0,carrier=0; uint8_t type=CarrierMulePost; };
// `type`: the carrier type looked for; CarrierTerminal gives the facilities with their lockers the same way.
std::vector<Point> points(const discovery::Sampler&,std::string* why=nullptr,uint8_t type=CarrierMulePost);
// Sam himself as such a point (his actor's carrier component): construction 0, type 1. His slots are the places on his body (EDSBaggage2SlotType:
// 1 back, 2..5 arms and waist, 11..13 weapon and utility pouches, 15 the boot clip, 16 the suit). Nothing when it is not readable.
constexpr uint8_t CarrierSam=1;
constexpr uint8_t FirstGearPlace=10,LastGearPlace=18;   // main weapon .. mask
constexpr bool gearPlace(uint8_t kind){return kind>=FirstGearPlace&&kind<=LastGearPlace;}
std::optional<Point> onSam(const discovery::Sampler&,uint64_t entity);
// The kind of the slot a record on a carrier lies in; 0 when it is on none.
uint8_t slotOf(const discovery::Sampler&,const cargo::Record&);
// The kinds of the slots a carrier has, in its order; empty when they are not readable.
std::vector<uint8_t> slotKinds(const discovery::Sampler&,uint64_t carrier);
// Putting a cargo record into a MULE post's slot with the game's own calls, as the game's queued load moves a piece between carriers
// (the remove and add `wcargo take` makes from a post onto the porter, here the other way): a record on a carrier (a MULE, its truck)
// is removed from its slot (record +0x90; the slot's carrier +0x28, its kind +1) and added to the post's slot of that kind (the post
// carrier's slots: count +0x10, array +0x18); a record lying in the world is only added. Read back: on a carrier of the point's type in that slot.
// When the add does not take it, a removed record is added back where it was. Game thread only; the calls are bound by the caller.
struct Calls {
    std::function<void(uint64_t carrier,uint64_t record,uint8_t slotKind)> remove;
    std::function<bool(uint64_t carrier,uint8_t slotKind,uint64_t record)> add;
};
// "" when the record is in the post's slot (also when it already was), else why not.
std::string place(const discovery::Sampler&,uint64_t cargoManager,uint32_t index,uint64_t handle,const Point& post,uint8_t slotKind,const Calls&);
// Where a text says a record is to go: post-CONSTRUCTION-SLOT, term-CONSTRUCTION-SLOT, or sam-SLOT for a place on Sam's own body.
struct Holder { uint8_t type=0,slot=0; uint32_t construction=0; };
std::optional<Holder> holder(const std::string&);
// post-CONSTRUCTION-SLOT (the ledger's carrier text) -> its parts; false when it is not one.
bool parse(const std::string& carrier,uint32_t& construction,uint8_t& slotKind);
}
