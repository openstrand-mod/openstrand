#pragma once
// What a person covers of the picture (overlay.h Part): limbs, chest and head where the game's pose has them now, and the cases on the
// back. The overlay is drawn over the finished picture, so a ring on the ground behind Sam has to be left out where he stands in front
// of it; a box round him left a hole beside his legs and still ran over his cargo. Pure: the runtime reads the joints
// (mod_runtime_sight.cpp), this makes shapes of them.
#include "carry_place.h"
#include "overlay.h"
#include "puppet.h"
#include <array>
#include <string>
#include <vector>
namespace mod::silhouette {
using overlay::Part;using overlay::Vec3;
// Where the joints this needs are in a body's list, by name (JNT_<side>_B_<number>_<what>: the same on Sam, the other characters and
// the people the game's enemies are). -1: it has none.
struct Joints {
    int hips=-1,chest=-1,neck=-1,head=-1;
    struct Side { int arm=-1,elbow=-1,hand=-1,thigh=-1,knee=-1,foot=-1,toe=-1; };std::array<Side,2> side{};
    bool person() const {return hips>=0&&chest>=0&&head>=0&&side[0].thigh>=0&&side[1].thigh>=0;}
};
Joints find(const std::vector<std::string>& names);
Vec3 world(const puppet::Transform& body,const Vec3& model);              // a place in a body's own frame (right, forward, up), in the world
std::vector<Part> person(const Joints&,const std::vector<Vec3>& at);     // at: every joint's place in the world. Not a person: nothing
std::vector<Part> standing(const Vec3& feet);                             // somebody whose joints are not known
Part box(const puppet::Transform& at,const Vec3& half,float round);
// The backpack and what is on it: `pack` the backpack entity's pose, `cases` where they sit against it (carry_place.h).
// A case is 0.38 m across, 0.55 m (S: half that) along the back and 0.13 to 0.40 m thick by its volume (game_offsets.md, "ordinary case
// dimension constants"); one whose volume is not known is taken for a large one. The place of a small one is its middle. A larger one's
// is not (live: an equipment case turned on the pack, its place at one edge), so on the back it gets the whole of its layer: the game
// packs to one column 0.38 m wide, from GridLow to GridHigh up the pack, and lays those on top from GridNear to GridFar behind it.
constexpr double GridLow=-.299,GridHigh=.249,GridNear=.095,GridFar=-.453;
Vec3 caseHalf(uint8_t volume);
Part pod(const puppet::Transform& at);                                    // the BB on his chest
std::vector<Part> load(const puppet::Transform& pack,const std::vector<carryplace::Placed>& cases);
constexpr double SeeM=60;constexpr size_t Most=10;                        // people further from the camera are too small to matter; the nearest so many
}
