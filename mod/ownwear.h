#pragma once
// What this porter wears, written to the log at the moments a Sam has been seen to lose it (diagnostic only; nothing is written to the game).
// A playthrough once found a player's own Sam without suit, boots and backpack after the private room and travel, with no cause in the
// code the mod runs: the log now says, at each such transition and when the worn set changes, the body variant (double.h's table) and the
// worn gear (the pieces gear.h would copy, and whether the backpack is among them), so the next occurrence names the transition.
// Pure: the looks come in, text lines go out. Game thread.
#include <cstdint>
#include <string>
#include <vector>
namespace mod::ownwear {
struct Sample {
    bool variantRead=false;uint8_t worn=0,wanted=0;int32_t state=0;bool suspect=false;std::string variantName;   // the porter's body variant (double.h readBodyVariant; suspect = not a suit, or a switch under way)
    bool gearRead=false;unsigned pieces=0;bool backpack=false;                                                 // the porter's own worn gear (gear.h worn): only read when settled
    uint64_t world=0;                                                                                          // changes with the porter or catcher manager
    bool inEvent=false,loading=false,settled=false;                                                           // a game event or a load runs; the porter has been in play long enough to read his gear
};
// Lines a look produces are rate-limited: at most MostLines in WindowMs; the ones that did not fit are counted and said with the next.
constexpr unsigned MostLines=24,MostWarnings=5;
constexpr uint64_t WindowMs=600000,WarnEveryMs=60000,FollowMs[2]={5000,30000};
class Watch {
public:
    // The lines to write at this look (usually none).
    std::vector<std::string> step(const Sample&,uint64_t now);
    unsigned dropped() const {return dropped_;}
private:
    std::string describe(const Sample&) const;
    bool take(uint64_t now);
    struct Seen {bool variant=false;uint8_t worn=0;bool suspect=false;bool gear=false;unsigned pieces=0;bool backpack=false;};
    Seen last_;bool primed_=false;uint64_t world_=0;bool inEvent_=false,loading_=false;
    uint64_t transitionAt_=0;std::string transition_;unsigned followed_=0;uint64_t warnedAt_=0;unsigned warnings_=0;
    std::vector<uint64_t> lines_;unsigned dropped_=0;
};
}
