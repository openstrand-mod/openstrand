// Game-free tests of the held whale's mover clamp (whaleclamp.h).
#include "whaleclamp.h"
#include "codepatch_fake.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include "../common/test_support.h"
using namespace mod::whaleclamp;
int main(){try{
    const uint64_t W=0x7000,V=0x8000;
    REQUIRE(hold(W,1000,300,150,80)&&held()==1);
    // Far from the point: back onto the circle, toward where it was going; Z left alone.
    {double p[3]={1300,300,170};REQUIRE(clamp(W,p)&&std::fabs(p[0]-1080)<1e-9&&p[1]==300&&p[2]==170);}
    {double p[3]={1000,500,150};REQUIRE(clamp(W,p)&&std::fabs(p[1]-380)<1e-9);}
    // Inside the circle (a porter walking up is still reached): untouched.
    {double p[3]={1050,330,150};REQUIRE(!clamp(W,p)&&p[0]==1050&&p[1]==330);}
    // Another whale, or none held: untouched.
    {double p[3]={1300,300,170};REQUIRE(!clamp(V,p)&&p[0]==1300);}
    release(W);{double p[3]={1300,300,170};REQUIRE(!clamp(W,p)&&held()==0);}
    // The table: a whale held again updates its entry; full at MaxHeld.
    for(uint32_t i=0;i<MaxHeld;++i){REQUIRE(hold(0x10000+i,0,0,0,10));}
    REQUIRE(!hold(0x99999,0,0,0,10));REQUIRE(hold(0x10000,5,5,0,10)&&held()==MaxHeld);
    {double p[3]={100,5,0};REQUIRE(clamp(0x10000,p)&&std::fabs(p[0]-15)<1e-9);}
    releaseAll();REQUIRE(held()==0);
    // The site and the padding checks.
    {std::map<uint64_t,uint8_t> mem;const uint64_t B=0x140000000;for(size_t i=0;i<9;++i)mem[B+Site+i]=SiteBytes[i];for(int i=0;i<13;++i)mem[B+Pad+uint64_t(i)]=0xcc;
     const uint8_t w[3]={0x48,0x8b,0xf1};for(int i=0;i<3;++i)mem[B+0x2a50f38+uint64_t(i)]=w[i];
     mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;},B};
     REQUIRE(verify(s).empty());mem[B+Pad+5]=0x90;REQUIRE(verify(s).find("padding")!=std::string::npos);mem[B+Pad+5]=0xcc;
     mem[B+Site+6]=0xe8;REQUIRE(verify(s).find("mover call")!=std::string::npos);mem[B+Site+6]=SiteBytes[6];
     // install through a fake code space: two writes; one that fails undoes the one before it (nothing stays patched,
     // installed() is false), and uninstall() puts every byte back.
     using FakeCode=mod::codepatch::MapMemory;static uint8_t page[4096];
     const auto before=mem;
     for(int k=0;k<2;++k){FakeCode code(mem);mod::hotload::PatchTable table;code.failAt=k;bool threw=false;
         try{install(s,Code{&code,&table,page});}catch(const std::exception&){threw=true;}
         REQUIRE(threw&&!installed());REQUIRE(mem==before);REQUIRE(table.all().empty());}
     FakeCode code(mem);mod::hotload::PatchTable table;install(s,Code{&code,&table,page});REQUIRE(installed()&&code.writes==2&&mem!=before);
     REQUIRE(mem[B+Pad]==0x49&&mem[B+Site]==0xe8&&mem[B+Site+8]==0x90);
     uninstall();REQUIRE(!installed()&&mem==before);}
    // The thunk: saves rax, rdx, r8, r9, aligns, passes rsi and the saved rdx, calls, restores, then the original three.
    {auto t=thunk(0x1122334455667788ull,0);
     const uint8_t head[]={0x50,0x52,0x41,0x50,0x41,0x51,0x48,0x83,0xec,0x28,0x48,0x89,0xf1,0x48,0x8b,0x54,0x24,0x38,0x48,0xb8};
     REQUIRE(std::memcmp(t.data(),head,sizeof head)==0);uint64_t f=0;std::memcpy(&f,t.data()+20,8);REQUIRE(f==0x1122334455667788ull);
     const uint8_t tail[]={0xff,0xd0,0x48,0x83,0xc4,0x28,0x41,0x59,0x41,0x58,0x5a,0x58,0x4c,0x89,0xf9,0xc5,0xf8,0x77,0xff,0x60,0x68};
     REQUIRE(t.size()==28+sizeof tail&&std::memcmp(t.data()+28,tail,sizeof tail)==0);}
    // The Xbox app's build: its own site and component load bytes pass (the pinned ones fail), and the thunk reads rbx
    // (the whale component) and calls with r14 (the mover).
    {std::map<uint64_t,uint8_t> mem;const uint64_t B=0x140000000;for(size_t i=0;i<9;++i)mem[B+Site+i]=XboxSiteBytes[i];for(int i=0;i<13;++i)mem[B+Pad+uint64_t(i)]=0xcc;
     const uint8_t w[3]={0x48,0x8b,0xd9};for(int i=0;i<3;++i)mem[B+ComponentLoad+uint64_t(i)]=w[i];
     static const mod::image::Run runs[]={{0x1000,0x1000,0x7ff0000}};static const mod::image::Map xmap{"xbox","00",runs,1};
     auto rd=[&](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;};
     mod::discovery::Sampler xs{rd,mod::image::Base(B,&xmap)},ps{rd,B};
     REQUIRE(verify(xs).empty()&&!verify(ps).empty());
     mem[B+ComponentLoad+2]=0xf1;REQUIRE(verify(xs).find("register")!=std::string::npos);mem[B+ComponentLoad+2]=0xd9;
     using FakeCode=mod::codepatch::MapMemory;static uint8_t page[4096];const auto before=mem;
     FakeCode code(mem);mod::hotload::PatchTable table;install(xs,Code{&code,&table,page});REQUIRE(installed());
     REQUIRE(page[10]==0x48&&page[11]==0x89&&page[12]==0xd9&&page[40]==0x4c&&page[41]==0x89&&page[42]==0xf1);
     uninstall();REQUIRE(!installed()&&mem==before);
     auto t=thunk(0x1122334455667788ull,0,true),p=thunk(0x1122334455667788ull,0);
     REQUIRE(t.size()==p.size()&&t[12]==0xd9&&p[12]==0xf1&&t[42]==0xf1&&p[42]==0xf9);}
    std::cout<<"whaleclamp tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
