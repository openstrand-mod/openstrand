#pragma once
// Job actions to command lines (docs/reference/features/jobs.md, "Actions through the one command path"): a job names action kinds,
// never command lines, so a job from a stranger cannot run `loadsave` or `voidout`. Each kind maps to one line of the
// mod's own handlers (the lines the debug menu posts, commands.h) with its numbers checked against the menu's bounds, and
// is posted only when its gates pass: the tier the server allows, save-writing actions, the fallback switch, the handler
// being on here, the porter in the world, and a rate. Pure: no game.
#include "jobs.h"
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
namespace mod::jobaction {
constexpr uint64_t KindEveryMs=5000;   // at most one action of a kind every 5 s in one game
struct Line { std::string file,text; };   // the command file and "VERB ARGS" (the stamp is the poster's)
// The line for an action; nullopt for the kinds the runner shows itself (message, marker, succeed, fail, stage) and
// for numbers out of bounds. step: the arena's second line (the replay code) when 1. trap: a MULE trap's key (1..
// 0xffffff, spawners.h MaxTrapKey), the last number of its line, under which the handler keeps the MULEs it made.
std::optional<Line> line(const jobs::Action&,unsigned step=0,uint32_t trap=0);
// A trap's cleanup, posted when the stage it fired in ends or the run ends (finished, failed, abandoned): a boss trap's
// catcher fight ended with its new cleared spheres taken out (catcherat_end 101: the save keeps none), a MULE trap's
// MULEs released (mulerelease 0 KEY: that trap's only). nullopt for every other kind.
std::optional<Line> cleanup(jobs::ActionKind,uint32_t trap=0);
// Positions in a spawner's line: the game's axes (x, y on the ground, z up), metres, from the job's presence axes.
std::string gamePlace(const jobs::Point&);
jobs::Tier tierOf(jobs::ActionKind);
struct Facts {
    jobs::Tier limit=jobs::Tier::Enemies;   // the server's job_actions (the config's, until the server says)
    bool saves=false;                       // job_saves
    bool fallback=false;                    // job_arena_fallback: the private-room trip may run
    bool spawner=false;                     // the open-world spawner commands are in this build (spawners.h: catcherat, mulereinforce)
    bool cargoCommands=false;               // puppet_probe: the cargo command file's handlers run here
    bool enemyPositions=false;              // share_enemy_positions: mulegoto runs here
    bool inWorld=false,inEvent=false,down=false;
};
class Gate {
public:
    // "" when the action may be posted now (and it is counted for the rate), else why not.
    std::string check(const jobs::Dispatch&,const Facts&,uint64_t now);
    // A job's tier against the server's: "" when it may run here.
    static std::string allowed(const jobs::Job&,const Facts&);
private:
    std::map<jobs::ActionKind,uint64_t> last_;std::set<unsigned> arenas_;
};
}
