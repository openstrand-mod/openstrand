#pragma once
// A piece of scenery that moves (docs/design/moving.md): it slides or swings to another place and back, or goes round and round; all the
// time, or only when a trigger says so. Pure: where it is so long after the run began, the same in every player's game. Axes: the game's
// (z up), metres and seconds.
#include "movekinds.h"
#include "puppet.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
namespace mod::motion {
using Vec3=std::array<double,3>;
// The piece at rest: its place, the middle of its foot, the way it faces (degrees clockwise from north), its size (across, along, high).
struct Piece { puppet::Transform at;Vec3 foot{};double yaw=0;Vec3 size{}; };
// One that moves only when it is told: since when it is on its way there or back (seconds of the run), and how far it was then.
struct Told { bool there=false;double since=-1e9,part=0; };
// Where a thing is on a piece, and where that is once the piece is elsewhere: turned and tilted with it.
puppet::Transform on(const puppet::Transform& piece,const puppet::Transform& thing);
puppet::Transform from(const puppet::Transform& piece,const puppet::Transform& onIt);
// A vehicle on a piece that goes at `floor` metres a second there and turns at `turning` radians a second: the velocity it is given. `now`: what it has; `last`: what the floor had
// a moment ago. Its own rolling, the way it points, stays its own; to the side it goes with the floor.
Vec3 ferried(const Vec3& now,const Vec3& last,const Vec3& floor,const Vec3& nose);
// One that nobody drives, or that stands with its driver in it: it is held at `wanted`, its place on the piece. The physics brakes it on a floor that to it stands still, and one that
// has stood for a while sleeps and heeds no velocity: then, and when it has come too far from there, it is put there at once, which wakes it. Falling is left to it. low: how high the
// piece is under it.
constexpr double HeldMetres=.25,HeldPull=5,HeldMost=2;
struct Held { bool put=false;Vec3 v{};double turn=0; };
Held held(const puppet::Transform& is,const puppet::Transform& wanted,const Vec3& now,const Vec3& last,const Vec3& floor,double turning,double low,bool awake);
double along(const Motion&,double t,const Told& told={});          // Slide: 0 at its place, 1 there. Round: how many times `turn`. Route: metres along it; one that is told sets out once and goes on by itself
// It is told at t. A slide goes there, rests `wait` seconds and comes back; told while it rests, it rests as long again; told on its way back, it turns round. With no
// `wait` it stays there, and is told to come back. One on its way there goes on, whoever else tells it. Round: it goes on for `wait` seconds, with 0 until it is told again.
constexpr double OnceSeconds=1;
Told tell(const Motion&,double t,const Told&);
puppet::Transform place(const Motion&,const Piece&,double along);
// Whoever stood on it when it was at `was`: where he is with it at `is`.
puppet::Transform carried(const puppet::Transform& was,const puppet::Transform& is,const puppet::Transform& who);
Vec3 carried(const puppet::Transform& was,const puppet::Transform& is,const Vec3& place);
// A piece that comes at somebody. The game's walker takes no notice of a solid thing that is put elsewhere: it goes through him (live 2026-12-25).
constexpr double BodyMetres=.38,ThrowSpeed=3.2,ThrowMost=16;       // from his middle to what touches him; from so fast on he is thrown, and never faster than that
struct Bump { Vec3 by{},speed{};bool thrown=false; };              // how far it pushes him in this moment, or the speed he flies off with
// ray: how far along the way from one place to another this piece is met; nothing: not at all. In the piece's own eyes he comes at it, so the way is
// from where he would be if he had gone with it to where he is.
using Ray=std::function<std::optional<double>(const Vec3& from,const Vec3& to)>;
std::optional<Bump> bump(const puppet::Transform& was,const puppet::Transform& is,const Vec3& feet,double dt,const Ray& ray);
}
