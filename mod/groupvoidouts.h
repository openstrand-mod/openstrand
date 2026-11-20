#pragma once
// Opt-in group_voidouts: new local craters through the server's enemies events;
// received craters use voidout::nativeAdd, the partner path's checked queue writer.
#include "voidout.h"
#include "groupevents.h"
#include <map>
namespace mod::groupvoidouts {
groupevents::Event encode(const voidout::Crater&);
std::optional<voidout::Crater> decode(const groupevents::Event&);
struct Step {std::vector<groupevents::Event> say;std::vector<std::string> names;unsigned added=0;};
class Group {
public:
    void hear(const std::vector<groupevents::Answer>&,uint64_t now);
    // A new porter/manager or a lower counter is a load: learn local history again,
    // reconsider retained server craters, and discard ids belonging to the old world.
    Step step(const voidout::Table&,uint64_t world,uint32_t area,const std::array<double,3>& here,uint64_t now,
              const std::function<uint32_t(const voidout::Crater&)>& add);
private:
    struct Heard {groupevents::Event event;uint64_t at=0;bool done=false,told=false;};
    std::map<int64_t,Heard> heard_;
    voidout::Sync observe_;std::vector<voidout::Crater> queued_;
    std::vector<groupevents::Event> unsaid_;
    uint64_t world_=0;uint32_t counter_=0;bool primed_=false,known_=false,on_=false;
};
}
