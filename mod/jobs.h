#pragma once
// Jobs (docs/reference/features/jobs.md): one piece of play anyone can start, as one JSON document; its parser, canonical form and
// rules digest; the paste string; a route challenge (DSR1) wrapped as a job; one runner's state machine (Runner); the
// merged state of a convoy (Team); the track a result carries and the server's replay of it (verify).
// Pure: no game, no files, no clock. The mod, the server (world/) and the launcher use the same code, as route.h.
//
// Axes: the presence axes of route.h (x and z on the ground, y up, metres). Areas, checkpoints, zones: on the ground
// (a polygon's height band is the only height test).
#include "route.h"
#include "spawnkinds.h"
#include "trapopts.h"
#include "buildkinds.h"
#include "chase.h"
#include "../common/factions.h"
#include "forcekinds.h"
#include "gate.h"
#include "scenerykinds.h"
#include "shotkinds.h"
#include "signkinds.h"
#include "walkkinds.h"
#include "returns.h"
#include "movekinds.h"
#include "personkinds.h"
#include "raid.h"
#include "picks.h"
#include "cargokinds.h"
#include "vehiclekinds.h"
#include "skykinds.h"
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::jobs {
// The one format jobs are kept in. Its `objects` are what the job places (a group of a spawn registry kind each: kind,
// count, place, behaviour, spread, options, and the player's name and group for it); a trigger's `place` action names
// them. A document of formats 1 to 3 is read once more: a `spawn` action becomes an object with a `place` (objects
// "o1", "o2", ... in the order met), and it is written as format 4 from then on.
constexpr unsigned Format=8,FormatFirst=1,FormatPlain=4,FormatWild=5,FormatStory=6,FormatParty=7;   // 5 only for a job with forces, machines, powers, arms or gear, 6 for one with bases or players who shoot each other, light, people, cameras, signs, what moves or is picked up,
                                                       // 7 for one with portals, strands or shoving, 8 for one where everybody begins with a load or brings their own, or that the world leaves alone: without them it is written as 4, so its rules keep their digest
constexpr size_t BytesMax=65536;                       // a document, UTF-8
constexpr size_t CheckpointsMax=200,AreasMax=64,StagesMax=32,ObjectivesMax=8,RestrictionsMax=16,TriggersMax=500,ActionsMax=8;
constexpr size_t ObjectsMax=1000,PathsMax=16,GiveMax=4,GiveEach=20,CornersMin=3,CornersMax=32,NameMax=48,TextMax=280,MessageMax=120,IdMax=16,AuthorKeyMax=128;
constexpr unsigned VersionMax=1000000,TeamMax=32,ZoneMin=2,ZoneMax=50,CircleMax=500,CasesMax=40;
constexpr unsigned SecondsMax=43200,PenaltyMax=3600,EveryMin=10,RainMin=10,RainMax=600,MarkerMin=5,MarkerMax=600,MulesEastMax=50;
constexpr unsigned ReplayFirst=287,ReplayLast=298;     // the Boss Battle replays started live (debugmenu.cpp: menu code + 256)
constexpr double Quantum=0.25;                         // positions are stored in quarter metres
constexpr double WorldMax=200000;                      // metres from the origin on any axis
constexpr uint64_t TriggerEveryMs=100;                 // triggers are evaluated at 10 Hz
constexpr double GridMetres=64;                        // the trigger grid's cell
constexpr uint64_t CasesGraceMs=5000;                  // min_cases: fewer cases this long is a breach
constexpr uint64_t ArenaRoomMs=30000;                  // arena: the private room must be up this soon after the ask
// arena: the trip ends this soon after the trap fired, and the porter is back in the world this near (on the ground) to
// where it fired, or the run fails; the server's replay holds a track's suspended points to the same bounds.
constexpr uint64_t ArenaMaxMs=1800000;
constexpr double ArenaBackMetres=250;
constexpr uint64_t ChaseToldMs=10000;                  // whoever joins a match in which they catch each other waits so long to hear who does (chase.h)
constexpr uint64_t JoinEveryMs=2000,JoinFreshMs=5000;  // a convoy's members at the start: JobJoin every 2 s, counted for 5 s
constexpr uint64_t ClaimSlackMs=3000;                  // verify: the claimed time against the replay's
// verify: a track's places are quantised (half metres on the ground), so a point the game saw just inside a zone may lie
// up to 0.36 m outside it in the track (live i8jb: End reached 9.9 m from its centre, 10.03 m in the track, the replay
// never finished and the run was refused). The replay's zones and corridor are this much wider; the game's are exact.
constexpr double ReplaySlackMetres=0.5,GateSlackMetres=1.5,PickSlackMetres=1.5;   // the second: a gate is also gone through upwards, and a height in a track is a whole metre

using Point=route::Point;

// ---- The document -------------------------------------------------------------------------------------------------
enum class Mode : uint8_t { Coop=1, Race=2, Hostile=3 };   // "coop" (a convoy in the UI), "race", "hostile" (hostile mode: a race
                                                         // with contact between its runners, hostile.h; never a default)
inline bool racing(Mode m){return m==Mode::Race||m==Mode::Hostile;}   // independent progress: a race or a hostile race
const char* modeName(Mode);                            // "coop", "race", "hostile"
enum class Who : uint8_t { First, Each, All, Team };
enum class On : uint8_t { Warn, Fail, Penalty };
enum class Tier : uint8_t { Message=0, Weather=1, Enemies=2, Boss=3 };
const char* tierName(Tier);
std::optional<Tier> tierOf(const std::string&);
struct Author { std::string key,name; };
struct Fork { std::string id;unsigned version=0;Author author; };
struct Give { std::string item;unsigned count=1; };   // so many crates of a kind (cargokinds.h, none of its arms and gear) everybody begins with: each game makes its own, on his back as far as they fit, the rest beside him
// anywhere: a story job's start ("start": null): no place, started by the countdown wherever the porter is.
struct Start { Point at;unsigned region=0,radius=10,cases=0;std::vector<Give> give;bool countdown=true,anywhere=false; };
struct Line { std::string points;std::vector<Point> decoded;unsigned width=10;bool mustFollow=true;unsigned grace=5; };   // "route"
// gate: it stands in the air and is gone through (gate.h, format 5); `at` stays the place on the ground under it.
struct Checkpoint { std::string id;Point at;unsigned radius=10;std::string name;gate::Gate gate; };
inline Point middle(const Checkpoint& c){return gate::middle(c.at,c.gate);}   // where it is shown and gone to
// A patrol route drawn in Strandbox (format 3): a spawn's `move.route` names it.
enum class PathMode : uint8_t { Loop, Pingpong, Once };
const char* pathModeName(PathMode);
struct Path { std::string id,points;std::vector<Point> decoded;PathMode mode=PathMode::Loop; };
struct Area { std::string id;bool circle=true;Point at;unsigned radius=10;std::vector<std::array<double,2>> corners;   // corners: x, z
              bool band=false;double low=0,high=0;
              bool capture=false;      // a capture zone: whoever holds it alone scores (ObjectiveKind::Points)
              unsigned side=0; };      // a base (docs/design/shootout.md): that side begins here and comes back here, and nobody is hurt in it. 0: none
inline Point middle(const Area& a){if(a.circle)return a.at;Point c{0,a.band?a.low:a.at.y,0};for(auto& k:a.corners){c.x+=k[0]/double(a.corners.size());c.z+=k[1]/double(a.corners.size());}return c;}
// Outlast: the last one who is still in it (where the stage has a Survive: whoever is when that is over). Alone it has no end.
// Story: the story entry's own end (a story job only, in its first stage): an order completed, a replay's boss beaten.
enum class ObjectiveKind : uint8_t { Reach, Follow, Deliver, Defeat, Survive, Hold, Story, Points, Outlast, Talk, Collect, Bring, Escort };   // Escort: a piece of scenery (`to`) that only goes on while somebody is with it is at the end of its route. Bring: a person of the job who walks (`to`) comes to `area`, "finish" or a checkpoint. Talk: hear a person of the job out (`to`: who). Collect: `cases` crystals (0 all of them) of the colour `to` ("any")
// Points: the first to `cases` points, or the most when `seconds` are over (0: no end). A capture zone held alone gives a point a
// second, a checkpoint 10 once, a trap beaten 25, a boss 100. In a convoy the points are everybody's together.
constexpr unsigned PointsMin=10,PointsLimit=10000,PointsCheckpoint=10,PointsTrap=25,PointsBoss=100,PointsKnock=20,SidesMax=4,BackDefault=8,BackMax=60;
inline constexpr const char* SideNames[]={"Blue","Orange","Green","Purple"};   // the sides of a team match (Objective::sides: 0 everyone for himself, 2..4)
inline constexpr uint32_t SideColors[]={0xffffb85a,0xff439fff,0xff8dd35f,0xffff8cb4};   // 0xAABBGGRR: a side on the scoreboard, on its base and in the world
struct Objective {
    ObjectiveKind kind=ObjectiveKind::Reach;
    std::vector<std::string> checkpoints;bool order=true,all=false;   // reach; all: "by": "all"
    unsigned cases=0;std::string to;                                  // deliver: "finish" or a checkpoint id; all: every one of them brings so many of his own (what he began with, where the job gives something)
    std::string trigger;                                              // defeat: the trigger whose boss trap or arena it is
    unsigned seconds=0;std::string area;unsigned players=1;           // survive (area optional), hold
    unsigned sides=0,back=BackDefault;   // Points; back: seconds until who is knocked out plays on (comeback.h), 0: the game's own way back
    unsigned care=0;                     // deliver: a crate counts only with at least so many percent of what is in it unharmed; 0: in any condition
    bool factions=false;                 // Points with three sides: they are the sides of the server (../common/factions.h), and everybody plays for the one they are on
    unsigned crate=0;                    // Points, with sides: what a crate stolen from another side is worth once it is home (raid.h); 0: there are none
    std::string chase;bool hide=false;unsigned lead=0;   // Points without sides: they catch each other (chase.h: "tag", "spread", "" not), and a second in which one is free is a point. hide: nobody sees where the others are; lead: seconds before whoever catches may go
};
constexpr uint64_t CareMs=10000;   // too few crates left that could count, for this long: the run is over
struct Stage { std::string id;bool any=false;std::vector<Objective> objectives; };
struct Zone { Point at;unsigned radius=10; };
enum class Rule : uint8_t { Corridor, NoVehicles, TimeLimit, MinCases, NoDeath, NoDown, NoCaught, NoFastTravel };
const char* ruleName(Rule);
struct Restriction { Rule rule=Rule::NoVehicles;On on=On::Fail;bool team=false;unsigned seconds=0,cases=0,penalty=0; };
// Cleared (format 3): every group of a trigger's spawn traps beaten (its waves and respawns too; spawnreg TrapState).
enum class WhenKind : uint8_t { Enter, Leave, Checkpoint, StageStart, StageEnd, After, Down, Caught, CasesBelow, Cleared, Near, Talk, Picked, Crystals, Arrived };
// Near: a runner is within `metres` (on the ground) of something this trigger places. What stands far away comes only when
// someone does: its ground is loaded then, and it is not fighting the wildlife for an hour before.
// Cleared: every group of that trigger beaten, or `beaten` of its members when that is not 0.
// Talk: somebody has heard a person of the job (Object::person) out and, when `answer` is not 0, given that answer.
// Picked: somebody took this thing (Object::pick). Crystals: `cases` crystals of the colour `ref` ("any") are collected, 0 all of them.
struct When { WhenKind kind=WhenKind::Enter;std::string ref;unsigned seconds=0;bool sinceStage=false;unsigned cases=0,metres=0,beaten=0,answer=0; };
constexpr unsigned NearMin=20,NearMax=400,NearDefault=200;   // the ground is loaded for about 600 m around a runner
// Action kinds (named, never command lines). BossTrap is the design's boss trap at a place, by the open-world spawner:
// a catcher ("catcher" any kind, "octopus", "quad") runs (spawners.h catcherat, inside a loaded BT area); a titan or a
// whale runs through the arena load (bosstrap.h: the boss's arena objects streamed where the porter is, then catcherfar
// at the place); Higgs and Cliff are accepted in a document and refused when they would run. MuleTrap: N MULEs moved to a place
// (mulereinforce). Arena is the TEMPORARY fallback (a Boss Battle replay in the private room, off unless the config
// allows it).
// Spawn (format 2): `count` of a spawn registry kind (spawnkinds.h: every boss and enemy, refused ones accepted in a
// document and refused when they would run, with their reason) at a place, with a behaviour (hold, roam, toward: what the
// kind takes) and a spread (the group's ring radius; a BT area's radius), through the registry (`spawn ... tag K`).
enum class ActionKind : uint8_t { Message, Marker, Rain, BossTrap, Arena, Catcher, Alarm, MulesTo, Succeed, Fail, Stage, MuleTrap, Spawn, Song, Light, Move, Show, Back };
constexpr unsigned SongMax=999;   // Song: one of the game's own (music.h), 0 none any more
// Light: the world in another light (worldlight.h), by name, over so many seconds; "own": the game's own again. A name this version does not know is the game's own light.
constexpr unsigned LightOver=4,LightOverMax=120;inline constexpr const char* LightOwn="own";struct LightNow { std::string to;unsigned seconds=LightOver; };
const char* actionName(ActionKind);
enum class Where : uint8_t { Self, Team, One };
struct Action { ActionKind kind=ActionKind::Message;Where where=Where::Self;std::string text,boss,stage,light;Point at;unsigned seconds=0,replay=0,east=0,count=0,song=0;
                std::string spawn;spawnkinds::Behaviour behaviour=spawnkinds::Behaviour::Roam;unsigned spread=0;   // spawn: the kind
                trapopts::Options options;     // a spawn's options: only those not at their default
                std::string object; };         // a spawn: the object it places (Job::objects), "" one not listed yet (adopt). Move: the piece of scenery it tells to move, in everyone's game. Show: the camera whose picture is shown. Back: whoever set it off stands at his last checkpoint again
// A spawn action's kind is a boss (the boss tier; a convoy member's copy is never made: the fight is the member's own).
inline bool spawnBoss(const Action& a){const auto* k=spawnkinds::find(a.spawn);return k&&k->boss;}
// A boss trap's catcher type for the spawner (0 octopus, 1 quad, 8 any); nullopt: no open-world spawner for that boss.
std::optional<unsigned> catcherType(const std::string& boss);
// A boss trap through the arena load (bosstrap.h): the catcher type of a titan (3) or a whale (2); nullopt otherwise.
std::optional<unsigned> arenaType(const std::string& boss);
inline bool trapRuns(const std::string& boss){return catcherType(boss)||arenaType(boss);}   // a boss trap this build can run
constexpr unsigned MuleTrapMax=8;constexpr uint64_t TrapFightMs=30000;   // a trap's catcher must be fighting this soon
// An arena trap's boss must be fighting this soon after the trap fired (the arena may still be streaming when it fires),
// and is beaten when its life reads at most ArenaBeatenPercent (bossstate.h, the trap's own actor) while it fights or as
// its fight ends: a titan or whale whose fight ends with more life left it, and is not beaten.
constexpr uint64_t ArenaTrapFightMs=120000;constexpr float ArenaBeatenPercent=0.5f;
// Several titan and whale traps may run at once (research/multiple-bosses.md: the job default is two fights), each
// watched and beaten by its own fight (Sample::arenas, by the trap's trigger); a catcher trap is watched alone.
constexpr size_t MaxArenaTraps=2;
// An arena trap's key in Sample::arenas: its trigger and boss (one trigger may name a titan and a whale).
inline unsigned arenaKey(unsigned trigger,const std::string& boss){return trigger*2+(boss=="whale"?1u:0u);}
// also: more conditions; it fires once each of them, and `when`, has come true at some time in the run (once only). In a convoy
// what any member did counts for all.
struct Trigger { std::string id;When when;Who who=Who::First;bool once=true;unsigned every=0;std::vector<Action> actions;std::vector<When> also={};bool pick=false; };   // pick: of what it places only one comes, another each time
constexpr size_t AlsoMax=7;
// How it comes for so many players (option `crowd`): a group with more in it, a boss with more life; the option itself is used up.
Action crowded(const Action&,unsigned players);
// A boss that says nothing about whose it is (the option games) is everybody's in a convoy: made in each game near, with one life. In one game only, whoever's it is would take it along when he dies, and nobody could finish.
Action everyones(Action,Mode);
inline bool grows(const Trigger& t){for(auto& a:t.actions)if(a.kind==ActionKind::Spawn&&a.options.has("crowd"))return true;return false;}
inline bool canWait(WhenKind k){return k==WhenKind::Enter||k==WhenKind::Checkpoint||k==WhenKind::StageStart||k==WhenKind::StageEnd||k==WhenKind::After||k==WhenKind::Cleared||k==WhenKind::Talk||k==WhenKind::Picked||k==WhenKind::Crystals||k==WhenKind::Arrived;}   // a condition of `also`, or beside it
// Something the job places: `spawn` holds what (kind, count, place, behaviour, spread, options; its `where` and `object`
// are not used). name and group are the player's own and not part of the rules.
// A structure (buildkinds.h) has only its kind (`structure`), its place and its facing: it stands while the job is loaded and no trigger names it.
// So does a piece of the game's own scenery (scenerykinds.h, `structure` "scenery:PIECE"), which can also be raised (lift, decimetres) and tilted (degrees, its front up).
// Cargo (cargokinds.h, `cargo`) likewise: it lies at its place once the run is under way, and only it counts for a delivery. Arms and gear are cargo too, but
// each player's own: `spawn.count` pieces of it, there again `back` seconds after somebody took one (0: once), and never for a delivery.
// A vehicle (vehiclekinds.h, `vehicle`) stands there from then on too, facing `yaw`.
// Weather (skykinds.h, `weather`) hangs over its place from then on, `spawn.spread` metres around.
// A force (forcekinds.h, `force`): a place that pulls, `spawn.spread` metres around, as strong as `strength` says; a wind and a pad point along `yaw`, a pad up by `tilt`.
// A portal is one too (portals.h): a ring that faces `yaw` and looks up by `tilt`, its lower edge `lift` decimetres over its place, and it leads to the portal `leads` ("" nowhere).
struct Machine { unsigned jets=0,wheels=forcekinds::WheelsOwn;bool wings=false,hover=false,changes=false;unsigned train=0;bool plain() const {return !jets&&!wings&&!hover&&!train&&wheels==forcekinds::WheelsOwn;} };   // what a vehicle has besides its engine; changes: one of it at a time, a press goes on to the next (changer.h)
// A person (personkinds.h, `person` "person:FRAGILE") stands there from when the job is loaded, facing `yaw`, in a `pose` ("" standing), `lift` over the ground; `looks`: turns to whoever comes near. `talk`: what they say. `walks`: they do not stay there (walkkinds.h).
// Something to pick up (pickkinds.h, `pick` "pick:crystal") floats `lift` decimetres over its place once the run is under way, and is there again `back` seconds after it was taken (0: never). A crystal has a colour (`tint`)
// and is worth so many points in a match (`worth`). In a race everyone has his own, but of what is only for whoever is `first`.
// A sign (signkinds.h, `sign` with something written on it) is words that stand in the world, `lift` decimetres over its place. By itself it turns to whoever reads it; one that does not stands by `yaw`, and an arrow points there.
// A piece of scenery may shine (lampkinds.h): `shine` is a colour by name, "off", or "" for what it does by itself. And it may move (movekinds.h).
struct Object { std::string id,name,group;Action spawn;std::string structure,cargo,vehicle,weather,force,leads,shine;unsigned yaw=0,strength=0,back=0;int lift=0,tilt=0;unsigned size=100;Machine machine;movekinds::Moves moves;std::string person,pose;bool camera=false;shotkinds::Shot shot;bool looks=true;personkinds::Talk talk;walkkinds::Walks walks;std::string pick,tint;unsigned worth=0;bool first=false;signkinds::Sign sign;
    bool fixed() const {return !structure.empty()||!cargo.empty()||!vehicle.empty()||!weather.empty()||!force.empty()||!person.empty()||camera||!pick.empty()||!sign.text.empty();} };
// What stands by itself: a building or a piece of scenery this build knows, and about its size on the ground.
inline bool standing(const std::string& asset){return buildkinds::find(asset)||scenerykinds::find(asset);}
inline float standingRadius(const std::string& asset){if(const auto* b=buildkinds::find(asset))return b->radius;if(const auto* s=scenerykinds::find(asset))return s->radius();return 1;}
struct Content { std::string catalogue,entry; };   // a story job's entry in the story catalogue
// What everyone is and can do in this job: how far a whole leap goes (0 none), how many more in the air, gliding; how large they are, and whoever starts it (0: as the others), percent.
// strand: how far one reaches that pulls them to where they look, or that they swing on; shove: how far they throw whoever stands before them; tied: all on one rope, so far from one to the next (tether.h); metres, 0 none. pain: when one is hurt the others are, so many percent of it (pain.h).
struct Powers { unsigned leap=0,again=0;bool glide=false;unsigned size=100,giant=0,strand=0,shove=0,tied=0,pain=0;bool leaps() const {return leap||glide||strand;}bool sized() const {return size!=100||giant;}bool party() const {return strand||shove||tied||pain;}bool none() const {return !leaps()&&!sized()&&!shove&&!tied&&!pain;} };
// The tar of a job, which takes whoever it has for a moment. It comes `wait` seconds after the run began, in one of these ways:
//  it rises: a level over the whole job, `from` metres over the start (less than 0: under it), then `rise` metres a minute as far as `to`; it has who is
//    under it over his head;
//  ground: all bare ground is tar, however high it lies: it has who stands on it. It may rise as well;
//  spread: from the start over the land, so many metres a minute: it has who it caught up with.
struct Tar { bool on=false;int from=-3,to=500;unsigned rise=10,wait=20;bool ground=false;unsigned spread=0; };
constexpr int TarLow=-1000,TarHigh=3000;constexpr unsigned TarRiseMax=600,TarWaitMax=3600,TarSpreadMin=10,TarSpreadMax=6000;
constexpr double TarDeep=1.3,TarDrowned=4;constexpr uint64_t TarMs=1500;
struct HostileRules { bool shove=true,battery=false,shoot=false; };   // explicit pvp rules always keep friendly fire off
struct Job {
    unsigned format=FormatPlain;std::string id;unsigned version=1;std::optional<Author> author;std::optional<Fork> forkedFrom;
    std::string name,text;bool story=false;Content contentRef;   // story: "kind": "story" with "content"
    std::vector<Mode> modes{Mode::Coop,Mode::Race};
    std::optional<HostileRules> pvp;Powers powers;Tar tar;unsigned falls=0;   // whoever falls so many metres stands at his last checkpoint again (returns.h); 0: he does not
    std::string faction,after;                                           // whose work it is (../common/factions.h): only they are offered it; after: opens for whoever finished that job of the server
    bool calm=false;                                                     // the enemies who live in the world take no notice of whoever plays it; the job's own do
   
    unsigned teamMin=1,teamMax=8;Start start;std::optional<Line> line;std::vector<Path> paths;std::vector<Checkpoint> checkpoints;std::vector<Area> areas;
    std::vector<Stage> stages;std::optional<Zone> finish;std::vector<Restriction> restrictions;std::vector<Trigger> triggers;
    std::vector<Object> objects;   // what the job places; a `place` action is held as one Spawn action per object, with its id and a copy of it
    bool has(Mode m) const {for(auto x:modes)if(x==m)return true;return false;}
};
int workOf(const Job&);           // which side's own kind of work it is (../common/factions.h, by its number, or Shared)
inline bool grows(const Job& j){for(auto& t:j.triggers)if(grows(t))return true;return false;}   // the more play, the more there is to do
std::string eventMode(const Job&);   // fit for a world event: how it is played there (a convoy that grows with its players, or a race between the sides of the server that ends by the clock); empty: not fit
// The document's checks: nullopt with `why` (one sentence naming the field) for anything outside the format: unknown fields
// or kinds, wrong types, out of range, a reference to an id that does not exist, a rule or action this build cannot check
// or run ("not checkable in this build", "needs the open-world spawner"), over the limits. A missing `id` is the local one.
std::optional<Job> parse(const std::string& json,std::string* why=nullptr,bool draft=false);   // draft: still being built, so it may have no goal yet and name what is gone
// The canonical form: every field, keys in the documented order, no spaces; positions in quarter metres printed as the
// shortest decimal ("1520", "210.5", "-880.25"); the line's points re-encoded as a DSR1 string named "Job".
// parse(canonical(j)) gives j back and canonical is idempotent.
std::string canonical(const Job&);
// The objects and the spawn actions that place them say the same thing twice, so that a runner needs no lookup. After a
// change to the actions, adopt: each action's object takes what the action says (one not listed yet gets an object of its
// own), then expand. After a change to the objects, expand: each action takes what its object says.
unsigned ownCargo(const Job&);   // how many pieces of cargo the job brings
unsigned givenOf(const Job&);    // how many crates everybody begins with
bool eachBrings(const Job&);     // everybody has to bring their own
unsigned careOf(const Job&);     // what has to be delivered has to be this unharmed, in percent; 0: in any condition
unsigned vehiclesOf(const Job&);
unsigned weatherOf(const Job&);
unsigned forcesOf(const Job&);
std::vector<std::string> kindsOf(const Job&);   // whom it places, enemies and bosses: each kind once
bool wild(const Job&);           // it has forces, machines, powers, gates, rising tar or monsters that are led
unsigned gearOf(const Job&);     // its arms and gear, each player's own (cargokinds.h): how many things, not pieces
bool outlastOf(const Job&);
unsigned portalsOf(const Job&);  // how many portals stand in it
double wayBetween(const Job&,const Point& from,const Point& to);   // how far it is on the ground, by the shortest way its portals leave: what is a teleport to everybody else is none to whoever went through one
bool party(const Job&);
track::Track trackOf(const Path&,bool with);                     // a route as a piece of scenery goes along it; with: once to its end, a round one once round (escort.h)          // it has portals, strands or shoving (format 7)
bool swift(const Job&);          // it has something that makes people quicker than any vehicle of the game: leaps, jets, forces, long legs, monsters to ride. What speed says of cheating does not hold in it
bool shoots(const Job&);         // its players can shoot each other
bool endsUnseen(const Job&);                             // it can end by what a track does not show: somebody heard out, enemies beaten, cargo brought
bool lights(const Job&);                                 // somewhere in it the light changes, or a piece of scenery shines as the job says
bool moving(const Job&);          // a piece of its scenery moves
unsigned peopleOf(const Job&);    // how many people stand in it
unsigned picksOf(const Job&);     // how many things to pick up it has
unsigned signsOf(const Job&);     // how many signs stand in it
unsigned crystalsOf(const Job&,const std::string& tint=pickkinds::Any);   // how many of them are crystals, of one colour or of any
int pickIndex(const Job&,const std::string& id);   // which of its things to pick up, from 0; -1 none of them
std::vector<picks::Thing> thingsOf(const Job&,Mode);   // all of them, as whoever plays it like that finds them
bool sendsBack(const Job&);unsigned camerasOf(const Job&);std::vector<const Object*> opening(const Job&);   // its cameras; those that nothing shows: they are seen by whoever comes to the start
std::optional<Point> firstGoal(const Job&);                 // where whoever stands at its start has to go first; nullopt: nowhere in particular
std::optional<Point> looksTo(const Job&);                   // where he looks as it begins: there, else to the middle of what stands in it; nullopt: there is nothing
const Object* personOf(const Job&,const std::string& id);   // nullptr: nobody of that name
int personIndex(const Job&,const std::string& id);          // which of its people, from 0; -1 nobody
const Objective* bringOf(const Job&,const std::string& person);   // the objective that wants them somewhere; nullptr: none
bool placeOf(const Job&,const std::string& to,Point& at,unsigned& radius);   // of "finish" or a checkpoint
bool getsThere(const Job&,const Object& person,const std::string& to);   // whether their way ever comes to that place, or, "", to an end
bool characterKnown(const std::string& asset);              // somebody this build can show (common/characters.h)
std::string callName(const Object& person);                 // what players call them: their name in the job, else whose body it is
std::string callName(const Checkpoint&,size_t index);       // its name, else its number: "CP 3", which the building view writes for one nobody named, is no name
unsigned formatOf(const Job&);   // what it is written as
bool bossOf(const Job&);         // one of the players is its monster (option lead=boss), and the others have to beat it
double tarLevel(const Job&,uint64_t ms);   // how high the tar stands so long after the run began (y up)
double tarSpread(const Job&,uint64_t ms);  // how far from the start it has come
// The checkpoint whose middle this is (Runner::target and afterNext name places): two gates may stand over one spot.
const Checkpoint* checkpointAt(const Job&,const Point&);
const Objective* pointsOf(const Job&,unsigned stage=0);   // the stage's points objective, nullptr none
std::string sideName(const Job&,unsigned side,bool before=false);   // Blue, Orange..., or a side of the server; before: the short form that stands before another word ("MULE base")
// The most one player can have scored in it in so many ms, by the rules the runner gives them by: a server takes no result with more. Whatever new gives points
// belongs in here too, or the server turns the winner away.
uint64_t pointsMost(const Job&,uint64_t ms);
void adopt(Job&);
void expand(Job&);
// What the rules digest covers: canonical without name, text, author, forked_from and version.
std::string rulesText(const Job&);
std::array<uint8_t,16> digest(const Job&);             // SHA-512 of rulesText, its first 16 bytes
std::string digestHex(const Job&);                     // 32 lower-case hex digits
uint32_t digest32(const Job&);                         // the digest's first four bytes big-endian (never 0: 0 becomes 1)
uint32_t digest32(const std::string& hex);
std::string localId(const Job&);                       // "local-" and the CRC-32 of rulesText without the id, 8 hex digits
Tier tier(const Job&);                                 // the highest action tier the job uses
bool writesSave(const Job&);                           // an action that writes the save (catcher)
bool usesFallback(const Job&);                         // an arena action (the private-room fallback)
bool suspends(const Job&);                             // its run may be suspended (an arena, or a story boss replay)
// A route challenge as a job: one stage "follow the line", start and finish from its zones, its rules as restrictions
// (corridor, no_vehicles, time_limit, min_cases, no_fast_travel, all `fail`), modes race and coop.
std::optional<Job> importRoute(const std::string& dsr1,std::string* why=nullptr);
// The paste string: "DSJ1-" and base32 (route.h's alphabet) of [CRC-32 of the rest, 4 bytes LE][the canonical JSON
// compressed with an LZ77 of our own (compress below)]. decodePaste checks the CRC and parses.
std::string encodePaste(const Job&);
std::optional<Job> decodePaste(const std::string&,std::string* why=nullptr);
std::vector<uint8_t> compress(const std::string&);
std::optional<std::string> decompress(const std::vector<uint8_t>&,size_t most=BytesMax);

// ---- Story jobs: the game's own content (the built-in catalogue, storyjobs.inc) ---------------------------------------
// A story job is `"kind": "story"` with `"content": {"catalogue": CatalogueId, "entry": ID}`; its start (Runner) is the
// entry's own: a Boss Battle replay through the private room (the arena's steps), or a standard order through the
// game's start request when the save has it available (the glue's OrderWatch, jobrunner.h). Only verified entries run.
constexpr const char* CatalogueId="ds-dc-13300582";
constexpr uint64_t OrderIdMax=999999999;               // the order request line takes a decimal id below 10^9 (mod.cpp `order`)
enum class StoryKind : uint8_t { BossReplay, StandardOrder, Other };
struct StoryEntry {
    std::string id,name,evidence,why;                  // why: not verified, and why not ("" when verified)
    StoryKind kind=StoryKind::Other;unsigned replay=0;uint64_t order=0;unsigned display=0;
    bool verified=false,family=false;                  // family: "order-*", any standard order by its native id
    Tier tier() const {return kind==StoryKind::BossReplay?Tier::Boss:Tier::Message;}
};
// The catalogue document (storyjobs.inc): nullopt with why for anything else.
std::optional<std::vector<StoryEntry>> parseCatalogue(const std::string& json,std::string* why=nullptr);
const std::vector<StoryEntry>& storyCatalogue();       // the built-in one, verified and not, in its order
// A runnable entry: the catalogue must be CatalogueId; "order-HEX" (1..8 hex digits, at most OrderIdMax) is a standard
// order by its native id when not listed. nullopt with why: unknown, or listed and not verified (its reason).
std::optional<StoryEntry> storyEntry(const std::string& catalogue,const std::string& entry,std::string* why=nullptr);
std::optional<StoryEntry> storyOf(const Job&);         // a story job's entry (nullopt for a player job)
// The job a board row loads: kind story, the entry's name, both modes, team 1..8, started anywhere by the countdown,
// one stage with the story objective.
Job storyJob(const StoryEntry&);

// ---- A convoy's events (relay signals JobJoin 113, JobEvent 114, JobLeave 115: core/broadcast.h) ------------------
// A convoy's spawn traps (format 3, trapsync): TrapLife a boss member's life in the sender's game (trapLifeArg), so every
// game's copy is lowered to the lowest (one shared life); TrapCleared the trap beaten in the sender's game (cleared once
// for the convoy: the others take it as cleared and give their copies back); TrapGone given back there (its lifetime, a
// porter far away): the others give theirs back; TrapDespawned given back there by a despawn (`despawn tag K`, `despawn
// KEY|all`, the Strandbox's despawn now; never the job's own cleanup, a load or a Game Over): the others give theirs back
// at once, not counted as cleared. Arg: the trigger's index (TrapLife: trapLifeArg). For the convoy only: never reported
// to the server.
enum class EventKind : uint8_t { Started=1, Checkpoint=2, StageDone=3, Trigger=4, Delivered=5, ObjectiveDone=6, Breach=7,
                                 AreaIn=8, AreaOut=9, Finished=10, Failed=11, TrapLife=12, TrapCleared=13, TrapGone=14,
                                 TrapDespawned=15, Points=16, Out=17, Raid=18, Talk=19, Pick=20, Lead=21, Arrived=22, Shove=23, Strand=24, Caught=25, Rolls=26, Brought=27, Pain=28 };   // Points: the sender's points so far. Out: he is knocked out; by whom (playerTag), 0 nobody. Raid: what he did with a crate (raid.h word). Talk: whom he has heard out (personIndex, 6 bits), and his answer (2 bits). Pick: which of eleven things he has taken (picks.h word)
constexpr uint8_t EventKindLast=28;   // Pain: so much of his blood he has lost (pain.h word); of this moment only. Brought: which of the job's crates he has brought to a place, eight of them at a time (broughtArg). Rolls: how far something is along its route that only goes on while somebody is with it (escort.h word), said by the first of those who are. Caught: he has caught somebody (playerTag); himself: he is one of those who catch. Shove: he shoves somebody (playerTag). Strand: where his strand holds now, or nowhere (shove.h strandWord). Nobody who joins later needs either. Lead: somebody who goes along with players (personIndex, 6 bits) comes with him from now on (bit 6), or waits; of somebody who was sent off (said to whoever joins later): how long they have been on their way, in twos of seconds (the high 9 bits). Arrived: a person has come to where the job wants them, or to the end of their way
uint16_t playerTag(uint64_t player);   // a player's number in an event's argument: never 0
inline bool trapSync(EventKind k){return k==EventKind::TrapLife||k==EventKind::TrapCleared||k==EventKind::TrapGone||k==EventKind::TrapDespawned;}
const char* eventName(EventKind);   // as the report of a run names it; "" none
// What only the others in the run need: never in its report. The server takes every other kind by its name and refuses a report that has anything else.
#ifndef MUTANT_JOB_CONVOY_REPORTED
inline bool convoyOnly(EventKind k){return trapSync(k)||k==EventKind::Shove||k==EventKind::Strand||k==EventKind::Caught||k==EventKind::Rolls||k==EventKind::Pain;}
#else
inline bool convoyOnly(EventKind k){return trapSync(k);}   // the mutant: a strand in a race costs its result
#endif
// TrapLife: trigger 6 bits, member 3 bits (the first 8 boss members of a trap share their life), life 0..100 percent.
constexpr unsigned TrapSharedMembers=8;
inline uint16_t trapLifeArg(unsigned trigger,unsigned member,unsigned percent){return uint16_t((trigger&63)<<10|(member&7)<<7|(percent>100?100:percent));}
inline unsigned trapLifeTrigger(uint16_t a){return a>>10;}
inline unsigned trapLifeMember(uint16_t a){return (a>>7)&7;}
inline unsigned trapLifePercent(uint16_t a){return a&127;}
constexpr uint64_t TrapLifeEveryMs=1000;   // a trap's life sent at most once a second
// Trigger: the index in 9 bits (TriggersMax); above them, for a trigger that picks, which of its actions it was, from 1. Whoever sets it off picks.
inline unsigned triggerOf(uint16_t a){return a&511;}
inline unsigned pickOf(uint16_t a){return a>>9;}
constexpr unsigned CrowdMost=127,CrowdMs=3000;   // of a trigger that grows with the players (option `crowd`) and does not pick: how many play, as whoever sets it off knows it
inline uint16_t triggerArg(unsigned t,unsigned picked){return uint16_t(t|picked<<9);}
struct TeamEvent { uint64_t player=0;uint16_t seq=0;EventKind kind=EventKind::Started;uint16_t arg=0; };
// Delivered: arg = stage << 10 | objective << 6 | cases; ObjectiveDone: stage << 4 | objective; Breach and Failed: the
// restriction's index (Failed 0xffff: another reason); Trigger, Checkpoint, StageDone, AreaIn/Out: the index.
inline uint16_t deliveredArg(unsigned stage,unsigned objective,unsigned cases){return uint16_t((stage&63)<<10|(objective&15)<<6|(cases&63));}
// Brought: arg = goal << 13 | block << 8 | mask: of the crates block*8+1 .. block*8+8 those he has brought there so far. goal: which of the job's
// goals to deliver something it is, from 0. Crates with a higher number, and further goals, count with Delivered, each for whoever carried it.
constexpr unsigned BroughtMax=256,BroughtGoals=8;
inline uint16_t broughtArg(unsigned goal,unsigned block,unsigned mask){return uint16_t((goal&7)<<13|(block&31)<<8|(mask&255));}
inline uint16_t objectiveArg(unsigned stage,unsigned objective){return uint16_t((stage&0xfff)<<4|(objective&15));}
// A convoy's merged state: every member computes the same from the same events, in any order; a repeated event
// changes nothing (by player and sequence).
class Team {
public:
    bool apply(const TeamEvent&);                       // false: seen before
    const std::set<uint64_t>& members() const {return members_;}
    std::set<uint64_t> active() const;                  // started and not out
    void forget(uint64_t player);                       // he was out and comes back: as if he had never been here
    unsigned late(uint64_t player) const {const auto i=late_.find(player);return i==late_.end()?0:i->second;}   // his Started's argument: 0 at the start with the others, else 1 + his side
    bool reached(unsigned cp,uint64_t player) const;
    bool reachedAny(unsigned cp) const;
    bool reachedAll(unsigned cp) const;                 // by every active member (at least one)
    unsigned stagesDone() const {return stagesDone_;}   // the highest StageDone + 1
    unsigned delivered(unsigned stage,unsigned objective) const;   // summed over the members
    unsigned deliveredBy(unsigned stage,unsigned objective,uint64_t player) const;
    // The crates that have a number: each counts once, whoever brought it, however often. number 0: how many. By one of them alone: his.
    unsigned brought(unsigned goal,unsigned number=0) const;
    unsigned broughtBy(unsigned goal,uint64_t player,unsigned number=0) const;
    unsigned broughtMask(unsigned goal,unsigned block,uint64_t player) const {const auto i=brought_.find({goal,block});if(i==brought_.end())return 0;const auto p=i->second.find(player);return p==i->second.end()?0:p->second;}
    bool objectiveDone(unsigned stage,unsigned objective) const {return done_.count(objectiveArg(stage,objective))!=0;}
    bool talked(unsigned person,unsigned answer=0) const {const auto i=talks_.find(person);return i!=talks_.end()&&(!answer||(i->second>>answer&1));}   // one of them has heard that one out, and gave that answer
    std::optional<std::pair<uint16_t,uint64_t>> fired(unsigned trigger) const;   // once: the winner (lowest seq, then player)
    bool firedBy(unsigned trigger,uint64_t player) const;
    unsigned picked(unsigned trigger) const {const auto i=picks_.find(trigger);return i==picks_.end()?0:i->second.second;}   // what the one who set it off picked
    unsigned points(uint64_t player) const {auto it=points_.find(player);return it==points_.end()?0:it->second;}
    unsigned pointsAll() const {unsigned n=0;for(auto& p:points_)n+=p.second;return n;}
    unsigned pointsBest() const {unsigned n=0;for(auto& p:points_)n=std::max(n,p.second);return n;}
    std::set<uint64_t> insideWho(unsigned area) const;
    unsigned inside(unsigned area) const;               // active members whose last AreaIn/Out says inside
    bool insideAll(unsigned area) const;
    bool teamFailed() const {return teamFailed_;}
    std::set<uint64_t> out() const {return out_;}
    bool finished() const {return finished_;}
    size_t applied() const {return seen_.size();}
    void teamBreach(unsigned restriction){teamRules_.insert(restriction);}   // which breaches fail everyone
private:
    std::map<uint64_t,unsigned> late_;std::map<unsigned,std::pair<std::pair<uint16_t,uint64_t>,unsigned>> picks_;std::map<unsigned,unsigned> talks_;
    std::set<std::pair<uint64_t,uint16_t>> seen_;std::set<uint64_t> members_,out_;std::map<uint64_t,unsigned> points_;
    std::map<unsigned,std::set<uint64_t>> reached_;unsigned stagesDone_=0;
    std::map<uint16_t,std::map<uint64_t,unsigned>> delivered_;std::set<uint16_t> done_;std::map<std::pair<unsigned,unsigned>,std::map<uint64_t,unsigned>> brought_;
    std::map<unsigned,std::pair<uint16_t,uint64_t>> fired_;std::set<std::pair<unsigned,uint64_t>> firedBy_;
    std::map<unsigned,std::map<uint64_t,bool>> inside_;std::set<unsigned> teamRules_;bool teamFailed_=false,finished_=false;
};

// ---- One runner ---------------------------------------------------------------------------------------------------
enum class State : uint8_t { Idle, Loaded, Ready, Held, Running, Suspended, Finished, Failed, Abandoned };
const char* stateName(State);
enum class Vitals : uint8_t { Ok, Down, Caught, Dead, Unknown };
// Catcher notify feed outcome for a trap's exact local fight id (catchfeed.h OutcomeTracker; Unknown: use records/life).
enum class CatchOutcome : uint8_t { Unknown=0, Defeated=1, Annihilated=2 };
// The game's state flags (ui.h) the runner reads: bit 3 PrivateRoom, 13 GameOver, 15 BossBattle, 16 AfterBeatBoss.
constexpr uint64_t FlagPrivateRoom=uint64_t(1)<<3,FlagGameOver=uint64_t(1)<<13,FlagBossBattle=uint64_t(1)<<15,FlagAfterBeat=uint64_t(1)<<16;
// Dead, until he is on his feet in the world again: in the Seam (KnotSpace, and the space before it) or on the way there and back.
constexpr uint64_t FlagsAway=uint64_t(1)<<8|uint64_t(1)<<9|uint64_t(1)<<42;
struct Sample {
    uint64_t ms=0;Point at;bool vehicle=false;bool inWorld=true;   // inWorld: a pose, no loading screen or other event
    bool out=false;                                      // knocked out of a points match (comeback.h): as dead until he is back
    std::optional<bool> bare;                            // he stands, or drives, on bare ground: no rock, no building; nullopt: not looked
    std::optional<unsigned> cases;Vitals vitals=Vitals::Unknown;
    // The job's own cargo (cargoset.h): each piece not lost, where it is (or will be: not there yet); nullopt: not followed here.
    // carried: with him, on his back or on a vehicle of his beside him; mine: one he began with (Start::give); number: which of the job's crates it
    // is, from 1; others: somebody else has it now; his: whoever had it last was him.
    struct Piece { Point at;bool there=true,carried=false,mine=false;unsigned number=0;bool others=false,his=false;double life=1; };std::optional<std::vector<Piece>> cargo;   // life: how much of what is in it is unharmed, 0 to 1 (1: not known)
    bool flagsKnown=false;uint64_t flags=0;
    bool suspended=false;                                // replay only: the track says this point was suspended
    bool story=false;                                    // replay only: the track says the story entry's end was reached here
    std::optional<bool> fight;                           // a catcher fight runs (spawners.h readFight); nullopt: not read
    CatchOutcome fightOutcome=CatchOutcome::Unknown;     // catcher notify feed outcome for this trap's fight id (Unknown: fallback)
    std::optional<float> bossLife;                       // an arena trap's boss: its life in percent (bossstate.h); nullopt: not read
    // Several arena traps: each one's own fight and life by arenaKey (the trap's own fight id); a trap without an
    // entry reads `fight` and `bossLife` (one trap, as before).
    struct ArenaSeen { std::optional<bool> fight;std::optional<float> life;CatchOutcome outcome=CatchOutcome::Unknown; };
    std::map<unsigned,ArenaSeen> arenas;
    // Spawn traps by trigger index: every group of the trigger's spawn actions beaten in this game (spawnreg TrapState;
    // never by a release or a lifetime's end). Read by the `cleared` trigger and a `defeat` of a spawn trap.
    // lives: the trap's boss members' life in percent in this game, by member (nullopt: not read); gone: every group of it
    // given back here by its lifetime (not beaten, not cleaned up by the job); despawned: given back here by a despawn
    // (spawnreg TrapState::despawned: a release asked of the registry, not the job's cleanup, a load or a Game Over).
    struct SpawnSeen { bool cleared=false,gone=false,despawned=false;unsigned fallen=0;   // fallen: its members beaten so far
        std::vector<std::optional<float>> lives; };
    std::map<unsigned,SpawnSeen> spawns;
};
// What one call asks of the caller: lines to tell, actions to run (the glue maps them through jobaction.h), events to
// send to the convoy, the run's end.
struct Note { std::string text;bool warning=false,card=false; };   // card: the card of a run says it too (cards.h run)
struct Dispatch { unsigned trigger=0;Action action;bool remote=false;unsigned step=0;unsigned stage=0;bool story=false;uint64_t from=0; };   // remote: fired by another member (team actions), from: which one;
                                                                                          // step: the arena's second line (the replay code);
                                                                                          // stage: the stage running when it fired;
                                                                                          // story: the story entry's start (StoryTrigger)
constexpr unsigned StoryTrigger=0xffff;                 // a story start's Dispatch::trigger (no trigger of the job)
// TrapSync: what this game does with a convoy trap's sync (trapsync events): lower boss member `member`'s life to
// `percent` (member >= 0), or give the trap's copy back (despawn; cause: TrapCleared, TrapGone or TrapDespawned, for
// the log).
struct TrapSync { unsigned trigger=0;int member=-1;float percent=100;bool despawn=false;EventKind cause=EventKind::TrapGone; };
struct Raided { uint64_t who=0;raid::Said what; };   // somebody of this run did something with a crate
struct Knock { uint64_t who=0,by=0; };   // somebody of this run is knocked out, and whoever hit him last (0 nobody)
struct Out { std::vector<Note> notes;std::vector<Dispatch> actions;std::vector<TeamEvent> send;std::vector<TrapSync> traps;std::vector<unsigned> songs;std::vector<LightNow> lights;std::vector<Knock> knocks;std::vector<std::string> told;std::vector<Raided> raids;std::vector<std::string> shots;bool back=false;std::vector<picks::Took> picks;std::vector<uint64_t> shoves;std::vector<std::pair<uint64_t,uint16_t>> strands;std::vector<std::pair<uint64_t,uint64_t>> catches;std::vector<std::pair<uint64_t,uint16_t>> pains; };   // songs: what begins to play now in this game, 0 silence; shoves: who shoved him; strands: whose strand holds where now (shove.h); catches: who caught whom
struct Breach { unsigned restriction=0;uint64_t ms=0;std::string why; };
struct TrackPoint { uint64_t ms=0;Point at;bool vehicle=false,suspended=false,story=false,kept=false; };   // kept: never thinned out (either side of a gate)
constexpr uint64_t TrackEveryMs=2000;constexpr size_t TrackPointsMax=1024;
// Who holds a capture zone now: nobody in it, his side (himself), another one, or more than one side.
struct ZoneNow { enum class Who : uint8_t { Free,Mine,Rival,Fought } who=Who::Free;bool teams=false;unsigned side=0; };
class Runner {
public:
    // self: this player's relay id (0 alone). mode: what this run is (must be one of the job's).
    Runner(Job,uint64_t self,Mode mode);
    uint64_t self() const {return self_;}
    void feed(const Sample&,Out&);
    // A start together: the run starts at `goMs` for a porter in the start zone (ready), with this convoy id.
    bool hold(uint64_t goMs,uint32_t team);
    // Into a run that began at startedMs (before the start this follows): its clock is theirs, and in a team match he goes to the smallest side.
    void late(uint64_t startedMs){lateFrom_=startedMs?startedMs:1;}
    bool isLate() const {return lateFrom_!=0;}
    // A player of the convoy stands at its start again: he left, or his game was started anew. false: he was not in it.
    const std::set<uint64_t>& players() const {return (racing(mode_)?field_:convoy_).members();}   // who is in this run, as far as this game knows
    std::set<uint64_t> playing() const;       // those of them who are not out of it, and this player
    void fall(const std::string& why,uint64_t ms,Out&);   // he is out of it: somebody or something had him
    void shove(uint64_t player,Out&);         // he shoves somebody who plays (shove.h); what comes of it is for their game to say
    void pain(uint16_t word,Out&);            // so much of his blood he has lost (pain.h)
    void strand(uint16_t word,Out&);          // his strand holds there now (shove.h strandWord), or no longer
    bool comesBack(uint64_t player){auto& t=racing(mode_)?field_:convoy_;if(player==self_||!t.members().count(player))return false;t.forget(player);return true;}
    bool joinable() const;                    // others may still come in: a convoy or a points match under way, not full
    size_t others() const {return (racing(mode_)?field_:convoy_).active().size()-(racing(mode_)?0:(convoy_.active().count(self_)));}
    void remote(const TeamEvent&,Out&);                 // a convoy member's event (co-op merges it, race only shows it)
    void abandon(const std::string& why,Out&);
    void arenaRefused(unsigned trigger,Out&);           // the glue could not post the arena's first line: go on running
    void trapRefused(unsigned trigger,const std::string& why,Out&,const std::string& boss="");   // a boss trap's catcher did not come (boss: which arena trap of the trigger): the run goes on
    // A spawn trap this run set off made nothing here. Alone (or in a race) a run whose stages need it beaten cannot be
    // finished: it fails with why, instead of waiting for ever. In a convoy another member's game may have made it.
    void spawnRefused(unsigned trigger,const std::string& why,Out&);
    // A story job's start and end, from the glue: the start refused (the run fails with why), an order under way, its end.
    void storyRefused(const std::string& why,Out&);
    void storyStarted(Out&);
    void storyEnd(bool done,const std::string& why,Out&);
    bool storyDone() const {return storyDone_;}
    const std::optional<StoryEntry>& story() const {return story_;}
    bool trapWatched() const {return !watched_.empty();}   // a boss trap's fight is awaited or runs (read the fight)
    bool trapArena() const {for(auto& t:watched_)if(t.arena)return true;return false;}   // ... an arena trap's (read the boss's life too)
    // A load or world change makes the catcher notify feed forget its outcomes: forget the latched ones here too, so a
    // defeated or annihilated catcher of the old world never decides a trap's fight in the next one.
    void resetCatchOutcomes();
    std::vector<unsigned> arenaTraps() const {std::vector<unsigned> v;for(auto& t:watched_)if(t.arena)v.push_back(arenaKey(t.trigger,t.boss));return v;}   // their keys
    void quiet(bool q){quiet_=q;}                       // the server's replay: no away lines
    void trustUnseen(bool t){trust_=t;}                 // the server's replay: objectives a track cannot show are done
    // State.
    State state() const {return state_;}
    // The document as it was given (what its digest, its id and its version name); the runner checks it with the rules a
    // mode adds (a race: no_fast_travel; a line to follow: its corridor), which are not part of the document.
    const Job& job() const {return doc_;}
    const std::string& digest() const {return digest_;}   // digestHex of the document as given
    Mode mode() const {return mode_;}
    bool contested() const {return contested_;}bool holding() const {return holding_;}   // a points match: the zone he stands in
    unsigned stage() const {return stage_;}             // the stage running (== stages.size() when all are done)
    unsigned broughtTo(unsigned stage,unsigned objective) const,broughtBy(unsigned stage,unsigned objective,uint64_t player) const;   // of a delivery: how many are there by now: everybody's, one player's
    uint64_t elapsed() const;                           // the clock (penalties not added)
    uint64_t startedMs() const {return state_==State::Running||state_==State::Suspended?startMs_:0;}   // when it began, on this game's clock (a fight in between is part of it); 0: it is not under way
    uint64_t result() const {return result_;}           // finished: the time with penalties
    uint64_t penalty() const {return penaltyMs_;}
    const std::string& reason() const {return reason_;}
    uint32_t team() const {return team_;}
    // A points match: this player's, the best of the others', everybody's together, and what is left of the time (ms; 0 no end).
    unsigned points() const {return points_;}
    unsigned pointsRival() const;
    // The score of a points match, the most first: a row for each side, or for each player where there are none (a convoy too).
    struct Score { uint64_t player=0;unsigned side=0,points=0;bool mine=false; };std::vector<Score> scores() const;
    // The tar now: how high it stands, how far it has come, whether bare ground is tar already; and whether it has him.
    struct TarNow { std::optional<double> level,radius;bool ground=false; };
    TarNow tar() const;bool inTar() const {return tarIn_!=0;}std::string tarLine(const Point& here) const;   // tarLine: how far it is from him, in words
    size_t standing() const {return others()+1;}                              // how many are still in it, he with them
    std::vector<ZoneNow> zones() const;   // for each area of the job; only its capture zones say anything
    unsigned pointsMine() const;          // his side's in a team match, else his own
    unsigned sides() const;               // of the points match under way; 0 none
    unsigned side(uint64_t player) const; // the runners in the order of their ids, dealt out one by one
    unsigned side() const {return side(self_);}
    void faction(int side){faction_=side>=0&&side<int(factions::Count)?side:-1;}   // the side of the server he is on, -1 none: his in a match between them (Objective::factions), told as he starts
    const Area* base(uint64_t player) const;   // where he begins and comes back: his side's, or without sides one dealt out to him; nullptr: the job has none for him
    const Area* base() const {return base(self_);}
    bool sheltered(uint64_t player,const Point&) const;   // that player stands there in a base that is his: his side's own, not another's; without sides any
    const picks::Picks& picks() const {return picks_;}   // what lies about to be picked up (Job objects with `pick`, in their order), and who has what of it
    uint64_t now() const {return lastMs_;}                 // the clock these go by
    const raid::Raid& raid() const {return raid_;}   // the crates of the sides, where they are and who has them (Objective::crate)
    // Those who walk (strolls.h): since when, on this game's clock (0: not yet); with whom (nullopt: nobody, or they wait for him). lead: this player takes one along, or lets them wait. arrived: they are where the job wants them.
    uint64_t setOut(const std::string& person) const;std::optional<uint64_t> leader(const std::string& person) const;bool waits(const std::string& person) const;
    void lead(const std::string& person,bool comes,Out&);void arrived(const std::string& person,Out&);bool hasArrived(const std::string& person) const;
    uint64_t walked(const std::string& person) const;              // milliseconds on their way, without those they waited
    void delayed(const std::string& person,int64_t ms,Out&);       // they waited so long, or (less than 0) gained as much; the others hear of it when it adds up
    void whereabouts(const std::string& person,const Point& at);   // where somebody who walks is by now: only for what is said of them
    void welcome(Out&);                                            // somebody new is in the run: since when those are on their way whom this player has sent
    void talked(const std::string& person,unsigned answer,Out&);   // this player has heard that person out, and gave that answer (0: there was none to give)
    bool heardOut(const std::string& person) const;                // he, or in a convoy anybody, has
    personkinds::Talk says(const std::string& person) const;       // what that one has to say to him now: once an answer had its consequence, nothing is asked any more
    // They catch each other: who does now, how long the others have before it begins (ms), and how many are free.
    struct ChaseNow { bool on=false,hide=false,mine=false,spread=false;uint64_t lead=0;std::set<uint64_t> it;size_t free=0; };ChaseNow chaseNow() const;bool chaseSpreads() const {return chase_.kind()==chase::Kind::Spread;}
    void sees(uint64_t player,const Point& at){seen_[player]=at;seenAt_[player]=lastMs_;}   // where another player is seen now: what he lost lies there
    std::map<uint64_t,Point> beside() const;   // where the others who are still in this run are seen now
    // What only goes on while somebody is with it (escort.h), by the id of its route: how far it is at that time of the clock (ms), whether anybody is with it, and that an enemy beside it holds it up (told by his game).
    struct Rolling { std::string path,piece;escort::Roll roll;size_t with=0;bool told=false,out=false,held=false,went=false;uint64_t saidAt=0,stoodAt=0; };
    const std::vector<Rolling>& rolling() const {return rolls_;}const Rolling* rolling(const std::string& path) const;
    double rolled(const std::string& path,double ms) const;void held(const std::string& path,bool on);
    bool escorts() const;                                         // where to go now is one of these: no ring stands around what moves
    bool foe(uint64_t player) const,ally(uint64_t player) const;                // plays this run against him; plays it on his side
    void knocked(uint64_t by,uint64_t ms,Out&);// this player is knocked out: the others are told, and by whom
    std::optional<std::pair<Point,unsigned>> afterNext() const;   // the place after the one to go to, and its radius: where the way goes on
    bool has(unsigned checkpoint) const {return racing(mode_)?convoy_.reached(checkpoint,self_):convoy_.reachedAny(checkpoint);}   // it counts for him
    std::pair<unsigned,unsigned> sidePlace() const;   // his side's place, of how many with someone on them
    unsigned pointsTeam() const {return convoy_.pointsAll();}
    uint64_t pointsLeft() const;
    const Team& convoy() const {return convoy_;}
    const Team& field() const {return field_;}           // a race: the other runners' events, shown only
    bool casesVerified() const {return casesVerified_;}
    bool together() const {return together_;}
    double progress() const {return progress_;}
    const std::vector<Breach>& breaches() const {return breaches_;}
    const std::vector<TrackPoint>& track() const {return track_;}
    // Whether this action of the trigger is done: all of them, but of a trigger that picks only the one picked.
    bool does(unsigned trigger,size_t action) const;
    // An action of the trigger as it comes for as many as play: who set it off counted them, so it is the same in every game. A trigger that picks has no room to say it: as many as this game knows.
    Action sized(unsigned trigger,const Action& a) const {return everyones(crowded(a,crowd(trigger)),mode());}
    unsigned crowd(unsigned trigger) const;
    std::vector<std::string> firedIds() const;
    // This trigger's spawn trap is over: beaten, or given back or taken away in some game of the convoy.
    bool trapOver(unsigned t) const {const auto i=trapSync_.find(t);return beaten_.count(t)||(i!=trapSync_.end()&&(i->second.gone||i->second.despawned||i->second.cleared));}
    // The next place to go: the start, the next checkpoint, a deliver's place or the finish; nullopt: none.
    bool returned(const Sample& from,const Sample& to) const;
    int lastCheckpoint() const {return lastCp_;}                 // the one he reached last himself, -1 none yet
    std::optional<std::pair<std::string,Point>> target(unsigned* objective=nullptr) const;
    const Object* seeks() const;                                 // who `target` is now: somebody to talk to or to fetch, wherever they are. nullptr: a place, or nothing
    std::string objectiveLine(const Point& here) const; // "Reach Ridge: 312 m ahead"
    unsigned arenaStep() const {return arena_.step;}    // 0 none, 1 room asked, 2 replay asked, 3 fighting
    uint32_t arenaCode() const {return arena_.code;}
    static uint32_t teamId(uint64_t starter,uint32_t digest32);   // a convoy's id from the start's signal (24 bits, not 0)
private:
    // from, since: where and when the trap fired (the trip's bounds). In the server's replay an arena trap only arms
    // (step 1, the run goes on) and the track's suspended points are the trip.
    struct Arena { unsigned step=0,trigger=0;uint32_t code=0;uint64_t askedAt=0,since=0;Point from{};bool beaten=false,left=false; };
    bool armedNow() const {return trust_&&arena_.step&&state_==State::Running&&arena_.askedAt==lastMs_;}   // replay: armed on this sample
    void start(const Sample&,uint64_t at,Out&);
    void running(const Sample&,Out&);
    void triggers(const Sample&,Out&);
    void fire(unsigned t,Out&);
    void objectives(const Sample&,Out&);
    bool objectiveDone(unsigned s,unsigned o) const;
    void advance(const Sample&,Out&);
    void breach(unsigned r,const std::string& why,uint64_t ms,Out&);
    void end(State,const std::string& why,uint64_t ms,Out&);
    void send(EventKind,uint16_t arg,Out&);void tells(const TeamEvent&,Out&);void stealing(const Sample&,bool up,Out&);void picking(const Sample&,Out&);void chasing(const Sample&,bool up,uint64_t dt,Out&);void escorting(const Sample&,Out&);void setOff(const std::string& piece,Out&);std::vector<Rolling> rolls_;std::optional<uint64_t> starter() const;chase::Chase chase_;uint64_t freeMs_=0,chaseFrom_=0;bool chaseSaid_=false;std::map<uint64_t,uint64_t> seenAt_;picks::Picks picks_;std::vector<unsigned> pickNow_;raid::Raid raid_;bool raidOn_=false;std::map<uint64_t,Point> seen_;std::vector<std::pair<unsigned,unsigned>> talkNow_;
    void keep(const Sample&,bool force=false);
    bool inArea(unsigned a,const Point&) const;
    bool inZone(const Point& at,unsigned radius,const Point& p) const;
    void gates(const Sample&);                      // the gates the way since the last sample led through
    bool reaches(unsigned checkpoint,const Sample&) const;   // he is at it, or has just gone through it
    double slack() const;   // the replay's zone slack (ReplaySlackMetres), 0 in the game
    std::optional<size_t> deliverPlace(const std::string& to,Point& at,unsigned& radius) const;
    unsigned goalOf(unsigned stage,unsigned objective) const;    // which of the job's goals to deliver something it is (broughtArg)
    bool counted(unsigned stage,unsigned objective,const Sample::Piece&) const;   // that one has been brought already, as far as he is concerned
    static bool ruined(const Objective& o,const Sample::Piece& x){return o.care&&x.life*100+0.5<o.care;}   // too much of it is damaged for this goal
    void careful(unsigned objective,const Objective&,uint64_t ms,Out&);   // says so when one is, and ends the run when too few are left
    bool counts(const Objective&,const Sample::Piece&,const Point& at,unsigned radius) const;   // it is there and counts, with him in the zone
    std::vector<Sample::Piece> pieces(const Objective&) const;   // the crates that count for it: what everybody began with where each brings their own (or the job has no others), else those that lie in the job
    Job doc_,job_;std::string digest_;uint64_t self_=0;Mode mode_;State state_=State::Loaded;Team convoy_;uint32_t team_=0;uint16_t seq_=0;
    unsigned stage_=0;uint64_t startMs_=0,endMs_=0,goMs_=0,lastMs_=0,stageMs_=0,result_=0,penaltyMs_=0,triggerAt_=0,trackAt_=0,suspendedSince_=0;
    bool together_=false,quiet_=false,trust_=false,casesVerified_=true;std::string reason_;
    uint64_t lateFrom_=0;unsigned lateArg_=0;int faction_=-1;unsigned chosen(uint64_t player) const;   // chosen: 1 + the side somebody said is theirs, 0 dealt out
    std::optional<Sample> prev_,speedFrom_,footFrom_,ready_;uint16_t failedRule_=0xffff;std::set<unsigned> beaten_;std::optional<std::vector<Sample::Piece>> cargo_;Point here_;unsigned points_=0,pointsSent_=0;uint64_t pointsAt_=0,pointsSentAt_=0,heldMs_=0;int lastCp_=-1;std::set<unsigned> pointsCp_,pointsTrap_;bool contested_=false,holding_=false;void scorePoints(const Sample&,Out&);Team field_;std::vector<bool> everIn_;double progress_=0,total_=0;
    std::vector<uint64_t> episode_;                     // per restriction: when the breach began (0 none)
    std::vector<bool> broken_;                          // per restriction: this episode already acted on
    std::vector<uint64_t> through_;bool swift_=false;    // per checkpoint: when he last went through it (a gate; 0 never); forces, machines or powers
    uint64_t tarIn_=0;                                  // since when the tar is over his head, 0 not
    struct Walker { bool out=false,waits=false;uint64_t since=0,toldAt=0;int64_t paused=0,untold=0;std::optional<uint64_t> with; };std::map<unsigned,Walker> walkers_;std::map<unsigned,Point> folk_;std::set<unsigned> arrived_,arrivedNow_;Point folkAt(const Object& person) const;bool toFetch(const Object& person) const;void walksOn(unsigned person,unsigned answer,uint64_t player);
    std::vector<uint64_t> lastFired_;std::set<unsigned> movedOnce_;std::vector<bool> condition_,areaIn_;std::vector<uint8_t> met_;std::map<unsigned,unsigned> fallen_;std::vector<uint64_t> holdSince_,surviveSince_;
    std::map<std::pair<unsigned,unsigned>,unsigned> deliveredSaid_;
    std::set<unsigned> ruinedSaid_;uint64_t hopelessSince_=0;   // careful(): the crates it was said of; too few left since
    std::map<std::pair<int,int>,std::vector<unsigned>> grid_;std::vector<unsigned> wide_;   // areas by grid cell, and those too big for it
    std::set<unsigned> trapAreas_;                      // areas whose in and out the convoy is told (all triggers, hold)
    std::vector<Breach> breaches_;std::vector<TrackPoint> track_;Arena arena_;uint64_t awayTold_=0;
    std::optional<Vitals> lastVitals_;
    struct Trap { bool on=false,fighting=false,arena=false;unsigned trigger=0;uint64_t askedAt=0;std::optional<float> life;CatchOutcome outcome=CatchOutcome::Unknown;std::string boss; };std::vector<Trap> watched_;
    std::set<unsigned> unbeaten_;   // triggers with an arena trap that ended not beaten: its defeat is not done by a sibling
    struct TrapSyncState { std::array<float,TrapSharedMembers> sent{};uint64_t at=0;bool cleared=false,gone=false,despawned=false; };
    std::map<unsigned,TrapSyncState> trapSync_;   // a convoy's spawn traps by trigger: what this game sent (trapsync)
    std::optional<StoryEntry> story_;bool storyDone_=false;void storyStart(const Sample&,Out&);
};

// ---- The track a result carries, and the server's replay ----------------------------------------------------------
// "DJT1-" and base32 of: u32 digest32 | u32 claimed ms | u16 points | per point: u32 ms/100 from the first point |
// i32 x, i32 z (half metres from the start) | i16 y (metres from the start) | u8 flags (1 vehicle, 2 suspended, 4 the story entry's end). Above
// TrackPointsMax every second point (but the first two and the last) is dropped until it fits.
struct Track { uint32_t digest32=0;uint64_t claimedMs=0;std::vector<TrackPoint> points; };
std::string encodeTrack(const Track&,const Point& origin);
std::optional<Track> decodeTrack(const std::string&,const Point& origin,std::string* why=nullptr);
// The referee's first check (docs/reference/features/jobs.md "Runs and the referee"): the track replayed through a Runner (quiet,
// trusting what a track cannot show: a boss beaten, cases delivered, a convoy's other members). "" when it finishes and
// the claimed time is within ClaimSlackMs of the replay's (longer allowed up to the track's span for a start together),
// else why not. `together`: the run started at the countdown (the replay starts at the first point). A convoy (coop)
// member's track: the rules over the whole track and the claimed time no longer than its span (the convoy's objectives
// are the members' together, not in one track). In a job whose rules cost time a claim may be longer than that by what the track does not show.
std::string verify(const Job&,const Track&,Mode,bool together=false);
uint64_t unseenPenalty(const Job&,uint64_t claimedMs,uint64_t replayedMs);   // that much of it, in whole seconds
}
