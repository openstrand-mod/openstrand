#include "vehicletackle.h"
#include "fakexbox.h"
#include "../common/test_support.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <map>
#include <string>

namespace {
using namespace mod::vehicletackle;
using testsup::Memory;

mod::hostiledmg::Facts activeHostileFacts() {
    mod::hostiledmg::Facts f;
    f.optedIn = true;
    f.hostileRun = true;
    f.running = true;
    f.inWorld = true;
    f.down = false;
    f.safeZone = false;
    f.level = mod::hostiledmg::Level::Full;
    return f;
}

void testPathsAndSpeed() {
    assert(choosePath(2, true, true, true) == Path::Direct);
    assert(choosePath(2, true, false, true) == Path::Bracket);
    assert(choosePath(2, true, false, false) == Path::None);
    assert(choosePath(0, true, true, true) == Path::None);
    assert(choosePath(2, true, true, true, 1) == Path::Direct);
    assert(choosePath(2, true, true, true, 2) == Path::Bracket);
    assert(choosePath(2, true, false, true, 1) == Path::None);

    // Direct + mule slot -> 0x157, else 0x158 (kills VEHICLETACKLE_MULE_ATTACK_SWAPPED).
    assert(attackForPath(Path::Direct, true) == mod::hostiledmg::AttackTackleMule);
    assert(attackForPath(Path::Direct, false) == mod::hostiledmg::AttackTacklePlayer);
    assert(attackForPath(Path::Bracket, true) == mod::hostiledmg::AttackTacklePlayer);
    assert(attackForPath(Path::None, true) == 0);

    // Bracket speed caps > 30 km/h to 29.5 km/h (kills VEHICLETACKLE_LETHAL_UNCAPPED).
    assert(bracketSpeed(25.0f) < 0.0f);
    assert(bracketSpeed(30.0f) < 0.0f);
    assert(std::fabs(bracketSpeed(45.0f) - BracketCapKmh) < 1e-4f);
    assert(bracketSpeed(std::numeric_limits<float>::quiet_NaN()) < 0.0f);
    assert(bracketSpeed(std::numeric_limits<float>::infinity()) < 0.0f);

    // Automatic native emission remains disabled; the static ABI is resolved and acceptance is still unproven.
    assert(!nativeEmitReady());
    assert(nativeAbiResolved());
    assert(!nativeAcceptanceProven());
    const std::string why = nativeEmitBlockedReason();
    assert(why.find("0x2f8abf0") != std::string::npos);
    assert(why.find("0x29934e0") != std::string::npos);
    assert(why.find("bracket ABI resolved") != std::string::npos);
}

void testBracketPlan() {
    BracketEmitInput in;
    in.labEnabled = true;
    in.gameThread = true;
    in.pinned = true;
    in.tracked = true;
    in.remoteDriven = true;
    in.rideStateKnown = true;
    in.rideState = 2;
    in.speedKnown = true;
    in.speedKmh = 42.0;
    in.playerSlotReady = true;

    auto p = planBracketEmit(in);
    assert(p.allow && p.abort == BracketAbort::None);
    assert(p.writeSpeed && std::fabs(p.speedWrite - BracketCapKmh) < 1e-4f);
    assert(p.rideWrite == RideStateBracket);

    // The native emitter passes 100 (not 10000) when the temporary speed is below 30.
    in.speedKmh = 20.0;
    p = planBracketEmit(in);
    assert(p.allow && !p.writeSpeed);
    assert(p.rideWrite == RideStateBracket);

    // Every gate refuses (kills VEHICLETACKLE_BRACKET_UNGATED and VEHICLETACKLE_BRACKET_REPEAT).
    auto refuse = [&](BracketAbort want, auto mutate) {
        auto x = in;
        mutate(x);
        const auto r = planBracketEmit(x);
        assert(!r.allow && r.abort == want);
    };
    refuse(BracketAbort::ReleaseBuild, [](BracketEmitInput& x) { x.releaseBuild = true; });
    refuse(BracketAbort::OptInOff, [](BracketEmitInput& x) { x.labEnabled = false; });
    refuse(BracketAbort::NotGameThread, [](BracketEmitInput& x) { x.gameThread = false; });
    refuse(BracketAbort::NotPinned, [](BracketEmitInput& x) { x.pinned = false; });
    refuse(BracketAbort::AlreadyUsed, [](BracketEmitInput& x) { x.alreadyUsed = true; });
    refuse(BracketAbort::NotTracked, [](BracketEmitInput& x) { x.tracked = false; });
    refuse(BracketAbort::NotRemoteDriven, [](BracketEmitInput& x) { x.remoteDriven = false; });
    refuse(BracketAbort::TackleFlagOff, [](BracketEmitInput& x) { x.tackleFlagBlocked = true; });
    refuse(BracketAbort::Unreadable, [](BracketEmitInput& x) { x.rideStateKnown = false; });
    refuse(BracketAbort::Unreadable, [](BracketEmitInput& x) { x.speedKnown = false; });
    refuse(BracketAbort::Slow, [](BracketEmitInput& x) { x.speedKmh = MinSpeedKmh; });
    refuse(BracketAbort::Slow, [](BracketEmitInput& x) { x.speedKmh = std::numeric_limits<double>::quiet_NaN(); });
    refuse(BracketAbort::Slow, [](BracketEmitInput& x) { x.speedKmh = std::numeric_limits<double>::infinity(); });
    refuse(BracketAbort::NoPlayerSlot, [](BracketEmitInput& x) { x.playerSlotReady = false; });

    // No Windows lab build here: the invoker refuses instead of calling native code.
    mod::discovery::Sampler empty([](uint64_t, void*, size_t) { return false; }, 0);
    BracketEmitPlan allowed;
    allowed.allow = true;
    std::string why;
    assert(!invokeBracketEmitOnce(empty, 0, allowed, why));
    assert(!why.empty());
}

void testLabCommand() {
    const std::string stamp = "S1";
    {
        const auto c = parseLabCommand("vehicletackle arm 101 S1", stamp);
        assert(c.ok && c.kind == LabCommandKind::Arm && c.vehicleId == 101);
    }
    {
        const auto c = parseLabCommand("  vehicletackle fire 7 S1  ", stamp);
        assert(c.ok && c.kind == LabCommandKind::Fire && c.vehicleId == 7);
    }
    {
        const auto c = parseLabCommand("vehicletackle status S1", stamp);
        assert(c.ok && c.kind == LabCommandKind::Status && c.vehicleId == 0);
    }
    {
        const auto c = parseLabCommand("vehicletackle reset", stamp);
        assert(c.ok && c.kind == LabCommandKind::Reset && c.vehicleId == 0);
    }
    // Malformed commands are refused before any guard or native write is reached.
    assert(!parseLabCommand("vehicletackle", stamp).ok);
    assert(!parseLabCommand("vehicletackle nope 1 S1", stamp).ok);
    assert(!parseLabCommand("vehicletackle arm S1", stamp).ok);
    assert(!parseLabCommand("vehicletackle arm 101 X", stamp).ok);
    assert(!parseLabCommand("vehicletackle arm 0 S1", stamp).ok);
    assert(!parseLabCommand("vehicletackle arm 101 S1 extra", stamp).ok);
    assert(!parseLabCommand("vehicletackle fire 999999999999999999999 S1", stamp).ok);
    assert(!parseLabCommand("other arm 101 S1", stamp).ok);
    assert(!parseLabCommand("vehicletackle status S1 extra", stamp).ok);
}

void testSphereAndCrash() {
    std::array<double, 3> pos{10.0, 20.0, 5.0};
    // Identity basis: right=(1,0,0), forward=(0,1,0), up=(0,0,1).
    std::array<float, 9> rows{1, 0, 0, 0, 1, 0, 0, 0, 1};
    std::array<float, 3> local{0.0f, 3.0f, 1.0f};

    auto fwd = sphereCentre(pos, rows, local, 20.0f);
    assert(std::fabs(fwd[1] - 23.0) < 1e-6);

    // Reversing negates forward offset (kills VEHICLETACKLE_REVERSE_SIGN).
    auto rev = sphereCentre(pos, rows, local, -10.0f);
    assert(std::fabs(rev[1] - 17.0) < 1e-6);

    auto cs = crashSphere({0.0, 0.0, 0.0}, {10.0, 0.0, 0.0});
    assert(std::fabs(cs[0] - CrashSphereBackM) < 1e-6);
    assert(std::fabs(cs[2] - mod::hostiledmg::SamCentreUpM) < 1e-6);
}

void testGate() {
    GateIn in;
    in.featureOn = true;
    in.hostileOn = true;
    in.haveVehicle = true;
    in.remoteDriven = true;
    in.localOk = true;
    in.localAwake = true;
    in.localOnFoot = true;
    in.carried = false;
    in.gameBlocked = false;
    in.distM = 10.0;
    in.speedKmh = 22.0;
    in.nowMs = 5000.0;
    in.holdOffUntilMs = 0.0;
    in.samToSphereM = 2.5;
    in.sphereRadiusM = 1.5;
    in.path = Path::Direct;

    assert(gate(in) == Block::Ok);

    // Hostile off refused (kills VEHICLETACKLE_HOSTILE_IGNORED).
    auto nh = in;
    nh.hostileOn = false;
    assert(gate(nh) == Block::HostileOff);

    // Carried passenger refused (kills VEHICLETACKLE_CARRIED_ALLOWED).
    auto car = in;
    car.carried = true;
    assert(gate(car) == Block::Carried);

    // > 50 m refused (kills VEHICLETACKLE_RANGE_GATE).
    auto far = in;
    far.distM = 51.0;
    assert(gate(far) == Block::TooFar);

    // <= 15 km/h or non-finite refused (kills VEHICLETACKLE_SPEED_GATE).
    auto slow = in;
    slow.speedKmh = 15.0;
    assert(gate(slow) == Block::Slow);
    slow.speedKmh = std::numeric_limits<double>::infinity();
    assert(gate(slow) == Block::Slow);

    // Hold-off or NaN time refused (kills VEHICLETACKLE_HOLDOFF_IGNORED).
    auto hold = in;
    hold.holdOffUntilMs = 6000.0;
    assert(gate(hold) == Block::HoldOff);
    hold.nowMs = std::numeric_limits<double>::quiet_NaN();
    assert(gate(hold) == Block::HoldOff);

    // Bracket path requires Sam inside sphere (no +2 m margin).
    auto br = in;
    br.path = Path::Bracket;
    assert(gate(br) == Block::NotNear);
    br.samToSphereM = 1.4;
    assert(gate(br) == Block::Ok);

    // Negative or infinite sphere radius refused.
    auto badR = in;
    badR.sphereRadiusM = -1.0;
    assert(gate(badR) == Block::NotNear);
    badR.sphereRadiusM = std::numeric_limits<double>::infinity();
    assert(gate(badR) == Block::NotNear);
}

void testLimiterTable() {
    LimiterTable tbl;
    // Invalid vehicleId == 0 refused (kills VEHICLETACKLE_ZERO_ID_ALLOWED).
    assert(!tbl.called(0, 1000.0));
    assert(!tbl.hitSeen(0, 1000.0));
    assert(tbl.size() == 0);
    assert(tbl.find(0) == nullptr);

    assert(tbl.called(101, 1000.0));
    assert(tbl.called(101, 1100.0));
    assert(tbl.find(101)->callsThisPass == 2 && tbl.find(101)->inPass);
    assert(tbl.hitSeen(101, 1200.0));
    assert(!tbl.find(101)->inPass && tbl.holdOffUntil(101) == 2700.0 && tbl.find(101)->hits == 1);

    // Independent vehicle 202 is unaffected by 101's hold-off.
    assert(tbl.holdOffUntil(202) == 0.0);
    assert(tbl.called(202, 1300.0));
    tbl.expireAll(2400.0);
    assert(!tbl.find(202)->inPass);

    // Bounded to MaxTrackedVehicles.
    for (uint64_t id = 1; id <= MaxTrackedVehicles + 10; ++id) {
        assert(tbl.called(id, 3000.0 + double(id)));
    }
    assert(tbl.size() <= MaxTrackedVehicles);
}

void testReadVehicle() {
    Memory m;
    const uint64_t base = 0x140000000ull;
    const uint64_t truck = 0x200000ull;
    const uint64_t phys = 0x240000ull;
    m.put<uint64_t>(truck, base + mod::game::DSVehicleTruck::Vtable);
    m.put<uint32_t>(truck + OffVehicleFlags, 0x0u);
    m.put<uint32_t>(truck + OffVehicleDriverId, mod::game::GameActor::NoActor);
    m.put<uint32_t>(truck + OffVehicleRideState, 2u);
    m.put<uint64_t>(truck + OffVehiclePhysics, phys);
    m.put<float>(phys + OffPhysicsSpeedKmh, 32.5f);
    m.put<uint64_t>(truck + OffSlotMule, 0x157ull);
    m.put<uint64_t>(truck + OffSlotPlayer, 0x158ull);

    auto snap = readVehicle(m.reader(), base, truck, ds::Truck);
    assert(snap.valid);
    assert(!snap.tackleFlagBlocked);
    assert(snap.unmannedOrNpc);
    assert(snap.rideState == 2u);
    assert(snap.havePhysicsSpeed && std::fabs(snap.physicsSpeedKmh - 32.5f) < 1e-4f);
    assert(snap.slotMuleNonZero && snap.slotPlayerNonZero);

    // Wrong kind vtable refused.
    assert(!readVehicle(m.reader(), base, truck, ds::Motorbike).valid);
    // Tackle disabled flag bit 0x10 detected.
    m.put<uint32_t>(truck + OffVehicleFlags, FlagTackleDisabled);
    m.put<uint32_t>(truck + OffVehicleDriverId, 42u);
    snap = readVehicle(m.reader(), base, truck, ds::Truck);
    assert(snap.valid && snap.tackleFlagBlocked && !snap.unmannedOrNpc);

    // Unreasonable/NaN physics speed rejected cleanly.
    m.put<float>(phys + OffPhysicsSpeedKmh, 9999.0f);
    snap = readVehicle(m.reader(), base, truck, ds::Truck);
    assert(snap.valid && !snap.havePhysicsSpeed);
}

void testCoordinatorGuards() {
    Coordinator c;
    const uint64_t porter = 0x60000ull;
    const uint64_t vehA = 0x90000ull;
    const uint64_t vehB = 0x91000ull;

    c.setWorld(porter, true, 1000.0);
    assert(c.porterEntity() == porter);
    assert(c.worldEpoch() == 1);

    // Invalid IDs refused (kills VEHICLETACKLE_ZERO_ID_ALLOWED).
    assert(!c.syncVehicle(0, vehA, ds::Truck, true, true, 1000.0));
    assert(!c.syncVehicle(101, 0, ds::Truck, true, true, 1000.0));
    assert(!c.syncVehicle(101, vehA, 9, true, true, 1000.0));
    assert(c.trackedCount() == 0);
    assert(c.stats().invalidRefused == 3);

    assert(c.syncVehicle(101, vehA, ds::Truck, true, true, 1000.0));
    assert(c.trackedCount() == 1);

    EvalIn baseIn;
    baseIn.gameThread = true;
    baseIn.online = true;
    baseIn.porterEntity = porter;
    baseIn.featureOn = true;
    baseIn.hostileOn = true;
    baseIn.facts = activeHostileFacts();
    baseIn.vehicleId = 101;
    baseIn.entity = vehA;
    baseIn.kind = ds::Truck;
    baseIn.hasMuleSlot = true;
    baseIn.localOk = true;
    baseIn.localOnFoot = true;
    baseIn.samRoot = {10.0, 20.0, 5.0};
    baseIn.vehiclePos = {10.0, 21.5, 5.5};
    baseIn.speedKmh = 42.0;
    baseIn.signedSpeedKmh = 42.0f;
    baseIn.directAdapterVerified = false;
    baseIn.bracketAdapterVerified = false;
    baseIn.nowMs = 1100.0;

    // Thread gate (kills VEHICLETACKLE_THREAD_GATE).
    {
        auto x = baseIn;
        x.gameThread = false;
        auto r = c.evaluate(x);
        assert(r.block == Block::NotGameThread && !r.wouldEmit && !r.emitted);
    }

    // Session gate (kills VEHICLETACKLE_SESSION_GATE).
    {
        auto x = baseIn;
        x.online = false;
        auto r = c.evaluate(x);
        assert(r.block == Block::Offline && !r.wouldEmit && !r.emitted);
    }

    // Hostile opt-in and safe-zone gates (kills VEHICLETACKLE_HOSTILE_IGNORED, VEHICLETACKLE_SAFEZONE_IGNORED).
    {
        auto x = baseIn;
        x.hostileOn = false;
        assert(c.evaluate(x).block == Block::HostileOff);
        x.hostileOn = true;
        x.facts.optedIn = false;
        assert(c.evaluate(x).block == Block::HostileOff);
        x.facts.optedIn = true;
        x.facts.safeZone = true;
        assert(c.evaluate(x).block == Block::SafeZone);
    }

    // Invalid and stale IDs refused (kills VEHICLETACKLE_ZERO_ID_ALLOWED, VEHICLETACKLE_STALE_ID_ALLOWED).
    {
        auto x = baseIn;
        x.vehicleId = 0;
        assert(c.evaluate(x).block == Block::InvalidId);
        x = baseIn;
        x.entity = vehB;  // mismatched entity
        assert(c.evaluate(x).block == Block::StaleId);
        x = baseIn;
        x.nowMs = 1000.0 + StaleVehicleMs + 1.0;  // stale timestamp
        assert(c.evaluate(x).block == Block::StaleId);
        x = baseIn;
        x.porterEntity = porter + 0x100;  // stale world porter
        assert(c.evaluate(x).block == Block::StaleId);
    }

    // Tackle-disabled flag refused.
    {
        auto x = baseIn;
        x.tackleFlagBlocked = true;
        assert(c.evaluate(x).block == Block::TackleFlagOff);
    }

    // Far vehicle (40 m) must NOT report wouldEmit (sphere check works!).
    {
        auto x = baseIn;
        x.vehiclePos = {50.0, 20.0, 5.0};
        auto r = c.evaluate(x);
        assert(r.block == Block::NoPath && !r.wouldEmit && !r.emitted);
    }

    // Near vehicle with unverified native adapter: dry-run reports wouldEmit, never emits.
    {
        auto r = c.evaluate(baseIn);
        assert(r.block == Block::NoPath && r.wouldEmit && !r.emitted);
    }

    // With injectable test adapter: direct emits AttackTackleMule (0x157) capped at 100; bracket caps lethal speed to 29.5.
    {
        EmitRequest got;
        auto x = baseIn;
        x.directAdapterVerified = true;
        auto r = c.evaluate(x, [&](const EmitRequest& req) {
            got = req;
            return true;
        });
        assert(r.block == Block::Ok && r.emitted && got.attack == mod::hostiledmg::AttackTackleMule &&
               got.hitAmount == HitAmount && got.path == Path::Direct);
        assert(c.findLimiter(101) != nullptr && c.findLimiter(101)->callsThisPass == 1);

        x.directAdapterVerified = false;
        x.bracketAdapterVerified = true;
        x.vehiclePos = {10.0, 20.4, 5.8};  // inside bracket sphere radius (1.0 m)
        r = c.evaluate(x, [&](const EmitRequest& req) {
            got = req;
            return true;
        });
        assert(r.block == Block::Ok && r.emitted && got.path == Path::Bracket &&
               got.attack == mod::hostiledmg::AttackTacklePlayer &&
               std::fabs(got.bracketCapKmh - BracketCapKmh) < 1e-4f);
    }

    // Ownership change clears limiter state (kills VEHICLETACKLE_OWNERSHIP_NO_CLEAR).
    {
        assert(c.findLimiter(101) != nullptr);
        // Rebind vehicleId 101 to a new entity vehB -> limiter for 101 must clear.
        assert(c.syncVehicle(101, vehB, ds::Truck, true, true, 1200.0));
        assert(c.findLimiter(101) == nullptr);

        // Give 101 a limiter entry again, then reassign entity vehB to vehicleId 202 -> 101 cleared.
        auto x = baseIn;
        x.entity = vehB;
        x.directAdapterVerified = true;
        x.nowMs = 1250.0;
        assert(c.evaluate(x, [](const EmitRequest&) { return true; }).emitted);
        assert(c.findLimiter(101) != nullptr);
        assert(c.syncVehicle(202, vehB, ds::Truck, true, true, 1300.0));
        assert(c.findTracked(101) == nullptr);
        assert(c.findLimiter(101) == nullptr);

        // Give 202 a limiter entry, then untrack -> limiter cleared.
        x.vehicleId = 202;
        x.nowMs = 1350.0;
        assert(c.evaluate(x, [](const EmitRequest&) { return true; }).emitted);
        assert(c.findLimiter(202) != nullptr);
        c.untrackVehicle(202);
        assert(c.findLimiter(202) == nullptr);
    }

    // World / porter / offline change clears tracked vehicles and limiters (kills VEHICLETACKLE_WORLD_NO_CLEAR).
    {
        assert(c.syncVehicle(303, vehA, ds::Motorbike, true, false, 1400.0));
        auto x = baseIn;
        x.vehicleId = 303;
        x.entity = vehA;
        x.kind = ds::Motorbike;
        x.hasMuleSlot = false;
        x.directAdapterVerified = true;
        x.nowMs = 1450.0;
        assert(c.evaluate(x, [](const EmitRequest&) { return true; }).emitted);
        assert(c.trackedCount() == 1 && c.limiterCount() == 1);

        // Porter change -> clears everything.
        assert(c.setWorld(porter + 0x1000, true, 1500.0));
        assert(c.trackedCount() == 0 && c.limiterCount() == 0);

        // Offline transition -> clears everything.
        assert(c.syncVehicle(304, vehA, ds::Motorbike, true, false, 1550.0));
        x.porterEntity = porter + 0x1000;
        x.vehicleId = 304;
        x.nowMs = 1600.0;
        assert(c.evaluate(x, [](const EmitRequest&) { return true; }).emitted);
        assert(c.trackedCount() == 1 && c.limiterCount() == 1);
        assert(c.setWorld(porter + 0x1000, false, 1650.0));
        assert(c.trackedCount() == 0 && c.limiterCount() == 0);
    }

    // Prune stale entries removes both tracked vehicle and limiter.
    {
        c.setWorld(porter, true, 2000.0);
        assert(c.syncVehicle(404, vehA, ds::Truck, true, true, 2000.0));
        auto x = baseIn;
        x.vehicleId = 404;
        x.entity = vehA;
        x.directAdapterVerified = true;
        x.nowMs = 2050.0;
        assert(c.evaluate(x, [](const EmitRequest&) { return true; }).emitted);
        assert(c.trackedCount() == 1 && c.limiterCount() == 1);
        c.pruneStale(2000.0 + StaleVehicleMs + 10.0);
        assert(c.trackedCount() == 0 && c.limiterCount() == 0);
    }
}

void testSamDamageFilter() {
    Coordinator c;
    const uint64_t porter = 0x60000ull;
    const uint64_t veh1 = 0x90000ull;
    const uint64_t veh2 = 0x91000ull;
    const uint64_t veh3 = 0x92000ull;
    const uint64_t npcTruck = 0x99000ull;

    c.setWorld(porter, true, 5000.0);
    assert(c.syncVehicle(101, veh1, ds::Truck, true, true, 5000.0));
    assert(c.syncVehicle(102, veh2, ds::Motorbike, true, false, 5000.0));
    assert(c.syncVehicle(103, veh3, ds::Truck, true, false, 5000.0));

    SamContext ctx;
    ctx.online = true;
    ctx.porterEntity = porter;
    ctx.hostileOn = true;
    ctx.facts = activeHostileFacts();
    ctx.haveSam = true;
    ctx.samRoot[0] = 10.0;
    ctx.samRoot[1] = 20.0;
    ctx.samRoot[2] = 5.0;
    ctx.nowMs = 5100.0;

    mod::samdamage::View v;
    v.sam = porter;
    v.msg = 0x70000ull;
    v.attacker = npcTruck;
    v.amount = 100.0f;
    v.hit[0] = 10.2;
    v.hit[1] = 20.0;
    v.hit[2] = 6.0;
    v.readable = true;

    // 1. Game's own damage (untracked NPC truck) passes untouched (kills VEHICLETACKLE_OWN_DAMAGE_DROPPED).
    uint64_t matched = 999;
    auto r = c.decideSamDamage(v, ctx, &matched);
    assert(r.verdict == mod::samdamage::Verdict::keep && r.amount < 0.0f && matched == 0);

    // 2. Tracked remote-driven vehicle with hostile OFF -> dropped (victim authority, opt-in preserved).
    v.attacker = veh1;
    {
        auto offCtx = ctx;
        offCtx.hostileOn = false;
        r = c.decideSamDamage(v, offCtx, &matched);
        assert(r.verdict == mod::samdamage::Verdict::drop && matched == 101);
    }
    // Safe zone -> dropped.
    {
        auto szCtx = ctx;
        szCtx.facts.safeZone = true;
        r = c.decideSamDamage(v, szCtx, &matched);
        assert(r.verdict == mod::samdamage::Verdict::drop && matched == 101);
    }

    // 3. Unreadable view -> dropped fail-closed (kills VEHICLETACKLE_UNREAD_ALLOWED).
    {
        auto unread = v;
        unread.readable = false;
        r = c.decideSamDamage(unread, ctx, &matched);
        assert(r.verdict == mod::samdamage::Verdict::drop && matched == 101);
    }

    // 4. Stale tracked vehicle must NOT match (kills VEHICLETACKLE_STALE_ID_ALLOWED).
    {
        auto staleCtx = ctx;
        staleCtx.nowMs = 5000.0 + StaleVehicleMs + 10.0;
        r = c.decideSamDamage(v, staleCtx, &matched);
        assert(r.verdict == mod::samdamage::Verdict::keep && r.amount < 0.0f && matched == 0);
    }

    // 5. Hostile ON + lethal 10000 damage from veh1 -> capped to 100.0f, starts 1.5 s hold-off.
    v.amount = 10000.0f;
    r = c.decideSamDamage(v, ctx, &matched);
    assert(r.verdict == mod::samdamage::Verdict::keep && std::fabs(r.amount - mod::hostiledmg::AmountCap) < 1e-4f &&
           matched == 101);
    assert(c.findLimiter(101) != nullptr && c.findLimiter(101)->hits == 1);

    // 6. Second hit from same veh1 during 1.5 s hold-off -> dropped (kills VEHICLETACKLE_SAM_HOLDOFF_IGNORED).
    ctx.nowMs = 5200.0;
    v.amount = 50.0f;
    r = c.decideSamDamage(v, ctx, &matched);
    assert(r.verdict == mod::samdamage::Verdict::drop && matched == 101 && c.stats().samHoldOffDropped == 1);

    // 7. Hit from second vehicle veh2 in same 1 s window -> capped to remaining budget (50.0f of 150.0f).
    v.attacker = veh2;
    v.amount = 100.0f;
    r = c.decideSamDamage(v, ctx, &matched);
    assert(r.verdict == mod::samdamage::Verdict::keep && std::fabs(r.amount - 50.0f) < 1e-4f && matched == 102);

    // 8. Third vehicle veh3 in same 1 s window -> budget exhausted -> dropped.
    v.attacker = veh3;
    v.amount = 100.0f;
    r = c.decideSamDamage(v, ctx, &matched);
    assert(r.verdict == mod::samdamage::Verdict::drop && matched == 103);

    // 9. Bridge always blocks native emit even if caller passes verified flags.
    resetBridge();
    bridgeSetWorld(porter, true, 6000.0);
    assert(bridgeSyncVehicle(101, veh1, ds::Truck, true, true, 6000.0));
    EvalIn ev;
    ev.gameThread = true;
    ev.online = true;
    ev.porterEntity = porter;
    ev.featureOn = true;
    ev.hostileOn = true;
    ev.facts = activeHostileFacts();
    ev.vehicleId = 101;
    ev.entity = veh1;
    ev.kind = ds::Truck;
    ev.hasMuleSlot = true;
    ev.localOk = true;
    ev.localOnFoot = true;
    ev.samRoot = {10.0, 20.0, 5.0};
    ev.vehiclePos = {10.0, 21.5, 5.5};
    ev.speedKmh = 35.0;
    ev.directAdapterVerified = true;   // bridge must override to false
    ev.bracketAdapterVerified = true;  // bridge must override to false
    ev.nowMs = 6050.0;
    auto brOut = bridgeEvaluate(ev);
    assert(brOut.block == Block::NoPath && brOut.wouldEmit && !brOut.emitted);
    resetBridge();
}

void testAcceptanceObserver() {
    Coordinator c;
    const uint64_t porter = 0x60000ull;
    const uint64_t vehA = 0x90000ull;
    const uint64_t vehB = 0x91000ull;
    c.setWorld(porter, true, 7000.0);
    assert(c.syncVehicle(101, vehA, ds::Truck, true, true, 7000.0));
    assert(c.syncVehicle(102, vehB, ds::Motorbike, true, false, 7000.0));

    SamContext ctx;
    ctx.online = true;
    ctx.porterEntity = porter;
    ctx.hostileOn = true;
    ctx.facts = activeHostileFacts();
    ctx.haveSam = true;
    ctx.samRoot[0] = 10.0;
    ctx.samRoot[1] = 20.0;
    ctx.samRoot[2] = 5.0;
    ctx.nowMs = 7100.0;

    mod::samdamage::View v;
    v.sam = porter;
    v.msg = 0x70000ull;
    v.attacker = vehA;
    v.ref = 0x1234ull;
    v.ctx = 0x5678ull;
    v.amount = 10000.0f;  // the game's lethal tackle amount: the victim-side cap must land it as 100
    v.hit[0] = 10.2;
    v.hit[1] = 20.0;
    v.hit[2] = 6.0;
    v.readable = true;

    AcceptanceArm arm;
    arm.enabled = true;
    arm.gameThread = true;
    arm.pinned = true;
    arm.online = true;
    arm.porterEntity = porter;
    arm.vehicleId = 101;
    arm.vehicleEntity = vehA;
    arm.tracked = true;
    arm.remoteDriven = true;
    arm.expectedAttack = mod::hostiledmg::AttackTacklePlayer;

    // Off by default: the observer cannot be armed without the explicit opt-in.
    auto off = arm;
    off.enabled = false;
    assert(c.armAcceptance(off) == AcceptanceRefusal::Disabled);
    assert(c.acceptanceState() == AcceptanceState::Refused);
    assert(c.stats().acceptRefused == 1);

    // Every guard refuses and keeps the observer off.
    auto refuse = [&](AcceptanceRefusal want, auto mutate) {
        auto x = arm;
        mutate(x);
        assert(c.armAcceptance(x) == want);
        assert(!c.acceptanceArmed());
    };
    refuse(AcceptanceRefusal::NotGameThread, [](AcceptanceArm& x) { x.gameThread = false; });
    refuse(AcceptanceRefusal::NotPinned, [](AcceptanceArm& x) { x.pinned = false; });
    refuse(AcceptanceRefusal::Offline, [](AcceptanceArm& x) { x.online = false; });
    refuse(AcceptanceRefusal::NoPorter, [](AcceptanceArm& x) { x.porterEntity = 0; });
    refuse(AcceptanceRefusal::NoVehicle, [](AcceptanceArm& x) { x.vehicleId = 0; });
    refuse(AcceptanceRefusal::NoVehicle, [](AcceptanceArm& x) { x.vehicleEntity = 0; });
    refuse(AcceptanceRefusal::NotTracked, [](AcceptanceArm& x) { x.tracked = false; });
    refuse(AcceptanceRefusal::NotRemoteDriven, [](AcceptanceArm& x) { x.remoteDriven = false; });

    assert(c.armAcceptance(arm) == AcceptanceRefusal::None);
    assert(c.acceptanceArmed());
    // Re-arming while armed is refused (kills VEHICLETACKLE_ACCEPT_REPEAT).
    assert(c.armAcceptance(arm) == AcceptanceRefusal::AlreadyArmed);
    assert(c.acceptanceArmed());

    // A message from another tracked vehicle does not consume the one shot (or the damage budget).
    auto other = v;
    other.attacker = vehB;
    other.amount = 0.0f;
    uint64_t matched = 0;
    (void)c.decideSamDamage(other, ctx, &matched);
    assert(matched == 102);
    assert(c.acceptanceArmed());
    assert(!c.takeAcceptance().seen);

    // An unreadable matching message cannot prove the attacker/ref/amount fields (kills VEHICLETACKLE_ACCEPT_UNGATED).
    auto unread = v;
    unread.readable = false;
    (void)c.decideSamDamage(unread, ctx, &matched);
    assert(matched == 101);
    assert(c.acceptanceArmed());

    // The first readable matching message is recorded and disarms; the verdict is untouched.
    const auto res = c.decideSamDamage(v, ctx, &matched);
    assert(matched == 101);
    assert(res.verdict == mod::samdamage::Verdict::keep && std::fabs(res.amount - 100.0f) < 1e-4f);
    assert(c.acceptanceState() == AcceptanceState::Seen);
    const auto obs = c.takeAcceptance();
    assert(obs.seen && obs.sam == porter && obs.attacker == vehA && obs.ref == 0x1234ull && obs.ctx == 0x5678ull);
    assert(obs.vehicleId == 101 && obs.vehicleEntity == vehA);
    assert(obs.expectedAttack == mod::hostiledmg::AttackTacklePlayer);
    assert(obs.readable && obs.amount == 10000.0f && std::fabs(obs.appliedAmount - 100.0f) < 1e-4f);
    assert(obs.verdict == mod::samdamage::Verdict::keep && obs.capped);
    assert(!c.takeAcceptance().seen);  // one report only

    // The report is one shot: a second matching message cannot overwrite it.
    auto second = v;
    second.amount = 50.0f;
    (void)c.decideSamDamage(second, ctx, &matched);
    assert(c.acceptance().amount == 10000.0f && c.stats().acceptSeen == 1);
    assert(c.armAcceptance(arm) == AcceptanceRefusal::AlreadySeen);

    // A world reset disarms/clears the observer.
    assert(c.setWorld(porter + 0x1000, true, 7200.0));
    assert(c.acceptanceState() == AcceptanceState::Off);
    assert(!c.takeAcceptance().seen);

    // Victim authority is unchanged: with hostile mode off the same matched message is still dropped, and the
    // observer records the arrival without changing the verdict.
    Coordinator c2;
    c2.setWorld(porter, true, 8000.0);
    assert(c2.syncVehicle(101, vehA, ds::Truck, true, true, 8000.0));
    auto armed = arm;
    assert(c2.armAcceptance(armed) == AcceptanceRefusal::None);
    auto offCtx = ctx;
    offCtx.nowMs = 8100.0;
    offCtx.hostileOn = false;
    const auto dropped = c2.decideSamDamage(v, offCtx, &matched);
    assert(dropped.verdict == mod::samdamage::Verdict::drop && matched == 101);
    assert(c2.acceptanceState() == AcceptanceState::Seen);
    const auto seenOff = c2.takeAcceptance();
    assert(seenOff.seen && seenOff.verdict == mod::samdamage::Verdict::drop);

    // Bridge arm/state/disarm share the same observer.
    resetBridge();
    bridgeSetWorld(porter, true, 9000.0);
    assert(bridgeSyncVehicle(101, vehA, ds::Truck, true, true, 9000.0));
    auto barm = arm;
    assert(bridgeArmAcceptance(barm) == AcceptanceRefusal::None);
    assert(bridgeAcceptanceState() == AcceptanceState::Armed);
    assert(!bridgeTakeAcceptance().seen);
    bridgeDisarmAcceptance();
    assert(bridgeAcceptanceState() == AcceptanceState::Off);
    resetBridge();
}

void testPins() {
    const uint64_t base = 0x140000000ull;
    std::map<uint64_t, std::vector<uint8_t>> mem;
    mod::discovery::Sampler s(
        [&](uint64_t addr, void* out, size_t n) -> bool {
            for (const auto& [start, bytes] : mem) {
                if (addr >= start && addr + n <= start + bytes.size()) {
                    std::memcpy(out, bytes.data() + (addr - start), n);
                    return true;
                }
            }
            return false;
        },
        base);
    s.sections.push_back({base, 0x4000000ull, true});

    // Must fail before pins match (kills VEHICLETACKLE_PINS_UNCHECKED).
    assert(!verify(s).empty());
    for (const auto& p : pins()) {
        std::vector<uint8_t> raw;
        for (auto b : p.bytes) raw.push_back(b < 0 ? uint8_t(0) : uint8_t(b));
        mem[base + p.rva] = std::move(raw);
    }
    assert(verify(s).empty());

    // The Xbox app's build: every row at the map's place with that build's own bytes.
    {
        mod::fakexbox::Image img;
        assert(!verify(img.sampler).empty());
        img.put(pins());
        assert(verify(img.sampler).empty());
    }
}
}  // namespace

int main() {
    testPathsAndSpeed();
    testBracketPlan();
    testLabCommand();
    testSphereAndCrash();
    testGate();
    testLimiterTable();
    testReadVehicle();
    testCoordinatorGuards();
    testSamDamageFilter();
    testAcceptanceObserver();
    testPins();
    std::cout << "vehicletackle-test: OK\n";
    return 0;
}
