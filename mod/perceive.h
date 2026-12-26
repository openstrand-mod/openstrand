#pragma once
// Enemies that perceive every Sam: the rules (docs/reference/features/enemies.md "Enemies that perceive every Sam",
// research/enemy-perceive.md). Stage 1 of the Stranded Together extraction item D3: the stimulus and the target pick only.
//
// What main already does (authority.h, muleengage.h, worldmules.h): each camp or trap member is run by the game of the Sam
// it engages, and every other game shows an asleep copy. A member therefore only ever perceives its own game's porter; the
// bodies this game draws for the other players are invisible to its AI. What this adds, inside one game: the AI manager's
// visual list gets one stimulus per other player's drawn body (perceive_stim.h), so an awake MULE or soldier can notice
// that body, and a pick (Picker) chooses which of the players it sees a member attends to (the sensor result's first
// record, perceive_hook.h). Redirecting what the member then aims at, turns to and walks to (the game resolves the Sam's
// actor id to the local porter in those tasks) is stage 2 and is not here.
//
// Design for N players: a body is a record of its own (Tracker), the pick is among every player's body and this game's
// porter. Pure: no game, socket or clock (the caller passes ms).
#include "authority.h"
#include <array>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace mod::perceive {
using Vec3=std::array<double,3>;   // the game's axes: x, y flat, z up
// ---- Whose body gets a stimulus ----------------------------------------------------------------------------------
// A body gets a stimulus while a realized awake enemy is within RadiusM of it (kept to RadiusM+RadiusKeepM, so one standing
// on the edge does not flip), at most MaxStimuli at once (the game's pool is 512 nodes shared with every other stimulus).
constexpr double RadiusM=300,RadiusKeepM=40;
constexpr size_t MaxStimuli=8;
constexpr uint64_t PoseFreshMs=1000;     // a body whose newest pose is older is not perceived (a stale body stands where it was)
constexpr uint64_t SoftReleaseMs=2000;   // a soft reason (stale, far) must last this long before the stimulus is released
constexpr uint64_t RetryMs=5000;         // after a refused create
enum class Why : uint8_t {Ok,NotShown,NoBody,Down,Cutscene,SafeZone,Loading,NoSam,Stale,Far,Capped};
const char* name(Why);
bool hard(Why);   // released at once: the body is not there to see, or may not be seen (everything but Stale, Far, Capped, Ok)
// One other player as this game shows him. shown: his body is drawn (the crowd's visible: connected, fresh, not in a private
// room or cutscene, this game not gated); bodyLive: the game entity of the body exists and is not being removed; able: not
// down, caught or in a private room (authority::ableOfFlags, or what he says himself); cutscene: he or this game is in a
// cutscene or event; safeZone: he stands in a zone where enemies may not take him (a job's start or finish zone);
// poseAgeMs: his newest pose; enemyM: the distance to the nearest realized awake enemy (infinity: none).
// A job's `calm`: this game takes an alarm of the camps round its porter back (their phase, what their MULEs know), unless somebody who does not play
// such a job is near enough to be the one they are after. metres: how far each other player is from this porter.
struct Bystander {double metres=0;bool calm=false;};
constexpr double SettleM=150,BystanderM=250;
bool maySettle(const std::vector<Bystander>&);
struct Player {uint64_t id=0;bool shown=false,bodyLive=false,able=true,cutscene=false,safeZone=false;uint64_t poseAgeMs=0;
    double enemyM=std::numeric_limits<double>::infinity();};
