#include "worldcargo.h"
#include "codepins.h"
#include "image.h"
#include "../common/hash.h"
#include "codepatch.h"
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
    return std::to_string(common::fnv1a64(endpoint+'\0'+credential));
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
// The creator's and the generator job's entries. The Xbox app's build (docs/design/xbox.md) has both: the creator 0x2d389f0
// (same manager in rcx, record in rdx) starts with other instructions, and its 13th byte falls inside a `sub rsp,imm32`, so
// 16 bytes (whole instructions) are the ones stolen there; the job 0x3a32990 starts with other registers and frame sizes,
// 13 bytes ending on an instruction there too. No RIP-relative operand in any of them.
const codepins::Pin CreatePin{"cargo creation entry",CreateRva,{0x4c,0x8b,0xdc,0x53,0x41,0x56,0x48,0x81,0xec,0x58,0x01,0x00,0x00},
    {{"xbox",{0x48,0x89,0x5c,0x24,0x20,0x55,0x57,0x41,0x56,0x48,0x81,0xec,0x50,0x01,0x00,0x00}}}};
// Whole instructions through lea rbp,[rsp-0x2d0]; no RIP-relative operands.
const codepins::Pin GeneratorPin{"generator job entry",GeneratorRva,{0x40,0x55,0x56,0x41,0x57,0x48,0x8d,0xac,0x24,0x30,0xfd,0xff,0xff},
    {{"xbox",{0x40,0x55,0x57,0x41,0x56,0x48,0x8d,0xac,0x24,0x50,0xfd,0xff,0xff}}}};
struct State {bool on=false;std::set<std::string> ids;};
std::shared_ptr<const State> state=std::make_shared<State>();
std::atomic<uint64_t> rejected{0};std::atomic<bool> hooked{false};
}
const codepins::Pin& createPin(){return CreatePin;}
const codepins::Pin& generatorPin(){return GeneratorPin;}
namespace {
const std::vector<codepins::Pin>& carrierPins(){
    static const std::vector<codepins::Pin> v={
        {"carrier remove",CarrierRemoveRva,{0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x89,0x74,0x24,0x48,0x48,0x8d,0x99,0xa0,0x00},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x20}}}},
        {"carrier add",CarrierAddRva,{0x48,0x89,0x5c,0x24,0x10,0x55,0x56,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,-1,-1,-1,-1},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57}}}}};
    return v;
}
}
std::string carrierCallsDiffer(const discovery::Sampler& s){
    for(auto p:carrierPins()){
#ifdef MUTANT_WORLDCARGO_CARRIER_PINNED
        p.builds.clear();
#endif
        if(auto why=codepins::differs(s,p);!why.empty())return why;
    }
    return {};
}
std::string muleTakeDiffers(const discovery::Sampler& s){
    static const codepins::Pin p{"mule take",MuleTakeRva,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1},
        {{"xbox",{0x40,0x53,0x55,0x41,0x56,0x48,0x83,0xec,0x70,0x48,0x8b,0x05,-1,-1,-1,-1}}}};
#ifndef MUTANT_WORLDCARGO_CARRIER_PINNED
    return codepins::differs(s,p);
#else
    codepins::Pin q=p;q.builds.clear();return codepins::differs(s,q);
#endif
}
std::vector<uint8_t> stolen(const discovery::Sampler& s,const codepins::Pin& pin){
    bool own=false;
#ifndef MUTANT_WORLDCARGO_STOLEN_PINNED
    const auto& want=codepins::wanted(s,pin,own);
#else
    const auto& want=(void(codepins::wanted(s,pin,own)),pin.bytes);
#endif
    std::vector<uint8_t> out;for(auto b:want){if(b<0)return {};out.push_back(uint8_t(b));}
    return out;
}
std::string verify(const discovery::Sampler& s){
#ifndef MUTANT_WORLDCARGO_BYTES
    if(!codepins::differs(s,CreatePin).empty())return "cargo creation entry differs from this game build";
    if(!codepins::differs(s,GeneratorPin).empty())return "generator job entry differs from this game build";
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
mod::ImageBase image={};discovery::Sampler* reader=nullptr;uint8_t* createTrampoline=nullptr;uint8_t* generatorTrampoline=nullptr;
thread_local uint32_t jobUid=0,jobSeed=0;
using Create=uint64_t(*)(uint64_t,uint8_t*);
using Job=void(*)(uint64_t,uint8_t*);
codepatch::Group entries("worldcargo");
// The entry's first 13 bytes, then `jmp [rip]` back to the rest of it: an arena piece taken once and rewritten on each
// install (it stays: a game job can still be returning through it after shutdown restored the entry).
uint8_t* trampoline(uint8_t*& piece,uint64_t at,const std::vector<uint8_t>& bytes){
    if(!piece)piece=codepatch::arena().take(48);
    if(!piece)throw std::runtime_error("world cargo trampoline allocation failed");
    const size_t n=bytes.size();
    std::memcpy(piece,bytes.data(),n);const auto back=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(piece)+n,at+n);
    std::memcpy(piece+n,back.data(),back.size());codepatch::process().flush(piece,n+back.size());return piece;}
// Entry patches use mov rax,imm64; jmp rax; nop. The trampoline's tail preserves registers, including the prologue's r11 stack pointer.
codepatch::Item patch(const char* what,uint64_t at,uint64_t to){return codepatch::code(what,at,codepatch::jump(codepatch::Jump::Rax12,at,to,13));}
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
    image=s.base;reader=&s;const auto createStolen=stolen(s,CreatePin),generatorStolen=stolen(s,GeneratorPin);
    if(createStolen.size()<13||generatorStolen.size()<13)throw std::runtime_error("world cargo entries are not whole bytes");
    trampoline(createTrampoline,image+CreateRva,createStolen);trampoline(generatorTrampoline,image+GeneratorRva,generatorStolen);
    std::string why;
    if(!entries.apply({patch("generator entry",image+GeneratorRva,reinterpret_cast<uint64_t>(&generate)),patch("create entry",image+CreateRva,reinterpret_cast<uint64_t>(&create))},why))
        throw std::runtime_error(why);
    hooked=true;
}
void uninstall(){if(!hooked.exchange(false))return;set(false,{});entries.restore();
    // Trampolines stay mapped: a game job can still be returning through one when shutdown restores the entry.
}
uint64_t createHook(){return hooked.load()?reinterpret_cast<uint64_t>(&create):0;}
#else
void install(discovery::Sampler&){throw std::runtime_error("world cargo hooks require the game");}
void uninstall(){set(false,{});hooked=false;}
uint64_t createHook(){return 0;}
#endif
}
