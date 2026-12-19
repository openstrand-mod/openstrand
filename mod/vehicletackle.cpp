#include "vehicletackle.h"
#include "image.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <deque>
#include <mutex>
#include <sstream>
#ifdef _WIN32
#include "safecopy.h"
#endif

namespace mod::vehicletackle {
namespace {
template <class T>
bool readVal(const samdamage::Reader& r, uint64_t at, T& out) {
    return r && r(at, &out, sizeof out);
}
bool finite3(const std::array<double, 3>& p) {
    return std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]);
}
double dist3(const std::array<double, 3>& a, const std::array<double, 3>& b) {
    if (!finite3(a) || !finite3(b)) return -1.0;
    const double dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
bool hostileAllowed(bool hostileOn, const hostiledmg::Facts& f) {
    return hostileOn && f.optedIn && f.hostileRun && f.running && f.inWorld && !f.down;
}
}  // namespace

const char* pathName(Path p) {
    switch (p) {
        case Path::None: return "none";
        case Path::Direct: return "direct";
        case Path::Bracket: return "bracket";
    }
    return "none";
}

Path choosePath(uint8_t kind, bool, bool directOk, bool bracketOk, int forced) {
    if (kind == 0) return Path::None;
    if (forced == 1) return directOk ? Path::Direct : Path::None;
    if (forced == 2) return bracketOk ? Path::Bracket : Path::None;
    if (directOk) return Path::Direct;
    if (bracketOk) return Path::Bracket;
    return Path::None;
}

uint16_t attackForPath(Path p, bool hasMuleSlot) {
    if (p == Path::None) return 0;
#ifdef MUTANT_VEHICLETACKLE_MULE_ATTACK_SWAPPED
    if (p == Path::Direct && hasMuleSlot) return hostiledmg::AttackTacklePlayer;
    return hostiledmg::AttackTackleMule;
#else
    if (p == Path::Direct && hasMuleSlot) return hostiledmg::AttackTackleMule;
    return hostiledmg::AttackTacklePlayer;
#endif
}

float bracketSpeed(float speedKmh) {
    if (!std::isfinite(speedKmh)) return -1.0f;
#ifdef MUTANT_VEHICLETACKLE_LETHAL_UNCAPPED
    return -1.0f;
#else
    return speedKmh > float(LethalSpeedKmh) ? BracketCapKmh : -1.0f;
#endif
}

const char* bracketAbortName(BracketAbort a) {
    switch (a) {
        case BracketAbort::None: return "ready";
        case BracketAbort::ReleaseBuild: return "release_build";
        case BracketAbort::OptInOff: return "opt_in_off";
        case BracketAbort::NotGameThread: return "not_game_thread";
        case BracketAbort::NotPinned: return "not_pinned";
        case BracketAbort::AlreadyUsed: return "already_used";
        case BracketAbort::NotTracked: return "not_tracked";
        case BracketAbort::NotRemoteDriven: return "not_remote_driven";
        case BracketAbort::TackleFlagOff: return "tackle_flag_off";
        case BracketAbort::Unreadable: return "unreadable";
        case BracketAbort::Slow: return "slow";
        case BracketAbort::NoPlayerSlot: return "no_player_slot";
    }
    return "unknown";
}

BracketEmitPlan planBracketEmit(const BracketEmitInput& in) {
    BracketEmitPlan p;
#ifndef MUTANT_VEHICLETACKLE_BRACKET_UNGATED
    if (in.releaseBuild) { p.abort = BracketAbort::ReleaseBuild; return p; }
    if (!in.labEnabled) { p.abort = BracketAbort::OptInOff; return p; }
    if (!in.gameThread) { p.abort = BracketAbort::NotGameThread; return p; }
    if (!in.pinned) { p.abort = BracketAbort::NotPinned; return p; }
#endif
#ifndef MUTANT_VEHICLETACKLE_BRACKET_REPEAT
    if (in.alreadyUsed) { p.abort = BracketAbort::AlreadyUsed; return p; }
#endif
#ifndef MUTANT_VEHICLETACKLE_BRACKET_UNGATED
    if (!in.tracked) { p.abort = BracketAbort::NotTracked; return p; }
    if (!in.remoteDriven) { p.abort = BracketAbort::NotRemoteDriven; return p; }
    if (in.tackleFlagBlocked) { p.abort = BracketAbort::TackleFlagOff; return p; }
    if (!in.rideStateKnown || !in.speedKnown) { p.abort = BracketAbort::Unreadable; return p; }
    if (!std::isfinite(in.speedKmh) || !(in.speedKmh > MinSpeedKmh) || in.speedKmh > MaxReasonableSpeedKmh) {
        p.abort = BracketAbort::Slow;
        return p;
    }
    if (!in.playerSlotReady) { p.abort = BracketAbort::NoPlayerSlot; return p; }
#endif
    p.allow = true;
    p.abort = BracketAbort::None;
    p.writeSpeed = in.speedKmh > LethalSpeedKmh;
    p.speedWrite = BracketCapKmh;
    p.rideWrite = RideStateBracket;
    return p;
}

LabCommand parseLabCommand(const std::string& line, const std::string& stamp) {
    LabCommand c;
    std::istringstream in(line);
    std::string word, sub, a, b, extra;
    if (!(in >> word >> sub) || word != "vehicletackle") return c;
    if (!(in >> a)) a.clear();
    if (!(in >> b)) b.clear();
    if (in >> extra) return c;
    auto isStamp = [&](const std::string& s) { return s.empty() || (!stamp.empty() && s == stamp); };
    if (sub == "status" || sub == "reset") {
        if (!a.empty() && !b.empty()) return c;
        if (!isStamp(a) || !isStamp(b)) return c;
        c.ok = true;
        c.kind = sub == "status" ? LabCommandKind::Status : LabCommandKind::Reset;
        return c;
    }
    if (sub != "arm" && sub != "fire") return c;
    if (a.empty() || a.size() > 20 || a.find_first_not_of("0123456789") != std::string::npos || !isStamp(b)) return c;
    try {
        const auto id = std::stoull(a);
        if (!id) return c;
        c.vehicleId = id;
    } catch (...) {
        return c;
    }
    c.ok = true;
    c.kind = sub == "arm" ? LabCommandKind::Arm : LabCommandKind::Fire;
    return c;
}

