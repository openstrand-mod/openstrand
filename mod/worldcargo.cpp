#include "worldcargo.h"
#include "../world/json.h"
#include <atomic>
#include <cstring>
#include <memory>
#include <mutex>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::worldcargo {
bool tag(Guid& record,const Guid& origin){
    if(id(origin).empty()||(!id(record).empty()&&record!=origin))return false;
#if !defined(MOD_MUTANT_CASES_MAP_NO_TAG) && !defined(MUTANT_WORLDCARGO_TAG)
    record=origin;
#endif
    return record==origin;
}
GeneratorKey generatorKey(const discovery::Sampler& s,uint64_t manager,uint64_t job){
    GeneratorKey key;uint32_t index=0,count=0;uint64_t slots=0;
    if(!manager||!job||!s.read(job+0x70,&index,4)||!s.read(job+0x74,&key.seed,4)||!s.read(manager+0x50,&count,4)||
       index>=count||!s.read(manager+0x58,&slots,8)||!slots||slots>UINT64_MAX-uint64_t(index)*0x20-0x10)return {};
#ifndef MUTANT_WORLDCARGO_GENERATOR_KEY
    if(!s.read(slots+uint64_t(index)*0x20+0xc,&key.uid,4))return {};
#else
    key.uid=index;
#endif
    return key;
}
bool veto(bool on,const std::set<std::string>& claimed,const Guid& g,uint32_t uid,uint32_t seed){
#ifdef MUTANT_WORLDCARGO_VETO_OFF
    (void)on;(void)claimed;(void)g;(void)uid;(void)seed;return false;
#else
    return on&&((!id(g).empty()&&claimed.count(id(g)))||(uid&&claimed.count(generator(uid,seed))));
#endif
}
std::string scope(const std::string& endpoint,const std::string& credential){
    // FNV-1a scopes the filename only; this is not authentication and never replaces the server credential.
    uint64_t h=14695981039346656037ull;for(unsigned char c:endpoint+'\0'+credential){h^=c;h*=1099511628211ull;}return std::to_string(h);
}
std::string encode(const std::string& scope,const std::set<std::string>& ids){auto d=json::Value::object(),a=json::Value::array();for(auto& id:ids)a.push(id);d.set("scope",scope);d.set("format",1);d.set("ids",a);return d.dump();}
bool decode(const std::string& text,const std::string& scope,std::set<std::string>& out){
    try{auto d=json::parse(text);
#ifndef MUTANT_WORLDCARGO_CACHE_SCOPE
        if(d.get("scope").string()!=scope)return false;
#else
        (void)scope;
#endif
        if(d.get("format").integer()!=1||!d.get("ids").isArray())return false;
        std::set<std::string> ids;for(auto& v:d.get("ids").items()){if(!v.isString()||v.string().size()>64||v.string().empty()||(v.string()[0]!='w'&&v.string()[0]!='g'))return false;ids.insert(v.string());}
        out=std::move(ids);return true;
    }catch(const std::exception&){return false;}
}
namespace {
constexpr std::array<uint8_t,13> CreateBytes{{0x4c,0x8b,0xdc,0x53,0x41,0x56,0x48,0x81,0xec,0x58,0x01,0x00,0x00}};
// Whole instructions through lea rbp,[rsp-0x2d0]; no RIP-relative operands.
constexpr std::array<uint8_t,13> GeneratorBytes{{0x40,0x55,0x56,0x41,0x57,0x48,0x8d,0xac,0x24,0x30,0xfd,0xff,0xff}};
struct State {bool on=false;std::set<std::string> ids;};
std::shared_ptr<const State> state=std::make_shared<State>();
std::atomic<uint64_t> rejected{0};std::atomic<bool> hooked{false};
}
std::string verify(const discovery::Sampler& s){
#ifndef MUTANT_WORLDCARGO_BYTES
    std::array<uint8_t,13> b{};
    if(!s.readStrict(s.base+CreateRva,b.data(),b.size())||b!=CreateBytes)return "cargo creation entry differs from build 13300582";
    if(!s.readStrict(s.base+GeneratorRva,b.data(),b.size())||b!=GeneratorBytes)return "generator job entry differs from build 13300582";
#else
    (void)s;
#endif
    return {};
}
void set(bool on,const std::set<std::string>& ids){auto s=std::make_shared<State>();s->on=on;s->ids=ids;std::atomic_store(&state,std::shared_ptr<const State>(s));}
uint64_t denied(){return rejected.load();}
bool installed(){return hooked.load();}
#ifdef _WIN32
namespace {
uint64_t image=0;discovery::Sampler* reader=nullptr;uint8_t* createTrampoline=nullptr;uint8_t* generatorTrampoline=nullptr;
thread_local uint32_t jobUid=0,jobSeed=0;
using Create=uint64_t(*)(uint64_t,uint8_t*);
using Job=void(*)(uint64_t,uint8_t*);
std::array<uint8_t,14> jump(uint64_t to){std::array<uint8_t,14> b{{0xff,0x25,0,0,0,0}};std::memcpy(b.data()+6,&to,8);return b;}
void write(uint64_t at,const void* data,size_t n){DWORD old=0,ignored=0;if(!VirtualProtect(reinterpret_cast<void*>(at),n,PAGE_EXECUTE_READWRITE,&old))throw std::runtime_error("world cargo hook memory is not writable");std::memcpy(reinterpret_cast<void*>(at),data,n);VirtualProtect(reinterpret_cast<void*>(at),n,old,&ignored);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(at),n);}
uint8_t* trampoline(uint64_t at,const std::array<uint8_t,13>& bytes){auto* p=static_cast<uint8_t*>(VirtualAlloc(nullptr,64,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE));if(!p)throw std::runtime_error("world cargo trampoline allocation failed");std::memcpy(p,bytes.data(),13);auto j=jump(at+13);std::memcpy(p+13,j.data(),j.size());FlushInstructionCache(GetCurrentProcess(),p,27);return p;}
// Entry patches use mov rax,imm64; jmp rax; nop. The trampoline's tail preserves registers, including the prologue's r11 stack pointer.
void patch(uint64_t at,uint64_t to){std::array<uint8_t,13> b{{0x48,0xb8}};std::memcpy(b.data()+2,&to,8);b[10]=0xff;b[11]=0xe0;b[12]=0x90;write(at,b.data(),b.size());}
uint64_t create(uint64_t manager,uint8_t* record){
    Guid g{};std::memcpy(g.data(),record+0x84,16);const auto s=std::atomic_load(&state);
    // Only the job's direct creation call inherits its generator key. Nested mission work may create unrelated cargo.
    const bool generated=reinterpret_cast<uint64_t>(__builtin_return_address(0))==image+0x3443d42;
    if(veto(s->on,s->ids,g,generated?jobUid:0,jobSeed)){++rejected;return 0;}
    return reinterpret_cast<Create>(createTrampoline)(manager,record);
}
void generate(uint64_t manager,uint8_t* job){
    const auto oldUid=jobUid,oldSeed=jobSeed;const auto key=generatorKey(*reader,manager,reinterpret_cast<uint64_t>(job));jobUid=key.uid;jobSeed=key.seed;
    reinterpret_cast<Job>(generatorTrampoline)(manager,job);jobUid=oldUid;jobSeed=oldSeed;
}
}
void install(discovery::Sampler& s){
    if(installed())return;
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    image=s.base;reader=&s;createTrampoline=trampoline(image+CreateRva,CreateBytes);generatorTrampoline=trampoline(image+GeneratorRva,GeneratorBytes);
    patch(image+GeneratorRva,reinterpret_cast<uint64_t>(&generate));
    try{patch(image+CreateRva,reinterpret_cast<uint64_t>(&create));}catch(...){write(image+GeneratorRva,GeneratorBytes.data(),13);throw;}
    hooked=true;
}
void uninstall(){if(!hooked.exchange(false))return;set(false,{});write(image+CreateRva,CreateBytes.data(),13);write(image+GeneratorRva,GeneratorBytes.data(),13);
    // Trampolines stay mapped: a game job can still be returning through one when shutdown restores the entry.
}
uint64_t createHook(){return hooked.load()?reinterpret_cast<uint64_t>(&create):0;}
#else
void install(discovery::Sampler&){throw std::runtime_error("world cargo hooks require the game");}
void uninstall(){set(false,{});hooked=false;}
uint64_t createHook(){return 0;}
#endif
}
