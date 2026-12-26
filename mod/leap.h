#pragma once
// Sam leaps: he gathers himself while the jump is held, flies a long arc, can steer, leap again in the air or glide when he may, and comes
// down unhurt; pressed again as he lands he bounds on, further each time. Also what throws him: a launch pad, a cannon, a well (field.h). And a strand:
// it holds on to what he looks at and pulls him there; to something over his head, and he swings on it. Let go he flies on with the speed he has.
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
    double strand=0;               // metres his strand reaches; 0: he has none
};
constexpr double MetresMax=1000,ChargeS=.9,TapS=.18;        // held so long: a whole charge; let go sooner than TapS: the game's own jump and nothing else
constexpr double BoundS=.35,BoundMore=1.18,BoundMax=2.2;     // pressed within so long of landing: he bounds on, each time so much further, at most so many times as far
constexpr double Moon=.7,HopUp=4.2,HopOn=4.8;                // where he weighs less than so much of himself a tap is a hop: metres up and along a second (the game's own jump knows no weight: live w1)
constexpr double SlingS=2.5;                                 // a well has no hold for so long on who threw himself out of it
constexpr double GlideSink=4,GlideSpeed=22;                  // a glide: metres down and along a second
constexpr double StrandLeast=4,StrandReach=120,ReelMost=34,ReelGain=46,ReelHand=9;   // no strand to something nearer; how far one reaches; how quickly it pulls him in, metres a second, and how soon; by hand while he swings
constexpr double Over=38,NearM=2.3,StuckS=.7;                // so steeply over him, degrees: he swings; so near it lets go; held up by a wall so long it does too
constexpr double Yank=.8,YankOn=5.2,YankUp=2.4,YankS=.9;     // tied to somebody (tether.h) he may go so much further than the rope is long, then it pulls him back: so quickly along and up, and not again for so long
constexpr double ClimbM=2.6;                                 // up a rope and down it again, metres a second
constexpr double SwingMost=27;                               // forward does not push anybody on beyond this, metres a second
constexpr double CalmS=.8;                                   // he has to hang still for so long before forward means up
constexpr double ClearSwing=2.5,LeastSwing=7;                // so high over the ground he swings through, as long as the strand is not shorter than this
constexpr double SpeedMax=160,StepDown=1.2,Body=1.1;         // Body: the height of his middle, where a wall stops him
struct Tie { Vec3 to{};double metres=0;std::optional<Vec3> onto{}; };   // the rope he is on: where it is held, and how long it is; onto: where he steps to once he is up there (else straight on)
struct In { std::optional<Tie> tie;bool jump=false;double forward=0,right=0;double yaw=0,pitch=0;bool out=false;bool strand=false;std::optional<Vec3> eye; };   // strand: its key, held now; eye: where the camera is, for what is in the middle of the picture; jump: held now; yaw and pitch: where the camera looks (degrees; yaw as an object faces, pitch up); out: out of a cannon again
struct World {
    std::function<std::optional<Vec3>(const Vec3& from,const Vec3& to)> hit;          // the first thing in the way
    std::function<std::optional<double>(double x,double y,double z)> ground;          // the ground under a place, from a little over it
};
enum class Phase : uint8_t { Ground, Charge, Air, Glide, Barrel, Strand };   // Barrel: he lies in a cannon and aims it; Strand: he hangs on it
struct Out {
    Phase phase=Phase::Ground;
    bool left=false,landed=false,again=false;       // happened in this step; landed also: out of a cannon without a shot
    bool loaded=false,fired=false;                  // into a cannon, out of it
    bool caught=false,loose=false;                  // the strand holds something; it is gone again
    bool held=false,pulled=false;                   // the rope he is on holds him now; it pulls him back
    double fall=0;                                  // landed: how fast he came down
    double charge=0;                                // 0..1 while he gathers himself
};
class Leaper {
public:
    // One frame. `sam`: where he stands (read from the game while his feet are his own); `pull`: what pulls at him there.
    Out step(double dt,const Vec3& sam,const In&,const Tune&,const World&,const field::Pull& pull={});
    Phase phase() const {return phase_;}
    bool flying() const {return phase_==Phase::Air||phase_==Phase::Glide||phase_==Phase::Strand;}
    bool strand() const {return phase_==Phase::Strand&&!roped_;}
    bool roped() const {return phase_==Phase::Strand&&roped_;}   // he hangs from the rope he is on
    bool yanked() const {return yank_<YankS&&!roped();}
    const Vec3& anchor() const {return anchor_;}     // what his strand holds on to
    double rope() const {return rope_;}              // how much of it there is
    bool swings() const {return swings_;}
    bool hangs() const {return phase_==Phase::Strand&&swings_&&(calm_>CalmS||climbs_);}   // still, so that forward and back mean up and down
    void anchor(const Vec3& to){anchor_=to;}         // it holds on to something that moves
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
    // What a strand would hold on to now: where he looks, or close beside it; else what hangs over his way, and then the ground he looks at. nullopt: nothing within its reach.
    static std::optional<Vec3> aim(const Vec3& sam,const In&,const Tune&,const World&);
private:
    Phase phase_=Phase::Ground;Vec3 at_{},v_{};double held_=0,loose_=0,yaw_=0,since_=1e9,air_=0,padAt_=1e9,weight_=1,aim_=45,down_=1e9,back_=0;unsigned bounds_=0,left_=0;bool was_=false,shot_=false;field::Barrel in_;Vec3 anchor_{},lean_{0,0,1};double rope_=0,reel_=0,stuck_=0,since2_=0,calm_=0;bool strandWas_=false,swings_=false,climbs_=false,asks_=false,roped_=false;std::optional<Vec3> was2_;Vec3 own_{},edge_{};double yank_=1e9,home_=0;   // weight_: of this flight (a leap falls quicker than what is thrown); down_: seconds since he began to come down
    double push(const In&,const Vec3& ahead,const Tune&) const;Vec3 launch(const In&,const Tune&,double part) const;static Vec3 hop(const In&);void hang(double dt,const In&,const Tune&,const World&,const field::Pull&,Out&);
};
double pitchOf(const In&);                           // how steeply he leaves the ground: where he looks, between a flat leap and one straight up
}