const char* acceptanceStateName(AcceptanceState s) {
    switch (s) {
        case AcceptanceState::Off: return "off";
        case AcceptanceState::Armed: return "armed";
        case AcceptanceState::Seen: return "seen";
        case AcceptanceState::Refused: return "refused";
    }
    return "unknown";
}

const char* acceptanceRefusalName(AcceptanceRefusal r) {
    switch (r) {
        case AcceptanceRefusal::None: return "ready";
        case AcceptanceRefusal::Disabled: return "disabled";
        case AcceptanceRefusal::NotGameThread: return "not_game_thread";
        case AcceptanceRefusal::NotPinned: return "not_pinned";
        case AcceptanceRefusal::Offline: return "offline";
        case AcceptanceRefusal::NoPorter: return "no_porter";
        case AcceptanceRefusal::NoVehicle: return "no_vehicle";
        case AcceptanceRefusal::NotTracked: return "not_tracked";
        case AcceptanceRefusal::NotRemoteDriven: return "not_remote_driven";
        case AcceptanceRefusal::AlreadyArmed: return "already_armed";
        case AcceptanceRefusal::AlreadySeen: return "already_seen";
    }
    return "unknown";
}

std::array<double, 3> sphereCentre(const std::array<double, 3>& pos, const std::array<float, 9>& rows,
                                   const std::array<float, 3>& localOffset, float signedSpeed) {
    const double lx = localOffset[0];
#ifdef MUTANT_VEHICLETACKLE_REVERSE_SIGN
    const double ly = localOffset[1];
    (void)signedSpeed;
#else
    const double ly = signedSpeed < 0.0f ? -double(localOffset[1]) : double(localOffset[1]);
#endif
    const double lz = localOffset[2];
    return {
        pos[0] + lx * rows[0] + ly * rows[3] + lz * rows[6],
        pos[1] + lx * rows[1] + ly * rows[4] + lz * rows[7],
        pos[2] + lx * rows[2] + ly * rows[5] + lz * rows[8],
    };
}

std::array<double, 3> crashSphere(const std::array<double, 3>& samRoot, const std::array<double, 3>& vehiclePos) {
    double sc[3]{};
    const double root[3] = {samRoot[0], samRoot[1], samRoot[2]};
    hostiledmg::samCentre(root, sc);
    double dx = vehiclePos[0] - sc[0];
    double dy = vehiclePos[1] - sc[1];
    const double len = std::hypot(dx, dy);
    if (len > 1e-6) {
        dx = dx / len * CrashSphereBackM;
        dy = dy / len * CrashSphereBackM;
    } else {
        dx = 0.0;
        dy = 0.0;
    }
    return {sc[0] + dx, sc[1] + dy, sc[2]};
}

const char* blockName(Block b) {
    switch (b) {
        case Block::Ok: return "ok";
        case Block::Off: return "off";
        case Block::HostileOff: return "hostile_off";
        case Block::NoVehicle: return "no_vehicle";
        case Block::NotDriven: return "not_driven";
        case Block::NoLocal: return "no_local";
        case Block::Asleep: return "asleep";
        case Block::NotOnFoot: return "not_on_foot";
        case Block::Carried: return "carried";
        case Block::GameState: return "game_state";
        case Block::TooFar: return "too_far";
        case Block::Slow: return "slow";
        case Block::HoldOff: return "hold_off";
        case Block::NotNear: return "not_near";
        case Block::NoPath: return "no_path";
        case Block::NotGameThread: return "not_game_thread";
        case Block::Offline: return "offline";
        case Block::InvalidId: return "invalid_id";
        case Block::StaleId: return "stale_id";
        case Block::SafeZone: return "safe_zone";
        case Block::TackleFlagOff: return "tackle_flag_off";
    }
    return "unknown";
}

Block gate(const GateIn& in) {
    if (!in.featureOn) return Block::Off;
#ifndef MUTANT_VEHICLETACKLE_HOSTILE_IGNORED
    if (!in.hostileOn) return Block::HostileOff;
#endif
    if (!in.haveVehicle) return Block::NoVehicle;
    if (!in.remoteDriven) return Block::NotDriven;
    if (!in.localOk) return Block::NoLocal;
    if (!in.localAwake) return Block::Asleep;
    if (!in.localOnFoot) return Block::NotOnFoot;
#ifndef MUTANT_VEHICLETACKLE_CARRIED_ALLOWED
    if (in.carried) return Block::Carried;
#endif
    if (in.gameBlocked) return Block::GameState;
#ifndef MUTANT_VEHICLETACKLE_RANGE_GATE
    if (!std::isfinite(in.distM) || !(in.distM >= 0.0) || in.distM > MaxRangeM) return Block::TooFar;
#endif
#ifndef MUTANT_VEHICLETACKLE_SPEED_GATE
    if (!std::isfinite(in.speedKmh) || !(in.speedKmh > MinSpeedKmh) || in.speedKmh > MaxReasonableSpeedKmh) return Block::Slow;
#endif
#ifndef MUTANT_VEHICLETACKLE_HOLDOFF_IGNORED
    if (!std::isfinite(in.nowMs) || !std::isfinite(in.holdOffUntilMs) || in.nowMs < in.holdOffUntilMs) return Block::HoldOff;
#endif
    if (in.path == Path::None) return Block::NoPath;
    if (!std::isfinite(in.sphereRadiusM) || in.sphereRadiusM < 0.0) return Block::NotNear;
    const double maxSphereDist = in.sphereRadiusM + (in.path == Path::Direct ? NearSphereMarginM : 0.0);
    if (!std::isfinite(in.samToSphereM) || !(in.samToSphereM >= 0.0) || in.samToSphereM > maxSphereDist) return Block::NotNear;
    return Block::Ok;
}

