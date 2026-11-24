#include "weaponslots.h"
#include <atomic>
#include <cstring>
#include <mutex>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::weaponslots {
const std::array<uint8_t,AllocatorLen>& allocatorBytes(){static const std::array<uint8_t,AllocatorLen> b{{
    0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0x58,0xd7,0x05,
    0x00,0x48,0x8b,0xe9,0x48,0x8b,0xcb,0x44,0x0f,0xb6,0xf2,0xe8,0xa8,0x9f,0x0e,0xff,0x33,0xf6,0x48,0x8d,0x7d,0x70,0x8b,0xc6,
    0x80,0x7f,0x12,0x5d,0x74,0x14,0x48,0xff,0xc0,0x48,0x81,0xc7,0x30,0x05,0x00,0x00,0x48,0x3d,0x20,0x01,0x00,0x00,0x7c,0xe8,
    0xeb,0x4e,0x48,0x63,0x45,0x10,0x44,0x8b,0xc6,0x85,0xc0,0x7e,0x35,0x48,0x8b,0x4d,0x18,0x4c,0x8b,0xc8,0x48,0x8b,0xd6,0x90,
    0x48,0x8b,0x01,0x44,0x3a,0x70,0x20,0x74,0x11,0x41,0xff,0xc0,0x48,0xff,0xc2,0x48,0x83,0xc1,0x08,0x49,0x3b,0xd1,0x7c,0xe8,
    0xeb,0x10,0x45,0x85,0xc0,0x78,0x0b,0x48,0x8b,0x45,0x18,0x49,0x63,0xc8,0x48,0x8b,0x34,0xc8,0x48,0x8b,0xd6,0x48,0x8b,0xcf,
    0xe8,0x9b,0x05,0x02,0x00,0x48,0x8b,0xf7,0x48,0x85,0xdb,0x74,0x08,0x48,0x8b,0xcb,0xe8,0x3b,0x9a,0x02,0xff,0x48,0x8b,0x5c,
    0x24,0x48,0x48,0x8b,0xc6,0x48,0x8b,0x6c,0x24,0x50,0x48,0x83,0xc4,0x20,0x41,0x5e,0x5f,0x5e,0xc3}};return b;}
