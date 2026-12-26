#pragma once
// Hunter-manager tar list, crowd records, hunt-start pins and target-hold rules (Stranded Together A5).
//
// Read-only inspection plus pure rules for N-player tar feel and remote-hunt target holding:
//   - HunterManager [image+0x7becbd0]: tar list at +0xc0 (count, cap 10) / +0xd0 (TarRecord*[10]) under SRW lock +0x130;
//     read by locomotion via FUN_1429be1f0 whenever [0x7becbd0] != null (even when +0x138 readiness is 0, e.g. Beach).
//   - Crowds at +0x50 (count) / +0x58 (entries): component = entry - 0x230, local when comp+0x48 == area - 0x20.
//     Writing GameActor::NoActor (0x1fffff) to comp+0x140 holds a started hunt's crowd without ending it after 0.3 s.
//   - Hunt start FUN_1429b8d60(hm, double pos[3], ...), FOUND handler FUN_1429c49d0.
//
// From Stranded Together (TrollTaylor/stranded-together@937adbe): native/mod/bt_tar.cpp, bt_tar_rules.hpp,
// bt_hunt.cpp, bt_hunt_rules.hpp, bt_sense.cpp, docs/enemy-sync.md (26.2, 26.3, 26.8).
#include "bt_layout.h"
#include "codepins.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mod::huntertar {

constexpr int TarCapacity = game::HunterManager::TarCapacity;  // 10
constexpr float DefaultHeightM = 2.0f;
constexpr float MinRadiusM = 1.0f, MaxRadiusM = 100.0f;
constexpr float InsideInsetM = 0.5f, InsideMinRadiusM = 1.0f;
constexpr double MaxTarRangeM = 300.0;
constexpr double TarQuietMs = 3000.0;
constexpr double MoveRefreshM = 0.5;
constexpr float RadiusRefreshM = 0.25f;
constexpr int CrowdCapacity = 16;   // the observer's bound on hm+0x50; the pinned layout has no proven cap
// Real-save safety gate: stays false until live evidence proves tar records cause 0 cargo wear on own-save players.
constexpr bool RealSaveOkDefault = false;

// Exact 0x20-byte tar record read by FUN_1429be1f0 (pos[3] f64, radius f32, height f32).
struct alignas(16) TarRecord {
    double pos[3] = {0, 0, 0};
    float radius = 0.0f;
    float height = DefaultHeightM;
};
static_assert(sizeof(TarRecord) == game::TarRecordLayout::Stride, "TarRecord must be 0x20 bytes");

struct InsideResult {
    bool inside = false;
    double dist2d = -1.0;
    double innerRadius = 0.0;
    double topZ = 0.0;
};

// Exact locomotion inside test (0x14280aec4): 2D distance < max(radius - 0.5, 1.0) and me.z < pos.z + height.
InsideResult insideTest(const std::array<double, 3>& me, const TarRecord& rec);
float clampRadius(float r);
bool needsRefresh(const TarRecord& cur, const TarRecord& want);

// Bounds-checked tar list helpers (mirroring the game's hm+0xc0 / hm+0xd0 list).
bool listAdd(int32_t& count, uint64_t* ptrs, uint64_t rec);
bool listRemove(int32_t& count, uint64_t* ptrs, uint64_t rec);

enum class TarAction : uint8_t { Out, Hold, In };
enum class TarReason : uint8_t {
    None, Emergency, Off, NoSource, Cleared, Quiet, Loading, Carried, RealSave, HmNotReady, TooFar, NotPlaying, ListFull
};
const char* reasonName(TarReason);

struct TarGateIn {
    bool emergency = false;
    bool enabled = true;
    bool sourceOk = false;
    bool huntUp = false;
    double sinceHuntMs = 0.0;
    bool loading = false;
    bool carried = false;
    bool realSave = false;
    bool realSaveOk = RealSaveOkDefault;
    bool hmReady = true;
    bool requireHmReady = true;  // false for boss tar on Beach where +0x138 is unset
    double distM = 0.0;
    bool notPlaying = false;
    bool oursIn = false;
    int32_t listCount = 0;
};

struct TarVerdict {
    TarAction action = TarAction::Out;
    TarReason reason = TarReason::None;
};
TarVerdict tarGate(const TarGateIn& in);

// Crowd record helpers (hm+0x50 / +0x58). activeArea is hm+0x140 (the 8-byte weak link to the active hunter area);
// the game's crowd component stores area - 0x20 in comp+0x48.
bool crowdIsLocal(uint64_t compAreaRef, uint64_t activeArea);

// The game's own test on comp+0x140 (0x29d925b: `test dword [comp+0x140], 0x1fe000`). An id without those bits (0
// included) means no target: the crowd follows the local player. NoActor (0x1fffff) also has the bits set, so this mask
// is not a NoActor test; keep the two questions separate.
bool crowdTargetHasActorBits(uint32_t target);

// Name of the comp+0x150 resource selector. 0..4 are the DSHunterManagerResource refs; anything else is "unknown".
const char* crowdKindName(uint8_t kind);

// The fields that make a crowd component identifiable across a world change. A reused address with another kind or
// member count is not the object a hold was armed on, so its original target must not be restored into it.
struct CrowdIdentity {
    uint32_t kind = 0;
    int32_t members = 0;
};

