#include "codepins.h"
#include "repguard.h"
#include <array>
#include <atomic>
#include <cstring>
#include <stdexcept>
#include "codepatch.h"
namespace mod::repguard {
namespace {
std::array<std::atomic<uint64_t>,MaxBodies> watched{};std::atomic<uint64_t> lent{0};std::atomic<bool> on{false};std::atomic<uint64_t> skips{0};
#ifdef _WIN32
constexpr uint64_t Jump=0x2759710,Handler=0x2747a90,Stub=0x275900f;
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
#ifdef _WIN32
void install(discovery::Sampler& s){
    if(on.load())return;
    uint8_t pad[12]{};
    // the jumps' targets decoded where they are in the running build (codepins.h direct): a mapped build moves the rel32
    if(!mod::codepins::differs(s,"rep update jump",Jump,std::vector<int16_t>{0xe9}).empty())throw std::runtime_error("rep update jump differs");
    if(!mod::codepins::reaches(s,"rep update jump",Jump,1,5,0x2730b20).empty())throw std::runtime_error("rep update jump target differs");
    if(!mod::codepins::differs(s,"rep update stub",0x2730b20,std::vector<int16_t>{0xe9}).empty())throw std::runtime_error("rep update stub differs");
    if(!mod::codepins::reaches(s,"rep update stub",0x2730b20,1,5,Handler).empty())throw std::runtime_error("rep update stub target differs");
    static const uint8_t want[13]={0x4c,0x8b,0xdc,0x55,0x56,0x41,0x55,0x48,0x8d,0x6c,0x24,0x90,0x48};   // mov r11,rsp; push rbp; push rsi; push r13; lea rbp,[rsp-0x70]; ...
    if(!mod::codepins::differs(s,"rep update handler",Handler,want,13).empty())throw std::runtime_error("rep update handler differs");
    if(!s.read(s.base+Stub,pad,12))throw std::runtime_error("padding unreadable");for(auto c:pad)if(c!=0xcc)throw std::runtime_error("padding in use");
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
