#include "baggagegate.h"
#include "codepins.h"
#include "image.h"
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
bool refuse(bool on,uint8_t dstCarrier,bool intoPuppet,bool postsHeld,bool forced){
#ifndef MUTANT_BAGGAGEGATE_FORCED
    if(forced)return false;                             // the game puts back what it had taken out
#else
    (void)forced;
#endif
#ifndef MUTANT_BAGGAGEGATE_OFF
    if(!on)return false;
#endif
    if(!intoMule(dstCarrier))return false;
#ifndef MUTANT_BAGGAGEGATE_AUTHORITY
    if(dstCarrier==carrier::Mule)return intoPuppet;     // a MULE this game runs: its moves are its own
#else
    if(dstCarrier==carrier::Mule)return intoPuppet||postsHeld;
#endif
#ifndef MUTANT_BAGGAGEGATE_SPLIT_POST
    return postsHeld;                                   // a post: refused only where this game runs no MULE
#else
    return true;
#endif
}
bool isPuppet(const uint64_t* puppets,size_t n,uint64_t carrierPtr){
    if(!carrierPtr||!puppets)return false;
    for(size_t i=0;i<n&&i<PuppetsMax;++i)if(puppets[i]==carrierPtr)return true;
    return false;
}
const std::vector<uint8_t> Entry={0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55};
const codepins::Table& pins(){
    static const codepins::Table t={
        // The Xbox app's build: the same entry (the stolen 12 bytes equal) with a 0x10 smaller frame; its reason store is a
        // `mov [rip],edi` (no REX: 6 bytes, the displacement at +2).
        {"baggage can-move check",Check,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0xac,0x24,0x70,0x0b,0xff,0xff,0xb8,0x90,0xf5,0x00,0x00,0xe8},
         {{"xbox",{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0xac,0x24,0x80,0x0b,0xff,0xff,0xb8,0x80,0xf5,0x00,0x00,0xe8}}}},
        {"baggage check reason store",ReasonStore,{0x44,0x89,0x3d,0x62,0x25,0xf2,0x04},{{"xbox",{0x89,0x3d,-1,-1,-1,-1}}}},
    };
    return t;
}
StoreShape reasonStore(const std::string& build){
#ifndef MUTANT_BAGGAGEGATE_XBOX_STORE
    if(build=="xbox")return {2,6};
#else
    (void)build;
#endif
    return {3,7};
}
bool installOn(codepatch::Group& group,codepatch::Memory& memory,codepatch::Arena& arena,mod::ImageBase base,uint64_t hook,uint64_t& entry,std::string& why){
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
    __atomic_store_n(&entry,reinterpret_cast<uint64_t>(tramp),__ATOMIC_SEQ_CST);   // before the jump: the game's other threads may be in the hook the moment it is there
    if(!group.apply({codepatch::code("baggage can-move check",site,jump,Entry)},why)){entry=0;return false;}
    return true;
}
namespace {
std::atomic<bool> postsHeldNow{false},hooked{false};
std::atomic<uint64_t> puppetSet[PuppetsMax];std::atomic<size_t> puppetCount{0};
std::atomic<uint64_t> nChecks{0},nRefused{0},nUnread{0},nOwnMule{0};
}
void setPuppets(const std::vector<uint64_t>& carriers,bool postsHeld){
    size_t n=0;
    for(uint64_t c:carriers)if(c&&n<PuppetsMax)puppetSet[n++].store(c,std::memory_order_relaxed);
    puppetCount.store(n,std::memory_order_release);
    postsHeldNow.store(postsHeld,std::memory_order_relaxed);
}
bool installed(){return hooked.load();}
bool postsHeld(){return postsHeldNow.load(std::memory_order_relaxed);}
Counts counts(){return {nChecks.load(),nRefused.load(),nUnread.load(),nOwnMule.load()};}
#ifdef _WIN32
namespace {
discovery::Sampler* reader=nullptr;mod::ImageBase image={};uint64_t trampoline=0;
codepatch::Group group("baggagegate");
using CheckFn=uint64_t(*)(void*,void*,void*);
uint64_t hook(void* list,void* dst,void* extra){
    ++nChecks;
    const size_t n=puppetCount.load(std::memory_order_acquire);const bool posts=postsHeldNow.load(std::memory_order_relaxed);
    if((n||posts)&&dst&&reader){
        const uint64_t at=reinterpret_cast<uint64_t>(dst);
        uint8_t car=0;uint64_t carrierPtr=0;bool read=reader->read(at,&car,1);
        if(read&&car==carrier::Mule)read=at<=UINT64_MAX-DstCarrierPtr&&reader->read(at+DstCarrierPtr,&carrierPtr,8)&&carrierPtr;
        if(!read)++nUnread;                                                             // unreadable: the game's own check
        else{
            uint64_t set[PuppetsMax];for(size_t i=0;i<n&&i<PuppetsMax;++i)set[i]=puppetSet[i].load(std::memory_order_relaxed);
            const bool intoPuppet=car==carrier::Mule&&isPuppet(set,n,carrierPtr);
            uint8_t forced=0;if(!reader->read(image+Forced,&forced,1))forced=0;   // a build without it: as before
            if(refuse(true,car,intoPuppet,posts,forced!=0)){
                *reinterpret_cast<volatile uint32_t*>(image+Reason)=Refused;           // the game's own "cannot move"; nothing moves
                ++nRefused;return 0;}
            if(car==carrier::Mule)++nOwnMule;}
    }
    return reinterpret_cast<CheckFn>(trampoline)(list,dst,extra);
}
}
void install(discovery::Sampler& s){
    if(hooked.load())return;
    if(auto why=codepins::check(s,pins());!why.empty())throw std::runtime_error(why);
    const auto store=reasonStore(codepins::buildName(s));
    if(!codepins::reaches(s,"reason store",ReasonStore,store.relOff,store.len,Reason).empty())throw std::runtime_error("baggage check: the reason global is not where it was pinned");
    reader=&s;image=s.base;
    std::string why;
    if(!installOn(group,codepatch::process(),codepatch::arena(),s.base,reinterpret_cast<uint64_t>(&hook),trampoline,why))throw std::runtime_error(why);
    hooked=true;
}
void uninstall(){if(!hooked.exchange(false))return;std::string why;group.restore(why);}   // the trampoline stays: a check may be returning through it
#else
void install(discovery::Sampler&){throw std::runtime_error("the baggage gate requires the game");}
void uninstall(){}
#endif
}
