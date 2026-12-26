#include "muletold.h"
#include "image.h"
#include "wrapguard.h"
#include <algorithm>
#include <atomic>
#include <mutex>
#include <stdexcept>
namespace mod::muletold {
const std::vector<uint8_t> Entry={0x40,0x53,0x55,0x56,0x57,0x48,0x83,0xec,0x48,0x8b,0x5a,0x18};
const std::vector<uint8_t> EntryXbox={0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x60};
const std::vector<uint8_t>& entryOf(const mod::ImageBase& base){
    const auto* m=base.map();
#ifndef MUTANT_MULETOLD_ONE_ENTRY
    if(m&&m->name&&std::string(m->name)=="xbox")return EntryXbox;
#else
    (void)m;
#endif
    return Entry;}
const codepins::Table& pins(){
    static const codepins::Table t={
        {"the insert of an AI's notice",Insert,{0x40,0x53,0x55,0x56,0x57,0x48,0x83,0xec,0x48,0x8b,0x5a,0x18,0x48,0x8b,0xfa,0x48,0x8b,0xe9,0x89,0x5c,0x24,0x20,0x48,0x83,0xc1,0x08},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x50,0x8b,0x5a,0x18}}}}};
    return t;}
bool heldKind(uint8_t kind){return std::find(HeldKinds.begin(),HeldKinds.end(),kind)!=HeldKinds.end();}
bool installOn(codepatch::Group& group,codepatch::Memory& memory,codepatch::Arena& arena,mod::ImageBase base,uint64_t hook,uint64_t& entry,std::string& why){
    using codepatch::Jump;
    const uint64_t site=base+Insert;entry=0;const auto& Entry=entryOf(base);
    std::vector<uint8_t> got(Entry.size());
    if(!memory.read(site,got.data(),got.size())){why="what MULEs are told: the game's code is unreadable";return false;}
    if(got!=Entry){why="what MULEs are told: differs from the pinned build";return false;}
#ifndef MUTANT_MULETOLD_BACK
    const auto back=codepatch::jump(Jump::Ind14,0,site+Entry.size());
#else
    const auto back=codepatch::jump(Jump::Ind14,0,site+Entry.size()-3);
#endif
    const auto jump=codepatch::jump(Jump::Rax12,site,hook,Entry.size());
    if(back.empty()||jump.empty()){why="what MULEs are told: the jump does not fit";return false;}
    std::vector<uint8_t> piece(Entry);piece.insert(piece.end(),back.begin(),back.end());
    uint8_t* tramp=arena.put(piece);
    if(!tramp){why="what MULEs are told: no executable piece near the game";return false;}
    __atomic_store_n(&entry,reinterpret_cast<uint64_t>(tramp),__ATOMIC_SEQ_CST);   // before the jump: another thread may be in the hook the moment it is there
    if(!group.apply({codepatch::code("notice insert",site,jump,Entry)},why)){entry=0;return false;}
    return true;}
namespace {
std::atomic<bool> hooked{false},any{false};
std::atomic<uint64_t> nCalls{0},nHeld{0};
std::array<std::atomic<uint64_t>,256> nKinds{};
std::mutex m;std::unordered_set<uint64_t> alone;
}
bool installed(){return hooked.load();}
void hold(const std::unordered_set<uint64_t>& stores){
    if(stores.empty()&&!any.load(std::memory_order_relaxed))return;
    std::lock_guard<std::mutex> l(m);alone=stores;any.store(!stores.empty(),std::memory_order_release);}
bool held(uint64_t lists,uint8_t kind){
    if(!any.load(std::memory_order_acquire))return false;
#ifndef MUTANT_MULETOLD_ANY_KIND
    if(!heldKind(kind))return false;
#endif
    std::lock_guard<std::mutex> l(m);
#ifndef MUTANT_MULETOLD_EVERY_STORE
    return alone.count(lists-ListsAt)!=0;
#else
    (void)lists;return true;
#endif
}
Counts counts(){Counts c;c.calls=nCalls.load();c.held=nHeld.load();for(size_t i=0;i<c.kinds.size();++i)c.kinds[i]=nKinds[i].load();return c;}
#ifdef _WIN32
namespace {
uint64_t trampoline=0;
codepatch::Group group("muletold");
uint64_t insert(uint64_t lists,uint64_t notice){
    const wrapguard::Scope inside;++nCalls;
    if(any.load(std::memory_order_acquire)){const uint8_t kind=*reinterpret_cast<const uint8_t*>(notice+KindAt);
        if(held(lists,kind)){++nHeld;++nKinds[kind];return 0;}}
    return reinterpret_cast<uint64_t(*)(uint64_t,uint64_t)>(trampoline)(lists,notice);}
}
void install(discovery::Sampler& s){
    if(hooked.load())return;
    if(const auto why=codepins::check(s,pins());!why.empty())throw std::runtime_error(why);
    std::string why;
    if(!installOn(group,codepatch::process(),codepatch::arena(),s.base,reinterpret_cast<uint64_t>(&insert),trampoline,why))throw std::runtime_error(why);
    hooked=true;}
void uninstall(){hold({});if(!hooked.exchange(false))return;std::string why;group.restore(why);}   // the trampoline stays: a call may be returning through it
#else
void install(discovery::Sampler&){throw std::runtime_error("what MULEs are told needs the game");}
void uninstall(){hold({});}
#endif
}
