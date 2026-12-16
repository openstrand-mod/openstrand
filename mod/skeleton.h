#pragma once
// A player's whole final skeleton pose, carried in their animation sample (core Animation::pose) and written over the
// joints of their body in the other games (mod/README.md "Other players' skeleton"). The animation controls (controls.h)
// make a body move like the porter to a degree or two where the game's network follows them; this carries the joints'
// rotations themselves, as the porter's game posed them after its animation network, IK and the rest of its own changes
// (the model's current pose record, game_offsets.md "final pose destination"), so the body shows their pose whatever the
// controls leave out.
//
// Each sample is a whole keyframe: the receiver needs no earlier sample, a lost one costs nothing, and the body shows the
// sample due at the presence's own presentation time (broadcast_client takeAnimation), blended towards the next one, so
// the pose and the position stay in step. The sender reads the pose when a sample is due (at most every 50 ms).
//
// Wire (the pose bytes): u8 version (1) | u32 layout (FNV-1a of the joint names, enemyanim::layoutHash) | u16 joints
// (1..JointsMax) | u16 hipsJoint (below joints) | 3 x i16 hips (0.5 mm) | joint bitmap ceil(joints/8) bytes (bit j%8 of
// byte j/8; no bits past joints) | per set joint a u32 smallest-three quaternion (enemypose::pack). Little endian.
//
// Pure: no game, socket or clock (the caller passes ms).
#include "enemypose.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>
namespace mod::skeleton {
using Quat=enemypose::Quat;
using Vec3f=enemypose::Vec3f;
constexpr uint8_t Version=1;
constexpr size_t JointsMax=enemypose::EntryJointsMax,Head=1+4+2+2+6;
constexpr float HipsMax=enemypose::HipsMax;
constexpr uint64_t FadeInMs=150,FadeOutMs=250;
constexpr uint64_t HoldMs=300;   // a body keeps its last pose this long without a sample before it fades back to its own
// importance per joint: 0 always sent, 1 when the budget has room after every level-0 joint, 2 never (the root, a mount
// point with no mesh).
enum : uint8_t {Always=0,Room=1,Never=2};

struct Pose {
    uint32_t layout=0;
    uint16_t joints=0,hipsJoint=0;
    Vec3f hips{};               // the local translation of joint hipsJoint, metres, |c| <= HipsMax
    std::vector<bool> set;      // joints entries: the joints this pose carries
    std::vector<Quat> q;        // joints entries: local rotations, unit where set
    unsigned count() const;     // the joints set
    bool operator==(const Pose& o) const {return layout==o.layout&&joints==o.joints&&hipsJoint==o.hipsJoint&&hips==o.hips&&set==o.set&&q==o.q;}
};
size_t bytes(unsigned joints,unsigned set);
// The bytes of a pose; throws std::invalid_argument for one the wire cannot carry (joints, sizes, hips beyond HipsMax,
// hipsJoint not below joints, a set joint that is not a finite unit quaternion).
std::vector<uint8_t> encode(const Pose&);
// The pose, or nullopt for anything malformed (another version, truncated or longer than its joints say, joints out of
// range, bits past joints, hipsJoint not below joints).
std::optional<Pose> decode(const uint8_t*,size_t);

// The pose to send, from the porter's joint records (12 floats a joint: quaternion xyzw, translation xyz w, scale; the
// model's current pose record) within `budget` bytes: every level-0 joint, then level-1 joints in order while they fit;
// nullopt when the level-0 joints do not fit, the records are not finite unit rotations, or the shape is unusable.
std::optional<Pose> fromRecords(const float* records,uint16_t joints,uint32_t layout,uint16_t hipsJoint,
    const std::vector<uint8_t>& importance,size_t budget);

// The pose between a (fraction 0) and b (fraction 1) of the same layout: a joint set in both turns the short way, one set
// in only one of them keeps its value, the hips move in a straight line. b missing, another layout or a fraction outside
// 0..1 (not finite): a.
Pose blend(const Pose& a,const Pose* b,float fraction);

// How much of the received pose a body shows (0..1): towards 1 in FadeInMs while samples come, held HoldMs after the last,
// then towards 0 in FadeOutMs, so a pause, a layout the body does not share or a stream that stops blends with the
// body's own animation instead of snapping.
class Fade {
public:
    float step(bool have,uint64_t now);
    float weight() const {return w_;}
    void reset(){w_=0;at_=0;lastHave_=0;}
private:
    float w_=0;uint64_t at_=0,lastHave_=0;
};

// The snapshot for the animation workers (enemypose::Board): joint 0 (the body's own root) is never written.
bool toSnapshot(const Pose&,uint64_t entity,float weight,enemypose::Snapshot&);
}
