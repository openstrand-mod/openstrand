#pragma once
// Generalized catcher BT arena kinds table and read-only live Location discovery (`catcherloc`),
// pinned build 13300582 (image base 0x140000000, RVAs). Lab only; game-free tested.
// See game_offsets.md ("A story BT boss on demand", "Open-world spawners", "Arena scenes").
//
// Kinds table:
//   Each entry describes one catcher BT variant (`EDSCatcherType`: 0 octopus, 1 quad, 2 whale,
//   3 titan, 4 ghost) for `arenaload KIND template [pool N]`, `arenaloaded [KIND]`,
//   `arenaunload [KIND]` and `arenascene KIND`.
//   - titan (3) and whale (2): streaming Location and ObjectCollection UUID verified live
//     (2026-11-24, arenascene inside replays 289 and 291).
//   - octopus (0) and quad (1): the arena file's Location and ObjectCollection UUID read live by a census
//     (2026-11-24: the octopus in replay 287, territory radius 260; the quad in replay 296, radius 140, unit
//     pool 4). Each file holds one territory template, as the titan's scn_00610_titan_resource, so
//     `arenaload KIND template` takes it; the territory UUID stays zero (the template's own is read).
//   - ghost (4): the `EDSCatcherType` value is read from the pinned build, the body Location from the live
//     unitcensus (2026-11-24); its unit comes from the area files, no arena file is known: `arenaload`
//     refuses it before any write ("not verified: ..."), naming where to run `catcherloc`.
//
// C++ API (Strandbox, jobs): info(kind) and refusal(info) say whether a kind can be loaded; the load itself is
// arenaload's (Command.kind, template route); bossapi drives titans and whales.
//
// puppet.cargo (lab only, stamp-guarded, read only):
//   catcherloc STAMP             inspect every loaded catcher territory, catcher unit, scene
//                                objects link (T+0x1e0 -> scene+0x158) and streaming-manager
//                                ObjectCollection holder (SM+0xa0) matching the territory, its
//                                unit resource R (by pointer or OriginalUUID) or scene; prints a
//                                table-row summary with Location and UUIDs.
//   catcherloc KIND|TYPE STAMP   same, filtered to one kind name (octopus|quad|whale|titan|ghost)
//                                or numeric EDSCatcherType (0..4).
//   catcherloc kinds STAMP       list the built-in kinds table (known vs unknown Locations and
//                                where to run `catcherloc`).
#include "arenaplan.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::arenakinds {
using Uuid = arenaplan::Uuid;
using Boss = arenaplan::Boss;
using Log = std::function<void(const std::string&)>;

enum class Kind : uint8_t { Titan = 0, Whale = 1, Octopus = 2, Quad = 3, Ghost = 4, Count = 5 };

// Build 13300582 RVAs and member offsets, the same as arenaload.h / spawners.h / multiboss.h use (game_offsets.md).
constexpr uint64_t CatcherSlot = 0x7bee060, TerritoryCount = 0x308, TerritoryArray = 0x310;
constexpr uint64_t TerritoryUuid = 0x8, TerritoryCentre = 0x20, TerritoryResource = 0x70, TerritoryRadius = 0x80,
    TerritoryParam = 0x88, TerritoryScene = 0x1e0;
constexpr uint64_t TerritoryClass = 0x3daf128, TerritoryType = 0x4c003d0; // DSCatcherTerritoryLocator vtable & RTTI descriptor
constexpr uint64_t ActorManagerSlot = 0x7bbb8c0, Units = 0x440, UnitArray = 0x448;
constexpr uint64_t UnitFirst = 0x30, UnitPool = 0x40, UnitActors = 0x48, UnitResource = 0x80, UnitEntitySlots = 0x250,
    ActorLive = 0x20;
constexpr uint64_t CatcherUnitClass = 0x3daf530, JellyfishUnitClass = 0x3da81d8;
constexpr uint64_t ResourceUuid = 0x8, ResourcePool = 0x20, ResourceEntities = 0x24, ResourceBody = 0x38,
    ResourceOriginal = 0x40, ResourceType = 0x58, ResourceParam = 0x60;