void VehicleLimiter::called(double nowMs) {
    if (!std::isfinite(nowMs)) return;
    if (!inPass) {
        inPass = true;
        passStartMs = nowMs;
        callsThisPass = 0;
        ++passes;
    }
    lastCallMs = nowMs;
    ++callsThisPass;
}

void VehicleLimiter::hitSeen(double nowMs) {
    if (!std::isfinite(nowMs)) return;
    inPass = false;
    callsThisPass = 0;
    holdUntilMs = nowMs + HoldOffMs;
    ++hits;
}

bool VehicleLimiter::expire(double nowMs) {
    if (!inPass || !std::isfinite(nowMs)) return false;
    if (nowMs >= lastCallMs && nowMs - lastCallMs <= PassIdleMs) return false;
    inPass = false;
    callsThisPass = 0;
    return true;
}

double LimiterTable::holdOffUntil(uint64_t vehicleId) const {
    if (vehicleId == 0) return 0.0;
    auto it = entries_.find(vehicleId);
    return it == entries_.end() ? 0.0 : it->second.holdUntilMs;
}

VehicleLimiter& LimiterTable::getOrCreate(uint64_t vehicleId, double nowMs) {
    auto it = entries_.find(vehicleId);
    if (it != entries_.end()) return it->second;
    if (entries_.size() >= MaxTrackedVehicles) {
        // Evict oldest inactive entry (or oldest overall).
        auto victim = entries_.begin();
        for (auto cur = entries_.begin(); cur != entries_.end(); ++cur) {
            if (!cur->second.inPass && cur->second.holdUntilMs <= nowMs) {
                victim = cur;
                break;
            }
            if (cur->second.lastCallMs < victim->second.lastCallMs) victim = cur;
        }
        entries_.erase(victim);
    }
    return entries_[vehicleId];
}

bool LimiterTable::called(uint64_t vehicleId, double nowMs) {
#ifndef MUTANT_VEHICLETACKLE_ZERO_ID_ALLOWED
    if (vehicleId == 0) return false;
#endif
    if (!std::isfinite(nowMs)) return false;
    getOrCreate(vehicleId, nowMs).called(nowMs);
    return true;
}

bool LimiterTable::hitSeen(uint64_t vehicleId, double nowMs) {
#ifndef MUTANT_VEHICLETACKLE_ZERO_ID_ALLOWED
    if (vehicleId == 0) return false;
#endif
    if (!std::isfinite(nowMs)) return false;
    getOrCreate(vehicleId, nowMs).hitSeen(nowMs);
    return true;
}

void LimiterTable::expireAll(double nowMs) {
    if (!std::isfinite(nowMs)) return;
    for (auto& [id, lim] : entries_) lim.expire(nowMs);
}

void LimiterTable::remove(uint64_t vehicleId) {
    if (vehicleId == 0) return;
    entries_.erase(vehicleId);
}

const VehicleLimiter* LimiterTable::find(uint64_t vehicleId) const {
    if (vehicleId == 0) return nullptr;
    auto it = entries_.find(vehicleId);
    return it == entries_.end() ? nullptr : &it->second;
}

VehicleSnapshot readVehicle(const samdamage::Reader& r, mod::ImageBase base, uint64_t entity, uint8_t kind) {
    VehicleSnapshot snap;
    if (!r || !base || !entity) return snap;
    const uint64_t wantVt = kind == ds::Motorbike ? base + game::DSVehicleMotorbike::Vtable
                          : kind == ds::Truck     ? base + game::DSVehicleTruck::Vtable
                                                  : 0;
    uint64_t vt = 0;
    if (!wantVt || !readVal(r, entity, vt) || vt != wantVt) return snap;
    if (!readVal(r, entity + OffVehicleFlags, snap.flags560)) return snap;
    if (!readVal(r, entity + OffVehicleDriverId, snap.driverId)) return snap;
    if (!readVal(r, entity + OffVehicleRideState, snap.rideState)) return snap;
    snap.tackleFlagBlocked = (snap.flags560 & FlagTackleDisabled) != 0;
    snap.unmannedOrNpc = snap.driverId == game::GameActor::NoActor;
    if (readVal(r, entity + OffVehiclePhysics, snap.physicsPtr) && snap.physicsPtr) {
        float sp = 0.0f;
        if (readVal(r, snap.physicsPtr + OffPhysicsSpeedKmh, sp) && std::isfinite(sp) &&
            std::fabs(sp) <= float(MaxReasonableSpeedKmh)) {
            snap.havePhysicsSpeed = true;
            snap.physicsSpeedKmh = sp;
        }
    }
    uint64_t muleSlot = 0, playerSlot = 0;
    if (readVal(r, entity + OffSlotMule, muleSlot)) snap.slotMuleNonZero = muleSlot != 0;
    if (readVal(r, entity + OffSlotPlayer, playerSlot)) snap.slotPlayerNonZero = playerSlot != 0;
    snap.valid = true;
    return snap;
}

bool Coordinator::isStale(const TrackedVehicle& tv, double nowMs) const {
    if (!std::isfinite(nowMs) || !std::isfinite(tv.updatedAtMs)) return true;
    return nowMs < tv.updatedAtMs || (nowMs - tv.updatedAtMs) > StaleVehicleMs;
}

void Coordinator::resetAll() {
    tracked_.clear();
    limiters_.clear();
    budget_.reset();
    acceptance_ = Acceptance{};
    ++worldEpoch_;
    ++stats_.resets;
}

