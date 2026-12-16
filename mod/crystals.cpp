#include "crystals.h"
#include "image.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <locale>
#include <sstream>
namespace mod::crystals {
namespace {
constexpr uint64_t UserLimit=0x0000800000000000ULL;
constexpr unsigned Chunk=64;
template<class T> T at(const uint8_t* b,uint64_t o){T v;std::memcpy(&v,b+o,sizeof v);return v;}
std::ostringstream stream(){std::ostringstream o;o.imbue(std::locale::classic());return o;}
bool userPointer(uint64_t p){return p&&p<UserLimit;}
}

std::optional<Kind> classify(uint8_t type){
#ifndef MUTANT_CRYSTALS_TYPES
    if(type<=2)return Kind{type,"placed"};
#else
    if(type<=13)return Kind{unsigned(type%3),"placed"};
#endif
    if(type>=14&&type<=16)return Kind{unsigned(type-14),"fixed"};
    if(type>=17&&type<=19)return Kind{unsigned(type-17),"drop"};
    return std::nullopt;}

Census read(const discovery::Sampler& s,mod::ImageBase base){
    Census c;
    uint64_t m=0,vt=0;
    if(!s.read(base+ManagerRva,&m,8)){c.why="collectible manager slot unreadable";return c;}
    if(!userPointer(m)||m>UserLimit-PickTarget-8){c.why="collectible manager null";return c;}
    if(!s.read(m,&vt,8)){c.why="collectible manager unreadable";return c;}
    if(vt!=base+ManagerVtable){c.why="collectible manager vtable differs";return c;}
    uint64_t target=0;if(!s.read(m+PickTarget,&target,8))target=0;
    // The amount ranges (Vec2 per size), when the config is readable.
    uint64_t config=0;
    if(s.read(m+Config,&config,8)&&userPointer(config)){
        for(unsigned k=0;k<3;++k){std::array<float,2> v{};
            if(s.read(config+ConfigValue+ConfigValueStride*k,v.data(),sizeof v)&&std::isfinite(v[0])&&std::isfinite(v[1]))c.value[k]=v;}}
    const uint64_t table=m+Entries;
    if(target>=table&&target<table+EntrySize*MaxEntries&&(target-table)%EntrySize==0)c.target=int((target-table)/EntrySize);
    std::vector<uint8_t> chunk(size_t(EntrySize)*Chunk);
    auto entry=[&](unsigned i,const uint8_t* e){
        const uint8_t state=e[EntryState];
        if(state==StateFree)return;
        ++c.used;
        if(at<uint64_t>(e,0)!=base+EntryVtable){++c.odd;return;}
        const auto kind=classify(e[EntryType]);
        if(!kind)return;
#ifndef MUTANT_CRYSTALS_GONE
        if(state!=StateInWorld){++c.gone;return;}
#endif
        Crystal x;
        x.index=i;x.type=e[EntryType];x.flags=at<uint32_t>(e,EntryFlags);x.id=at<uint32_t>(e,EntryId);x.slot=at<int16_t>(e,EntrySlot);
        for(int k=0;k<3;++k)x.spot[k]=at<double>(e,EntryPosition+8*k);
        x.target=c.target==int(i);
        if(x.slot>=0&&unsigned(x.slot)<MaxSlots){
            const uint64_t slot=m+Slots+SlotSize*uint64_t(x.slot);
            uint64_t owner=0,weak=0;
            if(s.read(slot+SlotEntry,&owner,8)&&s.read(slot+SlotEntity,&weak,8)
#ifndef MUTANT_CRYSTALS_SLOT_OWNER
               &&owner==table+EntrySize*i
#endif
            ){
                x.realized=true;
                if(weak>EntityWeak&&userPointer(weak)){
                    x.entityRef=true;const uint64_t entity=weak-EntityWeak;uint64_t v=0;
                    if(s.read(entity,&v,8)){
                        x.vtable=v;
#ifndef MUTANT_CRYSTALS_VTABLE
                        if(v==base+CrystalVtable)
#endif
                        {std::array<double,3> p{};
                         if(s.read(entity+EntityPosition,p.data(),sizeof p)&&std::isfinite(p[0])&&std::isfinite(p[1])&&std::isfinite(p[2]))x.body=p;
                         uint32_t st=0;if(s.read(entity+EntityState,&st,4))x.entityState=st;}}}}}
        c.crystals.push_back(x);};
    for(unsigned first=0;first<MaxEntries;first+=Chunk){
        const unsigned n=std::min(Chunk,MaxEntries-first);const uint64_t from=table+EntrySize*first;
        if(s.readOnce(from,chunk.data(),size_t(EntrySize)*n)){for(unsigned k=0;k<n;++k)entry(first+k,chunk.data()+EntrySize*k);continue;}
        for(unsigned k=0;k<n;++k){
            if(s.readOnce(from+EntrySize*k,chunk.data(),EntrySize))entry(first+k,chunk.data());else ++c.unreadable;}
    }
    return c;}

void report(const Census& c,std::optional<double> radius,const std::optional<std::array<double,3>>& porter,mod::ImageBase base,const Log& log){
    if(!c.why.empty()){log("WCARGO row=end crystals unavailable: "+c.why+"\n");return;}
    if(radius&&!porter){log("WCARGO refused: porter unknown\n");return;}
    struct Row { const Crystal* x; std::array<double,3> at; std::optional<double> d; };
    std::vector<Row> rows;
    for(auto& x:c.crystals){
        Row r{&x,x.body?*x.body:x.spot,std::nullopt};
        if(porter){double sum=0;for(int k=0;k<3;++k){const double v=r.at[k]-(*porter)[k];sum+=v*v;}r.d=std::sqrt(sum);}
#ifndef MUTANT_CRYSTALS_RADIUS
        if(radius&&(!r.d||!std::isfinite(*r.d)||*r.d>*radius))continue;
#endif
        rows.push_back(r);}
    if(porter)std::stable_sort(rows.begin(),rows.end(),[](const Row& a,const Row& b){return *a.d<*b.d;});
    static const char* sizes[3]={"S","M","L"};
    unsigned realized=0;for(auto& x:c.crystals)if(x.body)++realized;
    for(auto& r:rows){
        const Crystal& x=*r.x;const auto kind=*classify(x.type);
        auto o=stream();
        o<<"WCARGO row=crystal i="<<x.index<<std::fixed;o.precision(3);
        o<<" at="<<r.at[0]<<","<<r.at[1]<<","<<r.at[2];
        o.precision(1);if(r.d)o<<" d="<<*r.d;
        o<<" size="<<sizes[kind.size]<<" kind="<<kind.kind<<" type="<<unsigned(x.type);
        if(const auto& v=c.value[kind.size]){o.precision(1);o<<" amount="<<(*v)[0]<<".."<<(*v)[1];}
        o<<" slot="<<x.slot;
        if(x.vtable)o<<" vtable=0x"<<std::hex<<(*x.vtable>=base?*x.vtable-base:*x.vtable)<<std::dec<<(*x.vtable==base+CrystalVtable?" entity=crystal":" entity=other");
        else o<<(x.entityRef?" vtable=? entity=?":" vtable=none entity=none");
        if(x.body){o<<" estate="<<x.entityState;
            double sum=0;for(int k=0;k<3;++k){const double v=(*x.body)[k]-x.spot[k];sum+=v*v;}
            if(std::sqrt(sum)>0.5){o.precision(3);o<<" spot="<<x.spot[0]<<","<<x.spot[1]<<","<<x.spot[2];}}
        o<<" target="<<(x.target?1:0)<<std::hex<<" id=0x"<<x.id<<" flags=0x"<<x.flags<<std::dec<<"\n";
        log(o.str());}
    auto o=stream();
    o<<"WCARGO row=end crystals="<<c.crystals.size()<<" shown="<<rows.size()<<" radius=";
    if(radius){o<<std::fixed;o.precision(1);o<<*radius;}else o<<"all";
    o<<" centre=";
    if(porter){o<<std::fixed;o.precision(1);o<<(*porter)[0]<<","<<(*porter)[1]<<","<<(*porter)[2];}else o<<"?";
    o<<" realized="<<realized<<" gone="<<c.gone<<" entries="<<c.used<<" odd="<<c.odd<<" unreadable="<<c.unreadable<<" target=";
    if(c.target>=0)o<<c.target;else o<<"none";
    o<<"\n";log(o.str());}
}
