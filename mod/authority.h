#pragma once
#include <deque>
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
// default for a games=all walking kind; `sync=owner` keeps trapsteer.h's owner saying every member).
//
// A Sam is not only the nearest: a player expects the Sam that hit a member to be fought (threat: a decaying score per
// player, spread over every game as the hit is broadcast, the tables may disagree for a moment and still converge, as
// only the claimed epoch counts), a Sam that is down or in a cutscene cannot be fought (able), the members of one trap
// share out between the Sams near them (group, crowding), and a member just handed over is kept a little (MinKeepMs)
// so two Sams of equal distance do not pass it back and forth.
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
constexpr double WorldFirstM=120;  // a world MULE nobody holds is claimed by the nearest able Sam within this (settled before the Sams see it differ)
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
// Threat: each point is worth ThreatM metres of distance, at most ThreatCap points count, a score halves every
// ThreatHalfMs (computed from the timestamps, no per-tick state), a Sam with at least ThreatMin points is a candidate
// out to ThreatReachM, and a hit that makes another Sam the best takes the member after ThreatHoldMs, not HoldMs.
constexpr double ThreatM=10,ThreatCap=4,ThreatMin=0.25,ThreatReachM=150;
constexpr uint64_t ThreatHalfMs=6000,ThreatHoldMs=300;
// A member just handed over stays at least this long against a mere 'nearer' (not against threat, unable, stale, pin).
constexpr uint64_t MinKeepMs=2500;
// An attack begun ends in its game: the authority says a member attacks (the STEER pose's Attacking flag, held by the
// authority through the attack and its tail: enemyattack.h); a game that hears it takes the member neither for being nearer
// nor for a hit until the authority says otherwise or AttackHeardMs pass with no word (not against unable, stale, pin, first).
constexpr uint64_t AttackHeardMs=1000;
// Spread: each other member of the same group a Sam already holds counts SpreadM metres against it, at most SpreadCapM.
constexpr double SpreadM=3,SpreadCapM=9;
struct Sam {uint64_t player=0;Vec3 at{};bool able=true;};   // a live player's porter (this game's own included); able: can be fought (not down, dead, caught, in a cutscene or menu room)
// One member: its authority and epoch; heardAt: the authority's last pose (this game's own claim counts as heard);
// candidate: the Sam nearer by HysteresisM since candidateSince; pin: a lab hand-over (0: none); handovers: authority
// changes this game saw; claims: of those, its own; group: the member's trap (0: none, for the spread); changedAt: when
// this game last saw the authority change (0: never); threats: per player the score and when it was last raised.
struct Entry {uint64_t player=0,heardAt=0,candidate=0,candidateSince=0,pin=0;uint8_t epoch=0;uint32_t handovers=0,claims=0;
    uint64_t group=0,changedAt=0,prev=0,spawn=0,attackingAt=0;double reach=0;std::map<uint64_t,std::pair<double,uint64_t>> threats;};   // spawn: the trap spawn that tracked it (0: none, the world's)   // prev: the authority before this one (0: none): its last word on a member that fell as it changed hands still counts
// What a member's camp says about a hand-over by proximity (authority_camp.h gateFor; Stranded Together's camp-level rules, TrollTaylor, pinned commit
// 937adbe, native/mod/enemy_rules.hpp CampDecide). Table::decide takes one as an optional last argument; none: the member-level rules above.
//   at: the places of the camp's standing members: a Sam's distance is to the nearest of them (empty: the member's own place);
//   engageM, marginM, keepMs: replace EngageM, HysteresisM and MinKeepMs (the camp's spread scales the first two);
//   blockNearer: no hand-over because a Sam is merely nearer (the camp is alerted, held after its last change, flapping, its authority paused);
//   blockThreat: a hit does not hand it over either (only flapping sets it); holdStale: a silent authority is kept (its game is paused).
// A Sam that cannot be fought (unable), a pin and the first claim of an unheld member are never blocked.
struct CampGate {std::vector<std::array<double,3>> at;double engageM=EngageM,marginM=HysteresisM;uint64_t keepMs=MinKeepMs;
    bool blockNearer=false,blockThreat=false,holdStale=false;const char* why="";};
