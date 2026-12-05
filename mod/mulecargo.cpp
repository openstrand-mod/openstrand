#include "mulecargo.h"
#include <cmath>
#include <set>
namespace mod::mulecargo {
std::string uuid(const std::array<uint8_t,16>& u){
    static constexpr char hex[]="0123456789abcdef";std::string out;
    bool any=false;for(auto b:u){any|=b!=0;out+=hex[b>>4];out+=hex[b&15];}return any?out:std::string();
}
std::vector<Mule> read(const discovery::Sampler& s,const std::vector<enemies::Mule>& actors){
    std::vector<Mule> out;
    for(auto& a:actors){Mule m;m.actor=a;
        // The name hash at +0xc is the one a MULE's cargo record carries at +0xfc (live wc6, ep3-28h). +0xe58 is not the
        // carrier id on the actor the enemy list gives (it read pointer-like values live), so it is kept only when it is
        // plausible, and the name decides when it is not.
        if(!uuid(a.uuid).empty()&&s.read(a.address+0xc,&m.name,4)&&m.name){
            if(!s.read(a.address+0xe58,&m.carrier,4)||m.carrier>=0x1fffff)m.carrier=0;
            // +0xe58 is the MULE's baggage carrier component pointer (8 bytes); a carried record keeps the same pointer at +0x90.
#ifndef MUTANT_MULECARGO_CARRIER_PTR_IGNORED
            if(!s.read(a.address+0xe58,&m.carrierPtr,8))m.carrierPtr=0;
#endif
#ifdef MUTANT_MULECARGO_LOCAL_ID
            m.carrier=a.id;
#endif
            out.push_back(m);}
}
    return out;
}
bool carriedBy(const cargo::Record& r,const Mule& m,const std::vector<Mule>& all){
    // A record a MULE picked up carries the MULE's carrier component pointer at +0x90 and a foreign origin name: when that
    // pointer is one of the MULEs', it decides alone. Otherwise the carrier id, then the saved origin name.
    if(r.carrierSlot){bool known=false;for(auto& o:all)if(o.carrierPtr&&o.carrierPtr==r.carrierSlot)known=true;
        if(known)return m.carrierPtr==r.carrierSlot;}
    return m.carrier?r.carrierId==m.carrier:(r.originName&&r.originName==m.name);
}
void Tracker::annotate(std::vector<cargo::Record>& rs,const std::vector<Mule>& mules,
                       const std::function<bool(const enemies::Mule&)>& authority){
    std::set<uint64_t> present;
    for(auto& r:rs){present.insert(r.slot);const Mule* match=nullptr;unsigned count=0;
        for(auto& m:mules){bool yes=false;
            if(cargo::location(r)==2&&r.carrier==8){
#ifdef MUTANT_MULECARGO_CARRIED_NAME
                yes=r.carrierId==m.carrier;
#else
                yes=carriedBy(r,m,mules);
#endif
            }
            #ifndef MUTANT_MULECARGO_ORIGIN_IGNORED
            else if((r.type==4||r.type==5)&&r.originName)yes=r.originName==m.name;
#endif
#ifndef MUTANT_MULECARGO_DROP_IGNORED
            else if(r.type==16&&cargo::location(r)==1&&enemies::condition(m.actor.state,m.actor.flags)!=enemies::Up){
                double d=0;for(int k=0;k<3;++k)d+=std::pow(r.position[k]-m.actor.position[k],2);yes=d<=9;}
#endif
            if(yes){match=&m;++count;}}
#ifndef MUTANT_MULECARGO_AMBIGUOUS
        if(count!=1)match=nullptr;
#endif
        if(match){if(r.carrier==8&&cargo::location(r)==2)r.position=match->actor.position;r.mule=uuid(match->actor.uuid);r.muleAuthority=authority&&authority(match->actor);seen_[r.slot]=r.mule;}
        else if(auto i=seen_.find(r.slot);i!=seen_.end()){
            r.mule=i->second;for(auto& m:mules)if(uuid(m.actor.uuid)==r.mule)r.muleAuthority=authority&&authority(m.actor);}
    }
    for(auto i=seen_.begin();i!=seen_.end();)if(!present.count(i->first))i=seen_.erase(i);else ++i;
}
}
