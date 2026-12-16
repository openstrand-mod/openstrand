#pragma once
// The character table: the bodies a player may choose to appear as (docs/design/character-choice.md section 3.3), the fit
// row of each, the GUID text parse, and the grammar of the server rule `characters`. Pure data and code: no Windows or game
// calls, so the mod, the launcher and the server tests compile the same file.
//
// Credit: the table's rows (ids, keys, labels, core paths and ObjectUUIDs, which are game data) and the fit seeds are ported,
// with permission, from the partner mod Stranded Together (TrollTaylor/stranded-together@781ee2a:
// native/mod/body_table.{hpp,cpp}, body_choice.cpp, body_fit.hpp). Ids are part of the wire format and are theirs: append
// only, never renumber. The `offered` flags are ours: a body is offered only after our own live tour shows it spawned,
// validated and posed (stage 6); until then every layer treats it as Sam. Sam (id 1) is always offered.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace characters {

constexpr std::uint8_t SamId = 1;          // Sam in the porter suit: the default and the fallback
constexpr std::size_t IdCount = 86;        // ids 1..86 (the golden list the tests pin)

// Body::flags
enum : std::uint8_t {
    kSamSkeleton = 1,  // on Sam's own Skeleton resource: his proportions and joint frames exactly
    kRecommended = 2,  // the launcher's top group and the server rule `recommended`
};

struct Body {
    std::uint8_t id;      // wire id (1..), 0 = none
    const char* key;      // mod.json my_character / the server rule's list entries (lower case)
    const char* label;    // "Character (outfit)"
    const char* path;     // core path, without ".core"
    const char* guid;     // ObjectUUID as text (8-4-4-4-12)
    bool offered;         // proven in our games: players may pick it
    std::uint8_t flags;   // kSamSkeleton, kRecommended
};

// What Sam's gear and the body need per character. Ratios are seeds (the live latch is what counts); stage 6 records ours.
enum : std::uint8_t { kCoverHats = 1, kCoverGlasses = 2, kCoverAll = 3 };
enum : std::uint8_t { kFeetScaled = 0, kFeetOwn = 1 };
constexpr std::uint8_t kOdraShoulder = 35, kOdraChest = 5;
struct Fit {
    float pelvis_ratio = 1.0f;       // the body's rest hips height over Sam's
    float leg_ratio = 1.0f;          // its leg length over Sam's
    bool own_skeleton = false;       // not on Sam's skeleton (not kSamSkeleton)
    std::int16_t tag_height_mm = 0;  // the name tag's lift over the default head height (negative: lower)
    std::uint8_t cover = 0;          // kCoverHats | kCoverGlasses: its own mesh covers the head
    std::uint8_t odra = kOdraShoulder;
    bool porter_suit = false;        // wears a porter suit (the raised hood is drawn on it)
    std::uint8_t feet = kFeetScaled;
    float arm_spread_deg = 0.f;      // its upper arms turned out by this much (charfit::Fit::armSpreadDeg): Sam's arm angles lay
                                     // the hands against a much wider torso
};

// ---- the table
std::size_t count();                          // 86
const Body& at(std::size_t i);                // i < count(); else Sam
const Body& sam();                            // id 1
const Body* findById(std::uint8_t id);        // nullptr for 0 and unknown ids
const Body* findByKey(const char* key);       // case-insensitive; nullptr when empty or unknown
Fit fitFor(std::uint8_t id);                  // defaults for an unknown id; derived defaults for a body without its own row

// ---- what may be chosen
bool isOffered(std::uint8_t id);              // false for 0 and unknown ids
std::size_t offeredCount();
const Body& offeredAt(std::size_t i);         // in id order; Sam when i is out of range
// Tests only: replace the offered set (ids; Sam stays offered) until clearOfferedOverride().
void setOfferedOverride(const std::vector<std::uint8_t>& ids);
void clearOfferedOverride();

// "336f4328-1381-4947-8e6d-7def29e654bd" -> the 16 bytes the game keeps in memory (the first three groups little-endian,
// the rest as written). False on a malformed string.
bool parseGuid(const char* text, std::uint8_t (&out)[16]);

// ---- gear on a character body (stage 7, mod/chargear.h): Sam's gear hangs on the body's joints at Sam's helper offsets; a
// body whose proportions put it off gets a row here. A body without a row takes Sam's offsets as they are.
struct GearFit {
    float scale = 1.0f;                 // Sam's helper offsets from their joints, scaled by this
    float offset[3] = {0.f, 0.f, 0.f};  // then moved by this (metres, along the joint's own axes)
};
GearFit gearFitFor(std::uint8_t id);

// ---- the server rule `characters`: all | recommended | sam | a comma list of keys
struct Rule {
    enum class Kind : std::uint8_t { All, Recommended, SamOnly, List };
    Kind kind = Kind::All;                  // the default: every offered character
    std::vector<std::uint8_t> ids;          // Kind::List: the listed ids, first listing order, no duplicates
};
// Empty text is the default (all). Entries are trimmed and case-insensitive; duplicates collapse; `all` and `recommended`
// stand alone. A list of only `sam` is SamOnly. On failure returns false, leaves `out` untouched and names the problem
// (an unknown key is named: "unknown character: <key>").
bool parseRule(const std::string& text, Rule& out, std::string& error);
std::string formatRule(const Rule&);          // canonical text; parseRule(formatRule(r)) == r
// May a player appear as `id` under the rule? Sam always may; a known id otherwise follows the rule (All: any; Recommended:
// kRecommended flag; List: listed). Whether it is offered is a separate question (isOffered).
bool allowed(const Rule&, std::uint8_t id);
// The server's policy sentence for the rule (section 3.9).
std::string ruleText(const Rule&);

}  // namespace characters
