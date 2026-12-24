#pragma once
// Bodies of another size (docs/design/wild.md): one of them is a giant, or all of them are tiny. The game draws a body larger or smaller (animpose.h
// size); what makes it one is here: how it grows, a camera that sees what somebody of that size would see, steps as long as its legs, and what is
// under its feet. Pure: the ground and what is in the way come from outside, the glue (mod_runtime_wild.cpp) moves the game's own.
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
namespace mod::giant {
using Vec3=std::array<double,3>;                      // x, y flat, z up; metres
constexpr double Tall=1.8,GrowS=1.6;                  // a porter; so long it takes to grow, or to be himself again
// From one size to another: quick at first, and there.
class Grow {
public:
    double to(double want,double dt);                 // the size now
    double now() const {return now_;}
    bool still() const {return now_==want_;}
    void set(double k){now_=want_=from_=k;t_=1;}
private:
    double now_=1,want_=1,from_=1,t_=1;
};
// Where a camera goes that the game has at `cam` for somebody of his own size: as far from his feet as he is large, the same way round. Nearer where
// something is between his head and there (free: how far it is clear from the first place towards the second).
Vec3 camera(const Vec3& feet,const Vec3& cam,double k,const std::function<double(const Vec3&,const Vec3&)>& free={});
// His steps are as long as his legs. The game says it walks him at `natural` metres a second towards `yaw` (degrees clockwise from +y); he goes k times as
// far, over what does not reach his knee, up to what does. What it says can be the last number it had, long after he stopped: he goes only while the game
// does move him from where he was put.
struct World {
    std::function<std::optional<Vec3>(const Vec3& from,const Vec3& to)> hit;
    std::function<std::optional<double>(double x,double y,double z,double down)> ground;   // the highest ground under this place, no farther down than that
};
class Strider {
public:
    // Where to put him now; nothing: the game has him.
    std::optional<Vec3> step(double dt,const Vec3& at,double natural,double yaw,double k,const World&);
    void stop(){on_=false;seen_=0;last_.reset();}
    bool on() const {return on_;}
private:
    Vec3 path_{};std::optional<Vec3> last_;double seen_=0;bool on_=false;   // seen_: how fast the game itself moves him, metres a second, over the last quarter of a second
};
// Who is under the feet of somebody large. speed: how fast that one walks; fell: how fast it came down in this moment (0: it stands on the ground).
struct Under { double part=0;Vec3 speed{}; };         // part: 0 not at all .. 1 right under them
std::optional<Under> under(const Vec3& giant,double k,double speed,double fell,const Vec3& who);
double foot(double k);                                // metres round it where it steps on somebody
// When it lands: from how high its body is, looked at again and again.
class Falls {
public:
    double look(double z,double dt);                  // how fast it was as it came to the ground in this step; 0: it did not
private:
    std::optional<double> z_;double v_=0;
};
}
