#pragma once
// The ground under a point, from the game's own physics query (game_offsets.md "The ground under a point"). Build
// 13300582. A spawn's height is no longer guessed: the registry, the Strandbox and the jobs snap each placement's point
// to the ground under it, and the lab line `groundz` logs it.
//
// The MULE actor's ground projection (its vt[+0x128] 0x2dc75b0 -> 0x2dd5400, what its teleport 0x2ad20a0 uses) casts a
// vertical ray with the physics query 0x1c20ce0(world, const double ray[6] {from x y z, to x y z}, Hit hits[N], N,
// Filter*, bool sorted) on the game thread and takes a hit's place (+0x08, three doubles) as the ground; its Filter is a
// 0x28-byte object (vtable image+0x3ba8938; +0x08 the collision layer, 0x4f for a MULE, its vt[+0x130] 0x264ec60;
// +0x0c 0xff; +0x18 an array the query may fill, its data at +0x20 freed after with 0x19d5870, as the filter's destructor
// 0x1a47ea0 does). A hit is 0x40 bytes: +0x00 the collidable, +0x08 the place.
//
// groundAt casts from a point TopM above the hint (or SkyZ when no height is given) down to DownM below it (or FloorZ)
// and takes the highest hit at or below the ray's top: the surface a body dropped there would land on. Nothing when no
// hit (ground not streamed in, open water...): the caller keeps the given height and says so.
//
// The same query casts any ray (`ray`, spotcheck.h): RayCast takes the query filter's collision layer
// (EPhysicsCollisionLayerGame: the filter asks "what would a body of this layer collide with"; the character mover
// PhysicsCharacterMoverProxy::vfunc_60 0x1c287d0 casts with its own layer, proxy+0x118 & 0x7f). A hit's collidable is a
// PhysicsInstance (the MULE projection reads its +0x30 Resource): its collision filter info is +0x58
// (get_CollisionFilterInfo 0x1c36160 -> 0x1c3e950), the layer its low 7 bits; its vtable says what kind it is.
#include "gamelayout.h"
#include "discovery.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::groundz {
using Vec3=std::array<double,3>;
constexpr uint64_t QueryFn=0x1c20ce0,FilterVtable=0x3ba8938,WorldSlot=0x578c140,FilterDtor=0x1a47ea0,ProjectionCall=0x2dd5ab5,FilterInfo=0x1c3e950;
constexpr uint32_t MuleLayer=0x4f,MaxHits=0x30;
// Layers (EPhysicsCollisionLayerGame) the lab line names; WalkLayer: what a walking porter collides with (Player).
constexpr uint32_t LandLayer=0x01;                       // the land itself; rocks and what is built have others (live 2026-12-24: 0x27)
constexpr uint32_t PlayerLayer=0x08,RayStaticLayer=0x2f,WalkLayer=PlayerLayer,NoLayer=0xffffffff;
constexpr size_t HitCollidable=0x00,InstanceFilterInfo=0x58;constexpr uint32_t LayerMask=0x7f;constexpr size_t HitSize=0x40,HitPlace=0x08,FilterSize=0x28;
constexpr double TopM=60,DownM=400,SkyZ=3000,FloorZ=-1000,Limit=200000;
// The native cast: the ray (from, to), the places of its hits (at most MaxHits); nothing when it could not run.
using Cast=std::function<std::optional<std::vector<Vec3>>(const Vec3& from,const Vec3& to)>;
// One hit of a ray: its place; the collidable's layer (NoLayer: unread) and vtable RVA (0: unread), and the collidable itself.
struct Hit {Vec3 at{};uint32_t layer=NoLayer;uint64_t kind=0,body=0;};
using RayCast=std::function<std::optional<std::vector<Hit>>(const Vec3& from,const Vec3& to,uint32_t layer)>;
// groundAt's Cast from a RayCast with that layer (the places only).
Cast placesOf(const RayCast&,uint32_t layer);
// The hit nearest the ray's start (nullopt for none, or no finite place).
std::optional<Hit> nearest(const std::vector<Hit>&,const Vec3& from);
// `ray X1 Y1 Z1 X2 Y2 Z2 [LAYER];... STAMP` (LAYER decimal or 0x hex, else WalkLayer; at most MaxRays): nullopt: not this line.
struct Ray {Vec3 from{},to{};uint32_t layer=WalkLayer;};
constexpr size_t MaxRays=64;
std::optional<std::vector<Ray>> parseRay(const std::string&,const std::string& stamp);
// The lab line's answer for ray I: `RAY I layer L hits N first X Y Z dist D hitlayer HL kind 0xVT`, `RAY I layer L hits 0
// clear`, or `RAY I failed the ground query did not run` (no newline).
std::string rayRow(size_t i,const Ray&,const std::optional<std::vector<Hit>>&);
struct Ground {double z=0;bool found=false;size_t hits=0;std::string source;};
// hint: the height given with the point, or nullopt.
Ground groundAt(const Cast&,double x,double y,std::optional<double> hint,double over=TopM);   // over: how far above the hint the ray starts
// The floor at a height that is known: where someone stood, what he pointed at, a place he chose. groundAt takes the highest surface within
// TopM of the hint, which under a roof is the roof. Here a surface at the height given counts when there is air for a man between it and what
// is above. The query reports a face from both sides, so a roof has an underside and a rock none: from inside a rock the first thing above is
// its top (live 2026-12-25: a distribution centre's gate, floor 154.44, underside 161.02, top 168.34; rocks beside it).
constexpr double HeadM=2.2,StepM=1.5;
Ground floorAt(const Cast&,double x,double y,double z);
// The land itself there, the highest of its faces up to LandUpM over z, whatever stands on it or lies in it. nullopt: not loaded, or no layers are read.
constexpr double LandUpM=400;
std::optional<double> landAt(const RayCast&,uint32_t layer,double x,double y,double z);
// The land there and how high whatever stands on it reaches (a roof, the top of a rock; the land where nothing does); and whether nothing but the land is between two places. Where the land has a hole (the way down into a
// distribution centre, live 2026-12-26) the lowest face there is stands for it.
struct Reach { double land=0,top=0; };
std::optional<Reach> reachAt(const RayCast&,uint32_t layer,double x,double y,double z);
bool freeOf(const RayCast&,uint32_t layer,const Vec3& from,const Vec3& to);
// The floor where the height is only a guess (a part of a ready job further along, the edge of a ring): as floorAt, but never inside the hill. A rock that
// is buried there has faces too, and the space between them passed for a room (live 2026-12-26: a ring put at 153.36 in one, the land 163.14 over it).
Ground floorOn(const RayCast&,uint32_t layer,double x,double y,double z);
// Whether a place lies under the land itself: a tunnel, a cellar. The floors around it do as well, and floorAt finds them.
bool inHill(const RayCast&,uint32_t layer,const Vec3& at);
// Where cargo can be laid out around a place so that whoever comes for it can take it, nearest first: floor that can be walked to around it (no
// step over LayStepM, nothing between at the height of a case), with room on each side. A distribution centre's terminal stands right at its
// place and the hatch of its cargo lift beside it: a case put against that slid under it (South Knot City, live 2026-12-28). Empty: no floor
// is loaded there, or the ground cannot be asked.
constexpr double LayGridM=0.7,LayReachM=3.3,LayStepM=0.25,LayHeightM=1,LayCaseM=0.5;
std::vector<Vec3> layPlaces(const Cast&,const Vec3& at);
// The highest hit at or below `top` (nullopt for none); the pure part of groundAt.
std::optional<double> highest(const std::vector<Vec3>& hits,double top);
// `groundz X Y [Z]` or `groundz X1 Y1 [Z1];X2 Y2 [Z2];...` STAMP: the points (Z NaN when not given); nullopt: not this line.
std::optional<std::vector<std::array<double,3>>> parse(const std::string&,const std::string& stamp);
// "" when the pinned code the native cast calls is there (the query, the free, the filter's vtable, the MULE projection's
// call); layersReadable: the hits' collision layer can be read (get_CollisionFilterInfo's body). Else why not.
std::string checkNative(const discovery::Sampler&,bool& layersReadable);
#ifdef _WIN32
RayCast nativeRay(discovery::Sampler&);   // throws when the pinned code differs; the sampler must outlive the cast
Cast native(discovery::Sampler&);         // placesOf(nativeRay, MuleLayer)
#endif
}
