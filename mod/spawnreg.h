#pragma once
// The spawn registry: one front door to place every boss and enemy the mod can make, at will, for Strandbox, the jobs
// and the lab (docs/reference/features/spawn-registry.md). Its kinds are spawnkinds.h; each family's spawner is a
// Backend the caller provides (mod.cpp: bossapi.h, humanload.h, muleat.h, btareas.h through their own checks; the
// tests and the fake world: fakes). Pure: no game, no clock.
//
// A placement (kind, point, count, spread, behaviour, yaw, owner) is one group under one key. The registry:
//   - refuses at once a kind that is refused in this build (its reason), a behaviour the kind does not take, a count
//     outside 1..CountMax or above the kind's ceiling with what is alive and queued, a point or spread out of range;
//   - streams the kind's unit on demand for pooled families (Backend::pooled): load(kind, pool N) with N = every one of
//     the kind alive or queued, loaded() until it is in, and a pool too small raised by giving the load back and
//     loading again once none of the kind is alive (a unit's pool is read once when it is made); resident kinds and the
//     boss family (bossapi's Director loads its arenas itself) skip that;
//   - places one group per tick (place() may answer Waiting: asked again until PlaceMs), then watches it: a group whose
//     members are all gone (beaten, its fight over) is Gone;
//   - release(key) / releaseOwner(owner) (a job's traps at its end) / releaseAll(): the backend's release, tried again
//     every RetryMs until it is done, at most ReleaseMs (then gone, with why); once nothing of a pooled kind is wanted,
//     its load is given back;
//   - a Game Over or a load (Look::gameOver, Look::loading) forgets every group at once, as another world does below;
//   - another world (a load, a Game Over: another porter entity or actor manager) forgets every group without a call
//     (their handles name other actors there) and gives the loads back once the world settled (SettleMs). A job's groups
//     (owner "tag:K") not beaten yet are queued again for that world; the lab's and the editor's are gone. A titan's
//     fight in a Game Over is ended before the load by the lab titans' watch (bosstrap.h GameOverWatch: bossapi's fights
//     are spawner lines' keyed fights).
//
// Lab (puppet.cargo, stamped): `spawn KIND N X Y Z [hold|roam|toward] [spread M] [yaw DEG] [tag K] [force] [NAME=VALUE...] STAMP`
// (NAME=VALUE: the trap options of trapopts.h, as a job's spawn posts them),
// `spawned STAMP`, `despawn KEY|all STAMP`, `despawn tag K STAMP` (a job trap's groups: jobaction.h).
#include "spawnkinds.h"
#include "trapopts.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::spawnreg {
using Vec3=std::array<double,3>;   // the game's axes: x, y on the ground, z up (metres)
using spawnkinds::Behaviour;using spawnkinds::Family;
constexpr uint64_t PlaceMs=60000,LoadMs=90000,RetryMs=1000,SettleMs=5000,ReleaseMs=60000;
// Speed: a load is polled every PollMs; a kind's load is kept LingerMs after its last group went (the next group of the
// kind is placed at once); `spawnpreload` keeps a kind's load wanted for PreloadMs.
constexpr uint64_t PollMs=250,LingerMs=120000,PreloadMs=600000;
// Members' life (Backend::standing) is read every LifeEveryMs; a group beaten by life keeps its bodies BodyMs before the
// spawner gives them back (mod.cpp: dead or knocked-out members do not vanish the moment the last one falls).
constexpr uint64_t LifeEveryMs=250,BodyMs=20000;
constexpr uint32_t TagMax=0xffffff;
// Soon: waiting for something a few frames finish (a stream of the mod's own, a body the game gives back): asked again
// on the next step without taking that step's turn, so the group is in the world the frame it can be (live mx1: MULE
// groups waited a whole RetryMs, ready in 1057 ms; their stream finishes in a few frames).
enum class Result:uint8_t {Ok,Waiting,Refused,Soon};
enum class State:uint8_t {Queued,Placing,Alive,Releasing,Gone,Refused};
const char* name(State);
// kind: the asset (assets.h): a boss or enemy kind today; a structure or prop family later gets its own Backend.
struct Placement {std::string kind;Vec3 at{};uint32_t count=1;double spread=-1;Behaviour behaviour=Behaviour::Roam;float yaw=0;
    std::string owner="lab";   // spread < 0: the kind's default; owner: "lab", "tag:K" (a job trap), "editor"
    bool force=false;          // lab only (`spawn ... force`, owner "lab"): a kind refused in this build is placed anyway, for probes
    bool zGiven=true;          // false: `spawn KIND N X Y` without Z (the caller snaps the point to the ground under it; at[2] 0 until then)
    trapopts::Options options;     // the trap's options (`name=value` words); place() refuses one not built (trapopts::unbuilt)
    // move.route's points (the job's drawn path, posted with the spawn as `route.points=X,Y,Z/X,Y,Z...` in the game's
    // axes, `route.mode=loop|pingpong|once`): the walking kinds' patrol.
    std::vector<Vec3> route;std::string routeMode="loop";};
