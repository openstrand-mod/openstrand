#pragma once
// Lab commands that read and write one cargo record of the DSBaggage2Manager (puppet.cargo; puppet_probe only), for the
// case ledger's live checks (research/cargo-identity-re.md, "Live checks"):
//   rec INDEX STAMP                       one line with the record's identity, place, holder, condition and amount, and the
//                                         fields the shared world cargo design reads (docs/design/world-cargo.md, "Live checks"):
//                                         guid (+de, 32 hex digits in memory order, `none` when all zero), cat (+104), unit (+dc/+dd),
//                                         c4, o88, f0, f4, fc, nm (+23c) and item34 (the list item's own hash)
//   field INDEX OFFSET TYPE VALUE STAMP   writes one field: TYPE u8, u32, u64 (VALUE decimal or 0x hex) or f32
//   move INDEX X Y Z STAMP                places a case lying in the world at X Y Z (game axes) with the game's own call
// Game-free here: the parse, the bounds and the dump of a copied record. The runtime reads and writes the game.
#include "gamelayout.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
namespace mod::recprobe {
constexpr unsigned RecordSize=game::DSBaggage2Manager::RecordStride,MaxIndex=game::DSBaggage2Manager::RecordCount,FirstWritable=0x18;   // the vtable and header below +18 stay as they are
enum class Type { U8, U32, U64, F32 };
struct Command { bool write=false, move=false; unsigned index=0, offset=0; Type type=Type::U32; uint64_t value=0; float real=0;
                 double at[3]{}; };
// nullopt: not one of these commands, a wrong stamp, or a field outside the record (offset + width past 0x240, below +18).
std::optional<Command> parse(const std::string& text,const std::string& stamp);
unsigned width(Type);
// record: RecordSize bytes copied from the game; amountOfItem: the list item's Amount (+48), or -1 when not read;
// itemHash: the list item's own hash (+34), or -1 when not read.
std::string dump(const uint8_t* record,unsigned index,int64_t amountOfItem=-1,int64_t itemHash=-1);
// A record's GUID (+de, 16 bytes) as text: 32 lower-case hex digits in memory order, `none` for 16 zero bytes. parseGuid takes
// exactly 32 hex digits (either case); all zero is a GUID here (the caller decides whether it may be written).
constexpr unsigned GuidOffset=0xde;
std::string guidText(const uint8_t* sixteen);
bool guidNull(const uint8_t* sixteen);
std::optional<std::array<uint8_t,16>> parseGuid(const std::string&);
}