// What holds for every body: this game is loading or in an event (loading), and this game's own Sam is awake with a visual
// stimulus resource that reads (samReady; the stimuli are made with his resource).
struct Gate {bool loading=false,samReady=true;};
Why eligible(const Player&,const Gate&,bool holding);
// One order to the stimulus driver. A hard release is done at once; a soft one only after the reason lasted SoftReleaseMs.
struct Order {enum Kind : uint8_t {Make,Release} kind=Make;uint64_t player=0;Why why=Why::Ok;};
class Tracker {
public:
    // One tick: the orders. A body not in `players` is released (NotShown). Make orders are the nearest enemies first, at most
    // MaxStimuli held in all; a refused create (failed) waits RetryMs.
    std::vector<Order> tick(uint64_t now,const Gate&,const std::vector<Player>& players);
    void failed(uint64_t player,uint64_t now);   // a make order the driver refused
    void forget();                               // everything released by other means (a world change)
    bool holds(uint64_t player) const {auto it=t_.find(player);return it!=t_.end()&&it->second.held;}
    size_t held() const;
    uint64_t made=0,released=0,refused=0;
private:
    struct Rec {bool held=false;uint64_t softSince=0,retryAt=0;};
    std::map<uint64_t,Rec> t_;
};
// ---- The stimulus's motion -----------------------------------------------------------------------------------------
// The velocity written into a stimulus: the finite difference of the body's place, zero after a jump of more than JumpM
// (a teleport or a world change: the place restarts) or a gap of more than a second, at most SpeedMaxMps long.
constexpr double JumpM=2,SpeedMaxMps=12;
struct Motion {bool have=false;Vec3 at{};uint64_t ms=0;};
std::array<float,4> velocity(Motion&,const Vec3& at,uint64_t now);   // x, y, z, 0 (the game's record is four floats)
// The stimulus's place: the body's place raised by the resource's HeightOffset, as the game places the local Sam's own
// (0x242f340). A height that is not a number or over HeightMaxM either way is not one: the body's place itself.
constexpr float HeightMaxM=5;
Vec3 stimulusPlace(const Vec3& body,float height);
// ---- The pick -----------------------------------------------------------------------------------------------------
// One player an enemy may attend to: this game's own Sam (self) or another player's body. seen: his stimulus is in the
// sensor's result this call; metres: the distance the sensor measured; threat: authority::Table::threatOf (points, 0 when
// the hit table is not wired in); hitAt: when he last hit this enemy (0: never). A candidate that is not able is never
// picked, and the caller leaves out the ones whose body is not shown (a body the authority's game does not show is not a
// candidate), is in a safe zone or a cutscene.
struct Cand {uint64_t player=0;bool seen=false,able=true,self=false;double metres=0,threat=0;uint64_t hitAt=0;};
enum class PickWhy : uint8_t {None,Only,Sticky,HitBy,Nearer,Default,Gone};
const char* name(PickWhy);
struct Choice {uint64_t player=0;PickWhy why=PickWhy::None;bool changed=false;};
constexpr uint64_t FreshMs=1500,HitRecentMs=3000,MinHoldMs=1000;   // seen this recently counts; a hit this recent counts; a hit moves the pick only after this long held
// score: authority's measure, lower is better. A hit-by or a threat of the other player counts like authority.h's: each
// point is worth ThreatM metres, at most ThreatCap points.
double score(const Cand&);
// Per enemy: sticky (the current one while he is seen), a hit by another player after the pick was held MinHoldMs moves it,
// another player moves it only when his score is better by authority::HysteresisM and the pick was held authority::MinKeepMs,
// a pick not seen for FreshMs is dropped (Gone) and the best candidate seen takes over (Only when alone, HitBy, Nearer,
// Default on an exact tie: this game's own Sam). No candidate seen and none hit: none (the game's own sensor order stands).
class Picker {
public:
    Choice pick(uint64_t enemy,const std::vector<Cand>&,uint64_t now);
    uint64_t current(uint64_t enemy) const {auto it=t_.find(enemy);return it==t_.end()?0:it->second.cur;}
    void forget(uint64_t enemy){t_.erase(enemy);}
    void clear(){t_.clear();}
    size_t size() const {return t_.size();}
    void prune(uint64_t now,uint64_t maxAgeMs);   // forget enemies not asked about for maxAgeMs
    uint64_t changes=0;
private:
    struct S {uint64_t cur=0,since=0,last=0;std::map<uint64_t,uint64_t> seen;};
    std::map<uint64_t,S> t_;
};
// ---- The sensor result's bucket --------------------------------------------------------------------------------------
// The game's notice for the player channel is made from the bucket's first record only (research/enemy-perception.md), so
// which player's record is first is which player the enemy notices. owners[i]: the player whose stimulus made record i (0: not
// a body's of ours: this game's porter, a vehicle). self: this game's player id; blocked: players that may not be perceived now
// (a stimulus not yet released); choice: the pick (0: none). Keep: leave the bucket as it is; Front: swap record `index` to the
// front; Clear: the bucket holds no record for this enemy this call (count 0).
struct Plan {enum Act : uint8_t {Keep,Front,Clear} act=Keep;size_t index=0;};
Plan planBucket(const std::vector<uint64_t>& owners,uint64_t self,uint64_t choice,const std::set<uint64_t>& blocked,bool choiceFresh);
}
