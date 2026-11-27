#pragma once
// Dynamic authority over a convoy trap's members (docs/reference/features/jobs.md "Authority: the engaged Sam's game
// owns a member", research/multi-sam-authority.md). Enemy AI chases only its own game's porter, so a member's copies
// cannot all think for themselves: one game's copy is awake and native (the authority), every other game's copy is a
// puppet (its AI asleep, placed where the authority says it is). The authority of a member is the game of the Sam the
// member engages: the nearest Sam to the member's place, with hysteresis. Every game computes that from the same data
// (the member's place from the authority's STEER poses, every player's porter), and the epoch carried in each pose's
// key settles a disagreement: a later epoch wins, the same epoch goes to the lowest player id.
//
// Who takes a member: only the game whose Sam is the new nearest claims it (the epoch one up) and starts saying it; the
// others adopt the claim when they hear it. A game that only thinks another Sam is nearer waits for that game's claim,
// so a member always has exactly the authority every game last heard. A trap option `sync=authority` turns it on (the
// default `owner`: trapsteer.h's owner says every member).
//
// Pure: no game, socket or clock.
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::authority {
using Vec3=std::array<double,3>;   // the game's axes: x, y flat, z up
constexpr double HysteresisM=8;    // another Sam takes over once it is this much nearer than the authority's Sam
constexpr double EngageM=80;       // and within this distance of the member (none within: the authority stays)
constexpr uint64_t HoldMs=1500;    // and has been for this long
constexpr uint64_t StaleMs=3000;   // an authority not heard this long: the nearest other live game takes the member
// The epoch travels in bits 40..47 of a STEER pose's key (trapsteer::memberKey uses bits 0..37 and KeyBit 51).
constexpr unsigned EpochShift=40;constexpr uint64_t EpochMask=uint64_t(0xff)<<EpochShift;
constexpr uint64_t withEpoch(uint64_t key,uint8_t e){return (key&~EpochMask)|uint64_t(e)<<EpochShift;}
constexpr uint8_t epochOf(uint64_t key){return uint8_t((key&EpochMask)>>EpochShift);}
constexpr uint64_t bare(uint64_t key){return key&~EpochMask;}
// a comes after b (serial arithmetic on 8 bits: a difference of 1..127 is later).
constexpr bool later(uint8_t a,uint8_t b){return a!=b&&uint8_t(a-b)<128;}
struct Sam {uint64_t player=0;Vec3 at{};};   // a live player's porter (this game's own included)
// One member: its authority and epoch; heardAt: the authority's last pose (this game's own claim counts as heard);
// candidate: the Sam nearer by HysteresisM since candidateSince; pin: a lab hand-over (0: none); handovers: authority
// changes this game saw; claims: of those, its own.
struct Entry {uint64_t player=0,heardAt=0,candidate=0,candidateSince=0,pin=0;uint8_t epoch=0;uint32_t handovers=0,claims=0;};
enum class Why : uint8_t {None,Nearer,Stale,Pinned};
const char* name(Why);
class Table {
public:
    // A member this game knows: its first authority is the trap's owner (epoch 0). True when it is new.
    bool track(uint64_t key,uint64_t owner,uint64_t now);
    // A pose of member `key` (bare) from player `from` with `epoch`: a later epoch, or the same from a lower id, is
    // the authority from now on; the authority's own pose refreshes it; the rest is ignored (counted).
    void heard(uint64_t key,uint64_t from,uint8_t epoch,uint64_t now);
    // This game's turn: claim the member when its Sam is the one the member engages (or the authority went silent and
    // this game is the nearest other live one, or a lab pin names it). place: the member's authoritative place
    // (nullopt: not known); sams: every live player's porter, this game's own included.
    Why decide(uint64_t key,const std::optional<Vec3>& place,const std::vector<Sam>& sams,uint64_t self,uint64_t now);
    // A lab hand-over: the member's authority is `player` (0: back to the nearest Sam). Run it in every game.
    void pin(uint64_t key,uint64_t player);
    const Entry* find(uint64_t key) const {auto it=t_.find(key);return it==t_.end()?nullptr:&it->second;}
    uint64_t of(uint64_t key) const {auto e=find(key);return e?e->player:0;}
    bool mine(uint64_t key,uint64_t self) const {auto e=find(key);return e&&e->player==self;}
    void keep(const std::set<uint64_t>& keys);   // forget the members not listed
    void forget(){t_.clear();}
    const std::map<uint64_t,Entry>& entries() const {return t_;}
    size_t ignored=0;   // poses from a game that is not the authority and has no later claim
private:
    void claim(Entry&,uint64_t self,uint64_t now);
    std::map<uint64_t,Entry> t_;
};
// A puppet's next place: toward the authority's place at most PuppetMps (smooth steps, not jumps), put there at once
// beyond PuppetSnapM, left alone within PuppetDeadM. yaw: the walk's direction (the previous one when it barely moves).
constexpr double PuppetMps=12,PuppetSnapM=40,PuppetDeadM=0.3;
constexpr uint64_t PuppetEveryMs=50;
struct Step {bool move=false,snapped=false;Vec3 to{};double yaw=0;};
Step puppetStep(const Vec3& here,const Vec3& goal,uint64_t dtMs,double yaw);
// Lab: `authority [tag K] STAMP` prints each member's authority; `authority give tag K [member M] PLAYER|me|auto STAMP`
// pins it (auto: unpinned).
struct Ask {bool give=false;std::optional<uint32_t> tag;std::optional<unsigned> member;bool me=false;uint64_t player=0;};
std::optional<Ask> parse(const std::string&,const std::string& stamp);
}
