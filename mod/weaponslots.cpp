#include "codepins.h"
#include "image.h"
#include "weaponslots.h"
#include "codepatch.h"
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
// The Xbox build's allocator (0x2a100a0 there): the same function, with the game's lock taken and given back through two
// imported functions (call [rip+disp], where the pinned build calls its own thunks) and the setup call's own place.
// -1: the rip displacement of the two imports and the setup call's rel32.
const std::vector<int16_t>& xboxAllocatorBytes(){static const std::vector<int16_t> b=[]{
    const uint8_t raw[XboxAllocatorLen]={
        0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0x58,0xd7,0x05,
        0x00,0x48,0x8b,0xe9,0x48,0x8b,0xcb,0x44,0x0f,0xb6,0xf2,0xff,0x15,0x67,0xc4,0x3f,0x01,0x33,0xf6,0x48,0x8d,0x7d,0x70,0x8b,
        0xc6,0x80,0x7f,0x12,0x5d,0x74,0x14,0x48,0xff,0xc0,0x48,0x81,0xc7,0x30,0x05,0x00,0x00,0x48,0x3d,0x20,0x01,0x00,0x00,0x7c,
        0xe8,0xeb,0x4d,0x48,0x63,0x45,0x10,0x44,0x8b,0xc6,0x85,0xc0,0x7e,0x34,0x48,0x8b,0x4d,0x18,0x4c,0x8b,0xc8,0x48,0x8b,0xd6,
        0x48,0x8b,0x01,0x44,0x3a,0x70,0x20,0x74,0x11,0x41,0xff,0xc0,0x48,0xff,0xc2,0x48,0x83,0xc1,0x08,0x49,0x3b,0xd1,0x7c,0xe8,
        0xeb,0x10,0x45,0x85,0xc0,0x78,0x0b,0x48,0x8b,0x45,0x18,0x49,0x63,0xc8,0x48,0x8b,0x34,0xc8,0x48,0x8b,0xd6,0x48,0x8b,0xcf,
        0xe8,0xab,0xa0,0x00,0x00,0x48,0x8b,0xf7,0x48,0x85,0xdb,0x74,0x09,0x48,0x8b,0xcb,0xff,0x15,0xf2,0xc3,0x3f,0x01,0x48,0x8b,
        0x5c,0x24,0x48,0x48,0x8b,0xc6,0x48,0x8b,0x6c,0x24,0x50,0x48,0x83,0xc4,0x20,0x41,0x5e,0x5f,0x5e,0xc3};
    std::vector<int16_t> v(raw,raw+XboxAllocatorLen);
    for(const auto at:{XboxLockDisp,XboxSetupRel,XboxUnlockDisp})for(int i=0;i<4;++i)v[at+i]=-1;
    return v;}();return b;}
const std::vector<mod::codepins::Pin>& pins(){
    static const std::vector<mod::codepins::Pin> v=[]{
        std::vector<mod::codepins::Pin> r;
        const auto& a=allocatorBytes();
        // The pinned build's allocator, the Xbox build's own (above); the setup (0x2a1a1e0) and the slot constructor
        // (0x2a19c00) of the Xbox build by their first bytes (the same functions, set up by the same offsets).
        r.push_back({"weapon slot allocator",Allocator,std::vector<int16_t>(a.begin(),a.end()),{{"xbox",xboxAllocatorBytes()}}});
        r.push_back({"weapon slot setup",SetupFn,{},{{"xbox",{0x4c,0x8b,0xdc,0x55,0x41,0x55,0x49,0x8d,0xab,0x58,0xfe,0xff,0xff,0x48,0x81,0xec}}}});
        r.push_back({"weapon slot constructor",CtorFn,{},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x33,0xff,0x48,0x8d,0x41,0x20}}}});
        return r;}();
    return v;}
const std::vector<mod::codepins::OnlyPin>& xboxDestroyPins(){
    static const std::vector<mod::codepins::OnlyPin> v={
        {"weapon slot record list destroy",mod::image::BuildOnly{"xbox",0x23289e0},{0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x69,0x08}},
        {"weapon slot asset paths destroy",mod::image::BuildOnly{"xbox",0x2a19e50},{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x59,0x28}},
        {"weapon slot ammo destroy",mod::image::BuildOnly{"xbox",0x196b230},{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09}},
        {"weapon slot cue list destroy",mod::image::BuildOnly{"xbox",0x2a2b220},{0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x69,0x08}},
        {"memory release",mod::image::BuildOnly{"xbox",0x1a25e10},{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc9,0x48,0x85,0xc9,0x0f,0x84}}};
    return v;}
