#pragma once
// Smaller vehicle helpers and pins (Stranded Together F5):
//   - Vehicle battery read/clamp/sync and notify (0x2f5a260, entity +0x5a4).
//   - Floating-carrier (DSCartGameActor, actor type 9) chain root walk and N-player hold classification
//     (entity +0x77c puller, +0x774 towed cart, +0x314 own actor id, actor teleport 0x22f8d90).
//   - Garage store export (0x2d6eea0) and the exact save filter of the 150 m unowned-vehicle rule (0x2f70020):
//     source 0/1/3 always, source 2 when driven, when its carrier record +0x140 +0xc reads as f32 > 0, or when
//     its 3D squared distance to the player is strictly below 22500.0 (= 150 m). The carrier record field's own
//     meaning is not proven ("used count" in the atlas); the reader reports unknown when it cannot validate it.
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
// 0x2f70081..0x2f700a7 in 0x2f70020, the exact source-2 branch: `test ecx,ecx; js keep` (bit 31 driven), then
// `mov rax,[rdi+0x140]; test rax,rax; je distance; vmovss xmm1,[rax+0xc]; vxorps xmm0,xmm0; vcomiss;
// ja keep` (a floating-point comparison of the carrier record field against 0.0).
constexpr uint64_t PersistCarrierCheckRva = 0x2f70081;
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
constexpr float PersistDistanceSquaredM2 = 22500.0f;  // 150 * 150, 3D, compared with strict <
constexpr double TruckFallRuinMinM = 38.0;

// ---- The game's save filter (0x2f70020), exactly
// The actor's live byte +0x20 and release-pending bit +0x19e bit 3 are checked before the source; its source is
// bits 11-12 of +0x198 (0x1800 mask): 0, 1 (0x800) and 3 (0x1800) are always written, 2 (0x1000) is online.
// For online vehicles bit 31 of +0x198 ("driven by this porter") keeps it; otherwise the game reads the cargo
// carrier record at +0x140 and, when the pointer is non-null and the 32-bit field at +0xc compares as f32 > 0.0f,
// keeps the vehicle; otherwise it keeps it only when the squared 3D distance to the player is strictly < 22500.
constexpr uint32_t PersistSourceMask = 0x1800u;
constexpr uint32_t PersistSourceOnline = 0x1000u;
constexpr uint32_t PersistUsedBit = 0x80000000u;  // the game uses the sign bit of +0x198
constexpr uint64_t CarrierRecordOffset = 0x140;
constexpr uint64_t CarrierTypeOffset = 0x0;    // carrier type: 3 truck, 4 bike (0x2cd4c80(3)/(4) at spawn)
constexpr uint64_t CarrierUsedOffset = 0xc;    // read by 0x2f70020 as f32; "used count" in the atlas, meaning unproven
constexpr uint64_t CarrierIdOffset = 0x38;     // carrier id, set to the actor's +0x8 at spawn
constexpr uint64_t ReleasePendingOffset = 0x19e;  // bit 3
constexpr uint8_t CarrierTypeTruck = 3;
constexpr uint8_t CarrierTypeBike = 4;

enum class CarrierRead : uint8_t { Unknown = 0, Absent, Known };
struct CarrierState {
    CarrierRead read = CarrierRead::Unknown;  // Unknown: pointer or record unreadable/does not validate
    uint8_t type = 0;
    uint32_t usedRaw = 0;
    float used = 0.0f;
    bool finite = false;
    bool usedPositive = false;  // exact game test: isfinite(used) && used > 0.0f (unordered is not >)
};
// Bounded read of actor +0x140 (8 bytes), carrier +0 (type), +0x38 (id), actor +0x8 (id) and carrier +0xc (4 bytes)
// only. The record must be canonical, 8-byte aligned, of the kind's carrier type, and its id must equal the actor's
// GameActor id; otherwise the result is Unknown and no further pointer is followed. `kind` is 1 bike, 2 truck.
CarrierState readCarrierState(const discovery::Sampler&, uint64_t actor, uint8_t kind);

enum class PersistKeep : uint8_t { Unknown = 0, Always, Driven, CarrierUsed, Near, Drop };
const char* persistKeepName(PersistKeep);
struct PersistFacts {
    bool live = false;
    bool releasePending = false;
    uint32_t flags = 0;                 // actor +0x198
    CarrierState carrier;
    bool distanceKnown = false;
    float squaredDistanceM2 = 0.0f;     // 3D, as the game's cvtpd2ps + dpps
};
// The 0x2f70020 answer for one actor. Unknown only when the outcome cannot be decided: an online (source 2)
// vehicle that is not driven, whose carrier state is Unknown, and whose distance is not known or is not near.
PersistKeep classifyPersist(const PersistFacts&);

// 3D squared distance in f32 as the game computes it; nullopt on a non-finite coordinate. Not the plan's decision by
// itself: compare with PersistDistanceSquaredM2 using strict <.
std::optional<float> persistDistanceSquared(const std::array<double, 3>& actor,
                                            const std::array<double, 3>& player);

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
// The game compares squared distances in f32 with `<`; this helper does the same on a 3D distance in metres.
bool withinPersistRange(double distM);

// ---- Static code pins (build 13300582)
codepins::Table pins();
std::string verify(const discovery::Sampler&);

}  // namespace mod::vehicleextra
