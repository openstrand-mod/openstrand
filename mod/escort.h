#pragma once
// Something along a route that only goes on while somebody is with it (docs/design/party.md): how far it has come, by what each game sees of those around it, and by what the game of one of them says
// every now and then. Header-only and pure. Axes: the game's (x and y on the ground, z up), metres and seconds.
#include "track.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
namespace mod::escort {
constexpr unsigned NearMin=4,NearMost=60,NearDefault=12;               // metres: so close to it somebody is with it
constexpr double HighMetres=12,EndMetres=.5,JumpMetres=20;             // so far over or under it still counts; so near to its end it is there; so far off it is put right at once
constexpr double QuickEach=.25,QuickMost=2,SetOffS=1.2,PutRight=.5;    // each one more makes it so much quicker, up to twice; so long until it is as quick as it gets; how much of its pace it makes up what it is behind or ahead with
constexpr double HoldMetres=8;                                         // an enemy so near to it holds it up
constexpr uint64_t SayMs=1500;                                         // how often the game of one who is with it says how far it is
constexpr unsigned Steps=2047,RoutesMost=16;
class Roll {
public:
    Roll()=default;
    Roll(std::shared_ptr<const track::Track> t,double pace,unsigned near):track_(std::move(t)),pace_(pace),near_(near){}
    bool on() const {return track_&&track_->any();}
    const std::shared_ptr<const track::Track>& track() const {return track_;}
    double metres() const {return metres_;}
    double speed() const {return speed_;}                              // forward is more than 0; what is made up for is not in it
    double left() const {return on()?track_->length()-metres_:0;}
    bool there() const {return on()&&left()<=EndMetres;}
    track::Vec3 at() const {return on()?track_->at(metres_).at:track::Vec3{};}
    bool with(const track::Vec3& p) const {if(!on())return false;const auto q=at();return std::hypot(p[0]-q[0],p[1]-q[1])<=near_&&std::fabs(p[2]-q[2])<=HighMetres;}
    // dt seconds later: with so many beside it, and an enemy who holds it up or none.
    void step(double dt,unsigned n,bool held){
        if(!on()||!(dt>0))return;
        dt=std::min(dt,1.);
        const double top=n&&!held&&!there()?pace_*std::min(QuickMost,1+QuickEach*(n-1)):0,by=pace_*dt/SetOffS;speed_=speed_<top?std::min(top,speed_+by):std::max(top,speed_-2*by);
        const double add=std::fabs(off_)>JumpMetres?off_:std::clamp(off_,-pace_*PutRight*dt,pace_*PutRight*dt);off_-=add;
        metres_=std::clamp(metres_+speed_*dt+add,0.,track_->length());
        if(there()){metres_=track_->length();speed_=off_=0;}}
    // How far it is, as one number of an event; and what another game says of it.
    unsigned part() const {return on()?unsigned(std::lround(std::clamp(metres_/track_->length(),0.,1.)*Steps)):0;}
    void heard(unsigned part){if(on()&&part<=Steps)off_=double(part)/Steps*track_->length()-metres_;}
private:
    std::shared_ptr<const track::Track> track_;double pace_=4;unsigned near_=NearDefault;double metres_=0,speed_=0,off_=0;
};
// What an event says: which route of the job (4 bits), whether it goes on just now (1 bit: with somebody beside it and standing all the same, an enemy holds it up), how far it is (11 bits).
inline uint16_t word(unsigned route,bool goes,unsigned part){return uint16_t((route&15)|(goes?16u:0u)|part<<5);}
inline unsigned routeOf(uint16_t word){return word&15;}
inline bool goesOf(uint16_t word){return word&16;}
inline unsigned partOf(uint16_t word){return word>>5;}
}
