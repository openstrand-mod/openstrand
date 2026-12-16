#include "groupwear.h"
#include "image.h"
#include "fast_timers.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <stdexcept>
namespace mod::groupwear {
float threshold(float most){return std::max(Least,Share*most);}
void Wear::take(const std::vector<groupevents::Answer>& reads,uint64_t now,Counters& n){
    for(auto& a:reads){
        if(a.full)heard_.clear();
        for(auto& e:a.events){
            if(e.kind!="wear"||e.data.size()!=2||!e.key||!std::isfinite(e.data[0]))continue;
            heard_[e.key]=Heard{float(e.data[0]),now,false};++n.heard;}}
}
static std::string number(float v){std::ostringstream o;o<<v;return o.str();}
Step Wear::step(const std::vector<groupsupply::Structure>& all,const std::array<double,3>* porter,bool ready,const Api& api,uint64_t now,Counters& n){
    Step out;
    const auto& t=mod::activeTimers();
    const uint64_t refresh=refresh_==RefreshMs?t.groupWearRefreshMs:refresh_;
    for(auto it=heard_.begin();it!=heard_.end();){if(now-it->second.at>HeardMs)it=heard_.erase(it);else ++it;}
    for(auto& s:all){
        if(!s.key||!s.built||!s.object||s.type==groupsupply::PaverType||!std::isfinite(s.durability))continue;
        // A rise here is a repair (timefall only lowers): a lower durability heard now is older than it.
        auto seen=seen_.find(s.key);
#ifndef MUTANT_GROUPWEAR_GRACE
        if(seen!=seen_.end()&&s.durability>seen->second+Least)grace_[s.key]=now+t.groupWearGraceMs;
#endif
        seen_[s.key]=s.durability;
        if(!porter)continue;
        const double dx=s.position[0]-(*porter)[0],dy=s.position[1]-(*porter)[1],dz=s.position[2]-(*porter)[2];
#ifndef MUTANT_GROUPWEAR_NEAR
        if(dx*dx+dy*dy+dz*dz>NearMetres*NearMetres)continue;
#else
        (void)dx;(void)dy;(void)dz;
#endif
#ifndef MUTANT_GROUPWEAR_READY
        if(!ready)continue;
#else
        (void)ready;
#endif
        const auto most=api.most(s.object);if(!most||!std::isfinite(*most)||*most<=0)continue;   // it does not wear
        const float least=threshold(*most);
        // Say: when it changed by the threshold since last said, else every refresh_ (the server forgets a quiet game).
        auto said=said_.find(s.key);
        if(out.say.size()<SayPerLook&&(said==said_.end()||std::fabs(said->second.durability-s.durability)>=least||now-said->second.at>=refresh)){
            groupevents::Event e;e.kind="wear";e.key=s.key;e.data={double(s.durability),s.owner==1?1.0:0.0};
            out.say.push_back(e);said_[s.key]=Said{s.durability,now};++n.said;}
        // Follow: the durability the server hands for it, once per hearing, on another player's structure.
        auto h=heard_.find(s.key);if(h==heard_.end()||h->second.done)continue;
        h->second.done=true;
#ifndef MUTANT_GROUPWEAR_OWNER
        if(s.owner==1)continue;   // his own: the others follow his
#endif
#ifndef MUTANT_GROUPWEAR_CLAMP
        const float to=std::min(*most,std::max(Floor,h->second.durability));
#else
        const float to=h->second.durability;
#endif
#ifndef MUTANT_GROUPWEAR_THRESHOLD
        if(std::fabs(to-s.durability)<=least)continue;
#else
        if(to==s.durability)continue;
#endif
        auto g=grace_.find(s.key);
        if(to<s.durability&&g!=grace_.end()&&now<g->second){++n.held;
            out.notes.push_back("WEAR "+std::to_string(s.key)+" repaired here lately: "+number(to)+" not followed (here "+number(s.durability)+")\n");continue;}
        if(!api.set(s.object,to))continue;
        ++n.set;seen_[s.key]=to;
        out.notes.push_back("WEAR "+std::to_string(s.key)+" durability "+number(s.durability)+" -> "+number(to)+" (of "+number(*most)+"), as the game followed says\n");}
    for(auto it=grace_.begin();it!=grace_.end();){if(now>=it->second)it=grace_.erase(it);else ++it;}
    return out;
}
Api nativeApi(const discovery::Sampler& s,std::function<bool(uint64_t,const void*,size_t)> write){
#ifdef _WIN32
    // The structure's repair method (groupsupply.h): a construction object has it in its table's slot +0x140.
    const uint64_t repairMethod=s.base+0x2ca2d30;
    {const uint8_t want[]={0x48,0x83,0xec,0x48,0x8b,0x81,0x84,0x00,0x00,0x00,0xba,0x01,0x00,0x00,0x00,0x4c,0x8b,0x81,0x90,0x00};uint8_t got[sizeof want]{};
     if(!s.read(repairMethod,got,sizeof got)||!std::equal(std::begin(want),std::end(want),got))throw std::runtime_error("structure repair method differs");}
    auto construction=[&s,repairMethod](uint64_t object){
        uint64_t table=0,config=0,slot=0;
        return object&&s.read(object,&table,8)&&table>=s.base&&s.read(object+groupsupply::ConfigAt,&config,8)&&config&&s.read(table+0x140,&slot,8)&&slot==repairMethod;};
    Api api;
    api.most=[&s,construction](uint64_t object)->std::optional<float>{
        uint64_t config=0;uint32_t level=0;float most=0;
        if(!construction(object)||!s.read(object+groupsupply::ConfigAt,&config,8)||!config||!s.read(object+groupsupply::LevelAt,&level,4))return std::nullopt;
        const uint32_t i=std::min<uint32_t>(std::max<uint32_t>(level,1)-1,4);
        if(!s.read(config+groupsupply::MaxDurabilityAt+4*i,&most,4)||!std::isfinite(most)||most<=0)return std::nullopt;
        return most;};
    api.set=[&s,construction,write](uint64_t object,float durability){
        float now=0;
        if(!std::isfinite(durability)||durability<0||!construction(object)||!s.read(object+groupsupply::DurabilityAt,&now,4)||!std::isfinite(now))return false;
        return write(object+groupsupply::DurabilityAt,&durability,4);};
    return api;
#else
    (void)s;(void)write;throw std::runtime_error("structure wear needs the game");
#endif
}
Api sandboxApi(groupsupply::Sandbox& b){
    Api a;
    a.most=[&b](uint64_t object)->std::optional<float>{for(auto& s:b.read())if(s.object==object)if(auto* t=b.find(s.key))return t->maxDurability;return std::nullopt;};
    a.set=[&b](uint64_t object,float durability){for(auto& s:b.read())if(s.object==object)return b.wear(s.key,durability);return false;};
    return a;
}
}
