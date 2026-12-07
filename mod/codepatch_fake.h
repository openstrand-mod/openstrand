#pragma once
// Tests only: codepatch::Memory over a byte map (the fake game's code and tables). Unknown bytes are unreadable; write
// number `failAt` (0-based) is refused; executable pages come from a pool of the test's own.
#include "codepatch.h"
#include <map>
#include <vector>
namespace mod::codepatch {
struct MapMemory final : Memory {
    std::map<uint64_t,uint8_t>& m;int failAt=-1,writes=0;std::vector<std::vector<uint8_t>> pool;
    explicit MapMemory(std::map<uint64_t,uint8_t>& mm):m(mm){}
    bool read(uint64_t at,void* out,size_t n) override {
        for(size_t i=0;i<n;++i){auto it=m.find(at+i);if(it==m.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}
        return true;}
    bool write(uint64_t at,const void* bytes,size_t n) override {
        if(writes++==failAt)return false;
        for(size_t i=0;i<n;++i){m[at+i]=static_cast<const uint8_t*>(bytes)[i];}
        return true;}
    uint8_t* pages(uint64_t,size_t n,bool) override {pool.emplace_back(n,0);return pool.back().data();}
    void release(void*) override {}
    void flush(const void*,size_t) override {}
};
}
