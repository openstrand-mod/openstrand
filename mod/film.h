#pragma once
// What the cameras of a job show (shotkinds.h, docs/design/film.md): the view of one from its first moment to its last, and several one
// after the other, from the game's picture into the dark and back out of it. Pure: mod_runtime_film.cpp holds the camera and the keys.
#include "flycam.h"
#include "shotkinds.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::film {
constexpr uint64_t DarkMs=260;                               // the picture goes dark, or comes back
constexpr double FocusMin=4,FocusMax=120,FocusNone=40,ReachMetres=500;   // how far what it looks at may be; nothing there; so far from him the world is loaded
struct Shot { flycam::View at;double seconds=5;int move=0;double across=0,focus=FocusNone,room=1e9;std::string text; };   // move: of shotkinds::Moves; room: metres free the way it goes
Shot shotOf(const flycam::Vec3& at,double yawDegrees,double tiltDegrees,const shotkinds::Shot&);   // tilt: up
flycam::Vec3 heads(const Shot&);                             // the way it goes, for `room`: a unit vector, all 0 where it stands still
double far(const Shot&);                                     // how many metres
flycam::View view(const Shot&,double u);                     // u 0..1 of its time: at 0 exactly as it was taken
// The end of a job: whoever finished it, seen from before him, and slowly round him. yaw: the way he looks. nullopt: there is no room.
using Free=std::function<bool(const flycam::Vec3& from,const flycam::Vec3& to)>;
std::optional<Shot> hero(const flycam::Vec3& feet,double yaw,const Free&,bool low=false);   // low: he crouches or sits
class Reel {
public:
    enum class Is : uint8_t { Leaving,Shows,Coming,Over };   // the game's picture goes dark; one of them; the game's own again, still dark
    struct Now { Is is=Is::Over;size_t shot=0;double u=0; };
    Reel()=default;
    Reel(std::vector<Shot>,uint64_t now);
    const std::vector<Shot>& shots() const {return shots_;}
    Now at(uint64_t now) const;
    void skip(uint64_t now);                                 // dark at once, and out of it
    uint64_t from() const {return from_;}uint64_t cut() const {return from_+DarkMs;}uint64_t end() const {return end_;}   // the dark: from..cut, end-DarkMs..end+DarkMs
private:
    std::vector<Shot> shots_;uint64_t from_=0,end_=0;
};
}
