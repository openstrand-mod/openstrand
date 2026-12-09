#include "titleflow.h"
#include "codepatch.h"
#include "codepins.h"
#include <atomic>
#include <cctype>
#include <stdexcept>
namespace mod::titleflow {
std::optional<Spec> parse(const std::string& s){
    size_t i=0;auto num=[&](uint32_t most)->std::optional<uint32_t>{
        if(i>=s.size()||!std::isdigit((unsigned char)s[i]))return std::nullopt;
        uint64_t v=0;while(i<s.size()&&std::isdigit((unsigned char)s[i])){v=v*10+uint64_t(s[i]-'0');if(v>most)return std::nullopt;++i;}
        return uint32_t(v);};
    while(i<s.size()&&s[i]==' ')++i;
    auto t=num(15);if(!t)return std::nullopt;
    if(i>=s.size()||(s[i]!=' '&&s[i]!=','))return std::nullopt;
    while(i<s.size()&&(s[i]==' '||s[i]==','))++i;
    auto n=num(999);if(!n)return std::nullopt;
    while(i<s.size()&&s[i]==' ')++i;
    if(i!=s.size())return std::nullopt;
    return Spec{*t,*n};
}
bool skipSplash(bool enabled,int state,int next,bool dialogOpen){
#ifndef MUTANT_TITLEFLOW_ENABLED
    if(!enabled)return false;
#endif
    return state==0&&next==1&&!dialogOpen;
}
const codepins::Table& loadPins(){
    static const codepins::Table t={{"title load",LoadRva,{0x40,0x56,0x41,0x54,0x41,0x57,0x48,0x81,0xec,0x90,0x00,0x00,0x00,0x48,0x8b,0x05}}};
    return t;
}
const codepins::Table& roomPins(){
    static const codepins::Table t={{"private room wake",RoomWakeRva,{0x48,0x83,0xec,0x28,0x8b,0xd1,0x48,0x8b,0x0d,-1,-1,-1,-1,0xe8,-1,-1,-1,-1,0x48,0x85,0xc0,0x74,0x1a}}};
    return t;
}
std::string verifyLoad(const discovery::Sampler& s){static codepins::Once once;return once.verify(s,loadPins());}
std::string verifyRoom(const discovery::Sampler& s){static codepins::Once once;return once.verify(s,roomPins());}
#ifdef _WIN32
namespace {
std::atomic<bool> installed{false};std::atomic<unsigned> result{0};
uint64_t imageBase=0;
codepatch::Group splashGroup("skip logos");
void stubSplash(uint64_t self,float dt){
    const auto orig=reinterpret_cast<void(*)(uint64_t,float)>(imageBase+SplashUpdateRva);
    if(result.load()==0){
        uint8_t state=0xff,next=0xff,dialog=1;uint64_t tag=0,menu=0;
        state=*reinterpret_cast<volatile uint8_t*>(self+SplashState);next=*reinterpret_cast<volatile uint8_t*>(self+SplashNext);
        dialog=*reinterpret_cast<volatile uint8_t*>(imageBase+DialogFlagRva);tag=*reinterpret_cast<volatile uint64_t*>(self+SplashEndTag);
        menu=*reinterpret_cast<volatile uint64_t*>(imageBase+MenuSysGlobalRva);
        if(skipSplash(true,state,next,dialog!=0)&&tag&&menu){
            result.store(1);
            reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t)>(imageBase+SetFocusRva)(tag,tag,0);
            reinterpret_cast<void(*)(uint64_t)>(imageBase+PageFinishedRva)(menu);
            return;}
        result.store(2);}
    orig(self,dt);
}
}
bool titleLoad(const discovery::Sampler& s,const Spec& sp){
    if(!verifyLoad(s).empty())return false;
    uint64_t app=0;if(!s.read(s.base+AppGlobalRva,&app,8)||!app)return false;
    reinterpret_cast<void(*)(uint64_t,uint32_t,uint32_t)>(s.base+LoadRva)(app,sp.type,sp.index);return true;
}
bool roomWake(const discovery::Sampler& s,uint32_t id){if(!verifyRoom(s).empty())return false;reinterpret_cast<void(*)(uint32_t)>(s.base+RoomWakeRva)(id);return true;}
std::string installSkipLogos(discovery::Sampler& s){
    if(installed.load())return {};
    uint64_t vt=0;const uint64_t at=s.base+SplashVtableRva+SplashSlot*8;
    if(!s.read(at,&vt,8)||vt!=s.base+SplashUpdateRva)return "the splash page's vtable differs";
    imageBase=s.base;
    std::string why;
    if(!splashGroup.apply({codepatch::slot("splash update",at,reinterpret_cast<uint64_t>(&stubSplash),s.base+SplashUpdateRva)},why))return why;
    installed=true;return {};
}
bool skipLogosInstalled(){return installed.load();}
unsigned skipLogosResult(){return result.load();}
#else
bool titleLoad(const discovery::Sampler&,const Spec&){return false;}
bool roomWake(const discovery::Sampler&,uint32_t){return false;}
std::string installSkipLogos(discovery::Sampler&){return "the splash skip requires the game";}
bool skipLogosInstalled(){return false;}
unsigned skipLogosResult(){return 0;}
#endif
}