// Lifetime, respawn and waves (trapopts.h until.*, respawn.*, wave.*): born, the first tick a member was in the world;
// notBefore, a wave's or a respawn's time (offset: a wave's delay from the first tick that saw it); beaten, all its
// members gone by themselves (not released, not expired); expired, given back by its lifetime; despawned, given back by
// a release asked of the registry (release, releaseOwner, releaseAll: a despawn) while it was queued, placing or alive
// (never by its lifetime, a load or a Game Over); respawns, still to come.
struct Group {uint32_t key=0;Placement p;State state=State::Queued;std::string why;std::vector<uint64_t> members;uint32_t alive=0,coming=0;uint64_t since=0,retry=0,releasing=0;
    uint64_t born=0,notBefore=0,offset=0;uint32_t respawns=0;bool beaten=false,expired=false,despawned=false;uint32_t fallen=0;   // fallen: the most of its members seen beaten so far
    
    uint64_t asked=0;bool told=false;     // asked: the first step that saw it (its 'ready in N ms'), told: said
    // byLife: beaten by its members' own life (every one dead or down in a fight, read by Backend::standing) while the
    // spawner still held them; false with beaten: its members left the world (`killgroup`, or the game took them).
    // fellAt: when (not on the wire: after a reload its bodies are given back at once).
    bool byLife=false;uint64_t fellAt=0;};
