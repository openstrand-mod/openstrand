#pragma once
// Another player who rides, drawn in the seat of the vehicle this game shows (docs/design/character-choice.md 3.8 "Riders").
// The tick knows where a rider is about 16 to 20 times a second, and that place is the rider's own game's, some 150 to 500 ms old.
// The vehicle under them moves in every frame here (a driven follower, or this porter's own vehicle), so a body put at that place
// sat metres off its seat and moved in steps (live 2026-12-21: a passenger 5 to 7 m behind the driver's truck, a driver 2 m ahead
// of his own follower, both 16 moves a second). So a rider's body is put where the seat of the vehicle drawn here is, in every frame.
// A driver says where he sits in his vehicle (the sample's vehicle offset and angles: driverSeat). A passenger only says where he
// is: his seat is the one of the vehicle's places that the vehicle's recent path here brings to that place (Track::seatOf).
// Pure: no game, no clock (milliseconds come from the caller).
#include "puppet.h"
#include <array>
#include <cmath>
#include <deque>
#include <optional>
#include <vector>
namespace mod::rideseat {
using Vec=std::array<double,3>;
using puppet::Transform;
constexpr double KeepMs=2500;      // how far back a vehicle's path is kept: the oldest a rider's place can be here, and some
constexpr double MatchMetres=1.0;  // a passenger further than this from every place along that path is not in that vehicle
constexpr double DriverReachMetres=3.5;   // a driver's place is within this of his vehicle's origin (the truck's seat is 2.2 m from it), else
                                         // his sample and his vehicle's do not belong together (one is of before a change)
constexpr double UpMetres=0.4;     // and no seat whose height in the vehicle is further than this from his (the roof is 0.8 m or more above the cab)
constexpr double LockMetres=0.25;  // a passenger matched this near keeps that seat for the ride (Seating)
constexpr double VelocityMs=80;    // a vehicle's velocity is taken over this much of its path: its physics moves it 0, 1 or 2 steps a frame
constexpr double LeadMaxMs=50;
constexpr double JumpMetresPerMs=0.08;   // 80 m/s: faster than any vehicle drives, so a teleport or a new vehicle in the same entity
constexpr double MissedMs=500;     // a vehicle not read this long (a torn read, a hitch) is dropped with its riders' seats     // the most a body is led along that velocity (a frame interval longer than this is a hitch)
// Where a vehicle drawn here is in this frame. A display vehicle of the fleet (othervehicles.h) is moved by the mod's own playback
// (`placed`: where it was last put); its entity's pose lags that by tens of metres while another player drives it (live), so a seat
// taken from the entity's pose sat tens of metres off. A placed pose with no place (all zero: never put yet) is not one: the entity's
// pose then, as movePassenger does. A follower (a real vehicle) and this porter's own have no `placed` and are read from the entity.
bool placedUsable(const std::optional<Transform>& placed);
// The place LOCAL (metres right, forward, up of the vehicle) as the world has it; its rotation is the vehicle's.
Transform place(const Transform& vehicle,const Vec& local);
// Where P is in the vehicle's own frame (right, forward, up).
Vec local(const Transform& vehicle,const Vec& p);
// The driver's seat from his own sample: the vehicle transform his game sent (ride::vehicleTransform) and his place, both game axes.
Vec driverSeat(const Transform& vehicleThere,const Vec& riderThere);
// Ahead along VELOCITY (metres a millisecond) by MS: the vehicle as it will be when a body placed now is drawn (the game moves a
// body to a target in the next frame, after that frame's vehicle physics). Live 2026-12-21: led by the last frame's own step, the
// driver slid 0.5 m to and fro in his cab at 11 m/s, as the truck's physics went 1 or 2 steps in a frame.
Transform ahead(const Transform& now,const Vec& velocity,double ms);
// A vehicle's path as this game drew it.
class Track {
public:
    // A point further from the last than a vehicle can go (JumpMetresPerMs, or a gap over KeepMs) starts the path again: a vehicle
    // put somewhere else is no path to match a seat along, nor a velocity to lead by.
    void push(double t,const Transform& at);
    bool empty() const {return points_.empty();}
    const Transform& newest() const {return points_.back().at;}
    double newestAt() const {return points_.back().t;}
    // Metres a millisecond over the last VelocityMs of the path (as much of it as there is, from 2 points): nothing before that.
    std::optional<Vec> velocity() const;
    // The place of SEATS that some point of the path (between two drawn frames too) puts nearest to P, and how near: nothing when
    // the path is empty or no place comes within MatchMetres.
    struct Match {size_t seat=0;double metres=0;};
    std::optional<Match> seatOf(const std::vector<Vec>& seats,const Vec& p) const;
    // The same for each of SEATS on its own: how near its path comes to P (nothing: not within MatchMetres, or not at his height).
    std::vector<std::optional<double>> matches(const std::vector<Vec>& seats,const Vec& p) const;
private:
    struct Point {double t;Transform at;};
    std::deque<Point> points_;
};
// Which seat a passenger has. Live 2026-12-21: matched afresh from each late sample, a passenger in the cab was put on the third
// roof row for seconds while the truck drove a curve (a roof place passes within a metre of where the cab was a moment before, and
// the kept seat's bonus then held it). A rider keeps one place from getting on to getting off (passenger.h freeSeat), so the first
// near match is kept for the ride: until then the nearest (the held one by KeepBonus less), and the held one while nothing matches.
struct Found {uint64_t vehicle=0;size_t seat=0;double metres=0;};
class Seating {
public:
    static constexpr double KeepBonus=0.3;
    // FOUND: the best match in each vehicle drawn here; heldDrawn: the held seat's vehicle is still drawn. Nothing: no seat.
    std::optional<Found> pick(const std::vector<Found>& found,bool heldDrawn);
    bool locked() const {return locked_;}
    std::optional<Found> held() const {return held_;}
private:
    std::optional<Found> held_;bool locked_=false;
};
// How far riders' bodies are from their seats as drawn: in each frame, the body where the frame before put it against the seat
// of the vehicle where this frame has it (the log's RIDERS line, which the riders smoke reads).
class Meter {
public:
    void add(double metres){if(std::isfinite(metres))misses_.push_back(metres);}
    size_t size() const {return misses_.size();}
    struct Report {size_t frames=0;double median=0,p90=0,most=0;};
    Report take();   // and starts again
private:
    std::vector<double> misses_;
};
}
