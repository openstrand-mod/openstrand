#include "codepins.h"
#include "image.h"
#include "orderload.h"
#include "gamelayout.h"
#include "worldcargo.h"
#include <cstring>
#include <stdexcept>
namespace mod::orderload {
std::function<bool(const Case&)> nativeCreate(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native order cargo API requires Windows");
#else
    struct Site{uint64_t rva;uint8_t bytes[16];};
    {std::array<uint8_t,16> got{};
     if(!s.read(s.base+0x2c470e0,got.data(),16)||!creatorEntryOk(got,worldcargo::createHook()))throw std::runtime_error("order cargo creation function differs");}
    const Site sites[]={{0x277fca0,{0x48,0x83,0xec,0x40,0x33,0xed,0x48,0x8b,0xd9,0xc5,0xf9,0x57,0xc0,0xc5,0xf8,0x11}},        // record constructor + 0x10
                        {0x34abff0,{0x48,0x8b,0xd1,0x48,0x8b,0x0d,0x86,0x17,0x77,0x04,0x48,0x85,0xc9,0x0f,0x85,0x8d}},        // its name member's release
                        {0x33a3a50,{0x48,0x89,0x5c,0x24,0x20,0x55,0x57,0x41,0x56,0x48,0x83,0xec,0x50,0x48,0x8b,0xe9}}};       // the mission system's own filler (layout reference)
    for(auto& site:sites){uint8_t got[16]{};if(!mod::codepins::read(s,s.base+site.rva,got,16)||std::memcmp(got,site.bytes,16))throw std::runtime_error("order cargo creation function differs");}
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
