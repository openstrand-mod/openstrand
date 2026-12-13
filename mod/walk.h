#pragma once
// The recorded and circling walks of coop-swarm's stand-ins (swarm.cpp): a presence log's walk played back, its
// animation samples sent once per loop, and a walk around a circle. Pure logic, pinned by walk_test.cpp.
#include "../core/core.h"
#include <cmath>
#include <optional>
#include <string>
#include <vector>
namespace mod::walk {
constexpr double Pi=3.14159265358979323846;
constexpr double Walk=1.6,Run=3.6,Sprint=5.8;   // m/s
// One recorded row: adapter position, facing (radians) and time (ms from the first row).
struct Sample {double t=0;std::array<double,3> position{};double yaw=0;};
// Reads presence-*.jsonl lines ({"t_us":..,"local":{"available":true,"x":..,"y":..,"z":..,"yaw_deg":..}}); rows without
// an available local pose are skipped. Minimal parser for this one known shape.
std::vector<Sample> parseRecording(const std::string& text);
// The animation samples recorded beside it (record_animation: {"t_us":..,"animation":"<payload hex>"}), on the same
// time base (ms from the first available "local" row); malformed rows are skipped.
std::vector<std::pair<double,ds::Animation>> parseAnimations(const std::string& text);
// Which recorded animation sample to send now: the newest one at or before this moment of the (looping) recording that
// has not been sent yet, each at most once per loop (a resent one would repeat its pulses). One cursor per receiver.
struct AnimationCursor {
    long at=-1;double loop=-1;
    // ms: time into the replay; span: the recording's length in ms. The index to send, or -1 for nothing new.
    long due(const std::vector<std::pair<double,ds::Animation>>& samples,double ms,double span);
    void sent(long index){at=index;}
};
// What the mod sends other players (others.h): the animation controls only, not what he holds, his wheels or his carts.
ds::Animation controlsOnly(const ds::Animation&);
// coop-swarm --with-skeleton: the controls and the whole skeleton pose (skeleton.h) of a recorded sample, as a game with
// partner_skeleton sends them, so a crowd of stand-ins makes the receiving game pose every body (still no hands, wheels or carts).
ds::Animation controlsAndPose(const ds::Animation&);
// A stand-in on a circle (coop-swarm): angle 0 is +z from the centre, the walk goes towards +x first, and he faces
// the way he walks; while he stands he keeps the way he faced (at first: the centre). step() moves him `speed` m/s
// along the circle for dt seconds; with radius 0 he stands at the centre whatever the speed.
class CircleWalker {
public:
    CircleWalker(const std::array<double,3>& centre,double radius,double angle):centre_(centre),radius_(radius),angle_(angle),yaw_(std::remainder(angle+Pi,2*Pi)){}
    ds::State step(double speed,double dt);
    double walked() const {return walked_;}   // metres along the circle so far
private:
    std::array<double,3> centre_;double radius_,angle_,yaw_,walked_=0;
};
class Replay {
public:
    explicit Replay(std::vector<Sample> s):samples_(std::move(s)){}
    bool usable() const {return samples_.size()>=2;}
    std::array<double,3> first() const {return samples_.empty()?std::array<double,3>{}:samples_.front().position;}
    double span() const {return samples_.empty()?0:samples_.back().t;}   // ms; each loop starts with a jump
    // Elapsed ms since the replay started; it loops (the caller flags the jump at each seam, once).
    // origin: where the recording's first point is put.
    ds::State at(double ms,const std::array<double,3>& origin) const;
private:
    std::vector<Sample> samples_;
};
}
