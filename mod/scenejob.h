#pragma once
// A job (jobs.h) seen as a scene (scene.h) and back: its start, finish, checkpoints, areas and objects with their own ids.
// Everything else of the job (stages, triggers, rules, the line) stays in the job. Writing a scene back takes out what
// named a thing that is gone and says so, as the web editor does. Pure.
#include "jobs.h"
#include "scene.h"
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
namespace mod::scenejob {
std::vector<scene::Object> objects(const jobs::Job&);
signkinds::Sign signOf(const scene::Object&);                                  // of a sign: what its options say
constexpr unsigned FollowEngageM=30;            // who comes for a player leaves the walk to the game's own fight from here on
bool follows(const std::string& kind);          // a kind that can walk to a player wherever he is, and is not one that does so by itself
// The job with the scene's things in it. `removed`: what went with a deleted thing, one line each for the player.
// A group of enemies that no trigger places yet gets one of its own: it comes when a runner is near.
jobs::Job compose(const jobs::Job&,const std::vector<scene::Object>&,std::vector<std::string>* removed=nullptr);
// What sets off what: an enemy comes when someone enters this area or reaches this checkpoint, or once another group of enemies is beaten. link: from now on (true) or no more
// (false: then it comes when a runner is near again); nullopt when these two cannot be linked. links: every pair {area,
// checkpoint or enemy, enemy} of the job.
std::optional<bool> link(jobs::Job&,const std::string& source,const std::string& enemy);
std::vector<std::pair<std::string,std::string>> links(const jobs::Job&);
// A piece of scenery that moves (movekinds.h) is told to by an area, a checkpoint or enemies that are beaten, from now on or no more; then it moves only when it is told. nullopt: these two do not go
// together. link does the same when what it is given moves. tellers: what tells it, by their ids.
std::optional<bool> tell(jobs::Job&,const std::string& source,const std::string& piece);
std::vector<std::string> tellers(const jobs::Job&,const std::string& piece);
// How many places and groups bring this enemy, 0 when it comes by itself; all: it waits until every one of them has happened.
// together: it waits for all from now on, or comes with each of them; false: there are not two.
// How many of the group before it have to be beaten: of, how many there are (0: it does not come after one group of two or more); the
// answer, how many of them, 0 all. enough: another number, for every group before it at most as many as it has.
unsigned after(const jobs::Job&,const std::string& enemy,unsigned* of);
bool enough(jobs::Job&,const std::string& enemy,unsigned n);
// Enemies that have to be beaten for the job to be done (a `defeat` of what brings them), by their ids. goal: from now on, or no more; they get a
// trigger of their own where they come with others that need not be. false: not possible (no such enemy, or the stage is full).
std::set<std::string> goals(const jobs::Job&);
bool goal(jobs::Job&,const std::string& enemy,bool on);
// To try some of its enemies and nothing else: they come at once, all of them, beaten when they are beaten; what stands there stands there, and no rule, song, message or
// other enemy is in the way. He begins at `from`. nullopt: none of these is an enemy of the job.
std::optional<jobs::Job> only(const jobs::Job&,const std::vector<std::string>& enemies,const jobs::Point& from);
void bringAll(jobs::Job&);   // enemies nothing brings come when a runner is near them
// A song of the game's own that begins at a place: an area (someone walks in), a checkpoint (it is reached), "" (the job begins). Each player hears it
// when he gets there, at the start all of them. 0: none.
unsigned songAt(const jobs::Job&,const std::string& source);
bool setSong(jobs::Job&,const std::string& source,unsigned song);
// The light of the world from such a place on (worldlight.h), "" none is said there.
bool sendsBack(const jobs::Job&,const std::string& area);bool setBack(jobs::Job&,const std::string& area,bool on);   // whoever walks in stands at his last checkpoint again, every time
std::string lightAt(const jobs::Job&,const std::string& source);
unsigned lightOver(const jobs::Job&,const std::string& source);   // how long the change there takes, seconds
bool setLight(jobs::Job&,const std::string& source,const std::string& light,std::optional<unsigned> seconds=std::nullopt);   // without: as long as it took before
// One of several groups comes, another each time: how many share the pick this enemy is in, 0 none. pick: these from now on, with what brings
// the first of them; off: each by itself again, with the same.
unsigned picks(const jobs::Job&,const std::string& enemy);
bool pick(jobs::Job&,const std::vector<std::string>& enemies,bool on);
unsigned sources(const jobs::Job&,const std::string& enemy,bool* all=nullptr);
// What brings an enemy that nothing is linked with: someone near its place (as they are placed), so many seconds after the start, BTs that
// catch a runner, or one who goes down. nullopt: something else brings it (a link, a trigger made by hand). setComing: from now on that; a link goes.
enum class Comes : uint8_t { Near, After, Caught, Down };
struct Coming { Comes how=Comes::Near;unsigned seconds=0; };constexpr unsigned AfterDefault=120;
std::optional<Coming> coming(const jobs::Job&,const std::string& enemy);
bool setComing(jobs::Job&,const std::string& enemy,const Coming&);
bool together(jobs::Job&,const std::string& enemy,bool all);
// Patrol routes. A route short enough to edit by hand (PatrolMax points) shows its points as things "ROUTE.N"; its first is not
// one while an enemy that walks it stands there: it goes with him. patrol: another point after `after` (an enemy: at the end of
// his route, a new one when he has none; a point: right after it). The new point's id, or "" with why.
constexpr size_t PatrolMax=24;
void noChase(jobs::Job&);   // they catch each other no more; a match that was nothing else has no goal again
std::string patrol(jobs::Job&,const std::string& after,const jobs::Point& at,std::string* why=nullptr);
std::string routeOf(const jobs::Job&,const std::string& walker);      // the route an enemy or a person walks or a piece of scenery goes along, "" none
void along(jobs::Job&,const std::string& piece,const std::string& lead);   // it goes along the route of that other piece, as it stands to it, and whatever tells one tells both
void dropRoute(jobs::Job&,const std::string& route);                // when nobody walks it any more
using personkinds::There;                                             // "p1#4", as one of their answers
void comeBack(jobs::Job&,const jobs::Job& before);                   // whom nothing sets off any more, as something did before: they come when somebody is near again
std::string escorted(const jobs::Job&,const std::string& piece);      // the piece whose arrival the job waits for, of those that go along the same route; "" none
bool setEscort(jobs::Job&,const std::string& piece,bool on);         // false: it goes by itself, or the job has eight goals
std::string mustGet(const jobs::Job&,const std::string& person);      // where the job wants them to come: "finish", a checkpoint, "" nowhere
bool setMustGet(jobs::Job&,const std::string& person,const std::string& to);
bool setRoute(jobs::Path&,const std::vector<jobs::Point>&);           // the points and their string; false: not a route
// What somebody has to say is a source like a place: "p1" is that they were heard out, "p1#2" that they were given their second answer. So is something to pick up: a crystal stands for
// all of its colour being collected (or for so many of them: enoughOf), anything else for somebody taking it. saidBy: the condition it stands for, nullopt for anything else. mustTalk: the job is done only once they were heard out. ending: 1 the job is done with it, -1 it is lost, 0 it goes on.
std::optional<jobs::When> saidBy(const jobs::Job&,const std::string& source);
// SOURCE (a place, enemies, "p1", "p1#2") brings these enemies, moves this piece or shows this camera now.
bool brings(const jobs::Job&,const std::string& source,const std::string& id);
unsigned enoughOf(const jobs::Job&,const std::string& tint);void setEnoughOf(jobs::Job&,const std::string& tint,unsigned n);   // how many crystals of that colour are enough for what follows, 0 all of them
std::optional<unsigned> toCollect(const jobs::Job&,std::string* tint=nullptr);bool setToCollect(jobs::Job&,std::optional<unsigned> n,const std::string& tint);   // how many crystals the job is done with (0 all), of which colour; nullopt: none has to be
bool mustTalk(const jobs::Job&,const std::string& person);
bool setMustTalk(jobs::Job&,const std::string& person,bool on);
int ending(const jobs::Job&,const std::string& source);
bool setEnding(jobs::Job&,const std::string& source,int how);
// The options a scene keeps of a person (pose, looks, call, say1.., answer1..), and back.
void writePerson(std::map<std::string,std::string>&,const jobs::Object&);
void readPerson(jobs::Object&,const std::map<std::string,std::string>&);
// The message shown to whoever enters this area; "" none. setMessage: another text, or "" to take it away.
std::string messageOf(const jobs::Job&,const std::string& area);
bool setMessage(jobs::Job&,const std::string& area,const std::string& text);
// Takes out every objective, trigger and action that names something the job does not have.
void prune(jobs::Job&,std::vector<std::string>* removed=nullptr);
}
