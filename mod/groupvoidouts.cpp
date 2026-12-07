#include "groupvoidouts.h"
#include "../common/hash.h"
#include "../world/voidouts.h"
#include <algorithm>
#include <cmath>
namespace mod::groupvoidouts {
groupevents::Event encode(const voidout::Crater& k){
    // Coordinates in centimetres and area give a stable 52-bit key across reloads.
    uint64_t h=common::Fnv64ShortBasis;
    auto mix=[&](int64_t n){unsigned char b[8];for(unsigned i=0;i<8;++i)b[i]=uint8_t(uint64_t(n)>>(8*i));h=common::fnv1a64Bytes(b,8,h);};
    mix(k.area);for(double x:k.position)mix(std::llround(x*100));
    return {"voidout",int64_t(h&uint64_t(world::voidouts::MaxKey)),1,0,
        {k.position.begin(),k.position.end()},{double(k.radius),std::remainder(double(k.yaw),2*3.14159265358979323846),double(k.area|(uint32_t(k.disabled)<<16))}};
}
std::optional<voidout::Crater> decode(const groupevents::Event& e){
#ifndef MUTANT_GROUPVOIDOUTS_PAYLOAD
    if(e.kind!="voidout"||!world::voidouts::valid(e.key,e.value,e.place,e.data))return std::nullopt;
#endif
    if(e.place.size()!=3||e.data.size()!=3)return std::nullopt;
    voidout::Crater k;std::copy(e.place.begin(),e.place.end(),k.position.begin());
    k.radius=float(e.data[0]);k.yaw=float(e.data[1]);k.area=uint32_t(e.data[2])&65535;k.disabled=(uint32_t(e.data[2])>>16)!=0;return k;
}
void Group::hear(const std::vector<groupevents::Answer>& answers,uint64_t now){
    for(auto& a:answers){if(!a.read)continue;known_=true;on_=a.on;
        for(auto& e:a.events)if(decode(e)){
            auto it=heard_.find(e.key);
            if(it==heard_.end()&&heard_.size()<20000)heard_.emplace(e.key,Heard{e,now,false,false});}}
}
Step Group::step(const voidout::Table& table,uint64_t world,uint32_t area,const std::array<double,3>& here,uint64_t now,
                 const std::function<uint32_t(const voidout::Crater&)>& add){
    Step out;if(!table.readable||!world)return out;
    bool changed=!primed_||world!=world_||table.counter<counter_;
#ifdef MUTANT_GROUPVOIDOUTS_LOAD
    changed=!primed_;
#endif
    if(changed){
        observe_=voidout::Sync{};queued_.clear();unsaid_.clear();
        for(auto& h:heard_){h.second.done=false;
#ifdef MUTANT_GROUPVOIDOUTS_NOTICE_AGAIN
            h.second.told=false;
#endif
        }
        world_=world;primed_=true;
    }
    counter_=table.counter;
    for(auto& k:observe_.observe(table)){auto e=mod::groupvoidouts::encode(k);if(decode(e)&&unsaid_.size()<512)unsaid_.push_back(e);}
#ifndef MUTANT_GROUPVOIDOUTS_RULE
    if(!known_||!on_){if(known_)unsaid_.clear();return out;}
#endif
    out.say.swap(unsaid_);
    auto view=table;view.craters.insert(view.craters.end(),queued_.begin(),queued_.end());
    for(auto& [key,h]:heard_){
        (void)key;if(h.done)continue;auto k=decode(h.event);if(!k)continue;
#ifndef MUTANT_GROUPVOIDOUTS_AREA
        if(area==65535||k->area!=area)continue;
#endif
        voidout::Table same=view;same.craters.clear();for(auto& c:view.craters)if(c.area==k->area)same.craters.push_back(c);
#ifndef MUTANT_GROUPVOIDOUTS_TWICE
        if(!voidout::Sync::wanted(same,*k)){h.done=true;continue;}
#endif
        const uint32_t id=add(*k);
#ifndef MUTANT_GROUPVOIDOUTS_RETRY
        if(!id)continue;
#endif
        h.done=true;++out.added;k->id=id;queued_.push_back(*k);view.craters.push_back(*k);
#ifndef MUTANT_GROUPVOIDOUTS_ECHO
        observe_.applied(id);
#endif
        double distance=0;for(size_t i=0;i<3;++i){const double d=here[i]-k->position[i];distance+=d*d;}
        bool recent=h.event.age>=0&&h.event.age<=120&&now-h.at<=uint64_t(120-h.event.age)*1000;
#ifdef MUTANT_GROUPVOIDOUTS_STALE
        recent=true;
#endif
        if(!h.told&&recent&&!h.event.name.empty()
#ifndef MUTANT_GROUPVOIDOUTS_NEAR
            &&distance<=1000*1000
#endif
        ){out.names.push_back(h.event.name);h.told=true;}
    }
    return out;
}
}
