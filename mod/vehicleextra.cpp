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
#ifdef MUTANT_VEHICLEEXTRA_PERSIST_NONSTRICT
    return distM <= PersistDistanceM;
#else
    return distM < PersistDistanceM;  // the game: squared distance strictly below 150^2
#endif
#endif
}

std::optional<float> persistDistanceSquared(const std::array<double, 3>& actor,
                                            const std::array<double, 3>& player) {
    for (double v : actor) if (!std::isfinite(v)) return std::nullopt;
    for (double v : player) if (!std::isfinite(v)) return std::nullopt;
    // 0x2f70020 converts each difference to f32 and uses vdpps, so the squares and the sum are f32.
    const float dx = static_cast<float>(actor[0] - player[0]);
    const float dy = static_cast<float>(actor[1] - player[1]);
    const float dz = static_cast<float>(actor[2] - player[2]);
    const float squared = dx * dx + dy * dy + dz * dz;
    if (!std::isfinite(squared)) return std::nullopt;
    return squared;
}

CarrierState readCarrierState(const discovery::Sampler& s, uint64_t actor, uint8_t kind) {
    CarrierState out;
    if (kind != 1 && kind != 2) return out;  // bike, truck: only these carry the vehicle carrier
    if (actor < 0x10000 || actor >= 0x0000800000000000ull || (actor & 7)) return out;
    uint64_t record = 0;
    if (!s.read(actor + CarrierRecordOffset, &record, sizeof(record))) return out;
    if (!record) { out.read = CarrierRead::Absent; return out; }
    if (record < 0x10000 || record >= 0x0000800000000000ull || (record & 7)) return out;
    uint8_t type = 0;
    uint32_t id = 0, actorId = 0;
    if (!s.read(record + CarrierTypeOffset, &type, sizeof(type)) ||
        !s.read(record + CarrierIdOffset, &id, sizeof(id)) ||
        !s.read(actor + game::GameActor::Id, &actorId, sizeof(actorId)))
        return out;
#ifndef MUTANT_VEHICLEEXTRA_CARRIER_NO_TYPE
    const uint8_t want = kind == 1 ? CarrierTypeBike : CarrierTypeTruck;
    if (type != want) return out;
#endif
#ifndef MUTANT_VEHICLEEXTRA_CARRIER_NO_ID
    if (id != actorId) return out;
#endif
    uint32_t used = 0;
    if (!s.read(record + CarrierUsedOffset, &used, sizeof(used))) return out;
    float value = 0.0f;
    static_assert(sizeof(value) == sizeof(used), "carrier field must be 4 bytes");
    std::memcpy(&value, &used, sizeof(value));
    out.read = CarrierRead::Known;
    out.type = type;
    out.usedRaw = used;
    out.used = value;
    out.finite = std::isfinite(value);
#ifndef MUTANT_VEHICLEEXTRA_CARRIER_ANY_SIGN
    out.usedPositive = out.finite && value > 0.0f;
#else
    out.usedPositive = used != 0;  // wrong: the game compares as f32 and ignores NaN
#endif
    return out;
}

