#include "movefade.h"
#include <cstdio>
#include <stdexcept>
namespace mod::movefade {
namespace {
// The UI layer list the fade looks its layer up in ([LayerList]: +0x40 the entries, +0x38 the count, an entry's +0x88 its id) and
// the layer 0's member the fade reads: walked here with guarded reads before any call.
constexpr uint64_t ListEntries=0x40,ListCount=0x38,EntryId=0x88,EntryDraw=0xd0;
constexpr int LayersMax=256;
[[maybe_unused]] bool pointerLike(uint64_t p){return p>=0x10000&&p<0x0000800000000000ull;}
template<class T> bool rd(const discovery::Sampler& s,uint64_t at,T& out){return at&&s.read(at,&out,sizeof out);}
// A rip-relative operand or a call: `insn` (rva) holds a 32-bit displacement at `relOff` and is `len` bytes long; the target must be `want`.
struct Rip {uint64_t insn;unsigned relOff,len;uint64_t want;const char* name;};
const Rip Rips[]={
    {0x3015418,3,7,FadeOutRva,"the bindings' registration names FadeOutScreen's function"},
    {0x3015439,3,7,0x3e419c0,"... with the name FadeOutScreen"},
    {0x3015445,3,7,FadeInRva,"the bindings' registration names FadeInScreen's function"},
    {0x3015466,3,7,0x3e41978,"... with the name FadeInScreen"},
    {FadeOutRva+0x1a,1,5,FadeObjGetRva,"FadeOutScreen gets the fade object by its getter"},
    {FadeInRva+0x1a,1,5,FadeObjGetRva,"FadeInScreen gets the fade object by its getter"},
    {0x3012469,3,7,UiGlobal,"the getter reads the UI global"},
    {FadeOutRva+0x3d,1,5,0x2fff250,"FadeOutScreen jumps to 0x2fff250"},
    {0x2fff250,1,5,OutBodyRva,"... which jumps to the fade out"},
    {FadeInRva+0x3d,1,5,0x2fff0c0,"FadeInScreen jumps to 0x2fff0c0"},
    {0x2fff0c0,1,5,InBodyRva,"... which jumps to the fade in"},
    {OutBodyRva+0x17,3,7,LayerList,"the fade out reads the UI layer list"},
    {OutBodyRva+0x26,1,5,LayerFindRva,"the fade out calls the layer lookup"},
    {InBodyRva+0x17,3,7,LayerList,"the fade in reads the UI layer list"},
    {InBodyRva+0x26,1,5,LayerFindRva,"the fade in calls the layer lookup"},
};
std::string ripCheck(const discovery::Sampler& s){
    for(const auto& r:Rips){
        int32_t rel=0;
        if(!s.readOnce(s.base+r.insn+r.relOff,&rel,sizeof rel))return std::string(r.name)+" is not readable";
        const uint64_t target=r.insn+r.len+uint64_t(int64_t(rel));
        if(target!=r.want)return std::string(r.name)+" differs from the pinned build";
    }
    return {};
}
}

// ---- the rule
bool Cover::start(double now,const char* why,const Ops& o,std::string& log){
#ifndef MUTANT_MOVEFADE_STACK
    if(on_){inAt_=now+HoldMs;log="the cover of "+std::string(why_)+" goes on ("+why+")";return true;}   // extended, not stacked
#endif
    if(!o.objectUp||!o.layerUp||!o.state||!o.fadeOut){log="no fade here";return false;}
    if(!o.objectUp()){log="the UI's fade object is not up";return false;}
    if(!o.layerUp()){log="the UI layer the fade draws on is not up";return false;}
    const int st=o.state();
#ifndef MUTANT_MOVEFADE_OWN
    if(st!=None){log="the game's own fade runs (state "+std::to_string(st)+")";return false;}
#endif
    if(!o.fadeOut()){log="FadeOutScreen could not be called";return false;}
    const int after=o.state();
    on_=after==FadingOut||after==Black;
    outAt_=now;inAt_=now+HoldMs;nextTry_=0;tries_=0;waitSaid_=false;why_=why;++n_;
    log="cover #"+std::to_string(n_)+" ("+why+"): the screen cut to black"+(on_?"; faded in after 0.7 s":" (no fade came up)");
    return on_;
}
std::string Cover::tick(double now,const Ops& o){
    if(!on_||now<inAt_)return {};
    const int st=o.state?o.state():-1;
    // The game took the fade over (its own fade in, or none: a load), or it cannot be read: the cover is over.
    if(st!=FadingOut&&st!=Black){on_=false;return "cover #"+std::to_string(n_)+" ("+why_+"): not faded in by us (state "+std::to_string(st)+": the game took the fade over)";}
    // The fade in needs the UI layer; without it the game's code would read a null. Waited for, never given up on: the screen is
    // not left black. The wait is said once.
    bool layer=o.layerUp&&o.layerUp()&&o.objectUp&&o.objectUp();
#ifdef MUTANT_MOVEFADE_LAYER
    layer=true;
#endif
    if(!layer){
        if(!waitSaid_&&now-outAt_>=WaitLogMs){waitSaid_=true;return "cover #"+std::to_string(n_)+" ("+why_+"): still black: the UI layer is down; the fade in waits for it";}
#ifdef MUTANT_MOVEFADE_GIVEUP
        if(now-outAt_>=WaitLogMs){on_=false;return "cover given up";}
#endif
        return {};
    }
    if(now<nextTry_)return {};
    if(tries_>=RetryMax){on_=false;return "cover #"+std::to_string(n_)+" ("+why_+"): NOT faded in: the fade in did not take "+std::to_string(RetryMax)+" times";}
    ++tries_;nextTry_=now+RetryMs;
#ifndef MUTANT_MOVEFADE_NOIN
    const bool ok=o.fadeIn&&o.fadeIn();
#else
    const bool ok=true;
#endif
    // Taken: the state moves on from black (fading in) or to none; checked at the next tick, which ends the cover.
    if(ok){
        const int next=o.state?o.state():-1;
        if(next==FadingIn||next==None){on_=false;char b[32];std::snprintf(b,sizeof b,"%.2f",(now-outAt_)/1000.0);return "cover #"+std::to_string(n_)+" ("+why_+"): FadeInScreen "+b+" s after the move";}
    }
    return {};
}

// ---- the game
const codepins::Table& pins(){
    static const codepins::Table t={
        {"FadeOutScreen",FadeOutRva,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x30,0xc5,0xf8,0x29,0x74,0x24,0x20,0x0f,0xb6,0xfa,0xc5,0xf8,0x28,0xf2,0x0f,0xb6,0xd9,0xe8,-1,-1,-1,-1,0xc5,0xf8,0x28,0xde,0x44,0x0f,0xb6,0xc7,0x0f,0xb6,0xd3,0x48,0x8b,0xc8,
            0x48,0x8b,0x5c,0x24,0x58,0xc5,0xf8,0x28,0x74,0x24,0x20,0x48,0x83,0xc4,0x30,0x5f,0xe9}},
        {"FadeInScreen",FadeInRva,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x30,0xc5,0xf8,0x29,0x74,0x24,0x20,0x0f,0xb6,0xfa,0xc5,0xf8,0x28,0xf2,0x0f,0xb6,0xd9,0xe8,-1,-1,-1,-1,0xc5,0xf8,0x28,0xde,0x44,0x0f,0xb6,0xc7,0x0f,0xb6,0xd3,0x48,0x8b,0xc8,
            0x48,0x8b,0x5c,0x24,0x58,0xc5,0xf8,0x28,0x74,0x24,0x20,0x48,0x83,0xc4,0x30,0x5f,0xe9}},
        {"the fade object's getter",FadeObjGetRva,{0x48,0x81,0xec,0xe8,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x84,0x24,0xd0,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x85,0xc0,0x75,0x1f}},
        {"the fade object at the UI global's +0x3e8",0x3012494,{0x48,0x8b,0x80,0xe8,0x03,0x00,0x00}},
        {"the fade state",FadeStateRva,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x0f,0xb6,0x41,0x12,0x48,0x8b,0xf9,0x3c,0x01,0x0f,0x85}},
        {"the fade out",OutBodyRva,{0x40,0x53,0x55,0x41,0x56,0x48,0x83,0xec,0x30,0x0f,0xb6,0xea,0xc5,0xf8,0x29,0x74,0x24,0x20,0x48,0x8b,0xd9,0x33,0xd2,0x48,0x8b,0x0d,-1,-1,-1,-1,0x45,0x0f,0xb6,0xf0,0xc5,0xf8,0x28,0xf3,0xe8,-1,-1,-1,-1,
            0x48,0x85,0xc0,0x0f,0x84,-1,-1,-1,-1,0x48,0x89,0x74,0x24,0x58,0x48,0x8b,0xb0,0xd0,0x00,0x00,0x00}},
        {"the fade in",InBodyRva,{0x40,0x53,0x55,0x41,0x56,0x48,0x83,0xec,0x30,0x0f,0xb6,0xea,0xc5,0xf8,0x29,0x74,0x24,0x20,0x48,0x8b,0xd9,0x33,0xd2,0x48,0x8b,0x0d,-1,-1,-1,-1,0x45,0x0f,0xb6,0xf0,0xc5,0xf8,0x28,0xf3,0xe8,-1,-1,-1,-1,
            0x48,0x85,0xc0,0x0f,0x84,-1,-1,-1,-1,0x48,0x89,0x74,0x24,0x58,0x48,0x8b,0xb0,0xd0,0x00,0x00,0x00}},
        {"the UI layer lookup",LayerFindRva,{0x48,0x8b,0x41,0x40,0x48,0x63,0x49,0x38,0x4c,0x8d,0x04,0xc8,0x49,0x3b,0xc0,0x74,0x14,0x48,0x8b,0x08,0x39,0x91,0x88,0x00,0x00,0x00}},
    };
    return t;
}
std::string verify(const discovery::Sampler& s){
    static codepins::Once once;
    if(auto why=once.verify(s,pins());!why.empty())return why;
    return ripCheck(s);
}
Ops nativeOps(const discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the screen fade needs the game (Windows)");
#else
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    const discovery::Sampler* sp=&s;
    Ops o;
    auto object=[sp]()->uint64_t{uint64_t ui=0,obj=0;
        if(!rd(*sp,sp->base+UiGlobal,ui)||!pointerLike(ui)||!rd(*sp,ui+UiFadeObj,obj)||!pointerLike(obj))return 0;return obj;};
    o.objectUp=[object]{return object()!=0;};
    // The layer list walked as the game's lookup does, with guarded reads: layer 0 must be there and hold its member.
    o.layerUp=[sp]{
        uint64_t list=0,entries=0;int32_t n=0;
        if(!rd(*sp,sp->base+LayerList,list)||!pointerLike(list)||!rd(*sp,list+ListEntries,entries)||!rd(*sp,list+ListCount,n)||!pointerLike(entries)||n<=0||n>LayersMax)return false;
        for(int32_t i=0;i<n;++i){
            uint64_t e=0,draw=0;int32_t id=-1;
            if(!rd(*sp,entries+8ull*uint64_t(i),e)||!pointerLike(e)||!rd(*sp,e+EntryId,id))return false;
            if(id!=0)continue;
            return rd(*sp,e+EntryDraw,draw)&&draw!=0;}
        return false;};
    o.state=[sp,object]()->int{const uint64_t obj=object();if(!obj)return -1;
        return int(reinterpret_cast<uint8_t(*)(uint64_t)>(sp->base+FadeStateRva)(obj));};
    o.fadeOut=[sp]{reinterpret_cast<void(*)(uint8_t,uint8_t,float)>(sp->base+FadeOutRva)(0,4,0.0f);return true;};   // Black, Immediately
    o.fadeIn=[sp]{reinterpret_cast<void(*)(uint8_t,uint8_t,float)>(sp->base+FadeInRva)(0,1,0.0f);return true;};     // Black, Middle
    return o;
#endif
}
}
