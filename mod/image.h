#pragma once
// The game's image in memory, for one of the supported executables (docs/design/epic.md).
//
// Every address in the mod's sources (gamelayout.h, the module headers, the code pin tables) is an RVA of the pinned
// Steam ds.exe. The Epic Games Store's DeathStranding.exe is the same game build linked another way: the same functions
// and data in the same order, but at other RVAs (some 9,300 runs, each moved by its own constant). So an address is never
// formed as a plain sum: `sampler.base + rva` goes through Base, which moves a pinned-build RVA to where that build
// keeps it (the run table generated offline by tools/buildmap.py, buildmap_epic.h), and `address - sampler.base` gives
// the pinned-build RVA of an address in the image. For the pinned build (and the fake images of the tests) the map is
// null and both are the plain sum and difference.
//
// An RVA that no run holds (code only the pinned build has, data no reference proves) is not guessed: it becomes an
// address that is never mapped and never equals a real pointer (Unmapped below), so a read fails, a code pin check
// fails (the feature stays off with its reason) and a vtable comparison is false. Base does not convert to an integer:
// the compiler finds every sum that would bypass the map. address() is the load address itself (the PE headers, the
// section table, an address read from the game).
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace mod::image {
// [pinned, pinned+size) of the pinned build is [build, build+size) of this one. Runs are sorted by their pinned side and
// disjoint on both sides, but not in the same order on the build side: the Epic map has 1,892 runs placed before the run
// above them (tables and data the other link laid out in another order), and another compile (the Xbox app's,
// docs/design/xbox.md) places functions in another order altogether. A generated map may carry `byBuild` (the run indices
// in the order of `build`); otherwise the order is made once at run time (byBuild below).
struct Run { uint32_t pinned, build, size; };
struct Map { const char* name; const char* sha256; const Run* runs; size_t count; const uint32_t* byBuild=nullptr; };

// High bit set: never a canonical user-mode address, never an RVA of either build.
constexpr uint64_t UnmappedBit=0x8000000000000000ull;
inline bool unmapped(uint64_t v) {return (v&UnmappedBit)!=0;}

// The map's runs in their build-side order, made once per map and kept for the process (a few maps at most: the game's,
// the tests'). nullptr when the cache is full (then the build side is searched run by run).
inline const uint32_t* byBuild(const Map& m) {
    struct Order { const Map* map; std::vector<uint32_t> runs; };
    static std::atomic<const Order*> cache[8]={};
    for(auto& c:cache){const Order* o=c.load(std::memory_order_acquire);if(!o)break;if(o->map==&m)return o->runs.data();}
    auto* made=new Order{&m,std::vector<uint32_t>(m.count)};
    for(size_t i=0;i<m.count;++i)made->runs[i]=uint32_t(i);
    std::sort(made->runs.begin(),made->runs.end(),[&](uint32_t a,uint32_t b){return m.runs[a].build<m.runs[b].build;});
    for(auto& c:cache){
        const Order* seen=nullptr;
        if(c.compare_exchange_strong(seen,made,std::memory_order_acq_rel))return made->runs.data();
        if(seen->map==&m){delete made;return seen->runs.data();}
    }
    delete made;return nullptr;
}
// The run holding `rva` on the pinned side (or on the build side), else nullptr.
inline const Run* holding(const Map& m,uint64_t rva,bool buildSide) {
    const uint32_t* order=nullptr;
#ifndef MUTANT_IMAGE_BUILD_PINNED_ORDER
    if(buildSide&&!(order=m.byBuild?m.byBuild:byBuild(m))){
        for(size_t i=0;i<m.count;++i)if(rva>=m.runs[i].build&&rva-m.runs[i].build<m.runs[i].size)return &m.runs[i];
        return nullptr;}
#endif
    size_t lo=0,hi=m.count;
    while(lo<hi) {
        const size_t mid=(lo+hi)/2;const Run& r=m.runs[order?order[mid]:mid];const uint64_t start=buildSide?r.build:r.pinned;
        if(rva<start)hi=mid;
        else if(rva-start>=r.size)lo=mid+1;
        else return &r;
    }
    return nullptr;
}
// The run that ends exactly at `rva` (the exclusive end of a range in a source: [fn, fn+size)), else nullptr.
inline const Run* ending(const Map& m,uint64_t rva,bool buildSide) {
    if(!rva)return nullptr;
    const Run* r=holding(m,rva-1,buildSide);
    return r&&(buildSide?r->build:r->pinned)+r->size==rva?r:nullptr;
}
// A pinned-build RVA in this build, or UnmappedBit|rva.
inline uint64_t toBuild(const Map& m,uint64_t rva) {
#ifdef MUTANT_IMAGE_NO_MAP
    return rva;
#else
    if(const Run* r=holding(m,rva,false))return r->build+(rva-r->pinned);
#ifndef MUTANT_IMAGE_NO_RANGE_END
    if(const Run* r=ending(m,rva,false))return r->build+r->size;
#endif
    return UnmappedBit|rva;
#endif
}
// This build's RVA as the pinned build's, or UnmappedBit|rva.
inline uint64_t toPinned(const Map& m,uint64_t rva) {
#ifdef MUTANT_IMAGE_INVERSE_IDENTITY
    return rva;
#else
    if(const Run* r=holding(m,rva,true))return r->pinned+(rva-r->build);
    if(const Run* r=ending(m,rva,true))return r->pinned+r->size;
    return UnmappedBit|rva;
#endif
}

// An address only one build has (an Xbox-only hook site or service): an offset in that build's own image, not a pinned-
// build RVA, so no map reaches it and the pinned build has none. Written as BuildOnly{"name",0x...} for the tools
// (buildmap.py reads it as that build's, not as a pinned-build literal). Base::only gives its address.
struct BuildOnly { const char* build; uint64_t rva; };
class Base {
    uint64_t at_=0;const Map* map_=nullptr;
public:
    constexpr Base()=default;
    // The pinned build (or a fake image): no map. Explicit in the mod's own build (MOD_IMAGE_STRICT, the Makefile), so
    // a raw load address never becomes a Base that has lost its build's map; the tests' fake images convert freely.
#ifdef MOD_IMAGE_STRICT
    explicit
#endif
    constexpr Base(uint64_t at):at_(at) {}
    constexpr Base(uint64_t at,const Map* map):at_(at),map_(map) {}
    constexpr uint64_t address() const {return at_;}             // where the image is loaded
    constexpr const Map* map() const {return map_;}
    // How far an address is from the load address: sizes and "inside the image" checks. Not a pinned RVA: `address - base` is that,
    // and has no answer for the image's end or for a place only this build has.
    constexpr uint64_t offset(uint64_t address) const {return address-at_;}
    explicit constexpr operator bool() const {return at_!=0;}
    // The address of a pinned-build RVA in this image (UnmappedBit|rva when this build has no such place).
    uint64_t at(uint64_t rva) const {
        if(!map_)return at_+rva;
        const uint64_t r=toBuild(*map_,rva);
        return unmapped(r)?r:at_+r;
    }
    // The pinned-build RVA of an address in this image (UnmappedBit|offset when it has none).
    uint64_t rvaOf(uint64_t address) const {
        const uint64_t off=address-at_;
        if(!map_)return off;
        if(address<at_)return UnmappedBit|off;
        return toPinned(*map_,off);
    }
    // A BuildOnly's address when this is its build, else UnmappedBit|rva.
    uint64_t only(const BuildOnly& o) const {
#ifndef MUTANT_IMAGE_ONLY_ANY_BUILD
        if(!map_||!map_->name||!o.build||std::strcmp(map_->name,o.build)!=0)return UnmappedBit|o.rva;
#endif
        return at_+o.rva;
    }
    uint64_t operator+(uint64_t rva) const {return at(rva);}
    friend uint64_t operator+(uint64_t rva,const Base& b) {return b.at(rva);}
    friend uint64_t operator-(uint64_t address,const Base& b) {return b.rvaOf(address);}
    friend uint64_t& operator-=(uint64_t& address,const Base& b) {return address=b.rvaOf(address);}
    // An address compared with the image is compared with its load address ("at or above the image's start").
    friend bool operator>=(uint64_t address,const Base& b) {return address>=b.at_;}
    friend bool operator<(uint64_t address,const Base& b) {return address<b.at_;}
    friend bool operator==(const Base& a,const Base& b) {return a.at_==b.at_&&a.map_==b.map_;}
    friend bool operator!=(const Base& a,const Base& b) {return !(a==b);}
};
// The running game's image, recorded once by the sampler's scan (discovery.cpp): a hook that keeps the load address as a
// number (an atomic global read on the game's threads) gets its Base back with loaded().
inline std::atomic<uint64_t> processAt{0};
inline std::atomic<const Map*> processMap{nullptr};
inline void setProcess(const Base& b) {processMap.store(b.map(),std::memory_order_release);processAt.store(b.address(),std::memory_order_release);}
inline Base loaded(uint64_t at) {
#ifdef MUTANT_IMAGE_LOADED_NO_MAP
    return Base(at,nullptr);
#else
    return Base(at,at&&at==processAt.load(std::memory_order_acquire)?processMap.load(std::memory_order_acquire):nullptr);
#endif
}
}
namespace mod { using ImageBase=image::Base; }