AcceptanceRefusal Coordinator::armAcceptance(const AcceptanceArm& arm) {
    // A refused re-arm must not erase an arm in flight or an observation already taken.
    auto refuse = [&](AcceptanceRefusal r) {
        if (acceptance_.state != AcceptanceState::Armed && acceptance_.state != AcceptanceState::Seen)
            acceptance_.state = AcceptanceState::Refused;
        ++stats_.acceptRefused;
        return r;
    };
    if (!arm.enabled) return refuse(AcceptanceRefusal::Disabled);
    if (!arm.gameThread) return refuse(AcceptanceRefusal::NotGameThread);
    if (!arm.pinned) return refuse(AcceptanceRefusal::NotPinned);
    if (!arm.online) return refuse(AcceptanceRefusal::Offline);
    if (!arm.porterEntity) return refuse(AcceptanceRefusal::NoPorter);
    if (!arm.vehicleId || !arm.vehicleEntity) return refuse(AcceptanceRefusal::NoVehicle);
    if (!arm.tracked) return refuse(AcceptanceRefusal::NotTracked);
    if (!arm.remoteDriven) return refuse(AcceptanceRefusal::NotRemoteDriven);
#ifndef MUTANT_VEHICLETACKLE_ACCEPT_REPEAT
    if (acceptance_.state == AcceptanceState::Armed) return refuse(AcceptanceRefusal::AlreadyArmed);
    if (acceptance_.state == AcceptanceState::Seen) return refuse(AcceptanceRefusal::AlreadySeen);
#endif
    acceptance_ = Acceptance{};
    acceptance_.state = AcceptanceState::Armed;
    acceptance_.arm = arm;
    ++stats_.acceptArmed;
    return AcceptanceRefusal::None;
}

void Coordinator::disarmAcceptance() {
    acceptance_ = Acceptance{};
}

void Coordinator::observeAcceptance(const samdamage::View& v, uint64_t matchedVehicleId, const samdamage::Result& res) {
    if (acceptance_.state != AcceptanceState::Armed) return;
    if (!matchedVehicleId || matchedVehicleId != acceptance_.arm.vehicleId) return;
#ifndef MUTANT_VEHICLETACKLE_ACCEPT_UNGATED
    // A proof needs a readable message: an unreadable view cannot establish the attacker/ref/amount fields.
    if (!v.readable) return;
#endif
    AcceptanceObservation obs;
    obs.seen = true;
    obs.sam = v.sam;
    obs.attacker = v.attacker;
    obs.ref = v.ref;
    obs.ctx = v.ctx;
    obs.vehicleId = acceptance_.arm.vehicleId;
    obs.vehicleEntity = acceptance_.arm.vehicleEntity;
    obs.expectedAttack = acceptance_.arm.expectedAttack;
    obs.amount = v.amount;
    obs.appliedAmount = res.amount;
    obs.hit[0] = v.hit[0];
    obs.hit[1] = v.hit[1];
    obs.hit[2] = v.hit[2];
    obs.readable = v.readable;
    obs.capped = res.verdict == samdamage::Verdict::keep && res.amount >= 0.0f && res.amount < v.amount;
    obs.verdict = res.verdict;
    acceptance_.obs = obs;
    acceptance_.state = AcceptanceState::Seen;
    acceptance_.report = true;
    ++stats_.acceptSeen;
}

AcceptanceObservation Coordinator::takeAcceptance() {
    if (!acceptance_.report) return {};
    acceptance_.report = false;
    return acceptance_.obs;
}

bool Coordinator::setWorld(uint64_t porterEntity, bool online, double nowMs) {
    (void)nowMs;
    // An arm belongs to one live world and one local porter; lose either and it is gone.
    if (!online || !porterEntity) acceptance_ = Acceptance{};
    const bool changed = (!online && online_) || (porterEntity != porterEntity_) || (!porterEntity && !tracked_.empty());
    online_ = online;
    porterEntity_ = porterEntity;
    if (!online || !porterEntity || changed) {
#ifndef MUTANT_VEHICLETACKLE_WORLD_NO_CLEAR
        if (!tracked_.empty() || limiters_.size() > 0 || changed) resetAll();
#endif
        return changed;
    }
    return false;
}

bool Coordinator::syncVehicle(uint64_t vehicleId, uint64_t entity, uint8_t kind, bool remoteDriven, bool hasMuleSlot, double nowMs) {
#ifndef MUTANT_VEHICLETACKLE_ZERO_ID_ALLOWED
    if (vehicleId == 0) {
        ++stats_.invalidRefused;
        return false;
    }
#endif
    if (entity == 0 || (kind != ds::Motorbike && kind != ds::Truck) || !std::isfinite(nowMs)) {
        ++stats_.invalidRefused;
        return false;
    }
    // Clear any other vehicleId previously bound to the same entity pointer (recycled/reassigned entity ownership).
    for (auto it = tracked_.begin(); it != tracked_.end();) {
        if (it->first != vehicleId && it->second.entity == entity) {
            const uint64_t oldId = it->first;
            it = tracked_.erase(it);
#ifndef MUTANT_VEHICLETACKLE_OWNERSHIP_NO_CLEAR
            limiters_.remove(oldId);
            ++stats_.ownershipClears;
#else
            (void)oldId;
#endif
        } else {
            ++it;
        }
    }
    auto existing = tracked_.find(vehicleId);
    if (existing != tracked_.end()) {
        if (existing->second.entity != entity || existing->second.kind != kind) {
#ifndef MUTANT_VEHICLETACKLE_OWNERSHIP_NO_CLEAR
            limiters_.remove(vehicleId);
            ++stats_.ownershipClears;
#endif
            existing->second.entity = entity;
            existing->second.kind = kind;
            existing->second.generation = nextGeneration_++;
        }
        existing->second.remoteDriven = remoteDriven;
        existing->second.hasMuleSlot = hasMuleSlot;
        existing->second.updatedAtMs = nowMs;
        return true;
    }
    if (tracked_.size() >= MaxTrackedVehicles) {
        auto victim = tracked_.begin();
        for (auto cur = tracked_.begin(); cur != tracked_.end(); ++cur) {
            if (isStale(cur->second, nowMs) || cur->second.updatedAtMs < victim->second.updatedAtMs) {
                victim = cur;
                if (isStale(cur->second, nowMs)) break;
            }
        }
        limiters_.remove(victim->first);
        tracked_.erase(victim);
    }
    TrackedVehicle tv;
    tv.vehicleId = vehicleId;
    tv.entity = entity;
    tv.kind = kind;
    tv.generation = nextGeneration_++;
    tv.updatedAtMs = nowMs;
    tv.remoteDriven = remoteDriven;
    tv.hasMuleSlot = hasMuleSlot;
    tracked_[vehicleId] = tv;
    return true;
}

