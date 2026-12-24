#pragma once
// How a monster moves that a player leads (docs/design/wild.md): somebody rides on its back, or is it. Its own mind sleeps; the stick says where it
// goes, as it does for Sam: away from the camera, to its sides, back. It turns no faster than something so large can, walks a bend rather than sideways,
// strikes when it is told to and cannot do much else meanwhile. What moves is a place, a heading and the numbers its animations go by; the glue
// (mod_runtime_beast.cpp) puts the game's monster there and sets its controls. Pure: no game, no clock but dt.
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
namespace mod::beast {
using Vec3=std::array<double,3>;                      // x, y flat, z up; metres
enum Type : uint8_t { Octopus=0, Quad=1, Whale=2, Titan=3, Ghost=4 };   // the game's own numbers for them
struct Nature {
    uint8_t type;const char* kind;                    // kind: spawnkinds.h
    double walk,run,turn,push;                        // metres a second; degrees a second at a walk; metres a second each second
    double far,eye;                                   // the camera: how far behind it, and how high the place it looks at
    double up,back;                                   // the rider, where no joint of it is known: how high, how far behind its middle
    bool flies;double high,climb;                     // it may leave the ground: so far over it, so fast up and down
    double reach,wide,throwM;                         // a strike: so far ahead of its middle, felt so far around, who is hit flies so far
    unsigned hitMs,strikeMs,restMs;                   // from the start of a strike until it lands, until it is over, and until the next one
};
const Nature* of(uint8_t type);
struct In { double forward=0,right=0,up=0,look=0;bool fast=false,strike=false; };   // look: where the camera looks, degrees clockwise from +y
struct Out {
    Vec3 at{};double yaw=0,speed=0;                   // where it is now, which way its nose points, how fast it goes
    double off=0;                                     // how far the way it wants to go is from its nose: degrees, more than 0 to its right
    double turned=0;                                  // degrees a second it turns now
    bool goes=false,flying=false,strikes=false,began=false,hits=false;Vec3 hit{};   // strikes: one is under way; began, hits: in this step; hit: where it lands
};
using Ground=std::function<std::optional<double>(double x,double y,double z)>;
class Led {
public:
    void begin(const Nature& n,const Vec3& at,double yaw){n_=n;at_=at;yaw_=yaw;speed_=high_=t_=0;struck_=-1e9;landed_=true;}
    Out step(double dt,const In&,const Ground&);
    const Vec3& at() const {return at_;}
    double yaw() const {return yaw_;}
    double high() const {return high_;}
private:
    Nature n_{};Vec3 at_{};double yaw_=0,speed_=0,high_=0,t_=0,struck_=-1e9;bool landed_=true;
};
// Where the camera goes that looks at a monster: `far` behind the place it looks at, along its own look; nearer where something is in the way (free: how
// far it is clear from there towards the camera).
Vec3 eye(const Vec3& focus,const Vec3& look,double far,const std::function<double(const Vec3& from,const Vec3& to)>& free={});
// How hard somebody is hit who stands there: 0 not at all .. 1 under its foot.
double felt(const Nature&,const Vec3& hit,const Vec3& who);
}
