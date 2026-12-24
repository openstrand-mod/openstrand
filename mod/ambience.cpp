#include "ambience.h"
#include "detour.h"
#include "wrapguard.h"
#include <atomic>
#include <cmath>
#include <cstring>
namespace mod::ambience {
void take(const uint8_t* state,float (&was)[Floats]){size_t n=0;for(auto& f:Fields){std::memcpy(was+n,state+f.at,size_t(f.count)*4);n+=f.count;}}
bool Share::sound() const {if(!(day>=0&&day<=1&&ground>=0&&ground<=GroundMost))return false;for(float v:tint)if(!(v>=0&&v<=TintMost))return false;return true;}
void dim(uint8_t* state,const float (&was)[Floats],float weight,const Share& share,uint16_t parts){
    if(!share.sound()||share.whole()||!(weight>0))return;
    size_t n=0;for(auto& f:Fields)for(size_t i=0;i<f.count;++i,++n){if(!(f.part&parts))continue;
        float v;std::memcpy(&v,state+f.at+4*i,4);if(!std::isfinite(v))continue;
        // With the whole weight nothing is left of what was, and that may be anything: the state begins empty.
        const float kept=weight>=1?0:was[n]*(1-weight),k=f.part==Ground?share.ground:share.day*(f.colour?share.tint[i]:1);v=kept+(v-kept)*k;if(std::isfinite(v))std::memcpy(state+f.at+4*i,&v,4);}}
void stand(uint8_t* state,float height,float side,float part){
    if(!(part>0&&part<=1)||!(height>=-90&&height<=90)||!(side>=-360&&side<=360))return;
    float h=0,a=0;std::memcpy(&h,state+Height,4);std::memcpy(&a,state+Side,4);if(!std::isfinite(h)||!std::isfinite(a))return;
    float way=std::remainder(side-a,360.f);h+=(height-h)*part;a+=way*part;std::memcpy(state+Height,&h,4);std::memcpy(state+Side,&a,4);}   // the short way round
#ifdef _WIN32
namespace {
using Fn=void(*)(void*,uint8_t*,float,float,const float*);
Fn original=nullptr,cycles=nullptr;bool in=false;codepatch::Group group("ambience");std::atomic<Ask> asked{nullptr};std::atomic<uint16_t> only{All};const int32_t* which=nullptr;
const detour::Spec Site{"light cycle blend",BlendAt,codepatch::Jump::R11_13,{0x4c,0x8b,0xdc,0x55,0x41,0x57,0x49,0x8d,0xab,0xe8,0xfe,0xff,0xff,0x48,0x81,0xec,0x08,0x02,0x00,0x00},
    {{"xbox",{0x4c,0x8b,0xdc,0x55,0x41,0x55,0x49,0x8d,0xab,0x28,0xfe,0xff,0xff,0x48,0x81,0xec,0xc8,0x02,0x00,0x00},image::BuildOnly{"xbox",0x1b54eb0}}}};
const detour::Spec CycleSite{"light cycle with a sun",CycleAt,codepatch::Jump::R11_13,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0xac,0x24,0xa0,0x00,0x00,0x00},
    {{"xbox",{0x40,0x53,0x55,0x56,0x57,0x48,0x83,0xec,0x48,0x48,0x8b,0xac,0x24,0x90,0x00,0x00,0x00},image::BuildOnly{"xbox",0x1b55d90}}}};
void hookCycle(void* cycle,uint8_t* state,float hour,float shafts,const float* weights){
    wrapguard::Scope scope;cycles(cycle,state,hour,shafts,weights);const auto ask=asked.load(std::memory_order_acquire);if(!ask||!state)return;
    const Share share=ask();if(share.there>0)stand(state,share.height,share.side,share.there);}
void hook(void* cycle,uint8_t* state,float hour,float shafts,const float* weights){
    wrapguard::Scope scope;const auto ask=asked.load(std::memory_order_acquire);const Share share=ask?ask():Share{};
    if(share.whole()||!state||!weights){original(cycle,state,hour,shafts,weights);return;}
    float was[Floats];take(state,was);original(cycle,state,hour,shafts,weights);
    const int32_t i=*which;if(i>=0&&i<3)dim(state,was,weights[i],share,only.load(std::memory_order_relaxed));}
}
bool install(const discovery::Sampler& s,Ask a,std::string& why){
    asked.store(a,std::memory_order_release);if(in)return true;
    if(!s.base){why="no game";return false;}
    which=reinterpret_cast<const int32_t*>(codepins::buildName(s)=="xbox"?s.base.only(image::BuildOnly{"xbox",0x548d720}):uint64_t(s.base+WhichAt));   // read in both executables: the state has the same places
    if(!detour::install(group,codepatch::process(),codepatch::arena(),s.base,Site,reinterpret_cast<uint64_t>(&hook),original,why)||
       !detour::install(group,codepatch::process(),codepatch::arena(),s.base,CycleSite,reinterpret_cast<uint64_t>(&hookCycle),cycles,why)){group.restore();return false;}
    in=true;return true;}
bool installed(){return in;}
void parts(uint16_t p){only.store(p?p:uint16_t(All));}
#else
bool install(const discovery::Sampler&,Ask,std::string& why){why="needs the game";return false;}
bool installed(){return false;}
void parts(uint16_t){}
#endif
}
