#pragma once
// Pinned code addresses, checked by their bytes instead of found by a scan. The runtime refuses any executable whose
// SHA-256 is not the pinned build's (discovery.cpp), so where a function starts in it is a fact, proven once offline;
// the copied "copy every executable section and search it for N signatures" loops re-proved it on every launch, about
// 200 ms each, some on the game thread for each new body or vehicle. A table of {name, rva, first bytes} is checked by
// reading only those bytes (a few dozen per pin): that still refuses a function another tool patched in memory.
// The mod's own patches are not another build: a feature's hook on a function must not switch off a feature that calls
// the function and checks it later. read() gives the game's own bytes where the mod's patch stands (codepatch.cpp).
//
// A table is checked once per image: the first caller pays the reads, every later caller (each new display vehicle,
// each new body) only an atomic load. unique() is the offline proof, for a tool that has the pinned code section.
#include "discovery.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

namespace mod::codepins {
struct Pin {const char* name;uint64_t rva;std::vector<int16_t> bytes;};   // -1: any byte (a rip displacement)
using Table=std::vector<Pin>;

// Puts the game's bytes back into a copy of [at, at+n) where it holds a patch of the mod's own, as the patch was written.
using OwnPatches=void(*)(uint64_t at,uint8_t* bytes,size_t n);
inline std::atomic<OwnPatches> ownPatches{nullptr};   // set by codepatch with the first patch
// The game's own code bytes at `at`: one copy, without the mod's own patches.
inline bool read(const discovery::Sampler& s,uint64_t at,void* out,size_t n){
    // One copy: others (the overlay, the mod) patch code while the game runs, a second copy may differ.
    if(!s.readOnce(at,out,n))return false;
#ifndef MUTANT_CODEPINS_OWN_PATCH
    if(auto own=ownPatches.load(std::memory_order_acquire))own(at,static_cast<uint8_t*>(out),n);
#endif
    return true;
}
inline std::string hexRva(uint64_t rva){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(rva));return b;}
// On a mapped build (image.h) the linker moved what a rel32 reaches, so a pin's concrete displacement bytes differ there.
// A difference at `i` is accepted only as such a displacement: a 4-byte window holding it, read as a signed rel32 in the
// pin and in the game, reaches the same place (the pin's target moved through the map is the game's target, counted
// from the window's end or from an immediate after it, the same in both builds). `end`: the first byte after it.
// A hook's jump into other code, or any change that is not a moved displacement, stays a difference.
inline bool movedDisplacement(const discovery::Sampler& s,const Pin& p,const std::vector<uint8_t>& got,size_t i,size_t& end){
    const auto* m=s.base.map();
    if(!m)return false;
    const uint64_t at=s.base+p.rva;
    if(image::unmapped(at))return false;
    const uint64_t buildRva=at-s.base.address();
    for(size_t k=i>=3?i-3:0;k<=i&&k+4<=got.size();++k) {
        bool concrete=true;for(size_t j=k;j<k+4;++j)concrete&=p.bytes[j]>=0;
        if(!concrete)continue;
        uint32_t up=0,ub=0;for(size_t j=0;j<4;++j){up|=uint32_t(uint8_t(p.bytes[k+j]))<<(8*j);ub|=uint32_t(got[k+j])<<(8*j);}
        // rip counts from the instruction's end: after the window, or after an immediate of 1, 2 or 4 bytes
        bool same=false;
        for(const uint64_t imm:{0,1,2,4}) {
            const uint64_t pinnedTarget=p.rva+k+4+imm+uint64_t(int64_t(int32_t(up))),buildTarget=buildRva+k+4+imm+uint64_t(int64_t(int32_t(ub)));
#ifndef MUTANT_CODEPINS_ANY_DISPLACEMENT
            same|=image::toBuild(*m,pinnedTarget)==buildTarget;
#else
            (void)pinnedTarget;(void)buildTarget;same=true;
#endif
        }
        if(!same)continue;
        end=k+4;return true;
    }
    return false;
}
// "" when the pin's bytes are at base+rva (the one rule: equal on the pinned build; on a mapped build also a moved rel32
// displacement), else why not: no place in this build, not readable, or a difference. Not the section test of check().
inline std::string compare(const discovery::Sampler& s,const Pin& p){
    const auto at=s.base+p.rva;
    // A pin the running build has no place for (image.h): the feature is not for this build (yet).
    if(image::unmapped(at))return std::string(p.name)+" ("+hexRva(p.rva)+") has no place in this game build ("+(s.base.map()?s.base.map()->name:"pinned")+")";
    std::vector<uint8_t> got(p.bytes.size());
    if(!read(s,at,got.data(),got.size()))return std::string(p.name)+" ("+hexRva(p.rva)+") is not readable";
    for(size_t i=0;i<got.size();++i)
#ifndef MUTANT_CODEPINS_IGNORE_BYTES
        if(p.bytes[i]>=0&&got[i]!=uint8_t(p.bytes[i])) {
            size_t end=0;
            if(movedDisplacement(s,p,got,i,end)){i=end-1;continue;}
#else
        if(false) {
#endif
            return std::string(p.name)+" ("+hexRva(p.rva)+") differs from the pinned build";
        }
    return {};
}
// A hand-made check of the game's code bytes (a call site, a thunk, a function's head): the same rule as check(), for
// code that is not in a table. -1: any byte. Never compare the game's code by hand: that refuses a moved displacement.
inline std::string differs(const discovery::Sampler& s,const char* name,uint64_t rva,const std::vector<int16_t>& bytes){
    return compare(s,Pin{name,rva,bytes});
}
inline std::string differs(const discovery::Sampler& s,const char* name,uint64_t rva,const uint8_t* bytes,size_t n){
    return compare(s,Pin{name,rva,std::vector<int16_t>(bytes,bytes+n)});
}
// "" when every pin's bytes are at base+rva, inside an executable section; else why the first one is not.
inline std::string check(const discovery::Sampler& s,const Table& pins){
    for(const auto& p:pins){
        const auto at=s.base+p.rva;bool code=false;
        if(image::unmapped(at))return compare(s,p);
        for(const auto& section:s.sections)
            code|=section.executable&&at>=section.address&&at-section.address<section.size&&p.bytes.size()<=section.size-(at-section.address);
        if(!code)return std::string(p.name)+" ("+hexRva(p.rva)+") is not in the game's code";
        if(auto why=compare(s,p);!why.empty())return why;
    }
    return {};
}
// A table proven once per image. verify: "" when it was already proven for this image or is now, else why not (a
// failed check is not remembered: the next call checks again). require: the same, thrown (what: the caller's words).
class Once {
    std::atomic<uint64_t> base_{0};
public:
    std::string verify(const discovery::Sampler& s,const Table& pins){
#ifndef MUTANT_CODEPINS_EVERY_CALL
        if(base_.load(std::memory_order_acquire)==s.base.address()&&s.base)return {};
#endif
        auto why=check(s,pins);
        if(why.empty())base_.store(s.base.address(),std::memory_order_release);
        return why;
    }
    void require(const discovery::Sampler& s,const Table& pins,const char* what){
        if(auto why=verify(s,pins);!why.empty())throw std::runtime_error(std::string(what)+": "+why);
    }
};
// The offline proof over a copy of one code section at `address`: "" when each pin's concrete bytes occur exactly
// once in it, at base+rva (a pin outside the section must not occur in it at all).
inline std::string unique(const std::vector<uint8_t>& code,uint64_t address,uint64_t base,const Table& pins){
    for(const auto& p:pins){
        if(std::none_of(p.bytes.begin(),p.bytes.end(),[](int16_t b){return b>=0;}))return std::string(p.name)+" has no concrete byte";
        size_t hits=0;bool where=false;
        for(size_t i=0;i+p.bytes.size()<=code.size();++i){
            bool same=true;for(size_t j=0;j<p.bytes.size()&&same;++j)same=p.bytes[j]<0||code[i+j]==uint8_t(p.bytes[j]);
            if(same){++hits;where|=address+i==base+p.rva;}
        }
        const bool inside=base+p.rva>=address&&base+p.rva-address<code.size();
        if(inside&&(hits!=1||!where))return std::string(p.name)+" ("+hexRva(p.rva)+") occurs "+std::to_string(hits)+" times"+(where?"":", not at its pin");
        if(!inside&&hits)return std::string(p.name)+" ("+hexRva(p.rva)+") also occurs in another section";
    }
    return {};
}
}