// ---- Native garage storage (read-only exact manager/vehicle proof)
namespace {
bool canonicalPointer(uint64_t p) {
    return p >= 0x10000 && p < 0x0000800000000000ull && (p & 7) == 0;
}
bool validGarageActorId(uint32_t id) {
    return id > 0 && id < game::GameActor::NoActor;
}
bool anyGuidByte(const std::array<uint8_t, 16>& guid) {
    for (uint8_t b : guid) if (b) return true;
    return false;
}
void readActorIdentity(const discovery::Sampler& s, uint64_t actor, GarageVehicle& out) {
#ifndef MUTANT_VEHICLEEXTRA_GARAGE_NO_GUID
    out.guidKnown = s.read(actor + game::VehicleGameActor::Guid, out.guid.data(), out.guid.size());
#endif
    out.flagsKnown = s.read(actor + game::VehicleGameActor::Flags, &out.flags, sizeof(out.flags));
}
GarageVehicle readGarageSlot(const discovery::Sampler& s, uint64_t manager, uint64_t slotOffset) {
    GarageVehicle out;
    uint64_t actor = 0;
    if (!s.read(manager + slotOffset, &actor, sizeof(actor))) return out;
    if (!actor) { out.read = GarageRead::Empty; return out; }
    if (!canonicalPointer(actor)) return out;
    uint64_t actorVtable = 0;
    if (!s.read(actor, &actorVtable, sizeof(actorVtable))) return out;
    uint32_t actorId = 0;
    if (!s.read(actor + game::GameActor::Id, &actorId, sizeof(actorId)) || !validGarageActorId(actorId)) return out;
    out.actor = actor;
    out.actorId = actorId;
    out.actorVtableRva = actorVtable >= s.base ? actorVtable - s.base : 0;
    out.kind = garageKindOfVtable(out.actorVtableRva);
    if (!out.kind) return out;  // not a DSVehicle*GameActor: the manager slot is not an exact vehicle actor
    readActorIdentity(s, actor, out);
    uint64_t weak = 0;
    if (!s.read(actor + game::GameActor::EntityWeak, &weak, sizeof(weak))) return out;
    if (!weak) { out.read = GarageRead::Actor; return out; }
    if (weak < game::WeakPtrRTTITarget::Bias) return out;
    const uint64_t entity = weak - game::WeakPtrRTTITarget::Bias;
    if (!canonicalPointer(entity)) return out;
    uint64_t vtable = 0;
    uint32_t entityActorId = 0;
    if (!s.read(entity, &vtable, sizeof(vtable)) ||
        !s.read(entity + game::Entity::ActorId, &entityActorId, sizeof(entityActorId)))
        return out;
    const uint64_t vtableRva = vtable >= s.base ? vtable - s.base : 0;
    const uint8_t kind = garageKindOfVtable(vtableRva);
#ifndef MUTANT_VEHICLEEXTRA_GARAGE_ANY_VTABLE
    if (!kind) return out;  // not a DSVehicle* body: the manager slot cannot name a vehicle we accept
#endif
#ifndef MUTANT_VEHICLEEXTRA_GARAGE_NO_ACTOR_ID
    if (entityActorId != actorId) return out;
#endif
    out.read = GarageRead::Vehicle;
    out.entity = entity;
    out.vtableRva = vtableRva;
    out.kind = kind;
    return out;
}
}  // namespace

const char* garageReadName(GarageRead r) {
    switch (r) {
        case GarageRead::Empty: return "empty";
        case GarageRead::Actor: return "actor";
        case GarageRead::Vehicle: return "vehicle";
        case GarageRead::Unknown: return "unknown";
    }
    return "unknown";
}

const char* garageSlotName(GarageSlot s) {
    return s == GarageSlot::Storing ? "storing" : "lift";
}

uint8_t garageKindOfVtable(uint64_t vtableRva) {
    if (vtableRva == game::DSVehicleMotorbike::Vtable || vtableRva == game::DSVehicleMotorbikeGameActor::Vtable)
        return GarageKindBike;
    if (vtableRva == game::DSVehicleTruck::Vtable || vtableRva == game::DSVehicleTruckGameActor::Vtable)
        return GarageKindTruck;
    if (vtableRva == game::DSVehicleSpeedCar::Vtable || vtableRva == game::DSVehicleSpeedCarGameActor::Vtable)
        return GarageKindCar;
    return 0;
}

GarageState readGarage(const discovery::Sampler& s) {
    GarageState out;
    uint64_t manager = 0;
    if (!s.read(s.base + GarageManagerRva, &manager, sizeof(manager))) return out;
    if (!manager || !canonicalPointer(manager)) return out;
    out.manager = manager;
    out.managerKnown = true;
    uint32_t status = 0;
    if (s.read(manager + GarageStatusOffset, &status, sizeof(status))) {
        out.statusKnown = true;
        out.status = status;
#ifndef MUTANT_VEHICLEEXTRA_GARAGE_NO_STATUS
        out.storingDeclared = (status & GarageStatusStoringBit) != 0;
#endif
    }
    uint8_t state = 0;
    if (s.read(manager + GarageStateOffset, &state, sizeof(state))) {
        out.stateKnown = true;
        out.stateByte = state;
    }
#ifdef MUTANT_VEHICLEEXTRA_GARAGE_SLOT_SWAP
    out.lift = readGarageSlot(s, manager, GarageStoringActorOffset);
    out.storing = readGarageSlot(s, manager, GarageLiftActorOffset);
#else
    out.lift = readGarageSlot(s, manager, GarageLiftActorOffset);
    out.storing = readGarageSlot(s, manager, GarageStoringActorOffset);
#endif
    return out;
}

const char* garageSameName(GarageSame s) {
    switch (s) {
        case GarageSame::Same: return "same";
        case GarageSame::Different: return "different";
        case GarageSame::Unknown: return "unknown";
    }
    return "unknown";
}

