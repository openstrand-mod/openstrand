// Game-free tests of the weapon slot overflow pool (weaponslots.h): the pool's logic over fake memory, the byte checks
// and the thunk's jumps.
#include "weaponslots.h"
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include "../common/test_support.h"
#include "fakexbox.h"
using namespace mod::weaponslots;
namespace {
struct Fake {
    std::map<uint64_t,uint8_t> ids;uint64_t next=0x10000000;std::vector<uint64_t> freed;unsigned made=0;bool noMemory=false;
    static constexpr uint64_t System=0x1000000;
    Fake(){for(uint32_t i=0;i<Count;++i)ids[System+Slots+uint64_t(i)*Stride]=FreeId;}
    Ops ops(){Ops o;o.id=[this](uint64_t sl){auto it=ids.find(sl);if(it==ids.end())throw std::runtime_error("read outside any slot");return it->second;};
        o.newChunk=[this]()->uint64_t{if(noMemory)return 0;const auto c=next;next+=0x100000;++made;for(uint32_t i=0;i<ChunkSlots;++i)ids[c+uint64_t(i)*Stride]=FreeId;return c;};
        o.freeChunk=[this](uint64_t c){freed.push_back(c);for(uint32_t i=0;i<ChunkSlots;++i)ids.erase(c+uint64_t(i)*Stride);};return o;}
    void fillInline(){for(uint32_t i=0;i<Count;++i)ids[System+Slots+uint64_t(i)*Stride]=0x3b;}
};
}
int main(){try{
    // The 288 first: a free slot of the system is handed out before any chunk is made.
    {Fake f;Pool p;auto o=f.ops();const auto sl=p.take(Fake::System,o);REQUIRE(sl==Fake::System+Slots&&f.made==0&&p.capacity()==0);}
    // The 288 taken: a chunk is made and its slots are handed out one by one (a slot in use is never handed out twice).
    {Fake f;f.fillInline();Pool p;auto o=f.ops();
     std::vector<uint64_t> got;for(uint32_t i=0;i<ChunkSlots+3;++i){const auto sl=p.take(Fake::System,o);REQUIRE(sl&&p.owns(sl));f.ids[sl]=0x3b;got.push_back(sl);}
     REQUIRE(f.made==2&&p.capacity()==2*ChunkSlots&&p.inUse(o)==ChunkSlots+3);
     for(size_t i=0;i<got.size();++i)for(size_t j=i+1;j<got.size();++j)REQUIRE(got[i]!=got[j]);
     // A slot given back (id 0x5d again, as 0x2936f60 does) is handed out again before a new chunk.
     f.ids[got[5]]=FreeId;REQUIRE(p.take(Fake::System,o)==got[5]&&f.made==2);
     // A freed inline slot wins over the overflow.
     f.ids[Fake::System+Slots+7*Stride]=FreeId;REQUIRE(p.take(Fake::System,o)==Fake::System+Slots+7*Stride);
     // trim gives back only chunks with every slot free.
     REQUIRE(p.trim(o)==0&&f.freed.empty());
     for(uint32_t i=ChunkSlots;i<got.size();++i)f.ids[got[i]]=FreeId;
     REQUIRE(p.trim(o)==1&&f.freed.size()==1&&p.capacity()==ChunkSlots);
     REQUIRE(freeInline(Fake::System,o)==1);}
    // No memory for a chunk: null, as the game's own scan gives.
    {Fake f;f.fillInline();f.noMemory=true;Pool p;auto o=f.ops();REQUIRE(p.take(Fake::System,o)==0);}
    // The thunk: the overflow's slot continues at the found branch with r15, none at the original branch.
    {const uint64_t base=0x140000000,take=0x7ff000001234;auto t=thunk(base,take);
     auto at=[&](size_t i){uint64_t v=0;std::memcpy(&v,t.data()+i,8);return v;};
     REQUIRE(at(9)==take);
     REQUIRE(t[26]==0x74&&t[27]==0x12);   // jz exhausted
     REQUIRE(t[28]==0x49&&t[29]==0x89&&t[30]==0xc7&&at(36)==base+InlineFound);
     REQUIRE(t[46]==0x48&&t[47]==0x85&&t[48]==0xdb&&t[49]==0x74&&t[50]==0x0c&&at(53)==base+InlineResume&&at(65)==base+InlineExhausted);
     REQUIRE(size_t(28+0x12)==46&&size_t(51+0x0c)==63&&t.size()==75);}
    // The byte checks: the pinned bytes pass, any change is refused.
    {std::map<uint64_t,uint8_t> mem;const uint64_t B=0x140000000;
     auto put=[&](uint64_t a,const uint8_t* b,size_t n){for(size_t i=0;i<n;++i)mem[a+i]=b[i];};
     put(B+Allocator,allocatorBytes().data(),AllocatorLen);put(B+InlineSite,InlineBytes.data(),5);
     uint8_t pad[12];std::memset(pad,0xcc,12);put(B+Pad,pad,12);
     const uint8_t loop[]={0x41,0x80,0x7f,0x12,0x5d,0x74,0x27,0x48,0xff,0xc0,0x49,0x81,0xc7,0x30,0x05,0x00,0x00,0x48,0x3d,0x20,0x01,0x00,0x00,0x7c,0xe7};put(B+0x2947641,loop,sizeof loop);
     const uint8_t found[]={0x49,0x63,0x46,0x10};put(B+InlineFound,found,4);
     mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;},B};
     REQUIRE(verify(s).empty());
     mem[B+Pad+3]=0x90;REQUIRE(verify(s).find("padding")!=std::string::npos);mem[B+Pad+3]=0xcc;
     mem[B+Allocator+0x31]=0x5e;REQUIRE(verify(s).find("allocator")!=std::string::npos);}
    // The Xbox build: the allocator (with the lock imports), the setup and the constructor by their own bytes; no inline copy of
    // the scan is asked for there; the lock and unlock are the two imports the allocator calls.
    {namespace fx=mod::fakexbox;
     auto sites=[]{return std::vector<fx::Site>{{Allocator,0x2a100a0,XboxAllocatorLen},{SetupFn,0x2a1a1e0,16},{CtorFn,0x2a19c00,16}};};
     auto image=[&](fx::Image& im){for(const auto& p:pins())im.put(p);
         auto w32=[&](uint64_t at,uint32_t v){for(int i=0;i<4;++i)im.mem[at+i]=uint8_t(v>>(8*i));};
         w32(0x2a100a0+XboxLockDisp,0x13fc467);w32(0x2a100a0+XboxSetupRel,0xa0ab);w32(0x2a100a0+XboxUnlockDisp,0x13fc3f2);};
     {fx::Image im(sites());image(im);REQUIRE(verify(im.sampler).empty());
      uint64_t lock=0,unlock=0;REQUIRE(xboxImports(im.sampler,lock,unlock));
      REQUIRE(lock==im.sampler.base.address()+0x3e0c530&&unlock==im.sampler.base.address()+0x3e0c538);}
     // A changed byte of the allocator, the setup or the constructor is refused; so is a lock that is not an import call.
     {fx::Image im(sites());image(im);im.mem[0x2a100a0+0x31]^=1;REQUIRE(verify(im.sampler).find("allocator")!=std::string::npos);}
     {fx::Image im(sites());image(im);im.mem[0x2a1a1e0+3]^=1;REQUIRE(verify(im.sampler).find("setup")!=std::string::npos);}
     {fx::Image im(sites());image(im);im.mem[0x2a19c00+5]^=1;REQUIRE(verify(im.sampler).find("constructor")!=std::string::npos);}
     {fx::Image im(sites());image(im);im.mem[0x2a100a0+XboxLockDisp-1]=0xe8;uint64_t l,u;REQUIRE(!xboxImports(im.sampler,l,u));}
     // The pinned build's bytes at the Xbox build's allocator are refused (a different compile).
     {fx::Image im(sites());for(size_t i=0;i<AllocatorLen;++i)im.mem[0x2a100a0+i]=allocatorBytes()[i];REQUIRE(!verify(im.sampler).empty());}}
    // The Xbox build's slot destruction: its five calls, in its system destructor's order and with its offsets; every slot of a chunk.
    {XboxDestroy d;std::vector<std::pair<char,uint64_t>> log;const uint64_t slot=0x30000000;
     std::map<uint64_t,uint64_t> mem{{slot+0x470,0x111},{slot+8,0x222}};
     d.read=[&](uint64_t a){return mem.at(a);};
     d.records=[&](uint64_t a){log.push_back({'r',a});};d.assets=[&](uint64_t a){log.push_back({'p',a});};d.ammo=[&](uint64_t a){log.push_back({'a',a});};
     d.cues=[&](uint64_t a){log.push_back({'c',a});};d.release=[&](uint64_t a){log.push_back({'f',a});};
     destroySlotXbox(slot,d);
     const std::vector<std::pair<char,uint64_t>> want={{'r',slot+0x510},{'f',0x111},{'p',slot+0x3b0},{'a',slot+0x320},{'a',slot+0x308},{'c',slot+0x2e8},{'f',0x222}};
     REQUIRE(log==want);
     log.clear();mem.clear();for(uint32_t i=0;i<ChunkSlots;++i){const uint64_t sl=slot+uint64_t(i)*Stride;mem[sl+0x470]=1;mem[sl+8]=2;}
     destroyChunkXbox(slot,d);REQUIRE(log.size()==size_t(ChunkSlots)*want.size()&&log[want.size()].second==slot+Stride+0x510&&log.back().second==2);}
    // Those five functions are checked by their first bytes where the build has them, and refused otherwise.
    {namespace fx=mod::fakexbox;
     auto image=[&](fx::Image& im){for(const auto& p:xboxDestroyPins())im.bytes(p.at.rva,p.bytes);};
     {fx::Image im;image(im);REQUIRE(xboxDestroyWhy(im.sampler).empty());}
     for(const auto& p:xboxDestroyPins()){fx::Image im;image(im);im.mem[p.at.rva+2]^=1;REQUIRE(!xboxDestroyWhy(im.sampler).empty());}
     {fx::Image im;REQUIRE(!xboxDestroyWhy(im.sampler).empty());}}
    std::cout<<"weaponslots tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
