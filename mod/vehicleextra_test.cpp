#include "vehicleextra.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>

namespace {
using namespace mod::vehicleextra;

void testBattery() {
    // Clamp to [0, max] (kills VEHICLEEXTRA_BATTERY_CLAMP).
    assert(clampBattery(-5.0f) == 0.0f);
    assert(clampBattery(150.0f, 100.0f) == 100.0f);
    assert(clampBattery(42.5f, 100.0f) == 42.5f);

    // Threshold delta (kills VEHICLEEXTRA_BATTERY_DELTA).
    assert(!shouldSyncBattery(50.0f, 50.005f, 0.01f));
    assert(shouldSyncBattery(50.0f, 50.02f, 0.01f));
}

void testCarrierChainAndHold() {
    // Mask check for actor type 9 (kills VEHICLEEXTRA_CART_ID_NO_MASK).
    const uint32_t cart1 = 0x12005u;
    const uint32_t cart2 = 0x12009u;
    const uint32_t samId = 0x00001u;
    assert(isCartId(cart1));
    assert(isCartId(cart2));
    assert(!isCartId(samId));
    assert(!isCartId(NoActor));

    // 2-cart chain -> Sam.
    auto nextOk = [&](uint32_t id) -> uint32_t {
        if (id == cart2) return cart1;
        if (id == cart1) return samId;
        return NoActor;
    };
    assert(rootOfChain(cart2, nextOk) == samId);

    // Cycle detection (kills VEHICLEEXTRA_CHAIN_CYCLE).
    int steps = 0;
    auto nextCycle = [&](uint32_t id) -> uint32_t {
        ++steps;
        return id == cart1 ? cart2 : cart1;
    };
    assert(rootOfChain(cart1, nextCycle) == NoActor);
    assert(steps == 2);

    // Ride beats rootId (kills VEHICLEEXTRA_HOLD_RIDE_IGNORED).
    CarrierHoldIn h;
    h.samRides = true;
    h.rootId = NoActor;
    h.localSamId = samId;
    assert(classifyHold(h) == CarrierHold::Ride);

    h.samRides = false;
    h.rootId = samId;
    assert(classifyHold(h) == CarrierHold::Sam);

    h.rootId = 0x08002u;
    h.towedByOwnedVehicle = true;
    assert(classifyHold(h) == CarrierHold::Vehicle);
}

void testPersistAndPins() {
    // 150 m persistence rule: the game compares squared distance with strict < (kills PERSIST_RANGE, PERSIST_NONSTRICT).
    assert(withinPersistRange(149.999));
    assert(!withinPersistRange(150.0));
    assert(!withinPersistRange(150.1));
    assert(!withinPersistRange(-1.0));
    assert(!withinPersistRange(std::nan("")));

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

    // Battery read.
    float batt = 77.5f;
    std::vector<uint8_t> bbuf(sizeof(batt));
    std::memcpy(bbuf.data(), &batt, sizeof(batt));
    mem[0x500000ull + BatteryOffset] = bbuf;
    auto rb = readBattery(s, 0x500000ull);
    assert(rb.has_value() && std::fabs(*rb - 77.5f) < 1e-6f);

    // Pins must fail before bytes match (kills VEHICLEEXTRA_PINS_UNCHECKED).
    assert(!verify(s).empty());
    for (const auto& p : pins()) {
        std::vector<uint8_t> raw;
        for (auto b : p.bytes) raw.push_back(b < 0 ? uint8_t(0) : uint8_t(b));
        mem[base + p.rva] = std::move(raw);
    }
    assert(verify(s).empty());
}

void testPersistClassification() {
    // The exact 0x2f70020 branch. Every case is one the pinned instructions distinguish.
    PersistFacts f;
    f.live = true;
    f.flags = PersistSourceOnline;
    f.distanceKnown = true;
    f.squaredDistanceM2 = PersistDistanceSquaredM2;
    f.carrier.read = CarrierRead::Absent;
    assert(classifyPersist(f) == PersistKeep::Drop);            // strict <: exactly 150 m is not kept
    f.squaredDistanceM2 = PersistDistanceSquaredM2 - 1.0f;
    assert(classifyPersist(f) == PersistKeep::Near);
    f.carrier.read = CarrierRead::Known;
    f.carrier.usedPositive = true;
    assert(classifyPersist(f) == PersistKeep::CarrierUsed);     // carrier branch wins even far away
    f.flags |= PersistUsedBit;
    assert(classifyPersist(f) == PersistKeep::Driven);
    f.carrier.usedPositive = false;
    f.flags = 0x800u;
    assert(classifyPersist(f) == PersistKeep::Always);
    f.flags = 0u;
    assert(classifyPersist(f) == PersistKeep::Always);
    f.flags = 0x1800u;
    assert(classifyPersist(f) == PersistKeep::Always);
    f.flags = PersistSourceOnline;
    f.live = false;
    assert(classifyPersist(f) == PersistKeep::Drop);
    f.live = true;
    f.releasePending = true;
    assert(classifyPersist(f) == PersistKeep::Drop);
    f.releasePending = false;
    f.carrier.read = CarrierRead::Unknown;
    f.squaredDistanceM2 = PersistDistanceSquaredM2 - 1.0f;
    assert(classifyPersist(f) == PersistKeep::Near);            // a near place decides without the carrier
    f.distanceKnown = false;
    assert(classifyPersist(f) == PersistKeep::Unknown);         // far/unknown distance and carrier: unknown
    f.carrier.read = CarrierRead::Absent;
    assert(classifyPersist(f) == PersistKeep::Unknown);
    f.distanceKnown = true;
    f.squaredDistanceM2 = 40000.0f;
    assert(classifyPersist(f) == PersistKeep::Drop);            // carrier absent and far: the game drops it
    f.carrier.read = CarrierRead::Unknown;
    assert(classifyPersist(f) == PersistKeep::Unknown);         // unvalidated carrier and far: unknown
    const std::array<double, 3> player{0, 0, 0};
    auto near = persistDistanceSquared({149.0, 0, 0}, player);
    auto edge = persistDistanceSquared({150.0, 0, 0}, player);
    assert(near && *near < PersistDistanceSquaredM2);
    assert(edge && !(*edge < PersistDistanceSquaredM2));
    assert(!persistDistanceSquared({std::nan(""), 0, 0}, player));
}

void testCarrierState() {
    constexpr uint64_t Actor = 0x500000ull, Record = 0x600000ull, Base = 0x140000000ull;
    std::map<uint64_t, std::vector<uint8_t>> mem;
    auto put = [&](uint64_t at, const void* src, size_t n) {
        auto& v = mem[at]; v.resize(n); std::memcpy(v.data(), src, n);
    };
    auto put64 = [&](uint64_t at, uint64_t v) { put(at, &v, 8); };
    auto put32 = [&](uint64_t at, uint32_t v) { put(at, &v, 4); };
    auto put8 = [&](uint64_t at, uint8_t v) { put(at, &v, 1); };
    auto putf = [&](uint64_t at, float v) { put(at, &v, 4); };
    mod::discovery::Sampler s(
        [&](uint64_t a, void* out, size_t n) -> bool {
            auto it = mem.find(a);
            if (it == mem.end() || it->second.size() != n) return false;
            std::memcpy(out, it->second.data(), n);
            return true;
        },
        Base);
    put32(Actor + mod::game::GameActor::Id, 0x4005u);
    put64(Actor + CarrierRecordOffset, Record);
    put8(Record + CarrierTypeOffset, CarrierTypeBike);
    put32(Record + CarrierIdOffset, 0x4005u);
    putf(Record + CarrierUsedOffset, 1.5f);
    auto c = readCarrierState(s, Actor, 1);
    assert(c.read == CarrierRead::Known && c.type == CarrierTypeBike && c.usedRaw == 0x3fc00000u);
    assert(c.finite && c.used > 1.49f && c.used < 1.51f && c.usedPositive);
    // The game's f32 comparison: negative and NaN are not > 0; a nonzero raw bit pattern alone would be wrong.
    putf(Record + CarrierUsedOffset, -1.0f);
    c = readCarrierState(s, Actor, 1);
    assert(c.read == CarrierRead::Known && c.finite && !c.usedPositive);
    putf(Record + CarrierUsedOffset, std::nanf(""));
    c = readCarrierState(s, Actor, 1);
    assert(c.read == CarrierRead::Known && !c.finite && !c.usedPositive);
    // Wrong carrier type for the kind, or a carrier id that is not this actor: unknown, not "known false".
    putf(Record + CarrierUsedOffset, 1.0f);
    put8(Record + CarrierTypeOffset, CarrierTypeTruck);
    assert(readCarrierState(s, Actor, 1).read == CarrierRead::Unknown);
    put8(Record + CarrierTypeOffset, CarrierTypeBike);
    put32(Record + CarrierIdOffset, 0x4006u);
    assert(readCarrierState(s, Actor, 1).read == CarrierRead::Unknown);
    put32(Record + CarrierIdOffset, 0x4005u);
    // A null carrier pointer is a positive reading (absent), an unaligned or unreadable one is unknown.
    put64(Actor + CarrierRecordOffset, 0);
    assert(readCarrierState(s, Actor, 1).read == CarrierRead::Absent);
    put64(Actor + CarrierRecordOffset, Record + 4);
    assert(readCarrierState(s, Actor, 1).read == CarrierRead::Unknown);
    put64(Actor + CarrierRecordOffset, Record);
    mem.erase(Record + CarrierUsedOffset);
    assert(readCarrierState(s, Actor, 1).read == CarrierRead::Unknown);
    // Unknown kinds and actor pointers are refused before any follow-up read.
    assert(readCarrierState(s, Actor, 0).read == CarrierRead::Unknown);
    assert(readCarrierState(s, 0, 1).read == CarrierRead::Unknown);
}
}  // namespace

int main() {
    testBattery();
    testCarrierChainAndHold();
    testPersistAndPins();
    testPersistClassification();
    testCarrierState();
    std::cout << "vehicleextra-test: OK\n";
    return 0;
}
