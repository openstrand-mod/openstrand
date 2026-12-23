#pragma once
// A cargo train: wagons that float one behind the other on the way the vehicle came, on the ground, through a gate or in the air. Whoever takes a
// bend too fast loses the wagon that swings out, and all behind it. Every game works it out for itself from the vehicle's places, so nothing has
// to be sent. Pure; the wagons are pieces of scenery (rig.h). Axes: the game's (z up), metres and seconds.
#include "field.h"
#include <deque>
#include <optional>
#include <vector>
namespace mod::train {
using field::Vec3;
constexpr unsigned Most=20;                                  // wagons
constexpr double Pitch=4.9,Length=4,Floats=.5;               // from one to the next, a wagon's floor, its height over the way
constexpr double Holds=20,LetsGoS=.35,Slow=8;                // metres a second each second, sideways, for so long: it comes off; never slower than this
struct Place { Vec3 at{};Vec3 ahead{0,1,0};bool held=true; };   // the middle of its floor and the way it points; held: still in tow, else where it was left
class Train {
public:
    void step(double dt,const Vec3& at,const Vec3& nose,unsigned wagons,double hitch);   // hitch: how far behind the vehicle's middle the first one begins
    const std::vector<Place>& wagons() const {return wagons_;}
    unsigned held() const {unsigned n=0;for(auto& w:wagons_)n+=w.held;return n;}
    void reset(){way_.clear();wagons_.clear();swings_.clear();speed_=0;}
private:
    std::deque<Vec3> way_;std::vector<Place> wagons_;std::vector<double> swings_;double speed_=0;
    Vec3 behind(double metres) const;
};
}
