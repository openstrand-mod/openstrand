#pragma once
// Job actions to command lines (docs/reference/features/jobs.md, "Actions through the one command path"): a job names action kinds,
// never command lines, so a job from a stranger cannot run `loadsave` or `voidout`. Each kind maps to one line of the
// mod's own handlers (the lines the debug menu posts, commands.h) with its numbers checked against the menu's bounds, and
// is posted only when its gates pass: the tier the server allows, save-writing actions, the fallback switch, the handler
// being on here, the porter in the world, and a rate. Pure: no game.
#include "hostiledmg.h"
#include "jobs.h"
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
namespace mod::jobaction {
constexpr uint64_t KindEveryMs=5000;   // at most one action of a kind every 5 s in one game
struct Line { std::string file,text; };   // the command file and "VERB ARGS" (the stamp is the poster's)
// The line for an action; nullopt for the kinds the runner shows itself (message, marker, succeed, fail, stage), for a
// titan or whale trap (no line: the arena driver runs it, bosstrap.h) and for numbers out of bounds. step: the arena's second line (the replay code) when 1. trap: a MULE trap's key (1..
// 0xffffff, spawners.h MaxTrapKey), the last number of its line, under which the handler keeps the MULEs it made.
// A spawn action: `spawn KIND N X Y Z BEHAVIOUR spread S tag K` (spawnreg.h), K its trap key.
// paths: the job's drawn routes; a spawn whose move.route names one carries its points (route.points=X,Y,Z/..., the
// game's axes) and route.mode, which the registry walks (spawnreg.h patrols).
std::optional<Line> line(const jobs::Action&,unsigned step=0,uint32_t trap=0,const std::vector<jobs::Path>* paths=nullptr);
// A group of enemies to look at while its job is built, in this game only: asleep where the kind can be, all at once, with nothing that would
// bring, move or take them later. nullopt with why: a boss (its arena is another place), a kind not in this build, above the server's tier.
struct Facts;
std::optional<Line> shown(const jobs::Action&,uint32_t tag,const Facts&,std::string* why=nullptr);
bool sleeps(const jobs::Action&);   // a kind that can stand there asleep: nothing it would do to whoever builds
// Which groups of the job stand there when all of it does: those that can sleep, the nearest to the eye first, so many and no further than this; one
// that stands there already goes only when he is well away.
constexpr unsigned StandMost=60;constexpr double StandMetres=250,StandLeave=350;
std::set<std::string> standing(const jobs::Job&,const jobs::Point& eye,const std::set<std::string>& now);
// A story job's start (jobs.h Runner::storyStart): a Boss Battle replay is the arena's two lines (`privateroom 1`, then
// `replaycode CODE+256` in the room, step 1); a standard order is `order ID` (the game's start request, the id in
// decimal). nullopt for anything else and out of bounds.
std::optional<Line> storyLine(const jobs::StoryEntry&,unsigned step=0);
// A trap's cleanup, posted when the stage it fired in ends or the run ends (finished, failed, abandoned): a boss trap's
// catcher fight ended with its new cleared spheres taken out (catcherat_end 101: the save keeps none), a MULE trap's
// MULEs released (mulerelease 0 KEY: that trap's only). nullopt for every other kind.
// A spawn action's groups: `despawn tag K` (the registry releases every group placed under that trap's key).
std::optional<Line> cleanup(jobs::ActionKind,uint32_t trap=0);
// A convoy spawn trap's shared life (trapsync): `traplife K MEMBER PERCENT`, boss member MEMBER of trap K lowered to
// PERCENT in this game (never raised, never to zero: the registry's writer).
Line trapLife(uint32_t trap,unsigned member,unsigned percent);
// Positions in a spawner's line: the game's axes (x, y on the ground, z up), metres, from the job's presence axes.
std::string gamePlace(const jobs::Point&);
jobs::Tier tierOf(jobs::ActionKind);
jobs::Tier tierOf(const jobs::Action&);   // a spawn of a boss kind is the boss tier
struct Facts {
    jobs::Tier limit=jobs::Tier::Enemies;   // the server's job_actions (the config's, until the server says)
    bool saves=false;                       // job_saves
    bool fallback=false;                    // job_arena_fallback: the private-room trip may run
    bool spawner=false;                     // the open-world spawner commands are in this build (spawners.h: catcherat, mulereinforce)
    bool arenaBosses=false;                 // job_arena_bosses: a titan or whale trap may load its arena and fight here (bosstrap.h)
    bool cargoCommands=false;               // puppet_probe: the cargo command file's handlers run here
    bool hostile=false;                     // a hostile race may be loaded: the config's `hostile` and, once it said, the server's (and this player's consent covers its hostile_damage)
    hostiledmg::Level hostileConsent=hostiledmg::Level::Stamina;   // the config's hostile_damage: the level this player opted in to
    hostiledmg::Level hostileLevel=hostiledmg::Level::Stamina;     // the level that applies: the server's, once it said, only when the consent covers it
    float hostileHitCap=hostiledmg::AmountCap,hostileBudget=hostiledmg::BudgetPerWindow,hostileRoundBlood=0;   // the server's hostile_hit_cap and hostile_budget
    bool inWorld=false,inEvent=false,down=false;
    int faction=-1;                         // the side of the server he plays for (../common/factions.h), -1 none
};
class Gate {
public:
    // "" when the action may be posted now (and it is counted for the rate), else why not.
    std::string check(const jobs::Dispatch&,const Facts&,uint64_t now);
    // A story start's gates: the entry's tier, its line, the cargo commands here, the porter in the world (the first
    // line only). "" when it may be posted.
    static std::string story(const jobs::Dispatch&,const jobs::StoryEntry&,const Facts&);
    // A job's tier against the server's: "" when it may run here.
    static std::string allowed(const jobs::Job&,const Facts&);
private:
    std::map<jobs::ActionKind,uint64_t> last_;std::map<std::string,uint64_t> lastArena_;std::set<unsigned> arenas_;
};
}