void Coordinator::untrackVehicle(uint64_t vehicleId) {
    if (vehicleId == 0) return;
    const bool erased = tracked_.erase(vehicleId) > 0;
#ifndef MUTANT_VEHICLETACKLE_OWNERSHIP_NO_CLEAR
    const bool hadLim = limiters_.find(vehicleId) != nullptr;
    limiters_.remove(vehicleId);
    if (erased || hadLim) ++stats_.ownershipClears;
#else
    (void)erased;
#endif
}

void Coordinator::pruneStale(double nowMs) {
    if (!std::isfinite(nowMs)) return;
    for (auto it = tracked_.begin(); it != tracked_.end();) {
        if (isStale(it->second, nowMs)) {
            const uint64_t id = it->first;
            it = tracked_.erase(it);
            limiters_.remove(id);
            ++stats_.stalePruned;
        } else {
            ++it;
        }
    }
    limiters_.expireAll(nowMs);
}

const TrackedVehicle* Coordinator::findTracked(uint64_t vehicleId) const {
    if (vehicleId == 0) return nullptr;
    auto it = tracked_.find(vehicleId);
    return it == tracked_.end() ? nullptr : &it->second;
}

const TrackedVehicle* Coordinator::matchEntity(uint64_t entity, double nowMs) const {
    if (entity == 0) return nullptr;
    for (const auto& [id, tv] : tracked_) {
        if (tv.entity != entity || !tv.remoteDriven) continue;
#ifndef MUTANT_VEHICLETACKLE_STALE_ID_ALLOWED
        if (isStale(tv, nowMs)) continue;
#else
        (void)nowMs;
#endif
        return &tv;
    }
    return nullptr;
}

EvalOut Coordinator::evaluate(const EvalIn& in, const EmitFn& emit) {
    EvalOut out;
    ++stats_.evaluated;
    auto finish = [&](Block b) -> EvalOut {
        out.block = b;
        stats_.lastBlock = b;
        return out;
    };
#ifndef MUTANT_VEHICLETACKLE_THREAD_GATE
    if (!in.gameThread) return finish(Block::NotGameThread);
#endif
#ifndef MUTANT_VEHICLETACKLE_SESSION_GATE
    if (!in.online || !online_) return finish(Block::Offline);
#endif
    if (!in.featureOn) return finish(Block::Off);
    if (!in.porterEntity || in.porterEntity != porterEntity_) {
        ++stats_.staleRefused;
        return finish(Block::StaleId);
    }
#ifndef MUTANT_VEHICLETACKLE_HOSTILE_IGNORED
    if (!hostileAllowed(in.hostileOn, in.facts)) return finish(Block::HostileOff);
#endif
#ifndef MUTANT_VEHICLETACKLE_SAFEZONE_IGNORED
    if (in.facts.safeZone) return finish(Block::SafeZone);
#endif
#ifndef MUTANT_VEHICLETACKLE_ZERO_ID_ALLOWED
    if (in.vehicleId == 0 || in.entity == 0) {
        ++stats_.invalidRefused;
        return finish(Block::InvalidId);
    }
#endif
    const TrackedVehicle* tv = findTracked(in.vehicleId);
#ifndef MUTANT_VEHICLETACKLE_STALE_ID_ALLOWED
    if (!tv || tv->entity != in.entity || isStale(*tv, in.nowMs)) {
        ++stats_.staleRefused;
        return finish(Block::StaleId);
    }
#else
    if (!tv) {
        ++stats_.staleRefused;
        return finish(Block::StaleId);
    }
#endif
    if (in.tackleFlagBlocked) return finish(Block::TackleFlagOff);

    const double d = dist3(in.samRoot, in.vehiclePos);
    out.distM = d;
    const auto sphereWorld = in.useCrashSphere
        ? crashSphere(in.samRoot, in.vehiclePos)
        : sphereCentre(in.vehiclePos, in.vehicleRows, in.sphereLocalOffset, in.signedSpeedKmh);
    double sc[3]{};
    const double root[3] = {in.samRoot[0], in.samRoot[1], in.samRoot[2]};
    hostiledmg::samCentre(root, sc);
    const std::array<double, 3> samC{sc[0], sc[1], sc[2]};
    out.samToSphereM = dist3(samC, sphereWorld);

    const bool directOk = in.directAdapterVerified;
    const bool bracketOk = in.bracketAdapterVerified;
    const Path p = choosePath(in.kind, in.hasMuleSlot, directOk, bracketOk, in.forcedPath);
    out.path = p;

    GateIn g;
    g.featureOn = in.featureOn;
    g.hostileOn = hostileAllowed(in.hostileOn, in.facts) && !in.facts.safeZone;
    g.haveVehicle = true;
    g.remoteDriven = tv->remoteDriven;
    g.localOk = in.localOk && finite3(in.samRoot) && finite3(in.vehiclePos);
    g.localAwake = !in.facts.down;
    g.localOnFoot = in.localOnFoot;
    g.carried = in.carried;
    g.gameBlocked = in.gameBlocked;
    g.distM = d;
    g.speedKmh = in.speedKmh;
    g.nowMs = in.nowMs;
    g.holdOffUntilMs = limiters_.holdOffUntil(in.vehicleId);
    g.samToSphereM = out.samToSphereM;
    g.sphereRadiusM = in.sphereRadiusM;
    g.path = p;

    const Block b = gate(g);
    if (b == Block::NoPath) {
        // Dry-run telemetry: check whether every gameplay/hostile/limiter gate would pass once a native adapter is verified.
        GateIn dry = g;
        dry.path = choosePath(in.kind, in.hasMuleSlot, true, false, in.forcedPath);
        if (gate(dry) == Block::Ok) {
            out.wouldEmit = true;
            ++stats_.wouldEmit;
        }
        return finish(b);
    }
    if (b != Block::Ok) return finish(b);

    out.wouldEmit = true;
    ++stats_.wouldEmit;
    if (!emit) return finish(Block::NoPath);

    EmitRequest req;
    req.vehicleId = in.vehicleId;
    req.entity = in.entity;
    req.path = p;
    req.attack = attackForPath(p, in.hasMuleSlot);
    req.hitAmount = HitAmount;
    req.bracketCapKmh = p == Path::Bracket ? bracketSpeed(float(in.speedKmh)) : -1.0f;
    req.sphereWorld = sphereWorld;
    req.sphereRadiusM = in.sphereRadiusM;
    if (emit(req)) {
        limiters_.called(in.vehicleId, in.nowMs);
        out.emitted = true;
        ++stats_.emitted;
    }
    return finish(Block::Ok);
}