enum class Why : uint8_t {None,Nearer,Stale,Pinned,Threat,Unable,First};
const char* name(Why);
// A STEER pose claims or refreshes a member's authority only from a player this game knows (on its roster); a hand-over at any
// range is legitimate, so there is no distance rule. `roster`: the ids of the players this game shows or the relay lists near.
// self: this game's own id (its own echo is fine).
bool knownSource(uint64_t source,uint64_t self,const std::set<uint64_t>& roster);
class Table {
public:
    // A member this game knows: its first authority is the trap's owner (epoch 0; owner 0: nobody yet, the nearest able
    // Sam within EngageM claims it at once). group: the member's trap, for the spread. True when it is new.
    // reach: how near a Sam must be for the first claim of a member nobody holds (0: EngageM; the world's MULEs: WorldFirstM).
    // spawn: the registry group that made it (0: none). A trap started again makes the same keys: a member of another spawn
    // starts over (the trap's owner, epoch 0) instead of keeping the old spawn's authority, which one game may have forgotten.
    bool track(uint64_t key,uint64_t owner,uint64_t now,uint64_t group=0,double reach=0,uint64_t spawn=0);
    // `player` hit or attacked member `key` (points: about 1 a light hit, more for a heavy one). Every game records it
    // (it is broadcast); a game that missed it only decides a little later.
    void threat(uint64_t key,uint64_t player,double points,uint64_t now);
    // The score of `player` against `key` at `now` (halved every ThreatHalfMs).
    double threatOf(uint64_t key,uint64_t player,uint64_t now) const;
    // A pose of member `key` (bare) from player `from` with `epoch`: a later epoch, or the same from a lower id, is
    // the authority from now on; the authority's own pose refreshes it; the rest is ignored (counted). An authority silent for
    // StaleMs loses to any other player's claim, whatever its epoch (a game whose table forgot the member restarts low).
    // attacking: the pose's Attacking flag (the authority's word on it counts, Entry::attackingAt).
    void heard(uint64_t key,uint64_t from,uint8_t epoch,uint64_t now,bool attacking=false);
    // Whether the authority said the member attacks within AttackHeardMs.
    bool attacking(uint64_t key,uint64_t now) const {auto e=find(key);return e&&e->attackingAt&&now<e->attackingAt+AttackHeardMs;}
    // This game's turn: claim the member when its Sam is the one the member engages (or the authority went silent and
    // this game is the nearest other able live one, a lab pin names it, or nobody held it yet). place: the member's authoritative place
    // (nullopt: not known); sams: every live player's porter, this game's own included.
    // gate: the member's camp's say (CampGate), none for the member-level rules.
    Why decide(uint64_t key,const std::optional<Vec3>& place,const std::vector<Sam>& sams,uint64_t self,uint64_t now,const CampGate* gate=nullptr);
    // When any member of `group` (a trap's or a camp's, Entry::group; 0: none) last changed hands as this game saw it: 0 when none did.
    uint64_t lastChange(uint64_t group) const;
    // Whether `player` was the authority until less than `ms` ago (a member that fell there as it changed hands).
    bool justLeft(uint64_t key,uint64_t player,uint64_t now,uint64_t ms) const {auto e=find(key);
#ifndef MUTANT_AUTHORITY_LEFT_ANY
        return e&&player&&e->prev==player&&e->player!=player&&e->changedAt&&now<e->changedAt+ms;
#else
        (void)now;(void)ms;return e&&player&&e->player!=player;
#endif
    }
    // A lab hand-over: the member's authority is `player` (0: back to the nearest Sam). Run it in every game.
    void pin(uint64_t key,uint64_t player);
    const Entry* find(uint64_t key) const {auto it=t_.find(key);return it==t_.end()?nullptr:&it->second;}
    uint64_t of(uint64_t key) const {auto e=find(key);return e?e->player:0;}
    bool mine(uint64_t key,uint64_t self) const {auto e=find(key);return e&&e->player==self;}
    // Forget the members not listed. Their last epoch is kept (at most RetiredMax members, the oldest dropped first) and a member
    // tracked again starts from it: a game that stopped following a gazer (its porter caught, out of reach) and claims it later
    // claims a later epoch than the one the others still hold, instead of epoch 1 that every other game refused (live 2026-12-06).
    void keep(const std::set<uint64_t>& keys);
    void forget(){t_.clear();}
    const std::map<uint64_t,Entry>& entries() const {return t_;}
    size_t ignored=0;   // poses from a game that is not the authority and has no later claim
private:
    void claim(Entry&,uint64_t self,uint64_t now);
    std::map<uint64_t,Entry> t_;
    std::map<uint64_t,uint8_t> retired_;std::deque<uint64_t> retiredOrder_;
public:
    static constexpr size_t RetiredMax=1024;
};
// A puppet's next place: toward the authority's place at most PuppetMps (smooth steps, not jumps), put there at once
// beyond PuppetSnapM, left alone within PuppetDeadM. yaw: the walk's direction (the previous one when it barely moves).
constexpr double PuppetMps=12,PuppetSnapM=40,PuppetDeadM=0.3,PuppetSlideM=15;
constexpr uint64_t PuppetEveryMs=50;
struct Step {bool move=false,snapped=false;Vec3 to{};double yaw=0;};
// seen: whether this game's porter could see either end (1), neither (0) or is unknown (-1: the old rule). A move of more than
// PuppetSlideM that is seen slides at PuppetMps (never put there); one that is not seen is put there at once.
Step puppetStep(const Vec3& here,const Vec3& goal,uint64_t dtMs,double yaw,int seen=-1);
// The porter's view for `seen`: the camera the HUD draws with (hudmarkers.h camera), its view direction the row of its
// rotation that points most nearly at the porter (within 45 degrees, as an aimed ping takes it); none when no row does,
// the rotation is not one or the porter is not within 50 m of the camera. A place is in view within ViewHalfDeg of that
// direction (wider than the game's field of view: the camera turns between two looks) or within ViewNearM of the camera.
constexpr double ViewHalfDeg=70,ViewNearM=3;
struct View { Vec3 at{},forward{}; };
std::optional<View> view(const Vec3& camera,const std::array<float,9>& rows,const Vec3& porter);
bool seen(const View&,const Vec3& place);
// Whether a player's presence flags (core.h Flag: Down, Caught, PrivateRoom, which a game or cutscene also sets) leave him a Sam
// that can be fought.
bool ableOfFlags(uint16_t flags);
// Lab: `authority [tag K] STAMP` prints each member's authority; `authority give tag K [member M] PLAYER|me|auto STAMP`
// pins it (auto: unpinned). `authority able yes|no|auto STAMP` overrides whether this game's own Sam can be fought (auto:
// from what the game knows), for tests; other games hear it too. `authority mute SECONDS STAMP` (0..MuteMaxS): this game sends nothing to the
// relay for that long, as a dropped link would, so the others find its members' authority silent (StaleMs); 0 ends it.
constexpr unsigned MuteMaxS=600;
struct Ask {bool able=false;int ableSet=-1;int muteS=-1;   // able: the verb; ableSet: 1 yes, 0 no, -1 auto; muteS: the mute's seconds, -1 not a mute
    bool give=false;std::optional<uint32_t> tag;std::optional<unsigned> member;bool me=false;uint64_t player=0;};
std::optional<Ask> parse(const std::string&,const std::string& stamp);
}
