#include "weather.h"
#include "image.h"
#include "codepins.h"
#include <cmath>
#include <stdexcept>
#include <vector>
namespace mod::weather {
#ifdef _WIN32
namespace {
void require(bool ok,const char* m){if(!ok)throw std::runtime_error(m);}
bool q(const discovery::Sampler& s,uint64_t a,uint64_t& v){return s.read(a,&v,8);}
}
#endif
CoreArgs coreArgs(Mode m){
    if(m==Mode::Rain)return {-1.f,2,true};
    if(m==Mode::Storm)return {-2.f,2,true};   // the rain wrapper's call (0x2e14f60: target, type, owner, detach on the stack), as wet as the map goes
#ifndef MUTANT_WEATHER_CLEAR_AS_RAIN
    if(m==Mode::Clear)return {1.f,0,true};
#else
    if(m==Mode::Clear)return {-1.f,2,true};
#endif
    return {};
}
const codepins::Table& pinTable(const std::string& build){
    // (W, const double* position, float radius, float lifetime, void* owner, bool detach): rain target -1 type 2 /
    // clear target +1 type 0, both into the core under W's lock.
    static const codepins::Table wrappers={
        {"weather rain",RainFn,{0x48,0x83,0xec,0x48,0x0f,0xb6,0x44,0x24,0x78,0xc5,0xfa,0x10,0x05,0x97,0xa3,0xd7,0x00,0x88,0x44,0x24,0x38,0x48,0x8b,0x44,0x24,0x70,0x48,0x89,0x44,0x24,0x30,0xc6},
         {{"xbox",{0x48,0x83,0xec,0x48,0x48,0x8b,0x44,0x24,0x70,0xc5,0xfa,0x10,0x05,-1,-1,-1,-1,0xc6,0x44,0x24,0x38,0x00,0x48,0x89,0x44,0x24,0x30,0xc6,0x44,0x24,0x28,0x02}}}},
        {"weather clear",ClearFn,{0x48,0x83,0xec,0x48,0x0f,0xb6,0x44,0x24,0x78,0xc5,0xfa,0x10,0x05,0xe3,0x2f,0xd7,0x00,0x88,0x44,0x24,0x38,0x48,0x8b,0x44,0x24,0x70,0x48,0x89,0x44,0x24,0x30,0xc6},
         {{"xbox",{0x48,0x83,0xec,0x48,0x48,0x8b,0x44,0x24,0x70,0xc5,0xfa,0x10,0x05,-1,-1,-1,-1,0x48,0x8b,0x0d,-1,-1,-1,-1,0xc6,0x44,0x24,0x38,0x01,0x48,0x89,0x44}}}}};
    // The Xbox app's core: the same body (its position's third axis, unused in both, is not read).
    static const codepins::Table core={
        {"weather core",Core,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x81,0xec,0x80,0x00,0x00,0x00,0x48,0x8d,0x99,0xa8,0x69,0x00},
         {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x81,0xec,0x80,0x00,0x00,0x00,0xc5,0xf8,0x29,0x74,0x24,0x70}}}}};
#ifndef MUTANT_WEATHER_XBOX_WRAPPERS
    return build=="xbox"?core:wrappers;
#else
    (void)build;(void)core;return wrappers;
#endif
}
void influence(const discovery::Sampler& s,Mode m,uint64_t w,const double* position,float radius,float lifetime,void* owner){
    using InfluenceFn=void(*)(uint64_t,const double*,float,float,void*,bool);
    using CoreFn=void(*)(uint64_t,const double*,float,float,float,uint8_t,void*,bool);
    const auto a=coreArgs(m);if(!a.ok)return;
    if(m==Mode::Storm||pinTable(codepins::buildName(s)).size()==1)
        reinterpret_cast<CoreFn>(s.base+Core)(w,position,radius,lifetime,a.target,a.type,owner,false);
    else reinterpret_cast<InfluenceFn>(s.base+(m==Mode::Rain?RainFn:ClearFn))(w,position,radius,lifetime,owner,false);
}
Api nativeApi(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native weather API requires Windows");
#else
    const auto& entries=pinTable(codepins::buildName(s));
    static codepins::Once checked;checked.require(s,entries,"weather functions");
    static char owners[16];   // the identity keys of the mod's influences; non-null, so the game's save writer skips them
    const uint64_t slot=s.base+Slot;auto* sp=&s;
    Api api;
    api.influence=[slot,sp](Mode m,const std::array<double,3>& at,float radius,float lifetime,unsigned which){
        if(which>=16)return false;
        uint64_t w=0;if(!q(*sp,slot,w)||!w||m==Mode::None)return false;
        for(double x:at)if(!std::isfinite(x))return false;
        alignas(16) double position[4]={at[0],at[1],at[2],0};
        influence(*sp,m,w,position,radius,lifetime,&owners[which]);return true;};
    return api;
#endif
}
}
