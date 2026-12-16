#pragma once
// Native hit apply for shared human enemies / MULEs (Stranded Together plan D2; docs/reference/features/enemies.md "Hits" and "Restrain"):
// bridges enemy authority (authority.h), hit capture and wire delivery (mulehit.h, enemyhit.h), the relay rules (enemyrelay_rules.h) and
// the game's own DamageInfo -> OnHit damage path (damageapply.h).
//
// Two paths live here, behind Ops so game-free tests run every protection without the game:
//   - Native DamageInfo apply (damageapply::apply with MULE serial prefix 0x5C): used on the authority's awake copy when mulehit's direct
//     record queue replay is unavailable, refused or does not cover the attack, and only with the explicit opt-in
//     group_enemy_native_damage (off by default: the native path is not yet verified in a live game; off, the record queue and the pools
//     apply the hit as before). Strict checks run before any call: authority ownership,
//     stale hit age, live/non-dead target with verified DSMuleDamageComponent owner match, exact locally injected serial echo rejection,
//     300 ms per-member serial dedupe, safe attack filtering (never 0x180, vehicle, bola or strand), and hit-point proximity snapping.
//     A relayed hit carries the sender's body and actor id (the context owner and credit); if this game cannot resolve them the DamageInfo
//     path is skipped, never charged to the local porter. The amount is life damage only: conscious-only hits take the pool path.
//   - Restrain tie-gauge fill and decay hold (enemyrelay::fill, enemyrelay::holdFull): guarded off by default behind group_enemy_restrain
//     because the gauge offsets (+0x1e8/+0x1f8/+0x6d4) are static-only. When enabled, fills the verified component's tie gauge and keeps a
//     decaying full gauge topped up for a bounded window while this game remains authority and the MULE stays live.
//
// Ported and adapted from Stranded Together (TrollTaylor, pinned commit 937adbe: native/mod/enemy_combat.cpp ApplyCall, MULE serial dedupe
// and tie gauge fill/hold; native/mod/enemy_rules.hpp). Static only: not yet verified in a live game.
#include "damageapply.h"
#include "discovery.h"
#include "enemies.h"
#include "enemyhit.h"
#include "enemyrelay_rules.h"
#include "gamelayout.h"
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>

namespace mod::enemyhitapply {

constexpr double HitPointSnapM=25.0;
constexpr float AmountApplyMax=1000.f;
constexpr float ImpulseApplyMax=1000.f;
constexpr size_t DedupeMembersMax=64;
constexpr size_t HoldsMax=32;

struct Target {
    uint64_t key=0;
    uint64_t actor=0;
    uint64_t entity=0;
    uint64_t damageComp=0;           // DSMuleDamageComponent whose vtable and +DamageEntity match entity
    bool mine=false;                 // this game is the current authority for key
    bool live=false;                 // actor live and not removed (state != 5)
    uint8_t condition=enemies::Up;   // Up, Knocked, Fainted, Asleep, Dead
    double pos[3]{};                 // authority actor's live position (game axes)
    bool posKnown=false;
    int jointCount=0;                // skeleton joint count (0 if unknown)
};

struct Settings {
    bool nativeDamageApply=false;    // runtime maps this from config.groupEnemyNativeDamage (off by default)
    bool restrainApply=false;        // runtime maps this from config.groupEnemyRestrain (off by default: unverified offsets)
};

enum class Verdict : uint8_t {
    AppliedDamageInfo,
    AppliedRestrain,
    NotAuthority,
    Stale,
    BadTarget,
    Duplicate,
    Echo,
    GuardedOff,
    NotEligible,
    Unavailable,
    Unattributed,
    Failed
};
const char* text(Verdict);

struct Outcome {
    Verdict verdict=Verdict::NotEligible;
    uint32_t serial=0;
    damageapply::Step step=damageapply::Step::Ready;
    uint16_t attack=0;
    float amount=0;
    float gaugeBefore=0,gaugeAfter=0;
    bool holding=false;
    bool applied() const {return verdict==Verdict::AppliedDamageInfo||verdict==Verdict::AppliedRestrain;}
};

struct Counters {
    uint64_t applied=0,failed=0,unavailable=0,unattributed=0,notAuthority=0,stale=0,badTarget=0,duplicates=0,echoes=0,guardedOff=0,notEligible=0;
    uint64_t restrainApplied=0,restrainGuarded=0,restrainHeld=0,restrainFailed=0;
};

struct Ops {
    damageapply::Ops damage;
    bool damageReady=false;
    std::string damageWhy;
    std::function<uint32_t()> creditId;
    std::function<bool(uint64_t damageComp,enemyrelay::Gauge& out)> readGauge;
    std::function<bool(uint64_t damageComp,float value)> writeGauge;
};

// Builds a DamageInfo request from a relayed native hit, validating attack admissibility, finite/clamped life amount, joint bounds (a
// joint is used only against a counted skeleton; otherwise the request carries no part) and proximity-snapped world hit point. Stamps
// the MULE serial prefix (0x5C). The caller sets noOwner/owner from the resolved attacker.
bool buildRequest(const enemyhit::Hit&,const Target&,damageapply::Request& out);

// Who a hit through the DamageInfo path is credited to: the attack context's owner and the attacker id written at P+0x20 (the MULE's
// record copies it to R+0x64). A hit this game's own player made: no owner, credit 0 (Engine::applyDamage then takes the local porter's
// id). A relayed hit: the sender's body here as the owner (0 when this game shows none) and the sender's own GameActor id when one is read
// on that body, else the game's "no actor" id 0x1fffff (game::GameActor::NoActor), the same source the record queue replay writes
// (mulehit::replay). Our bodies have no GameActor (live 2026-12-13: the path was skipped for every relayed hit), and the knowledge route
// ignores an invalid source, so the hit lands with its damage and reaction but turns the MULE on nobody. Never the local porter's id.
struct Attribution {uint64_t owner=0;uint32_t credit=0;};
Attribution attribute(uint64_t from,uint64_t self,uint64_t body,bool idRead,uint32_t id);

// Deterministic non-zero dedupe key for a relayed hit (sender + seq, or explicit event serial when given).
uint32_t relayDedupeKey(uint64_t from,uint16_t seq,uint32_t eventSerial=0);

class Engine {
public:
    explicit Engine(Ops ops={}):ops_(std::move(ops)){}
    void bind(Ops ops){ops_=std::move(ops);}
    bool damageReady() const {return ops_.damageReady;}
    const std::string& damageWhy() const {return ops_.damageWhy;}
    uint32_t credit() const {return ops_.creditId?ops_.creditId():0;}   // this game's own porter's actor id (the credit a local hit gets; lab rows compare it)

