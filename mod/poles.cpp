#include "poles.h"
#include "buildsel.h"
#include "image.h"
#include "wrapguard.h"
#include <atomic>
#include <stdexcept>
namespace mod::poles {
const std::vector<uint8_t> SteamEntry={0x4c,0x8b,0xdc,0x55,0x56,0x49,0x8d,0x6b,0x88,0x48,0x81,0xec,0x68,0x01,0x00,0x00};
const std::vector<uint8_t> XboxEntry={0x4c,0x8b,0xdc,0x55,0x41,0x55,0x49,0x8d,0x6b,0x88,0x48,0x81,0xec,0x68,0x01,0x00,0x00};   // the same up to one more register kept (17 bytes, whole instructions)
const std::vector<uint8_t>& entryOf(mod::ImageBase base){return buildsel::xbox(base)?XboxEntry:SteamEntry;}
const codepins::Table& pins(){
    static const codepins::Table t={
        {"a camp's scan pole alarm",Alarm,{0x4c,0x8b,0xdc,0x55,0x56,0x49,0x8d,0x6b,0x88,0x48,0x81,0xec,0x68,0x01,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x45,0xe8,0x49,0x89,0x7b,0xe8,0x48,0x8d,0x71,0x18},{{"xbox",{0x4c,0x8b,0xdc,0x55,0x41,0x55,0x49,0x8d,0x6b,0x88,0x48,0x81,0xec,0x68,0x01,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x45,0xe0,0x49,0x89,0x5b,0x10,0x4c,0x8d,0x69,0x18}}}}};
    return t;}
bool installOn(codepatch::Group& group,codepatch::Memory& memory,codepatch::Arena& arena,mod::ImageBase base,uint64_t hook,uint64_t& entry,std::string& why){
    using codepatch::Jump;
    const uint64_t site=base+Alarm;entry=0;const auto& Entry=entryOf(base);
    std::vector<uint8_t> got(Entry.size());
    if(!memory.read(site,got.data(),got.size())){why="scan poles: the game's code is unreadable";return false;}
    if(got!=Entry){why="scan poles: differs from the pinned build";return false;}
#ifndef MUTANT_POLES_BACK
    const auto back=codepatch::jump(Jump::Ind14,0,site+Entry.size());
#else
    const auto back=codepatch::jump(Jump::Ind14,0,site+Entry.size()-4);
#endif
    const auto jump=codepatch::jump(Jump::Rax12,site,hook,Entry.size());
    if(back.empty()||jump.empty()){why="scan poles: the jump does not fit";return false;}
    std::vector<uint8_t> piece(Entry);piece.insert(piece.end(),back.begin(),back.end());
    uint8_t* tramp=arena.put(piece);
    if(!tramp){why="scan poles: no executable piece near the game";return false;}
    __atomic_store_n(&entry,reinterpret_cast<uint64_t>(tramp),__ATOMIC_SEQ_CST);   // before the jump: another thread may be in the hook the moment it is there
    if(!group.apply({codepatch::code("scan pole alarm",site,jump,Entry)},why)){entry=0;return false;}
    return true;}
namespace {
std::atomic<bool> hooked{false},still{false};
std::atomic<uint64_t> nCalls{0},nHeld{0};
}
bool installed(){return hooked.load();}
void quiet(bool on){still.store(on,std::memory_order_release);}
Counts counts(){return {nCalls.load(),nHeld.load()};}
#ifdef _WIN32
namespace {
uint64_t trampoline=0;
codepatch::Group group("poles");
void alarm(uint64_t sensor,uint64_t place,uint64_t found,double loud){   // the fourth is a float in xmm3: the low half of what is passed on as it came
    const wrapguard::Scope inside;++nCalls;
    if(still.load(std::memory_order_acquire)){++nHeld;return;}
    reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,double)>(trampoline)(sensor,place,found,loud);}
}
void install(discovery::Sampler& s){
    if(hooked.load())return;
    if(const auto why=codepins::check(s,pins());!why.empty())throw std::runtime_error(why);
    std::string why;
    if(!installOn(group,codepatch::process(),codepatch::arena(),s.base,reinterpret_cast<uint64_t>(&alarm),trampoline,why))throw std::runtime_error(why);
    hooked=true;}
void uninstall(){still=false;if(!hooked.exchange(false))return;std::string why;group.restore(why);}   // the trampoline stays: a call may be returning through it
#else
void install(discovery::Sampler&){throw std::runtime_error("the scan poles need the game");}
void uninstall(){still=false;}
#endif
}
