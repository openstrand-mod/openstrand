#pragma once
// Retargeting maths for character bodies (docs/design/character-choice.md 3.5, 3.6): a pose recorded on Sam's skeleton
// (skeleton.h) drives a body with other proportions. The body's own bind translations are latched from its first plausible
// frames; the fit is the hips height ratio from them, checked against the leg bones (a body whose first frames are not a
// standing rest pose, such as a seated one, gets the leg ratio) and clamped; the rotations are copied per joint by name,
// the hips translation is scaled by the ratio, and the root and every scale are left alone.
//
// Ported with permission from Stranded Together (TrollTaylor/stranded-together@781ee2a): the latch, the pelvis ratio, the
// leg check and the clamp of native/mod/real_body.cpp and body_fit.hpp, as parameters here.
//
// Pure: no game memory, no Windows, no clock.
#include "skeleton.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace mod::charfit {
using Quat=enemypose::Quat;
using Vec3f=enemypose::Vec3f;
// One local joint transform of the body's pose buffer (0x30 bytes in the game): rotation xyzw, translation, scale.
struct Joint { Quat q{0,0,0,1}; Vec3f t{0,0,0}; Vec3f s{1,1,1}; };
using Frame=std::vector<Joint>;

// Every number is a setting with the partner's measured value as its default.
struct Params {
    unsigned latchFrames=10;          // character_latch_frames: plausible frames latched before the fit (the last one is kept)
    unsigned latchMaxSeen=120;        // frames looked at before the latch finishes with what it has
    float samPelvisLen=1.0f;          // Sam's rest hips translation length, metres
    float samLegLen=0.829f;           // Sam's thigh + shin, metres per leg
    unsigned samPelvis=1;             // Sam's joint indices (the layout of the pose) of the hips ...
    std::array<unsigned,4> samLegs{62,63,67,68};   // ... and of right knee, right foot, left knee, left foot
    std::array<unsigned,2> samArms{7,36};          // ... and of the right and left upper arms (JNT_R_B_001_Arm, JNT_L_B_001_Arm)
    float legTolerance=0.08f;         // above this relative gap the leg ratio replaces the hips ratio
    float legMin=0.3f;                // a leg shorter than this (either side) is not measured
    float ratioMin=0.75f,ratioMax=1.25f;   // the clamp of the ratio
    float pelvisMin=0.5f,pelvisMax=1.3f;   // plausible hips translation length of a latched frame
    float normLow=0.98f,normHigh=1.02f;    // plausible squared rotation length
    float transMax=2.5f;                   // plausible translation component
    float scaleMin=0.05f,scaleMax=20.0f;   // plausible scale component
    float unitTolerance=0.02f;             // a pose rotation whose squared length is further from 1 is refused
};

// Which body joint each pose joint drives, by joint name; -1 where the body has no such name (or a name twice: the first).
struct Rig {
    std::vector<int> map;          // one entry per pose joint
    int hips=-1;                   // the body's joint for Params::samPelvis
    std::array<int,4> legs{-1,-1,-1,-1};   // the body's joints for Params::samLegs (all four or none)
    bool legsMapped() const {return legs[0]>=0&&legs[1]>=0&&legs[2]>=0&&legs[3]>=0;}
    std::array<int,2> arms{-1,-1};         // the body's joints for Params::samArms (-1: that arm is not mapped)
};
Rig makeRig(const std::vector<std::string>& poseNames,const std::vector<std::string>& bodyNames,const Params& p=Params{});

bool plausible(const Frame&,const Rig&,const Params&,float* hipsLen=nullptr);

// Latches the body's own bind pose: feed it the pose buffer's frames before any write of ours.
class Latch {
public:
    Latch(unsigned joints,const Rig& rig,const Params& p=Params{}):joints_(joints),rig_(rig),p_(p){}
    // Takes one frame (joints entries; plausible: unit rotations, sane translations and scales, the hips length in range). True while it is still latching. A frame of the wrong size, or not plausible, is seen
    // but not kept; the latch is done after latchFrames good frames, or latchMaxSeen frames seen.
    bool feed(const Frame&);
    bool done() const;
    bool ok() const {return good_>0;}      // at least one plausible frame
    unsigned good() const {return good_;}
    unsigned seen() const {return seen_;}
    const Frame& frame() const {return last_;}   // the last plausible frame
private:
    unsigned joints_;Rig rig_;Params p_;unsigned good_=0,seen_=0;Frame last_;
};
struct Fit {
    bool ok=false;           // a ratio was computed from a latch (false: ratio is 1)
    float ratio=1.f;         // what the hips translation is scaled by (clamped)
    float pelvisRatio=0.f;   // latched hips length over Sam's (0: not measured)
    float legRatio=0.f;      // the legs' ratio (0: not measured)
    bool legUsed=false;      // the legs replaced the hips ratio
    bool clamped=false;
    // Degrees each upper arm is turned out from the body (characters::Fit arm_spread_deg; 0 for most bodies). Sam's arm
    // angles on a much wider torso lay the hands against it: Deadman's black gloves on his black jacket and belly (a tester
    // saw no hands, 2026-12-15; live with 14 degrees his hanging hands stand 0.49 m out from his chest, 0.32-0.40 m before).
    // Both upper arms of the human layout hang along their local y (the right
    // +y, the left -y) with local z forward (right) or back (left), so the same turn about local z, -spread, swings either
    // arm outward (read live 2026-12-17 with tools/dskit/kit/charjoints.py).
    float armSpreadDeg=0.f;
};
// The fit of a latched frame. sameSkeleton: the body runs on Sam's own Skeleton, ratio 1.
Fit computeFit(const Frame& latched,const Rig&,const Params& p=Params{},bool sameSkeleton=false);

struct Stats {
    uint64_t applied=0;          // poses written
    uint64_t refusedBad=0;       // poses skipped whole: a non-finite or non-unit rotation, non-finite hips, wrong shape
    uint64_t jointsWritten=0;
};
// Writes the pose over `body` (n joints of the body's layout): the rotation of every joint the pose sets, copied to the
// joint the rig maps it to, on the short way round from the body's current rotation; the hips joint's translation, scaled by
// fit.ratio, and an upper arm turned out by fit.armSpreadDeg about its own z. Joint 0 (the root, on either side) and every scale are never written; a joint the pose does not set, and every
// other translation, keep the body's value. A pose with a non-finite hips or rotation, or a shape that does not fit the rig,
// is skipped whole and counted (false).
bool apply(const skeleton::Pose&,const Rig&,const Fit&,Joint* body,size_t n,Stats&,const Params& p=Params{});
// The pose rotation `q` of an upper arm turned out by `spreadDeg` (Fit::armSpreadDeg) about its own z; `q` itself for 0 or a
// value that is not finite. The animate hook (animpose.h) turns the arm the same way before it moves the body towards it.
Quat spreadArm(const Quat& q,float spreadDeg);
}