std::string xboxDestroyWhy(const discovery::Sampler& s){
#ifdef MUTANT_WEAPONSLOTS_DESTROY_PINS
    (void)s;return {};
#else
    for(const auto& p:xboxDestroyPins())if(auto why=mod::codepins::compare(s,p);!why.empty())return why;
    return {};
#endif
}
void destroySlotXbox(uint64_t slot,const XboxDestroy& d){
    d.records(slot+SlotRecords);
    d.release(d.read(slot+SlotBuffer));
    d.assets(slot+SlotAssets);
#ifndef MUTANT_WEAPONSLOTS_DESTROY_AMMO
    d.ammo(slot+SlotAmmo);d.ammo(slot+SlotAmmoFirst);
#endif
    d.cues(slot+SlotCues);
    d.release(d.read(slot+8));
}
void destroyChunkXbox(uint64_t chunk,const XboxDestroy& d){for(uint32_t i=0;i<ChunkSlots;++i)destroySlotXbox(chunk+uint64_t(i)*Stride,d);}
bool xboxBuild(const discovery::Sampler& s){
#ifndef MUTANT_WEAPONSLOTS_XBOX_AS_PINNED
    return mod::codepins::buildName(s)=="xbox";
#else
    (void)s;return false;
#endif
}
bool xboxImports(const discovery::Sampler& s,uint64_t& lock,uint64_t& unlock){
    const uint64_t a=s.base+Allocator;lock=unlock=0;
    uint8_t m[2][6]={};
    if(!s.readStrict(a+XboxLockDisp-2,m[0],6)||!s.readStrict(a+XboxUnlockDisp-2,m[1],6))return false;
    for(auto& c:m)if(c[0]!=0xff||c[1]!=0x15)return false;   // call [rip+disp32]
    int32_t d0=0,d1=0;std::memcpy(&d0,m[0]+2,4);std::memcpy(&d1,m[1]+2,4);
    lock=a+XboxLockDisp+4+int64_t(d0);unlock=a+XboxUnlockDisp+4+int64_t(d1);return true;   // rip counts from the instruction's end
}
std::string verify(const discovery::Sampler& s){
#ifdef MUTANT_WEAPONSLOTS_BYTES
    (void)s;return {};
#else
    if(xboxBuild(s)){
        // The Xbox build has the scan once, in the allocator (no inline copy in a caller), so the allocator is the one
        // place; its lock and unlock are the two imports the allocator itself calls.
        const auto& p=pins();
        for(size_t i=0;i<p.size();++i)
            if(!mod::codepins::differs(s,p[i]).empty())return "the "+std::string(p[i].name)+" differs from the Xbox build";
        uint64_t lock=0,unlock=0;if(!xboxImports(s,lock,unlock)||!lock||!unlock)return "the allocator's lock imports are unreadable";
        return {};
    }
    if(!mod::codepins::differs(s,pins()[0]).empty())return "the allocator 0x2919f50 differs from build 13300582";
    if(!codepins::differs(s,"inline branch",InlineSite,InlineBytes.data(),InlineBytes.size()).empty())return "the inline scan's branch 0x294765a differs";
    std::array<uint8_t,12> p{};if(!s.readStrict(s.base+Pad,p.data(),p.size()))return "the padding 0x29470f2 is unreadable";
    for(auto c:p)if(c!=0xcc)return "the padding 0x29470f2 is in use";
    // The inline scan around the patched branch: the loop (free id 0x5d, stride 0x530, 0x120 slots) and the found branch.
    static const uint8_t loop[]={0x41,0x80,0x7f,0x12,0x5d,0x74,0x27,0x48,0xff,0xc0,0x49,0x81,0xc7,0x30,0x05,0x00,0x00,0x48,0x3d,0x20,0x01,0x00,0x00,0x7c,0xe7};
    if(!mod::codepins::differs(s,"inline scan loop",0x2947641,loop,sizeof loop).empty())return "the inline scan's loop 0x2947641 differs";
    static const uint8_t found[]={0x49,0x63,0x46,0x10};   // movsxd rax,[r14+0x10] at the found branch
    if(!mod::codepins::differs(s,"inline found branch",InlineFound,found,4).empty())return "the inline scan's found branch 0x294766f differs";
    return {};
#endif
}
std::vector<uint8_t> thunk(mod::ImageBase base,uint64_t take){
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
Pool pool;mod::ImageBase imageBase={};std::atomic<bool> on{false};std::atomic<uint32_t> taken{0};uint8_t* thunkCode=nullptr;
codepatch::Group patches("weaponslots");
// The Xbox build's five destroy calls, resolved at install() (0 when not that build's: the chunks are kept).
bool xboxDestroyOn=false;uint64_t xboxFn[5]{};
XboxDestroy xboxDestroyCalls(){XboxDestroy d;
    d.read=[](uint64_t a){return *reinterpret_cast<uint64_t*>(a);};
    auto call=[](int i){return [i](uint64_t rcx){reinterpret_cast<void(*)(uint64_t)>(xboxFn[i])(rcx);};};
    d.records=call(0);d.assets=call(1);d.ammo=call(2);d.cues=call(3);d.release=call(4);return d;}
Ops nativeOps(){Ops o;
    o.id=[](uint64_t sl){return *reinterpret_cast<volatile uint8_t*>(sl+IdByte);};
    o.newChunk=[]()->uint64_t{void* p=codepatch::dataPages(size_t(ChunkSlots)*Stride);if(!p)return 0;
        std::memset(p,0,size_t(ChunkSlots)*Stride);const auto ctor=reinterpret_cast<void(*)(uint64_t)>(imageBase+CtorFn);
        for(uint32_t i=0;i<ChunkSlots;++i)ctor(reinterpret_cast<uint64_t>(p)+uint64_t(i)*Stride);
        return reinterpret_cast<uint64_t>(p);};
    o.freeChunk=[](uint64_t c){
        if(xboxDestroyOn){destroyChunkXbox(c,xboxDestroyCalls());}
        else{const auto dtor=reinterpret_cast<void(*)(uint64_t)>(imageBase+DtorFn);for(uint32_t i=0;i<ChunkSlots;++i)dtor(c+uint64_t(i)*Stride);}
        codepatch::releasePages(reinterpret_cast<void*>(c));};
    return o;}
// The pinned build's lock and unlock are functions of the image; the Xbox build's are the imports its allocator calls.
uint64_t lockSlot=0,unlockSlot=0;
void lock(uint64_t system){const uint64_t f=lockSlot?*reinterpret_cast<uint64_t*>(lockSlot):uint64_t(imageBase+LockFn);reinterpret_cast<void(*)(uint64_t)>(f)(system+LockField);}
void unlock(uint64_t system){const uint64_t f=unlockSlot?*reinterpret_cast<uint64_t*>(unlockSlot):uint64_t(imageBase+UnlockFn);reinterpret_cast<void(*)(uint64_t)>(f)(system+LockField);}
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
}
void install(discovery::Sampler& s){
    if(on.load())return;
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    imageBase=s.base;lockSlot=unlockSlot=0;
    using codepatch::Jump;using codepatch::jump;const mod::ImageBase B=s.base;
    std::string why;
    if(xboxBuild(s)){
        // Only the allocator: the build has no other scan to hand out a slot (the exhausted case ends in allocate()).
        if(!xboxImports(s,lockSlot,unlockSlot))throw std::runtime_error("the allocator's lock imports are unreadable");
        // The slot destroy calls: when this build's functions are not the ones read (or not at their places), the chunks are kept.
        xboxDestroyOn=false;
        if(xboxDestroyWhy(s).empty()){const auto& at=xboxDestroyPins();   // records, assets, ammo, cues, release
            for(size_t i=0;i<5;++i)xboxFn[i]=s.base.only(at[i].at);xboxDestroyOn=true;}
        if(!patches.apply({codepatch::code("allocator entry",B+Allocator,jump(Jump::Rax12,B+Allocator,reinterpret_cast<uint64_t>(&allocate)))},why))
            throw std::runtime_error(why);
        on.store(true);return;
    }
    const auto code=thunk(s.base,reinterpret_cast<uint64_t>(&overflowTake));
    if(!thunkCode){thunkCode=codepatch::arena().take(code.size());if(!thunkCode)throw std::runtime_error("no memory for the thunk");}
    std::memcpy(thunkCode,code.data(),code.size());codepatch::process().flush(thunkCode,code.size());
    // The padding jumps to the thunk, the inline scan's exhausted branch to the padding, the allocator's entry to allocate().
    if(!patches.apply({codepatch::code("pad",B+Pad,jump(Jump::Rax12,B+Pad,reinterpret_cast<uint64_t>(thunkCode))),
                       codepatch::code("inline scan",B+InlineSite,jump(Jump::Rel5,B+InlineSite,B+Pad)),
                       codepatch::code("allocator entry",B+Allocator,jump(Jump::Rax12,B+Allocator,reinterpret_cast<uint64_t>(&allocate)))},why))
        throw std::runtime_error(why);
    on.store(true);
}
void uninstall(){
    if(!on.exchange(false))return;
    patches.restore();
}
bool installed(){return on.load();}
Stats stats(const discovery::Sampler& s){Stats st;st.installed=on.load();uint64_t system=0;
    if(s.readStrict(s.base+SystemSlot,&system,8)&&system){Ops o;o.id=[&s](uint64_t sl){uint8_t v=0;s.readStrict(sl+IdByte,&v,1);return v;};
        st.inlineFree=freeInline(system,o);
        if(on.load()){lock(system);st.capacity=pool.capacity();st.inUse=pool.inUse(o);unlock(system);}}   // job threads grow the pool under that lock
    st.overflowTaken=taken.load();return st;}
// The pinned build's slot destructor, or the Xbox build's own five calls (destroySlotXbox); with neither, the chunks are kept.
size_t trim(const discovery::Sampler& s){uint64_t system=0;if(!on.load()||(lockSlot&&!xboxDestroyOn)||!s.readStrict(s.base+SystemSlot,&system,8)||!system||pool.chunks().empty())return 0;
    lock(system);const auto n=pool.trim(nativeOps());unlock(system);return n;}
#else
void install(discovery::Sampler&){throw std::runtime_error("the weapon slot overflow needs the game");}
void uninstall(){}
bool installed(){return false;}
Stats stats(const discovery::Sampler&){return {};}
size_t trim(const discovery::Sampler&){return 0;}
#endif
}
