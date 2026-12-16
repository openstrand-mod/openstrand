#pragma once
// Vehicle tackle damage for hostile mode (Stranded Together F4, built on F1 driven followers and D5 hostiledmg.h).
//
// The victim's game decides hits on its own Sam from remote-driven vehicle followers (driver id 0x1fffff).
// Two native emission paths exist in the game:
//   - Direct: attack sphere query 0x29934e0 with the vehicle's attack slot (+0x9e0 MULE truck 0x157, or +0xa00
//     player vehicle 0x158), restricted to hits within 1.5 m of our Sam's centre and capped at 100 damage.
//   - Bracket (fallback): temporarily set vehicle ride state +0x4cc = 4 for one call of VehicleTackleEmit 0x2f8abf0
//     (and cap speed [[V+0x330]+0xf0] to 29.5 km/h when > 30 km/h so the game never passes 10000 lethal damage).
//
// Native activation status (build 13300582):
//   - Active and proven: DSPlayerEntity MsgDamage filter via samdamage.h (0x271BC00) guarding local Sam against
//     tracked remote-driven follower vehicles (hostile opt-in, local victim authority, 100/hit cap, 150/s budget,
//     1.5 s per-vehicle hold-off, fail-closed on unreadable views, untouched for the game's own damage), plus
//     read-only vehicle state inspection and lab telemetry.
//   - Blocked (NOT activated): direct invocation of 0x29934e0 and bracket invocation of 0x2f8abf0 remain disabled
//     (nativeEmitReady() == false) until exact calling signatures, caller/lock ownership, attack-slot layout, and
//     vehicle tackle-sphere offset/radius fields are verified statically and live.
//
// Generalized to N players: PerVehicleLimiter tracks hold-off (1.5 s) and pass expiry (1.0 s) per vehicle id.
//
// From Stranded Together (TrollTaylor/stranded-together@937adbe): native/mod/tackle_rules.hpp, tackle_rules.cpp,
// partner_tackle.cpp, docs/real-partner-body.md (section 25).
#include "codepins.h"
#include "discovery.h"
#include "gamelayout.h"
#include "hostiledmg.h"
#include "samdamage.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace mod::vehicletackle {

constexpr uint64_t EmitRva = 0x2f8abf0;
constexpr uint64_t SphereQueryRva = 0x29934e0;

// ---- Resolved native ABI (build 13300582, static atlas; resolved 2026-12-12) --------------------------------------
// VehicleTackleEmit 0x2f8abf0: void __fastcall(VehicleEntity* vehicle). Only RCX is read at the entry; the second
// argument the game's call site (0x2f794de) leaves in RDX is a stale leftover from the previous call. Its only direct
// caller is VehicleEntity::OnMsgEntityUpdate 0x2f78dc0, reached from the per-subtype OnMsgEntityUpdate handlers
// (0x2f77620 motorbike, 0x2f78200 speed car, 0x2f78710 truck, thunk 0x2fa8710) on the game thread. The emitter takes
// no lock itself: the SRW lock the caller takes at vehicle+0x318 protects +0x314 after the call and does not cover it.
// It reads +0x560 (flags), +0x8b0 (driver id), +0x4cc (ride state) and [[+0x330]+0xf0] (physics speed in km/h)
// directly, and for a driver id other than NoActor (0x1fffff) writes that id into the attack-slot owner at
// [slot+0x18]+0x120. The slot is +0x9e0 (0x157) for an NPC driver with ride state != 4, else +0xa00 (0x158); the
// bracket below forces ride state 4 for a NoActor-driven follower, so it uses +0xa00/0x158.
//
// AttackSphereDeliver 0x2993440: void __fastcall(AttackEvent* ev, double centre[3], float radius, float damage,
//     void* physicsFilter, const float dir[4], int mode, float scale, int maxHits). It forwards ev+0x38-0x20, the
//     centre, the two floats and the stack arguments to 0x29934e0 with a null hit callback, a zero source vector and
//     no result array.
// AttackSphereQuery 0x29934e0 returns the hit count: (AttackEventContext* ctx, double centre[3], float radius,
//     float damage, void* physicsFilter, Callback cb, void* user, const float sourceDir[4], const float dir[4],
//     int mode, float scale, int maxHits, HitResult* results, int resultCapacity). The callback, source vector and
//     result array are optional (null/0). The direct path's attack-event and physics-filter construction is not
//     proven, so the mod never calls it. The bracket path builds its own event and reaches it through 0x2993440.
constexpr uint64_t EmitCallerRva = 0x2f78dc0;      // VehicleEntity::OnMsgEntityUpdate (game-thread entity message)
constexpr uint64_t EmitCallSiteRva = 0x2f794de;    // call 0x2f8abf0 with only RCX = vehicle
constexpr uint64_t SphereDeliverRva = 0x2993440;   // attack-event forwarder used by the emitter
constexpr uint64_t UpdateHandlerThunkRva = 0x2fa8710;  // VehicleEntity::OnMsgEntityUpdate thunk

