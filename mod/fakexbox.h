#pragma once
// Tests only: a fake game image of a mapped build named "xbox" (image.h), sparse, for the per-build pins and rip checks of the
// Xbox app's build (docs/design/xbox.md). Every pinned-build RVA in [Low, High) is placed Shift bytes on in the build, apart from the
// hand-placed sites given (as the map's hints place them), so a feature's own table and rip list can be laid out in it: put() writes a pin's build bytes (wildcards as 0xcc), rip() an
// instruction whose rel32 reaches the build's place of a pinned target. The whole range is one executable section.
#include "codepins.h"
#include <algorithm>
#include <cstring>
#include <map>
#include <vector>
namespace mod::fakexbox {
constexpr uint64_t Base=0x140000000,Low=0x1000000,High=0x8000000,Shift=0x40;
// A site the build compiled elsewhere in its function (a hand-placed site of the map's hints): [pinned, pinned+size) is
// [build, build+size). Only the pinned side is kept in order (toBuild); the build side may overlap the shifted range.
struct Site {uint64_t pinned,build,size;};
struct Image {
    std::map<uint64_t,uint8_t> mem;   // build RVA -> byte; anything else reads as 0xcc
    std::vector<image::Run> runs;std::vector<uint32_t> byBuild_;image::Map map;
    discovery::Sampler sampler;
    // Each image loads at its own address, so a table proven once per image (codepins::Once) is proven again for the next one.
    uint64_t at_=Base+0x100000000ull*(++count());
    static unsigned& count(){static unsigned n=0;return n;}
    explicit Image(std::vector<Site> sites={}):map{"xbox","00",nullptr,0},sampler([this](uint64_t at,void* out,size_t n){
            if(at<at_)return false;
            for(size_t i=0;i<n;++i){auto it=mem.find(at-at_+i);static_cast<uint8_t*>(out)[i]=it==mem.end()?0xcc:it->second;}
            return true;},image::Base(Base,nullptr)){
        std::sort(sites.begin(),sites.end(),[](const Site& a,const Site& b){return a.pinned<b.pinned;});
        uint64_t at=Low;
        for(const auto& x:sites){if(x.pinned>at)runs.push_back({uint32_t(at),uint32_t(at+Shift),uint32_t(x.pinned-at)});
            runs.push_back({uint32_t(x.pinned),uint32_t(x.build),uint32_t(x.size)});at=x.pinned+x.size;}
        runs.push_back({uint32_t(at),uint32_t(at+Shift),uint32_t(High-at)});
        byBuild_.resize(runs.size());for(size_t i=0;i<runs.size();++i)byBuild_[i]=uint32_t(i);
        std::sort(byBuild_.begin(),byBuild_.end(),[this](uint32_t a,uint32_t b){return runs[a].build<runs[b].build;});
        map=image::Map{"xbox","00",runs.data(),runs.size(),byBuild_.data()};   // its own build order: never image.h's per-map cache
        sampler.base=image::Base(at_,&map);
        sampler.sections={{at_+Low+Shift,High-Low,true}};
    }
    Image(const Image&)=delete;Image& operator=(const Image&)=delete;
    uint64_t build(uint64_t pinned) const {return image::toBuild(map,pinned);}
    void bytes(uint64_t buildRva,const std::vector<int16_t>& b){for(size_t i=0;i<b.size();++i)mem[buildRva+i]=b[i]<0?0xcc:uint8_t(b[i]);}
    // A pin's own bytes for this build (else its pinned bytes) where the map places it.
    void put(const codepins::Pin& p){
        for(const auto& b:p.builds)if(std::string(b.build)=="xbox"){bytes(build(p.rva),b.bytes);return;}
        bytes(build(p.rva),p.bytes);
    }
    void put(const codepins::Table& t){for(const auto& p:t)put(p);}
    // The instruction at pinned `insn`, `len` bytes, its rel32 at relOff reaching the build's place of pinned `want`. The bytes
    // before relOff are `head` (the opcode, a 0xe8 call by default) where not written already.
    // The same for an instruction `off` bytes after the place of pinned `anchor` (inside a pin's own build bytes).
    void ripAt(uint64_t anchor,unsigned off,unsigned relOff,unsigned len,uint64_t want){
        const uint64_t at=build(anchor)+off;const int32_t rel=int32_t(int64_t(build(want))-int64_t(at+len));
        for(unsigned i=0;i<4;++i)mem[at+relOff+i]=uint8_t(uint32_t(rel)>>(8*i));
    }
    // A qword of data at the place of pinned `rva`: an address in this image (the place of pinned `to`), or a plain value.
    void pointer(uint64_t rva,uint64_t to){value(rva,at_+build(to));}
    void value(uint64_t rva,uint64_t v){for(unsigned i=0;i<8;++i)mem[build(rva)+i]=uint8_t(v>>(8*i));}
    void rip(uint64_t insn,unsigned relOff,unsigned len,uint64_t want,std::vector<int16_t> head={}){
        const uint64_t at=build(insn);
        if(head.empty())head=std::vector<int16_t>(relOff,0xe8);
        for(unsigned i=0;i<relOff&&i<head.size();++i)if(!mem.count(at+i))mem[at+i]=uint8_t(head[i]);
        const int32_t rel=int32_t(int64_t(build(want))-int64_t(at+len));
        for(unsigned i=0;i<4;++i)mem[at+relOff+i]=uint8_t(uint32_t(rel)>>(8*i));
    }
};
}
