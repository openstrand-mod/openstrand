#pragma once
// Sam leaps: he gathers himself while the jump is held, flies a long arc, can steer, leap again in the air or glide when he may, and comes
// down unhurt; pressed again as he lands he bounds on, further each time. Also what throws him: a launch pad, a cannon, a well (field.h).
// Pure: the ground and what is in the way come from outside (World), the game is moved by the caller (mod_runtime_wild.cpp holds him at
// `at()` with the game's own "hold at a place", passenger.h). Axes: the game's (z up), metres and seconds.
#include "field.h"
#include <functional>
namespace mod::leap {
using field::Vec3;
struct Tune {                      // what he can do here
    double metres=80;              // a whole charge carries him so far over flat ground; 0: he cannot leap, but he can be thrown
    double weight=1.35;            // his weight in the air: a little more than real, or a long leap would take for ever
    double steer=9;                // metres a second each second, sideways and along, in the air
    unsigned again=0;              // how many more leaps in the air
    bool glide=false;              // held on the way down: he glides
};
constexpr double MetresMax=1000,ChargeS=.9,TapS=.18;        // held so long: a whole charge; let go sooner than TapS: the game's own jump and nothing else
constexpr double BoundS=.35,BoundMore=1.18,BoundMax=2.2;     // pressed within so long of landing: he bounds on, each time so much further, at most so many times as far
constexpr double Moon=.7,HopUp=4.2,HopOn=4.8;                // where he weighs less than so much of himself a tap is a hop: metres up and along a second (the game's own jump knows no weight: live w1)
constexpr double SlingS=2.5;                                 // a well has no hold for so long on who threw himself out of it
constexpr double GlideSink=4,GlideSpeed=22;                  // a glide: metres down and along a second
constexpr double SpeedMax=160,StepDown=1.2,Body=1.1;         // Body: the height of his middle, where a wall stops him
struct In { bool jump=false;double forward=0,right=0;double yaw=0,pitch=0;bool out=false; };   // jump: held now; yaw and pitch: where the camera looks (degrees; yaw as an object faces, pitch up); out: out of a cannon again
struct World {
    std::function<std::optional<Vec3>(const Vec3& from,const Vec3& to)> hit;          // the first thing in the way
    std::function<std::optional<double>(double x,double y,double z)> ground;          // the ground under a place, from a little over it
};
enum class Phase : uint8_t { Ground, Charge, Air, Glide, Barrel };   // Barrel: he lies in a cannon and aims it
struct Out {
    Phase phase=Phase::Ground;
    bool left=false,landed=false,again=false;       // happened in this step; landed also: out of a cannon without a shot
    bool loaded=false,fired=false;                  // into a cannon, out of it
    double fall=0;                                  // landed: how fast he came down
    double charge=0;                                // 0..1 while he gathers himself
};
class Leaper {
public:
    // One frame. `sam`: where he stands (read from the game while his feet are his own); `pull`: what pulls at him there.
    Out step(double dt,const Vec3& sam,const In&,const Tune&,const World&,const field::Pull& pull={});
    Phase phase() const {return phase_;}
    bool flying() const {return phase_==Phase::Air||phase_==Phase::Glide;}
    bool barrel() const {return phase_==Phase::Barrel;}
    double aim() const {return aim_;}                // how steeply the cannon points that he lies in
    const Vec3& at() const {return at_;}
    const Vec3& speed() const {return v_;}
    double yaw() const {return yaw_;}                // the way he faces in the air, or the cannon points
    std::array<double,9> rows() const;               // his body: right, forward, up. Upright, but along the barrel and head first out of it
    unsigned bounds() const {return bounds_;}
    void toss(const Vec3& from,const Vec3& speed);   // thrown from here
    void stop();                                     // he is the game's again (a cutscene, a load, a vehicle)
    // The arc a leap would take now: its places, the last where he comes down. For the picture while he gathers himself.
    std::vector<Vec3> arc(const Vec3& sam,const In&,const Tune&,const World&,unsigned most=48) const;
private:
    Phase phase_=Phase::Ground;Vec3 at_{},v_{};double held_=0,loose_=0,yaw_=0,since_=1e9,air_=0,padAt_=1e9,weight_=1,aim_=45,down_=1e9,back_=0;unsigned bounds_=0,left_=0;bool was_=false,shot_=false;field::Barrel in_;   // weight_: of this flight (a leap falls quicker than what is thrown); down_: seconds since he began to come down
    Vec3 launch(const In&,const Tune&,double part) const;static Vec3 hop(const In&);
};
double pitchOf(const In&);                           // how steeply he leaves the ground: where he looks, between a flat leap and one straight up
}
