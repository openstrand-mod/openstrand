// Game-free tests of the held catchers' mover clamp (moverclamp.h).
#include "moverclamp.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
using namespace mod::moverclamp;
#define CHECK(x) do{if(!(x))throw std::runtime_error(std::string(#x)+" line "+std::to_string(__LINE__));}while(0)
int main(){try{
    const uint64_t E=0x7000,F=0x8000;
    CHECK(hold(E,1211,315,20)&&holding(E)&&!holding(F)&&held()==1);
    {double p[2]={1145,295};CHECK(clamp(E,p));CHECK(std::fabs(std::hypot(p[0]-1211,p[1]-315)-20)<1e-9&&p[0]<1211);}   // pulled back toward the porter's side
    {double p[2]={1220,320};CHECK(!clamp(E,p)&&p[0]==1220);}    // inside: a porter walking up is still reached
    {double p[2]={1145,295};CHECK(!clamp(F,p)&&p[0]==1145);}    // not held: untouched
    release(E);{double p[2]={1145,295};CHECK(!clamp(E,p)&&held()==0);}
    for(uint32_t i=0;i<MaxHeld;++i){CHECK(hold(0x10000+i,0,0,5));}
    CHECK(!hold(0x99999,0,0,5));releaseAll();CHECK(held()==0);
    // The fake game: an entity with components, one of LocomotionMover's class (or derived), checks and bytes.
    std::map<uint64_t,uint8_t> mem;const uint64_t B=0x140000000;
    auto put=[&](uint64_t a,const void* v,size_t n){for(size_t i=0;i<n;++i)mem[a+i]=static_cast<const uint8_t*>(v)[i];};
    auto put64=[&](uint64_t a,uint64_t v){put(a,&v,8);};
    mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;},B};
    auto getter=[&](uint64_t vt,uint64_t fn,uint64_t type){put64(B+vt,B+fn);int32_t disp=int32_t(int64_t(B+type)-int64_t(B+fn+7));uint8_t c[8]={0x48,0x8d,0x05,0,0,0,0,0xc3};std::memcpy(c+3,&disp,4);put(B+fn,c,8);};
    const uint16_t lo=500,span=4;put(B+MoverType,&lo,2);put(B+MoverType+2,&span,2);
    getter(0x3f00000,0x3000000,0x4f00000);const uint16_t other=900;put(B+0x4f00000,&other,2);
    getter(0x3f00100,0x3000100,0x4f00100);const uint16_t derived=502;put(B+0x4f00100,&derived,2);
    const uint64_t En=0x20000000,Arr=En+0x1000,C1=En+0x2000,C2=En+0x3000;
    int32_t n=2;put(En+0x90,&n,4);put64(En+0x98,Arr);put64(Arr,C1);put64(Arr+8,C2);put64(C1,B+0x3f00000);put64(C2,B+0x3f00000);
    CHECK(!hasMover(s,En));
    put64(C2,B+0x3f00100);CHECK(hasMover(s,En));   // a class derived from LocomotionMover
    // The site, the padding and the owner load.
    put(B+Site,SiteBytes.data(),9);uint8_t cc[13];std::memset(cc,0xcc,13);put(B+Pad,cc,13);const uint8_t own[4]={0x4c,0x8b,0x76,0x48};put(B+OwnerLoad,own,4);
    put(B+SetSite,SetSiteBytes.data(),8);put(B+SetPad,cc,13);const uint8_t ent[3]={0x48,0x8b,0xf9};put(B+SetEntityLoad,ent,3);
    put(B+ActorSet,ActorSetBytes.data(),ActorSetBytes.size());
    put(B+OwnerSite,SetSiteBytes.data(),8);put(B+OwnerPad,cc,13);const uint8_t own3[4]={0x48,0x8b,0x79,0x48};put(B+OwnerEntityLoad,own3,4);
    put64(B+mod::game::DSCatcherGameActor::Vtable+ActorSetSlot,B+ActorSet);put64(B+mod::game::DSCatcherGameActor::Vtable+CatcherSetupSlot,B+CatcherActorSetup);
    CHECK(verify(s).empty());mem[B+Pad+4]=0;CHECK(verify(s).find("padding")!=std::string::npos);mem[B+Pad+4]=0xcc;
    mem[B+Site+5]=0xd0;CHECK(verify(s).find("commit")!=std::string::npos);mem[B+Site+5]=0xc8;
    mem[B+SetSite+3]=0x86;CHECK(verify(s).find("setter")!=std::string::npos);mem[B+SetSite+3]=0x87;
    mem[B+SetPad+7]=0;CHECK(verify(s).find("0x22d03bf")!=std::string::npos);mem[B+SetPad+7]=0xcc;CHECK(verify(s).empty());
    // The thunk: the pushes, the buffer, rcx = r14, the call, the reload, the pops, then the original store and ret.
    {auto t=thunk(0x1122334455667788ull);
     const uint8_t head[]={0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53,0x48,0x83,0xec,0x30,0xc5,0xf9,0x11,0x74,0x24,0x20,0x4c,0x89,0xf1,0x48,0x8d,0x54,0x24,0x20,0x48,0xb8};
     CHECK(std::memcmp(t.data(),head,sizeof head)==0);uint64_t f=0;std::memcpy(&f,t.data()+sizeof head,8);CHECK(f==0x1122334455667788ull);
     CHECK(std::memcmp(t.data()+t.size()-10,SiteBytes.data(),9)==0&&t.back()==0xc3);}
    {auto t=setThunk(0x99);const uint8_t head[]={0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53,0x48,0x83,0xec,0x30,0xc5,0xf9,0x11,0x44,0x24,0x20,0x48,0x89,0xf9};
     CHECK(std::memcmp(t.data(),head,sizeof head)==0&&std::memcmp(t.data()+t.size()-9,SetSiteBytes.data(),8)==0&&t.back()==0xc3);}
    mem[B+OwnerSite+3]=0x86;CHECK(verify(s).find("0x22e988f")!=std::string::npos);mem[B+OwnerSite+3]=0x87;
    mem[B+OwnerPad+5]=0;CHECK(verify(s).find("0x22e0c9b")!=std::string::npos);mem[B+OwnerPad+5]=0xcc;
    mem[B+OwnerEntityLoad+3]=0x40;CHECK(verify(s).find("0x22e97fa")!=std::string::npos);mem[B+OwnerEntityLoad+3]=0x48;CHECK(verify(s).empty());
    mem[B+ActorSet+7]=0x30;CHECK(verify(s).find("actor transform setter")!=std::string::npos);mem[B+ActorSet+7]=0x41;CHECK(verify(s).empty());
    // The catcher actor class's slot: it must be the setter now, and the class must be the catcher actor's.
    put64(B+mod::game::DSCatcherGameActor::Vtable+ActorSetSlot,B+0x22f8ae0);CHECK(verify(s).find("setter slot")!=std::string::npos);put64(B+mod::game::DSCatcherGameActor::Vtable+ActorSetSlot,B+ActorSet);
    put64(B+mod::game::DSCatcherGameActor::Vtable+CatcherSetupSlot,B+0x2fc2610);CHECK(verify(s).find("catcher actor class")!=std::string::npos);   // the Higgs actor's setup
    put64(B+mod::game::DSCatcherGameActor::Vtable+CatcherSetupSlot,B+CatcherActorSetup);CHECK(verify(s).empty());
    // install through a fake code space: seven writes; one that fails undoes those before it (nothing stays patched,
    // installed() is false), and uninstall() puts every byte back.
    {struct FakeCode final:Code {
         std::map<uint64_t,uint8_t>& m;int failAt=-1,writes=0;uint8_t page[4096]{};
         explicit FakeCode(std::map<uint64_t,uint8_t>& mm):m(mm){}
         void read(uint64_t at,void* out,size_t n) override {for(size_t i=0;i<n;++i)static_cast<uint8_t*>(out)[i]=m.at(at+i);}
         void write(uint64_t at,const void* bytes,size_t n) override {
             if(writes++==failAt)throw std::runtime_error("code cannot be written");
             for(size_t i=0;i<n;++i)m[at+i]=static_cast<const uint8_t*>(bytes)[i];}
         uint8_t* thunks() override {return page;}};
     const auto before=mem;
     for(int k=0;k<7;++k){FakeCode code(mem);code.failAt=k;bool threw=false;
         try{install(s,code);}catch(const std::exception&){threw=true;}
         CHECK(threw&&!installed());CHECK(mem==before);}
     FakeCode code(mem);install(s,code);CHECK(installed()&&code.writes==7&&mem!=before);
     CHECK(mem[B+Pad]==0x49&&mem[B+Site]==0xe8&&mem[B+SetSite]==0xe8&&mem[B+OwnerSite]==0xe8);
     uninstall();CHECK(!installed()&&mem==before);}
    // Only catcher actors are held (live sc4: a Higgs and soldiers share the setter): a Higgs-class actor is not one.
    {const uint64_t Cat=0x21000000,Hig=0x21001000;put64(Cat,B+mod::game::DSCatcherGameActor::Vtable);put64(Hig,B+0x3e2b738);
     CHECK(catcherActor(s,Cat));CHECK(!catcherActor(s,Hig));CHECK(!catcherActor(s,0));}
    // A non-catcher actor through setActor (were it ever to reach it) with a held point nearby: the same bytes as the game's copy.
    {alignas(16) uint8_t other[0x80],ref[0x80];alignas(16) uint8_t src[0x40];for(int i=0;i<0x80;++i)other[i]=ref[i]=uint8_t(i*7);
     double p[3]={1146,323,151};std::memcpy(src,p,24);for(int i=24;i<0x40;++i)src[i]=uint8_t(i);
     alignas(16) uint8_t held[0x80]{};CHECK(hold(reinterpret_cast<uint64_t>(held),1176,336,DefaultRadius));
     setActor(reinterpret_cast<uint64_t>(other),src);std::memcpy(ref+0x28,src,24);std::memcpy(ref+0x40,src+24,36);   // what 0x22f8aa0 writes
     CHECK(std::memcmp(other,ref,0x80)==0);release(reinterpret_cast<uint64_t>(held));}
    // setActor: the place and the basis copied as the game's setter does; a held actor's place clamped (default 10 m).
    {alignas(16) uint8_t actor[0x80]{};alignas(16) uint8_t src[0x40]{};double p[3]={1145,295,149};std::memcpy(src,p,24);float b0=1.f;std::memcpy(src+24,&b0,4);
     const uint64_t A=reinterpret_cast<uint64_t>(actor);
     setActor(A,src);double got[3];std::memcpy(got,actor+ActorPlace,24);float gb=0;std::memcpy(&gb,actor+ActorBasis,4);CHECK(got[0]==1145&&got[2]==149&&gb==1.f);
     CHECK(hold(A,1170,337,DefaultRadius));setActor(A,src);std::memcpy(got,actor+ActorPlace,24);CHECK(std::fabs(std::hypot(got[0]-1170,got[1]-337)-10)<1e-9&&got[2]==149);
     release(A);}
    std::cout<<"moverclamp tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
