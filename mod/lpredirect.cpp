#include "lpredirect.h"
#include <cstring>
#include <new>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include <intrin.h>
#endif
namespace mod::lpredirect {
bool Table::add(uint64_t key,uint64_t standin){
    if(!key||!standin)return false;
    const size_t n=used_.load();
    for(size_t i=0;i<n;++i)if(keys_[i].load()==key){values_[i].store(standin);return true;}
    for(size_t i=0;i<n;++i)if(!keys_[i].load()){values_[i].store(standin);keys_[i].store(key);return true;}
    if(n>=MaxKeys)return false;
    values_[n].store(standin);keys_[n].store(key);used_.store(n+1);return true;
}
void Table::remove(uint64_t key){const size_t n=used_.load();for(size_t i=0;i<n;++i)if(keys_[i].load()==key){keys_[i].store(0);values_[i].store(0);}}
void Table::clear(){const size_t n=used_.load();for(size_t i=0;i<n;++i){keys_[i].store(0);values_[i].store(0);}used_.store(0);}
uint64_t Table::find(uint64_t key) const {
    if(!key)return 0;
    const size_t n=used_.load(std::memory_order_acquire);
    for(size_t i=0;i<n;++i)if(keys_[i].load(std::memory_order_acquire)==key)return values_[i].load(std::memory_order_acquire);
    return 0;
}
size_t Table::size() const {size_t c=0;const size_t n=used_.load();for(size_t i=0;i<n;++i)if(keys_[i].load())++c;return c;}
bool localSelector(const uint32_t* sel){
#ifdef LPREDIRECT_ANY_SELECTOR
    return sel[1]==1&&sel[2]==2&&!*reinterpret_cast<const uint64_t*>(sel+4);
#else
    return sel[0]==0&&sel[1]==1&&sel[2]==2&&!*reinterpret_cast<const uint64_t*>(sel+4);
#endif
}
void refresh(uint8_t* b,uint64_t body,const double* at){
    std::memcpy(b+PlayerEntity,&body,8);
    if(at)std::memcpy(b+PlayerPosition,at,24);
}
void fill(uint8_t* b,const uint8_t* real,uint64_t body,const double* at){
    std::memcpy(b,real,PlayerGameSize);
    const uint32_t none=NoActor;std::memcpy(b+PlayerStatus+StatusVehicle,&none,4);
    refresh(b,body,at);
}
Stats& stats(){static Stats s;return s;}
Table& table(){static Table t;return t;}
Seen& seen(){static Seen s;return s;}
Actors& actors(){static Actors a;return a;}
void countId(uint32_t id){
    auto& a=actors();size_t h=size_t(id*2654435761u)%IdSlots;
    for(size_t n=0;n<IdSlots;++n,h=(h+1)%IdSlots){uint32_t cur=a.ids[h].load(std::memory_order_relaxed);
        if(cur==id+1){a.counts[h].fetch_add(1,std::memory_order_relaxed);return;}
        if(!cur){if(a.ids[h].compare_exchange_strong(cur,id+1)||cur==id+1){a.counts[h].fetch_add(1,std::memory_order_relaxed);return;}}}
}
uint32_t porterIdFor(uint32_t real,bool inContext){
    auto& a=actors();a.idAsked.fetch_add(1,std::memory_order_relaxed);
#ifndef LPREDIRECT_ID_ALWAYS
    if(!inContext)return real;
#endif
    if(!a.fakeId.load(std::memory_order_relaxed)||!a.standin.load(std::memory_order_relaxed))return real;
    a.idFaked.fetch_add(1,std::memory_order_relaxed);return FakeId;
}
bool blindReject(uint32_t stimulusId,bool inContext){
    auto& a=actors();if(!inContext)return false;
    a.filtered.fetch_add(1,std::memory_order_relaxed);
    if(!a.blind.load(std::memory_order_relaxed)||(stimulusId&0x1fffff)!=a.porterId.load(std::memory_order_relaxed))return false;
    a.blinded.fetch_add(1,std::memory_order_relaxed);return true;
}
uint64_t resolveBefore(uint32_t id,bool inContext){
    auto& a=actors();
    if(id==FakeId&&a.fakeId.load(std::memory_order_relaxed)){const uint64_t st=a.standin.load(std::memory_order_acquire);if(st){a.fakeResolved.fetch_add(1,std::memory_order_relaxed);return st;}}
    if(!inContext)return 0;a.inContext.fetch_add(1,std::memory_order_relaxed);countId(id);
    if(id!=a.porterId.load(std::memory_order_relaxed))return 0;
    a.porterHits.fetch_add(1,std::memory_order_relaxed);
#ifndef LPREDIRECT_ACTOR_ALWAYS
    if(!a.replace.load(std::memory_order_relaxed))return 0;
#endif
    const uint64_t st=a.standin.load(std::memory_order_acquire);if(st)a.replaced.fetch_add(1,std::memory_order_relaxed);
    return st;
}
void resolveAfter(uint32_t id,uint64_t actor,uint64_t weak){
    auto& a=actors();if(!actor||a.porterId.load(std::memory_order_relaxed)!=NoId)return;
    const uint64_t w=a.porterWeak.load(std::memory_order_relaxed);if(!w||weak!=w)return;
    a.porterActor.store(actor);a.porterId.store(id);
}
void see(size_t slot,uint64_t self){
    auto& s=seen();if(!self||!s.on.load(std::memory_order_relaxed))return;
    auto& v=s.v[slot];size_t h=size_t((self>>4)*0x9e3779b97f4a7c15ull)%SeenMax;
    for(size_t n=0;n<SeenMax;++n,h=(h+1)%SeenMax){uint64_t cur=v[h].load(std::memory_order_relaxed);
        if(cur==self)return;
        if(!cur){if(v[h].compare_exchange_strong(cur,self))return;if(cur==self)return;}}
}

// ---- thunk bytes ----
namespace {
constexpr uint32_t TebTlsSlots=0x1480,TebTlsExpansion=0x1780,TebTlsCount=64;
struct Code {
    std::vector<uint8_t> b;
    void put(std::initializer_list<uint8_t> x){b.insert(b.end(),x);}
    void u32(uint32_t v){for(int i=0;i<4;++i)b.push_back(uint8_t(v>>(8*i)));}
    void u64(uint64_t v){for(int i=0;i<8;++i)b.push_back(uint8_t(v>>(8*i)));}
    size_t jcc(uint8_t op){b.push_back(op);b.push_back(0);return b.size()-1;}   // a short jump, patched by land()
    void land(size_t at){const auto rel=int(b.size())-int(at+1);if(rel>127)throw std::logic_error("short jump too far");b[at]=uint8_t(rel);}
    void incCounter(uint64_t counter){put({0x49,0xb8});u64(counter);put({0xf0,0x49,0xff,0x00});}   // mov r8,imm; lock inc qword [r8]
    // rax = this thread's TLS value `index` (0 when its expansion block is not made yet: a jump to the original).
    void readTls(uint32_t index,std::vector<size_t>& toOrig){
        if(index<TebTlsCount){put({0x65,0x48,0x8b,0x04,0x25});u32(TebTlsSlots+8*index);return;}     // mov rax,gs:[slots+8i]
        put({0x65,0x48,0x8b,0x04,0x25});u32(TebTlsExpansion);                                       // mov rax,gs:[expansion]
        put({0x48,0x85,0xc0});toOrig.push_back(jcc(0x74));                                         // test rax,rax; jz original
        put({0x48,0x8b,0x80});u32(8*(index-TebTlsCount));}                                          // mov rax,[rax+8(i-64)]
};
}
std::vector<uint8_t> lookupStub(uint32_t tlsIndex,uint64_t counter){
    Code c;std::vector<size_t> toOrig;
#ifndef LPREDIRECT_ANY_INDEX
    c.put({0x85,0xd2});toOrig.push_back(c.jcc(0x75));             // test edx,edx; jnz original
#endif
    c.readTls(tlsIndex,toOrig);c.put({0x48,0x85,0xc0});toOrig.push_back(c.jcc(0x74));   // test rax,rax; jz original
    c.incCounter(counter);c.put({0xc3});                         // the stand-in in rax
    for(auto j:toOrig)c.land(j);
    c.b.insert(c.b.end(),LookupBytes.begin(),LookupBytes.end());  // the game's own loop: self-contained
    return c.b;
}
std::vector<uint8_t> typedStub(uint32_t tlsIndex,uint64_t counter,uint64_t resume){
    Code c;std::vector<size_t> toOrig;
    c.readTls(tlsIndex,toOrig);c.put({0x48,0x85,0xc0});toOrig.push_back(c.jcc(0x74));
#ifndef LPREDIRECT_ANY_SELECTOR
    c.put({0x83,0x3a,0x00});toOrig.push_back(c.jcc(0x75));       // cmp dword [rdx],0
#endif
    c.put({0x83,0x7a,0x04,0x01});toOrig.push_back(c.jcc(0x75));  // cmp dword [rdx+4],1
    c.put({0x83,0x7a,0x08,0x02});toOrig.push_back(c.jcc(0x75));  // cmp dword [rdx+8],2
    c.put({0x48,0x83,0x7a,0x10,0x00});toOrig.push_back(c.jcc(0x75));   // cmp qword [rdx+0x10],0
    c.incCounter(counter);c.put({0xc3});
    for(auto j:toOrig)c.land(j);
    c.b.insert(c.b.end(),TypedBytes.begin(),TypedBytes.end());    // the displaced prologue (flags of its cmp kept)
    c.put({0xff,0x25,0,0,0,0});c.u64(resume);                     // jmp [rip]: no register or flag touched
    return c.b;
}
std::vector<uint8_t> entryThunk(uint64_t enterFn,uint32_t index,uint64_t post,uint64_t original){
    Code c;
    c.put({0x51,0x52,0x41,0x50,0x41,0x51,0x50});                  // push rcx rdx r8 r9 rax (rsp 16-aligned now)
    c.put({0x48,0x83,0xec,0x60});                                 // sub rsp,0x60: shadow + xmm0..3
    c.put({0xf3,0x0f,0x7f,0x44,0x24,0x20});c.put({0xf3,0x0f,0x7f,0x4c,0x24,0x30});
    c.put({0xf3,0x0f,0x7f,0x54,0x24,0x40});c.put({0xf3,0x0f,0x7f,0x5c,0x24,0x50});
    c.put({0x48,0x8b,0x94,0x24,0x88,0x00,0x00,0x00});             // mov rdx,[rsp+0x88]: the return address
    c.put({0x41,0xb8});c.u32(index);                              // mov r8d,index (rcx is still `this`)
    c.put({0x48,0xb8});c.u64(enterFn);c.put({0xff,0xd0});         // call enter
    c.put({0x49,0x89,0xc3});                                      // mov r11,rax
    c.put({0xf3,0x0f,0x6f,0x44,0x24,0x20});c.put({0xf3,0x0f,0x6f,0x4c,0x24,0x30});
    c.put({0xf3,0x0f,0x6f,0x54,0x24,0x40});c.put({0xf3,0x0f,0x6f,0x5c,0x24,0x50});
    c.put({0x48,0x83,0xc4,0x60});
    c.put({0x58,0x41,0x59,0x41,0x58,0x5a,0x59});                  // pop rax r9 r8 rdx rcx
    c.put({0x4d,0x85,0xdb});const size_t pass=c.jcc(0x74);        // test r11,r11; jz pass
    c.put({0x49,0xbb});c.u64(post);c.put({0x4c,0x89,0x1c,0x24}); // mov r11,post; mov [rsp],r11: return through post
    c.land(pass);
    c.put({0x49,0xbb});c.u64(original);c.put({0x41,0xff,0xe3});   // mov r11,original; jmp r11
    return c.b;
}
std::vector<uint8_t> postThunk(uint64_t leaveFn){
    Code c;
    c.put({0x50,0x48,0x83,0xec,0x38});                            // push rax; sub rsp,0x38 (aligned)
    c.put({0xf3,0x0f,0x7f,0x44,0x24,0x20});                       // movdqu [rsp+0x20],xmm0
    c.put({0x48,0xb8});c.u64(leaveFn);c.put({0xff,0xd0});         // call leave: the real return address in rax
    c.put({0x49,0x89,0xc3});
    c.put({0xf3,0x0f,0x6f,0x44,0x24,0x20});
    c.put({0x48,0x83,0xc4,0x38,0x58});                            // add rsp,0x38; pop rax
    c.put({0x41,0xff,0xe3});                                      // jmp r11
    return c.b;
}

std::vector<uint8_t> trampoline(const Forced& f,uint64_t fn,uint64_t base){
    std::vector<uint8_t> t;const size_t keep=f.reloc==Reloc::RipLoad?f.len-7:f.reloc==Reloc::RelCall?f.len-5:f.len;
    t.insert(t.end(),f.bytes.begin(),f.bytes.begin()+keep);
    const uint64_t abs=base+f.target;auto q=[&](uint64_t v){for(int i=0;i<8;++i)t.push_back(uint8_t(v>>(8*i)));};
    if(f.reloc==Reloc::RipLoad){t.push_back(0x48);t.push_back(0xa1);q(abs);}                        // mov rax,[abs64]
    else if(f.reloc==Reloc::RelCall){t.push_back(0x48);t.push_back(0xb8);q(abs);t.push_back(0xff);t.push_back(0xd0);}   // mov rax,abs; call rax
    const uint8_t back[6]{0xff,0x25,0,0,0,0};t.insert(t.end(),back,back+6);q(fn+f.len);
    return t;
}
Targets gameTargets(uint64_t base){
    Targets t;t.lookup=base+Lookup;t.typed=base+Typed;t.typedResume=base+TypedResume;t.resolve=base+Resolve;t.resolveResume=base+ResolveResume;t.idSlot=base+IdGetterSlot;t.porterId=base+PorterIdGlobal;t.idSlotExpected=base+IdGetterFn;t.filter=base+Filter;t.filterResume=base+FilterResume;
    for(size_t i=0;i<Slots.size();++i)t.slots[i]=base+Slots[i].slot;
    return t;
}

#ifdef _WIN32
namespace {
constexpr uint32_t NoIndex=0xffffffff;
uint32_t ctxIndex=NoIndex,framesIndex=NoIndex;
uint8_t* code=nullptr;bool on=false;Targets at{};
std::array<uint8_t,12> savedLookup{};std::array<uint8_t,13> savedTyped{};std::array<uint8_t,13> savedResolve{};std::array<uint64_t,Slots.size()> savedSlots{};
// Read straight from the TEB (TlsGetValue would reset the thread's last error); an expansion slot (index >= 64) of a
// thread that never set one reads 0. Written through TlsSetValue past 64 (it makes the thread's expansion block).
uint64_t getTls(uint32_t i){
    if(i<TebTlsCount)return __readgsqword(TebTlsSlots+8*i);
    const auto x=reinterpret_cast<const uint64_t*>(__readgsqword(TebTlsExpansion));return x?x[i-TebTlsCount]:0;}
void setTls(uint32_t i,uint64_t v){if(i<TebTlsCount)__writegsqword(TebTlsSlots+8*i,v);else TlsSetValue(i,reinterpret_cast<void*>(v));}
Frames* frames(){
    auto f=reinterpret_cast<Frames*>(getTls(framesIndex));
    if(!f){void* m=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(Frames));if(!m)return nullptr;f=new(m) Frames();setTls(framesIndex,reinterpret_cast<uint64_t>(f));}
    return f;
}
uint64_t enterHook(uint64_t self,uint64_t ret,uint32_t index){
    auto& s=stats();s.calls[index].fetch_add(1,std::memory_order_relaxed);
    uint64_t standin=0;
    if(index<Slots.size()){see(index,self);
        const uint64_t key=keyOf(Slots[index].owner,self,[](uint64_t a,uint64_t& v){if(a<0x10000)return false;v=*reinterpret_cast<const uint64_t*>(a);return true;},Slots[index].off);
        standin=table().find(key);}
    else standin=forcedStandin().load(std::memory_order_acquire);
    const uint64_t cur=getTls(ctxIndex);
    if(!wrap(standin,cur))return 0;
    Frames* f=frames();
    if(!f||!f->push(ret,cur)){s.overflows.fetch_add(1,std::memory_order_relaxed);return 0;}
    setTls(ctxIndex,standin);
    s.wrapped[index].fetch_add(1,std::memory_order_relaxed);
    if(standin){s.matched[index].fetch_add(1,std::memory_order_relaxed);s.lastTid[index].store(GetCurrentThreadId(),std::memory_order_relaxed);}
    return 1;
}
using ResolveFn=uint64_t(*)(uint64_t,uint32_t);ResolveFn resolveOriginal=nullptr;
uint64_t resolveHook(uint64_t mgr,uint32_t id){
    if(const uint64_t st=resolveBefore(id,getTls(ctxIndex)!=0))return st;
    const uint64_t r=resolveOriginal(mgr,id);
    if(r&&actors().porterId.load(std::memory_order_relaxed)==NoId&&actors().porterWeak.load(std::memory_order_relaxed))resolveAfter(id,r,*reinterpret_cast<const uint64_t*>(r+ActorEntityWeak));
    return r;
}
uint64_t porterIdAddress=0,savedIdGetter=0;
using FilterFn=uint64_t(*)(uint64_t,uint64_t,uint64_t,uint64_t,uint64_t*);FilterFn filterOriginal=nullptr;std::array<uint8_t,13> savedFilter{};
uint64_t filterHook(uint64_t sensor,uint64_t stimulus,uint64_t kinds,uint64_t out,uint64_t* entityOut){
    if(stimulus&&blindReject(*reinterpret_cast<const uint32_t*>(stimulus+StimulusId),getTls(ctxIndex)!=0)){if(entityOut)*entityOut=0;return 0;}
    return filterOriginal(sensor,stimulus,kinds,out,entityOut);
}
uint32_t* idGetterHook(uint64_t,uint32_t* out){*out=porterIdFor(*reinterpret_cast<const uint32_t*>(porterIdAddress),getTls(ctxIndex)!=0);return out;}
uint64_t leaveHook(){
    Frames* f=frames();const auto fr=f->pop();
#ifdef LPREDIRECT_NO_RESTORE
    setTls(ctxIndex,0);
#else
    setTls(ctxIndex,fr.prev);
#endif
    return fr.ret;
}
void writeCode(uint64_t a,const void* bytes,size_t n){
    DWORD old=0,ignored=0;if(!VirtualProtect(reinterpret_cast<void*>(a),n,PAGE_EXECUTE_READWRITE,&old))throw std::runtime_error("code cannot be written");
    std::memcpy(reinterpret_cast<void*>(a),bytes,n);VirtualProtect(reinterpret_cast<void*>(a),n,old,&ignored);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(a),n);}
