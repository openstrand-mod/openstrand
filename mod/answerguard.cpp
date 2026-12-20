#include "answerguard.h"
#include "codepatch.h"
#include "gamelayout.h"
#include "wrapguard.h"
#include <atomic>
#include <cstring>
#include <stdexcept>
namespace mod::answerguard {
namespace {
namespace reader=game::AnswerReader;
constexpr int32_t SkipRest=0x40000000;   // far above any nesting: the game's own `{` `[` add 1, `}` `]` take 1
std::atomic<uint64_t> drops{0};std::atomic<bool> on{false};
template<class T> T field(const void* h,uint64_t at){T v;std::memcpy(&v,static_cast<const uint8_t*>(h)+at,sizeof v);return v;}
#ifdef _WIN32
using ObjectEndFn=uint64_t(*)(void*);using ValueFn=uint64_t(*)(void*,void*,void*,void*);
ObjectEndFn gameObjectEnd=nullptr;ValueFn gameValue=nullptr;
uint64_t wrapObjectEnd(void* h){const wrapguard::Scope inside;return stray(h)?0:gameObjectEnd(h);}
uint64_t wrapValue(void* h,void* text,void* kind,void* name){const wrapguard::Scope inside;return stray(h)?0:gameValue(h,text,kind,name);}
codepatch::Group patches("answerguard");
#endif
}
bool stray(void* h){
    if(field<int32_t>(h,reader::Skip)>0)return false;   // the game's handlers return at once by themselves
#ifndef MUTANT_ANSWERGUARD_NEVER
    if(field<int32_t>(h,reader::Depth)>0)return false;
#else
    return false;
#endif
#ifndef MUTANT_ANSWERGUARD_SKIP
    std::memcpy(static_cast<uint8_t*>(h)+reader::Skip,&SkipRest,sizeof SkipRest);
#endif
    drops.fetch_add(1,std::memory_order_relaxed);
    return true;
}
uint64_t dropped(){return drops.load(std::memory_order_relaxed);}
bool installed(){return on.load();}
const codepins::Table& pinTable(){
    static const codepins::Table t={
        {"answer reader object end",0x19e5b70,{0x40,0x55,0x56,0x48,0x8d,0x6c,0x24,0xb1,0x48,0x81,0xec,0xc8,0,0,0},   // push rbp; push rsi; lea rbp,[rsp-0x4f]; sub rsp,0xc8
            {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x60,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x50,0x8b,0x41,0x38}}}},   // push rbx; sub rsp,0x60; the cookie; mov eax,[rcx+0x38] (Skip)
        {"answer reader value",0x19e6000,{0x4c,0x8b,0xdc,0x55,0x41,0x55,0x41,0x56,0x41,0x57,0x49,0x8d,0x6b,0xa1,0x48,0x81,0xec,0xc8,0,0,0},   // mov r11,rsp; push rbp, r13, r14, r15; lea rbp,[r11-0x5f]; sub rsp,0xc8
            {{"xbox",{0x4c,0x8b,0xdc,0x55,0x53,0x57,0x49,0x8d,0x6b,0xa1,0x48,0x81,0xec,0,1,0,0}}}}};   // mov r11,rsp; push rbp, rbx, rdi; lea rbp,[r11-0x5f]; sub rsp,0x100
    return t;
}
std::string verify(const discovery::Sampler& s){
    const auto& pins=pinTable();
    const struct {uint64_t slot;const codepins::Pin& fn;} wants[]={{reader::Vtable+reader::ObjectEndSlot,pins[0]},{reader::Vtable+reader::ValueSlot,pins[1]}};
    for(const auto& w:wants){
        if(auto why=codepins::differs(s,w.fn);!why.empty())return why;
        if(image::unmapped(s.base+w.slot))return std::string(w.fn.name)+": no place for its slot in this game build";
        uint64_t held=0;
        if(!s.read(s.base+w.slot,&held,sizeof held))return std::string(w.fn.name)+": its slot is not readable";
#ifndef MUTANT_ANSWERGUARD_SLOT
        if(held!=s.base+w.fn.rva)return std::string(w.fn.name)+": its slot holds another function";
#endif
    }
    return {};
}
#ifdef _WIN32
void install(discovery::Sampler& s){
    if(on.load())return;
    if(const auto why=verify(s);!why.empty())throw std::runtime_error(why);
    const auto& pins=pinTable();const uint64_t end=s.base+pins[0].rva,value=s.base+pins[1].rva;
    gameObjectEnd=reinterpret_cast<ObjectEndFn>(end);gameValue=reinterpret_cast<ValueFn>(value);   // before a worker can come in
    std::string why;
    if(!patches.apply({codepatch::slot("object end",s.base+(reader::Vtable+reader::ObjectEndSlot),reinterpret_cast<uint64_t>(&wrapObjectEnd),end),
        codepatch::slot("value",s.base+(reader::Vtable+reader::ValueSlot),reinterpret_cast<uint64_t>(&wrapValue),value)},why))throw std::runtime_error(why);
    on.store(true);
}
#else
void install(discovery::Sampler&){throw std::runtime_error("the answer guard needs the game");}
#endif
}