samdamage::Result Coordinator::decideSamDamage(const samdamage::View& v, const SamContext& ctx, uint64_t* matchedVehicleId) {
    if (matchedVehicleId) *matchedVehicleId = 0;
    ++stats_.samSeen;
    samdamage::Result keep;
    samdamage::Result drop;
    drop.verdict = samdamage::Verdict::drop;

    uint64_t matchedId = 0;
    // One exit for the acceptance observer: it sees the same result the filter returns and never changes it.
    auto finish = [&](samdamage::Result res) {
        observeAcceptance(v, matchedId, res);
        return res;
    };

    const bool localMatch = ctx.online && ctx.porterEntity != 0 && v.sam == ctx.porterEntity;
    const TrackedVehicle* tv = localMatch ? matchEntity(v.attacker, ctx.nowMs) : nullptr;
    if (!tv) {
        if (matchedVehicleId) *matchedVehicleId = 0;
#ifdef MUTANT_VEHICLETACKLE_OWN_DAMAGE_DROPPED
        ++stats_.samDropped;
        return finish(drop);
#else
        ++stats_.samKeptOwn;
        return finish(keep);
#endif
    }

    matchedId = tv->vehicleId;
    if (matchedVehicleId) *matchedVehicleId = matchedId;
    ++stats_.samMatched;

#ifndef MUTANT_VEHICLETACKLE_UNREAD_ALLOWED
    if (!v.readable) {
        ++stats_.samDropped;
        return finish(drop);
    }
#endif

#ifndef MUTANT_VEHICLETACKLE_SAM_HOLDOFF_IGNORED
    if (!std::isfinite(ctx.nowMs) || ctx.nowMs < limiters_.holdOffUntil(tv->vehicleId)) {
        ++stats_.samHoldOffDropped;
        ++stats_.samDropped;
        return finish(drop);
    }
#endif

    hostiledmg::In h;
    h.replay = true;
    h.hostileOn = ctx.hostileOn;
    h.facts = ctx.facts;
    h.amount = v.amount;
    double sc[3]{};
    if (ctx.haveSam) hostiledmg::samCentre(ctx.samRoot, sc);
    h.onSam = ctx.haveSam && hostiledmg::hitIsSams(v.hit, sc);

    const auto dec = hostiledmg::decide(h, budget_, ctx.nowMs);
    if (dec.verdict == hostiledmg::Verdict::cap) {
        limiters_.hitSeen(tv->vehicleId, ctx.nowMs);
        ++stats_.samCapped;
        samdamage::Result capped;
        capped.verdict = samdamage::Verdict::keep;
        capped.amount = dec.amount;
        return finish(capped);
    }
    if (dec.verdict == hostiledmg::Verdict::keep) {
        ++stats_.samKeptOwn;
        return finish(keep);
    }
    ++stats_.samDropped;
    return finish(drop);
}

codepins::Table pins() {
    return {
        {"vehicle_tackle_emit", EmitRva,
         {0x40, 0x55, 0x53, 0x48, 0x8d, 0x6c, 0x24, 0x88, 0x48, 0x81, 0xec, 0x78, 0x01, 0x00, 0x00, 0x48, 0x8b, 0x05},
         {{"xbox", {0x40, 0x55, 0x53, 0x48, 0x8d, 0xac, 0x24, 0xd8, 0xfe, 0xff, 0xff, 0x48, 0x81, 0xec, 0x28, 0x02, 0x00, 0x00}}}},
        {"attack_sphere_query", SphereQueryRva,
         {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8d, 0xac, 0x24, 0xc8, 0xf4, 0xff, 0xff, 0x48},
         {{"xbox", {0x48, 0x8b, 0xc4, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x57, 0x48, 0x8d, 0xa8, 0xd8, 0xf5}}}},
        // The only caller and its single-argument call, the attack-event forwarder the emitter uses, and the
        // game-thread message handler that reaches the caller. Together they pin the resolved caller/lock facts.
        // The Xbox app's build (its own bytes per row): the same emitter (only RCX, the same vehicle fields and slots
        // +0x9e0/+0xa00, a bigger frame with a stack cookie, an extra global gate), the same caller and thunk; there the
        // emitter calls the query directly and the forwarder takes the attack context itself (its callers do the
        // [ev+0x38]-0x20 step). The mod calls only the emitter, with only RCX, on both builds.
        {"vehicle_tackle_emit_caller", EmitCallerRva,
         {0x40, 0x53, 0x57, 0x48, 0x81, 0xec, 0x08, 0x01, 0x00, 0x00, 0x48, 0x8b, 0x05, -1, -1, -1},
         {{"xbox", {0x40, 0x53, 0x57, 0x48, 0x81, 0xec, 0xf8, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x05, -1, -1, -1}}}},
        {"vehicle_tackle_emit_call_site", EmitCallSiteRva, {0xe8, 0x0d, 0x17, 0x01, 0x00}},  // call 0x2f8abf0
        {"attack_sphere_deliver", SphereDeliverRva,
         {0x4c, 0x8b, 0xdc, 0x48, 0x81, 0xec, 0x98, 0x00, 0x00, 0x00, 0x4c, 0x8b, 0x41, 0x38, 0x45, 0x33},
         {{"xbox", {0x4c, 0x8b, 0xdc, 0x48, 0x81, 0xec, 0x98, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x84, 0x24, 0xc8, 0x00}}}},
        {"vehicle_entity_on_msg_entity_update", UpdateHandlerThunkRva, {0xe9, 0xab, 0x06, 0xfd, 0xff}},  // jmp 0x2f78dc0
    };
}

