#pragma once
// How a person of a job walks and runs (docs/design/people.md): made by rules, as the poses are (acting.h). A foot that is down stays where it is on the ground until it is lifted, and the
// next place it goes to is worked out from where the body will be by then. Pure: the ground is asked for, the time is given. Game axes: east, north, up; yaw: radians, 0 north, on to the east.
#include "acting.h"
#include <array>
#include <functional>
#include <optional>
namespace mod::walking {
using V3=std::array<double,3>;
using Ground=std::function<std::optional<double>(double x,double y,double z)>;     // how high it is there, near the height z; nothing: not known
constexpr double Walk=1.35,Hurry=2.1,Run=3.9;                                     // metres a second
class Walker {
public:
    void carried(const std::function<V3(const V3&)>& to,double turn);             // what they stand on has moved: where each place is now, and how far it turned
    void shift(double east,double north){at_[0]+=east;at_[1]+=north;there_=false;}   // a little aside without going anywhere: its feet come after it
    void stand(const V3& at,double yaw,double height=1);                          // here now, on both feet; height: of the body over a grown man's (acting::Bones::height)
    // On towards `to`, at most so quick; there it stops, and turns the way `facing` says. passes: it will go on from there, so it does not slow down for it.
    void step(double dt,const V3& to,double pace,std::optional<double> facing,const Ground&,bool passes=false);
    const V3& at() const {return at_;}
    double yaw() const {return yaw_;}
    double speed() const {return speed_;}
    bool there() const {return there_;}                                           // it stands where it was to go, and both feet are down
    bool moves() const {return go_>.001;}
    bool steps() const {return steps_>.001;}                                      // or its feet are not yet as the pose has them
    acting::Gait gait() const;                                                    // for acting::act
private:
    struct Foot { V3 at{},from{};double yaw=0,fromYaw=0,air=-1,heel=0,off=.6,last=0,rest=0,down=0; };                // air: how far through the air it is, 0 to 1; -1 it stands; heel: raised, degrees; off: the moment of the stride it was lifted; last: which one it was; rest, down: how high the ground is where it was lifted and where it comes down
    V3 home(int foot,const V3& body,double yaw) const;                            // where it stands beside a body that stands
    double period() const,down() const;
    std::array<Foot,2> feet_{};V3 at_{};double yaw_=0,speed_=0,phase_=0,k_=1,go_=0,turn_=0,fall_=0,steps_=0;bool there_=true,strides_=false;
};
}
