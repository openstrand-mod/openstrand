#pragma once
// A piece of scenery that moves (docs/design/moving.md): it slides or swings to another place and back, or goes round and round; all the
// time, or only when a trigger says so. Pure: where it is so long after the run began, the same in every player's game. Axes: the game's
// (z up), metres and seconds.
#include "puppet.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
namespace mod::motion {
using Vec3=std::array<double,3>;
enum class How : uint8_t { Still, Slide, Round };
enum class Axis : uint8_t { Up, Ahead, Side };                     // what it turns about: upright (a door, a carousel), the way it faces (a windmill), across that (a drawbridge, a wheel)
enum class Hinge : uint8_t { Middle, Left, Right, Front, Back };   // where that goes through it: an edge's is at its foot when it is not upright
struct Motion {
    How how=How::Still;Axis axis=Axis::Up;Hinge hinge=Hinge::Middle;
    int ahead=0,side=0,up=0;                   // Slide: how far, decimetres as the piece faces (back, to its left and down are less than 0). Round: where the middle of its circle is
    int turn=0;                                // Slide: degrees it turns on the way. Round: degrees in `seconds`, 360 a whole round; less than 0: the other way
    unsigned seconds=4,wait=0,after=0;         // one way (or a round); how long it rests at both ends; when it begins
    bool told=false;                           // only when a trigger says so
};
// The piece at rest: its place, the middle of its foot, the way it faces (degrees clockwise from north), its size (across, along, high).
struct Piece { puppet::Transform at;Vec3 foot{};double yaw=0;Vec3 size{}; };
struct Told { bool there=false;double since=-1e9,part=0; };        // what it was told last, when (seconds of the run), and how far on its way it was then
double along(const Motion&,double t,const Told& told={});          // Slide: 0 at its place, 1 there. Round: how many times `turn`
puppet::Transform place(const Motion&,const Piece&,double along);
// Whoever stood on it when it was at `was`: where he is with it at `is`.
puppet::Transform carried(const puppet::Transform& was,const puppet::Transform& is,const puppet::Transform& who);
double fastest(const Motion&,const Piece&);                        // metres a second, of its fastest edge
Vec3 carried(const puppet::Transform& was,const puppet::Transform& is,const Vec3& place);
// A piece that comes at somebody. The game's walker takes no notice of a solid thing that is put elsewhere: it goes through him (live 2026-12-25).
constexpr double BodyMetres=.38,ThrowSpeed=3.2,ThrowMost=16;       // from his middle to what touches him; from so fast on he is thrown, and never faster than that
struct Bump { Vec3 by{},speed{};bool thrown=false; };              // how far it pushes him in this moment, or the speed he flies off with
// ray: how far along the way from one place to another this piece is met; nothing: not at all. In the piece's own eyes he comes at it, so the way is
// from where he would be if he had gone with it to where he is.
using Ray=std::function<std::optional<double>(const Vec3& from,const Vec3& to)>;
std::optional<Bump> bump(const puppet::Transform& was,const puppet::Transform& is,const Vec3& feet,double dt,const Ray& ray);
}