// One family's spawner, as the caller provides it.
struct Backend {
    bool pooled=false;   // the registry streams the kind with a pool (load / loaded / unload); false: it is resident or the spawner loads itself
    std::function<Result(const std::string& kind,uint32_t pool,std::string& why)> load;   // asked (Ok) or refused
    std::function<Result(const std::string& kind,std::string& why)> loaded;               // Ok once in; Waiting
    std::function<Result(const std::string& kind,std::string& why)> unload;               // given back (Ok), or why it waits
    std::function<Result(const Group&,std::vector<uint64_t>& members,std::string& why)> place;   // Ok with the members made
    std::function<uint32_t(const Group&)> alive;                                           // members in the world now (live sc3: never one still queued)
    std::function<uint32_t(const Group&)> coming;                                          // members not in the world yet but still coming (optional)
    std::function<Result(const Group&,std::string& why)> release;                          // every member of the group back
    std::function<std::string(const Group&)> refused;                                      // why every member was refused after its place (optional; "" none)
    // Members in the world still standing by their own life (life:: below; optional): nullopt when the group's kind has
    // no life read (then only alive counts). A group with members in the world, none coming and none standing is beaten
    // by life, though the spawner still holds them (live 2026-11-27: MULEs and gazers killed in a fight stay owned).
    std::function<std::optional<uint32_t>(const Group&)> standing;
};
// loaded: no load, no Game Over, the porter in the world (a cutscene only waits). gameOver: a Game Over or an
// Annihilation shows (the world may still stand); loading: a load runs. Either forgets every group at once (their
// handles are the dying world's) and the loads are given back once the next world settled; groups placed meanwhile
// wait for it.
// porterKnown/porterAt: this game's porter (until.far: a group is given back once he is farther than R from its point).
struct Look {bool loaded=false;uint64_t porter=0,manager=0;bool gameOver=false,loading=false;bool porterKnown=false;Vec3 porterAt{};};
// The points of a group: the point itself for one, else a ring of `spread` metres around it (bossapi.h points).
std::vector<Vec3> points(const Vec3& at,uint32_t count,double spread);
std::vector<Vec3> points(const Placement&);   // as its `formation` and facing say (formation.h)
// "" when the kind exists and runs in this build, else why not (unknown, or its refusal).
std::string status(const std::string& kind);
class Registry {
public:
    void backend(Family f,Backend b){backends_[size_t(f)]=std::move(b);}
    bool has(Family f)const{return backends_[size_t(f)].place!=nullptr;}
    const Backend& backendOf(Family f)const{return backends_[size_t(f)];}
    // The whole state in the wire form (spawnwire.h: groups, loads, preloads, the world last seen, the next key,
    // lingerMs, holdPool) and back. The backends, note and slots are not part of it. restore() changes nothing on false.
    std::string save()const;
    bool restore(const std::string&,std::string& why);
    // The new group's key; 0 with why when refused (nothing queued).
    uint32_t place(const Placement&,std::string& why);
    bool release(uint32_t key,std::string& why);
    size_t releaseOwner(const std::string& owner);
    size_t releaseAll();
    void step(const Look&,uint64_t now);
    const std::map<uint32_t,Group>& groups()const{return groups_;}
    std::vector<uint32_t> keysOf(const std::string& owner)const;
    // A trap's groups (one owner, "tag:K"): cleared once every group of it, its waves and respawns included, is gone by
    // being beaten (none released, expired, refused or still to come). The jobs' `cleared` trigger and `defeat`.
    // gone: given back by its lifetime here (trapsync TrapGone); despawned: none left and some given back by a despawn here
    // (trapsync TrapDespawned; the job's own cleanup releases a trap it no longer reads).
    // byLife: of the beaten, those beaten by their members' life (a fight) rather than gone from the world (killgroup).
    struct TrapState {uint32_t fallen=0;size_t groups=0,pending=0,beaten=0,other=0,expired=0,despawned=0,byLife=0;bool cleared()const{return groups&&!pending&&!other&&beaten==groups;}
        bool gone()const{return groups&&!pending&&expired;}
        bool despawnedAll()const{return groups&&!pending&&despawned;}};
    // fallen: its members beaten so far, over all of its groups (waves and respawns too).
    // The boss members of a trap in placement order (the groups by key, each group's members): trapsync's member index.
    std::vector<uint64_t> bossMembers(const std::string& owner)const;
    TrapState trapState(const std::string& owner)const;
    std::string census()const;   // one line per kind loaded and per group, then the weapon slots when `slots` is set
    // Free weapon slots of the game's 288 (muleat.h: every armed body takes some); -1 unreadable. Set by the caller.
    std::function<int64_t()> slots;
    std::function<std::string()> slotsText;   // the whole line instead (weaponslots.h text: the 288 and the overflow)
    bool busy()const;            // a group not gone or refused, or a load not given back (a lingering one is not busy)
    // Loads a pooled kind ahead of its groups (`spawnpreload`), kept for PreloadMs; false when the kind is not pooled here.
    bool preload(const std::string& kind,uint64_t now);
    uint64_t lingerMs=LingerMs;  // how long an idle load is kept (tests set 0)
    // A spawn mode (the Strandbox, a job): every pooled kind held loaded with a pool of holdPool (at most the kind's
    // limit) until releaseHolds, which also gives every idle load back at once (no linger).
    bool hold(const std::string& kind);
    void releaseHolds();
    uint32_t holdPool=0;
    std::function<void(const std::string&)> note;   // timing lines ("ready in N ms"), when set
    uint64_t lifeEveryMs=LifeEveryMs;               // how often Backend::standing is read (tests set 0)
    uint32_t wanted(const std::string& kind)const;   // alive or queued of the kind (members asked)
    uint32_t pool(const std::string& kind)const{auto it=loads_.find(kind);return it==loads_.end()?0:it->second.pool;}
    bool loaded(const std::string& kind)const{auto it=loads_.find(kind);return it!=loads_.end()&&it->second.state==Load::Ready;}
    bool hasLoad(const std::string& kind)const{return loads_.count(kind)!=0;}   // a load of the kind not given back yet
private:
    struct Load {enum S:uint8_t {None,Loading,Ready} state=None;uint32_t pool=0;uint64_t since=0,retry=0,idle=0;bool stale=false;};
    std::map<std::string,uint64_t> preloads_;   // kind -> until (UINT64_MAX: held by a spawn mode)
    bool dropIdle_=false;
    std::array<Backend,4> backends_;std::map<uint32_t,Group> groups_;std::map<std::string,Load> loads_;uint32_t next_=1;
    uint64_t porter_=0,manager_=0,settled_=0,lifeAt_=0;bool seen_=false,between_=false;
    void forget(const std::string& why);
    bool stepKind(const std::string& kind,const Backend&,uint64_t now);   // true when it made a call
};
// ---- A member's life: beaten in a fight, read from the game (Backend::standing; `lifestate` shows the reads) ----
// MULE-class actors (MULE, Demens, MULE friendly; the soldiers, which are MULE-class actors too: unverified)
// (game_offsets.md "Enemies: the game actor manager", MULEs live 2026-11-12): life state +0xea0 (1 and 2 standing, 4 down
// and present, 3 dead body, 5 removed), flags +0xea4 (when down: bit 19 knocked, 20 fainted, 21 asleep); the game's
// defeat 0x2aa8000 (kind 0 knocked, 1 fainted, 2 asleep, 3 dead) sets them. Tied up: no field known (unknown whether a
// restrained member reads 4). Gazers (game_offsets.md "BTs: what destroys a gazer", live 2026-11-12): life float +0x180,
// flags +0x1b4 bit 3 dead; every kill is life 0. Other bodies (jellyfish): only whether the actor is still live.
// An actor no longer live (its live byte +0x20, its id at +8: the registry's guard against a freed or reused actor) has
// left the world: Removed. A read that fails is Unknown, which never counts as fallen.
namespace life {
enum class Life:uint8_t {Standing,Down,Dead,Removed,Unknown};
const char* name(Life);
enum class Body:uint8_t {MuleClass,Gazer,Other};
constexpr uint64_t MuleState=0xea0,MuleFlags=0xea4,GazerFlags=0x1b4;
constexpr uint32_t Knocked=1u<<19,Fainted=1u<<20,Asleep=1u<<21,GazerDead=1u<<3;
struct Read {bool live=false,read=false;uint32_t state=0,flags=0;float life=0;};   // read: the state/flags (gazer: life/flags) read
Life classify(Body,const Read&);
// downCounts: a member down (knocked out, fainted, asleep) counts as beaten (trap option `beaten=down`, the default);
// false (`beaten=dead`): only dead or removed members do.
bool fallen(Life,bool downCounts);
bool downCounts(const trapopts::Options&);
// A member never seen in the world (live, a state read, not removed) that reads removed or not live is not there yet
// (a stream still finishing, an actor not made live): Unknown until seen once. `seen` is the caller's, per member.
Life seenFirst(Life,bool& seen);
// Members standing of `lives` (not fallen).
uint32_t standing(const std::vector<Life>& lives,bool downCounts);
}
// ---- One group's actors among a spawner's owned list (soldiers, Higgs, guns, launchers, planes) ----
// The spawners' release lines release every actor their owned list names; a group is released alone by narrowing the
// list to the group's ids for the call and putting back the others (and what the call left) after it. Owned: any
// struct with an `id`. True when none of the group's ids stayed.
template<class Owned,class Call> bool releaseOnly(std::vector<Owned>& owned,const std::vector<uint64_t>& ids,Call call){
    std::vector<Owned> mine,rest;
    for(auto& o:owned){
#ifndef MUTANT_SPAWNREG_RELEASE_ALL
        const bool ours=std::find(ids.begin(),ids.end(),uint64_t(o.id))!=ids.end();
#else
        const bool ours=true;   // the mutant: every owned actor goes with the group
#endif
        (ours?mine:rest).push_back(o);}
    if(mine.empty())return true;
    owned=mine;call();auto left=owned;owned=rest;owned.insert(owned.end(),left.begin(),left.end());
    return left.empty();}
