#pragma once
// Which finished main orders each save of this player has (docs/design/group-story-save.md, "Playing ahead"). The caller supplies what it sees on
// the game thread; this decides which save may be noted with which orders, and when the game is asked for a save because an order was finished.
#include "story.h"
#include "orders.h"
#include "storyfinish.h"
#include "../world/groupstory_format.h"
#include <functional>
namespace mod::groupbook {
using Orders=world::groupstory::Orders;
// The story's main orders (category detail 0, groupstory_format.h Mains) that are completed, ascending.
Orders finished(const std::vector<orders::Order>&);
struct View {
    uint64_t now=0;bool loaded=false,quiet=false,saveBusy=true;
    bool capture=false;          // this player's story is offered to the group: ask for a save after an order
    std::vector<orders::Order> orders;std::optional<story::Stamp> newest;
};
// What the launcher learned while the game runs (groupflow.h news), as one line for the player; "" when there is nothing to say.
std::string newsLine(const json::Value&);
struct Noted {story::Stamp file;Orders done;};
struct Step {bool save=false;std::optional<Noted> noted;};
class Recorder {
public:
    // Settle: how long a save file must stand unchanged. Linger: a file may appear this long after the game stopped saving.
    static constexpr uint64_t Quiet=3000,Settle=2000,Linger=5000,Again=120000;
    Step tick(const View&);
private:
    std::optional<Orders> raw_,set_,base_;std::optional<story::Stamp> last_,candidate_;std::optional<uint64_t> quietSince_,busyAt_,askedAt_;
    uint64_t stable_=0;bool seen_=false,mixed_=false;
};
// Which things went into which save (groupstory_format.h Gear). The game takes them when it starts to write; the file shows later. So what the
// player had last before the writing is held until that file stands still.
class GearKeeper {
public:
    static constexpr uint64_t Settle=2000,Linger=5000;
    struct In {uint64_t now=0;bool known=false,saveBusy=true;std::optional<story::Stamp> newest;};   // known: in play, and which things are his can be told
    struct Out {bool begun=false;std::optional<story::Stamp> settled;};   // begun: held() is what goes into the save being written; settled: this file has it
    Out tick(const In&,const std::function<world::groupstory::Gear()>& look);
    const world::groupstory::Gear& held() const {return *held_;}          // only after `begun` or `settled`
private:
    std::optional<world::groupstory::Gear> held_;std::optional<story::Stamp> last_,candidate_;std::optional<uint64_t> busyAt_;uint64_t stable_=0;bool seen_=false,busy_=false,begun_=false;
};
}
