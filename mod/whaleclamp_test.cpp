// Game-free tests of the held whale's mover clamp (whaleclamp.h).
#include "whaleclamp.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
using namespace mod::whaleclamp;
#define CHECK(x) do{if(!(x))throw std::runtime_error(std::string(#x)+" line "+std::to_string(__LINE__));}while(0)
int main(){try{
    const uint64_t W=0x7000,V=0x8000;
    CHECK(hold(W,1000,300,150,80)&&held()==1);
    // Far from the point: back onto the circle, toward where it was going; Z left alone.
    {double p[3]={1300,300,170};CHECK(clamp(W,p)&&std::fabs(p[0]-1080)<1e-9&&p[1]==300&&p[2]==170);}
    {double p[3]={1000,500,150};CHECK(clamp(W,p)&&std::fabs(p[1]-380)<1e-9);}
    // Inside the circle (a porter walking up is still reached): untouched.
    {double p[3]={1050,330,150};CHECK(!clamp(W,p)&&p[0]==1050&&p[1]==330);}
    // Another whale, or none held: untouched.
    {double p[3]={1300,300,170};CHECK(!clamp(V,p)&&p[0]==1300);}
    release(W);{double p[3]={1300,300,170};CHECK(!clamp(W,p)&&held()==0);}
    // The table: a whale held again updates its entry; full at MaxHeld.
    for(uint32_t i=0;i<MaxHeld;++i){CHECK(hold(0x10000+i,0,0,0,10));}
    CHECK(!hold(0x99999,0,0,0,10));CHECK(hold(0x10000,5,5,0,10)&&held()==MaxHeld);
    {double p[3]={100,5,0};CHECK(clamp(0x10000,p)&&std::fabs(p[0]-15)<1e-9);}
    releaseAll();CHECK(held()==0);
    // The site and the padding checks.
    {std::map<uint64_t,uint8_t> mem;const uint64_t B=0x140000000;for(size_t i=0;i<9;++i)mem[B+Site+i]=SiteBytes[i];for(int i=0;i<13;++i)mem[B+Pad+uint64_t(i)]=0xcc;
     const uint8_t w[3]={0x48,0x8b,0xf1};for(int i=0;i<3;++i)mem[B+0x2a50f38+uint64_t(i)]=w[i];
     mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;},B};
     CHECK(verify(s).empty());mem[B+Pad+5]=0x90;CHECK(verify(s).find("padding")!=std::string::npos);mem[B+Pad+5]=0xcc;
     mem[B+Site+6]=0xe8;CHECK(verify(s).find("mover call")!=std::string::npos);mem[B+Site+6]=SiteBytes[6];
     // install through a fake code space: two writes; one that fails undoes the one before it (nothing stays patched,
     // installed() is false), and uninstall() puts every byte back.
     struct FakeCode final:Code {
         std::map<uint64_t,uint8_t>& m;int failAt=-1,writes=0;uint8_t page[4096]{};
         explicit FakeCode(std::map<uint64_t,uint8_t>& mm):m(mm){}
         void read(uint64_t at,void* out,size_t n) override {for(size_t i=0;i<n;++i)static_cast<uint8_t*>(out)[i]=m.at(at+i);}
         void write(uint64_t at,const void* bytes,size_t n) override {
             if(writes++==failAt)throw std::runtime_error("code cannot be written");
             for(size_t i=0;i<n;++i)m[at+i]=static_cast<const uint8_t*>(bytes)[i];}
         uint8_t* thunks() override {return page;}};
     const auto before=mem;
     for(int k=0;k<2;++k){FakeCode code(mem);code.failAt=k;bool threw=false;
         try{install(s,code);}catch(const std::exception&){threw=true;}
         CHECK(threw&&!installed());CHECK(mem==before);}
     FakeCode code(mem);install(s,code);CHECK(installed()&&code.writes==2&&mem!=before);
     CHECK(mem[B+Pad]==0x49&&mem[B+Site]==0xe8&&mem[B+Site+8]==0x90);
     uninstall();CHECK(!installed()&&mem==before);}
    // The thunk: saves rax, rdx, r8, r9, aligns, passes rsi and the saved rdx, calls, restores, then the original three.
    {auto t=thunk(0x1122334455667788ull,0);
     const uint8_t head[]={0x50,0x52,0x41,0x50,0x41,0x51,0x48,0x83,0xec,0x28,0x48,0x89,0xf1,0x48,0x8b,0x54,0x24,0x38,0x48,0xb8};
     CHECK(std::memcmp(t.data(),head,sizeof head)==0);uint64_t f=0;std::memcpy(&f,t.data()+20,8);CHECK(f==0x1122334455667788ull);
     const uint8_t tail[]={0xff,0xd0,0x48,0x83,0xc4,0x28,0x41,0x59,0x41,0x58,0x5a,0x58,0x4c,0x89,0xf9,0xc5,0xf8,0x77,0xff,0x60,0x68};
     CHECK(t.size()==28+sizeof tail&&std::memcmp(t.data()+28,tail,sizeof tail)==0);}
    std::cout<<"whaleclamp tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