// Confirmed read-only vehicle entity fields (game_offsets.md "Vehicle tackle damage (F4, static)", drivenative.cpp).
constexpr uint64_t OffVehicleFlags = 0x560;
constexpr uint32_t FlagTackleDisabled = 0x10;
constexpr uint64_t OffVehicleDriverId = 0x8b0;
constexpr uint64_t OffVehicleRideState = 0x4cc;
constexpr uint32_t RideStateBracket = 4;
constexpr uint64_t OffVehiclePhysics = 0x330;
constexpr uint64_t OffPhysicsSpeedKmh = 0xf0;
constexpr uint64_t OffSlotMule = hostiledmg::SlotTackleMule;
constexpr uint64_t OffSlotPlayer = hostiledmg::SlotTacklePlayer;

constexpr double MaxRangeM = 50.0;
constexpr double MinSpeedKmh = hostiledmg::TackleMinKmh;  // 15.0
constexpr double LethalSpeedKmh = 30.0;
constexpr double MaxReasonableSpeedKmh = 400.0;
constexpr float BracketCapKmh = 29.5f;
constexpr float HitAmount = hostiledmg::AmountCap;  // 100.0
constexpr double HoldOffMs = 1500.0;
constexpr double PassIdleMs = 1000.0;
constexpr double StaleVehicleMs = 1500.0;
constexpr double NearSphereMarginM = 2.0;
constexpr double CrashSphereRadiusM = 1.0;
constexpr double CrashSphereBackM = 0.6;
constexpr size_t MaxTrackedVehicles = 32;
constexpr size_t MaxObservedDamage = 16;

enum class Path : uint8_t { None = 0, Direct = 1, Bracket = 2 };
const char* pathName(Path);

// Pick the path (forced: 0 auto, 1 direct, 2 bracket). Direct is preferred because it restricts hits to our Sam.
Path choosePath(uint8_t kind, bool hasMuleSlot, bool directOk, bool bracketOk, int forced = 0);
uint16_t attackForPath(Path p, bool hasMuleSlot);

// Bracket path speed clamp: returns BracketCapKmh (29.5) if speedKmh > LethalSpeedKmh (30), else -1 (leave unchanged).
float bracketSpeed(float speedKmh);

// ---- Guarded one-shot bracket call --------------------------------------------------------------------------------
// The resolved bracket ABI makes a single explicit lab call possible, but only once per process, only on the game
// thread, only with the disposable lab opt-in, and never in a release build. planBracketEmit is pure: it decides
// whether the call may be made and which temporary writes it needs (ride state 4, and 29.5 km/h when above 30 so the
// game passes 100 rather than 10000 damage). The caller restores both fields immediately after the call. The direct
// 0x29934e0 invocation stays disabled: its attack-event/filter construction is still unproven.
enum class BracketAbort : uint8_t {
    None = 0,
    ReleaseBuild,
    OptInOff,
    NotGameThread,
    NotPinned,
    AlreadyUsed,
    NotTracked,
    NotRemoteDriven,
    TackleFlagOff,
    Unreadable,
    Slow,
    NoPlayerSlot,
};
const char* bracketAbortName(BracketAbort);

