#pragma once
// Where a person of a job goes (docs/design/people.md): about their place, along a route, or with whoever leads them. On the first two everybody is at the same place at the same moment in every game, for it goes by
// the time since they set out and by nothing else. How they walk there is walking.h. Pure. Game axes: east, north, up; yaw: radians, 0 north, on to the east.
#include "walkkinds.h"
#include <array>
#include <deque>
#include <functional>
#include <optional>
#include <vector>
namespace mod::strolls {
using V3=std::array<double,3>;
struct Aim { V3 to{};double pace=0;std::optional<double> facing;bool rests=true,passes=false; };   // rests: they stand there in the pose they have; passes: they go on from `to` without a stop
enum class Ends : uint8_t { Loop,Back,Once };                                         // a route: round and round, back the same way, or there and no further
class Way {
public:
    Way()=default;
    Way(const walkkinds::Walks&,std::vector<V3> points,Ends,double yaw,uint32_t seed);   // points: their own place first, then those of a route; yaw: as they were placed
    bool any() const {return !points_.empty();}
    Aim aim(double seconds,const V3& is);                                             // seconds: since they set out; is: where they are now
    V3 place(double seconds);                                                         // where they should be: for whoever comes to see them later
    double round() const;                                                             // seconds until all of it begins again; 0: it never does. For whoever has walked there since long before anybody came
    bool over(double seconds);                                                        // a way there and no further: they have arrived
private:
    struct Leg { V3 from{},to{};double begins=0,arrives=0,until=0;bool last=false; }; // until: they rest there so long
    void seek(double seconds);
    V3 stop(unsigned n) const;double rest(unsigned n) const;
    std::vector<V3> points_;Ends ends_=Ends::Loop;double yaw_=0,pace_=1.35,wait_=0,within_=0;uint32_t seed_=0;unsigned n_=0;Leg leg_;
};
using Free=std::function<bool(const V3& from,double yaw,double metres)>;              // so far that way nobody runs into something, falls or has to climb
// With somebody: along the way he went himself, so never through a wall he went round.
class Trail {
public:
    void at(const V3& leader,double dt);                                              // where he is now
    Aim aim(const V3& is,double keep);                                                // keep: how far behind him they stay
    double behind(const V3& is) const;                                                // metres along his way
    std::optional<V3> back(double metres) const;                                      // so far behind him on the way he went, as far back as it is known
    void shorten(const V3& is,const Free&);                                          // he came back past them, or went to and fro: straight to where he was later, if nothing is between
    void cut(double metres);                                                          // what lies further back is no longer their way: they are there now
    double quick() const {return quick_;}                                             // metres a second he goes
    void clear(){crumbs_.clear();quick_=0;known_=false;}
private:
    std::deque<V3> crumbs_;V3 leader_{};double quick_=0;bool known_=false,stands_=true;
};
// Whoever cannot come after him: he flew, drove or leapt there, or stands on something nobody walks up to. Once he takes his time again they come from where he does not look, or after a while from anywhere.
class Left {
public:
    enum class Come : uint8_t { No,Unseen,Anyhow };
    Come at(double far,double up,double quick,uint64_t now);                          // far: metres to him on the ground; up: how much higher he is; quick: metres a second he goes
private:
    uint64_t since_=0,slow_=0;
};
// Somebody who leads the way: they wait when whoever they lead falls behind, and hurry when that one is close and quick.
class Guide {
public:
    double rate(const V3& is,const V3& he,const V3& next,double pace,double dt);      // how fast the time of their way goes: 0 they wait, 1 as it was set. next: a place FurtherM on along their way: whoever is nearer to that than they are is no longer behind
    bool waits() const {return waits_;}
private:
    V3 was_{};double quick_=0;bool known_=false,waits_=false;
};
constexpr double WaitsM=13,GoesOnM=6,AheadM=4.5,FurtherM=25;
constexpr double FarM=70,HighM=6;
// Round what is in the way: a crate, a wall, a rock, the edge of a cliff. Along it on one side until the straight way is free again; whoever finds no way round goes through, for the time goes on and they have to be somewhere.
class Detour {
public:
    V3 to(const V3& is,const V3& to,const Free&,uint64_t now,bool look=true);         // where to go now; look: false: as it was, they look in one of the next frames
    bool round() const {return off_!=0;}
private:
    uint64_t looked_=0,blocked_=0,clear_=0,through_=0;double off_=0;int side_=0;
};
constexpr double LookM=1.9;constexpr uint64_t LookMs=220,TriesMs=14000,ThroughMs=3000;
constexpr double Quickest=5.2,Keep=1.9;                                               // metres a second when they have to catch up; metres behind him
}
