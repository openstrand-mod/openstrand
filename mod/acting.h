#pragma once
// How a person of a job stands, sits and gestures (docs/design/people.md): a whole pose for the human skeleton that every body players can appear as shares, made by rules in the moment
// it is needed. Nothing of the game's own movements is in here. Pure. Axes: the body's own (to its right, ahead, up), metres; the origin is the ground between its feet.
#include "charfit.h"
#include "personkinds.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>
namespace mod::acting {
using Quat=enemypose::Quat;using Vec3f=enemypose::Vec3f;using V3=std::array<double,3>;
constexpr unsigned Joints=77;                                        // of the skeleton; joint 0 is the root, 1 the hips
int parentOf(unsigned joint);                                        // -1 the root's
// The bones of one body: how each joint lies from its parent, in the parent's axes (a latched frame's translations; charfit.h). standard(): about a grown man's.
struct Bones { std::vector<V3> t;double height=1;bool ok=false; };   // height: over the standard one's, by the legs
Bones bones(const charfit::Frame& bind);
Bones standard();
struct Look { double yaw=0,pitch=0; };                               // where the eyes go: radians to the right and up from straight ahead
struct Act { std::vector<Quat> q;Vec3f hips{}; };                    // every joint's rotation in its parent's axes, and where the hips are
// Somebody on the way (walking.h): where the feet are, in the body's axes, and at which moment of a stride they are. phase: 0 to 1, the right foot comes down at 0, the left one at .5.
struct Gait { double go=0,steps=0,up=1,speed=0,phase=0;struct Foot { V3 ankle{};double toe=0,heel=0,air=-1; } foot[2];double duck=0;bool quiet=false; };   // go: 0 standing in the pose, 1 on the way; steps: the same for the feet alone, which step as they turn too; up: 0 as the pose has them, 1 on their feet, for a pose that is none of standing (low); toe: turned outwards; heel: raised (less than 0: the toes), degrees; air: how far on its way through the air, 0 to 1, -1 down
// duck: 0 to 1, how far they go down because enemies are near, their arms over their head; quiet: a hand over their mouth instead, for BTs hear them breathe.
// seconds: the clock both games share; seed: so that two in the same pose do not breathe as one. talks: how much they talk now, 0 to 1.
Act act(const Bones&,personkinds::Pose,double seconds,uint32_t seed,const Look& look={},double talks=0,const Gait* gait=nullptr);
double rises(personkinds::Pose);                                          // seconds it takes to get up from it, 0: they stand
// Where every joint is, and how it is turned, in the body's axes: for tests and for whoever draws it.
struct Placed { std::vector<V3> at;std::vector<std::array<V3,3>> axes; };
Placed place(const Bones&,const Act&);
// Turns towards where somebody is, no further than a neck goes and no quicker than a head: call it with the same `now` it had before.
Look towards(const V3& eyes,const V3& them);                         // both in the body's axes
Look follow(const Look& now,const Look& wanted,double dt);
constexpr double YawMost=1.15,PitchMost=.6,LookMetres=9;
}
