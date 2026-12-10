#pragma once
// Smaller vehicle helpers and pins (Stranded Together F5):
//   - Vehicle battery read/clamp/sync and notify (0x2f5a260, entity +0x5a4).
//   - Floating-carrier (DSCartGameActor, actor type 9) chain root walk and N-player hold classification
//     (entity +0x77c puller, +0x774 towed cart, +0x314 own actor id, actor teleport 0x22f8d90).
//   - Garage store export (0x2d6eea0) and 150 m unowned-vehicle persistence rule (0x2f70020).
//
// From Stranded Together (TrollTaylor/stranded-together@937adbe): native/mod/carrier_rules.hpp,
// carrier_share.cpp, vehicle_drive.cpp, truck_v3.cpp, docs/real-partner-body.md, docs/coop-session.md.
#include "codepins.h"
#include "discovery.h"
#include "gamelayout.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace mod::vehicleextra {

constexpr uint64_t BatteryNotifyRva = 0x2f5a260;
// Pin only: the receiver is RTTI<VehicleEntity> and the call drives the garage manager [0x7bf5798], but neither
// native input is proven here, so nothing calls it and no garage state is exported. Unknown until a live probe.
constexpr uint64_t GarageExportRva = 0x2d6eea0;
constexpr uint64_t PersistCheckRva = 0x2f70020;
constexpr uint64_t ActorTeleportRva = 0x22f8d90;

constexpr uint64_t BatteryOffset = 0x5a4;
constexpr uint64_t BatteryNotifyFlagOffset = 0x48;
constexpr uint64_t CartPullerOffset = 0x77c;
constexpr uint64_t CartBehindOffset = 0x774;
constexpr uint64_t EntityActorIdOffset = 0x314;
constexpr uint64_t EntityParentOffset = 0x70;

constexpr uint32_t NoActor = game::GameActor::NoActor;  // 0x1fffff
constexpr uint32_t CartTypeMask = 0x1fe000u;
constexpr uint32_t CartTypeValue = 0x12000u;  // actor type 9: DSCartGameActor
constexpr int MaxCartChain = 8;
constexpr double PersistDistanceM = 150.0;
constexpr double TruckFallRuinMinM = 38.0;

// ---- Battery helpers
float clampBattery(float value, float maxBattery = 100.0f);
bool shouldSyncBattery(float current, float target, float minDelta = 0.01f);
// Entity +0x5a4, read only. The caller must have checked that vehicleEntity is the verified vehicle (never a raw
// actor pointer or an unvalidated parent). `shouldSyncBattery` has no verified write path yet, so nothing applies it.
std::optional<float> readBattery(const discovery::Sampler&, uint64_t vehicleEntity);

// ---- Floating-carrier chain & hold classification
bool isCartId(uint32_t actorId);
uint32_t rootOfChain(uint32_t pullerId, const std::function<uint32_t(uint32_t)>& nextPuller);

enum class CarrierHold : uint8_t { None = 0, Sam, Ride, Vehicle, Other };
const char* holdName(CarrierHold);

struct CarrierHoldIn {
    uint32_t rootId = NoActor;
    uint32_t localSamId = NoActor;
    bool samRides = false;
    bool towedByOwnedVehicle = false;
};
CarrierHold classifyHold(const CarrierHoldIn& in);

// ---- 150 m unowned-vehicle persistence rule (0x2f70020)
bool withinPersistRange(double distM);

// ---- Static code pins (build 13300582)
codepins::Table pins();
std::string verify(const discovery::Sampler&);

}  // namespace mod::vehicleextra
