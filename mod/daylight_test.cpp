// The time of day held for a job and put back (daylight.h), on a fake clock. Each MUTANT_DAYLIGHT_* build must fail.
#include "daylight.h"
#include "../common/test_support.h"
#include <map>
using namespace mod;
namespace {
struct World {
    std::map<uint64_t,uint8_t> mem;uint64_t module=0x20000000,clock=0x21000000;unsigned writes=0;
    discovery::Sampler s{[this](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto f=mem.find(a+i);if(f==mem.end())return false;static_cast<uint8_t*>(p)[i]=f->second;}return true;},image::Base(0x10000000)};
    template<class T> void put(uint64_t at,T v){for(size_t i=0;i<sizeof v;++i)mem[at+i]=reinterpret_cast<uint8_t*>(&v)[i];}
    template<class T> T get(uint64_t at){T v;for(size_t i=0;i<sizeof v;++i)reinterpret_cast<uint8_t*>(&v)[i]=mem[at+i];return v;}
    World(){put(uint64_t(0x10000000+game::GameModule::Slot),module);put(module+daylight::StateAt,clock);set(clock,12.5f,3);}
    void set(uint64_t at,float hour,int32_t day,float left=0){for(uint64_t i=0;i<daylight::Bytes;++i)mem[at+i]=0;put(at+daylight::HourAt,hour);put(at+daylight::DayAt,day);put(at+daylight::RunsAt,uint8_t(1));put(at+daylight::LeftAt,left);}
    daylight::Write write(){return [this](uint64_t a,const void* p,size_t n){++writes;for(size_t i=0;i<n;++i)mem[a+i]=static_cast<const uint8_t*>(p)[i];return true;};}
    float hour(){return get<float>(clock+daylight::HourAt);} int32_t day(){return get<int32_t>(clock+daylight::DayAt);}
};
}
int main(){
    World w;daylight::Hold h;auto write=w.write();
    CHECK(!h.held()&&!h.back(w.s,write)&&w.writes==0);
    // Night at noon, held against a clock that runs on; the day is not counted on, and it is put back as it was.
    CHECK(h.at(w.s,write,1.0f)&&w.hour()==1.0f&&w.day()==3&&h.held()&&*h.held()==1.0f);
    const auto n=w.writes;h.step(w.s,write);CHECK(w.writes==n);                       // nothing moved: nothing written
    w.put(w.clock+daylight::HourAt,1.02f);h.step(w.s,write);CHECK(w.hour()==1.0f);
    w.put(w.clock+daylight::LeftAt,3600.0f);h.step(w.s,write);CHECK(w.get<float>(w.clock+daylight::LeftAt)==0);   // a change the game has under way
    CHECK(h.at(w.s,write,18.0f)&&w.hour()==18.0f);                                     // another hour: what is kept is still the first
    CHECK(h.back(w.s,write)&&w.hour()==12.5f&&w.day()==3&&!h.held());
    w.put(w.clock+daylight::HourAt,13.0f);h.step(w.s,write);CHECK(w.hour()==13.0f);   // and left alone from then on
    // A load while it is held: the new world's clock is held, and gets its own hour back, not the old world's.
    CHECK(h.at(w.s,write,2.0f));w.clock=0x22000000;w.set(w.clock,7.25f,9);w.put(w.module+daylight::StateAt,w.clock);
    h.step(w.s,write);CHECK(w.hour()==2.0f&&w.day()==9);CHECK(h.back(w.s,write)&&w.hour()==7.25f&&w.day()==9);
    CHECK(h.at(w.s,write,2.0f));w.clock=0x23000000;w.set(w.clock,16.0f,1);w.put(w.module+daylight::StateAt,w.clock);CHECK(!h.back(w.s,write)&&w.hour()==16.0f);
    // What is no clock is not touched, and no hour that is none is taken.
    for(float bad:{-1.0f,24.5f}){CHECK(!h.at(w.s,write,bad));}
    w.put(w.clock+daylight::HourAt,99.0f);const auto m=w.writes;CHECK(!h.at(w.s,write,3.0f)&&w.writes==m);
    w.put(w.module+daylight::StateAt,uint64_t(0));CHECK(!daylight::read(w.s)&&!h.at(w.s,write,3.0f));
    if(failures)return 1;
    std::puts("PASS: the time of day held and put back");return 0;
}