struct BracketEmitInput {
    bool releaseBuild = false;
    bool labEnabled = false;
    bool gameThread = false;
    bool pinned = false;
    bool alreadyUsed = false;
    bool tracked = false;
    bool remoteDriven = false;
    bool tackleFlagBlocked = false;
    bool rideStateKnown = false;
    uint32_t rideState = 0;
    bool speedKnown = false;
    double speedKmh = 0.0;
    bool playerSlotReady = false;
};
struct BracketEmitPlan {
    bool allow = false;
    BracketAbort abort = BracketAbort::OptInOff;
    bool writeSpeed = false;
    float speedWrite = BracketCapKmh;
    uint32_t rideWrite = RideStateBracket;
};
BracketEmitPlan planBracketEmit(const BracketEmitInput&);
// The one explicit lab call: writes ride state 4 (and 29.5 km/h when the plan asks), calls 0x2f8abf0 with only the
// vehicle pointer, then restores both fields. Windows lab builds only; other builds refuse with `why`. The caller
// enforces one-shot use; this function itself does no tracking and is not called by normal play or automatic paths.
bool invokeBracketEmitOnce(const discovery::Sampler&, uint64_t vehicleEntity, const BracketEmitPlan&, std::string& why);

// `vehicletackle arm ID | fire ID | status | reset`, with an optional trailing run stamp. Pure: the runtime executes
// it on the game thread only after this parser and every guard below accept it.
enum class LabCommandKind : uint8_t { None = 0, Arm, Fire, Status, Reset };
struct LabCommand {
    bool ok = false;
    LabCommandKind kind = LabCommandKind::None;
    uint64_t vehicleId = 0;
};
LabCommand parseLabCommand(const std::string& line, const std::string& stamp);

// ---- One-shot acceptance observer ---------------------------------------------------------------------------------
// Read-only proof for the remaining live unknown: whether the game's own tackle delivers a MsgDamage whose attacker
// resolves to the tracked follower vehicle, and with what ref/amount. It never invokes native code and never changes
// a verdict. It arms only with the explicit lab opt-in, a pinned build, the game thread, a tracked remote-driven
// vehicle and the local porter; it records the first readable matching message and then disarms (one shot, disposable).
enum class AcceptanceState : uint8_t { Off = 0, Armed, Seen, Refused };
const char* acceptanceStateName(AcceptanceState);

enum class AcceptanceRefusal : uint8_t {
    None = 0,
    Disabled,
    NotGameThread,
    NotPinned,
    Offline,
    NoPorter,
    NoVehicle,
    NotTracked,
    NotRemoteDriven,
    AlreadyArmed,
    AlreadySeen,
};
const char* acceptanceRefusalName(AcceptanceRefusal);

struct AcceptanceArm {
    bool enabled = false;        // explicit lab opt-in (puppet_probe plus a lab command)
    bool gameThread = false;
    bool pinned = false;
    bool online = false;
    uint64_t porterEntity = 0;
    uint64_t vehicleId = 0;
    uint64_t vehicleEntity = 0;
    bool tracked = false;
    bool remoteDriven = false;
    uint16_t expectedAttack = 0;  // 0x158 for the bracket, 0x157 for a MULE slot; informational
};
struct AcceptanceObservation {
    bool seen = false;
    uint64_t sam = 0;
    uint64_t attacker = 0;
    uint64_t ref = 0;
    uint64_t ctx = 0;
    uint64_t vehicleId = 0;
    uint64_t vehicleEntity = 0;
    uint16_t expectedAttack = 0;
    float amount = 0.0f;
    float appliedAmount = -1.0f;
    double hit[3] = {0.0, 0.0, 0.0};
    bool readable = false;
    bool capped = false;
    samdamage::Verdict verdict = samdamage::Verdict::keep;
};

// Attack sphere centre in world space from vehicle pos, 3x3 row-major basis (right, forward, up), local offset, and signed speed.
// When reversing (signedSpeed < 0), the forward (y) component of localOffset is negated.
std::array<double, 3> sphereCentre(const std::array<double, 3>& pos, const std::array<float, 9>& rows,
                                   const std::array<float, 3>& localOffset, float signedSpeed);

