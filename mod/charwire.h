#pragma once
// The character pick on the wire (docs/design/character-choice.md section 3.2): which character a player is drawn as, as one
// event of the gear state, first in the Gear blob in front of the looks, gear looks, held and gear events:
//   type 7 (the gear state's type) | item = id (u8) | version 1 << 8 | ref = 6 << 32 (the mark: looks 1, held 2, gear looks 3..5).
// The id is the table's id (common/characters.h; append only). The event is state, so the server hands it to whoever comes
// near, with the gear set, and an old server (which passes the blob on unread) and an old client (whose gear receiver skips
// any event with a mark) keep working. A malformed event (another mark, version or id) is ignored: the player is drawn as Sam.
//
// Credit: the character ids are the partner mod's (TrollTaylor/stranded-together@781ee2a, native/mod/body_choice.cpp); the
// wire form is ours.
#include "../core/core.h"
#include "../common/characters.h"
#include <cstdint>
#include <optional>
namespace mod::charwire {
constexpr uint8_t WireType=7;                 // gear::GearWireType (static_assert in charwire.cpp)
constexpr uint64_t WireMark=6ull<<32;         // the ref's high word: looks 1, held 2, gear looks 3..5 and 7..9
constexpr uint32_t Version=1;                 // item bits 8..15
// The event for a character id (an id outside the table goes out as Sam's).
ds::CargoEvent encode(uint8_t id);
bool isCharacter(const ds::CargoEvent&);                   // the marked event: it never is a piece of gear (gear refs stay below 2^32)
// The id of a character event: nothing for another event, another version, a ref with more than the mark, id 0 or an id
// outside the table.
std::optional<uint8_t> decode(const ds::CargoEvent&);
}