    // Attempts native DamageInfo -> OnHit apply on the authority's awake MULE. `attackerBody` is the sender's body entity here (0: no
    // owner) and `attackerId` the attacker id the game credits (0: this game's own porter, damageapply::creditId). A relayed hit passes
    // attribute()'s owner and credit (the sender's id, or NoActor), never 0.
    // `eventSerial` (0: none) is refused only when it is exactly a serial this engine has already injected (an echo by value).
    Outcome applyDamage(uint64_t from,const enemyhit::Hit&,const Target&,const Settings&,uint64_t now,uint32_t eventSerial=0,
                        uint64_t attackerBody=0,uint32_t attackerId=0);

    // Attempts restrain tie-gauge fill on the authority's awake MULE (guarded by Settings::restrainApply) and registers a bounded hold
    // when the gauge decays while full.
    Outcome applyRestrain(const enemyhit::Hit&,const Target&,const Settings&,uint64_t now);

    // Maintains decaying tie gauges for currently held members while this game stays authority and the copy stays live.
    size_t tickHolds(uint64_t now,const Settings&,const std::function<std::optional<Target>(uint64_t key)>& lookup);

    void forget(uint64_t key);
    void clear();
    size_t activeHolds() const {return holds_.size();}
    const Counters& counters() const {return c_;}
    std::string summary() const;

private:
    struct Hold {uint64_t actor=0,entity=0,damageComp=0,untilMs=0;};
    bool injectedSerial(uint32_t serial) const;
    Ops ops_;
    uint32_t serial_=0;
    std::deque<uint32_t> injected_;   // exact serials this engine stamped (bounded); an echo is matched by value, not by prefix
    std::map<uint64_t,enemyrelay::SerialSeen> dedupe_;
    std::map<uint64_t,Hold> holds_;
    Counters c_;
};

// Reads and verifies a MULE actor's target identity (entity, DSMuleDamageComponent vtable + owner entity match, actor position).
Target readTarget(const discovery::Sampler&,uint64_t key,uint64_t actor,bool mine,bool live,uint8_t condition,int jointCount=0);

// Native Windows Ops (pin-checked via damageapply::nativeOps; fails closed with damageReady=false elsewhere or on mismatch).
Ops nativeOps(discovery::Sampler&);

}  // namespace mod::enemyhitapply