GarageSame compareGarageVehicle(const GarageVehicle& a, const GarageVehicle& b) {
#ifdef MUTANT_VEHICLEEXTRA_GARAGE_COMPARE_ANY
    (void)a;
    (void)b;
    return GarageSame::Same;
#else
    if (a.read == GarageRead::Unknown || b.read == GarageRead::Unknown) return GarageSame::Unknown;
    if (a.read == GarageRead::Empty || b.read == GarageRead::Empty)
        return a.read == b.read ? GarageSame::Same : GarageSame::Different;
    if (a.kind && b.kind && a.kind != b.kind) return GarageSame::Different;
    if (a.guidKnown && b.guidKnown && (anyGuidByte(a.guid) || anyGuidByte(b.guid))) {
#ifndef MUTANT_VEHICLEEXTRA_GARAGE_COMPARE_GUID_IGNORED
        return a.guid == b.guid ? GarageSame::Same : GarageSame::Different;
#endif
    }
    if (a.actorId && b.actorId) return a.actorId == b.actorId ? GarageSame::Same : GarageSame::Different;
    return GarageSame::Unknown;
#endif
}

const char* persistKeepName(PersistKeep k) {
    switch (k) {
        case PersistKeep::Always: return "always";
        case PersistKeep::Driven: return "driven";
        case PersistKeep::CarrierUsed: return "carrier-used";
        case PersistKeep::Near: return "near";
        case PersistKeep::Drop: return "drop";
        case PersistKeep::Unknown: return "unknown";
    }
    return "unknown";
}

PersistKeep classifyPersist(const PersistFacts& in) {
#ifndef MUTANT_VEHICLEEXTRA_PERSIST_LIVE_IGNORED
    if (!in.live) return PersistKeep::Drop;
#endif
#ifndef MUTANT_VEHICLEEXTRA_PERSIST_RELEASE_IGNORED
    if (in.releasePending) return PersistKeep::Drop;
#endif
#ifndef MUTANT_VEHICLEEXTRA_PERSIST_SOURCE_ANY
    const uint32_t source = in.flags & PersistSourceMask;
#else
    const uint32_t source = PersistSourceOnline;  // wrong: every live vehicle is treated as online
#endif
    if (source == 0 || source == 0x800u || source == 0x1800u) return PersistKeep::Always;
    if (source != PersistSourceOnline) return PersistKeep::Drop;  // unreachable with the 0x1800 mask, kept exact
#ifndef MUTANT_VEHICLEEXTRA_PERSIST_DRIVEN_IGNORED
    if (in.flags & PersistUsedBit) return PersistKeep::Driven;
#endif
    if (in.carrier.read == CarrierRead::Known && in.carrier.usedPositive) return PersistKeep::CarrierUsed;
    if (!in.distanceKnown) return PersistKeep::Unknown;
#ifdef MUTANT_VEHICLEEXTRA_PERSIST_UNKNOWN_DROP
    return PersistKeep::Drop;
#else
#ifndef MUTANT_VEHICLEEXTRA_PERSIST_NONSTRICT
    if (in.squaredDistanceM2 < PersistDistanceSquaredM2) return PersistKeep::Near;
#else
    if (in.squaredDistanceM2 <= PersistDistanceSquaredM2) return PersistKeep::Near;
#endif
    // A carrier record that could not be validated could still hold the positive field the game reads.
    return in.carrier.read == CarrierRead::Unknown ? PersistKeep::Unknown : PersistKeep::Drop;
#endif
}

