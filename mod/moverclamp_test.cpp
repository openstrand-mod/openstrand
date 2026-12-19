// Game-free tests of the held catchers' mover clamp (moverclamp.h).
#include "xboxpins_test.h"
#include "moverclamp.h"
#include "codepatch_fake.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include "../common/test_support.h"
using namespace mod::moverclamp;
int main(){try{
    const uint64_t E=0x7000,F=0x8000;
    REQUIRE(hold(E,1211,315,20)&&holding(E)&&!holding(F)&&held()==1);
    {double p[2]={1145,295};REQUIRE(clamp(E,p));REQUIRE(std::fabs(std::hypot(p[0]-1211,p[1]-315)-20)<1e-9&&p[0]<1211);}   // pulled back toward the porter's side
    {double p[2]={1220,320};REQUIRE(!clamp(E,p)&&p[0]==1220);}    // inside: a porter walking up is still reached
    {double p[2]={1145,295};REQUIRE(!clamp(F,p)&&p[0]==1145);}    // not held: untouched
    release(E);{double p[2]={1145,295};REQUIRE(!clamp(E,p)&&held()==0);}
    for(uint32_t i=0;i<MaxHeld;++i){REQUIRE(hold(0x10000+i,0,0,5));}
    REQUIRE(!hold(0x99999,0,0,5));releaseAll();REQUIRE(held()==0);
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
    REQUIRE(!hasMover(s,En));
    put64(C2,B+0x3f00100);REQUIRE(hasMover(s,En));   // a class derived from LocomotionMover
    // The site, the padding and the owner load.
    put(B+Site,SiteBytes.data(),9);uint8_t cc[13];std::memset(cc,0xcc,13);put(B+Pad,cc,13);const uint8_t own[4]={0x4c,0x8b,0x76,0x48};put(B+OwnerLoad,own,4);
    put(B+SetSite,SetSiteBytes.data(),8);put(B+SetPad,cc,13);const uint8_t ent[3]={0x48,0x8b,0xf9};put(B+SetEntityLoad,ent,3);
    put(B+ActorSet,ActorSetBytes.data(),ActorSetBytes.size());
    put(B+OwnerSite,SetSiteBytes.data(),8);put(B+OwnerPad,cc,13);const uint8_t own3[4]={0x48,0x8b,0x79,0x48};put(B+OwnerEntityLoad,own3,4);
    put64(B+mod::game::DSCatcherGameActor::Vtable+ActorSetSlot,B+ActorSet);put64(B+mod::game::DSCatcherGameActor::Vtable+CatcherSetupSlot,B+CatcherActorSetup);
    REQUIRE(verify(s).empty());mem[B+Pad+4]=0;REQUIRE(verify(s).find("padding")!=std::string::npos);mem[B+Pad+4]=0xcc;
    mem[B+Site+5]=0xd0;REQUIRE(verify(s).find("commit")!=std::string::npos);mem[B+Site+5]=0xc8;
    mem[B+SetSite+3]=0x86;REQUIRE(verify(s).find("setter")!=std::string::npos);mem[B+SetSite+3]=0x87;
    mem[B+SetPad+7]=0;REQUIRE(verify(s).find("0x22d03bf")!=std::string::npos);mem[B+SetPad+7]=0xcc;REQUIRE(verify(s).empty());
    // The thunk: the pushes, the buffer, rcx = r14, the call, the reload, the pops, then the original store and ret.
    {auto t=thunk(0x1122334455667788ull);
     const uint8_t head[]={0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53,0x48,0x83,0xec,0x30,0xc5,0xf9,0x11,0x74,0x24,0x20,0x4c,0x89,0xf1,0x48,0x8d,0x54,0x24,0x20,0x48,0xb8};
     REQUIRE(std::memcmp(t.data(),head,sizeof head)==0);uint64_t f=0;std::memcpy(&f,t.data()+sizeof head,8);REQUIRE(f==0x1122334455667788ull);
     REQUIRE(std::memcmp(t.data()+t.size()-10,SiteBytes.data(),9)==0&&t.back()==0xc3);}
    {auto t=setThunk(0x99);const uint8_t head[]={0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53,0x48,0x83,0xec,0x30,0xc5,0xf9,0x11,0x44,0x24,0x20,0x48,0x89,0xf9};
     REQUIRE(std::memcmp(t.data(),head,sizeof head)==0&&std::memcmp(t.data()+t.size()-9,SetSiteBytes.data(),8)==0&&t.back()==0xc3);}
    mem[B+OwnerSite+3]=0x86;REQUIRE(verify(s).find("0x22e988f")!=std::string::npos);mem[B+OwnerSite+3]=0x87;
    mem[B+OwnerPad+5]=0;REQUIRE(verify(s).find("0x22e0c9b")!=std::string::npos);mem[B+OwnerPad+5]=0xcc;
    mem[B+OwnerEntityLoad+3]=0x40;REQUIRE(verify(s).find("0x22e97fa")!=std::string::npos);mem[B+OwnerEntityLoad+3]=0x48;REQUIRE(verify(s).empty());
    mem[B+ActorSet+7]=0x30;REQUIRE(verify(s).find("actor transform setter")!=std::string::npos);mem[B+ActorSet+7]=0x41;REQUIRE(verify(s).empty());
    // The catcher actor class's slot: it must be the setter now, and the class must be the catcher actor's.
    put64(B+mod::game::DSCatcherGameActor::Vtable+ActorSetSlot,B+0x22f8ae0);REQUIRE(verify(s).find("setter slot")!=std::string::npos);put64(B+mod::game::DSCatcherGameActor::Vtable+ActorSetSlot,B+ActorSet);
    put64(B+mod::game::DSCatcherGameActor::Vtable+CatcherSetupSlot,B+0x2fc2610);REQUIRE(verify(s).find("catcher actor class")!=std::string::npos);   // the Higgs actor's setup
    put64(B+mod::game::DSCatcherGameActor::Vtable+CatcherSetupSlot,B+CatcherActorSetup);REQUIRE(verify(s).empty());
    // install through a fake code space: seven writes; one that fails undoes those before it (nothing stays patched,
    // installed() is false), and uninstall() puts every byte back.
    {using FakeCode=mod::codepatch::MapMemory;
     static uint8_t page[4096];
     const auto before=mem;
     for(int k=0;k<7;++k){FakeCode code(mem);mod::hotload::PatchTable table;code.failAt=k;bool threw=false;
         try{install(s,Code{&code,&table,page});}catch(const std::exception&){threw=true;}
         REQUIRE(threw&&!installed());REQUIRE(mem==before);REQUIRE(table.all().empty());}
     FakeCode code(mem);mod::hotload::PatchTable table;install(s,Code{&code,&table,page});REQUIRE(installed()&&code.writes==7&&mem!=before);
     REQUIRE(mem[B+Pad]==0x49&&mem[B+Site]==0xe8&&mem[B+SetSite]==0xe8&&mem[B+OwnerSite]==0xe8);
     uninstall();REQUIRE(!installed()&&mem==before);}
    // The Xbox app's build: its own bytes for the commit (the owner in rsi, the position in xmm8, eight bytes), the owner load and the
    // actor setter pass; the pinned bytes do not; the third writer has no code there and is not checked or patched; the thunk
    // takes rsi and xmm8; five writes install (two thunks, two sites, the slot).
    {REQUIRE(pinTable().size()==5&&mod::xboxpins::withXbox(pinTable())==3&&mod::xboxpins::problems(pinTable()).empty());
     REQUIRE(ownerPinTable().size()==2);for(const auto& p:ownerPinTable())REQUIRE(p.builds.size()==1&&p.builds[0].bytes.empty());
     std::map<uint64_t,uint8_t> xm;
     auto putx=[&](uint64_t a,const std::vector<int16_t>& v){for(size_t i=0;i<v.size();++i)xm[a+i]=uint8_t(v[i]);};
     for(const auto& p:pinTable()){std::vector<int16_t> v=p.bytes;for(const auto& b:p.builds)if(std::string(b.build)=="xbox")v=b.bytes;putx(B+p.rva,v);}
     for(int i=0;i<13;++i){xm[B+Pad+uint64_t(i)]=0xcc;xm[B+SetPad+uint64_t(i)]=0xcc;}
     auto put8=[&](uint64_t a,uint64_t v){for(int i=0;i<8;++i)xm[a+uint64_t(i)]=uint8_t(v>>(8*i));};
     put8(B+mod::game::DSCatcherGameActor::Vtable+ActorSetSlot,B+ActorSet);put8(B+mod::game::DSCatcherGameActor::Vtable+CatcherSetupSlot,B+CatcherActorSetup);
     static const mod::image::Run runs[]={{0x1000,0x1000,0x7ff0000}};static const mod::image::Map xmap{"xbox","00",runs,1};
     auto rdx=[&](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto it=xm.find(a+i);if(it==xm.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;};
     mod::discovery::Sampler xs{rdx,mod::image::Base(B,&xmap)},ps{rdx,B};
     REQUIRE(verify(xs).empty()&&!verify(ps).empty());   // (the pinned build's own pins are not in this image)
     xm[B+Site+3]=0xb6;REQUIRE(verify(xs).find("commit")!=std::string::npos);xm[B+Site+3]=0x86;   // the pinned store's modrm is not the Xbox's
     for(size_t i=0;i<9;++i)xm[B+Site+i]=SiteBytes[i];REQUIRE(verify(xs).find("commit")!=std::string::npos);
     for(size_t i=0;i<8;++i)xm[B+Site+i]=XboxSiteBytes[i];xm[B+Site+8]=0;
     xm[B+OwnerLoad]=0x4c;REQUIRE(verify(xs).find("owner")!=std::string::npos);xm[B+OwnerLoad]=0x49;
     xm[B+ActorSet+24]=0x8b;REQUIRE(verify(xs).find("actor transform setter")!=std::string::npos);xm[B+ActorSet+24]=0x8d;
     xm[B+SetPad+2]=0;REQUIRE(verify(xs).find("0x22d03bf")!=std::string::npos);xm[B+SetPad+2]=0xcc;REQUIRE(verify(xs).empty());
     using FakeCode=mod::codepatch::MapMemory;static uint8_t page[4096];const auto before=xm;
     for(int k=0;k<5;++k){FakeCode code(xm);mod::hotload::PatchTable table;code.failAt=k;bool threw=false;
         try{install(xs,Code{&code,&table,page});}catch(const std::exception&){threw=true;}
         REQUIRE(threw&&!installed());REQUIRE(xm==before);}
     FakeCode code(xm);mod::hotload::PatchTable table;install(xs,Code{&code,&table,page});
     REQUIRE(installed()&&code.writes==5&&xm[B+Site]==0xe8&&xm[B+Site+5]==0x90&&xm[B+Site+7]==0x90&&xm[B+SetSite]==0xe8&&xm[B+Pad]==0x49);
     REQUIRE(xm.count(B+OwnerSite)==0&&xm.count(B+OwnerPad)==0);   // the third writer is not touched
     // the first thunk saved and reloaded xmm8, took the entity from rsi, and ends with the Xbox store
     REQUIRE(page[15]==0xc5&&page[16]==0x79&&page[17]==0x11&&page[21]==0x48&&page[22]==0x89&&page[23]==0xf1);
     uninstall();REQUIRE(!installed()&&xm==before);
     const auto tx=thunk(0x1122334455667788ull,true),tp=thunk(0x1122334455667788ull);
     REQUIRE(tx.size()==tp.size()-1&&std::memcmp(tx.data()+tx.size()-9,XboxSiteBytes.data(),8)==0&&tx.back()==0xc3);
     REQUIRE(tx[22]==0x89&&tx[23]==0xf1&&tx[21]==0x48&&tp[21]==0x4c&&tp[22]==0x89&&tp[23]==0xf1);}
    // Only catcher actors are held (live sc4: a Higgs and soldiers share the setter): a Higgs-class actor is not one.
    {const uint64_t Cat=0x21000000,Hig=0x21001000;put64(Cat,B+mod::game::DSCatcherGameActor::Vtable);put64(Hig,B+0x3e2b738);
     REQUIRE(catcherActor(s,Cat));REQUIRE(!catcherActor(s,Hig));REQUIRE(!catcherActor(s,0));}
    // A non-catcher actor through setActor (were it ever to reach it) with a held point nearby: the same bytes as the game's copy.
    {alignas(16) uint8_t other[0x80],ref[0x80];alignas(16) uint8_t src[0x40];for(int i=0;i<0x80;++i)other[i]=ref[i]=uint8_t(i*7);
     double p[3]={1146,323,151};std::memcpy(src,p,24);for(int i=24;i<0x40;++i)src[i]=uint8_t(i);
     alignas(16) uint8_t held[0x80]{};REQUIRE(hold(reinterpret_cast<uint64_t>(held),1176,336,DefaultRadius));
     setActor(reinterpret_cast<uint64_t>(other),src);std::memcpy(ref+0x28,src,24);std::memcpy(ref+0x40,src+24,36);   // what 0x22f8aa0 writes
     REQUIRE(std::memcmp(other,ref,0x80)==0);release(reinterpret_cast<uint64_t>(held));}
    // setActor: the place and the basis copied as the game's setter does; a held actor's place clamped (default 10 m).
    {alignas(16) uint8_t actor[0x80]{};alignas(16) uint8_t src[0x40]{};double p[3]={1145,295,149};std::memcpy(src,p,24);float b0=1.f;std::memcpy(src+24,&b0,4);
     const uint64_t A=reinterpret_cast<uint64_t>(actor);
     setActor(A,src);double got[3];std::memcpy(got,actor+ActorPlace,24);float gb=0;std::memcpy(&gb,actor+ActorBasis,4);REQUIRE(got[0]==1145&&got[2]==149&&gb==1.f);
     REQUIRE(hold(A,1170,337,DefaultRadius));setActor(A,src);std::memcpy(got,actor+ActorPlace,24);REQUIRE(std::fabs(std::hypot(got[0]-1170,got[1]-337)-10)<1e-9&&got[2]==149);
     release(A);}
    std::cout<<"moverclamp tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
