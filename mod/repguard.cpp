#include "codepins.h"
#include "repguard.h"
#include <array>
#include <atomic>
#include <cstring>
#include <stdexcept>
#include "buildsel.h"
#include "codepatch.h"
namespace mod::repguard {
namespace {
constexpr uint64_t JumpRva=0x2759710,HandlerRva=0x2747a90,StubRva=0x275900f,GameStub=0x2730b20;   // the jump, the handler, the padding, the pinned build's middle jump
std::array<std::atomic<uint64_t>,MaxBodies> watched{};std::atomic<uint64_t> lent{0};std::atomic<bool> on{false};std::atomic<uint64_t> skips{0};
#ifdef _WIN32
constexpr uint64_t Jump=JumpRva,Handler=HandlerRva,Stub=StubRva;
using HandlerFn=void(*)(uint64_t,uint64_t,uint64_t,uint64_t);HandlerFn handler=nullptr;
bool isBody(uint64_t e){if(!e)return false;if(lent.load(std::memory_order_acquire)==e)return true;for(auto& b:watched)if(b.load(std::memory_order_relaxed)==e)return true;return false;}
// The rep's MsgEntityRepUpdate handler (rcx: the rep; [rep+0x28]: its EntityRep; [EntityRep+0x80]: the entity).
void guarded(uint64_t rep,uint64_t msg,uint64_t r8,uint64_t r9){
    uint64_t entityRep=0,entity=0;
    if(rep)std::memcpy(&entityRep,reinterpret_cast<void*>(rep+0x28),8);
    if(entityRep)std::memcpy(&entity,reinterpret_cast<void*>(entityRep+0x80),8);
    if(isBody(entity)){skips.fetch_add(1,std::memory_order_relaxed);return;}
    handler(rep,msg,r8,r9);
}
codepatch::Group patches("repguard");
#endif
}
void bodies(const std::vector<uint64_t>& e){for(size_t i=0;i<MaxBodies;++i)watched[i].store(i<e.size()?e[i]:0,std::memory_order_relaxed);}
void borrowed(uint64_t e){lent.store(e,std::memory_order_release);}
bool installed(){return on.load();}
uint64_t skipped(){return skips.load(std::memory_order_relaxed);}
const codepins::Table& pinTable(){
    static const codepins::Table t={
        {"rep update jump",JumpRva,{0xe9}},
        {"rep update handler",HandlerRva,{0x4c,0x8b,0xdc,0x55,0x56,0x41,0x55,0x48,0x8d,0x6c,0x24,0x90,0x48},   // mov r11,rsp; push rbp; push rsi; push r13; lea rbp,[rsp-0x70]; ...
#ifndef MUTANT_REPGUARD_PIN_STEAM_BYTES
            {{"xbox",{0x4c,0x8b,0xdc,0x55,0x41,0x56,0x49,0x8d,0x6b,0xa8,0x48,0x81,0xec}}}   // mov r11,rsp; push rbp; push r14; lea rbp,[r11-0x58]; sub rsp,..
#endif
        }};
    return t;
}
// The pinned build's middle jump (jump -> stub -> handler); absent by design on the Xbox build, whose jump reaches the handler.
const codepins::Table& stubTable(){static const codepins::Table t={{"rep update stub",GameStub,{0xe9},{{"xbox",{}}}}};return t;}
std::string verify(const discovery::Sampler& s){
    const auto& pins=pinTable();
    // the jumps' targets decoded where they are in the running build (codepins.h reaches): a mapped build moves the rel32
    if(!codepins::differs(s,pins[0]).empty())return "rep update jump differs";
#ifndef MUTANT_REPGUARD_XBOX_STUB
    const bool stub=!buildsel::xbox(s);   // the Xbox build's jump goes to the handler itself
#else
    const bool stub=true;
#endif
    if(stub){
        if(!codepins::reaches(s,"rep update jump",JumpRva,1,5,GameStub).empty())return "rep update jump target differs";
        if(!codepins::differs(s,stubTable()[0]).empty())return "rep update stub differs";
        if(!codepins::reaches(s,"rep update stub",GameStub,1,5,HandlerRva).empty())return "rep update stub target differs";
    }else if(!codepins::reaches(s,"rep update jump",JumpRva,1,5,HandlerRva).empty())return "rep update jump target differs";
    if(!codepins::differs(s,pins[1]).empty())return "rep update handler differs";
    if(image::unmapped(s.base+StubRva))return "no padding for the guard stub in this game build";
    uint8_t pad[12]{};
    if(!s.read(s.base+StubRva,pad,12))return "padding unreadable";
#ifndef MUTANT_REPGUARD_PAD
    for(auto c:pad)if(c!=0xcc)return "padding in use";
#endif
    return {};
}
#ifdef _WIN32
void install(discovery::Sampler& s){
    if(on.load())return;
    if(const std::string why=verify(s);!why.empty())throw std::runtime_error(why);
    handler=reinterpret_cast<HandlerFn>(s.base+Handler);
    const auto to=codepatch::rel32(s.base+Jump+5,s.base+Stub);if(!to)throw std::runtime_error("code cannot be written");
    std::string why;if(!patches.apply({codepatch::code("guard stub",s.base+Stub,codepatch::jump(codepatch::Jump::Rax12,s.base+Stub,reinterpret_cast<uint64_t>(&guarded))),
        codepatch::code("update jump",s.base+Jump+1,codepatch::bytesOf(*to))},why))throw std::runtime_error(why);
    on.store(true);
}
#else
void install(discovery::Sampler&){throw std::runtime_error("the rep guard needs the game");}
#endif
}