constexpr size_t LookupAt=0,TypedAt=0x100,PostAt=0x200,EntryAt=0x300,EntryStride=0x100,ResolveAt=0xf00,CodeSize=0x1000;
}
uint32_t tlsIndex(){return ctxIndex;}
uint64_t gameThreadContext(){return ctxIndex==NoIndex?0:getTls(ctxIndex);}
std::string verify(const Targets& t,const std::array<uint64_t,Slots.size()>& fns){
    if(std::memcmp(reinterpret_cast<const void*>(t.lookup),LookupBytes.data(),LookupBytes.size()))return "the local-player lookup's bytes differ";
    if(std::memcmp(reinterpret_cast<const void*>(t.typed),TypedBytes.data(),TypedBytes.size()))return "the typed lookup's bytes differ";
    if(t.resolve&&std::memcmp(reinterpret_cast<const void*>(t.resolve),ResolveBytes.data(),ResolveBytes.size()))return "the actor resolver's bytes differ";
    if(t.filter&&std::memcmp(reinterpret_cast<const void*>(t.filter),FilterBytes.data(),FilterBytes.size()))return "the visual filter's bytes differ";
    if(t.idSlot&&t.idSlotExpected&&*reinterpret_cast<const uint64_t*>(t.idSlot)!=t.idSlotExpected)return "the porter-id getter slot holds another function";
    for(size_t i=0;i<Slots.size();++i)if(*reinterpret_cast<const uint64_t*>(t.slots[i])!=fns[i])return std::string("slot ")+Slots[i].name+" holds another function";
    return {};
}
void install(const Targets& t){
    if(on)return;
    if(ctxIndex==NoIndex){ctxIndex=TlsAlloc();framesIndex=TlsAlloc();}
    if(ctxIndex==TLS_OUT_OF_INDEXES||framesIndex==TLS_OUT_OF_INDEXES)throw std::runtime_error("no TLS slot");
    if(!code){code=static_cast<uint8_t*>(VirtualAlloc(nullptr,CodeSize,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));if(!code)throw std::runtime_error("no memory for the stubs");}
    auto& s=stats();
    auto place=[&](size_t where,const std::vector<uint8_t>& b,size_t room){if(b.size()>room)throw std::logic_error("stub too big");std::memcpy(code+where,b.data(),b.size());};
    place(LookupAt,lookupStub(ctxIndex,reinterpret_cast<uint64_t>(&s.lookups)),TypedAt-LookupAt);
    place(TypedAt,typedStub(ctxIndex,reinterpret_cast<uint64_t>(&s.typed),t.typedResume),PostAt-TypedAt);
    place(PostAt,postThunk(reinterpret_cast<uint64_t>(&leaveHook)),EntryAt-PostAt);
    for(size_t i=0;i<Slots.size();++i){savedSlots[i]=*reinterpret_cast<const uint64_t*>(t.slots[i]);
        place(EntryAt+i*EntryStride,entryThunk(reinterpret_cast<uint64_t>(&enterHook),uint32_t(i),reinterpret_cast<uint64_t>(code+PostAt),savedSlots[i]),EntryStride);}
    FlushInstructionCache(GetCurrentProcess(),code,CodeSize);
    std::memcpy(savedLookup.data(),reinterpret_cast<const void*>(t.lookup),12);std::memcpy(savedTyped.data(),reinterpret_cast<const void*>(t.typed),13);
    auto jump=[](uint64_t to,size_t n){std::vector<uint8_t> j{0x48,0xb8};for(int i=0;i<8;++i)j.push_back(uint8_t(to>>(8*i)));j.push_back(0xff);j.push_back(0xe0);while(j.size()<n)j.push_back(0x90);return j;};   // mov rax,to; jmp rax
    const auto j1=jump(reinterpret_cast<uint64_t>(code+LookupAt),12),j2=jump(reinterpret_cast<uint64_t>(code+TypedAt),13);
    writeCode(t.lookup,j1.data(),12);writeCode(t.typed,j2.data(),13);
    for(size_t i=0;i<Slots.size();++i){const uint64_t fn=reinterpret_cast<uint64_t>(code+EntryAt+i*EntryStride);writeCode(t.slots[i],&fn,8);}
    if(t.idSlot&&!t.porterId)throw std::runtime_error("the porter-id getter needs the porter id's address");
    if(t.idSlot){porterIdAddress=t.porterId;savedIdGetter=*reinterpret_cast<const uint64_t*>(t.idSlot);const uint64_t fn=reinterpret_cast<uint64_t>(&idGetterHook);writeCode(t.idSlot,&fn,8);}
    if(t.filter){   // the visual filter: its 14-byte prologue to a trampoline 0x80 into the resolver's
        uint8_t* tr=code+ResolveAt+0x80;std::memcpy(tr,FilterBytes.data(),FilterBytes.size());const uint8_t back[6]{0xff,0x25,0,0,0,0};std::memcpy(tr+14,back,6);std::memcpy(tr+20,&t.filterResume,8);
        FlushInstructionCache(GetCurrentProcess(),tr,28);filterOriginal=reinterpret_cast<FilterFn>(tr);
        std::memcpy(savedFilter.data(),reinterpret_cast<const void*>(t.filter),13);const auto j4=jump(reinterpret_cast<uint64_t>(&filterHook),13);writeCode(t.filter,j4.data(),13);}
    if(t.resolve){   // trampoline: the 14 displaced bytes, then jmp [rip] back past them
        uint8_t* tr=code+ResolveAt;std::memcpy(tr,ResolveBytes.data(),ResolveBytes.size());
        const uint8_t back[6]{0xff,0x25,0,0,0,0};std::memcpy(tr+14,back,6);std::memcpy(tr+20,&t.resolveResume,8);FlushInstructionCache(GetCurrentProcess(),tr,28);
        resolveOriginal=reinterpret_cast<ResolveFn>(tr);
        std::memcpy(savedResolve.data(),reinterpret_cast<const void*>(t.resolve),13);
        const auto j3=jump(reinterpret_cast<uint64_t>(&resolveHook),13);writeCode(t.resolve,j3.data(),13);}
    at=t;on=true;
}
void unforce(size_t);
void uninstall(){
    if(!on)return;
    for(size_t i=0;i<ForcedFns.size();++i)unforce(i);
    on=false;table().clear();
    for(size_t i=0;i<Slots.size();++i)writeCode(at.slots[i],&savedSlots[i],8);
    writeCode(at.lookup,savedLookup.data(),12);writeCode(at.typed,savedTyped.data(),13);
    if(at.resolve)writeCode(at.resolve,savedResolve.data(),13);
    if(at.idSlot)writeCode(at.idSlot,&savedIdGetter,8);
    if(at.filter)writeCode(at.filter,savedFilter.data(),13);
}
bool installed(){return on;}
namespace {uint8_t* forcedCode=nullptr;std::array<bool,ForcedFns.size()> forcedOn{};std::array<uint64_t,ForcedFns.size()> forcedAt{};}
void force(size_t i,uint64_t fn,uint64_t base){
    if(!on)throw std::runtime_error("not installed");
    if(i>=ForcedFns.size())throw std::runtime_error("no such function");
    if(forcedOn[i])return;
    const auto& f=ForcedFns[i];
    if(std::memcmp(reinterpret_cast<const void*>(fn),f.bytes.data(),f.len))throw std::runtime_error(std::string(f.name)+": its bytes differ");
    if(!forcedCode){forcedCode=static_cast<uint8_t*>(VirtualAlloc(nullptr,0x1000,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));if(!forcedCode)throw std::runtime_error("no memory for the stubs");}
    uint8_t* tr=forcedCode+i*0x100+0xa0;const auto tb=trampoline(f,fn,base);if(tb.size()>0x60)throw std::logic_error("trampoline too big");std::memcpy(tr,tb.data(),tb.size());
    const auto th=entryThunk(reinterpret_cast<uint64_t>(&enterHook),uint32_t(Slots.size()+i),reinterpret_cast<uint64_t>(code+PostAt),reinterpret_cast<uint64_t>(tr));
    if(th.size()>0xa0)throw std::logic_error("thunk too big");
    std::memcpy(forcedCode+i*0x100,th.data(),th.size());FlushInstructionCache(GetCurrentProcess(),forcedCode+i*0x100,0x100);
    std::vector<uint8_t> j{0x48,0xb8};const uint64_t to=reinterpret_cast<uint64_t>(forcedCode+i*0x100);for(int k=0;k<8;++k)j.push_back(uint8_t(to>>(8*k)));j.push_back(0xff);j.push_back(0xe0);
    while(j.size()<f.len)j.push_back(0x90);
    writeCode(fn,j.data(),j.size());forcedAt[i]=fn;forcedOn[i]=true;
}
void unforce(size_t i){if(i>=ForcedFns.size()||!forcedOn[i])return;forcedOn[i]=false;writeCode(forcedAt[i],ForcedFns[i].bytes.data(),ForcedFns[i].len);}
bool forced(size_t i){return i<ForcedFns.size()&&forcedOn[i];}
#else
uint32_t tlsIndex(){return 0xffffffff;}
uint64_t gameThreadContext(){return 0;}
std::string verify(const Targets&,const std::array<uint64_t,Slots.size()>&){return "the redirect needs the game";}
void install(const Targets&){throw std::runtime_error("the redirect needs the game");}
void uninstall(){table().clear();}
bool installed(){return false;}
void force(size_t,uint64_t,uint64_t){throw std::runtime_error("the redirect needs the game");}
void unforce(size_t){}
bool forced(size_t){return false;}
#endif
std::atomic<uint64_t>& forcedStandin(){static std::atomic<uint64_t> v{0};return v;}

