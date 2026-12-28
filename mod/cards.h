#pragma once
// What the overlay (overlay.h) says outside the editor: the card on the title screen, and the scoreboard of a points match.
// The title: the game's own menu does not say that OpenStrand runs, whose game this is, or that a guest's Continue waits for the
// host (titleflow.h refuses it without a word). The match: the caption of a run lies over the game's own gauges (live jm9).
// Pure: from facts to words; mod_runtime_cards.cpp reads the facts and publishes.
#include "overlay.h"
#include <cstdint>
#include <string>
#include <vector>
namespace mod::cards {
struct TitleFacts {
    bool group=false,shared=false;                       // on a group's server; everyone plays one story (storymode.h)
    bool host=false,hostSeen=false,hostWaits=false;      // this player leads; the host was heard of; he is on the title too
    bool newGame=false;                                  // the host has started a new game: everyone chooses New Game
    bool noSave=false;                                   // nothing saved in this story yet: the game's menu has no Continue
    std::string hostName;std::vector<std::string> here;  // the others on the title now
    std::string focus;                                   // the menu row chosen, as the game names it ("itm_continue")
    std::string groupKey,statusKey,playKey,buildKey;     // the keys that show the group and what works, find something to play and build jobs, "" none
    bool groupMenu=false;                                // the group's key opens its menu at a press (held: the panel)
};
overlay::Greeting title(const TitleFacts&);
struct MatchFacts {
    struct Row { std::string name;unsigned side=0,points=0;bool mine=false;int crate=0;bool catches=false; };   // crate: overlay.h Score::Side; catches: one of those who catch the others (chase.h)
    std::string job;std::vector<Row> rows;bool sides=false,together=false;   // the most first; together: a convoy, one score
    unsigned to=0;uint64_t leftMs=0;bool timed=false;
    enum class Zone : uint8_t { None,Away,Holding,Contested } zone=Zone::None;std::string next;double metres=0;   // next: the place to go to
    bool has=false,robbed=false;                         // he carries a crate home; what is next is his own side's, which is away
    unsigned out=0,outOf=0;std::string by;bool base=false;   // knocked out: seconds until he plays on, who did it ("" nobody), he has a base to come back to
    bool over=false,won=false;std::string outcome;
    std::string chase;bool hunts=false;                  // they catch each other: what to do now (jobs::Runner::objectiveLine); he is one of those who catch
};
overlay::Score match(const MatchFacts&);
// A run that is no points match: its clock against the best run's, what to do now, his place, the checkpoints.
struct RunFacts {
    enum class Now : uint8_t { Before,Running,Done,Failed } now=Now::Before;
    uint64_t ms=0,limitMs=0,penaltyMs=0;                 // his clock (done: his time with its penalties); the job's limit, 0 none
    std::string objective;bool cargo=false,enemies=false;// jobs::Runner::objectiveLine; what it is about
    unsigned place=0,field=0,together=0;                 // of a race: 0 not known; a convoy: how many play it
    unsigned done=0,all=0;                               // checkpoints
    uint64_t best=0;std::string bestName;bool bestMine=false;   // the best run's time, 0 none
    std::string gap;bool ahead=false;                    // said for a while after a checkpoint
    float life=-1;bool lone=false;                       // of the bosses they have to beat now, in percent of all they had (below 0: not known); there is one, and nobody else to beat
    std::string peril;float near=0;                      // jobs::Runner::tarLine, and how near it is (0 to 1)
    struct Row { std::string name;unsigned done=0;uint64_t ms=0;bool finished=false,out=false,mine=false; };std::vector<Row> rows;   // a race: everyone, the best first
    std::string reason,verdict;                          // why it failed; what the server says of it
    bool outlast=false,monster=false,hunt=false;         // the last one standing wins: how long somebody lasted is what counts; he is the monster the others have to beat; he is one of those others
};
overlay::Run run(const RunFacts&);
uint32_t bestColor();                                    // the best run's, in the world too
uint32_t sideColor(unsigned side);uint32_t mineColor();uint32_t rivalColor();   // of the score, for what lies in the world too
}
