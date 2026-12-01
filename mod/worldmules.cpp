#include "worldmules.h"
#include <algorithm>
#include <cmath>
#include <map>
namespace mod::worldmules {
uint64_t worldKey(const std::array<uint8_t,16>& uuid){
    // FNV-1a 64 over the 16 bytes, folded to 40 bits (the high half mixed into the low).
    uint64_t h=0xcbf29ce484222325ULL;
    for(uint8_t b:uuid){h^=b;h*=0x100000001b3ULL;}
    h^=h>>40;
    return trapsteer::WorldBit|(h&((uint64_t(1)<<40)-1));
}
uint64_t groupOf(const Vec3& at){
    const auto c=ds::broadcast::steerCell(at);
    return (uint64_t(1)<<62)|(uint64_t(uint32_t(c[0]))<<24^uint64_t(uint32_t(c[1])));
}
std::vector<Pick> select(const std::vector<enemies::Mule>& mules,const std::optional<Vec3>& porter,const std::set<uint64_t>& tracked,bool on,const std::optional<double>& otherM){
    std::vector<Pick> out;
#ifndef MUTANT_WORLDMULES_ALONE
#ifndef MUTANT_WORLDMULES_NO_OTHER_KEEP
    const double near=tracked.empty()?OtherM:OtherKeepM;
#else
    const double near=OtherM;
#endif
    if(!on||!porter||!otherM||!(*otherM<=near))return out;   // alone, or nobody near: every game keeps its own MULEs native
#else
    if(!on||!porter)return out;
    (void)otherM;
#endif
    std::map<uint64_t,int> seen;   // a key twice in one look: neither is followed
    for(const auto& m:mules)++seen[worldKey(m.uuid)];
    for(size_t i=0;i<mules.size();++i){const auto& m=mules[i];
#ifndef MUTANT_WORLDMULES_NO_BODY
        if(m.lod!=2)continue;                    // the actor has no body (far or not realized): nothing to read or animate
#endif
#ifndef MUTANT_WORLDMULES_RIDERS
        if(m.rides)continue;                     // a rider moves with its truck, which has no authority
#endif
        if(m.state==5)continue;                  // removed
        if(!std::isfinite(m.position[0])||!std::isfinite(m.position[1])||!std::isfinite(m.position[2]))continue;
        const uint64_t key=worldKey(m.uuid);
        if(seen[key]!=1)continue;
        const double d=std::sqrt(std::pow(m.position[0]-(*porter)[0],2)+std::pow(m.position[1]-(*porter)[1],2)+std::pow(m.position[2]-(*porter)[2],2));
#ifndef MUTANT_WORLDMULES_NO_KEEP
        const double reach=tracked.count(key)?KeepM:TrackM;
#else
        const double reach=TrackM;
        (void)tracked;
#endif
        if(!(d<=reach))continue;
        out.push_back({key,i,d,groupOf(m.position)});}
    std::sort(out.begin(),out.end(),[](const Pick& a,const Pick& b){return a.metres!=b.metres?a.metres<b.metres:a.key<b.key;});
#ifndef MUTANT_WORLDMULES_NO_CAP
    if(out.size()>MembersMax)out.resize(MembersMax);
#endif
    return out;
}
Release release(const std::vector<Kept>& kept,const std::set<uint64_t>& tracked,const std::vector<enemies::Mule>& look,bool readable,bool all){
    Release r;
    for(const auto& k:kept){
#ifndef MUTANT_WORLDMULES_RELEASE_TRACKED
        if(!all&&tracked.count(k.key))continue;
#else
        if(tracked.count(k.key))continue;
#endif
        if(!k.slept){r.forget.push_back(k.key);continue;}
#ifdef MUTANT_WORLDMULES_FORGET_SLEPT
        if(k.slept){r.forget.push_back(k.key);continue;}   // the mutant: a slept member is dropped, never woken
#endif
        if(!readable){r.keep.push_back(k.key);continue;}
        bool live=false;
        for(const auto& m:look)
#ifndef MUTANT_WORLDMULES_WAKE_ANY
            if(m.address==k.address&&m.id==k.id&&m.uuid==k.uuid)
#else
            if(m.uuid==k.uuid)
#endif
            {live=true;break;}
        (live?r.wake:r.forget).push_back(k.key);}
    return r;
}
}
