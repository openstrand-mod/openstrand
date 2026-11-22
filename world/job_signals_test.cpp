#include "job_signals.h"
#include <cstdio>
using namespace world::job_signals;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"job signals oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
int main(){
    Membership a,b;constexpr uint64_t t=10000;constexpr uint32_t digest=123,team=456;
    CHECK(a.take(Join,digest,team,t));CHECK(b.take(Join,digest,team,t));
    CHECK(!a.take(Event,digest,team,t+249));CHECK(a.take(Event,digest,team,t+250));
    CHECK(receives(Event,digest,team,b,false,false,true,true,t+250)); // a convoy can be across the map
    CHECK(!receives(Join,digest,team,b,false,false,true,true,t+250));
    CHECK(!receives(Event,digest+1,team,b,false,false,true,true,t+250));
    CHECK(!receives(Event,digest,team+1,b,false,false,true,true,t+250));
    CHECK(!receives(Event,digest,team,b,false,false,false,true,t+250));
    CHECK(!receives(Event,digest,team,b,false,false,true,false,t+250));
    CHECK(!receives(Event,digest,team,b,false,false,true,true,t+MemberMs+1));
    Membership none;CHECK(receives(Join,digest,0,none,true,true,true,true,t));
    CHECK(!receives(Join,digest,0,none,true,false,true,true,t));
    CHECK(b.take(Leave,digest,team,t+500));CHECK(!receives(Event,digest,team,b,false,false,true,true,t+750));
    Membership limit;for(size_t i=0;i<PerMinute;++i)CHECK(limit.take(Event,digest,team,t+i*EveryMs));
    CHECK(!limit.take(Event,digest,team,t+PerMinute*EveryMs));CHECK(limit.take(Event,digest,team,t+WindowMs));
    return failures?1:0;
}
