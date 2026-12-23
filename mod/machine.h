#pragma once
// What a vehicle can do that the game never let it (Strandbox "Machines"): jets that push without an end, wings that carry it, a cushion of
// air it hovers on, and wheels so large that it walks over what stops every truck. This is the pure half: from how the body moves now and
// what the driver holds, how it should move a moment later. The game's own physics goes on under it (tyres, suspension, crashes); the caller
// sets the body's velocities (drivenative.h SetLinearAndAngularVelocity, live on trucks since 2026-12-10) and the wheels (truckworks.h).
// Axes: the game's (z up), metres, seconds, radians. rows: right, forward, up of the body.
#include "field.h"
#include <array>
#include <optional>
namespace mod::machine {
using field::Vec3;
using Rows=std::array<double,9>;
enum Part : unsigned { Jets=1, Wings=2, Hover=4, Wheels=8 };
struct Tune {
    unsigned parts=0;
    double thrust=26;            // metres a second each second while the jets burn; there is no top speed
    double cruise=62;            // the wings' own engine takes it so fast without them
    double lift=19;              // metres a second from which the wings carry the whole weight
    double height=1.6;           // the cushion: its floor so high over the ground
};
struct Body { Vec3 at{};Rows rows{1,0,0,0,1,0,0,0,1};Vec3 v{},w{}; };          // v, w: world axes
struct Hands { double throttle=0,brake=0,steer=0,pitch=0,roll=0;bool boost=false,level=true; };   // pitch: nose up; roll, steer: to the right; level: it rights itself when he lets go
struct Under { bool found=false;double gap=1e9;Vec3 normal{0,0,1}; };          // the ground under its middle: how far below its floor, and which way it faces
struct Out {
    bool set=false;Vec3 v{},w{};             // set: these are its velocities from now on
    double wings=0;                          // 0 folded .. 1 out
    double flame=0;                          // the jets: 0..1
    double carried=0;                        // how much of the weight the wings or the cushion take: 0..1
    bool air=false;                          // nothing under its wheels
    double speed=0;                          // metres a second, for the clock
};
constexpr double AirGap=1.4,FoldS=.9,SpeedMax=450;      // SpeedMax: the ground does not load any faster; past it the push only holds
class Machine {
public:
    Out step(double dt,const Body&,const Hands&,const Tune&,const Under&,const field::Pull& pull={});
    void fold(bool out){want_=out;}
    bool out() const {return want_;}
    double wings() const {return wings_;}
    void reset(){wings_=0;want_=false;flame_=0;air_=0;}
private:
    double wings_=0,flame_=0,air_=0;bool want_=false;
};
// A machine somebody else drives, seen from outside: its wings and flames are told from how it moves, by the rules the driver's own game has
// for them. Nothing has to be sent.
constexpr double WingsOut=18.1,WingsIn=10.6;             // metres a second: they swing out by themselves over the first, in again under the second (on the ground)
class Seen {
public:
    void step(double dt,const Vec3& at,const Vec3& nose,const Tune&);
    double wings() const {return wings_;}
    double flame() const {return flame_;}
    double speed() const {return speed_;}
private:
    Vec3 was_{};bool known_=false,out_=false;double speed_=0,push_=0,wings_=0,flame_=0;
};
Vec3 row(const Rows&,int);
double dot(const Vec3&,const Vec3&);
Vec3 cross(const Vec3&,const Vec3&);
double length(const Vec3&);
}