std::string verify(const discovery::Sampler& s) {
#ifdef MUTANT_VEHICLETACKLE_PINS_UNCHECKED
    (void)s;
    return "";
#else
    return codepins::check(s, pins());
#endif
}

bool invokeBracketEmitOnce(const discovery::Sampler& s, uint64_t vehicleEntity, const BracketEmitPlan& plan, std::string& why) {
#if defined(_WIN32) && !defined(COOP_RELEASE)
    if (!plan.allow) { why = bracketAbortName(plan.abort); return false; }
    if (!s.base || !vehicleEntity) { why = "no pinned image or vehicle entity"; return false; }
    uint32_t savedRide = 0;
    if (!s.read(vehicleEntity + OffVehicleRideState, &savedRide, sizeof savedRide)) {
        why = "ride state unreadable";
        return false;
    }
    volatile uint32_t* ride = reinterpret_cast<volatile uint32_t*>(vehicleEntity + OffVehicleRideState);
    float* speed = nullptr;
    float savedSpeed = 0.0f;
    if (plan.writeSpeed) {
        uint64_t physics = 0;
        if (!s.read(vehicleEntity + OffVehiclePhysics, &physics, sizeof physics) || !physics) {
            why = "physics pointer unreadable";
            return false;
        }
        if (!s.read(physics + OffPhysicsSpeedKmh, &savedSpeed, sizeof savedSpeed)) {
            why = "physics speed unreadable";
            return false;
        }
        speed = reinterpret_cast<float*>(physics + OffPhysicsSpeedKmh);
    }
    // No game-thread lock covers the emitter; the game's own caller runs in VehicleEntity::OnMsgEntityUpdate and this
    // call is made from our game-thread tick. The two temporary fields are visible only to game-thread readers during
    // the call and are restored immediately afterwards.
    *ride = plan.rideWrite;
    if (speed) *speed = plan.speedWrite;
    using Fn = void (*)(uint64_t);
    reinterpret_cast<Fn>(s.base + EmitRva)(vehicleEntity);
    if (speed) *speed = savedSpeed;
    *ride = savedRide;
    return true;
#else
    (void)s;
    (void)vehicleEntity;
    (void)plan;
    why = "bracket emit needs a Windows lab build";
    return false;
#endif
}

bool nativeEmitReady() { return false; }

bool nativeAbiResolved() { return true; }

bool nativeAcceptanceProven() { return false; }

const char* nativeEmitBlockedReason() {
    return "bracket ABI resolved (0x2f8abf0 takes only VehicleEntity*; VehicleEntity::OnMsgEntityUpdate 0x2f78dc0 on the "
           "game thread at 0x2f794de is the only caller and no internal lock covers it; slot +0xa00/0x158 for the "
           "ride-state-4 bracket), but direct 0x29934e0 attack-event/filter construction is unresolved and a live run has "
           "not yet proven the tackle MsgDamage (attacker == vehicle entity, ref, amount); automatic emission stays off";
}

// ---- Runtime bridge ------------------------------------------------------------------------------------------------
namespace {
std::mutex gBridgeLock;
Coordinator* gCoord = nullptr;  // never freed on Windows: a worker thread may still enter samFilter during shutdown
SamContext gSamCtx;
std::deque<ObservedDamage> gObserved;
std::atomic<bool> gSamFilterOn{false};
std::atomic<bool> gLabTelemetry{false};
std::atomic<size_t> gTrackedCount{0};

Coordinator& coordLocked() {
    if (!gCoord) gCoord = new Coordinator();
    return *gCoord;
}

#ifdef _WIN32
bool readSafe(uint64_t a, void* p, size_t n) { return safecopy::copy(p, reinterpret_cast<const void*>(a), n); }

samdamage::Result tackleSamFilter(const samdamage::View& v) {
    if (gTrackedCount.load(std::memory_order_relaxed) == 0 && !gLabTelemetry.load(std::memory_order_relaxed)) {
        return {};
    }
    std::lock_guard<std::mutex> lock(gBridgeLock);
    SamContext ctx = gSamCtx;
    ctx.nowMs = clockMs();
    if (ctx.porterEntity &&
        readSafe(ctx.porterEntity + game::Entity::Position, ctx.samRoot, sizeof ctx.samRoot) &&
        std::isfinite(ctx.samRoot[0]) && std::isfinite(ctx.samRoot[1]) && std::isfinite(ctx.samRoot[2])) {
        ctx.haveSam = true;
    }
    uint64_t matchedId = 0;
    auto& coord = coordLocked();
    const auto res = coord.decideSamDamage(v, ctx, &matchedId);
    if (gLabTelemetry.load(std::memory_order_relaxed) && (matchedId != 0 || coord.trackedCount() > 0) &&
        gObserved.size() < MaxObservedDamage) {
        ObservedDamage obs;
        obs.sam = v.sam;
        obs.attacker = v.attacker;
        obs.ref = v.ref;
        obs.ctx = v.ctx;
        obs.matchedVehicleId = matchedId;
        obs.amount = v.amount;
        obs.appliedAmount = res.amount;
        std::memcpy(obs.hit, v.hit, sizeof obs.hit);
        obs.readable = v.readable;
        obs.verdict = res.verdict;
        gObserved.push_back(obs);
    }
    return res;
}
#endif
}  // namespace

