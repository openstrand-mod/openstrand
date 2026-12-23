#pragma once
// The time of day of the open world, for a job and for the lab (docs/reference/features/strandbox.md, "Time of day"). The game keeps one clock
// (GameWorldTimeState at [[GameModule]+0x58], game_offsets.md "Time of day and weather"): the hour, the day, whether it runs, and a change under way. The sun, the sky and
// the lamps follow the hour. Here the clock is held at a chosen hour and afterwards put back exactly as it was, the day with it: the game's own setter would count a day on each
// time the hour goes back. Nothing is called; four fields are written, on the game thread.
#include "discovery.h"
#include "gamelayout.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
namespace mod::daylight {
constexpr uint64_t StateAt=0x58,HourAt=0x20,DayAt=0x28,RunsAt=0x2c,PausedAt=0x2d,LeftAt=0x30,RateAt=0x34,Bytes=0x38;
struct Clock { float hour=0; int32_t day=0; uint8_t runs=0,paused=0; float left=0,rate=0; };
struct Seen { uint64_t at=0; Clock clock; };
// The clock, when it is one: an hour of the day, a day that is not negative.
std::optional<Seen> read(const discovery::Sampler&);
using Write=std::function<bool(uint64_t,const void*,size_t)>;
class Hold {
public:
    // Holds the clock at this hour (0 to 24) from now on; the first time what was there is kept. False: no clock to hold.
    bool at(const discovery::Sampler&,const Write&,float hour);
    // Again and again while it is held: the game writes its clock too. A clock at another address (a load) is a new one: what was kept is of the world before, so the hold begins anew.
    void step(const discovery::Sampler&,const Write&);
    bool back(const discovery::Sampler&,const Write&);   // as it was; true when there was something to put back
    std::optional<float> held() const {return on_?std::optional<float>(hour_):std::nullopt;}
    unsigned writes=0;
private:
    bool set(const Write&,uint64_t at,const Clock&);
    bool on_=false;float hour_=0;uint64_t at_=0;Clock was_;
};
}
