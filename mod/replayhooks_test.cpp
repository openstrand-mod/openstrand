// The replay hooks' sites per build: the pinned build's pinned-build places and the Xbox build's own (it inlines the accept's getter).
#include "replayhooks.h"
#include "fakexbox.h"
#include <cstring>
#include <map>
#include "../common/test_support.h"
using namespace mod::replayhooks;
namespace fx=mod::fakexbox;
namespace {
void putRel(std::map<uint64_t,uint8_t>& m,uint64_t at,uint64_t target){
    const int32_t rel=int32_t(int64_t(target)-int64_t(at+5));m[at]=0xe8;
    for(int i=0;i<4;++i)m[at+1+i]=uint8_t(uint32_t(rel)>>(8*i));}
}
int main(){
    // The Xbox build, laid out at its own places.
    auto lay=[](fx::Image& im){
        for(const auto& p:places(true)){
            const uint64_t at=p.call;const int32_t rel=int32_t(int64_t(p.target)-int64_t(at+5));
            im.mem[at]=0xe8;for(int i=0;i<4;++i)im.mem[at+1+i]=uint8_t(uint32_t(rel)>>(8*i));
            for(size_t i=0;i<p.head.size();++i)im.mem[p.target+i]=uint8_t(p.head[i]);
            for(int i=0;i<12;++i)im.mem[p.pad+i]=0xcc;}};
    {fx::Image im;lay(im);CHECK(verify(im.sampler).empty());}
    for(size_t k=0;k<4;++k){
        const auto& p=places(true)[k];
        {fx::Image im;lay(im);im.mem[p.call]=0x90;CHECK(!verify(im.sampler).empty());}                    // not a call
        {fx::Image im;lay(im);im.mem[p.call+1]^=1;CHECK(!verify(im.sampler).empty());}                    // reaches elsewhere
        {fx::Image im;lay(im);im.mem[p.target+1]^=1;CHECK(!verify(im.sampler).empty());}                  // the callee's head
        {fx::Image im;lay(im);im.mem[p.pad+5]=0x90;CHECK(!verify(im.sampler).empty());}                   // padding in use
    }
    // The pinned build's heads and padding are not the Xbox build's code: its own sites hold the Xbox bytes only.
    {fx::Image im;for(const auto& p:places(false))for(size_t i=0;i<p.head.size();++i)im.mem[p.target+i]=uint8_t(p.head[i]);CHECK(!verify(im.sampler).empty());}
    // The pinned build (no map): every site at its pinned-build RVA, as before.
    {
        constexpr uint64_t Base=0x140000000;std::map<uint64_t,uint8_t> m;
        for(const auto& p:places(false)){putRel(m,p.call,p.target);for(size_t i=0;i<p.head.size();++i)m[p.target+i]=uint8_t(p.head[i]);for(int i=0;i<12;++i)m[p.pad+i]=0xcc;}
        auto sampler=[&](std::map<uint64_t,uint8_t>& mem){return mod::discovery::Sampler([&mem](uint64_t a,void* o,size_t n){
            for(size_t i=0;i<n;++i){auto it=mem.find(a-Base+i);if(it==mem.end())return false;static_cast<uint8_t*>(o)[i]=it->second;}return true;},Base);};
        {auto mem=m;auto s=sampler(mem);CHECK(verify(s).empty());}
        {auto mem=m;mem[places(false)[2].pad]=0x90;auto s=sampler(mem);CHECK(!verify(s).empty());}
    }
    if(failures)return 1;
    std::puts("replayhooks: the pinned and Xbox sites, their calls, callee heads and padding passed");
}
