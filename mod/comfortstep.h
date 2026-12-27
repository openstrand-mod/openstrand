#pragma once
// What the comfort switches do in the game, one step of each on the game thread (flow.h and cargolabels.h decide, this reads, writes and calls).
// The mod runs it beside everything else (mod_runtime_cutscene.cpp, mod_runtime_labels.cpp), comfort.dll runs it and nothing else
// (docs/design/comfort-mode.md): one code, so what was tried in one is tried in the other.
#include "cargo.h"
#include "cargolabels.h"
#include "cutscene_game.h"
#include "cutstate.h"
#include "discovery.h"
#include "flow.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::comfort {
class Step {
public:
    using Note=std::function<void(const std::string&)>;                   // one line, with its end
    Step(discovery::Sampler& s,flow::Write write,Note note):s_(s),write_(std::move(write)),note_(std::move(note)){}
    // The camera at BTs: once a second. player: the player system is there (not on the title screen).
    void camera(bool player,uint64_t now);
    void cameraOff(){camera_.restore(write_);}                             // the option as he had it
    void tips(uint64_t now);                                               // the cards with tips: once a second
    void tipsOff(){tips_.restore(write_);}
    void results();                                                        // the pages after a delivery
    void loading(uint64_t now);                                            // a loading screen that waits
    // Cutscenes. cut: this player's (cutstate.h). others: players near who have to hear of it first. vote: the scene of a group's vote and how
    // his vote is cast; without one the game's own skip is asked.
    struct Vote {cutscene::Scene scene;std::function<void(uint64_t id)> cast;};
    void scenes(flow::Scenes want,const cutstate::Tracker::Out& cut,bool others,const Vote* vote,uint64_t now);
private:
    uint64_t pointer(uint64_t at) const {uint64_t p=0;return at&&s_.read(at,&p,8)?p:0;}
    uint64_t options() const;                                              // the table of the game's options, 0 not there
    discovery::Sampler& s_;flow::Write write_;Note note_;
    flow::Tips tips_;uint64_t tipsAt_=0;
    flow::Camera camera_;uint64_t cameraAt_=0;flow::Results results_;std::optional<std::string> loadPins_;uint64_t loadAt_=0;
    flow::Listed listed_;flow::Skipper skipper_;cutscene::Identify identify_{500};cutscene::Trigger trigger_;
};
// The packages that lie on a vehicle or a floating carrier, of the game's record table.
std::vector<cargolabels::Case> loaded(const discovery::Sampler&,uint64_t manager,const std::vector<cargo::Record>&);
// A write into the game's memory that is refused where the page cannot be written. Throws where there is none (not Windows).
flow::Write gameWrite();
}