codepins::Table pins() {
    return {
        {"vehicle_battery_notify", BatteryNotifyRva,
         {0x40, 0x53, 0x48, 0x83, 0xec, 0x30, 0xf6, 0x41, 0x48, 0x01, 0x48, 0x8b, 0xd9, 0x74, 0x1e, 0x45, 0x33, 0xc9},
         {{"xbox", {0xf6, 0x46, 0x48, 0x01, 0x74, 0x37, 0x45, 0x33, 0xc9, 0xc7, 0x44, 0x24, 0x20, 0x00, 0x00, 0x00, 0x00, 0x45, 0x33, 0xc0, 0x33, 0xd2, 0xb9, 0xde, 0x3c, 0xb7, 0x70, 0xe8, -1, -1, -1, -1, 0x83, 0x66, 0x48, 0xfe}}}},
        {"garage_store_export", GarageExportRva,
         {0x48, 0x83, 0xec, 0x28, 0x48, 0x83, 0x3d, 0xec, 0x68, 0xe8, 0x04, 0x00, 0x0f, 0x84, 0xbb, 0x00, 0x00, 0x00},
         {{"xbox", {0x48, 0x83, 0xec, 0x28, 0x48, 0x83, 0x3d, -1, -1, -1, -1, 0x00, 0x0f, 0x84, 0xce, 0x00, 0x00, 0x00}}}},
        // GetStoringVehicleToParking 0x2d6db60 and GetVehicleOnParkingLift 0x2d6dbb0: the exact manager global and slot
        // offsets the read-only proof uses. Only the rip displacements (4 bytes each) are wildcards. The Xbox build loads
        // the manager first, then the same steps (its manager slot is the map's place of 0x7bf5798).
        // The battery notify is inlined in the Xbox build: its row is the copy in the record's battery path (the map's
        // hand site); nothing calls it, it is pinned for the record layout (+0x48 bit 0) only.
        {"garage_get_storing_vehicle", 0x2d6db60,
         {0x45, 0x33, 0xc0, 0x48, 0x8b, 0xd1, 0x4c, 0x89, 0x01, 0x48, 0x8b, 0x05, -1, -1, -1, -1, 0x48, 0x85, 0xc0,
          0x74, 0x27, 0xf6, 0x80, 0xc0, 0x00, 0x00, 0x00, 0x01, 0x74, 0x1e, 0x48, 0x8b, 0x80, 0x70, 0x04, 0x00, 0x00,
          0x48, 0x85, 0xc0, 0x74, 0x12, 0x48, 0x8b, 0x40, 0x68, 0x48, 0x85, 0xc0, 0x48, 0x8d, 0x48, 0xe0, 0x49,
          0x0f, 0x44, 0xc8, 0x48, 0x89, 0x0a, 0xc3},
         {{"xbox", {0x48, 0x8b, 0x05, -1, -1, -1, -1, 0x45, 0x33, 0xc0, 0x4c, 0x89, 0x01, 0x48, 0x8b, 0xd1, 0x48, 0x85, 0xc0, 0x74, 0x27, 0xf6, 0x80, 0xc0, 0x00, 0x00, 0x00, 0x01, 0x74, 0x1e, 0x48, 0x8b, 0x80, 0x70, 0x04, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x12, 0x48, 0x8b, 0x40, 0x68, 0x48, 0x85, 0xc0, 0x48, 0x8d, 0x48, 0xe0, 0x49, 0x0f, 0x44, 0xc8, 0x48, 0x89, 0x0a, 0xc3}}}},
        {"garage_get_vehicle_on_lift", 0x2d6dbb0,
         {0x45, 0x33, 0xc0, 0x48, 0x8b, 0xd1, 0x4c, 0x89, 0x01, 0x48, 0x8b, 0x05, -1, -1, -1, -1, 0x48, 0x85, 0xc0,
          0x74, 0x1e, 0x48, 0x8b, 0x80, 0x60, 0x04, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x12, 0x48, 0x8b, 0x40, 0x68,
          0x48, 0x85, 0xc0, 0x48, 0x8d, 0x48, 0xe0, 0x49, 0x0f, 0x44, 0xc8, 0x48, 0x89, 0x0a, 0xc3},
         {{"xbox", {0x48, 0x8b, 0x05, -1, -1, -1, -1, 0x45, 0x33, 0xc0, 0x4c, 0x89, 0x01, 0x48, 0x85, 0xc0, 0x74, 0x1e, 0x48, 0x8b, 0x80, 0x60, 0x04, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x12, 0x48, 0x8b, 0x40, 0x68, 0x48, 0x85, 0xc0, 0x48, 0x8d, 0x50, 0xe0, 0x49, 0x0f, 0x44, 0xd0, 0x48, 0x89, 0x11, 0xc3}}}},
        {"vehicle_persist_check", PersistCheckRva,
         {0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xec, 0x40, 0x80, 0x79, 0x20, 0x00, 0x48, 0x8b, 0xf9, 0x74},
         {{"xbox", {0x40, 0x57, 0x48, 0x83, 0xec, 0x50, 0x80, 0x79, 0x20, 0x00, 0x48, 0x8b, 0xf9, 0x0f, 0x84, 0x34, 0x01, 0x00}}}},
        // The exact source-2 carrier branch of 0x2f70020 (no rip displacement in these bytes, so all are exact).
        {"vehicle_persist_carrier_check", PersistCarrierCheckRva,
         {0x85, 0xc9, 0x0f, 0x88, 0xea, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x87, 0x40, 0x01, 0x00, 0x00,
          0x48, 0x85, 0xc0, 0x74, 0x13, 0xc5, 0xfa, 0x10, 0x48, 0x0c, 0xc5, 0xf8, 0x57, 0xc0,
          0xc5, 0xf8, 0x2f, 0xc8, 0x0f, 0x87, 0xcb, 0x00, 0x00, 0x00},
         {{"xbox", {0x85, 0xd2, 0x78, 0xef, 0x48, 0x8b, 0x87, 0x40, 0x01, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x0f, 0xc5, 0xfa, 0x10, 0x48, 0x0c, 0xc5, 0xf8, 0x57, 0xc0, 0xc5, 0xf8, 0x2f, 0xc8, 0x77, 0xd4}}}},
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
