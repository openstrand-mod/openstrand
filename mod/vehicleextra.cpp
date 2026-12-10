#include "vehicleextra.h"
#include "carts.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

namespace mod::vehicleextra {

// The header's mask/value describe the same field as carts::cartId (unit bits 13..20 = 9); keep them checked.
static_assert((CartTypeValue & CartTypeMask) == CartTypeValue, "cart type mask/value disagree");

float clampBattery(float value, float maxBattery) {
    if (!std::isfinite(value) || !std::isfinite(maxBattery) || maxBattery <= 0.0f) return 0.0f;
#ifdef MUTANT_VEHICLEEXTRA_BATTERY_CLAMP
    return value;
#else
    return std::clamp(value, 0.0f, maxBattery);
#endif
}

bool shouldSyncBattery(float current, float target, float minDelta) {
    if (!std::isfinite(current) || !std::isfinite(target) || !std::isfinite(minDelta)) return false;
#ifdef MUTANT_VEHICLEEXTRA_BATTERY_DELTA
    return true;
#else
    return std::fabs(current - target) >= minDelta;
#endif
}

std::optional<float> readBattery(const discovery::Sampler& s, uint64_t vehicleEntity) {
    if (vehicleEntity == 0) return std::nullopt;
    float v = 0.0f;
    if (!s.read(vehicleEntity + BatteryOffset, &v, sizeof(v))) return std::nullopt;
    if (!std::isfinite(v)) return std::nullopt;
    return v;
}

bool isCartId(uint32_t actorId) {
    if (actorId == NoActor) return false;
#ifdef MUTANT_VEHICLEEXTRA_CART_ID_NO_MASK
    return actorId == CartTypeValue;
#else
    return carts::cartId(actorId);  // the carrier runtime's one identity: unit bits 13..20 are 9
#endif
}

uint32_t rootOfChain(uint32_t pullerId, const std::function<uint32_t(uint32_t)>& nextPuller) {
    uint32_t id = pullerId;
    std::set<uint32_t> seen;
    for (int i = 0; i < MaxCartChain && isCartId(id); ++i) {
#ifndef MUTANT_VEHICLEEXTRA_CHAIN_CYCLE
        if (!seen.insert(id).second) return NoActor;
#endif
        const uint32_t up = nextPuller ? nextPuller(id) : NoActor;
        if (up == NoActor) return NoActor;
        id = up;
    }
    return isCartId(id) ? NoActor : id;
}

const char* holdName(CarrierHold h) {
    switch (h) {
        case CarrierHold::None: return "none";
        case CarrierHold::Sam: return "sam";
        case CarrierHold::Ride: return "ride";
        case CarrierHold::Vehicle: return "vehicle";
        case CarrierHold::Other: return "other";
    }
    return "none";
}

CarrierHold classifyHold(const CarrierHoldIn& in) {
#ifndef MUTANT_VEHICLEEXTRA_HOLD_RIDE_IGNORED
    if (in.samRides) return CarrierHold::Ride;
#endif
    if (in.rootId == NoActor) return CarrierHold::None;
    if (in.localSamId != NoActor && in.rootId == in.localSamId) return CarrierHold::Sam;
    if (in.towedByOwnedVehicle) return CarrierHold::Vehicle;
    return CarrierHold::Other;
}

bool withinPersistRange(double distM) {
    if (!std::isfinite(distM) || distM < 0.0) return false;
#ifdef MUTANT_VEHICLEEXTRA_PERSIST_RANGE
    return distM <= PersistDistanceM * 2.0;
#else
    return distM <= PersistDistanceM;
#endif
}

codepins::Table pins() {
    return {
        {"vehicle_battery_notify", BatteryNotifyRva,
         {0x40, 0x53, 0x48, 0x83, 0xec, 0x30, 0xf6, 0x41, 0x48, 0x01, 0x48, 0x8b, 0xd9, 0x74, 0x1e, 0x45, 0x33, 0xc9}},
        {"garage_store_export", GarageExportRva,
         {0x48, 0x83, 0xec, 0x28, 0x48, 0x83, 0x3d, 0xec, 0x68, 0xe8, 0x04, 0x00, 0x0f, 0x84, 0xbb, 0x00, 0x00, 0x00}},
        {"vehicle_persist_check", PersistCheckRva,
         {0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xec, 0x40, 0x80, 0x79, 0x20, 0x00, 0x48, 0x8b, 0xf9, 0x74}},
    };
}

std::string verify(const discovery::Sampler& s) {
#ifdef MUTANT_VEHICLEEXTRA_PINS_UNCHECKED
    (void)s;
    return "";
#else
    return codepins::check(s, pins());
#endif
}

}  // namespace mod::vehicleextra
