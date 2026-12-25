#pragma once
// Whether a hill, a rock or a house stands between the camera and a place the overlay draws. The overlay is drawn over the finished
// picture (overlay.h), so a ring in the next valley shone through the mountain as if it lay on this side of it. The game's own ray
// (groundz.h RayCast) says what is in the way. Such a place is drawn faint and not left out: he has to find it, and to build there.
// Some rays a tick, the places looked at longest ago first; each place fades over in a few looks.
#include "groundz.h"
#include "overlay.h"
#include <array>
#include <cstdint>
#include <map>
namespace mod::sight {
using Vec3=overlay::Vec3;
constexpr float Through=.24f;                                    // how much of it shows through what is in front
constexpr double FromM=3.5,ShortM=2.0,FarM=450,LiftM=.6;         // a hit nearer the camera is Sam or a leaf beside it, one so near the place its own ground; further than FarM no ground is loaded to hit
constexpr unsigned Budget=12;constexpr uint64_t AgainMs=400,ForgetMs=3000;   // a ray over open country takes about 50 us: together under 1 ms a tick
class Board {
public:
    float of(const Vec3& place,uint64_t now,float yet=1);        // 1 in the open, down to Through behind something; not looked at yet: `yet`
    // Whether anything is in the way, for the places asked for lately: the rays cast now.
    unsigned look(const Vec3& eye,const groundz::RayCast&,uint64_t now,unsigned budget=Budget);
    // hides: something to pick up that is behind a hill or a house is not seen at all (who plays has to find it), else faintly (who builds).
    void paint(overlay::Scene&,uint64_t now,bool hides=false);   // every ring's edge (of a fine one every second place, the ones between as their neighbours) and every line's points
    size_t size() const {return seen_.size();}
    size_t hidden() const;
private:
    struct Entry { Vec3 at{};float shown=1,goal=1;uint64_t asked=0,cast=0; };
    std::map<std::array<int,3>,Entry> seen_;
};
bool blocked(const Vec3& eye,const Vec3& place,const groundz::RayCast&);
}
