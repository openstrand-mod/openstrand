// Game-free tests of the weapon slot overflow pool (weaponslots.h): the pool's logic over fake memory, the byte checks
// and the thunk's jumps.
#include "weaponslots.h"
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
using namespace mod::weaponslots;
#define CHECK(x) do{if(!(x))throw std::runtime_error(std::string(#x)+" line "+std::to_string(__LINE__));}while(0)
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
    {Fake f;Pool p;auto o=f.ops();const auto sl=p.take(Fake::System,o);CHECK(sl==Fake::System+Slots&&f.made==0&&p.capacity()==0);}
    // The 288 taken: a chunk is made and its slots are handed out one by one (a slot in use is never handed out twice).
    {Fake f;f.fillInline();Pool p;auto o=f.ops();
     std::vector<uint64_t> got;for(uint32_t i=0;i<ChunkSlots+3;++i){const auto sl=p.take(Fake::System,o);CHECK(sl&&p.owns(sl));f.ids[sl]=0x3b;got.push_back(sl);}
     CHECK(f.made==2&&p.capacity()==2*ChunkSlots&&p.inUse(o)==ChunkSlots+3);
     for(size_t i=0;i<got.size();++i)for(size_t j=i+1;j<got.size();++j)CHECK(got[i]!=got[j]);
     // A slot given back (id 0x5d again, as 0x2936f60 does) is handed out again before a new chunk.
     f.ids[got[5]]=FreeId;CHECK(p.take(Fake::System,o)==got[5]&&f.made==2);
     // A freed inline slot wins over the overflow.
     f.ids[Fake::System+Slots+7*Stride]=FreeId;CHECK(p.take(Fake::System,o)==Fake::System+Slots+7*Stride);
     // trim gives back only chunks with every slot free.
     CHECK(p.trim(o)==0&&f.freed.empty());
     for(uint32_t i=ChunkSlots;i<got.size();++i)f.ids[got[i]]=FreeId;
     CHECK(p.trim(o)==1&&f.freed.size()==1&&p.capacity()==ChunkSlots);
     CHECK(freeInline(Fake::System,o)==1);}
    // No memory for a chunk: null, as the game's own scan gives.
    {Fake f;f.fillInline();f.noMemory=true;Pool p;auto o=f.ops();CHECK(p.take(Fake::System,o)==0);}
    // The thunk: the overflow's slot continues at the found branch with r15, none at the original branch.
    {const uint64_t base=0x140000000,take=0x7ff000001234;auto t=thunk(base,take);
     auto at=[&](size_t i){uint64_t v=0;std::memcpy(&v,t.data()+i,8);return v;};
     CHECK(at(9)==take);
     CHECK(t[26]==0x74&&t[27]==0x12);   // jz exhausted
     CHECK(t[28]==0x49&&t[29]==0x89&&t[30]==0xc7&&at(36)==base+InlineFound);
     CHECK(t[46]==0x48&&t[47]==0x85&&t[48]==0xdb&&t[49]==0x74&&t[50]==0x0c&&at(53)==base+InlineResume&&at(65)==base+InlineExhausted);
     CHECK(size_t(28+0x12)==46&&size_t(51+0x0c)==63&&t.size()==75);}
    // The byte checks: the pinned bytes pass, any change is refused.
    {std::map<uint64_t,uint8_t> mem;const uint64_t B=0x140000000;
     auto put=[&](uint64_t a,const uint8_t* b,size_t n){for(size_t i=0;i<n;++i)mem[a+i]=b[i];};
     put(B+Allocator,allocatorBytes().data(),AllocatorLen);put(B+InlineSite,InlineBytes.data(),5);
     uint8_t pad[12];std::memset(pad,0xcc,12);put(B+Pad,pad,12);
     const uint8_t loop[]={0x41,0x80,0x7f,0x12,0x5d,0x74,0x27,0x48,0xff,0xc0,0x49,0x81,0xc7,0x30,0x05,0x00,0x00,0x48,0x3d,0x20,0x01,0x00,0x00,0x7c,0xe7};put(B+0x2947641,loop,sizeof loop);
     const uint8_t found[]={0x49,0x63,0x46,0x10};put(B+InlineFound,found,4);
     mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;},B};
     CHECK(verify(s).empty());
     mem[B+Pad+3]=0x90;CHECK(verify(s).find("padding")!=std::string::npos);mem[B+Pad+3]=0xcc;
     mem[B+Allocator+0x31]=0x5e;CHECK(verify(s).find("allocator")!=std::string::npos);}
    std::cout<<"weaponslots tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
