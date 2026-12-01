#pragma once
// Trap members in the same place in every game of a convoy (docs/reference/features/jobs.md "Trap members in the same
// place"). A spawn trap made in several games (its option games=all) is one trap: one game owns it (the option owner:
// the game of who set it off, or the convoy's host) and says where each of its members is, about twice a second, through
// the relay's STEER (core/broadcast.h types 106 and 107, the path group_enemy_positions uses for MULEs); every other game
// moves its own copy of that member there with the steering its spawner already has (the forced destination for the
// walking kinds, a placement for the bosses). Any number of games: each owner says its own traps, each mirror hears the
// owner of each trap and nobody else.
//
// A member's key (on the wire, u56; one key space with the MULEs', told apart by KeyBit): the convoy's id (24 bits), the
// trap's trigger (6 bits), the member's index in the trap (8 bits: the registry's members in placement order).
// Flags (4 bits): Alive, Attacking, Caught (it holds a porter). A member's target is whatever the owner's game chases
// (its porter, or a remote player's body: Member::target, not on the wire): the mirrors follow the place, not the aim.
//
// Pure: no game, socket or clock. The mod hands in its members' places and what the relay passed on, and does the moves.
// A structure or prop family later uses the same keys and the same Owner and Mirror (a placement that moves).
#include "../core/broadcast_client.h"
#include "authority.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::trapsteer {
namespace bc=ds::broadcast;
using Vec3=std::array<double,3>;   // the game's axes: x, y flat, z up
constexpr uint64_t KeyBit=uint64_t(1)<<51;
constexpr uint64_t memberKey(uint32_t team,unsigned trigger,unsigned member){return KeyBit|uint64_t(team&0xffffff)<<14|uint64_t(trigger&63)<<8|uint64_t(member&255);}
constexpr bool isTrapKey(uint64_t k){return (k&KeyBit)!=0&&k<=bc::SteerKeyMax;}
// A world MULE's key (worldmules.h): bit 50 set, bit 51 clear (not a trap's), bits 48 and 49 clear, bits 40..47 free for the
// epoch (authority::withEpoch), the low 40 bits a hash of its locator UUID.
constexpr uint64_t WorldBit=uint64_t(1)<<50;
constexpr bool isWorldKey(uint64_t k){return (k&WorldBit)!=0&&(k>>48)==4&&k<=bc::SteerKeyMax;}
// A world BT's key (btworld.h, bt_identity.h): bit 49 set, bits 48, 50 and 51 clear, bits 40..47 free for the epoch, the low 40
// bits a hash of its locator UUID. It travels in the same STEER and is said by the same Owner as the MULEs' and the traps'.
constexpr uint64_t BtBit=uint64_t(1)<<49;
constexpr bool isBtKey(uint64_t k){return (k&BtBit)!=0&&(k>>48)==2&&k<=bc::SteerKeyMax;}
constexpr uint32_t keyTeam(uint64_t k){return uint32_t((k>>14)&0xffffff);}
constexpr unsigned keyTrigger(uint64_t k){return unsigned((k>>8)&63);}
constexpr unsigned keyMember(uint64_t k){return unsigned(k&255);}
constexpr uint64_t trapOf(uint64_t k){return k&~uint64_t(255);}   // the trap's key (member 0's, without the member)
enum Flag : uint8_t { Alive=1, Attacking=2, Caught=4 };
// Who owns a trap: "trigger" (the default: who set it off) or "host" (who started the convoy).
inline uint64_t ownerOf(const std::string& mode,uint64_t triggerPlayer,uint64_t host){return mode=="host"?host:triggerPlayer;}
struct Member { uint64_t key=0;Vec3 at{};double heading=0;uint8_t flags=Alive;uint64_t target=0; };   // target: 0 the owner's porter, else a player's relay id
constexpr uint64_t StaleMs=1500;    // a member not heard this long is not moved
constexpr uint64_t LeadMs=400;      // a heard place carried forward by its speed at most this far
constexpr double WalkM=2,SnapM=12;  // a copy walks to the owner's place beyond WalkM and is put there beyond SnapM
// The owner's side: which of its members to say now (the oldest said first, at most `room` poses and SteerGroupsMax
// cells: the rest next time), as STEER groups (cells and keys in the wire's order).
class Owner {
public:
    std::vector<bc::SteerGroup> say(const std::vector<Member>&,uint64_t now,size_t room=bc::SteerPosesMax);
    void forget(){said_.clear();}
private:
    std::map<uint64_t,uint64_t> said_;
};
// A mirror's move of its copy: Walk to `to` (the forced destination, a boss's clamp centre), or Snap there (a teleport,
// a placement) when it is far off.
enum class Do : uint8_t { None, Walk, Snap };
struct Move { Do what=Do::None;Vec3 to{};double error=0; };
class Mirror {
public:
    // The owner of a trap (its trap key, trapOf) as this game reckons it; poses of a trap from anyone else are dropped.
    void owner(uint64_t trap,uint64_t player){owners_[trap]=player;}
    // A member with an authority of its own (authority.h, sync=authority): its poses are taken from that player only,
    // whoever owns its trap. A pose's key may carry an epoch (authority::withEpoch): the member is its bare key.
    void member(uint64_t key,uint64_t player){members_[key]=player;}
    void heard(const bc::SteerNews&,uint64_t now);
    // Where the owner's member is now: its last place carried forward by its speed (at most LeadMs); nullopt when it was
    // never heard or is stale.
    std::optional<Member> where(uint64_t key,uint64_t now) const;
    // The move for this game's copy at `here`: nothing within walkM, a walk up to snapM, a snap beyond.
    Move plan(uint64_t key,const Vec3& here,uint64_t now,double walkM=2,double snapM=12) const;
    void forget(){owners_.clear();members_.clear();seen_.clear();}
    size_t dropped=0;   // poses of a trap from a player who does not own it
private:
    struct Seen { Member last,before;uint64_t at=0,beforeAt=0;bool two=false; };
    std::map<uint64_t,uint64_t> owners_,members_;std::map<uint64_t,Seen> seen_;
};
// The members' groups with the poses of group_enemy_positions (`more`) added, as one STEER: the client sends one STEER every
// SteerEveryMs whoever asks, so two senders would take each other's turns (live 2026-12-02: 2.4 s without a word of a running
// MULE). `more` fills what room is left (SteerPosesMax poses, SteerGroupsMax cells), its cell's distance is the one said, and
// cells and keys stay in the wire's order. PositionsRoom: the poses a saying with `more` leaves to it.
constexpr size_t PositionsRoom=2;
std::vector<bc::SteerGroup> with(std::vector<bc::SteerGroup> members,const std::vector<bc::SteerGroup>& more);
// Only the trap members of a STEERED (the rest: the MULEs of group_enemy_positions), and the rest without them. `world`
// (given: group_enemy_authority) says which keys of the world's MULEs and BTs this game tracks (isWorldKey or isBtKey and a member of its
// table): those go with the trap members, and never to the rest (groupmules.h's holders), whose keys are a MULE's own 52 bits.
bc::SteerNews trapPart(const bc::SteerNews&,bool trap,const std::function<bool(uint64_t)>& world={});
}
