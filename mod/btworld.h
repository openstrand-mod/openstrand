#pragma once
// The world's own gazers (the floating BTs) under the authority and puppets scheme (config `group_enemy_authority`,
// docs/reference/features/enemies.md "MULEs that react to every Sam", research/bt-multi-sam.md). Every game has the same gazers
// with the same locator UUID, each simulated on its own and noticing its own game's Sam only. With the option on, each gazer near
// this porter is a member with its own authority in the table the MULEs share (authority.h, through bt_authority.h's interest: how
// loud each Sam is to a gazer): the game of the Sam it notices runs it awake and native, every other game's copy has its AI asleep
// and is placed every frame from the authority's samples, its joints from the authority's pose stream (enemypose.h).
//
// This is the pure part: which gazers a game follows (select), a Sam's observation (observationOf, Speeds), what a game must
// wake when it stops following one (release) and the life a hit took (drop). No game, socket or clock. The glue
// (mod_runtime_bts.cpp) reads the gazers, asks the table, sleeps and wakes, places and says.
//
// A member's key: bt_identity::memberKey (bit 49, bits 40..47 left to the epoch, the low 40 bits a hash of the 16 bytes of the
// locator UUID; trapsteer.h isBtKey). It fits a STEER pose (52 bits) and an animation sample (enemyanim::KeyMax).
//
// What is known of a Sam, and what is not: speed (from his positions here: Speeds), crouching, riding and being caught (his presence
// flags), able (authority.h), and that he holds his breath (his presence flag Quiet: the game's own bit, vitals.h). Whether the Odradek's
// scan is anything a gazer notices is UNKNOWN: it is read as false. bt_authority's reach for a still crouching Sam who breathes is 6 m.
#include "bt_authority.h"
#include "bt_identity.h"
#include "bts.h"
#include "worldmules.h"
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <vector>
namespace mod::btworld {
using Vec3=std::array<double,3>;   // the game's axes: x, y flat, z up
constexpr double TrackM=60;        // a gazer this near this porter is followed ...
constexpr double KeepM=80;         // ... and one already followed until it is this far
constexpr double OtherM=250;       // with no other player this near (his last known place) nothing is followed: every gazer is native ...
constexpr double OtherKeepM=280;   // ... and while something is followed, until the nearest is this far
constexpr size_t MembersMax=24;    // at most this many, the nearest first, one already followed as if KeptBonusM nearer
constexpr double KeptBonusM=10;
constexpr uint32_t LodRealized=2;  // bts::Gazer::lod of a gazer with a body [rec: the live list, 2026-12-02]
uint64_t gazerKey(const std::array<uint8_t,16>& uuid);   // 0: not an identity (the null UUID)
// One gazer as the game shows it: its actor's record (bts::readGazers), its place, and whether its actor has an entity.
struct Look {bts::Gazer g;Vec3 at{};bool entity=false;};
inline bool live(const Look& l){return l.g.life>0;}
struct Pick {uint64_t key=0;size_t index=0;double metres=0;bool remote=false;uint64_t player=0;uint8_t epoch=0;Vec3 at{};};   // remote: followed for its authority's said place, its own copy being anywhere
// The gazers to follow now. One counts when it is alive, realized (LOD 2 with an entity), has an identity, stands within TrackM of
// the porter (KeepM when its key is in `tracked`) and is the only one of its key in the look; at most MembersMax, the nearest first
// (the key breaks a tie). `remote`: gazers another game runs (an authority that is not `self`) whose said place is within TrackM of the
// porter (KeepM when followed) are followed too, whatever their own copy's place or LOD here (alive and unique). Nothing at all when
// `on` is false, no BT area is active here (`areaActive`), the porter is unread, or no other player is near (otherM: his distance,
// nullopt nobody; OtherM, OtherKeepM while something is tracked).
std::vector<Pick> select(const std::vector<Look>&,const std::optional<Vec3>& porter,const std::set<uint64_t>& tracked,bool on,bool areaActive,
                         const std::optional<double>& otherM,const std::vector<worldmules::Heard>& remote={},uint64_t self=0);
// A Sam's speed in metres per second on the ground, from the places this game sees him at: the last two at least SampleMs apart.
// A jump beyond TeleportM is a teleport (0), the speed is dropped after StaleMs without a sample, and it never exceeds SpeedMax (bt_authority
// refuses an observation above 100).
constexpr uint64_t SampleMs=150,StaleMs=1500;constexpr double TeleportM=40,SpeedMax=30;
class Speeds {
public:
    void note(uint64_t player,const Vec3& at,uint64_t now);
    double of(uint64_t player,uint64_t now) const;
    void forget(uint64_t player){m_.erase(player);}
    void clear(){m_.clear();}
private:
    struct S {Vec3 at{};uint64_t at_t=0,speedAt=0;double speed=0;};
    std::map<uint64_t,S> m_;
};
// The observation of one Sam for bt_authority: flags are core.h's presence flags (Crouch, Vehicle, Caught, Quiet); scanning unknown.
bt_authority::Observation observationOf(uint64_t player,const Vec3& at,double speed,uint16_t flags,bool able);
// The members this game kept (worldmules::Kept: the id is 0 for a gazer) against the look: the same rule as the world MULEs'.
std::vector<enemies::Mule> asMules(const std::vector<Look>&);
inline worldmules::Release release(const std::vector<worldmules::Kept>& kept,const std::set<uint64_t>& tracked,const std::vector<Look>& look,bool readable,bool all){
    return worldmules::release(kept,tracked,asMules(look),readable,all);}
// The life a puppet lost between two polls (0 when it lost less than DropMin or gained), and a life lowered by an amount.
constexpr float DropMin=0.5f;
float drop(float before,float after);
float lowered(float life,float amount);
}