std::optional<Ask> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);
    if(stamp.empty()||w.empty()||w[0]!="lpredirect"||w.back()!=stamp)return std::nullopt;
    if(w.size()==2)return Ask{};
    if(w.size()==3&&w[1]=="off"){Ask a;a.kind=Ask::Off;return a;}
    if(w.size()==3&&w[1]=="scan"){Ask a;a.kind=Ask::Scan;return a;}
    if(w.size()==4&&w[1]=="swap"&&(w[2]=="on"||w[2]=="off")){Ask a;a.kind=w[2]=="on"?Ask::SwapOn:Ask::SwapOff;return a;}
    if(w.size()==3&&w[1]=="sample"){Ask a;a.kind=Ask::Sample;return a;}
    if(w.size()==3&&w[1]=="seen"){Ask a;a.kind=Ask::Seen;return a;}
    if(w.size()==4&&w[1]=="actor"&&(w[2]=="on"||w[2]=="off")){Ask a;a.kind=w[2]=="on"?Ask::ActorOn:Ask::ActorOff;return a;}
    if(w.size()==4&&w[1]=="blind"&&(w[2]=="on"||w[2]=="off")){Ask a;a.kind=w[2]=="on"?Ask::BlindOn:Ask::BlindOff;return a;}
    if(w.size()==4&&w[1]=="id"&&(w[2]=="on"||w[2]=="off")){Ask a;a.kind=w[2]=="on"?Ask::IdOn:Ask::IdOff;return a;}
    if(w.size()==4&&w[1]=="free"&&(w[2]=="on"||w[2]=="off")){Ask a;a.kind=w[2]=="on"?Ask::FreeOn:Ask::FreeOff;return a;}
    if(w.size()==5&&w[1]=="force"&&(w[3]=="on"||w[3]=="off")){Ask a;a.kind=w[3]=="on"?Ask::ForceOn:Ask::ForceOff;a.name=w[2];
        if(a.name!="all"){bool known=false;for(const auto& f:ForcedFns)known=known||a.name==f.name;if(!known)return std::nullopt;}
        return a;}
    Ask a;a.kind=Ask::On;
    if(w.size()==5&&w[1]=="watch"){a.kind=Ask::Watch;w.erase(w.begin()+1);}
    if(w.size()!=4)return std::nullopt;
    auto whole=[](const std::string& s,uint64_t hi)->std::optional<uint64_t>{if(s.empty()||s.size()>9||s.find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;const uint64_t v=std::stoull(s);if(v>hi)return std::nullopt;return v;};
    const auto b=whole(w[2],64);if(!b)return std::nullopt;a.body=size_t(*b);
    if(w[1]=="last"){a.last=true;return a;}
    const auto g=whole(w[1],0xfffffff);if(!g||!*g)return std::nullopt;a.group=uint32_t(*g);
    return a;
}
std::string describeStats(){
    auto& s=stats();std::ostringstream o;
    o<<"lookups "<<s.lookups.load()<<" typed "<<s.typed.load()<<" overflows "<<s.overflows.load()<<" keys "<<table().size();
    auto& a=actors();o<<" | resolves in context "<<a.inContext.load()<<" porter id ";
    if(a.porterId.load()==NoId)o<<"unknown";else o<<"0x"<<std::hex<<a.porterId.load()<<std::dec;
    o<<" porter hits "<<a.porterHits.load()<<" replaced "<<a.replaced.load()<<(a.replace.load()?" (actor on)":" (actor off)")
     <<" | id getter asked "<<a.idAsked.load()<<" faked "<<a.idFaked.load()<<" fake resolved "<<a.fakeResolved.load()<<(a.fakeId.load()?" (id on)":" (id off)")<<" | filter in context "<<a.filtered.load()<<" blinded "<<a.blinded.load()<<(a.blind.load()?" (blind on)":" (blind off)")<<" ids";
    for(size_t i=0;i<IdSlots;++i)if(const auto id=a.ids[i].load())o<<" 0x"<<std::hex<<(id-1)<<std::dec<<":"<<a.counts[i].load();
    for(size_t i=0;i<Slots.size();++i)o<<" | "<<Slots[i].name<<" calls "<<s.calls[i].load()<<" wrapped "<<s.wrapped[i].load()<<" matched "<<s.matched[i].load()<<" tid "<<s.lastTid[i].load();
    for(size_t i=0;i<ForcedFns.size();++i)if(forced(i)||s.calls[Slots.size()+i].load())o<<" | force "<<ForcedFns[i].name<<(forced(i)?" on":" off")<<" calls "<<s.calls[Slots.size()+i].load()<<" matched "<<s.matched[Slots.size()+i].load();
    return o.str();
}
}
