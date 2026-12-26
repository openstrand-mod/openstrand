#include "hunts.h"
#include "gamelayout.h"
#include "spawners.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::hunts {
namespace hc=game::HunterCrowd;
codepins::Table pins(){
    // The Xbox build's take and give the same; its send is in line there and also a function of its own (spawners_native.cpp calls it).
    return {{"the hunter area's builder 0x29b9180",game::HunterNative::AreaMake,{0x40,0x57,0x48,0x81,0xec,0xa0,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4}},
        {"the engine's send 0x235c990",spawners::EndNotifySend,{0x4c,0x8b,0xdc,0x53,0x55,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1},{{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x56,0x48,0x83}}}}};}
std::string problems(const discovery::Sampler& s){return codepins::check(s,pins());}
const huntertar::CrowdInfo* mine(const huntertar::HunterSnapshot& h,uint64_t entity){
    if(!entity||h.crowdList!=huntertar::ListRead::Read)return nullptr;
    for(auto& c:h.crowds)if(c.area==entity&&c.complete&&c.classProven&&c.targetIsNoActor&&(c.state==hc::Hunts||c.state==hc::Holds))return &c;
    return nullptr;}
void hold(const discovery::Sampler& s,const huntertar::CrowdInfo& c,const Vec3& at,bool tar,const Api& api){
    uint32_t does=0;if(!s.read(c.comp+hc::Does,&does,4))return;
    if(const uint32_t want=does&~(hc::EndsAlone|hc::SpeaksToPlayer);want!=does)api.poke(c.comp+hc::Does,&want,4);
    const uint8_t state=tar?hc::Holds:hc::Hunts;if(c.state!=state)api.poke(c.comp+hc::State,&state,1);
    api.poke(c.comp+hc::Place,at.data(),24);
    const float wait=1;api.poke(c.comp+hc::PlaceHold,&wait,4);}   // so long it does not choose a place itself
std::vector<uint8_t> encode(const Said& s){
    std::vector<uint8_t> b{1,uint8_t(s.dragged?1:0),s.kind};
    for(double v:s.at){if(!std::isfinite(v)||std::fabs(v)>=2e7)return {};const uint32_t cm=uint32_t(int32_t(std::lround(v*100)));for(int i=0;i<4;++i)b.push_back(uint8_t(cm>>(8*i)));}
    return b;}
std::optional<Said> decode(const std::vector<uint8_t>& b){
    if(b.size()!=SaidBytes||b[0]!=1||b[1]>1||b[2]>hc::KindMax)return std::nullopt;
    Said s;s.dragged=b[1]==1;s.kind=b[2];
    for(int k=0;k<3;++k){uint32_t cm=0;for(int i=0;i<4;++i)cm|=uint32_t(b[size_t(3+4*k+i)])<<(8*i);s.at[size_t(k)]=int32_t(cm)/100.0;}
    return s;}
std::optional<Said> own(const huntertar::HunterSnapshot& h,const Vec3& him){
    if(h.crowdList!=huntertar::ListRead::Read)return std::nullopt;
    for(auto& c:h.crowds)if(c.local&&c.complete&&c.classProven
#ifndef MUTANT_HUNTS_LEAVING_SAID
        &&(c.state==hc::Hunts||c.state==hc::Holds)
#endif
        ){Said s;s.dragged=c.state==hc::Holds;s.kind=c.kind;s.at=s.dragged?him:c.centre;return s;}
    return std::nullopt;}
std::map<uint64_t,Said> Others::due(const Vec3& me,const std::function<bool(uint64_t)>& up,uint64_t now){
    std::vector<std::pair<double,uint64_t>> within;
    for(auto i=heard_.begin();i!=heard_.end();){
#ifndef MUTANT_HUNTS_FOR_EVER
        if(now>i->second.at+SilentMs){i=heard_.erase(i);continue;}
#endif
        const auto& p=i->second.said.at;const double d=std::hypot(p[0]-me[0],p[1]-me[1]);
#ifndef MUTANT_HUNTS_FLICKER
        if(d<=(up(i->first)?HideMetres:ShowMetres))within.push_back({d,i->first});
#else
        if(d<=ShowMetres)within.push_back({d,i->first});
#endif
        ++i;}
    std::sort(within.begin(),within.end());
#ifndef MUTANT_HUNTS_ALL
    if(within.size()>ShowMax)within.resize(ShowMax);
#endif
    std::map<uint64_t,Said> v;for(auto& [d,id]:within)v[id]=heard_[id].said;return v;}
Api native(const discovery::Sampler& s){
#ifdef _WIN32
    if(auto no=problems(s);!no.empty())throw std::runtime_error(no);
    const mod::ImageBase B=s.base;Api a;
    a.make=[B](uint64_t H,const Start& w)->uint64_t{   // under the manager's lock, as the game's own three callers hold it
        auto* lock=reinterpret_cast<PSRWLOCK>(H+game::HunterManager::HuntLock);if(!TryAcquireSRWLockExclusive(lock))return 0;
        Start mine=w;const uint64_t e=reinterpret_cast<uint64_t(*)(uint64_t,Start*)>(B+game::HunterNative::AreaMake)(H,&mine);ReleaseSRWLockExclusive(lock);return e;};
    a.end=[B](uint64_t entity){alignas(16) std::array<uint8_t,0x30> m{};const uint64_t vt=B+spawners::EndNotifyVtable;std::memcpy(m.data(),&vt,8);std::memcpy(m.data()+MessageKind,&EndNotify,4);
        reinterpret_cast<void(*)(uint64_t,void*,uint32_t)>(B+spawners::EndNotifySend)(entity,m.data(),1);};
    a.poke=[](uint64_t at,const void* v,size_t n){std::memcpy(reinterpret_cast<void*>(at),v,n);};
    return a;
#else
    (void)s;throw std::runtime_error("another player's hunt needs the game (Windows)");
#endif
}
}
