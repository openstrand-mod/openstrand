#pragma once
// Whoever falls is back at the last checkpoint (a job's `falls`, docs/reference/features/jobs.md): when somebody has fallen, and where he stood firmly last. Header-only and pure.
#include <cmath>
#include <cstdint>
#include <optional>
namespace mod::returns {
constexpr unsigned FallsMin=3,FallsMax=50;                 // metres under the place he stood on last
constexpr uint64_t FirmMs=180;                             // so long on the ground, and he stands
constexpr double NearGround=.45,Slow=2.2;                  // his feet over it, metres; his speed up or down, metres a second
struct Seen { uint64_t now=0;double z=0;std::optional<double> ground;bool counts=true; };   // ground: under him, nullopt none; counts: false while he rides, is held or was just put somewhere
class Falls {
public:
    // True once for each fall: he is `more` metres under the last place he stood on, and not on the ground yet. 0: never.
    bool step(const Seen& s,unsigned more){
        const double dt=last_&&s.now>last_?double(s.now-last_)/1000:0,speed=dt>0?(s.z-z_)/dt:0;const bool jumped=dt>.6;last_=s.now;z_=s.z;
        if(!s.counts||jumped){stands_=false;since_=0;top_.reset();return false;}
        const bool on=s.ground&&std::fabs(s.z-*s.ground)<NearGround&&std::fabs(speed)<Slow;
        if(on){if(!since_)since_=s.now;if(s.now>=since_+FirmMs){stands_=true;top_=s.z;}return false;}
        since_=0;stands_=false;
#ifndef MUTANT_RETURNS_ANY_DROP
        if(!more||!top_||s.z>*top_-double(more))return false;
#else
        if(!more||!top_||s.z>*top_-.5)return false;
#endif
        top_.reset();return true;}
    bool stands() const {return stands_;}                  // firmly, now
private:
    uint64_t last_=0,since_=0;double z_=0;bool stands_=false;std::optional<double> top_;
};
}
