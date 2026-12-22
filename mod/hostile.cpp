#include "hostile.h"
#include "testmode.h"
#include <algorithm>
#include <cmath>
namespace mod::hostile {
std::optional<float> drained(float value,float maximum){
    if(!std::isfinite(value)||!std::isfinite(maximum)||maximum<=0||maximum>1e6f||value<0||value>maximum)return std::nullopt;
#ifndef MUTANT_HOSTILE_FLOOR
    const float floor=FloorShare*maximum;
#else
    const float floor=0;   // the mutant: a shove may empty the gauge
#endif
    if(value<=floor)return std::nullopt;
    return std::max(floor,value-DrainShare*maximum);
}
Effect applyDrain(uint64_t entity,uint64_t status,bool battery,const Read& read,const Writable& writable,const Poke& poke){
    Effect out;uint64_t value=testmode::StaminaValue,maximum=testmode::StaminaMax;
#ifndef MUTANT_HOSTILE_BATTERY_STAMINA
    if(battery){status=0;if(entity&&read)read(entity+testmode::EntityBattery,&status,8);value=testmode::BatteryValue;maximum=testmode::BatteryMax;}
#else
    (void)entity;(void)battery;
#endif
    float full=0;
    if(!status||!read||!writable||!poke||!read(status+value,&out.before,4)||!read(status+maximum,&full,4)){out.refused="no gauge";return out;}
    auto to=drained(out.before,full);if(!to){out.refused="gauge at its floor or unreadable";return out;}
#ifndef MUTANT_HOSTILE_WRITE_UNCHECKED
    if(!writable(status+value,4)){out.refused="gauge not writable";return out;}
#endif
    float want=*to;poke(status+value,&want,4);
#ifndef MUTANT_HOSTILE_READBACK
    if(!read(status+value,&out.after,4)||!std::isfinite(out.after)||out.after>=out.before||out.after<FloorShare*full)out.refused="gauge readback refused";
#else
    read(status+value,&out.after,4);
#endif
    return out;
}
std::optional<uint64_t> target(const std::array<double,3>& here,const std::vector<Rival>& rivals,const std::set<uint64_t>& runners,double reach){
    std::optional<uint64_t> best;double bestD=reach*reach;
    for(auto& r:rivals){
#ifndef MUTANT_HOSTILE_ANYONE
        if(!r.visible||!runners.count(r.id))continue;
#endif
        double d=0;for(int i=0;i<3;++i)d+=(r.at[size_t(i)]-here[size_t(i)])*(r.at[size_t(i)]-here[size_t(i)]);
        if(d<=bestD){bestD=d;best=r.id;}}
    return best;
}
std::string Gate::accept(uint64_t source,uint32_t serial,const Facts& f,uint64_t now){
#ifndef MUTANT_HOSTILE_UNCONSENTED
    if(!f.optedIn)return "hostile mode is off here";
#endif
#ifndef MUTANT_HOSTILE_MODE
    if(!f.hostileRun)return "not in a hostile race";
#endif
    if(!f.running)return "the run is not under way";
    if(!f.team||(serial>>8)!=f.team)return "another convoy";
    if(!f.inWorld)return "not in the world";
    if(f.down)return "down or caught";
#ifndef MUTANT_HOSTILE_SAFE_ZONE
    if(f.safeZone)return "in the start or finish zone";
#endif
#ifndef MUTANT_HOSTILE_ONCE
    for(auto& s:seen_)if(s.first==source&&s.second==serial)return "already landed";
#endif
#ifndef MUTANT_HOSTILE_STUNLOCK
    if(now<immune_)return "shoved a moment ago";
#endif
    seen_.push_back({source,serial});if(seen_.size()>SeenMax)seen_.pop_front();
    immune_=now+ImmuneMs;return {};
}
namespace {
bool ahead(const Standing& r,const Standing& me){
    if(r.out)return false;
    if(r.finished)return !me.finished||r.finishedAt<me.finishedAt;
    return !me.finished&&(r.score>me.score||(r.score==me.score&&r.score&&r.scoreAt&&me.scoreAt&&r.scoreAt<me.scoreAt));   // level: who was there first
}
}
unsigned place(const Standing& me,const std::map<uint64_t,Standing>& rivals){
    unsigned n=1;for(auto& [id,r]:rivals)n+=ahead(r,me)?1:0;return n;
}
unsigned field(const std::map<uint64_t,Standing>& rivals){
    unsigned n=1;for(auto& [id,r]:rivals)n+=r.out?0:1;return n;
}
}
