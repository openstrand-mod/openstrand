#pragma once
// The world's own MULEs and Homo Demens (camps) under the authority and puppets scheme (config `group_enemy_authority`,
// docs/reference/features/enemies.md "MULEs that react to every Sam", research/world-mule-authority.md). Every game has
// the same camp MULEs with the same locator UUID, each simulated on its own and chasing its own game's Sam. With the
// option on, each MULE near this porter is a member with its own authority exactly as a trap's member is (authority.h,
// the same table): the game of the Sam it engages runs it awake and native, every other game's copy has its AI asleep and
// is animated and placed from the authority's (enemyanim.h through the relay's ACT, trapsteer.h through its STEER).
// Per member, not per camp: the MULEs of one camp split over the Sams that fight them.
//
// This is the pure part: which MULEs a game follows (select), their wire keys (worldKey), and what a game must wake when it
// stops following a member (release). No game, socket or clock. The glue (mod_runtime_registry.cpp tickWorldMules) reads the
// MULEs, asks the table, says and hears poses, sleeps and wakes.
//
// A member's key: bit 50 set, bit 51 clear (a trap member's key has bit 51), bits 48 and 49 clear, bits 40..47 left to the
// epoch (authority::withEpoch), the low 40 bits a hash of the 16 bytes of the locator UUID. The key fits a STEER pose (52
// bits) and an animation sample (enemyanim::KeyMax). Two MULEs of one look with one key are both left alone.
#include "authority.h"
#include "enemies.h"
#include "trapsteer.h"
#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::worldmules {
using Vec3=std::array<double,3>;   // the game's axes: x, y flat, z up
constexpr double TrackM=110;       // a MULE this near this porter is followed ...
constexpr double KeepM=140;        // ... and one already followed until it is this far
constexpr double OtherM=250;       // with no other player this near (his last known place) nothing is followed: every MULE is native ...
constexpr double OtherKeepM=280;   // ... and while something is followed, until the nearest is this far (a player at the edge does not flip it)
constexpr size_t MembersMax=24;    // at most this many, the nearest first
constexpr size_t SayMax=12;        // a STEER carries at most this many (bc::SteerPosesMax), the longest unsaid first
uint64_t worldKey(const std::array<uint8_t,16>& uuid);
constexpr bool isWorld(uint64_t key){return trapsteer::isWorldKey(key);}
// The group for the spread of members over the Sams (authority::Entry::group): the 128 m cell the MULE stands in (the camp's
// own UUID is not read here). Never 0.
uint64_t groupOf(const Vec3& at);
struct Pick {uint64_t key=0;size_t index=0;double metres=0;uint64_t group=0;};   // index: the MULE's place in the look's list
// The members to follow now. A MULE counts when it has a body (LOD 2: the actor the game realized), does not ride, is not
// removed (state 5) and stands within TrackM of the porter (KeepM when its key is in `tracked`); at most MembersMax, the
// nearest first (the key breaks a tie), deterministic. Nothing at all when `on` is false, when no other player is known within
// OtherM (OtherKeepM while `tracked` is not empty; otherM: his distance, nullopt: nobody) or the porter is not read.
std::vector<Pick> select(const std::vector<enemies::Mule>&,const std::optional<Vec3>& porter,const std::set<uint64_t>& tracked,bool on,const std::optional<double>& otherM);
// What this game kept of one member it follows: its actor as read when it was put to sleep, and whether it did.
struct Kept {uint64_t key=0,address=0;uint32_t id=0;std::array<uint8_t,16> uuid{};bool slept=false;};
struct Release {std::vector<uint64_t> wake;     // slept copies to wake (their AI) and stop writing: the actor is in this look's list as the same one
                std::vector<uint64_t> forget;   // kept but gone, or never slept: dropped without a call (the world freed them)
                std::vector<uint64_t> keep;};   // slept, and the look cannot say now (readable false): kept to try again, never forgotten
// Which kept members are no longer followed (not in `tracked`, or all of them with `all`: the option off, no other player,
// disconnected) and what to do about each. A slept member whose actor is in `look` (address, id and uuid all match) is woken; one
// whose actor is not there is gone with the world's own despawn or a load, and nothing is called on it. With the look not readable
// (`readable` false: the list came back empty) a slept member is kept for the next look, never forgotten.
Release release(const std::vector<Kept>&,const std::set<uint64_t>& tracked,const std::vector<enemies::Mule>& look,bool readable,bool all);
}
