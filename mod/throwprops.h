#pragma once
// Opt-in receiver-only visual placement and cleanup for received throws (config `throw_props_apply`, off by default;
// docs/reference/features/enemies.md "Thrown items and war shells").
//
// Reuses the verified bounded cinematic-prop spawner in held.h (CreateSpawner, StartSpawner, RealizeSpawner,
// CancelSpawner, RemoveEntity, SetVisible, identity check on vtable + ResourceRef, and teardownPlan) plus the pinned
// Entity_ExportedSetWorldTransform (0x2361ea0) to place a free (unattached) DSControlledEntity film prop along the
// streamed arc in throwrules::Table.
//
// Exact pre-existing safe visual props only (fail closed on unsupported resources):
//   Kind::Lethal   -> w_grenade          (ds/entities/cinematics/demo_grfl_main_def)
//   Kind::Hematic  -> w_blood_grenade    (ds/entities/cinematics/demo_grbl_main_def)
//   Kind::Electric -> w_electric_grenade (ds/entities/cinematics/demo_grdc_main_def)
//   Kind::Smoke    -> w_smoke_grenade    (ds/entities/cinematics/demo_grsm_main_def)
//   Kind::Spear    -> w_multi_rod        (ds/entities/cinematics/demo_mrod_main_def)
// Every other non-exact or unknown kind (Kind::Ex, Kind::Shell, Kind::Enemy, Kind::Other, Kind::None) fails closed
// (Refuse::Unsupported): no mismatched stand-in is materialized, and no unverified resource or class is spawned.
//
// War shells (config `war_shells_draw`, Frame::warShells; warshell.h "The receiver"): no film prop of a shell exists, so a
// received war shell is drawn with the grenade's film prop as a stand-in CARRIER, and the shell's own look comes from the
// game's own effects put on that carrier (Api::flight once it is placed: the shell resource's trail and whistle; Api::impact
// where it burst: its explosion effect). A burst carrier stays where it burst for the hold Api::impact returns (the explosion
// plays on it; an effect hidden with its entity would vanish, so the carrier is never hidden) and is then removed; an effect
// that removes its own entity is a normal end. Only an End with FlagImpact (or FlagGone: the game removed it, after a burst)
// plays the explosion; a lost or expired shell just goes.
//
// No ownership or damage transfer: spawns only cinematic DSControlledEntity art props (never DSThrowable, DSShell, or
// DSWeaponEntity), never attaches to any actor, never writes thrower/ownership fields, and never triggers blasts or hits.
#include "codepins.h"
#include "discovery.h"
#include "held.h"
#include "puppet.h"
#include "throwrules.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
namespace mod::throwprops {
// Build 13300582: Entity_ExportedSetWorldTransform (same 28-byte pin as puppet.cpp / double.cpp / spectate.cpp).
constexpr uint64_t SetWorldTransform = 0x2361ea0;
const codepins::Table& pins();

// Exact pre-existing safe visual prop descriptor.
struct Descriptor {
    throwrules::Kind kind = throwrules::Kind::None;
    int propId = held::PropNone;
    const char* key = nullptr;
    const char* path = nullptr;
    const char* guid = nullptr;
};
// Returns the exact cinematic prop descriptor for `kind`, or nullopt (fail closed) for any non-exact/unsupported kind.
std::optional<Descriptor> descriptorFor(throwrules::Kind);
// What a kind is drawn with: its exact descriptor, or for Kind::WarShell with `warShells` the grenade's film prop as the
// stand-in carrier of the shell's own effects. nullopt: not drawn.
std::optional<Descriptor> drawnAs(throwrules::Kind,bool warShells);

// Bounded limits for receiver visual placement.
// Hard lifespan bound per materialized throw prop (ms): the senders' own tracker bound (throwsend.h and warshell.h
// Tracker::MaxLifeMs, 15 s) plus one staleness window, so a sender's End always arrives first and this bound only
// catches an End that was lost (d7-samples9: equal 15 s bounds raced and the receiver expired the prop a tick early).
constexpr double MaxLifeMs = 15000.0 + throwrules::StaleMs;
constexpr uint64_t LoadTimeoutMs = 5000;     // cancel a spawner that has not realized within 5 s
constexpr size_t MaxProps = 8;               // total concurrent materialized props across all sources
constexpr size_t PerSourceProps = 4;         // concurrent materialized props per remote player
constexpr unsigned BeginsPerTick = 1;        // at most one new spawner begun per game-thread tick

enum class Refuse : uint8_t {
    Ok = 0,
    Off,          // opt-in throw_props_apply is false
    NotSettled,   // offline, loading, cutscene, photo pause, or unreadable local porter
    BadOwner,     // source == 0 or source == self (receiver-only)
    Unsupported,  // kind has no exact safe visual prop descriptor (fail closed)
    Ended,        // throw already ended (impact or stale)
    Expired,      // lifespan exceeded (MaxLifeMs) or sample stale (StaleMs)
    BadPose,      // non-finite or out-of-bounds predicted coordinates
    TooFar,       // beyond throwrules::DrawM (250 m) from local Sam
    CapFull,      // MaxProps or PerSourceProps reached
};
const char* refuseText(Refuse);

// Per-tick receiver context (game thread, game axes: x/y horizontal, z up).
struct Frame {
    bool settled = false;
    uint64_t world = 0;          // local porter entity; change => new world => forget without calling end()
    uint64_t self = 0;           // local playerId (receiver-only: throws from self are refused)
    std::array<double,3> sam{};  // local Sam root position
    uint64_t nowMs = 0;          // monotonic game-thread ms
    bool warShells = false;      // war_shells_draw: received war shells are drawn (a stand-in carrier with the shell's own effects)
};

// Pure gate for one received throw row: returns Refuse::Ok and fills `predPos` when eligible to materialize/place.
Refuse verdict(bool on, const Frame&, uint64_t source, const throwrules::Throw&, double (&predPos)[3]);

// Build an orthonormal world transform from a predicted position and sample quaternion (falls back to identity rotation).
puppet::Transform transformFrom(const double (&pos)[3], const float (&q)[4]);

// Visual-only spawner/placement interface (no attach, no ownership write, no damage/blast calls).
struct Api {
    std::function<uint64_t(const held::Prop&, const puppet::Transform& at)> begin;
    std::function<held::Poll(uint64_t token, uint64_t& entity)> poll;
    std::function<bool(uint64_t entity, const puppet::Transform& at)> place;
    std::function<void(uint64_t entity, bool shown)> visible;
    std::function<void(uint64_t token, uint64_t entity)> end;
    std::function<bool(uint64_t entity)> alive;
    std::function<void()> forgetWorld;
    // War shells (optional): the shell's own effects on the carrier. flight: once it is placed (tag: the launcher's, 0 unknown).
    // impact: where it burst; returns how long the carrier must stay for the explosion to play (ms; 0: nothing played, remove it).
    std::function<void(uint64_t entity, uint16_t tag)> flight;
    std::function<uint32_t(uint64_t entity, uint16_t tag)> impact;
};

// Identity key: two players' throw ids are distinct.
struct Key {
    uint64_t source = 0;
    uint16_t id = 0;
    bool operator<(const Key& o) const { return source < o.source || (source == o.source && id < o.id); }
    bool operator==(const Key& o) const { return source == o.source && id == o.id; }
};

struct Counters {
    uint64_t begun = 0, realized = 0, placed = 0, ended = 0, timedOut = 0, failed = 0, lost = 0, worldForgot = 0;
    uint64_t unsupported = 0, badOwner = 0, tooFar = 0, expired = 0, capFull = 0, badPose = 0;
    uint64_t warDrawn = 0, flights = 0, impacts = 0, burstsDone = 0;   // war shell carriers realized; effect calls; bursts held and ended
};

// Bounded receiver-only visual placement and cleanup driver. Game-free; all calls on the game thread.
class Manager {
public:
    explicit Manager(Api api) : api_(std::move(api)) {}
    void tick(bool on, const Frame&, const throwrules::Table&);
    void clear();       // cleanly ends all active props in the current world
    void forget();      // forgets all active props without calling end() (world change)
    size_t active() const { return slots_.size(); }
    size_t ready() const;
    size_t bursting() const;
    uint64_t entity(uint64_t source, uint16_t id) const;
    const Counters& counters() const { return c_; }
private:
    enum class State : uint8_t { Loading, Ready, Burst };
    struct Slot {
        State state = State::Loading;
        throwrules::Kind kind = throwrules::Kind::None;
        int propId = held::PropNone;
        uint64_t token = 0, entity = 0, startedAt = 0, burstUntil = 0;
        uint16_t tag = 0;
    };
    void endSlot(const Slot&);
    Api api_;
    std::map<Key, Slot> slots_;
    std::set<Key> failedKeys_;
    std::set<Key> notedUnsupported_;
    std::set<Key> notedBadOwner_;
    uint64_t world_ = 0;
    Counters c_;
};

// Windows only: reuses held::nativeApi and pins Entity_ExportedSetWorldTransform (guarded by identity/alive + bounds).
// Throws off Windows or when pinned bytes differ.
Api nativeApi(discovery::Sampler&, std::function<uint64_t()> porter, std::function<void(const std::string&)> log = {});
}