// Crash-exit hit sphere: CrashSphereBackM horizontally from Sam's centre toward the vehicle.
std::array<double, 3> crashSphere(const std::array<double, 3>& samRoot, const std::array<double, 3>& vehiclePos);

enum class Block : uint8_t {
    Ok = 0,
    Off,
    HostileOff,
    NoVehicle,
    NotDriven,
    NoLocal,
    Asleep,
    NotOnFoot,
    Carried,
    GameState,
    TooFar,
    Slow,
    HoldOff,
    NotNear,
    NoPath,
    NotGameThread,
    Offline,
    InvalidId,
    StaleId,
    SafeZone,
    TackleFlagOff,
};
const char* blockName(Block);

struct GateIn {
    bool featureOn = false;
    bool hostileOn = false;
    bool haveVehicle = false;
    bool remoteDriven = false;
    bool localOk = false;
    bool localAwake = false;
    bool localOnFoot = false;
    bool carried = false;
    bool gameBlocked = false;
    double distM = 1e9;
    double speedKmh = 0.0;
    double nowMs = 0.0;
    double holdOffUntilMs = 0.0;
    double samToSphereM = 1e9;
    double sphereRadiusM = 0.0;
    Path path = Path::None;
};
Block gate(const GateIn& in);

struct VehicleLimiter {
    bool inPass = false;
    double passStartMs = 0.0;
    double holdUntilMs = 0.0;
    double lastCallMs = 0.0;
    unsigned callsThisPass = 0;
    unsigned passes = 0;
    unsigned hits = 0;

    void called(double nowMs);
    void hitSeen(double nowMs);
    bool expire(double nowMs);
};

// N-player bounded per-vehicle limiter table (keyed by nonzero server/player vehicle id).
class LimiterTable {
public:
    double holdOffUntil(uint64_t vehicleId) const;
    bool called(uint64_t vehicleId, double nowMs);
    bool hitSeen(uint64_t vehicleId, double nowMs);
    void expireAll(double nowMs);
    void remove(uint64_t vehicleId);
    void clear() { entries_.clear(); }
    size_t size() const { return entries_.size(); }
    const VehicleLimiter* find(uint64_t vehicleId) const;

private:
    VehicleLimiter& getOrCreate(uint64_t vehicleId, double nowMs);
    std::map<uint64_t, VehicleLimiter> entries_;
};

// Read-only vehicle fields sampled safely via Reader (never writes game memory).
struct VehicleSnapshot {
    bool valid = false;
    uint32_t flags560 = 0;
    bool tackleFlagBlocked = false;
    uint32_t driverId = game::GameActor::NoActor;
    bool unmannedOrNpc = false;
    uint32_t rideState = 0;
    uint64_t physicsPtr = 0;
    bool havePhysicsSpeed = false;
    float physicsSpeedKmh = 0.0f;
    bool slotMuleNonZero = false;
    bool slotPlayerNonZero = false;
};
VehicleSnapshot readVehicle(const samdamage::Reader&, mod::ImageBase base, uint64_t entity, uint8_t kind);

struct TrackedVehicle {
    uint64_t vehicleId = 0;
    uint64_t entity = 0;
    uint8_t kind = 0;
    uint64_t generation = 0;
    double updatedAtMs = 0.0;
    bool remoteDriven = false;
    bool hasMuleSlot = false;
};

