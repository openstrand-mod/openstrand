#include "weather.h"
#include <algorithm>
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
Api nativeApi(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native weather API requires Windows");
#else
    struct Entry{uint64_t rva;std::vector<uint8_t> bytes;};
    // (W, const double* position, float radius, float lifetime, void* owner, bool detach): rain target -1 type 2 /
    // clear target +1 type 0, both into 0x2e15df0 under W's lock.
    const std::array<Entry,2> entries={{
        {0x2e14f60,{0x48,0x83,0xec,0x48,0x0f,0xb6,0x44,0x24,0x78,0xc5,0xfa,0x10,0x05,0x97,0xa3,0xd7,0x00,0x88,0x44,0x24,0x38,0x48,0x8b,0x44,0x24,0x70,0x48,0x89,0x44,0x24,0x30,0xc6}},
        {0x2e14fa0,{0x48,0x83,0xec,0x48,0x0f,0xb6,0x44,0x24,0x78,0xc5,0xfa,0x10,0x05,0xe3,0x2f,0xd7,0x00,0x88,0x44,0x24,0x38,0x48,0x8b,0x44,0x24,0x70,0x48,0x89,0x44,0x24,0x30,0xc6}}}};
    std::array<unsigned,2> counts{};
    for(auto section:s.sections)if(section.executable){
        require(section.size<=128*1024*1024,"weather code size cap");std::vector<uint8_t> code(section.size);
        require(s.readOnce(section.address,code.data(),code.size()),"weather code unreadable");
        for(unsigned k=0;k<entries.size();++k){auto& e=entries[k];auto at=code.begin();
            while((at=std::search(at,code.end(),e.bytes.begin(),e.bytes.end()))!=code.end()){
                ++counts[k];require(section.address+size_t(at-code.begin())==s.base+e.rva,"weather function signature moved/duplicated");++at;}}
    }
    for(auto n:counts)require(n==1,"weather function signature missing/ambiguous");
    using InfluenceFn=void(*)(uint64_t,const double*,float,float,void*,bool);
    auto rain=reinterpret_cast<InfluenceFn>(s.base+entries[0].rva),clear=reinterpret_cast<InfluenceFn>(s.base+entries[1].rva);
    static char owners[16];   // the identity keys of the mod's influences; non-null, so the game's save writer skips them
    const uint64_t slot=s.base+0x7bf83b8;auto* sp=&s;
    Api api;
    api.influence=[rain,clear,slot,sp](Mode m,const std::array<double,3>& at,float radius,float lifetime,unsigned which){
        if(which>=16)return false;
        uint64_t w=0;if(!q(*sp,slot,w)||!w||m==Mode::None)return false;
        for(double x:at)if(!std::isfinite(x))return false;
        alignas(16) double position[4]={at[0],at[1],at[2],0};
        (m==Mode::Rain?rain:clear)(w,position,radius,lifetime,&owners[which],false);return true;};
    return api;
#endif
}
}