constexpr uint64_t SceneClass = 0x3d161d0, SceneResourceClass = 0x3d15558, SceneType = 0x4b297f0; // Scene vtables & RTTI descriptor
constexpr uint64_t SceneUuid = 0x8, SceneOwnCollection = 0x80, SceneOriginal = 0x98, SceneFixedCollection = 0x140,
    SceneObjects = 0x158, SceneGraph = 0x160;
constexpr uint64_t StreamSlot = 0x7ae90e0, StreamMap = 0xa0, StreamMapSize = 0xac, BucketSize = 0x28,
    BucketCount = 0x18, BucketEntries = 0x20;
constexpr uint64_t EntryUuid = 0x10, EntryObject = 0x20, EntryLinks = 0x28;
constexpr uint64_t CollectionClass = 0x3ba7b40, CollectionCount = 0x38, CollectionArray = 0x40;
constexpr uint64_t AreaSlot = 0x7ae90e8, AreaId = 0x48, AreaValid = 0xa8;
constexpr uint64_t TypeIdOffset = 0x0, TypeRangeOffset = 0x2; // Decima RTTI descriptor u16 id and range (multiboss.h)
constexpr uint32_t MaxTerritories = 512, MaxUnits = 256, MaxPool = 8192, MaxBuckets = 1u << 20, MaxBucketEntries = 4096,
    MaxCollectionObjects = 8192;

struct KindInfo {
    Kind kind = Kind::Titan;
    const char* name = "";
    uint8_t catcherType = 0xff;              // EDSCatcherType: 0 octopus, 1 quad, 2 whale, 3 titan, 4 ghost
    bool locationKnown = false;              // true only when objectsLocation and objectsUuid are verified
    const char* objectsLocation = "";        // Decima streaming Location of the ObjectCollection
    Uuid objectsUuid{};                      // ObjectUUID of that ObjectCollection
    Uuid sceneUuid{};                        // Scene OriginalUUID (zero when unknown)
    Uuid territoryUuid{};                    // Territory UUID (zero when unknown; template route takes single locator)
    const char* bodyLocation = "";           // Body data streaming Location (R+0x38), empty when unknown
    std::optional<Boss> planBoss;            // Titan / Whale for arenaplan & scene-route compatibility
    uint32_t replayCode = 0;                 // Private-room Boss Battle replay code (287..298, 0 if none)
    const char* probeHint = "";              // Where to run `catcherloc` live when locationKnown is false
    const char* evidence = "";               // Provenance summary
};

const std::array<KindInfo, size_t(Kind::Count)>& all();
const KindInfo& info(Kind);
Kind ofBoss(Boss);
std::optional<Kind> findByName(const std::string&);
std::optional<Kind> findByCatcherType(uint8_t catcherType);
const char* typeName(uint8_t catcherType);
bool zeroUuid(const Uuid&);

// Empty when the kind has a verified streaming Location and non-zero ObjectCollection UUID;
// otherwise a refusal message naming `catcherloc` and the replay / BT area to probe.
std::string refusal(const KindInfo&);

// Read-only RTTI type-id range check: decodes a Decima `vt[0]` getter (`lea rax, [rip+disp32]; ret`)
// and tests `uint16_t(mine - lo) <= span` against `base + typeRva`, falling back to `exactVtables`
// when `vt[0]` bytes are absent. Matches both base classes and derived subclasses.
bool isOfType(const discovery::Sampler&, uint64_t object, uint64_t typeRva,
              std::initializer_list<uint64_t> exactVtables, uint16_t* outTypeId = nullptr);
bool isTerritory(const discovery::Sampler&, uint64_t object, uint16_t* outTypeId = nullptr);
bool isScene(const discovery::Sampler&, uint64_t object, uint16_t* outTypeId = nullptr);

// ---- Read-only live probe command: `catcherloc` ----
struct ProbeCommand {
    bool listKinds = false;                  // `catcherloc kinds STAMP`
    std::optional<uint8_t> filterType;       // optional EDSCatcherType filter (0..4)
};
std::optional<ProbeCommand> parseProbe(const std::string& line, const std::string& stamp);

struct Gate {
    bool lab = false, thread = false, loaded = false;
};

// Pure read-only inspection of loaded catcher territories, units, scene links and streaming collections.
// Never writes memory or calls game functions. Returns false when refused by gate or unreadable managers.
bool probe(const discovery::Sampler&, const ProbeCommand&, const Gate&, const Log&);
} // namespace mod::arenakinds