double clockMs() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

samdamage::Reader liveReader() {
#ifdef _WIN32
    return readSafe;
#else
    return {};
#endif
}

bool installSamFilter(mod::ImageBase base, std::string& why) {
#ifdef _WIN32
    if (gSamFilterOn.load(std::memory_order_acquire)) return true;
    {
        std::lock_guard<std::mutex> lock(gBridgeLock);
        (void)coordLocked();
    }
    if (!samdamage::install(base, why)) return false;
    if (!samdamage::filter(&tackleSamFilter, "vehicletackle")) {
        why = "samdamage filter table full";
        return false;
    }
    gSamFilterOn.store(true, std::memory_order_release);
    return true;
#else
    (void)base;
    why = "samdamage filter needs Windows";
    return false;
#endif
}

bool samFilterInstalled() { return gSamFilterOn.load(std::memory_order_acquire); }

void resetBridge() {
    std::lock_guard<std::mutex> lock(gBridgeLock);
    if (gCoord) gCoord->resetAll();
    gSamCtx = SamContext{};
    gObserved.clear();
    gLabTelemetry.store(false, std::memory_order_relaxed);
    gTrackedCount.store(0, std::memory_order_relaxed);
}

bool bridgeSetWorld(uint64_t porterEntity, bool online, double nowMs) {
    std::lock_guard<std::mutex> lock(gBridgeLock);
    auto& c = coordLocked();
    const bool changed = c.setWorld(porterEntity, online, nowMs);
    gTrackedCount.store(c.trackedCount(), std::memory_order_relaxed);
    return changed;
}

void bridgeSetSamContext(bool online, uint64_t porterEntity, bool hostileOn, const hostiledmg::Facts& facts, bool labTelemetry) {
    std::lock_guard<std::mutex> lock(gBridgeLock);
    gSamCtx.online = online;
    gSamCtx.porterEntity = porterEntity;
    gSamCtx.hostileOn = hostileOn;
    gSamCtx.facts = facts;
    gLabTelemetry.store(labTelemetry, std::memory_order_relaxed);
}

bool bridgeSyncVehicle(uint64_t vehicleId, uint64_t entity, uint8_t kind, bool remoteDriven, bool hasMuleSlot, double nowMs) {
    std::lock_guard<std::mutex> lock(gBridgeLock);
    auto& c = coordLocked();
    const bool ok = c.syncVehicle(vehicleId, entity, kind, remoteDriven, hasMuleSlot, nowMs);
    gTrackedCount.store(c.trackedCount(), std::memory_order_relaxed);
    return ok;
}

void bridgeUntrackVehicle(uint64_t vehicleId) {
    std::lock_guard<std::mutex> lock(gBridgeLock);
    auto& c = coordLocked();
    c.untrackVehicle(vehicleId);
    gTrackedCount.store(c.trackedCount(), std::memory_order_relaxed);
}

void bridgePruneStale(double nowMs) {
    std::lock_guard<std::mutex> lock(gBridgeLock);
    auto& c = coordLocked();
    c.pruneStale(nowMs);
    gTrackedCount.store(c.trackedCount(), std::memory_order_relaxed);
}

EvalOut bridgeEvaluate(const EvalIn& in) {
    std::lock_guard<std::mutex> lock(gBridgeLock);
    // Native emission remains disabled until 0x2f8abf0 and 0x29934e0 signatures and ownership paths are verified.
    EvalIn safe = in;
    safe.directAdapterVerified = false;
    safe.bracketAdapterVerified = false;
    return coordLocked().evaluate(safe, {});
}

std::vector<ObservedDamage> bridgeTakeObserved() {
    std::lock_guard<std::mutex> lock(gBridgeLock);
    std::vector<ObservedDamage> out(gObserved.begin(), gObserved.end());
    gObserved.clear();
    return out;
}

AcceptanceRefusal bridgeArmAcceptance(const AcceptanceArm& arm) {
    std::lock_guard<std::mutex> lock(gBridgeLock);
    return coordLocked().armAcceptance(arm);
}

void bridgeDisarmAcceptance() {
    std::lock_guard<std::mutex> lock(gBridgeLock);
    if (gCoord) gCoord->disarmAcceptance();
}

AcceptanceState bridgeAcceptanceState() {
    std::lock_guard<std::mutex> lock(gBridgeLock);
    return gCoord ? gCoord->acceptanceState() : AcceptanceState::Off;
}

AcceptanceObservation bridgeTakeAcceptance() {
    std::lock_guard<std::mutex> lock(gBridgeLock);
    return gCoord ? gCoord->takeAcceptance() : AcceptanceObservation{};
}

TrackedView bridgeFindTracked(uint64_t vehicleId) {
    std::lock_guard<std::mutex> lock(gBridgeLock);
    TrackedView out;
    if (!gCoord || !vehicleId) return out;
    if (const auto* tv = gCoord->findTracked(vehicleId)) {
        out.found = true;
        out.entity = tv->entity;
        out.kind = tv->kind;
        out.remoteDriven = tv->remoteDriven;
        out.hasMuleSlot = tv->hasMuleSlot;
    }
    return out;
}

BridgeSummary bridgeSummary() {
    std::lock_guard<std::mutex> lock(gBridgeLock);
    BridgeSummary s;
    if (gCoord) {
        s.stats = gCoord->stats();
        s.tracked = gCoord->trackedCount();
        s.limiters = gCoord->limiterCount();
        s.worldEpoch = gCoord->worldEpoch();
        s.acceptance = gCoord->acceptanceState();
    }
    s.samFilterOn = gSamFilterOn.load(std::memory_order_acquire);
    s.nativeEmitOn = nativeEmitReady();
    s.abiResolved = nativeAbiResolved();
    s.acceptanceProven = nativeAcceptanceProven();
    return s;
}

}  // namespace mod::vehicletackle
