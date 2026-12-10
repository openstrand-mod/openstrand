#include "gazerhook.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <map>

namespace {
using namespace mod::gazerhook;

struct FakeCodeMem : mod::codepatch::Memory {
    std::map<uint64_t, uint8_t> bytes;
    std::vector<std::vector<uint8_t>> allocs;
    void put(uint64_t addr, const std::vector<uint8_t>& v) {
        for (size_t i = 0; i < v.size(); ++i) bytes[addr + i] = v[i];
    }
    bool read(uint64_t addr, void* out, size_t n) override {
        auto* p = static_cast<uint8_t*>(out);
        for (size_t i = 0; i < n; ++i) {
            auto it = bytes.find(addr + i);
            if (it == bytes.end()) return false;
            p[i] = it->second;
        }
        return true;
    }
    bool write(uint64_t addr, const void* in, size_t n) override {
        const auto* p = static_cast<const uint8_t*>(in);
        for (size_t i = 0; i < n; ++i) bytes[addr + i] = p[i];
        return true;
    }
    uint8_t* pages(uint64_t, size_t n, bool) override {
        allocs.emplace_back(n, 0);
        return allocs.back().data();
    }
    void release(void*) override {}
    void flush(const void*, size_t) override {}
};

void testKillGuardAndEdge() {
    assert(killGuard(1, 100.0f, 100.0f, 0, false) == KillGuardResult::Ok);
    // Realized body (lod == 0) refused unless allowRealized (kills GAZERHOOK_GUARD_ALLOWS_REALIZED).
    assert(killGuard(0, 100.0f, 100.0f, 0, false) == KillGuardResult::Realized);
    assert(killGuard(0, 100.0f, 100.0f, 0, true) == KillGuardResult::Ok);
    // Dead flag bit 3 refused (kills GAZERHOOK_GUARD_ALLOWS_DEAD_FLAG).
    assert(killGuard(1, 100.0f, 100.0f, 8u, false) == KillGuardResult::AlreadyFlagged);
    assert(killGuard(1, 0.0f, 100.0f, 0, false) == KillGuardResult::AlreadyDead);
    assert(killGuard(1, std::numeric_limits<float>::quiet_NaN(), 100.0f, 0, false) == KillGuardResult::BadHealth);
    // Non-finite health is not a killable state either (kills GAZERHOOK_GUARD_ALLOWS_INFINITY).
    assert(killGuard(1, std::numeric_limits<float>::infinity(), 100.0f, 0, false) == KillGuardResult::BadHealth);
    assert(killGuard(1, 100.0f, -std::numeric_limits<float>::infinity(), 0, false) == KillGuardResult::BadHealth);

    // Death edge: prev > 0, health <= 0, both finite (kills GAZERHOOK_EDGE_NAN, GAZERHOOK_EDGE_ALREADY_DEAD and
    // GAZERHOOK_EDGE_INFINITY).
    assert(isDeathEdge(100.0f, 0.0f));
    assert(!isDeathEdge(0.0f, 0.0f));
    assert(!isDeathEdge(100.0f, 10.0f));
    assert(!isDeathEdge(100.0f, std::numeric_limits<float>::quiet_NaN()));
    assert(!isDeathEdge(std::numeric_limits<float>::infinity(), 0.0f));
    assert(!isDeathEdge(100.0f, std::numeric_limits<float>::infinity()));
    assert(!isDeathEdge(100.0f, -std::numeric_limits<float>::infinity()));
    assert(!isDeathEdge(std::numeric_limits<float>::quiet_NaN(), 0.0f));
}

void testIdsAndArmRefusal() {
    assert(validActorId(1));
    assert(!validActorId(0));
    assert(!validActorId(mod::game::GameActor::NoActor));
    // A request without a supplied valid id is refused (kills GAZERHOOK_ID_UNCHECKED).
    ArmTable t;
    ArmRequest bad{0x1000, 0, KillReasonLook, 0x77, false, 1};
    assert(!t.arm(bad));
    bad.expectedId = mod::game::GameActor::NoActor;
    assert(!t.arm(bad));
    GazerState live{0x42, 1, 100.0f, 100.0f, 0, 0, 0};
    assert(applyArmedKill(bad, live).status == ApplyStatus::InvalidId);
    // The process-wide kill path stays off until +0x24, the write sequence and authority are resolved (kills
    // GAZERHOOK_KILL_PATH).
    ArmRequest req{0x1000, 0x42, KillReasonLook, 0x77, false, 1};
    assert(!KillPathEnabled);
    assert(!armKill(req));
    assert(pendingArms() == 0);
}

void testActivityEpochAndWorldChange() {
    Activity<4> a;
    ArmRequest req{0x1000, 0x42, KillReasonLook, 0x77, false, 1};
    assert(a.arm(req));
    assert(a.pendingArms() == 1);
    DeathEvent e;
    e.id = 0x42;
    // An unset or NoActor id is never observed (kills GAZERHOOK_ID_UNCHECKED).
    DeathEvent bad;
    assert(!a.record(bad));
    bad.id = mod::game::GameActor::NoActor;
    assert(!a.record(bad));
    assert(a.record(e));
    auto got = a.drain();
    assert(got.size() == 1 && got[0].id == 0x42 && got[0].epoch == a.epoch());
    // A world change drops both the queued event and the arm request (kills GAZERHOOK_WORLD_CHANGE_KEEPS_ARMS and
    // GAZERHOOK_EPOCH_KEEPS_STALE).
    assert(a.record(e));
    a.worldChange();
    assert(a.pendingArms() == 0);
    assert(a.drain().empty());
    // An event of the new epoch is delivered.
    assert(a.record(e));
    auto now = a.drain();
    assert(now.size() == 1 && now[0].epoch == a.epoch());
}

void testWorldMarker() {
    const uint64_t start = epoch();
    worldMarker(0);   // no manager yet: not a world change
    assert(epoch() == start);
    worldMarker(0x1000);
    assert(epoch() == start);
    worldMarker(0x1000);   // the same manager: no change
    assert(epoch() == start);
    worldMarker(0x2000);   // a load made another manager: queued work is stale
    assert(epoch() == start + 1);
}

void testApplyAndResolve() {
    // Default reason & killer, plus KillerZero sentinel (kills GAZERHOOK_KILLER_ZERO_FALLBACK).
    auto r1 = resolveKillWrite(0x42, 0, 0);
    assert(r1.reason == KillReasonRainGone && r1.killer == 0x42);
    auto r2 = resolveKillWrite(0x42, KillReasonLook, KillerZero);
    assert(r2.reason == KillReasonLook && r2.killer == 0);
    auto r3 = resolveKillWrite(0x42, KillReasonLook, 0x99);
    assert(r3.reason == KillReasonLook && r3.killer == 0x99);

    // Stale actor id rejected (kills GAZERHOOK_STALE_ID_IGNORED).
    ArmRequest req{0x1000, 0x42, KillReasonLook, 0x77, false, 1};
    GazerState stale{0x43, 1, 100.0f, 100.0f, 0, 0, 0};
    auto outStale = applyArmedKill(req, stale);
    assert(outStale.status == ApplyStatus::StaleId && stale.health == 100.0f && stale.flags == 0);

    // Matching actor id applies credited kill.
    GazerState live{0x42, 1, 100.0f, 100.0f, 0, 0, 0};
    auto outOk = applyArmedKill(req, live);
    assert(outOk.status == ApplyStatus::Applied);
    assert(live.reason == KillReasonLook && live.killer == 0x77 && live.health == 0.0f && (live.flags & 8u) != 0);

    // ArmTable capacity and take.
    ArmTable t;
    assert(t.arm(req));
    assert(t.pending() == 1);
    ArmRequest got{};
    assert(t.take(0x1000, got) && got.expectedId == 0x42);
    assert(t.pending() == 0);
}

void testRing() {
    Ring<4> r;
    for (uint32_t i = 0; i < 4; ++i) {
        DeathEvent e;
        e.id = i + 1;
        assert(r.push(e));
    }
    DeathEvent extra;
    extra.id = 99;
    assert(!r.push(extra));
    // Must count overflow (kills GAZERHOOK_RING_LOSS_UNCOUNTED).
    assert(r.lost() == 1);
    DeathEvent out;
    assert(r.pop(out) && out.id == 1);
}

void testPinsAndDetour() {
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

    // Must fail before pins are populated (kills GAZERHOOK_PINS_UNCHECKED).
    assert(!verify(s).empty());
    for (const auto& p : pins()) {
        std::vector<uint8_t> raw;
        for (auto b : p.bytes) raw.push_back(b < 0 ? uint8_t(0x11) : uint8_t(b));
        mem[base + p.rva] = std::move(raw);
    }
    assert(verify(s).empty());

    // Fake-memory detour install & restore (kills GAZERHOOK_TRAMPOLINE_SHORT).
    FakeCodeMem cm;
    mod::hotload::PatchTable table;
    mod::codepatch::Arena arena(cm, base);
    cm.put(base + UpdateRva,
           {0x41, 0x56, 0x48, 0x81, 0xec, 0xc0, 0x01, 0x00, 0x00, 0xc5, 0xf8, 0x29, 0xbc, 0x24, 0x80, 0x01, 0x00, 0x00});
    mod::codepatch::Group grp("test-gazerhook", cm, table);
    uint64_t entry = 0;
    std::string why;
    assert(installOn(grp, cm, arena, base, 0x148000000ull, entry, why));
    assert(entry != 0);
    assert(grp.restore(why));
}
}  // namespace

int main() {
    testKillGuardAndEdge();
    testApplyAndResolve();
    testRing();
    testIdsAndArmRefusal();
    testActivityEpochAndWorldChange();
    testWorldMarker();
    testPinsAndDetour();
    std::cout << "gazerhook-test: OK\n";
    return 0;
}
