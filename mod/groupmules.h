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
// In view a walking copy is teleported from 6 m (live gn126, 10 m: the followers 4 to 6.6 m off in median, up to 16 m;
// the owner's call: the same place over fewer jumps).
#ifndef MUTANT_GROUPMULES_STEERSNAP
constexpr double SteerSnapM=6;
#else
constexpr double SteerSnapM=10;
#endif
// Aiming ahead (live 2026-11-22: a copy sent to the holder's newest place, under a metre ahead of it, arrived, its walk
// ended and the next write was refused as "not walking"; it crept 0.1 to 0.7 m in four seconds while the holder's MULE
// walked 2 to 3 m). Each holder's MULE has a velocity from its last two places heard, TrackMinMs to TrackMaxMs apart
// (none above enemyposes::FastMps: a jump). Followed, its place is moved on by that velocity for the age of the pose (at
// most NowMaxM: where it is now, for the error and a teleport) and the walk goes to where it will be LeadS later (at most
// LeadMaxM beyond); a MULE slower than MovingMps stands, and is aimed at where it stands.
constexpr double LeadS=2,LeadMaxM=6,NowMaxM=3,MovingMps=0.3;
constexpr uint64_t TrackMinMs=250,TrackMaxMs=2000;
// A new destination makes the walk task claim it again (game_offsets.md, "What gives a MULE its goal": a move of over
// 0.1 m calls 0x2f141e0); live the copy hardly moved while it was given one every STEER. A copy walking to its last
// destination is given a new one only when that is RetargetM from the last, or RetargetMs after it (live gn126 with 2 m
// and 2 s: few new destinations while the holder's MULE turned).
constexpr double RetargetM=1;
constexpr uint64_t RetargetMs=1000;
class Aims {
public:
    bool due(uint64_t key,const std::array<double,3>& aim,uint64_t now) const;   // a new destination for this MULE?
    void wrote(uint64_t key,const std::array<double,3>& aim,uint64_t now){last_[key]={aim,now};}
    void forget(){last_.clear();}
private:
    std::map<uint64_t,std::pair<std::array<double,3>,uint64_t>> last_;
};
// The walk's gait (mule_goal.h `steer`, the game's own `!ds_request_move_speed`: 0 walk, 1 run, 2 sprint, as the walk task
// writes it): run when the holder's MULE goes faster than a walk, or when the copy is CatchUpM behind one that moves
// (at the same gait a copy behind never closes the gap).
constexpr double RunMps=2.2,CatchUpM=2;
constexpr float Walk=0,Run=1;
// Out of the porter's view a copy is teleported from HiddenSnapM: the camera the HUD draws with (hudmarkers.h camera),
// its view direction the row of its rotation that points most nearly at the porter (within 45 degrees, as an aimed
// ping takes it); a place is in view within ViewHalfDeg of that direction (wider than the game's field of view: the
// camera turns between two looks) or within ViewNearM of the camera. Both ends of the jump must be out of view. Without
// a camera read everything counts as in view.
constexpr double HiddenSnapM=1.5,ViewHalfDeg=70,ViewNearM=3;
using Cell=std::pair<int32_t,int32_t>;
// The flat distance from a place (the game's axes) to a cell's centre, in decimetres as the wire carries it.
uint16_t decimetres(const std::array<double,3>& at,const Cell&);
struct Counters {
    uint64_t heard=0,taken=0,released=0,lost=0;   // STEERs taken in; groups taken; let go (no MULE near); given up to a nearer holder
};
struct Lead { std::array<double,3> at{}; double speed=0; };   // where to walk a followed MULE, and its holder's speed (m/s)
struct Plan {
    std::vector<bc::SteerGroup> say;          // the groups this game holds now, with its MULEs in them (empty: nothing to say)
    std::vector<ds::EnemyPose> follow;        // where the holders have the MULEs of the groups held elsewhere now (game axes)
    std::map<uint64_t,Lead> lead;             // key -> where its walk goes (each one in follow)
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
    struct Track { std::array<double,3> at{},velocity{}; uint64_t heard=0; bool moving=false; };
    std::map<Cell,std::map<uint64_t,Claim>> claims_;   // group -> holder -> what it said last
    std::map<std::pair<uint64_t,uint64_t>,Track> tracks_;   // (holder, key) -> its last place and velocity
    std::set<Cell> held_;Counters counters_;
};
// The gait for a followed MULE `error` metres from where its holder has it.
float gait(const Lead&,double error);
// The view: where the camera is and the direction it looks; none when no row points near the porter.
struct View { std::array<double,3> at{},forward{}; };
std::optional<View> view(const std::array<double,3>& camera,const std::array<float,9>& rows,const std::array<double,3>& porter);
bool seen(const View&,const std::array<double,3>& place);
// The followed MULEs whose copy here and whose holder's place are both out of view: key -> HiddenSnapM (for
// enemyposes::Corrector::decide). Empty without a view.
std::map<uint64_t,double> hidden(const Plan&,const std::vector<enemies::Mule>&,const std::optional<View>&);
// The core's pose of a MULE as the wire carries it, and back.
bc::SteerPose wire(const ds::EnemyPose&);
ds::EnemyPose pose(const bc::SteerPose&);
// A game without the game (the fake world): MULEs at places, the forced destination walked at WalkMps, the teleport.
class Herd {
public:
    static constexpr double WalkMps=1.5,RunMps=3,ArriveM=1;
    void set(uint64_t key,const std::array<double,3>& at,bool standing=true);
    void waits(uint64_t key,bool);                       // it stands in a wait step: the forced destination is refused
    void pauses(uint64_t key,uint64_t ms);               // a walk ends ArriveM from its destination, and it stands this long (refused)
    std::vector<enemies::Mule> mules() const;            // as enemies::readMules gives them: each with a body (LOD 2)
    bool steer(uint64_t key,const std::array<double,3>& to,float gait=Walk);
    bool teleport(uint64_t key,const std::array<double,3>& to);
    void walk(uint64_t now);                             // every MULE with a destination a step towards it
    std::optional<std::array<double,3>> at(uint64_t key) const;
    // Its AI asleep (the authority scheme, worldmules.h: MsgSleepAIIndividual) or awake; a sleeping MULE does not walk.
    bool sleep(uint64_t key,bool asleep);
    bool asleep(uint64_t key) const;
    uint64_t sleeps=0,wakes=0;   // calls that changed it
    uint64_t steers=0,teleports=0,runs=0;double walkMps=WalkMps;uint64_t restartMs=0;   // its walk's pace; a new destination stands it this long
private:
    struct One { std::array<double,3> at{}; bool standing=true,waits=false,run=false,asleep=false; std::optional<std::array<double,3>> to; uint64_t pause=0,until=0,start=0; };
    std::map<uint64_t,One> mules_;uint64_t walked_=0;
};
}
