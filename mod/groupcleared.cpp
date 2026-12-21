#include "groupcleared.h"
#include "bt_layout.h"
#include "../common/hash.h"
#include "../world/clearedareas.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace mod::groupcleared {
namespace {
bool same(const Sphere& a,const Sphere& b){return std::hypot(double(a[0])-b[0],double(a[1])-b[1])<=SameM;}
bool in(const std::vector<Sphere>& list,const Sphere& s){for(auto& x:list)if(same(x,s))return true;return false;}
}
groupevents::Event encode(const Sphere& s,uint32_t area){
    // Whole metres and the area give a stable 52-bit key: every game's sphere of the same territory is the same event.
    uint64_t h=common::Fnv64ShortBasis;
    auto mix=[&](int64_t n){unsigned char b[8];for(unsigned i=0;i<8;++i)b[i]=uint8_t(uint64_t(n)>>(8*i));h=common::fnv1a64Bytes(b,8,h);};
    mix(area);mix(std::llround(s[0]));mix(std::llround(s[1]));
    return {"cleared",int64_t(h&uint64_t(world::clearedareas::MaxKey)),1,0,
        {double(s[0]),double(s[1]),0.0},{double(s[2]),std::clamp(double(s[3]),0.0,world::clearedareas::MaxSeconds),double(area)}};
}
std::optional<Decoded> decode(const groupevents::Event& e){
#ifndef MUTANT_GROUPCLEARED_PAYLOAD
    if(e.kind!="cleared"||!world::clearedareas::valid(e.key,e.value,e.place,e.data))return std::nullopt;
#endif
    if(e.place.size()!=3||e.data.size()!=3)return std::nullopt;
    Decoded d;d.sphere={float(e.place[0]),float(e.place[1]),float(e.data[0]),float(e.data[1])};d.area=uint32_t(e.data[2])&65535;return d;
}
void Group::hear(const std::vector<groupevents::Answer>& answers,uint64_t now){
    for(auto& a:answers){if(!a.read)continue;serverKnown_=true;on_=a.on;
        for(auto& e:a.events)if(decode(e)){
            auto it=heard_.find(e.key);
            // The same area said again (a later fight in its territory) is news again.
            if(it==heard_.end()){if(heard_.size()<4096)heard_.emplace(e.key,Heard{e,now,false,false,0});}
            else if(double(e.age)+1<double(it->second.event.age)+double(now-it->second.at)/1000.0)it->second=Heard{e,now,false,false,0};}}
}
Step Group::step(const Look& look,uint64_t now,const std::function<bool(const Sphere&)>& add){
    Step out;if(!look.readable||!look.world)return out;
    bool changed=!primed_||look.world!=world_;
#ifdef MUTANT_GROUPCLEARED_LOAD
    changed=!primed_;
#endif
    if(changed){
        // A new world: what its list holds is its own save's, not news. What the others said is written into it again.
        known_=look.spheres;unsaid_.clear();
        for(auto& h:heard_){h.second.done=false;h.second.tries=0;}
        world_=look.world;primed_=true;
#ifdef MUTANT_GROUPCLEARED_START
        known_.clear();
#endif
    }
    if(!look.quiet
#ifdef MUTANT_GROUPCLEARED_QUIET_SAY
        ||true
#endif
    ){
        // What is gone from the list is forgotten (a later fight there is news); what is new and not ours to write is said once.
        std::vector<Sphere> now_;
        for(auto& k:known_)if(in(look.spheres,k))now_.push_back(k);
        for(auto& s:look.spheres)if(!in(now_,s)){
            now_.push_back(s);
            const auto e=encode(s,look.area);
            if(look.area!=65535&&s[2]>0&&s[3]>=LeastSeconds&&decode(e)&&unsaid_.size()<64)unsaid_.push_back(e);}
        known_=std::move(now_);
    }
#ifndef MUTANT_GROUPCLEARED_RULE
    if(!serverKnown_||!on_){if(serverKnown_)unsaid_.clear();return out;}
#endif
    out.say.swap(unsaid_);
    bool writes=look.apply&&!look.quiet&&look.area!=65535;
#ifdef MUTANT_GROUPCLEARED_QUIET_APPLY
    writes=look.apply&&look.area!=65535;
#endif
    if(!writes)return out;
    for(auto& [key,h]:heard_){
        (void)key;if(h.done)continue;auto k=decode(h.event);if(!k)continue;
#ifndef MUTANT_GROUPCLEARED_AREA
        if(k->area!=look.area)continue;
#endif
        // What is left of its seconds: said so many, then the server's age and the time since this game read it.
        double left=k->sphere[3];
#ifndef MUTANT_GROUPCLEARED_ELAPSED
        left-=double(h.event.age)+double(now-h.at)/1000.0;
#endif
#ifndef MUTANT_GROUPCLEARED_EXPIRED
        if(left<LeastSeconds){h.done=true;continue;}
#endif
        k->sphere[3]=float(std::max(left,double(LeastSeconds)));
#ifndef MUTANT_GROUPCLEARED_TWICE
        if(in(known_,k->sphere)||in(look.spheres,k->sphere)){h.done=true;continue;}
#endif
        const bool ok=add(k->sphere);
        if(!ok){
            ++out.refused;++h.tries;
#ifndef MUTANT_GROUPCLEARED_RETRY
            if(h.tries>=MaxTries)h.done=true;   // a list that cannot take it is not asked again and again
            continue;
#endif
        }
        h.done=true;++out.added;
#ifndef MUTANT_GROUPCLEARED_ECHO
        known_.push_back(k->sphere);   // what was written is not said back
#endif
        double d=0;for(size_t i=0;i<2;++i){const double x=look.here[i]-double(k->sphere[i]);d+=x*x;}
        bool recent=h.event.age>=0&&h.event.age<=120&&now-h.at<=uint64_t(120-h.event.age)*1000;
        if(!h.told&&recent&&!h.event.name.empty()&&d<=1000.0*1000.0){out.names.push_back(h.event.name);h.told=true;}
    }
    return out;
}
const char* putText(Put p){
    switch(p){case Put::Done:return "done";case Put::Unreadable:return "the list does not read as a list";case Put::Full:return "no room in the list and no grow call here";
        case Put::GrowFailed:return "the game's array grow gave nothing";case Put::WriteFailed:return "a write was refused";}
    return "unknown";
}
Put append(const Memory& m,uint64_t manager,const Sphere& s){
    namespace C=game::DSCatcherManager;
    int32_t count=0,capacity=0;uint64_t data=0;
    if(!manager||!m.read||!m.write||!m.read(manager+C::ClearedCount,&count,4)||!m.read(manager+C::ClearedCapacity,&capacity,4)||!m.read(manager+C::Cleared,&data,8))return Put::Unreadable;
#ifndef MUTANT_GROUPCLEARED_BOUNDS
    if(count<0||count>=MostSpheres||capacity<0||capacity>100000)return Put::Unreadable;
#endif
#ifndef MUTANT_GROUPCLEARED_NO_ROOM
    if(!data||capacity<=count){
#else
    if(!data){
#endif
        if(!m.grow)return Put::Full;
        data=m.grow(manager+C::ClearedCount,count+1);
        if(!data)return Put::GrowFailed;
        // The grow keeps the entries and sets the capacity: read back, never trust a stale pointer.
        uint64_t again=0;int32_t cap2=0;
#ifndef MUTANT_GROUPCLEARED_READBACK
        if(!m.read(manager+C::Cleared,&again,8)||!m.read(manager+C::ClearedCapacity,&cap2,4)||again!=data||cap2<=count)return Put::GrowFailed;
#else
        (void)again;(void)cap2;
#endif
    }
    if(!m.write(data+16*uint64_t(count),s.data(),16))return Put::WriteFailed;
    const int32_t next=count+1;
    if(!m.write(manager+C::ClearedCount,&next,4))return Put::WriteFailed;   // the entry first, then the count, as the game does
    return Put::Done;
}
}
