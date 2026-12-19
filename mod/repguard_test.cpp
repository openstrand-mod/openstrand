// The rep guard's entry check (repguard.h verify) on fake memory, once per build: the pinned build's jump chain (jump ->
// stub -> handler) and the Xbox build's direct jump, the handler's own bytes, the padding. One mutant per protection.
#include "xboxpins_test.h"
#include "repguard.h"
#include <array>
#include <iostream>
#include <map>
#include "../common/test_support.h"
using namespace mod::repguard;
namespace {
constexpr uint64_t B=0x140000000,Jump=0x2759710,Stub0=0x2730b20,Handler=0x2747a90,Pad=0x275900f;
struct World {
    std::map<uint64_t,uint8_t> m;bool xbox=false;
    void put(uint64_t a,std::initializer_list<int> bytes){for(int v:bytes)m[a++]=uint8_t(v);}
    void rel(uint64_t at,uint64_t to){const int32_t d=int32_t(to-(at+5));m[at]=0xe9;for(int i=0;i<4;++i)m[at+1+i]=uint8_t(uint32_t(d)>>(8*i));}
    World(bool x):xbox(x){
        if(x){rel(B+Jump,B+Handler);put(B+Handler,{0x4c,0x8b,0xdc,0x55,0x41,0x56,0x49,0x8d,0x6b,0xa8,0x48,0x81,0xec});}
        else{rel(B+Jump,B+Stub0);rel(B+Stub0,B+Handler);put(B+Handler,{0x4c,0x8b,0xdc,0x55,0x56,0x41,0x55,0x48,0x8d,0x6c,0x24,0x90,0x48});}
        for(int i=0;i<12;++i)m[B+Pad+i]=0xcc;}
    std::string check(){
        static const mod::image::Run runs[]={{0x1000,0x1000,0x7ff0000}};static const mod::image::Map xmap{"xbox","00",runs,1};
        mod::discovery::Sampler s{[this](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto it=m.find(a+i);if(it==m.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;},
            xbox?mod::image::Base(B,&xmap):mod::image::Base(B)};
        return verify(s);}
};
}
int main(){try{
    REQUIRE(pinTable().size()==2);REQUIRE(mod::xboxpins::problems(pinTable()).empty());REQUIRE(mod::xboxpins::withXbox(pinTable())==1);
    {World w(false);REQUIRE(w.check().empty());}                        // pinned build: jump -> stub -> handler
    {World w(true);REQUIRE(w.check().empty());}                         // Xbox build: jump -> handler, no stub
    {World w(true);REQUIRE(!w.check().empty()==false);w.rel(B+Jump,B+Stub0);w.rel(B+Stub0,B+Handler);REQUIRE(!w.check().empty());}   // a stub on the Xbox build is not the Xbox layout
    {World w(false);w.rel(B+Jump,B+Handler);REQUIRE(!w.check().empty());}   // no stub on the pinned build
    {World w(false);w.put(B+Handler,{0x4c,0x8b,0xdc,0x55,0x41,0x56,0x49,0x8d,0x6b,0xa8,0x48,0x81,0xec});REQUIRE(!w.check().empty());}   // the Xbox handler on the pinned build
    {World w(true);w.put(B+Handler,{0x4c,0x8b,0xdc,0x55,0x56,0x41,0x55,0x48,0x8d,0x6c,0x24,0x90,0x48});REQUIRE(!w.check().empty());}   // the pinned handler on the Xbox build
    for(bool x:{false,true}){
        {World w(x);w.m[B+Jump]=0xe8;REQUIRE(!w.check().empty());}
        {World w(x);w.m[B+Pad+11]=0x90;REQUIRE(!w.check().empty());}
        {World w(x);w.m.erase(B+Pad+5);REQUIRE(!w.check().empty());}
        {World w(x);w.m[B+Handler+12]=0x49;REQUIRE(!w.check().empty());}
    }
    std::cout<<"repguard: entry check on both builds passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