struct EvalIn {
    bool gameThread = false;
    bool online = false;
    uint64_t porterEntity = 0;
    bool featureOn = false;
    bool hostileOn = false;
    hostiledmg::Facts facts;
    uint64_t vehicleId = 0;
    uint64_t entity = 0;
    uint8_t kind = 0;
    bool hasMuleSlot = false;
    bool tackleFlagBlocked = false;
    bool localOk = false;
    bool localOnFoot = false;
    bool carried = false;
    bool gameBlocked = false;
    std::array<double, 3> samRoot{};
    std::array<double, 3> vehiclePos{};
    std::array<float, 9> vehicleRows{1, 0, 0, 0, 1, 0, 0, 0, 1};
    std::array<float, 3> sphereLocalOffset{0.0f, 0.0f, 0.0f};
    double sphereRadiusM = CrashSphereRadiusM;
    bool useCrashSphere = false;
    double speedKmh = 0.0;
    float signedSpeedKmh = 0.0f;
    bool directAdapterVerified = false;
    bool bracketAdapterVerified = false;
    int forcedPath = 0;
    double nowMs = 0.0;
};

struct EmitRequest {
    uint64_t vehicleId = 0;
    uint64_t entity = 0;
    Path path = Path::None;
    uint16_t attack = 0;
    float hitAmount = HitAmount;
    float bracketCapKmh = -1.0f;
    std::array<double, 3> sphereWorld{};
    double sphereRadiusM = CrashSphereRadiusM;
};
using EmitFn = std::function<bool(const EmitRequest&)>;

struct EvalOut {
    Block block = Block::Off;
    Path path = Path::None;
    bool wouldEmit = false;
    bool emitted = false;
    double distM = 1e9;
    double samToSphereM = 1e9;
};

struct SamContext {
    bool online = false;
    uint64_t porterEntity = 0;
    bool hostileOn = false;
    hostiledmg::Facts facts;
    bool haveSam = false;
    double samRoot[3] = {0.0, 0.0, 0.0};
    double nowMs = 0.0;
};

struct ObservedDamage {
    uint64_t sam = 0;
    uint64_t attacker = 0;
    uint64_t ref = 0;
    uint64_t ctx = 0;
    uint64_t matchedVehicleId = 0;
    float amount = 0.0f;
    float appliedAmount = -1.0f;
    double hit[3] = {0.0, 0.0, 0.0};
    bool readable = false;
    samdamage::Verdict verdict = samdamage::Verdict::keep;
};

struct Stats {
    uint64_t evaluated = 0;
    uint64_t wouldEmit = 0;
    uint64_t emitted = 0;
    uint64_t invalidRefused = 0;
    uint64_t staleRefused = 0;
    uint64_t stalePruned = 0;
    uint64_t ownershipClears = 0;
    uint64_t resets = 0;
    uint64_t samSeen = 0;
    uint64_t samMatched = 0;
    uint64_t samKeptOwn = 0;
    uint64_t samDropped = 0;
    uint64_t samHoldOffDropped = 0;
    uint64_t samCapped = 0;
    uint64_t acceptArmed = 0;
    uint64_t acceptRefused = 0;
    uint64_t acceptSeen = 0;
    Block lastBlock = Block::Off;
};

// Pure runtime coordinator: owns tracked follower bindings, per-vehicle limiters, hostile damage budget, and
// victim-authoritative Sam MsgDamage decisions.
class Coordinator {
public:
    // Clears tracked vehicles, limiters and budget on world/porter change or offline transition.
    bool setWorld(uint64_t porterEntity, bool online, double nowMs);
    bool syncVehicle(uint64_t vehicleId, uint64_t entity, uint8_t kind, bool remoteDriven, bool hasMuleSlot, double nowMs);
    void untrackVehicle(uint64_t vehicleId);
    void pruneStale(double nowMs);
    void resetAll();

    EvalOut evaluate(const EvalIn& in, const EmitFn& emit = {});
    samdamage::Result decideSamDamage(const samdamage::View& v, const SamContext& ctx, uint64_t* matchedVehicleId = nullptr);

    // One-shot disposable acceptance observer (read-only; see the type comment above).
    AcceptanceRefusal armAcceptance(const AcceptanceArm& arm);
    void disarmAcceptance();
    AcceptanceState acceptanceState() const { return acceptance_.state; }
    bool acceptanceArmed() const { return acceptance_.state == AcceptanceState::Armed; }
    AcceptanceObservation acceptance() const { return acceptance_.obs; }
    // The first report of a Seen transition; an empty observation when nothing new was seen.
    AcceptanceObservation takeAcceptance();

