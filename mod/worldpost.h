#pragma once
// A MULE post (and a locker or a camp store built as one) is a holder, not a cargo origin: its contents keep the family of
// whatever made them (docs/design/world-cargo.md, phase 5). A record on a MULE post carries carrier type 9 at +0x80 and a
// local carrier id at +0x84; that id is a per-game index into the construction manager's object array, not stable across
// copies. The stable holder is the construction's id at object +0x30, with the carrier slot kind at slot +1 (19 private,
// 20 public, 22 supply). Reading it follows the game's own postbox path (0x2c692c0: manager + 0x80 + (id & 0x1fff)*0x710,
// id at +0x30). Read only; game-free against a sampler.
#include "cargo.h"
#include "discovery.h"
#include <cstdint>
#include <string>
#include <vector>
namespace mod::worldpost {
constexpr uint8_t CarrierMulePost=9;            // EDSBaggage2CarrierType::MulePost
constexpr uint32_t CarrierIdNone=0x1fffff;      // +0x84 when the record is on no carrier
constexpr uint8_t SlotPrivate=19,SlotPublic=20,SlotSupply=22;   // the slot object's type byte at +1
constexpr uint64_t ConstructionManagerRva=0x7bf4960;
constexpr uint64_t Stride=0x710,ArrayBase=0x80,ConstructionIdAt=0x30;
// The ledger's carrier text for a record on a MULE post: "post-<construction>-<slot kind>", so two slots of one post are not
// conflated and the local carrier id is never sent. Empty when the construction is not known: the caller keeps its own
// storage text (a terminal shelf still says `locker`).
std::string carrier(const cargo::Record&);
// Fill postConstruction and postSlot on every record on a MULE post whose construction can be read. `why` gets the reason
// when the construction manager itself cannot be read. Returns how many records were named.
size_t annotate(const discovery::Sampler&,std::vector<cargo::Record>&,std::string* why=nullptr);
}