template<class Owned> uint32_t stillOwned(const std::vector<Owned>& owned,const std::vector<uint64_t>& ids){
    uint32_t n=0;for(auto& o:owned)if(std::find(ids.begin(),ids.end(),uint64_t(o.id))!=ids.end())++n;return n;}
// The same, counting only those whose actor is live in the world now (live: its actor and id; live sc3: a count of what
// was made is not what the world holds).
template<class Owned,class Live> uint32_t stillOwned(const std::vector<Owned>& owned,const std::vector<uint64_t>& ids,Live live){
    uint32_t n=0;
    for(auto& o:owned)if(std::find(ids.begin(),ids.end(),uint64_t(o.id))!=ids.end()){
#ifndef MUTANT_SPAWNREG_ALIVE_UNCHECKED
        if(!live(o.actor,o.id))continue;
#endif
        ++n;}
    return n;}
template<class Owned> std::vector<uint32_t> idsOf(const std::vector<Owned>& owned){std::vector<uint32_t> v;for(auto& o:owned)v.push_back(o.id);return v;}
template<class Owned> std::vector<uint64_t> newIds(const std::vector<Owned>& owned,const std::vector<uint32_t>& before){
    std::vector<uint64_t> m;for(auto& o:owned)if(std::find(before.begin(),before.end(),o.id)==before.end())m.push_back(o.id);return m;}
