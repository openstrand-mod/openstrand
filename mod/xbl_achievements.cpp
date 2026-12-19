#include "xbl_achievements.h"
#include <cstring>

namespace mod::xblach {
namespace {
std::atomic<Hook*> g_hook{nullptr};
std::atomic<FnUpdate> g_original{nullptr};   // kept after the hook object: a call through a patch never left in place has a way on
constexpr uint32_t kLinesMax=256;
std::string cstr(const std::function<bool(uint64_t,void*,size_t)>& r,uint64_t a,size_t cap){
    std::string s;char c=0;
    for(size_t i=0;i<cap&&r(a+i,&c,1)&&c;++i)s+=c;
    return s;
}
std::string verdict(bool blocked,const std::string& why){return blocked?"blocked"+(why.empty()?std::string():": "+why):"passed";}
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
}

// The Xbox build's own bytes (package 1.4.1961.0). -1: a rel32 or rip displacement, each target checked on its own.
const std::vector<Pin>& pins(){
    static const std::vector<Pin> p={
        // r9 = scid, rcx = the Xbox Live context, [rsp+0x28] = percent, r8d = title id, [rsp+0x20] = id string, rdx = xuid, [rsp+0x30] = the
        // async block; the call; esi = the call succeeded; the id string's release; a failed call frees the 0x38-byte block; then the wait:
        // until the flag is set, Sleep(1).
        {Protocol,"Xbox achievements: the TrophySystem worker's call, result and wait",{0x4c,0x89,0x64,0x24,0x30,0x4c,0x8b,0xce,0x48,0x8b,0xc8,0x44,0x89,0x6c,0x24,0x28,0x44,0x8b,0xc5,0x48,0x89,0x7c,0x24,0x20,0x49,0x8b,0xd6,0xe8,-1,-1,-1,-1,0x48,0x8b,0x7c,0x24,0x40,0x8b,0xf0,0xc1,0xee,0x1f,0x48,0x8d,0x05,-1,-1,-1,-1,0x40,0x80,0xf6,0x01,0x48,0x83,0xc7,0xf0,0x48,0x3b,0xf8,0x74,0x22,0xba,0xff,0xff,0xff,0xff,0xf0,0x0f,0xc1,0x17,0x0f,0xba,0xf2,0x1f,0x83,0xfa,0x01,0x75,0x10,0x48,0x8b,0xcf,0xe8,-1,-1,-1,-1,0x48,0x8b,0xcf,0xe8,-1,-1,-1,-1,0x40,0x84,0xf6,0x75,0x0d,0xba,0x38,0x00,0x00,0x00,0x49,0x8b,0xcc,0xe8,-1,-1,-1,-1,0x80,0x3d,-1,-1,-1,-1,0x00,0x75,0x15,0x90,0xb9,0x01,0x00,0x00,0x00,0xff,0x15,-1,-1,-1,-1,0x80,0x3d,-1,-1,-1,-1,0x00,0x74,0xec}},
        {FlagClear,"Xbox achievements: the flag cleared before the call",{0xc6,0x05,-1,-1,-1,-1,0x00}},
        {CallbackLea,"Xbox achievements: the completion routine given to the async block",{0x48,0x8d,0x05,-1,-1,-1,-1}},
        // the routine's end: frees the 0x18 context after setting the flag, then the block
        {FlagSet-5,"Xbox achievements: the completion routine sets the flag",{0xba,0x18,0x00,0x00,0x00,0xc6,0x05,-1,-1,-1,-1,0x01,0x48,0x8b,0xcb,0xe8,-1,-1,-1,-1,0xba,0x38,0x00,0x00,0x00,0x48,0x8b,0xcf}},
        // the library's entry: refuses a null scid or id (E_INVALIDARG), passes the seven arguments on
        {Update,"Xbox achievements: XblAchievementsUpdateAchievementForTitleIdAsync",{0x48,0x83,0xec,0x58,0x48,0xc7,0x44,0x24,0x40,0xfe,0xff,0xff,0xff,0x4c,0x8b,0xd1,0x4d,0x85,0xc9,0x75,0x07,0xb8,0x57,0x00,0x07,0x80,0xeb,0x40,0x48,0x8b,0x8c,0x24,0x80,0x00,0x00,0x00,0x48,0x85,0xc9,0x75,0x07,0xb8,0x57,0x00,0x07,0x80,0xeb,0x2c,0x48,0x8b,0x84,0x24,0x90,0x00,0x00,0x00,0x48,0x89,0x44,0x24,0x30,0x8b,0x84,0x24,0x88,0x00,0x00,0x00,0x89,0x44,0x24,0x28,0x48,0x89,0x4c,0x24,0x20,0x49,0x8b,0xca,0xe8}},
    };
    return p;
}
uint64_t ripTarget(const std::function<bool(uint64_t,void*,size_t)>& read,uint64_t at,unsigned relOff,unsigned len){
    int32_t rel=0;
    if(!read||!read(at+relOff,&rel,4))return 0;
    return at+len+uint64_t(int64_t(rel));
}

Hook* Hook::current(){return g_hook.load(std::memory_order_acquire);}
Hook::~Hook(){if(g_hook.load()==this)g_hook.store(nullptr);}
void Hook::arm(){State off=State::Off;state_.compare_exchange_strong(off,State::Waiting);}
void Hook::say(std::string line){std::lock_guard<std::mutex> g(lock_);if(lines_.size()<512)lines_.push_back(std::move(line));}
std::vector<std::string> Hook::take(){std::lock_guard<std::mutex> g(lock_);std::vector<std::string> v(lines_.begin(),lines_.end());lines_.clear();return v;}
void Hook::fail(const std::string& why){state_.store(State::Failed);say("ACHIEVEMENTS guard FAILED (Xbox): "+why+"; the game's Xbox achievements are NOT guarded in this session\n");}
std::string Hook::nameOf(const char* p){
    const uint64_t a=reinterpret_cast<uintptr_t>(p);
    if(!a||!read_)return "<unreadable>";
    const std::string s=cstr(read_,a,63);
    return achievements::sanitize(s.data(),s.size());
}
std::string Hook::status() const {
    switch(state()){
    case State::Installed:return "Xbox: on ("+std::to_string(calls_.load())+" achievement calls, "+std::to_string(blocked_.load())+" held back)";
    case State::Waiting:return "Xbox: waiting";
    case State::Failed:return "Xbox: failed";
    default:return "Xbox: off";
    }
}
bool Hook::restore(std::string& why){
    if(!group_)return true;
    const bool ok=group_->restore(why);
    if(g_hook.load()==this)g_hook.store(nullptr);
    return ok;
}

Hook::State Hook::step(const Env& env,uint64_t now){
    (void)now;
    if(state()!=State::Waiting)return state();
    if(!env.read||!env.imageBase){fail("no game image to read");return state();}
    read_=env.read;write_=env.write;
    const uint64_t B=env.imageBase;
    // Every byte the hold relies on, at the Xbox build's own places.
    for(const auto& p:pins()){
        std::vector<uint8_t> got(p.bytes.size());
        if(!env.read(B+p.rva,got.data(),got.size())){fail(std::string(p.name)+" ("+hex(p.rva)+") is not readable");return state();}
        for(size_t i=0;i<got.size();++i)
#ifndef MUTANT_XBLACH_NO_PINS
            if(p.bytes[i]>=0&&got[i]!=uint8_t(p.bytes[i])){fail(std::string(p.name)+" ("+hex(p.rva)+") differs from the Xbox build");return state();}
#else
            {}
#endif
    }
    // The targets: the call reaches the library, the routine given to the block is the one that sets the flag, and the
    // clear, the set and the wait's two reads are the same byte.
    const uint64_t callTo=ripTarget(env.read,B+CallSite,1,5);
    const uint64_t routine=ripTarget(env.read,B+CallbackLea,3,7);
    const uint64_t cleared=ripTarget(env.read,B+FlagClear,2,7),set=ripTarget(env.read,B+FlagSet,2,7);
    const uint64_t wait1=ripTarget(env.read,B+WaitCmp1,2,7),wait2=ripTarget(env.read,B+WaitCmp2,2,7);
    if(callTo!=B+Update){fail("the worker's call does not reach XblAchievementsUpdateAchievementForTitleIdAsync");return state();}
    if(routine!=B+Callback){fail("the async block's completion routine is not the one that sets the flag");return state();}
#ifndef MUTANT_XBLACH_ANY_FLAG
    if(!cleared||cleared!=set||cleared!=wait1||cleared!=wait2){fail("the worker's done flag is not one byte (clear "+hex(cleared-B)+", set "+hex(set-B)+", wait "+hex(wait1-B)+"/"+hex(wait2-B)+")");return state();}
#endif
    flag_=cleared;
    original_=env.original?env.original:reinterpret_cast<FnUpdate>(uintptr_t(callTo));
    g_original.store(original_,std::memory_order_release);
    codepatch::Memory& memory=env.memory?*env.memory:codepatch::process();
    codepatch::Arena& arena=env.arena?*env.arena:codepatch::arena();
    // A piece near the game: jmp [rip+0] to the detour; the call site's rel32 goes to the piece.
    const auto far=codepatch::jump(codepatch::Jump::Ind14,0,uint64_t(uintptr_t(&detUpdate)));
    uint8_t* piece=arena.put(far);
    if(!piece){fail("no executable piece near the game");return state();}
    const auto call=codepatch::jump(codepatch::Jump::Call5,B+CallSite,uint64_t(uintptr_t(piece)));
    if(call.empty()){fail("the piece is out of a call's reach");return state();}
    std::vector<uint8_t> expect(5);
    if(!env.read(B+CallSite,expect.data(),5)){fail("the call site is not readable");return state();}
    group_=env.table?std::make_unique<codepatch::Group>("achievements-xbox",memory,*env.table):std::make_unique<codepatch::Group>("achievements-xbox");
    g_hook.store(this,std::memory_order_release);
    std::string why;
    if(!group_->apply({codepatch::code("achievements XblAchievementsUpdateAchievementForTitleIdAsync call",B+CallSite,call,expect)},why)){
        g_hook.store(nullptr);fail("the call site could not be patched: "+why);return state();}
    state_.store(State::Installed,std::memory_order_release);
    say("ACHIEVEMENTS guard ON (Xbox): the TrophySystem worker's XblAchievementsUpdateAchievementForTitleIdAsync call; in ordinary play every "
        "call reaches Xbox Live, held back while a test tool is in use and for the session after a spawn, a lab command or god mode "
        "(a held-back call never reaches the library: the worker's wait ends at once and it frees its own block)\n");
    return state();
}

int32_t Hook::detUpdate(void* context,uint64_t xuid,uint32_t titleId,const char* scid,const char* achievementId,uint32_t percent,void* async){
    Hook* h=current();
    if(!h){FnUpdate o=g_original.load(std::memory_order_acquire);return o?o(context,xuid,titleId,scid,achievementId,percent,async):HeldResult;}
#ifndef MUTANT_XBLACH_PASS_ALWAYS
    const bool block=h->guard_.blocked();
#else
    const bool block=false;
#endif
    const uint32_t nth=h->calls_.fetch_add(1,std::memory_order_relaxed)+1;
    if(block)h->blocked_.fetch_add(1,std::memory_order_relaxed);
    if(nth<=kLinesMax)h->say("ACHIEVEMENTS Xbox update "+h->nameOf(achievementId)+" "+std::to_string(percent)+"% ("+verdict(block,block?h->guard_.why():std::string())+")\n");
#ifndef MUTANT_XBLACH_BLOCK_FORWARDS
    if(!block)return h->original_(context,xuid,titleId,scid,achievementId,percent,async);
#else
    return h->original_(context,xuid,titleId,scid,achievementId,percent,async);
#endif
    // Held back: the library never sees it. The worker waits for its done flag after any call: set it now (the worker's
    // own thread, which cleared it before the call), and fail the call so the worker frees its block.
#ifndef MUTANT_XBLACH_NO_FLAG
    const uint8_t one=1;
    if(h->write_)h->write_(h->flag_,&one,1);else *reinterpret_cast<volatile uint8_t*>(uintptr_t(h->flag_))=1;
#endif
    return HeldResult;
}
}
