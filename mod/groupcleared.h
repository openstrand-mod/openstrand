#pragma once
// Cleared areas in group play (config `group_cleared`; the server's world event `cleared`, rule `enemies`).
// When a catcher fight ends with its area cleared the game adds a cleared sphere to its catcher manager's list (x, y,
// radius, seconds left; spawners.h). Without this a game that did not run the fight, or show a copy of it, never has the
// sphere: BTs rain there again and a catcher can be started inside it. A game that sees a new sphere say it once; every
// other game of the same shared story writes it into its own list when none is there, with what is left of its seconds
// (the server holds the event as long as the sphere lasts, so a player who arrives later gets it too).
//
// Pure: the look (the list, the world, the area, whether the mod may write) comes in, the write goes out through `add`.
// Game thread. The native write is `append` below.
#include "groupevents.h"
#include "discovery.h"
#include <array>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::groupcleared {
using Sphere=std::array<float,4>;   // x, y, radius, seconds left (the game's list entry)
// Two spheres whose centres are this close are one area (the territory's centre is the same in every game; a float's
// rounding and a different load order are not).
constexpr double SameM=3.0;
// A sphere with this much time or less left is not written (it would be gone in the next tick).
constexpr double LeastSeconds=5.0;
// A sphere the list would not take is asked again this often, then left.
constexpr unsigned MaxTries=8;
groupevents::Event encode(const Sphere&,uint32_t area);
struct Decoded {Sphere sphere{};uint32_t area=0;};   // sphere[3] is the seconds left when it was said
std::optional<Decoded> decode(const groupevents::Event&);
// One look at this game.
struct Look {
    bool readable=false;                 // the list was read
    std::vector<Sphere> spheres;         // this game's cleared spheres
    uint64_t world=0;                    // changes with the porter or catcher manager (a load): learn the list again
    uint32_t area=65535;                 // the map area this porter is in (65535: unknown, nothing is written)
    bool quiet=false;                    // the mod is taking new spheres out of this list (a shown copy sent back): nothing is seen or written
    bool apply=true;                     // writes are allowed (not while a copy of the owner's fight is shown here: its end adds the sphere)
    std::array<double,3> here{};         // this porter, for the notice
};
struct Step {std::vector<groupevents::Event> say;std::vector<std::string> names;unsigned added=0,refused=0;};
class Group {
public:
    void hear(const std::vector<groupevents::Answer>&,uint64_t now);
    // `add` writes one sphere into the game's list and says whether it did.
    Step step(const Look&,uint64_t now,const std::function<bool(const Sphere&)>& add);
    size_t known() const {return known_.size();}
private:
    struct Heard {groupevents::Event event;uint64_t at=0;bool done=false,told=false;unsigned tries=0;};
    std::map<int64_t,Heard> heard_;
    std::vector<Sphere> known_;          // the spheres in this game's list as last seen (or written): not said
    std::vector<groupevents::Event> unsaid_;
    uint64_t world_=0;bool primed_=false,serverKnown_=false,on_=false;
};
// The native list (DSCatcherManager +0xa8 count, +0xac capacity, +0xb0 data; bt_layout.h). The write is the game's own
// append for a cleared fight (0x2a1c0e0): room in the array, the entry, then the count. A list with no room is grown with
// the game's own array grow (`grow`, 0x1907990, pinned by the caller; unset: no room is an answer).
struct Memory {
    std::function<bool(uint64_t,void*,size_t)> read;
    std::function<bool(uint64_t,const void*,size_t)> write;
    std::function<uint64_t(uint64_t list,int32_t count)> grow;
};
enum class Put : uint8_t { Done, Unreadable, Full, GrowFailed, WriteFailed };
const char* putText(Put);
constexpr int32_t MostSpheres=256;
constexpr uint64_t ArrayGrow=0x1907990;
Put append(const Memory&,uint64_t manager,const Sphere&);
}
