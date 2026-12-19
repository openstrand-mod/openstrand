#include "codepins.h"
#include "image.h"
#include "orderload.h"
#include "gamelayout.h"
#include "worldcargo.h"
#include <cstring>
#include <stdexcept>
namespace mod::orderload {
// The record constructor (its first bytes, the pinned check was at +0x10 of it), the name member's release (the Xbox build's is
// a wrapper that tests its user global first: the record's name member in rcx there too) and the mission system's own filler
// (layout reference): each at its Xbox place with its Xbox bytes (0x27e8060, 0x3aaf760, 0x3948080).
namespace {
const codepins::Table Sites={
    {"order cargo record constructor",0x277fc90,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57},{{"xbox",{0x45,0x33,0xc0,0x48,0x8b,0xd1,0x4c,0x89,0x01,0x4c,0x89,0x41,0x08,0x4c,0x89,0x41,0x10}}}},
    {"order cargo name release",0x34abff0,{0x48,0x8b,0xd1,0x48,0x8b,0x0d,0x86,0x17,0x77,0x04,0x48,0x85,0xc9,0x0f,0x85,0x8d},{{"xbox",{0x48,0x83,0x3d,-1,-1,-1,-1,0x00,0x74,0x08,0x48,0x8b,0xd1,0xe9,-1,-1,-1,-1}}}},
    {"order cargo filler",0x33a3a50,{0x48,0x89,0x5c,0x24,0x20,0x55,0x57,0x41,0x56,0x48,0x83,0xec,0x50,0x48,0x8b,0xe9},{{"xbox",{0x40,0x53,0x57,0x41,0x56,0x48,0x83,0xec,0x50,0x48,0x8b,0xda,0x49,0x8b,0xf8,0x48,0x8b,0xd1}}}}};
const std::array<uint8_t,16> Pinned=CreatorBytes;
}
const codepins::Table& sites(){return Sites;}
std::string sitesWhy(const discovery::Sampler& s){
    for(const auto& p:Sites)if(auto why=codepins::compare(s,p);!why.empty())return why;
    return {};
}
const std::array<uint8_t,16>& creatorOriginal(const discovery::Sampler& s){
#ifndef MUTANT_ORDERLOAD_XBOX_BYTES
    return codepins::buildName(s)=="xbox"?CreatorBytesXbox:Pinned;
#else
    (void)s;return Pinned;
#endif
}
std::function<bool(const Case&)> nativeCreate(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native order cargo API requires Windows");
#else
    {std::array<uint8_t,16> got{};
     if(!s.read(s.base+0x2c470e0,got.data(),16)||!creatorEntryOk(got,worldcargo::createHook(),creatorOriginal(s)))throw std::runtime_error("order cargo creation function differs");}
    if(!sitesWhy(s).empty())throw std::runtime_error("order cargo creation function differs");
    const mod::ImageBase base=s.base;auto* sp=&s;
    return [base,sp](const Case& c)->bool{
        uint64_t manager=0;if(!sp->read(base+game::DSBaggage2Manager::Slot,&manager,8)||!manager)return false;
        alignas(16) uint8_t record[0x118]{};
        reinterpret_cast<void*(*)(void*)>(base+0x277fc90)(record);
        auto put=[&](size_t at,const void* v,size_t n){std::memcpy(record+at,v,n);};
        uint64_t key=handle(c.tag.mission,c.tag.unit),mission=c.tag.mission;
        put(0,c.position.data(),24);put(0x18,c.rotation.data(),36);
        put(0x40,&key,8);put(0x48,&c.tag.item,4);record[0x4c]=c.tag.type;put(0x50,&mission,8);put(0x64,&c.name,4);
        record[0x6e]=1;                                              // into the manager's list of order cargo
        record[0x72]=c.tag.unit;record[0x75]=(c.tag.flags&FlagStory)?1:0;record[0x76]=(c.tag.flags&FlagStandard)?1:0;
        record[0x7a]=(c.tag.flags&FlagResourceA)?1:0;record[0x80]=(c.tag.flags&FlagResourceB)?1:0;record[0xc0]=0x13;
        if(c.tag.life[0]>=1){int32_t v=int32_t(c.tag.life[0]);put(0x110,&v,4);}
        if(c.tag.life[1]>=0)put(0x114,&c.tag.life[1],4);
        uint64_t made=reinterpret_cast<uint64_t(*)(uint64_t,void*)>(base+0x2c470e0)(manager,record);
        reinterpret_cast<void(*)(void*)>(base+0x34abff0)(record+0xc8);
        return made!=0;};
#endif
}
}
