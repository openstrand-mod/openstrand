#pragma once
// MULEs in the same place in group play (config `group_enemy_positions`, opt-in, with group_enemies; README.md "MULEs in
// the same place in group play"). Each game still simulates its own MULEs. The MULEs near a camp are grouped by the cell
// of a 128 m grid they stand in (ds::broadcast::steerCell): an enemy group. For each group one game, its authority, says
// where its MULEs are, about twice a second, through the relay (core/broadcast.h STEER, types 106 and 107) to the players
// near; the other games walk their own MULE with the same locator UUID there with the game's forced destination
// (mule_goal.h), the way the two-player experiment `enemy_position_goal` does, and teleport it (enemy_poses.h) when it
// is SteerSnapM or more off while it walks, SnapM or more off when it does not take the walk.
//
// Who holds a group: the game whose porter is nearest the cell's centre (flat), decided by each game from what the
// holders say, with nothing else on the wire. Only a holder sends; each STEER says the holder's distance to the centre
// of every group it holds. A game takes a group that has MULEs near its porter when nobody holds it, or when its porter
// is HandoffM nearer the centre than the nearest holder's (the hand-off's hysteresis: two porters about as near never
// hand it back and forth). Two holders of one group (both took it at once, or a hand-off) settle it at the next STEER:
// the nearer keeps it (decimetres as on the wire, the lower player id on a tie) and the other lets it go. A holder whose
// porter has no MULE of that group near any more lets it go; a holder that says nothing for ClaimStaleMs holds nothing,
// and its poses move nothing after PoseStaleMs. A game never moves a MULE it says itself.
//
// One MULE, one voice. A MULE that stands on the two sides of a cell's edge in two games (live: the edge x = 1408 ran
// through a camp, each of two porters 8 m apart held one side) would be said by both holders, or by neither. So a
// holder also says the MULEs near it that stand in a group held elsewhere here when no holder says them from the
// group they stand in there (it puts them in its nearest group), and a MULE said by two holders is the better claim's
// (one said from the group it stands in first, then the distance of the group it is said in, then the lower id, as for
// a group): the other game follows it.
//
// No game, socket or clock here: the mod hands in what it heard, its sample of MULEs (enemyposes::Sampler) and its
// porter's place, and does what the plan says. Herd is a game without the game for the fake world's tests.
#include "enemies.h"
#include "../core/broadcast_client.h"
#include "../core/core.h"
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>
namespace mod::groupmules {
namespace bc=ds::broadcast;
constexpr uint64_t LookMs=200;          // one look every this often
constexpr uint64_t SendMs=500;          // a holder's STEER at most this often (the server takes one in bc::SteerEveryMs)
constexpr uint64_t ClaimStaleMs=1500;   // a holder silent this long holds nothing (three STEERs lost)
constexpr uint64_t PoseStaleMs=1000;    // a holder's poses older than this move nothing (ds::EnemyStaleMs)
constexpr double HandoffM=15;           // a game takes a held group only when this much nearer its centre than the holder
// A MULE with a body walks to the holder's place (the forced destination) and is teleported only from an error of
// SteerSnapM while it takes the walk; one that does not take it (it stands in a wait step: live, a copy stood 4.5 to
// 13 m from the holder's for half a minute, 77 writes refused) is teleported from SnapM, as in two-player play
// (enemy_poses.h). Live, a walking copy trailed the holder's 5 to 9 m once the camp was alarmed: the forced walk is
// slower than the holder's MULE, so a lag that big does not close by walking.
#ifndef MUTANT_GROUPMULES_STANDSNAP
constexpr double SnapM=4;
#else
constexpr double SnapM=10;
#endif
#ifndef MUTANT_GROUPMULES_STEERSNAP
constexpr double SteerSnapM=10;
#else
constexpr double SteerSnapM=15;
#endif
using Cell=std::pair<int32_t,int32_t>;
// The flat distance from a place (the game's axes) to a cell's centre, in decimetres as the wire carries it.
uint16_t decimetres(const std::array<double,3>& at,const Cell&);
struct Counters {
    uint64_t heard=0,taken=0,released=0,lost=0;   // STEERs taken in; groups taken; let go (no MULE near); given up to a nearer holder
};
struct Plan {
    std::vector<bc::SteerGroup> say;          // the groups this game holds now, with its MULEs in them (empty: nothing to say)
    std::vector<ds::EnemyPose> follow;        // where the holders have the MULEs of the groups held elsewhere (game axes)
    std::map<Cell,uint64_t> following;        // group -> the holder followed
    std::vector<Cell> taken,released,lost;    // what changed at this look
};
class Authority {
public:
    // A STEER the relay passed on: everything its source held before is replaced by what it says now.
    void heard(const bc::SteerNews&,uint64_t now);
    // One look. self: this player's id; sample: this game's standing MULEs near its porter (at most bc::SteerPosesMax,
    // keys increasing); porter: the game's axes.
    Plan step(uint64_t self,const ds::EnemyPoses& sample,const std::array<double,3>& porter,uint64_t now);
    void forget();                             // another world: nothing held, nothing heard
    bool holds(const Cell& c) const {return held_.count(c)!=0;}
    size_t held() const {return held_.size();}
    const Counters& counters() const {return counters_;}
private:
    struct Claim { uint16_t distance=0; uint64_t at=0; std::vector<bc::SteerPose> poses; };
    std::map<Cell,std::map<uint64_t,Claim>> claims_;   // group -> holder -> what it said last
    std::set<Cell> held_;Counters counters_;
};
// The core's pose of a MULE as the wire carries it, and back.
bc::SteerPose wire(const ds::EnemyPose&);
ds::EnemyPose pose(const bc::SteerPose&);
// A game without the game (the fake world): MULEs at places, the forced destination walked at WalkMps, the teleport.
class Herd {
public:
    static constexpr double WalkMps=1.5;
    void set(uint64_t key,const std::array<double,3>& at,bool standing=true);
    void waits(uint64_t key,bool);                       // it stands in a wait step: the forced destination is refused
    std::vector<enemies::Mule> mules() const;            // as enemies::readMules gives them: each with a body (LOD 2)
    bool steer(uint64_t key,const std::array<double,3>& to);
    bool teleport(uint64_t key,const std::array<double,3>& to);
    void walk(uint64_t now);                             // every MULE with a destination a step towards it
    std::optional<std::array<double,3>> at(uint64_t key) const;
    uint64_t steers=0,teleports=0;
private:
    struct One { std::array<double,3> at{}; bool standing=true,waits=false; std::optional<std::array<double,3>> to; };
    std::map<uint64_t,One> mules_;uint64_t walked_=0;
};
}
