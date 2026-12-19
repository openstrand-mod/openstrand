#include "structure_social.h"
#include "codepins.h"
#include "image.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::structure_social {
bool patchHistory(mod::ImageBase base,const Read& read,const Write& write){
    const std::array<uint8_t,10> before={0x69,0x88,0xd8,0,0,0,0xe8,3,0,0};
    const std::array<uint8_t,10> after={0xb9,0xb8,0x0b,0,0,0x90,0x90,0x90,0x90,0x90};
    std::array<uint8_t,10> got{};
#ifndef MUTANT_SOCIAL_CODE
    if(!read(base+HistoryPace,got.data(),got.size())||got!=before)return false;
#else
    (void)read;(void)before;(void)got;
#endif
#ifdef MUTANT_SOCIAL_PACE
    return true;
#else
    if(write(base+HistoryPace,after.data(),after.size()))return true;
    // A write that stopped part way would leave a broken instruction: put the game's bytes back.
#ifndef MUTANT_SOCIAL_HALF
    write(base+HistoryPace,before.data(),before.size());
#endif
    return false;
#endif
}
bool apply(const discovery::Sampler& s,const own_strand::Structure& st,const Metadata& m,const Calls& calls,Memo* memo){
    if(!st.record.object||st.online.empty()||m.creator.empty()||m.creator.size()>64||m.creator.find('\0')!=std::string::npos||m.name.size()>128||m.name.find('\0')!=std::string::npos||m.likes<0||m.likes>999999999)return false;
    const uint64_t o=st.record.object;uint8_t state=0,owner=0;uint32_t id=0,creator=0,chars=0;uint64_t str=0;
    if(!s.read(o+0x30,&id,4)||!s.read(o+0x36,&state,1)||!s.read(o+0xb2,&owner,1)||!s.read(o+0xb4,&creator,4)||!s.read(o+0xb8,&str,8))return false;
#ifndef MUTANT_SOCIAL_OWN
    if(owner!=own_strand::Net)return false;
#endif
    if(id!=st.record.id||(state!=1&&state!=2)||!str||!s.read(str-8,&chars,4)||chars!=st.online.size())return false;
    std::string online(chars,'\0');if(!s.read(str,online.data(),chars))return false;
#ifndef MUTANT_SOCIAL_ID
    if(online!=st.online)return false;
#endif
    uint32_t keyNow=0;if(!s.read(o+0x3c,&keyNow,4))return false;
    if(memo){auto d=memo->find(st.online);
#ifndef MUTANT_SOCIAL_STALE
        const bool sameLikes=d!=memo->end()&&d->second.social.likes==m.likes;
#else
        const bool sameLikes=true;
#endif
#ifndef MUTANT_SOCIAL_REPEAT
        if(d!=memo->end()&&d->second.object==o&&d->second.creator==creator&&d->second.key==keyNow&&keyNow&&
           d->second.social.creator==m.creator&&d->second.social.name==m.name&&sameLikes)return true;
#endif
    }
    uint32_t user=calls.user(m.creator,m.name);if(!user)return false;
    // User 1 is always the local porter, never the builder of a Net copy (including collections handed back).
    if(user==own_strand::Self){calls.release(user);return false;}
    bool bound=true;
#ifndef MUTANT_SOCIAL_BIND
    uint32_t key=0;
    bound=s.read(o+0x3c,&key,4)&&(creator==user&&key?true:calls.bind(o,user));
#endif
    calls.release(user);
    if(!bound)return false;
#ifndef MUTANT_SOCIAL_LIKES
    if(!calls.likes(o,uint32_t(m.likes)))return false;
#endif
    if(memo){Done d;d.object=o;d.social=m;
        if(!s.read(o+0xb4,&d.creator,4)||!s.read(o+0x3c,&d.key,4))return true;   // applied; just not remembered
        if(memo->size()>=MemoMax&&!memo->count(st.online))memo->clear();
        (*memo)[st.online]=std::move(d);}
    return true;
}
// The game's functions the calls go through (their first bytes): the user lookup, the user record lookup, the user id
// assign and release, the structure's like binding, the likes registry's total, and the engine strings. The Xbox app's
// build (another compile; docs/design/xbox.md) has its own first bytes for the release (the wrapper 0x3aaf760 there), the
// binding and the total (it reads the likes registry global itself: the registry the mod passes is not read).
const codepins::Table& pins(){
    static const codepins::Table t={
        {"user lookup",0x34b0100,{0x40,0x53,0x55,0x56,0x57,0x48,0x83,0xec,0x48,0x48,0x8b,0x05}},
        {"user record",0x34ad380,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x20}},
        {"user assign",0x34ac430,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b}},
        {"user release",0x34abff0,{0x48,0x8b,0xd1,0x48,0x8b,0x0d,0x86,0x17,0x77,0x04,0x48,0x85},
         {{"xbox",{0x48,0x83,0x3d,-1,-1,-1,-1,0x00,0x74,0x08,0x48,0x8b}}}},
        {"like binding",0x2c48730,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x81,0xec,0xa0,0x00,0x00},
         {{"xbox",{0x40,0x56,0x57,0x48,0x81,0xec,0xa8,0x00,0x00,0x00,0x48,0x8b}}}},
        {"like total",0x2e157a0,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89},
         {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89}}}},
        {"string from text",0x190aa00,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0xc7,0x01}},
        {"string release",0x190ad20,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x19,0x48,0x8d,0x05}},
        {"string assign",0x190adf0,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48}}};
    return t;
}
// A user record's state byte (5: resolved, its name at +0x18): +0x2e in the pinned build, +0x36 in the Xbox build (its
// record is 8 bytes longer before it: the name getter 0x3aaabf0 reads +0x36/+0x35 where 0x34ad870 reads +0x2e/+0x2d, and
// the lookup response 0x3ab11f0 stores 5 at +0x36 after the name at +0x18).
uint64_t userStateAt(const discovery::Sampler& s){
#ifndef MUTANT_SOCIAL_XBOX_STATE
    if(codepins::buildName(s)=="xbox")return 0x36;
#else
    (void)s;
#endif
    return 0x2e;
}
Calls nativeCalls(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("structure social API requires Windows");
#else
    if(auto why=codepins::check(s,pins());!why.empty())throw std::runtime_error("structure social function differs: "+why);
    const uint64_t stateAt=userStateAt(s);
    const mod::ImageBase base=s.base;auto* sp=&s;
    auto drop=reinterpret_cast<void(*)(uint32_t*)>(base+0x34abff0);
    Calls c;
    c.user=[base,sp,stateAt](const std::string& creator,const std::string& name){
        uint64_t manager=0;if(!sp->read(base+0x7c1d780,&manager,8)||!manager)return uint32_t(0);
        uint64_t text=0;reinterpret_cast<void(*)(void*,const char*)>(base+0x190aa00)(&text,creator.c_str());
        uint32_t user=0;reinterpret_cast<void(*)(uint64_t,uint32_t*,uint64_t*)>(base+0x34b0100)(manager,&user,&text);
        reinterpret_cast<void(*)(void*)>(base+0x190ad20)(&text);
        if(user<=1||name.empty())return user;
        // The lookup response also writes the user's +0x18 engine string and state 5 (resolved); the getter at
        // 0x34ad870 returns that string for states 5..9. Hold the manager's own lock while publishing the name.
        auto* lock=reinterpret_cast<CRITICAL_SECTION*>(manager+0x38);EnterCriticalSection(lock);
        uint64_t fallback=0;uint64_t record=reinterpret_cast<uint64_t(*)(uint64_t,uint32_t*,uint64_t*)>(base+0x34ad380)(manager,&user,&fallback);
        if(record&&record!=reinterpret_cast<uint64_t>(&fallback)){
            uint64_t label=0;reinterpret_cast<void(*)(void*,const char*)>(base+0x190aa00)(&label,name.c_str());
            reinterpret_cast<void(*)(void*,void*)>(base+0x190adf0)(reinterpret_cast<void*>(record+0x18),&label);
            reinterpret_cast<void(*)(void*)>(base+0x190ad20)(&label);
            *reinterpret_cast<uint8_t*>(record+stateAt)=5;
        }
        LeaveCriticalSection(lock);return user;
    };
    c.release=[drop](uint32_t user){drop(&user);};
    c.bind=[base,sp](uint64_t object,uint32_t user){
        uint64_t likes=0;if(!sp->read(base+0x7bf83b0,&likes,8)||!likes)return false;
        reinterpret_cast<void(*)(void*,uint32_t*)>(base+0x34ac430)(reinterpret_cast<void*>(object+0xb4),&user);
        return reinterpret_cast<uint32_t(*)(uint64_t)>(base+0x2c48730)(object)!=0;
    };
    c.likes=[base,sp](uint64_t object,uint32_t total){
        uint64_t likes=0;uint32_t key=0;
        if(!sp->read(base+0x7bf83b0,&likes,8)||!likes||!sp->read(object+0x3c,&key,4)||!key)return false;
        reinterpret_cast<void(*)(uint64_t,uint32_t,uint32_t)>(base+0x2e157a0)(likes,key,total);return true;
    };
    return c;
#endif
}
}
