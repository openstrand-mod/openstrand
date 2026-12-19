#pragma once
#include "codepins.h"
#include "discovery.h"
#include "localplayer.h"
#include <array>
#include <string>

namespace mod::vehicle {
// Pinned build 13300582. See game_offsets.md, "Vehicles" (riding = the porter is a child entity of a vehicle, live 2026-11-08).
// Read-only: no engine calls, heap scan, writes or actor creation.
enum class Kind {Unknown, None, Motorbike, Truck, Car};
// The wire's numbering of a kind (ds::VehicleKind; OnFoot for Unknown and None). The game's is game::vehicleType() of it.
ds::VehicleKind wireKind(Kind);
enum class Seat {Unknown, None, Driver, Passenger};
struct Observation {
    bool available=false, coherent=false, riding=false, speedAvailable=false;
    Kind kind=Kind::Unknown;
    Seat seat=Seat::Unknown;
    int seatIndex=-1; // 0 driver (a player always drives); -1 unknown/none.
    uint64_t sampledAtUs=0, porter=0, parent=0, vehicle=0;
    std::array<double,3> position{}; // Vehicle world transform, game axes (z up).
    std::array<float,9> rotation{};  // Row-major, same layout as Entity.
    double speed=0;                 // Magnitude of position delta / time; never native velocity.
    float battery=0;                // Vehicle entity +0x5a4, clamped to [0, 100]; read only when riding and verified.
    bool batteryAvailable=false;    // false: unreadable, non-finite, or no verified vehicle this sample.
    uint32_t variant=0;  // vehicle +0x4c8 (six-bit configuration), read when riding
    uint16_t appearance=0; // vehicle +0x664 (paint channels: bits 0-5 and 6-11), read when riding
    std::string reason="not read";
    unsigned expectedKindValue() const; // vehicle+0x4c4 (game::EVehicleType) written by the constructors: bike 3, truck 2, car 1
};

class Reader {
    const discovery::Sampler& sampler_;
    uint64_t previousPorter_=0, previousVehicle_=0, previousTime_=0;
    std::array<double,3> previousPosition_{};
public:
    static constexpr uint64_t ParentOffset=game::Entity::Parent, FirstChildOffset=game::Entity::FirstChild, NextSiblingOffset=game::Entity::NextSibling;
    static constexpr unsigned MaxChildren=64;
    static constexpr uint64_t MinGapUs=10000, MaxGapUs=500000;
    static constexpr double MaxSpeed=200; // Reject discontinuities; do not turn a teleport into speed.
    explicit Reader(const discovery::Sampler& s):sampler_(s) {}
    Observation read(uint64_t monotonicUs);                                 // resolves the local porter itself
    Observation read(uint64_t monotonicUs,const localplayer::Local&);       // the porter resolved this tick
    void reset();
};

// One-shot or bounded 60-second watch, at most four observations a second.
// A stale/malformed command cannot enable/disable a watch or cause a memory read.
class Monitor {
    Reader reader_;
    unsigned remaining_=0;
    uint64_t started_=0, last_=0;
    bool sampled_=false;
public:
    static constexpr uint64_t PeriodUs=250000, DurationUs=60000000;
    static constexpr unsigned MaxSamples=240;
    explicit Monitor(const discovery::Sampler& s):reader_(s) {}
    bool command(const std::string& content,const std::string& runStamp,uint64_t nowUs);
    std::string tick(uint64_t nowUs); // Empty when disabled/not due; otherwise one bounded "VEHICLE {json}\n" row.
};
std::string row(const Observation&);
// The four class type getters (`lea rax,[rip+type]; ret`, the same in both builds: only the displacement moves): "" when the getter at
// this pinned RVA has that shape in the running build.
const codepins::Table& getterPins();
std::string checkGetter(const discovery::Sampler&,uint64_t getter);
}
