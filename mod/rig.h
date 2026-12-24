#pragma once
// What a machine (machine.h) carries to be seen: wings of corrugated iron that swing out from its sides and slide longer, fins, and gas
// bottles and tanks for jets. They are pieces of the game's own scenery (scenerykinds.h) without any touch, each held at its place on the
// vehicle every frame. Pure: where each piece is, from how far the wings are out. Local places: right, forward and up of the vehicle, metres.
#include "field.h"
#include "machine.h"
#include "puppet.h"
#include <string>
#include <vector>
namespace mod::rig {
using machine::Vec3;using puppet::Transform;
struct Piece { std::string id;const char* kind;Transform at;float scale=1; };       // id: "wing-r", the same from frame to frame; at: the middle of the piece and the way it lies, on the vehicle
struct Flame { Vec3 at{},back{};double wide=.2,longest=4; };                       // a jet's mouth and the way it blows
struct Rig { std::vector<Piece> pieces;std::vector<Flame> flames; };
Rig of(uint8_t vehicle,unsigned parts,double wings);                               // vehicle: 1 the trike, 2 the truck; wings: 0 folded .. 1 out
// One wagon of a train (train.h) with what it carries, its floor here and pointing that way; each has another load.
std::vector<Piece> wagon(unsigned number,const Vec3& floor,const Vec3& ahead);
// The game's camera goes through scenery that nothing touches, and whoever drives looks over his vehicle from behind, right where his own wagons are.
// So a wagon that has his eye inside it, or that stands between his eye and what he looks at (his vehicle, himself on foot), is left out of his picture.
// margin: how much wider than itself it counts; a little more once it is left out, so that none flickers.
bool inTheWay(const Vec3& eye,const Vec3& look,const Vec3& floor,const Vec3& ahead,double margin);
// A cannon (forcekinds.h) that stands at a place and points there: its barrel, and what it stands on.
std::vector<Piece> cannon(const Vec3& at,double yaw,double tilt);
Transform on(const Transform& vehicle,const Transform& local);                    // a place on it, in the world
// Where a piece's own origin goes so that its middle is at `middle` (the piece's box: its foot's middle x, y, up and its height, decimetres).
Transform origin(const Transform& middle,double x,double y,double up,double height,float scale=1);
}