// The pool a streamed kind is loaded with for `wanted` of it: room for more groups beside the first (a unit reads its
// pool once, when it is made, so a pool raised later means giving the load back once none of the kind is alive):
// twice what is wanted, at least PoolMin, never above the kind's ceiling, never below what is wanted.
constexpr uint32_t PoolMin=8;
uint32_t poolFor(uint32_t wanted,uint32_t limit);
// ---- A watch on bytes of the game's (the ghost's fight record, the hands' crowd): what changed since the last read ----
// The first read gives every non-zero word; later reads give each 4-byte word that changed, "+OFF old->new", at most
// `most` of them, then "(N more)". "" when nothing changed. For the lab's evidence: live hg6/hg7 ended a ghost's fight
// and left a hunter crowd unshown without saying why.
class ByteWatch {
public:
    std::string step(const std::vector<uint8_t>& now,size_t most=24);
    void reset(){last_.clear();seen_=false;}
private:
    std::vector<uint8_t> last_;bool seen_=false;
};
// ---- The lab lines ----
// `handswatch on|off STAMP`: the hunter manager and the gazer manager logged while on (mod.cpp), whatever spawned.
std::optional<bool> parseHandsWatch(const std::string&,const std::string& stamp);
// `huntnear STAMP` (lab): the nearest gazer already hunting brought 2 m from the porter (btareas.h huntNear).
bool parseHuntNear(const std::string&,const std::string& stamp);
// ---- Hold for walking kinds (soldiers of every era, MULEs, Demens) ----
// warriorat hands soldiers the nearest loaded patrol path (live sc4: its first node 1276,110, far from the point) and
// MULEs keep their own AI: they walk off and onto the porter. A group placed with `hold` keeps each member near its home:
// member i of n on a ring of LeashRingM around the group's point (the point for one); a member farther than LeashM from
// its home (on the ground plane) is moved back with the MULE actor's own teleport (it puts the place on the navigation
// mesh). Members whose place is unknown are left alone. The moves, in order.
constexpr double LeashM=6,LeashRingM=3;constexpr uint64_t LeashEveryMs=500;
// ---- Patrols for walking kinds (soldiers, MULEs, Demens): the game's own forced destination (mule_goal.h) ----
// A member walks its patrol: the next node is its forced destination, taken by its walk as the game's
// `!ds_force_destination` (live 2026-11-15: a walking MULE took one within a tick); once within ArriveM the node after
// it (loop: back to the first; pingpong: back along; once: it stays at the last). hold R: a loop of HoldNodes nodes on a
// ring of R (LeashRingM by default) around the member's home; route: the drawn route, each member a little apart
// (RouteGapM along its first leg's normal); follow: the porter's place, each member on a ring of FollowRingM around
// him. A member farther than FarM from its target and not walking (a wait step takes no destination) is teleported
// there (the old leash, kept only for that).
constexpr size_t MaxRoutePoints=512;
constexpr double ArriveM=2.0,RouteGapM=2.0,FollowRingM=4.0,FarM=25.0;constexpr size_t HoldNodes=4;constexpr uint64_t SteerEveryMs=250;
enum class RouteMode:uint8_t {Loop,PingPong,Once};
// A member the forced destination cannot take is put at its target: at once when farther than FarM, or when farther
// than StuckM after StuckMs of refusals on end (refusedSince: the first of them, 0 none). The forced destination only
// redirects a walk (mule_goal.h "not walking"), so a member standing still nearer than FarM stood for good (live
// convoy trap: a follow MULE 14.5 m from its ring place stood 40 s; the lab's follow row passed only because its
// MULEs were made beyond FarM and put there). The caller leaves the near-porter refusal and Pending out of the clock
// (a follower beside the porter is where it should be; a pending destination is being taken).
constexpr double StuckM=6.0;constexpr uint64_t StuckMs=3000;
bool putThere(double offM,uint64_t refusedSince,uint64_t nowMs);
// Walk first. putThere is the rule only where the member cannot be given a walk (canNudge false: no patrol path API
// outside the lab, or registration refused). Otherwise a member refusing the forced destination (not Pending, not
// beside the porter) and over StuckM from its target is started on a walk: Nudge (the caller switches it onto its
// group's own DSPatrolPath, patrolpath.h, made on the first need for a follow group; live 2026-11-26 SB-PATH-017: MULEs
// switched onto a mod-owned path walk its nodes), once it has refused for NudgeAfterMs and again every NudgeEveryMs
// while it still refuses; the next steering tick's forced destination then redirects that walk to the target. Put
// there only beyond LostM (at once) or after GiveUpMs of refusals on end beyond StuckM. Release: a member that holds
// the path only to start a walk (nudged; a follow group: not its patrol) is detached from it once within ArriveM of its
// target or beside the porter (nearPorter: the forced destination's MinPorterM refusal), so the patrol does not walk
// it off again; it stands there until it refuses again. Unknown live: whether the walk a switch starts takes the
// forced destination (the record has only walks of the game's own plan taking it).
// A walk begins about 5 s after the switch (live wu1): nudged again every 3 s, as it was until 2026-12-24, nobody ever set off, and every follower
// was put there after 15 s (live co1). walkOnly: one who comes for the porter is never put beside him, however far he is.
constexpr double LostM=60.0;constexpr uint64_t NudgeAfterMs=1000,NudgeEveryMs=12000,GiveUpMs=40000;
constexpr double LegM=60.0,LegOffM=15.0;   // the way laid for a follower: at most this long towards the porter, and laid anew when it ends so far from him
constexpr double StoodM=3.0,AsideM=14.0;constexpr uint64_t StoodMs=8000;
// The way for one who stands somewhere on it: not the straight one again but round, `aside` metres to its left (below 0: right).
std::vector<Vec3> wayRound(const Vec3& from,const Vec3& to,double aside);
enum class Unstick:uint8_t {None,Nudge,PutThere,Release};
struct UnstickIn {
    double offM=0;              // from its target, on the ground plane
    bool refused=false;         // the forced destination refused this tick (Pending is not a refusal)
    bool nearPorter=false;      // refused because it is beside the porter (mulegoal::NearPorter)
    bool canNudge=false;        // a walk can be started (the group's path exists or can be made, the API is there)
    bool nudged=false;          // it holds the group's path only because a nudge gave it (follow groups)
    bool homeLoop=false;        // a follower whose group still has the loop round its place (soldiers get one as they are made): it walks, and is pulled
                                // back to it for ever (live co3: 53 m from the porter); it is given a way to him at once
    bool walkOnly=false;        // never put there (move.mode=follow with move.engage: Comes for you)
    uint64_t stoodMs=0;         // walkOnly: how long he has not got StoodM further. The game can take every forced destination and he still stands
                                // (live co4: a Demens at 37 m for over a minute, not one refusal): judged by his feet, not by the answers
    bool ownPatrol=false;       // its group walks a patrol path of its own (route, hold): never nudged nor released,
                                // the putThere rule alone (live: route MULEs nudged lost their route visits)
    uint64_t refusedSince=0,lastNudgeMs=0,nowMs=0;   // refusedSince: as putThere (0 none); lastNudgeMs 0: never
};
Unstick unstick(const UnstickIn&);
// `walkstart on|off STAMP` (lab): the walk first rule on (the default) or off (off: putThere alone, the rule before it).
std::optional<bool> parseWalkStart(const std::string&,const std::string& stamp);
const char* unstickName(Unstick);
// ---- life (%) (research/enemy-options-research.md 3a, checked in ds.exe) ----
// A MULE-class actor (MULE, Demens, soldier) takes its life and stamina from its unit config (DSMuleUnitConfig, 0x68
// bytes) at actor+0xc0 (MaxLife +0x20 -> actor+0x330, MaxStamina +0x24 -> +0x334 at 0x2aae50c..0x2aae51f) and clamps them
// to it every update (0x2aa13ce..0x2aa13f2): a group's members get a copy of their config with MaxLife, MaxStamina and
// MaxSleepiness (+0x28) scaled, and their life and stamina set to the new maxima. A gazer's main life is actor+0x180
// and its nine part lives follow (+0x184..+0x1a4; 0x299e875..0x299e956): all ten scaled.
constexpr size_t UnitConfigSize=0x68;constexpr uint64_t ActorUnitConfig=0xc0,ActorLife=0x330,ActorStamina=0x334,
    ConfigMaxLife=0x20,ConfigMaxStamina=0x24,ConfigMaxSleepiness=0x28,GazerLife=0x180;constexpr size_t GazerLives=10;
