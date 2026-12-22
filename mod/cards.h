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
    std::string hostName;std::vector<std::string> here;  // the others on the title now
    std::string focus;                                   // the menu row chosen, as the game names it ("itm_continue")
    std::string groupKey,statusKey;                      // the keys that show the group and what works, "" none
};
overlay::Greeting title(const TitleFacts&);
struct MatchFacts {
    struct Row { std::string name;unsigned side=0,points=0;bool mine=false; };
    std::string job;std::vector<Row> rows;bool sides=false,together=false;   // the most first; together: a convoy, one score
    unsigned to=0;uint64_t leftMs=0;bool timed=false;
    enum class Zone : uint8_t { None,Away,Holding,Contested } zone=Zone::None;std::string next;double metres=0;   // next: the place to go to
    unsigned out=0,outOf=0;                              // knocked out: seconds until he plays on
    bool over=false,won=false;std::string outcome;
};
overlay::Score match(const MatchFacts&);
uint32_t sideColor(unsigned side);uint32_t mineColor();uint32_t rivalColor();   // of the score, for what lies in the world too
}
