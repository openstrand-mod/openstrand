#include "baggagegate.h"
#include <atomic>
#include <cstring>
#include <stdexcept>
namespace mod::baggagegate {
bool intoMule(uint8_t c){
#ifndef MUTANT_BAGGAGEGATE_POST
    return c==carrier::Mule||c==carrier::MulePost;
#else
    return c==carrier::Mule;
#endif
}
bool refuse(bool on,bool puppetsHere,uint8_t dstCarrier){
#ifndef MUTANT_BAGGAGEGATE_OFF
    if(!on)return false;
#endif
#ifndef MUTANT_BAGGAGEGATE_AUTHORITY
    if(!puppetsHere)return false;                       // this game runs its MULEs itself: its moves are its own
#endif
    return intoMule(dstCarrier);
}
const std::vector<uint8_t> Entry={0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55};
const codepins::Table& pins(){
    static const codepins::Table t={
        {"baggage can-move check",Check,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0xac,0x24,0x70,0x0b,0xff,0xff,0xb8,0x90,0xf5,0x00,0x00,0xe8}},
        {"baggage check reason store",ReasonStore,{0x44,0x89,0x3d,0x62,0x25,0xf2,0x04}},
    };
    return t;
}
bool installOn(codepatch::Group& group,codepatch::Memory& memory,codepatch::Arena& arena,uint64_t base,uint64_t hook,uint64_t& entry,std::string& why){
    using codepatch::Jump;
    const uint64_t site=base+Check;entry=0;
    std::vector<uint8_t> got(Entry.size());
    if(!memory.read(site,got.data(),got.size())){why="baggage check: the game's code is unreadable";return false;}
    if(got!=Entry){why="baggage check: differs from the pinned build";return false;}
#ifndef MUTANT_BAGGAGEGATE_BACK
    auto back=codepatch::jump(Jump::Ind14,0,site+Entry.size());
#else
    auto back=codepatch::jump(Jump::Ind14,0,site+Entry.size()-1);
#endif
    auto jump=codepatch::jump(Jump::Rax12,site,hook,Entry.size());
    if(back.empty()||jump.empty()){why="baggage check: the jump does not fit";return false;}
    std::vector<uint8_t> piece(Entry);piece.insert(piece.end(),back.begin(),back.end());
    uint8_t* tramp=arena.put(piece);
    if(!tramp){why="baggage check: no executable piece near the game";return false;}
    if(!group.apply({codepatch::code("baggage can-move check",site,jump,Entry)},why))return false;
    entry=reinterpret_cast<uint64_t>(tramp);return true;
}
namespace {
std::atomic<bool> puppets{false},hooked{false};
std::atomic<uint64_t> nChecks{0},nRefused{0},nUnread{0};
}
void setPuppets(bool p){puppets.store(p,std::memory_order_relaxed);}
bool installed(){return hooked.load();}
Counts counts(){return {nChecks.load(),nRefused.load(),nUnread.load()};}
#ifdef _WIN32
namespace {
discovery::Sampler* reader=nullptr;uint64_t image=0,trampoline=0;
codepatch::Group group("baggagegate");
using CheckFn=uint64_t(*)(void*,void*,void*);
uint64_t hook(void* list,void* dst,void* extra){
    ++nChecks;
    if(puppets.load(std::memory_order_relaxed)&&dst&&reader){
        uint8_t car=0;
        if(!reader->read(reinterpret_cast<uint64_t>(dst),&car,1))++nUnread;           // unreadable: the game's own check
        else if(refuse(true,true,car)){
            *reinterpret_cast<volatile uint32_t*>(image+Reason)=Refused;               // the game's own "cannot move"; nothing moves
            ++nRefused;return 0;}
    }
    return reinterpret_cast<CheckFn>(trampoline)(list,dst,extra);
}
}
void install(discovery::Sampler& s){
    if(hooked.load())return;
    if(auto why=codepins::check(s,pins());!why.empty())throw std::runtime_error(why);
    int32_t disp=0;
    if(!s.read(s.base+ReasonStore+3,&disp,4)||s.base+ReasonStore+7+int64_t(disp)!=s.base+Reason)throw std::runtime_error("baggage check: the reason global is not where it was pinned");
    reader=&s;image=s.base;
    std::string why;uint64_t entry=0;
    if(!installOn(group,codepatch::process(),codepatch::arena(),s.base,reinterpret_cast<uint64_t>(&hook),entry,why))throw std::runtime_error(why);
    trampoline=entry;hooked=true;
}
void uninstall(){if(!hooked.exchange(false))return;std::string why;group.restore(why);}   // the trampoline stays: a check may be returning through it
#else
void install(discovery::Sampler&){throw std::runtime_error("the baggage gate requires the game");}
void uninstall(){}
#endif
}
