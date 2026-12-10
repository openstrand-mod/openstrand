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
    // 150 m persistence rule (kills VEHICLEEXTRA_PERSIST_RANGE).
    assert(withinPersistRange(150.0));
    assert(!withinPersistRange(150.1));
    assert(!withinPersistRange(-1.0));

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
}  // namespace

int main() {
    testBattery();
    testCarrierChainAndHold();
    testPersistAndPins();
    std::cout << "vehicleextra-test: OK\n";
    return 0;
}