    size_t trackedCount() const { return tracked_.size(); }
    size_t limiterCount() const { return limiters_.size(); }
    uint64_t porterEntity() const { return porterEntity_; }
    uint64_t worldEpoch() const { return worldEpoch_; }
    const TrackedVehicle* findTracked(uint64_t vehicleId) const;
    const VehicleLimiter* findLimiter(uint64_t vehicleId) const { return limiters_.find(vehicleId); }
    const Stats& stats() const { return stats_; }

private:
    struct Acceptance {
        AcceptanceState state = AcceptanceState::Off;
        AcceptanceArm arm;
        AcceptanceObservation obs;
        bool report = false;
    };
    const TrackedVehicle* matchEntity(uint64_t entity, double nowMs) const;
    bool isStale(const TrackedVehicle& tv, double nowMs) const;
    void observeAcceptance(const samdamage::View& v, uint64_t matchedVehicleId, const samdamage::Result& res);

    uint64_t porterEntity_ = 0;
    bool online_ = false;
    uint64_t worldEpoch_ = 0;
    uint64_t nextGeneration_ = 1;
    std::map<uint64_t, TrackedVehicle> tracked_;
    LimiterTable limiters_;
    hostiledmg::Budget budget_;
    Stats stats_;
    Acceptance acceptance_;
};

// Static code pins for VehicleTackleEmit (0x2f8abf0) and AttackSphereQuery (0x29934e0) in build 13300582.
codepins::Table pins();
std::string verify(const discovery::Sampler&);

// Automatic native emission: false. The bracket ABI, caller and lock facts are now resolved and pinned, but live
// acceptance is still unproven and the direct path's attack-event/filter construction is unknown. The explicit lab
// one-shot is the only possible caller until a live run answers that.
bool nativeEmitReady();
const char* nativeEmitBlockedReason();
// True: the static ABI, caller and lock facts in the comment at the top of this file are pinned by pins().
bool nativeAbiResolved();
// True only after a live run proves the native tackle's MsgDamage (attacker == the vehicle entity, ref and amount).
bool nativeAcceptanceProven();

// ---- Runtime bridge (shared by game-thread tick and Windows samdamage filter) ----
double clockMs();
samdamage::Reader liveReader();
bool installSamFilter(mod::ImageBase base, std::string& why);
bool samFilterInstalled();
void resetBridge();
bool bridgeSetWorld(uint64_t porterEntity, bool online, double nowMs);
void bridgeSetSamContext(bool online, uint64_t porterEntity, bool hostileOn, const hostiledmg::Facts& facts, bool labTelemetry);
bool bridgeSyncVehicle(uint64_t vehicleId, uint64_t entity, uint8_t kind, bool remoteDriven, bool hasMuleSlot, double nowMs);
void bridgeUntrackVehicle(uint64_t vehicleId);
void bridgePruneStale(double nowMs);
EvalOut bridgeEvaluate(const EvalIn& in);
std::vector<ObservedDamage> bridgeTakeObserved();
// One-shot acceptance observer, shared with the samdamage filter thread.
AcceptanceRefusal bridgeArmAcceptance(const AcceptanceArm& arm);
void bridgeDisarmAcceptance();
AcceptanceState bridgeAcceptanceState();
AcceptanceObservation bridgeTakeAcceptance();
// Whether the bridge currently tracks this vehicle id, and the entity/kind it holds.
struct TrackedView {
    bool found = false;
    uint64_t entity = 0;
    uint8_t kind = 0;
    bool remoteDriven = false;
    bool hasMuleSlot = false;
};
TrackedView bridgeFindTracked(uint64_t vehicleId);
struct BridgeSummary {
    Stats stats;
    size_t tracked = 0;
    size_t limiters = 0;
    uint64_t worldEpoch = 0;
    bool samFilterOn = false;
    bool nativeEmitOn = false;
    bool abiResolved = false;
    bool acceptanceProven = false;
    AcceptanceState acceptance = AcceptanceState::Off;
};
BridgeSummary bridgeSummary();

}  // namespace mod::vehicletackle
