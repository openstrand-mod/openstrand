#pragma once
#include "gamelayout.h"
#include "mod.h"
#include <cstddef>
namespace mod::discovery {class Sampler;}
#include <array>
#include <cstdint>
#include "image.h"
#include "build_stamps.h"
namespace mod::dispatch {
namespace stamps=mod::stamps;
constexpr uint64_t PeekReturn=0x1a19387, FrameReturn=0x263d2ae;
constexpr std::array<uint64_t,5> FrameStack={PeekReturn,0x1a17aec,FrameReturn,0x263a869,0x263753d};
// The proxy's view of the game executable (it carries no build map, image.h): the places it matches on the game
// thread, for each supported executable, told apart by the PE header's TimeDateStamp and SizeOfImage. The Epic Games
// Store's are the pinned ones moved through its map (tools/buildmap.py, docs/design/epic.md), each checked by the bytes
// around it. Another executable is taken as the pinned one: the proxy then matches nothing it does not know, and the
// mod refuses that build by its hash.
struct Host {uint32_t stamp,imageSize;uint64_t peekReturn;std::array<uint64_t,5> frames;uint64_t foregroundReturn,keyboardSlot,mouseSlot;};
constexpr Host SteamHost{stamps::Steam.stamp,stamps::Steam.imageSize,PeekReturn,FrameStack,0x19b9697,0x5559208,0x5559200};
constexpr Host EpicHost{stamps::Epic.stamp,stamps::Epic.imageSize,0x1a17077,{0x1a17077,0x1a157dc,0x263ff9e,0x263d559,0x263a22d},0x19b7147,0x555af98,0x555af90};
// The Xbox app's (another compile, docs/design/xbox.md): each return address is the instruction after the call the
// structural map places (tools/structmap.py; the PeekMessage return 0x1a7a107 was also seen live), the keyboard and
// mouse slots the globals the map pairs by their references.
constexpr Host XboxHost{stamps::Xbox.stamp,stamps::Xbox.imageSize,0x1a7a107,{0x1a7a107,0x1a7ef3c,0x26b004e,0x26af7a6,0x26af3a9},0x1a0a032,0x548c2f8,0x548c2e0};
inline const Host& hostFor(uint32_t stamp,uint32_t imageSize) {
#ifndef MUTANT_DISPATCH_HOST_STEAM_ONLY
    if(stamp==EpicHost.stamp&&imageSize==EpicHost.imageSize)return EpicHost;
    if(stamp==XboxHost.stamp&&imageSize==XboxHost.imageSize)return XboxHost;
#endif
    return SteamHost;
}
struct Sites {uint64_t peekCall,getCall,framePattern,outerCall,loopCall,peekIat,getIat,outerTarget,loopTarget,applicationGlobal;};
constexpr Sites PinnedSites{0x1a19381,0x1a19398,0x263d29e,0x263a864,0x2637538,0x3b3a7b8,0x3b3a7c0,0x263cfe0,0x263a5d0,game::Application::Slot};
#ifdef MOD_FAKE_NETWORK
constexpr Sites FixtureSites{0x1800,0x1820,0x1840,0x1860,0x1880,0x3700,0x3708,0x18a0,0x18c0,0x36f0};
#endif
// Hash-gated sampler first; validate the unique main-loop call signature and
// reviewed call instructions in executable sections before accepting callbacks.
void validateSites(const discovery::Sampler&,const Sites&);
class Gate {
    uint64_t caller_; uint32_t thread_=0;
public:
    explicit Gate(uint64_t caller=FrameReturn):caller_(caller) {}
    uint32_t thread() const {return thread_;}
    bool accept(const mod_game_thread_context& c,uint32_t actual) {
#ifndef MUTANT_DISPATCH_ABI
        if(c.size!=sizeof(c)||c.version!=1||c.reserved)return false;
#endif
#ifndef MUTANT_DISPATCH_THREAD
        if(!actual||actual!=c.thread_id||(thread_&&thread_!=actual))return false;
#endif
#ifndef MUTANT_DISPATCH_CALLER
        if(c.caller_rva!=caller_)return false;
#endif
#ifndef MUTANT_DISPATCH_DEPTH
        if(c.depth!=1)return false;
#endif
#ifndef MUTANT_DISPATCH_NETWORK
        if(c.network_enforced!=1)return false;
#endif
        thread_=actual;return true;
    }
};
// `base`: a load address (the proxy, with the stack of its Host) or the mod's image (a Base: base + frame is then that
// frame's place in this build, and the pinned stack applies to every build). The places are compared, never the frames
// moved back to pinned RVAs: a return address is the end of its call, where the next mapped run may start, so the way
// back can name another pinned RVA (the Xbox build's fifth frame: 0x2637540 for 0x263753d).
inline uint64_t loadAddress(uint64_t base) {return base;}
inline uint64_t loadAddress(const image::Base& base) {return base.address();}
template<class B> inline bool frameStackOf(const uint64_t* frames,size_t count,const B& base,uint64_t size,const std::array<uint64_t,5>& stack) {
    size_t index=0;
    for(size_t i=0;i<count;++i) {
        if(frames[i]<loadAddress(base) || frames[i]-loadAddress(base)>=size)continue;
#ifndef MUTANT_DISPATCH_STACK
#ifndef MUTANT_DISPATCH_STACK_INVERSE
        if(index>=stack.size() || frames[i]!=base+stack[index])return false;
#else
        if(index>=stack.size() || frames[i]-base!=stack[index])return false;   // the mutant: the frame moved back to a pinned RVA
#endif
#endif
        if(++index==stack.size())return true;
    }
    return false;
}
inline bool frameStack(const uint64_t* frames,size_t count,uint64_t base,uint64_t size,const std::array<uint64_t,5>& stack=FrameStack) {
    return frameStackOf(frames,count,base,size,stack);
}
inline bool frameStack(const uint64_t* frames,size_t count,const image::Base& base,uint64_t size) {return frameStackOf(frames,count,base,size,FrameStack);}
}