std::array<uint8_t,UnitConfigSize> scaledUnitConfig(const std::array<uint8_t,UnitConfigSize>& original,float factor);
std::array<float,GazerLives> scaledGazerLives(const std::array<float,GazerLives>& lives,float factor);
// speed (%): DSGroundMovementComponent (vtable 0x3defee8) on the member's entity: its velocity multiplier +0x28c (1.0 at
// its init 0x2da02bb, read into the move at 0x2da5158; nothing else in the movement code writes it).
constexpr uint64_t GroundMovementVtable=0x3defee8,MoveScale=0x28c;
std::optional<RouteMode> routeModeNamed(const std::string&);
struct Patrol {
    std::vector<Vec3> nodes;RouteMode mode=RouteMode::Loop;size_t next=0;int dir=1;
    // The node to walk to from `at` (advances past the ones reached); nullopt with no nodes.
    std::optional<Vec3> target(const Vec3& at);
};
Patrol holdLoop(const Vec3& home,double radius);
Patrol routePatrol(const std::vector<Vec3>& route,RouteMode,size_t member,size_t count);
Vec3 followTarget(const Vec3& porter,size_t member,size_t count);
struct LeashMove {size_t index=0;Vec3 to{};};
Vec3 leashHome(const Vec3& point,size_t index,size_t count);
// Each point on the ground under it (groundz.h; the hint: its own height); a point with no hit keeps its height.
using GroundFn=std::function<std::optional<double>(double x,double y,double hint)>;
std::vector<Vec3> onGround(std::vector<Vec3> points,const GroundFn&);
// radius: how far a member may walk from its home before it is moved back (a trap's move.radius); 0: LeashM.
std::vector<LeashMove> leash(const Vec3& point,const std::vector<std::optional<Vec3>>& at,double radius=0);
// `scenefog off|on STAMP`: true for off (the placed fights' own weather kept off), false for on; nullopt: not this line.
std::optional<bool> parseSceneFog(const std::string&,const std::string& stamp);
// `spawnmode on|off STAMP`: the spawn mode held on (true) or let go (false) by the lab, as the Strandbox opening does.
std::optional<bool> parseSpawnMode(const std::string&,const std::string& stamp);
// `spawnpreload KIND[,KIND...] STAMP`: the kinds whose files are loaded ahead of their groups (unknown names kept: the caller says why).
std::optional<std::vector<std::string>> parsePreload(const std::string&,const std::string& stamp);
enum class Verb:uint8_t {Spawn,Census,Despawn};
struct Command {Verb verb=Verb::Census;Placement placement;std::optional<uint32_t> key,tag;bool all=false;};
std::optional<Command> parse(const std::string&,const std::string& stamp);
std::string ownerOfTag(uint32_t tag);   // "tag:K"
// `traplife K MEMBER PERCENT STAMP` (a job's convoy trap, trapsync): boss member MEMBER of trap K lowered to PERCENT.
struct TrapLife {uint32_t tag=0;unsigned member=0,percent=100;};
std::optional<TrapLife> parseTrapLife(const std::string&,const std::string& stamp);
}
