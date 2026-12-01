#pragma once
// Machine-readable state of the spawn registry's groups for a live test matrix (lab only): one line per group and per
// member in a fixed `key=value` format a script parses, instead of a person reading the registry's prose lines. Pure:
// mod.cpp (mstate_glue.inc) reads the game and fills the rows; the format, the selection of groups, the timings and
// the reset's bookkeeping are here and tested without a game (mstate_test.cpp).
//
// Lab (puppet.cargo, stamped):
//   mstate [all|KEY] STAMP    one `MSTATE row=world ...` line, then per group `MSTATE row=group ...` followed by one
//                             `MSTATE row=member ...` per member, then `MSTATE row=end groups=N members=M`. `all` (the
//                             default): every group placed since the last `mreset` (gone and refused ones included);
//                             KEY: that group.
//   mreset [SECONDS] STAMP    every registry group released (as `despawn all`) and the cleared spheres at their points
//                             taken out; `MRESET row=asked ...`, then once the world stayed clean for StableMs
//                             `MRESET row=done state=clean ms=N ...`, or after SECONDS (ResetMs) `MRESET row=done
//                             state=timeout ms=N` with what is left. The groups placed from then on are the next row's.
//   spawnmembers [all|KEY|tag K] STAMP  the same members as one `SPAWNMEMBERS {json}` line (below).
//   porterstate STAMP         the porter as one `PORTER {json}` line (below).
//
// The format: words separated by one space; each word `key=value`; a value never holds a space or '=' (clean below);
// a value that was not read is `-`, never 0. Keys always come in the order of the row's table below, every key on every
// line of that row (so a missing key is a format error, not an unread value). Positions are the game's axes (x, y on the
// ground, z up, metres, one decimal); distances are on the ground plane (x, y).
//
//   row=world   porter_x porter_y porter_z spawnmode kinds loaded preload_ms first_key reset groups_live godmode mercy
//               patrol_paths mod_paths paths_made paths_torn paths_delta paths_borrowed
//   row=group   group kind owner state count alive coming members x y z behaviour spread move target aware opts
//               ready_ms despawn_ms present beaten expired why
//   row=member  group member kind state alive x y z dist home_dist porter_dist life life_full life_pct hp_pct aware
//               ai_alert ai_wanted ai_target move held steer patrol path node visited speed_pct weather_off encounter dive fly
//               ready_ms despawn_ms walks forced puts auth auth_epoch auth_mine puppet puppet_steps cond
//   row=end     groups members
//
// Meanings: dist the member's distance from its group's asked point; home_dist from its own point on the group's ring
// (spawnreg::points); life / life_full the game's life and full life; life_pct the life option read back (its full life
// against the kind's own, 100 when not changed); hp_pct life of life_full; aware calm (put to sleep by the mod and not
// woken), alert (alerted by the mod), normal, woken; ai_* the game's AI read back (alert level, wanted level, target:
// porter, none, other); held 1 when the mod holds it at its point; steer the forced-destination waypoint index;
// path the member's native DSPatrolPath owner (ours, game, none, or - when unread); node its current patrol path node
// index (- when unset/unread); visited distinct patrol nodes reached; patrol_paths total DSPatrolPath objects registered
// in the world registry; mod_paths mod-owned DSPatrolPath objects currently registered; paths_made, paths_torn the
// mod-owned paths registered and torn down since the last mreset; paths_delta patrol_paths less the count read just
// before the first of them was made (0 again once all are torn down, while the porter's streamed area stays);
// paths_borrowed soldier placements since the last mreset that borrowed a loaded world path (registration refused);
// patrol the mod's plan for a walking member: ours (left to the game's patrol on its group's own path), stalled (that
// patrol reached no node in time: forced destination), leashed (a held member past move.radius + patrolpath::LeashMarginM
// from its hold point, steered back by the forced destination until within move.radius), engaged (move.engage and the
// porter inside it: its own AI), refused (registration refused: forced destination), or -; steer is set exactly while
// the forced destination drives the member (stalled, leashed, refused), visited counts nodes reached either way;
// walks, forced, puts (a walking member the mod steers): walks started for it while it stood (switched onto its group's
// path, spawnreg::unstick), forced destinations written, times put there (teleported); - when the mod does not steer it;
// speed_pct its move speed read
// back; weather_off, encounter, dive, fly the boss's private parameter and whale flags read back. opts the group's trap
// options `name:value,...`. ready_ms from the registry's first step that saw the group to its first member in the world
// (the registry's own "ready in N ms"); despawn_ms from its release to none of it left in the world.
#include "spawnreg.h"
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
namespace mod::mstate {
using spawnreg::Vec3;
constexpr const char* Unread="-";
constexpr uint64_t ResetMs=60000,StableMs=500,ResetMaxMs=600000;
// A value fit for one word: spaces and '=' become '_', other control characters dropped; "" becomes "-".
std::string clean(const std::string&);
std::string fixed(double v,int decimals=1);
using Value=std::optional<std::string>;
Value num(std::optional<double>,int decimals=1);
Value whole(std::optional<int64_t>);
struct Words {
    std::vector<std::pair<std::string,std::string>> kv;
    Words& put(const std::string& key,const Value&);   // nullopt: unread ("-")
    std::string line(const char* prefix="MSTATE")const;
};
// A line's words back (the kit's parser does the same): nullopt when it is not a `PREFIX key=value ...` line.
std::optional<std::vector<std::pair<std::string,std::string>>> parseLine(const std::string&,const char* prefix="MSTATE");
// The keys of each row, in order.
const std::vector<std::string>& keys(const std::string& row);
// 100 * num / den: nullopt unless both are finite and den > 0 (a life option read back: the full life now against the
// kind's own; a titan: its damage scale before against now).
std::optional<double> ratioPct(std::optional<double> num,std::optional<double> den);
// Distance on the ground plane.
double flat(const Vec3& a,const Vec3& b);

// ---- Timings: what the registry says once in its log, kept per group for the reads ----
class Timings {
public:
    // After every registry step. present: members of a released group still in the world (a boss's fight still ending).
    void observe(const std::map<uint32_t,spawnreg::Group>&,uint64_t now,const std::function<uint32_t(const spawnreg::Group&)>& present);
    std::optional<uint64_t> readyMs(uint32_t key)const;
    std::optional<uint64_t> despawnMs(uint32_t key)const;
    // The spawn mode: on since `since`, `loaded` of `kinds` in. preloadMs: from since to every kind in (this mode's).
    void mode(bool on,uint64_t since,size_t loaded,size_t kinds,uint64_t now);
    std::optional<uint64_t> preloadMs()const{return preload_;}
private:
    struct T {std::optional<uint64_t> ready,despawn;};
    std::map<uint32_t,T> t_;uint64_t modeSince_=0;std::optional<uint64_t> preload_;
};

// ---- The rows ----
struct World {
    std::optional<Vec3> porter;bool spawnMode=false;size_t kinds=0,loaded=0;uint32_t firstKey=1;std::string reset="-";
    size_t groupsLive=0;std::optional<bool> godmode,mercy;
    std::optional<int64_t> patrolPaths;size_t modPaths=0;
    size_t pathsMade=0,pathsTorn=0,pathsBorrowed=0;std::optional<int64_t> pathsBase;   // pathsBase: see paths_delta
};
// paths_delta: patrol_paths less the base, unread when either is.
std::optional<int64_t> pathsDelta(const World&);
// A walking member's `patrol` word: ours, stalled, refused or "-".
std::string patrolOf(bool ownsPath,bool stalled,bool refused,bool leashed=false,bool engaged=false);
std::string worldLine(const World&,const Timings&);
// present: members still in the world (Timings::observe's); its why cleaned.
std::string groupLine(const spawnreg::Group&,const Timings&,uint32_t present);
struct Member {
    uint32_t group=0;size_t index=0;std::string kind,state="-";bool alive=false;
    std::optional<Vec3> at,porter;Vec3 point{},home{};
    std::optional<double> life,lifeFull,lifePct;
    std::string aware="-";std::optional<int64_t> aiAlert,aiWanted;std::string aiTarget="-";
    std::string move="-";std::optional<int64_t> held,steer;
    std::string patrol="-",path="-";std::optional<int64_t> node;
    std::optional<double> speedPct,weatherOff,encounter,dive,fly;
    // spawnmembers and mstate member: the member's id, its unit's MuleType (MULE-class), the patrol nodes it reached;
    // yaw and weapon are not read yet (null).
    std::optional<int64_t> id,muleType,visited,weapon;std::optional<double> yaw;
    std::optional<int64_t> walks,forced,puts;   // the mod's walker counters (see walks, forced, puts above)
    // sync=authority (authority.h): the member's authority (a player id), its epoch, whether it is this game's (1/0),
    // whether its copy here is a puppet (AI asleep, placed where the authority says: 1/0) and the puppet's steps.
    std::optional<int64_t> auth,authEpoch,authMine,puppet,puppetSteps;
    // The member's condition as its actor reads (enemies::condition): up, knocked, fainted, asleep, dead; gone when removed.
    std::string cond="-";
    // The member's mind (muleengage.h; sync=authority): engaged calm|suspicious|fighting, whether it has noticed this game's Sam
    // (yes|no) and how far its suspicion has risen (0..1).
    std::string engaged="-",noticed="-";std::optional<double> suspicion;
};
std::string memberLine(const Member&,const Timings&);
std::string endLine(size_t groups,size_t members);
// The group's members' own points (the ring spawnreg::points places them on); member i of n.
Vec3 homeOf(const spawnreg::Placement&,size_t index);
// What the trap options asked of a member, as its row's words: move (hold, route, follow, roam, toward), target, aware.
std::string moveOf(const spawnreg::Placement&);

// ---- spawnmembers: the same members as one JSON object (docs/design/strandbox-dream.json's read) ----
//   spawnmembers [all|KEY|tag K] STAMP  ->  `SPAWNMEMBERS {"ask":..,"groups":[keys],"members":[{...}]}`
// Each member: id, group, member, kind, state, alive, position [x,y,z], dist_m, home_m, porter_m, yaw, life {current,
// full}, life_pct, hp_pct, ai (asleep, alert, awake), aware, ai_alert, ai_wanted, ai_target, move, held, steer, visited,
// speed (the move speed multiplier), speed_pct, weapon, mule_type, weather_off, encounter, dive, fly, ready_ms,
// despawn_ms, walks, forced, puts; a value not read is null.
std::string json(const std::string&);   // a JSON string
std::string memberJson(const Member&,const Timings&);
std::string membersLine(const std::string& ask,const std::vector<uint32_t>& groups,const std::vector<Member>&,const Timings&);
struct MembersAsk {enum By:uint8_t {All,Key,Tag} by=All;uint32_t n=0;};
std::optional<MembersAsk> parseMembers(const std::string&,const std::string& stamp);
// The groups it shows: all: as mstate all; a key: that one; a tag: every group of that job trap (owner "tag:K").
std::vector<uint32_t> selected(const std::map<uint32_t,spawnreg::Group>&,const MembersAsk&,uint32_t firstKey);
// Whether a member of a group in this state (all but gone and refused) is looked up among the spawners' owned actors. A gone (or refused)
// group's members read the group's state and nothing else: an id the game hands out again names another group's
// actor (live mx4: after `despawn all` a gone Higgs group's member read the next group's Higgs, alive).
bool readsActor(spawnreg::State);

// ---- porterstate: the porter as one JSON object ----
//   porterstate STAMP  ->  `PORTER {"position":[x,y,z],"blood":{"current","full"},"alive","down","caught","caught_seen",
//   "annihilations","since_ms"}`. caught_seen: caught at any tick since the last porterstate (or since the watch began);
//   annihilations: Game Overs seen since the watch began (the first lab read of the registry). Unread values null.
class PorterWatch {
public:
    // Each tick: whether the porter is caught now and whether a Game Over shows (nullopt: unread this tick).
    void observe(std::optional<bool> caught,std::optional<bool> gameOver,uint64_t now);
    bool caughtSeen()const{return caught_;}
    uint32_t annihilations()const{return over_;}
    uint64_t since()const{return since_;}
    void read(){caught_=false;}   // porterstate took caught_seen
private:
    bool caught_=false,wasOver_=false;uint32_t over_=0;uint64_t since_=0;
};
struct Porter {std::optional<Vec3> at;std::optional<double> blood,bloodFull;std::optional<bool> dead,caught;};
std::string porterLine(const Porter&,const PorterWatch&,uint64_t now);
bool parsePorter(const std::string&,const std::string& stamp);

// ---- The lab lines ----
struct Ask {bool all=true;uint32_t key=0;};
std::optional<Ask> parseState(const std::string&,const std::string& stamp);
std::optional<uint64_t> parseReset(const std::string&,const std::string& stamp);   // the timeout (ms)
// The groups an ask prints, by key: all: those from firstKey on; a key: that one when it exists.
std::vector<uint32_t> selected(const std::map<uint32_t,spawnreg::Group>&,const Ask&,uint32_t firstKey);
// The key the next row's groups start from: one past every key the registry holds.
uint32_t nextKey(const std::map<uint32_t,spawnreg::Group>&);

// ---- mreset ----
// What still stands between the world and the next row: the registry's live groups, the boss fights its groups made
// that are not gone, MULE and BT groups whose spawners still hold something, human actors of its groups still owned,
// boss territories not given back yet, cleared spheres at its points; world: the porter in a loaded world.
struct Census {size_t groups=0,bosses=0,mules=0,bts=0,humans=0,drops=0,spheres=0;bool world=true;size_t paths=0;
    bool clean()const;std::string words()const;};
class Reset {
public:
    void ask(uint64_t now,uint32_t firstKey,uint64_t timeoutMs=ResetMs);
    bool active()const{return active_;}
    // The line once the reset ends (clean for StableMs, or its timeout); nullopt while it runs or when none was asked.
    std::optional<std::string> step(const Census&,uint64_t now);
    uint32_t firstKey()const{return first_;}
    const std::string& state()const{return state_;}   // "-", "pending", "clean", "timeout"
private:
    bool active_=false;uint64_t asked_=0,timeout_=ResetMs,cleanSince_=0;uint32_t first_=1;std::string state_="-";
};
}