std::string verify(const discovery::Sampler& s){
#ifdef MUTANT_WEAPONSLOTS_BYTES
    (void)s;return {};
#else
    std::array<uint8_t,AllocatorLen> a{};if(!s.readStrict(s.base+Allocator,a.data(),a.size())||a!=allocatorBytes())return "the allocator 0x2919f50 differs from build 13300582";
    std::array<uint8_t,5> i{};if(!s.readStrict(s.base+InlineSite,i.data(),i.size())||i!=InlineBytes)return "the inline scan's branch 0x294765a differs";
    std::array<uint8_t,12> p{};if(!s.readStrict(s.base+Pad,p.data(),p.size()))return "the padding 0x29470f2 is unreadable";
    for(auto c:p)if(c!=0xcc)return "the padding 0x29470f2 is in use";
    // The inline scan around the patched branch: the loop (free id 0x5d, stride 0x530, 0x120 slots) and the found branch.
    static const uint8_t loop[]={0x41,0x80,0x7f,0x12,0x5d,0x74,0x27,0x48,0xff,0xc0,0x49,0x81,0xc7,0x30,0x05,0x00,0x00,0x48,0x3d,0x20,0x01,0x00,0x00,0x7c,0xe7};
    uint8_t got[sizeof loop]{};if(!s.readStrict(s.base+0x2947641,got,sizeof got)||std::memcmp(got,loop,sizeof loop))return "the inline scan's loop 0x2947641 differs";
    static const uint8_t found[]={0x49,0x63,0x46,0x10};   // movsxd rax,[r14+0x10] at the found branch
    uint8_t f[4]{};if(!s.readStrict(s.base+InlineFound,f,4)||std::memcmp(f,found,4))return "the inline scan's found branch 0x294766f differs";
    return {};
#endif
}
std::vector<uint8_t> thunk(uint64_t base,uint64_t take){
    std::vector<uint8_t> t;auto b=[&](std::initializer_list<uint8_t> x){t.insert(t.end(),x);};
    auto imm=[&](uint64_t v){for(int i=0;i<8;++i)t.push_back(uint8_t(v>>(8*i)));};
    b({0x48,0x83,0xec,0x20});b({0x4c,0x89,0xf1});b({0x48,0xb8});imm(take);b({0xff,0xd0});b({0x48,0x83,0xc4,0x20});   // sub rsp,0x20; mov rcx,r14; call take
    b({0x48,0x85,0xc0});b({0x74,0x12});                                                                              // test rax,rax; jz exhausted
    b({0x49,0x89,0xc7});b({0x45,0x31,0xd2});b({0x48,0xb8});                                                          // mov r15,rax; xor r10d,r10d
#ifndef MUTANT_WEAPONSLOTS_THUNK
    imm(base+InlineFound);
#else
    imm(base+InlineResume);
#endif
    b({0xff,0xe0});
    b({0x48,0x85,0xdb});b({0x74,0x0c});b({0x48,0xb8});imm(base+InlineResume);b({0xff,0xe0});                          // exhausted: the original branch
    b({0x48,0xb8});imm(base+InlineExhausted);b({0xff,0xe0});
    return t;
}
bool Pool::owns(uint64_t slot)const{for(auto c:chunks_)if(slot>=c&&slot<c+uint64_t(ChunkSlots)*Stride&&(slot-c)%Stride==0)return true;return false;}
uint32_t freeInline(uint64_t system,const Ops& o){uint32_t n=0;for(uint32_t i=0;i<Count;++i)if(o.id(system+Slots+uint64_t(i)*Stride)==FreeId)++n;return n;}
uint64_t Pool::overflowTake(const Ops& o){
    for(auto c:chunks_)for(uint32_t i=0;i<ChunkSlots;++i){const uint64_t sl=c+uint64_t(i)*Stride;
#ifndef MUTANT_WEAPONSLOTS_FREEID
        if(o.id(sl)==FreeId)
#endif
            return sl;}
    const uint64_t c=o.newChunk?o.newChunk():0;if(!c)return 0;
    chunks_.push_back(c);return c;
}
uint64_t Pool::take(uint64_t system,const Ops& o){
#ifndef MUTANT_WEAPONSLOTS_INLINE
    for(uint32_t i=0;i<Count;++i){const uint64_t sl=system+Slots+uint64_t(i)*Stride;if(o.id(sl)==FreeId)return sl;}
#else
    (void)system;
#endif
    return overflowTake(o);
}
uint32_t Pool::inUse(const Ops& o)const{uint32_t n=0;for(auto c:chunks_)for(uint32_t i=0;i<ChunkSlots;++i)if(o.id(c+uint64_t(i)*Stride)!=FreeId)++n;return n;}
size_t Pool::trim(const Ops& o){
    size_t n=0;
    for(auto it=chunks_.begin();it!=chunks_.end();){bool free=true;
#ifndef MUTANT_WEAPONSLOTS_RELEASE
        for(uint32_t i=0;i<ChunkSlots&&free;++i)free=o.id(*it+uint64_t(i)*Stride)==FreeId;
#endif
        if(free){o.freeChunk(*it);it=chunks_.erase(it);++n;}else ++it;}
    return n;
}
std::string text(const Stats& st){
    std::ostringstream o;o<<"weapon slots "<<(st.inlineFree<0?std::string("unreadable"):std::to_string(st.inlineFree)+" free of 288");
    if(st.installed)o<<" + overflow "<<st.capacity<<" ("<<st.inUse<<" in use, "<<st.overflowTaken<<" handed out)";else o<<" (no overflow)";
    return o.str();
}