// Pure state machine for holding a started hunt's crowd target at NoActor (0x1fffff) and restoring it cleanly.
// It is not armed by the read-only observer: no gameplay writes are made here. A future caller must pass the world
// epoch and the component's identity to both calls; stale or reused components and overlapping begins are refused.
struct CrowdTargetHold {
    bool active = false;
    uint64_t comp = 0;
    uint32_t originalTarget = game::GameActor::NoActor;
    uint64_t epoch = 0;
    CrowdIdentity identity{};

    // Arm hold on comp whose current target is curTarget; returns value to write (NoActor), or nullopt if skipped.
    // Refuses a second begin while active (the first originalTarget is never overwritten).
    std::optional<uint32_t> begin(uint64_t crowdComp, uint32_t curTarget, uint64_t worldEpoch,
                                  const CrowdIdentity& at = {});
    // Release hold if comp still holds NoActor and is the same object in the same world; returns originalTarget to
    // restore, or nullopt if not ours / changed / stale (and then clears the hold). Never writes by itself.
    std::optional<uint32_t> end(uint64_t crowdComp, uint32_t curTarget, uint64_t worldEpoch,
                                const CrowdIdentity& now = {});
    void reset();
};

// Why a list was or was not read. Only Read means the arrays are a trustworthy snapshot: both the caller's game-thread
// assertion and a non-blocking shared SRW lock must have succeeded. Everything else is refused, not guessed.
enum class ListRead : uint8_t { Unknown, Read, NotGameThread, NoLock, Busy, BadCount, BadArray, LockUnreadable };
const char* listReadName(ListRead);

// The game's SRW list locks (tar hm+0x130, hunt/crowd hm+0x128). The caller supplies the platform's non-blocking
// shared-lock calls (Windows: TryAcquireSRWLockShared / ReleaseSRWLockShared). readHunterSnapshot never blocks and
// refuses an array it cannot lock. Without callbacks or a game-thread assertion, arrays are reported as unknown.
struct SnapshotLocks {
    bool gameThread = false;
    bool (*tryShared)(void* lock) = nullptr;
    void (*releaseShared)(void* lock) = nullptr;
};

// Read-only snapshot of HunterManager and extra GazerManager fields.
struct CrowdInfo {
    uint64_t comp = 0;
    uint64_t vtable = 0;
    uint64_t area = 0;           // comp+0x48: the hunter area's entity
    bool classProven = false;    // comp's first qword is base + HunterCrowd::Vtable (DSHunterCrowdComponent)
    bool local = false;
    bool localKnown = false;     // comp+0x48 and hm+0x140 both read
    bool complete = false;       // every field below read
    uint32_t target = game::GameActor::NoActor;
    bool targetHasActorBits = false;   // (target & TargetActorMask) != 0, the game's own test
    bool targetIsNoActor = false;      // target == NoActor; the mask above does not answer this
    uint8_t kind = 0;            // comp+0x150 resource selector (0..4), one byte
    uint8_t state = 0;           // comp+0x108 crowd state
    uint8_t flag = 0;            // comp+0x151 start-request flag
    uint8_t outside = 0;         // comp+0x228: centre farther than radius from the target actor
    std::array<double, 3> centre{};
    float radius = 0.0f;
    int32_t members = 0;
    uint8_t tarDoes = 2;         // comp+0x120: 0 comes up, 1 all of it, 2 goes down
    TarRecord ownTar{};          // comp+0x288: the crowd-owned record the game puts in the manager tar list
};

struct HunterSnapshot {
    uint64_t manager = 0;
    bool managerClassProven = false;   // HunterManager has no RTTI/vtable: the layout has no class check (always false)
    int32_t hands = 0;
    float strength = 0.0f;
    float level = 0.0f;
    uint32_t grab = 0;
    uint64_t resource = 0;
    uint64_t activeArea = 0;
    bool activeAreaKnown = false;
    uint8_t gold = 0;
    int32_t tarCount = 0;
    ListRead tarList = ListRead::Unknown;
    std::vector<TarRecord> tars;
    int32_t crowdCount = 0;
    ListRead crowdList = ListRead::Unknown;
    std::vector<CrowdInfo> crowds;
    // Extra GazerManager fields (A5).
    uint64_t gazerManager = 0;
    bool gazerKnown = false;
    uint64_t voidoutResource = 0;
    float concentration = 0.0f;
    // Exact reasons a field or list is not trustworthy (the lab row prints them).
    std::vector<std::string> unknown;
};

// Bounded read-only snapshot. `base` is the image base. The caller must be on the game thread and pass the game's
// non-blocking shared-lock calls; without both, the tar and crowd arrays are refused while scalar fields are still
// reported. Pointer values are checked for canonical, 8-byte-aligned form before every read. The HunterManager class
// itself cannot be proven (no RTTI/vtable) and is reported as such; a wild but readable pointer is not excluded.
std::optional<HunterSnapshot> readHunterSnapshot(const discovery::Sampler&, mod::ImageBase base,
                                                 const SnapshotLocks& locks = {});

// Static code pins for the A5 hunter-manager sites (build 13300582).
codepins::Table pins();
std::string verify(const discovery::Sampler&);

}  // namespace mod::huntertar
