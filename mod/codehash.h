#pragma once
// The identity of an executable whose file the mod cannot hash (docs/design/xbox.md): the Xbox app's ds.exe is encrypted
// on disk and only the started game reads it. Its code as loaded identifies it instead: SHA-256 over the bytes of each
// executable section, VirtualSize bytes from its RVA, in the order of the section table. Code holds no relocations in
// these builds (every absolute address is in .rdata or .data), so the hash is the same at every load address, and it is
// taken before the mod patches anything. tools/buildmap.py --identity code computes the same hash from an image.
//
// `read(address, out, n)` reads the running image; `at` is its load address. "" when the headers are not a PE32+ image
// of this shape or a code byte is unreadable.
#include "../dist/sha256.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace mod::image {
template<class Read> std::string codeSha256(const Read& read,uint64_t at) {
    auto u16=[&](uint64_t a,uint16_t& v){return read(a,&v,2);};
    auto u32=[&](uint64_t a,uint32_t& v){return read(a,&v,4);};
    uint16_t mz=0;uint32_t pe=0,sig=0;
    if(!at||!u16(at,mz)||mz!=0x5a4d||!u32(at+0x3c,pe)||pe>4096||!u32(at+pe,sig)||sig!=0x4550)return {};
    uint16_t machine=0,count=0,opt=0,magic=0;uint32_t imageSize=0;
    if(!u16(at+pe+4,machine)||machine!=0x8664||!u16(at+pe+6,count)||!count||count>96||!u16(at+pe+20,opt)||opt<112
       ||!u16(at+pe+24,magic)||magic!=0x20b||!u32(at+pe+24+56,imageSize))return {};
    sha256_ctx c;sha256_init(&c);size_t sections=0;
    std::vector<unsigned char> chunk(1<<20);
    for(unsigned i=0;i<count;++i) {
        const uint64_t h=at+pe+24+opt+40ull*i;uint32_t vsize=0,rva=0,flags=0;
        if(!u32(h+8,vsize)||!u32(h+12,rva)||!u32(h+36,flags))return {};
#ifndef MUTANT_CODEHASH_ALL_SECTIONS
        if(!(flags&0x20000000))continue;            // IMAGE_SCN_MEM_EXECUTE
#endif
        if(!vsize||rva>imageSize||vsize>imageSize-rva)return {};
        for(uint32_t done=0;done<vsize;) {
            const uint32_t n=uint32_t(std::min<uint64_t>(chunk.size(),vsize-done));
            if(!read(at+rva+done,chunk.data(),n))return {};
            sha256_update(&c,chunk.data(),n);done+=n;
        }
        ++sections;
    }
    if(!sections)return {};
    char out[65];sha256_final_hex(&c,out);return out;
}
}