#ifdef _WIN32
namespace {
Pool pool;uint64_t imageBase=0;std::atomic<bool> on{false};std::atomic<uint32_t> taken{0};uint8_t* thunkCode=nullptr;
std::array<uint8_t,12> savedEntry{};std::array<uint8_t,5> savedInline{};std::array<uint8_t,12> savedPad{};
Ops nativeOps(){Ops o;
    o.id=[](uint64_t sl){return *reinterpret_cast<volatile uint8_t*>(sl+IdByte);};
    o.newChunk=[]()->uint64_t{void* p=VirtualAlloc(nullptr,size_t(ChunkSlots)*Stride,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);if(!p)return 0;
        std::memset(p,0,size_t(ChunkSlots)*Stride);const auto ctor=reinterpret_cast<void(*)(uint64_t)>(imageBase+CtorFn);
        for(uint32_t i=0;i<ChunkSlots;++i)ctor(reinterpret_cast<uint64_t>(p)+uint64_t(i)*Stride);
        return reinterpret_cast<uint64_t>(p);};
    o.freeChunk=[](uint64_t c){const auto dtor=reinterpret_cast<void(*)(uint64_t)>(imageBase+DtorFn);
        for(uint32_t i=0;i<ChunkSlots;++i)dtor(c+uint64_t(i)*Stride);VirtualFree(reinterpret_cast<void*>(c),0,MEM_RELEASE);};
    return o;}
void lock(uint64_t system){reinterpret_cast<void(*)(uint64_t)>(imageBase+LockFn)(system+LockField);}
void unlock(uint64_t system){reinterpret_cast<void(*)(uint64_t)>(imageBase+UnlockFn)(system+LockField);}
// The allocator 0x2919f50 again, with the overflow behind the 288 (the game's lock held throughout, as there).
uint64_t allocate(uint64_t system,uint8_t id){
    lock(system);const auto o=nativeOps();
    uint64_t sl=pool.take(system,o);
    if(sl){const bool over=pool.owns(sl);if(over)taken.fetch_add(1);
        uint64_t param=0;const int32_t n=*reinterpret_cast<int32_t*>(system+TableCount);const auto table=*reinterpret_cast<uint64_t**>(system+TableData);
        for(int32_t i=0;i<n&&table;++i)if(table[i]&&*reinterpret_cast<uint8_t*>(table[i]+ParamId)==id){param=table[i];break;}
        reinterpret_cast<void(*)(uint64_t,uint64_t)>(imageBase+SetupFn)(sl,param);}
    unlock(system);return sl;
}
// Called by the thunk at the inline scan's exhausted branch: the game holds the lock, the 288 are taken.
uint64_t overflowTake(uint64_t system){(void)system;const auto sl=pool.overflowTake(nativeOps());if(sl)taken.fetch_add(1);return sl;}
void writeCode(uint64_t at,const void* bytes,size_t n){
    DWORD old=0,ignored=0;if(!VirtualProtect(reinterpret_cast<void*>(at),n,PAGE_EXECUTE_READWRITE,&old))throw std::runtime_error("code cannot be written");
    std::memcpy(reinterpret_cast<void*>(at),bytes,n);VirtualProtect(reinterpret_cast<void*>(at),n,old,&ignored);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(at),n);}
std::array<uint8_t,12> absJump(uint64_t to){std::array<uint8_t,12> j{{0x48,0xb8}};std::memcpy(j.data()+2,&to,8);j[10]=0xff;j[11]=0xe0;return j;}
}
void install(discovery::Sampler& s){
    if(on.load())return;
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    imageBase=s.base;
    const auto code=thunk(s.base,reinterpret_cast<uint64_t>(&overflowTake));
    if(!thunkCode){thunkCode=static_cast<uint8_t*>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));if(!thunkCode)throw std::runtime_error("no memory for the thunk");}
    std::memcpy(thunkCode,code.data(),code.size());FlushInstructionCache(GetCurrentProcess(),thunkCode,code.size());
    std::memcpy(savedEntry.data(),reinterpret_cast<void*>(s.base+Allocator),12);std::memcpy(savedInline.data(),reinterpret_cast<void*>(s.base+InlineSite),5);
    std::memcpy(savedPad.data(),reinterpret_cast<void*>(s.base+Pad),12);
    const auto pad=absJump(reinterpret_cast<uint64_t>(thunkCode));writeCode(s.base+Pad,pad.data(),12);
    uint8_t jmp[5]={0xe9};const int32_t rel=int32_t(int64_t(Pad)-int64_t(InlineSite+5));std::memcpy(jmp+1,&rel,4);writeCode(s.base+InlineSite,jmp,5);
    const auto entry=absJump(reinterpret_cast<uint64_t>(&allocate));writeCode(s.base+Allocator,entry.data(),12);
    on.store(true);
}
void uninstall(){
    if(!on.exchange(false))return;
    writeCode(imageBase+Allocator,savedEntry.data(),12);writeCode(imageBase+InlineSite,savedInline.data(),5);writeCode(imageBase+Pad,savedPad.data(),12);
}
bool installed(){return on.load();}
Stats stats(const discovery::Sampler& s){Stats st;st.installed=on.load();uint64_t system=0;
    if(s.readStrict(s.base+SystemSlot,&system,8)&&system){Ops o;o.id=[&s](uint64_t sl){uint8_t v=0;s.readStrict(sl+IdByte,&v,1);return v;};
        st.inlineFree=freeInline(system,o);
        if(on.load()){lock(system);st.capacity=pool.capacity();st.inUse=pool.inUse(o);unlock(system);}}   // job threads grow the pool under that lock
    st.overflowTaken=taken.load();return st;}
size_t trim(const discovery::Sampler& s){uint64_t system=0;if(!on.load()||!s.readStrict(s.base+SystemSlot,&system,8)||!system||pool.chunks().empty())return 0;
    lock(system);const auto n=pool.trim(nativeOps());unlock(system);return n;}
#else
void install(discovery::Sampler&){throw std::runtime_error("the weapon slot overflow needs the game");}
void uninstall(){}
bool installed(){return false;}
Stats stats(const discovery::Sampler&){return {};}
size_t trim(const discovery::Sampler&){return 0;}
#endif
}
