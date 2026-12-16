#pragma once
// Is a placement point a place a body can stand: not under the ground, not inside a rock or a wall (owner, 2026-12-17:
// "how can we better detect obstacles and spawns in walls and underground"). The rays are groundz.h's physics query
// (RayCast); everything here is pure logic over it, tested against a fake world (spotcheck_test.cpp).
//
// classify(P), P a body's feet:
//  - a vertical ray from TopM above P down to DownM below it: its highest hit is the surface over the point; `support` is
//    a hit at the point's own height (SupportBelowM below .. UnderM above). Nothing hit: NoGround (open water, not streamed
//    in, a cliff edge).
//  - the highest hit more than UnderM over P: with no support, P is under the ground (Underground). With support, a ray
//    from P up to that surface: no hit means P is inside the body whose top that is (the physics query reports no hit
//    from inside a shape: a rock); a hit within RoofM is a low roof; both Inside. A higher roof (a bridge, a canopy) is
//    not judged.
//  - ClosedOf of Dirs horizontal rays at chest height (ChestM, OutM long) hitting within CloseM: Inside (walled in).
//  - else Clear.
// Not seen: a point inside a body taller than TopM over it and wider than CloseM all round (a cliff's inside): every ray
// starts inside it.
// nudge(P): P when it is Clear; else the nearest Clear point on rings around it (Rings, NudgeDirs directions each),
// each candidate first set on the ground within StepM of P's height, a ring's points level with P (LevelM) preferred, then
// the most open; P unchanged (moved false) when none is Clear. The
// spawn paths nudge and log a warning; they never refuse (owner rule: no new hard refusals without a player-safety reason).
#include "groundz.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mod::spotcheck {
using Vec3=groundz::Vec3;
constexpr double TopM=60,DownM=3,UnderM=0.3,SupportBelowM=0.5,RoofM=2.0,ChestM=1.2,CloseM=0.5,OutM=1.0,StepM=2.0;
constexpr int Dirs=8,ClosedOf=6;
// The layer the spawn paths and the lab line judge with (groundz.h WalkLayer: what a walking porter collides with).
constexpr uint32_t SpotLayer=groundz::WalkLayer;
constexpr std::array<double,4> Rings={0.75,1.5,2.5,4.0};
constexpr int NudgeDirs=8;
constexpr double NudgeMaxM=4.0,LevelM=0.5;
enum class Verdict {Clear,Underground,Inside,NoGround,Unknown};
const char* name(Verdict);
struct Spot {
    Verdict verdict=Verdict::Unknown;
    double above=0;          // the highest surface over the point, metres above it (0: none over it)
    bool support=false;      // a surface at the point's own height
    int closed=0,asked=0;    // horizontal directions closed, of those cast (an early stop casts fewer)
    double roof=-1;          // metres to a roof straight up (-1: none seen)
    std::string why;
};
// The judgement of one point (layer: the query's collision layer, groundz.h).
Spot classify(const groundz::RayCast&,const Vec3& p,uint32_t layer);
struct Nudge {
    Vec3 at{};               // where to place: the point itself, or the nearest Clear point
    bool moved=false;
    double metres=0;         // how far it moved (horizontal)
    Spot spot;               // the point's own judgement
    Spot after;              // the chosen point's (== spot when not moved)
    int tried=0;             // candidates judged
};
// The point (Clear or no query), else the nearest Clear point within NudgeMaxM, else the point unchanged.
Nudge nudge(const groundz::RayCast&,const Vec3& p,uint32_t layer);
// The candidates around P, nearest first (ring by ring, NudgeDirs each, every other ring turned half a step).
std::vector<Vec3> candidates(const Vec3& p);
// `spotcheck X Y Z;X Y Z;... STAMP`: nullopt: not this line.
std::optional<std::vector<Vec3>> parse(const std::string&,const std::string& stamp);
// The lab line's answer for one point: `SPOTCHECK X Y Z verdict V above A support 0|1 closed C/N roof R nudged X Y Z
// moved M after V2 tried T why ...` (no newline).
std::string row(const Vec3& p,const Nudge&);
// The spawn paths' warning (empty when the point was Clear): what was found and where the point went.
std::string warning(const Vec3& p,const Nudge&);
}
