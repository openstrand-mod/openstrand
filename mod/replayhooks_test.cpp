// The replay hooks' sites per build: the pinned build's pinned-build places and the Xbox build's own (it inlines the accept's getter).
#include "replayhooks.h"
#include "fakexbox.h"
#include "orders.h"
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
    {   // the calls the group replay and the private room trigger make themselves, with the Xbox build's heads
        auto sites=[]{return std::vector<fx::Site>{{0x273fe10,0x27c4e60,0x40},{0x2c57cf0,0x2dd4570,0x40},{0x33acd40,0x395b890,0x40},{0x33b80a0,0x3953e10,0x40},{0x3411950,0x39dc210,0x40}};};
        auto lay=[](fx::Image& im){
            im.put(mod::orders::requestSites().front());
            im.bytes(0x395b890,{0x48,0x83,0xec,0x48,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4});
            im.bytes(0x27c4e60,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x30});
            im.bytes(0x39dc210,{0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0x1d,-1,-1,-1,-1,0x48,0x8b,0x43,0x10});
            im.bytes(0x2dd4570,{0x81,0xfa,0xff,0xff,0x1f,0x00,0x74,0x4b,0x8b,0xc2,0x25,0xff,0x1f,0x00,0x00,0x4c});};
        {fx::Image im(sites());lay(im);CHECK(missionCallsDiffer(im.sampler).empty());CHECK(flagWriterDiffers(im.sampler).empty());
            CHECK(roomRequestDiffers(im.sampler,true).empty());CHECK(!roomRequestDiffers(im.sampler,false).empty());}   // no exit request function there
        {fx::Image im(sites());lay(im);im.mem[0x395b890+1]^=1;CHECK(!missionCallsDiffer(im.sampler).empty());}
        {fx::Image im(sites());lay(im);im.mem[0x3953e10+3]^=1;CHECK(!missionCallsDiffer(im.sampler).empty());}
        {fx::Image im(sites());lay(im);im.mem[0x27c4e60+3]^=1;CHECK(!flagWriterDiffers(im.sampler).empty());}
        {fx::Image im(sites());lay(im);im.mem[0x39dc210+3]^=1;CHECK(!roomRequestDiffers(im.sampler,true).empty());}
        {fx::Image im(sites());lay(im);im.mem[0x2dd4570+3]^=1;CHECK(!roomRequestDiffers(im.sampler,true).empty());}
        // the pinned build's heads are not the Xbox build's code
        {fx::Image im(sites());lay(im);im.bytes(0x27c4e60,{0x40,0x53,0x56,0x57,0x48,0x83,0xec,0x20});CHECK(!flagWriterDiffers(im.sampler).empty());}
    }
    if(failures)return 1;
    std::puts("replayhooks: the pinned and Xbox sites, their calls, callee heads and padding passed");
}
