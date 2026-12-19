#pragma once
// Structures in a boss trap's tar (trap option `tar.structures`, trapopts.h): `sink`, the game's way, or `spare`, the
// default: they stay up. Build 13300582; game_offsets.md, "What a catcher fight's tar does to structures". In
// development, 2026-11-26: game-free tests only.
//
// The game ticks every structure (0x2cc4db0) and calls it in tar while a catcher fight runs and the tar value at its
// point (0x298e110, the one tar pool every fight shares) is above 0: it then queues the structure's sink event and sets
// its in-tar flag (object +0xaa bit 2); once the value is 0 again, the rise event. Nothing is written to its durability,
// level or saved place. install() sends that one call (0x2cc4eea) through a stub in the padding at 0x2cc4da0 to the mod,
// which answers 0 for a point inside a spared circle: the live traps of a catcher kind with tar.structures=spare, around
// their point. Vehicles, cargo and the porter read the tar as before (the function's other callers are not touched).
// Where a sink trap and a spare trap overlap, spare wins inside the spare trap's circle; the game's own fights sink
// structures as before, outside every circle.
//
// Default spare (docs/design/boss-trap-options.md): a trap is the players' toy, not the story; the structures near it are
// often other players' (shared through the strand server), and with sink an instant despawn stands every sunk structure
// up in one frame (live: a jump ramp "somersaulted" row after row).
//
// Lab (puppet.cargo, stamped): structstate X Y R [mark] STAMP   the structures within R m of X, Y (ground plane):
//   STRUCTSTATE row=ask x y r hook spared circles marked
//   STRUCTSTATE row=struct id type category owner state level x y z dist up_x up_y up_z tilt sink_m in_tar durability
//                          moved_m tilt_change changed        (one per structure, nearest first, at most MaxRows)
//   STRUCTSTATE row=end structures in_tar changed
// x, y, z, up, tilt: the structure's entity as shown (+0xc8 place, +0xe0 rotation rows: right, forward, up), else its
// record; tilt the up row's angle from vertical (degrees); sink_m the record's height minus the shown height; in_tar the
// game's flag; durability +0xd8. `mark` keeps each structure's shown place and tilt; later reads say how far it moved
// (moved_m, 3D), how much its tilt changed and changed=1 when either is past ChangedM / ChangedDeg (0 when not marked: -).
// hook: on, off (not asked yet) or failed; spared: the tar answers the mod turned to 0 so far; circles: spared circles now.
#include "mstate.h"
#include "spawnreg.h"
#include "trapopts.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::discovery {class Sampler;}
namespace mod::tarstructs {
// The call site, its stub and the function it calls (rvas); SiteBytes are the 15 bytes from Site-10 (xor edx,edx;
// lea rcx,[rsp+0x98]; call 0x298e110).
constexpr uint64_t Site=0x2cc4eea,Stub=0x2cc4da0,TarValue=0x298e110;
constexpr std::array<uint8_t,15> SiteBytes{{0x33,0xd2,0x48,0x8d,0x8c,0x24,0x98,0x00,0x00,0x00,0xe8,0x21,0x92,0xcc,0xff}};
constexpr std::array<uint8_t,8> TarValueHead{{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b}};
// The Xbox app's build (another compile; docs/design/xbox.md) inlines the tar value function into the structure tick: there
// the tick calls the tar pool's sample 0x2e2f0a0 (its pair; it reads its pool itself, rcx unused) with the point in rdx
// (lea rdx,[rsp+0x30]; call) and divides the answer by the same constant, so the same call site (the map's place for Site)
// is sent to hookSample, which answers 0 inside a spared circle as hook() does. XboxSiteBytes are the 10 bytes from Site-5.
constexpr uint64_t TarSample=0x2e2f0a0;
constexpr std::array<uint8_t,10> XboxSiteBytes{{0x48,0x8d,0x54,0x24,0x30,0xe8,0x69,0x79,0x1d,0x00}};
constexpr std::array<uint8_t,7> XboxSampleHead{{0x48,0x83,0xec,0x78,0x48,0x8b,0x05}};
constexpr const char* Kinds="titan,whale,octopus,quad,ghost";   // the catcher kinds: their fights flood the shared tar pool
constexpr double SpareRadiusM=600,EncounterMarginM=100;        // a spared circle: 600 m, or tar.encounter + 100 m when larger
constexpr uint64_t LingerMs=30000;                             // kept so long after the trap is gone (its tar drains)
constexpr size_t MaxCircles=32,MaxRows=64;
constexpr double ChangedM=0.5,ChangedDeg=2;
struct Circle {double x=0,y=0,r=0;bool operator==(const Circle& o)const{return x==o.x&&y==o.y&&r==o.r;}};
// Whether a trap spares structures: a catcher kind with tar.structures spare (the default).
bool spares(const std::string& kind,const trapopts::Options&);
double radius(const trapopts::Options&);
bool inside(const std::vector<Circle>&,double x,double y);
// The spared circles from the registry's groups, each tick: a group placing, alive or releasing spares; a gone one
// still LingerMs; a refused or queued one does not (nothing of it is in the world).
class Tracker {
public:
    std::vector<Circle> step(const std::map<uint32_t,spawnreg::Group>&,uint64_t now);
private:
    struct Seen {Circle c;uint64_t until=0;};std::map<uint32_t,Seen> seen_;
};
// The table the hook reads on the game thread: a seqlock (no allocation, no lock). publish() from one thread only.
void publish(const std::vector<Circle>&);
std::vector<Circle> published();
bool spared(double x,double y);   // inside a published circle (false while a publish is half written)
uint64_t sparedCount();
// Windows: the stub and the call site written (once); throws why not. Elsewhere: throws.
void install(discovery::Sampler&);
bool installed();
// The checks install() makes of the game's code before it writes: "" when this build's (xbox: the Xbox build's) call
// site and function are there, else why not. xboxBuild: whether the sampler's build is the Xbox app's.
std::string checkSite(const discovery::Sampler&,bool xbox);
bool xboxBuild(const discovery::Sampler&);
// The hook itself (what the stub jumps to): the game's tar value at p (3 f64), 0 inside a published circle.
float hook(const double* p,uint64_t entity);
using TarFn=float(*)(const double*,uint64_t);
void useTarValue(TarFn);   // the function hook() asks (install() sets the game's; the tests a fake)
// The Xbox build's hook: the tar pool's sample at p (rdx), 0 inside a published circle.
float hookSample(uint64_t unused,const double* p);
using SampleFn=float(*)(uint64_t,const double*);
void useTarSample(SampleFn);

// ---- structstate ----
struct Ask {double x=0,y=0,r=0;bool mark=false;};
std::optional<Ask> parse(const std::string&,const std::string& stamp);
using Rotation=std::array<float,9>;   // rows: right, forward, up
double tilt(const Rotation&);         // degrees from vertical of the up row; NaN when the row is not a direction
struct Row {
    uint32_t id=0;uint8_t type=0,category=0,owner=0,state=0;uint32_t level=0;
    std::array<double,3> recordAt{};Rotation recordRot{};   // the record (saved)
    std::optional<std::array<double,3>> shownAt;std::optional<Rotation> shownRot;   // its entity (shown)
    std::optional<bool> inTar;std::optional<double> durability;
};
struct Mark {std::array<double,3> at{};double tilt=0;};
// The rows within the ask (ground distance), nearest first, at most MaxRows.
std::vector<Row> select(const std::vector<Row>&,const Ask&);
std::string askLine(const Ask&,const std::string& hook,uint64_t spared,size_t circles,size_t marked);
std::string rowLine(const Row&,const Ask&,const std::map<uint32_t,Mark>& marks);
std::string endLine(const std::vector<Row>&,const std::map<uint32_t,Mark>& marks);
Mark markOf(const Row&);
bool changed(const Row&,const Mark&);
}
