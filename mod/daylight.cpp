#include "daylight.h"
#include <cmath>
#include <cstring>
namespace mod::daylight {
namespace { template<class T> T field(const uint8_t* b,uint64_t at){T v;std::memcpy(&v,b+at,sizeof v);return v;} }
std::optional<Seen> read(const discovery::Sampler& s){
    uint64_t module=0,at=0;uint8_t b[Bytes];
    if(!s.read(s.base+game::GameModule::Slot,&module,8)||!module||!s.read(module+StateAt,&at,8)||!at||!s.read(at,b,sizeof b))return std::nullopt;
    Seen out;out.at=at;out.clock={field<float>(b,HourAt),field<int32_t>(b,DayAt),b[RunsAt],b[PausedAt],field<float>(b,LeftAt),field<float>(b,RateAt)};
#ifndef MUTANT_DAYLIGHT_ANYTHING
    if(!std::isfinite(out.clock.hour)||out.clock.hour<0||out.clock.hour>24||out.clock.day<0||out.clock.runs>1||out.clock.paused>1)return std::nullopt;
#endif
    return out;
}
bool Hold::set(const Write& write,uint64_t at,const Clock& c){
    bool ok=write(at+HourAt,&c.hour,4);ok=write(at+DayAt,&c.day,4)&&ok;ok=write(at+LeftAt,&c.left,4)&&ok;ok=write(at+RateAt,&c.rate,4)&&ok;if(ok)++writes;return ok;}
bool Hold::at(const discovery::Sampler& s,const Write& write,float hour){
    if(!std::isfinite(hour)||hour<0||hour>24)return false;
    const auto now=read(s);if(!now||!write)return false;
    if(!on_||now->at!=at_){was_=now->clock;at_=now->at;}
    on_=true;hour_=hour>=24?0:hour;step(s,write);return true;
}
void Hold::step(const discovery::Sampler& s,const Write& write){
    if(!on_||!write)return;
    const auto now=read(s);if(!now)return;
#ifndef MUTANT_DAYLIGHT_OLD_WORLD
    if(now->at!=at_){was_=now->clock;at_=now->at;}
#endif
    // Only when it moved away: a clock that runs drifts by seconds, and a write each frame would be for nothing.
    if(std::fabs(now->clock.hour-hour_)<0.005f&&now->clock.left==0)return;
    Clock c=was_;c.hour=hour_;c.left=0;c.rate=0;set(write,at_,c);
}
bool Hold::back(const discovery::Sampler& s,const Write& write){
    if(!on_)return false;
    on_=false;const auto now=read(s);
#ifndef MUTANT_DAYLIGHT_WRONG_WORLD
    if(!now||now->at!=at_||!write)return false;   // another world's clock: its own hour stays
#endif
    return set(write,at_,was_);
}
}
