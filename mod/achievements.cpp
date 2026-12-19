#include "achievements.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::achievements {
namespace {
std::atomic<Hook*> g_hook{nullptr};
constexpr uint64_t kRetryMs=250,kGiveUpMs=180000,kCountsMs=60000;
constexpr size_t kLinesKept=1024;
}

const char* name(Source s){
    switch(s){
    case Source::TestCopy:return "TestCopy";case Source::TestMode:return "TestMode";case Source::Panel:return "Panel";
    case Source::Editor:return "Editor";case Source::Godmode:return "Godmode";case Source::Spawn:return "Spawn";
    case Source::Command:return "Command";case Source::Action:return "Action";}
    return "?";
}
const char* name(Method m){
    switch(m){
    case Method::SetAchievement:return "SetAchievement";case Method::SetStatInt:return "SetStat(int32)";
    case Method::SetStatFloat:return "SetStat(float)";case Method::Progress:return "IndicateAchievementProgress";
    case Method::Store:return "StoreStats";}
    return "?";
}

// ---------------------------------------------------------------- the rule
void Guard::hold(Source s,bool on){
    if(!isHold(s))return;
    const uint32_t bit=1u<<unsigned(s);
#ifndef MUTANT_ACH_HOLD_STICKS
    if(on)held_.fetch_or(bit,std::memory_order_acq_rel);else held_.fetch_and(~bit,std::memory_order_acq_rel);
#else
    if(on)held_.fetch_or(bit,std::memory_order_acq_rel);
#endif
#ifndef MUTANT_ACH_HOLD_NO_TAINT
    if(on&&isTaint(s))taint(s);
#endif
}
void Guard::taint(Source s){
    if(!isTaint(s))return;
    uses_[unsigned(s)].fetch_add(1,std::memory_order_relaxed);
#ifndef MUTANT_ACH_NO_TAINT
    tainted_.fetch_or(1u<<unsigned(s),std::memory_order_acq_rel);
#endif
}
std::string Guard::why() const {
    const uint32_t h=held_.load(std::memory_order_acquire),t=tainted_.load(std::memory_order_acquire);
    for(unsigned i=0;i<SourceCount;++i)if(h&1u<<i)return std::string("held: ")+name(Source(i));
    for(unsigned i=0;i<SourceCount;++i)if(t&1u<<i)return std::string("tainted: ")+name(Source(i));
    return {};
}
void apply(Guard& g,const Inputs& now,Inputs& before){
#ifndef MUTANT_ACH_TESTCOPY_IGNORED
    g.hold(Source::TestCopy,now.testCopy);
#endif
    g.hold(Source::TestMode,now.testMode);g.hold(Source::Panel,now.panel);
    g.hold(Source::Editor,now.editor);g.hold(Source::Godmode,now.godmode);
#ifndef MUTANT_ACH_COUNTERS_IGNORED
    if(now.commands>before.commands)g.taint(Source::Command);
    if(now.placed>before.placed)g.taint(Source::Spawn);
    if(now.actions>before.actions)g.taint(Source::Action);
#endif
    before=now;
}

// ---------------------------------------------------------------- pins
std::vector<int16_t> signature(const std::string& hex){
    std::vector<int16_t> out;size_t i=0;
    while(i<hex.size()){
        if(hex[i]==' '){++i;continue;}
        const size_t j=hex.find(' ',i),end=j==std::string::npos?hex.size():j;
        const std::string tok=hex.substr(i,end-i);i=end;
        if(tok=="??"){out.push_back(-1);continue;}
        if(tok.size()!=2||!std::isxdigit(static_cast<unsigned char>(tok[0]))||!std::isxdigit(static_cast<unsigned char>(tok[1])))return {};
        out.push_back(int16_t(std::stoi(tok,nullptr,16)));
    }
    return out;
}
const codepins::Table& pins(){
    // ds.exe's own use of ISteamUserStats012, from Stranded Together (native/mod/steam_stats.cpp kSites, VA - 0x140000000).
    static const codepins::Table table={
        {"steam stats: the interface's init (GetHSteamUser, FindOrCreateUserInterface)",StatsInitRva,signature("40 53 48 83 EC 20 48 8B D9 FF 15 ?? ?? ?? ?? 8B C8 48 8D 15 ?? ?? ?? ?? FF 15 ?? ?? ?? ?? 48 89 03"),{{"xbox",{}}}},
        {"steam stats: SetAchievement thunk (vt+0x38)",SetAchievementRva,signature("40 53 48 83 EC 20 48 8B D9 48 8D 0D ?? ?? ?? ?? FF 15 ?? ?? ?? ?? 48 8B D3 48 8B 08 48 8B 01 48 83 C4 20 5B 48 FF 60 38"),{{"xbox",{}}}},
        {"steam stats: SetStat(int32) thunk (vt+0x20)",SetStatIntRva,signature("48 89 5C 24 08 57 48 83 EC 20 48 8B F9 8B DA 48 8D 0D ?? ?? ?? ?? FF 15 ?? ?? ?? ?? 44 8B C3 48 8B D7 48 8B 08 48 8B 01 48 8B 5C 24 30 48 83 C4 20 5F 48 FF 60 20"),{{"xbox",{}}}},
        {"steam stats: SetStat(float) thunk (vt+0x18)",SetStatFloatRva,signature("40 53 48 83 EC 30 48 8B D9 C5 F8 29 74 24 20 48 8D 0D ?? ?? ?? ?? C5 F8 28 F1 FF 15 ?? ?? ?? ?? C5 F8 28 D6 48 8B D3 48 8B 08 48 8B 01 C5 F8 28 74 24 20 48 83 C4 30 5B 48 FF 60 18"),{{"xbox",{}}}},
        {"steam stats: StoreStats thunk (vt+0x50)",StoreStatsRva,signature("48 83 EC 28 48 8D 0D ?? ?? ?? ?? FF 15 ?? ?? ?? ?? 48 8B 08 48 8B 01 48 83 C4 28 48 FF 60 50"),{{"xbox",{}}}},
    };
    return table;
}

// ---------------------------------------------------------------- names and lines
std::string sanitize(const char* in,size_t n){
    std::string out;
    if(in)for(size_t i=0;i<n&&in[i]&&out.size()<63;++i){
        const unsigned char c=static_cast<unsigned char>(in[i]);
        out.push_back((c<0x20||c>0x7E)?'?':char(c));
    }
    return out.empty()?"<unreadable>":out;
}
namespace {
std::string verdict(bool blocked,const std::string& why){return blocked?"blocked"+(why.empty()?std::string():": "+why):"passed";}
}
std::string achievementLine(const std::string& n,bool b,const std::string& why){return "ACHIEVEMENTS SetAchievement "+n+" ("+verdict(b,why)+")\n";}
std::string statLine(const std::string& n,bool isFloat,double v,bool b,const std::string& why){
    char val[48];if(isFloat)std::snprintf(val,sizeof val,"%.3f",v);else std::snprintf(val,sizeof val,"%d",int(v));
    return "ACHIEVEMENTS SetStat "+n+(isFloat?" float ":" int ")+val+" ("+verdict(b,why)+") (first of this name; its later calls are counted)\n";
}
std::string progressLine(const std::string& n,uint32_t cur,uint32_t max,bool b,const std::string& why){
    return "ACHIEVEMENTS IndicateAchievementProgress "+n+" "+std::to_string(cur)+"/"+std::to_string(max)+" ("+verdict(b,why)+")\n";
}
std::string storeLine(unsigned nth,bool b,const std::string& why){
    return "ACHIEVEMENTS StoreStats #"+std::to_string(nth)+" ("+verdict(b,why)+")"+(nth==kStoreLogged?" (later ones counted)":"")+"\n";
}

// ---------------------------------------------------------------- the hook
Hook* Hook::current(){return g_hook.load(std::memory_order_acquire);}
void Hook::arm(){State off=State::Off;state_.compare_exchange_strong(off,State::Waiting);}
Counts Hook::counts() const {
    Counts c;c.achievements=ach_.load(std::memory_order_relaxed);c.stats=stat_.load(std::memory_order_relaxed);
    c.progress=prog_.load(std::memory_order_relaxed);c.store=store_.load(std::memory_order_relaxed);c.blocked=blocked_.load(std::memory_order_relaxed);
    return c;
}
std::vector<std::string> Hook::take(){
    std::lock_guard<std::mutex> l(lock_);
    std::vector<std::string> out(lines_.begin(),lines_.end());lines_.clear();return out;
}
void Hook::say(std::string line){
    std::lock_guard<std::mutex> l(lock_);
    if(lines_.size()>=kLinesKept)lines_.pop_front();
    lines_.push_back(std::move(line));
}
void Hook::fail(const std::string& why){
    state_.store(State::Failed,std::memory_order_release);
    say("ACHIEVEMENTS guard OFF: "+why+" (the game's achievements and stats reach Steam unwatched)\n");
}
std::string Hook::nameOf(const char* p){
    char raw[64]={};size_t n=0;const uint64_t a=reinterpret_cast<uintptr_t>(p);
    if(a&&read_){
        if(read_(a,raw,sizeof raw-1))n=sizeof raw-1;
        else for(;n<sizeof raw-1;++n)if(!read_(a+n,&raw[n],1)||!raw[n])break;
    }
    return sanitize(raw,n);
}
std::string Hook::status() const {
    const auto c=counts();
    const char* st=state()==State::Installed?"on":state()==State::Failed?"off (could not hook)":state()==State::Waiting?"waiting for Steam":"not armed";
    return std::string(st)+"; calls "+std::to_string(c.achievements+c.stats+c.progress+c.store)+", held back "+std::to_string(c.blocked)+(guard_.blocked()?"; "+guard_.why():std::string());
}
bool Hook::restore(std::string& why){
    if(!group_)return true;
    const bool ok=group_->restore(why);
    if(g_hook.load()==this)g_hook.store(nullptr);
    return ok;
}

Hook::State Hook::step(const Env& env,uint64_t now){
    const State st=state();
    if(st==State::Installed){
        if(now-lastCountsMs_>=kCountsMs){
            lastCountsMs_=now;const auto c=counts();const uint32_t sum=c.achievements+c.stats+c.progress+c.store;
            if(sum!=lastSum_){lastSum_=sum;
                say("ACHIEVEMENTS counts: SetAchievement "+std::to_string(c.achievements)+", SetStat "+std::to_string(c.stats)+", progress "+std::to_string(c.progress)
                    +", StoreStats "+std::to_string(c.store)+"; held back "+std::to_string(c.blocked)+"\n");}
        }
        return st;
    }
    if(st!=State::Waiting)return st;
    if(now<nextMs_)return st;
    nextMs_=now+kRetryMs;
    if(!firstMs_)firstMs_=now;
    std::string why;bool fatal=false;
    const uint64_t iface=env.userStats?env.userStats(why,fatal):0;
    if(fatal){fail(why);return state();}
    if(!iface){
        if(now-firstMs_>kGiveUpMs)fail("Steam gave no ISteamUserStats012 within 3 minutes ("+(why.empty()?std::string("is Steam running?"):why)+")");
        return state();
    }
    read_=env.read;
    uint64_t vt=0;
    if(!env.read||!env.read(iface,&vt,8)||!vt){fail("the ISteamUserStats012 object's vtable is unreadable");return state();}
    static constexpr Method order[kMethods]={Method::SetAchievement,Method::SetStatInt,Method::SetStatFloat,Method::Progress,Method::Store};
    uint64_t target[kMethods]={};
    for(unsigned i=0;i<kMethods;++i){
        uint64_t t=0;
        if(!env.read(vt+slotOffset(order[i]),&t,8)||!t||(env.isCode&&!env.isCode(t))){
            fail(std::string("vtable slot ")+std::to_string(slotOf(order[i]))+" ("+name(order[i])+") is not code in a loaded module");return state();}
        for(unsigned j=0;j<i;++j)if(target[j]==t){
            fail("slots "+std::to_string(slotOf(order[j]))+" and "+std::to_string(slotOf(order[i]))+" share one function: not the 012 layout this guard knows");return state();}
        target[i]=t;
    }
    // The game's own use of 012, checked once for the log only: the guard hooks steamclient's 012 methods whatever ds.exe is.
    if(env.pinsFailure){const auto bad=env.pinsFailure();if(!bad.empty())say("ACHIEVEMENTS byte check FAILED: "+bad+" (the guard still hooks steamclient's 012 methods)\n");}
    if(env.imageBase){
        char ver[sizeof kInterfaceVersion]={};
        if(!env.read(env.imageBase+kVersionStringRva,ver,sizeof ver)||std::memcmp(ver,kInterfaceVersion,sizeof ver)!=0)
            say(std::string("ACHIEVEMENTS byte check FAILED: ds.exe's \"")+kInterfaceVersion+"\" is not where it was: this game build may use another ISteamUserStats version\n");
    }
    oAch_=reinterpret_cast<FnAch>(uintptr_t(target[0]));oStatI_=reinterpret_cast<FnStatI>(uintptr_t(target[1]));
    oStatF_=reinterpret_cast<FnStatF>(uintptr_t(target[2]));oProg_=reinterpret_cast<FnProgress>(uintptr_t(target[3]));oStore_=reinterpret_cast<FnStore>(uintptr_t(target[4]));
    const uint64_t det[kMethods]={uint64_t(uintptr_t(&detSetAchievement)),uint64_t(uintptr_t(&detSetStatInt)),uint64_t(uintptr_t(&detSetStatFloat)),
                                   uint64_t(uintptr_t(&detProgress)),uint64_t(uintptr_t(&detStore))};
    std::vector<codepatch::Item> items;
    for(unsigned i=0;i<kMethods;++i)items.push_back(codepatch::slot(std::string("achievements ")+name(order[i]),vt+slotOffset(order[i]),det[i],target[i]));
    group_=env.memory&&env.table?std::make_unique<codepatch::Group>("achievements",*env.memory,*env.table):std::make_unique<codepatch::Group>("achievements");
    g_hook.store(this,std::memory_order_release);   // before the first slot changes: a detour may run at once
    std::string applyWhy;
    if(!group_->apply(items,applyWhy)){g_hook.store(nullptr);fail("the vtable could not be patched: "+applyWhy);return state();}
    vtable_=vt;lastCountsMs_=now;
    state_.store(State::Installed,std::memory_order_release);
    char at[32];std::snprintf(at,sizeof at,"0x%llx",static_cast<unsigned long long>(vt));
    say(std::string("ACHIEVEMENTS guard ON: ISteamUserStats012 vtable ")+at+", 5 slots (SetAchievement, SetStat int/float, IndicateAchievementProgress, StoreStats); in ordinary play every call reaches Steam, "
        "held back while a test tool is in use and for the session after a spawn, a lab command or god mode (docs/reference/features/achievements.md)\n");
    return state();
}

// ---------------------------------------------------------------- the detours (any thread)
bool Hook::detSetAchievement(void* self,const char* n){
    Hook* h=current();if(!h)return false;
#ifndef MUTANT_ACH_PASS_ALWAYS
    const bool block=h->guard_.blocked();
#else
    const bool block=false;
#endif
    const uint32_t nth=h->ach_.fetch_add(1,std::memory_order_relaxed)+1;
    if(block)h->blocked_.fetch_add(1,std::memory_order_relaxed);
#ifdef MUTANT_ACH_NO_LINE
    if(false)
#else
    if(nth<=kAchLinesMax)
#endif
        h->say(achievementLine(h->nameOf(n),block,block?h->guard_.why():std::string()));
    if(block)return true;
    return h->oAch_(self,n);
}
namespace {
// SetStat: the first call of each stat name is logged, the rest counted (the game re-sends its stats every pass).
bool firstOfName(std::vector<std::string>& names,std::mutex& m,const std::string& n){
    std::lock_guard<std::mutex> l(m);
    for(const auto& x:names)if(x==n)return false;
    if(names.size()>=kStatNames)return false;
    names.push_back(n);return true;
}
std::mutex g_names;
}
bool Hook::detSetStatInt(void* self,const char* n,int32_t v){
    Hook* h=current();if(!h)return false;
#ifndef MUTANT_ACH_STAT_PASSES
    const bool block=h->guard_.blocked();
#else
    const bool block=false;
#endif
    h->stat_.fetch_add(1,std::memory_order_relaxed);
    if(block)h->blocked_.fetch_add(1,std::memory_order_relaxed);
    const std::string nm=h->nameOf(n);
    if(firstOfName(h->names_,g_names,nm))h->say(statLine(nm,false,v,block,block?h->guard_.why():std::string()));
    if(block)return true;
    return h->oStatI_(self,n,v);
}
bool Hook::detSetStatFloat(void* self,const char* n,float v){
    Hook* h=current();if(!h)return false;
    const bool block=h->guard_.blocked();h->stat_.fetch_add(1,std::memory_order_relaxed);
    if(block)h->blocked_.fetch_add(1,std::memory_order_relaxed);
    const std::string nm=h->nameOf(n);
    if(firstOfName(h->names_,g_names,nm))h->say(statLine(nm,true,v,block,block?h->guard_.why():std::string()));
    if(block)return true;
    return h->oStatF_(self,n,v);
}
bool Hook::detProgress(void* self,const char* n,uint32_t cur,uint32_t max){
    Hook* h=current();if(!h)return false;
    const bool block=h->guard_.blocked();const uint32_t nth=h->prog_.fetch_add(1,std::memory_order_relaxed)+1;
    if(block)h->blocked_.fetch_add(1,std::memory_order_relaxed);
    if(nth<=kProgressLinesMax)h->say(progressLine(h->nameOf(n),cur,max,block,block?h->guard_.why():std::string()));
    if(block)return true;
    return h->oProg_(self,n,cur,max);
}
bool Hook::detStore(void* self){
    Hook* h=current();if(!h)return false;
#ifndef MUTANT_ACH_STORE_PASSES
    const bool block=h->guard_.blocked();
#else
    const bool block=false;
#endif
    const uint32_t nth=h->store_.fetch_add(1,std::memory_order_relaxed)+1;
    if(block)h->blocked_.fetch_add(1,std::memory_order_relaxed);
    if(nth<=kStoreLogged)h->say(storeLine(nth,block,block?h->guard_.why():std::string()));
    if(block)return true;
    return h->oStore_(self);
}

#ifdef _WIN32
uint64_t nativeUserStats(std::string& why,bool& fatal){
    HMODULE m=GetModuleHandleW(L"steam_api64.dll");
    if(!m){why="steam_api64.dll is not loaded yet";return 0;}
    using GetUser=int32_t(*)();using Find=void*(*)(int32_t,const char*);
    auto getUser=reinterpret_cast<GetUser>(reinterpret_cast<void*>(GetProcAddress(m,"SteamAPI_GetHSteamUser")));
    auto find=reinterpret_cast<Find>(reinterpret_cast<void*>(GetProcAddress(m,"SteamInternal_FindOrCreateUserInterface")));
    if(!getUser||!find){fatal=true;why="steam_api64.dll lacks SteamAPI_GetHSteamUser or SteamInternal_FindOrCreateUserInterface";return 0;}
    const int32_t user=getUser();
    if(!user){why="SteamAPI_Init has not run yet";return 0;}
    return reinterpret_cast<uintptr_t>(find(user,kInterfaceVersion));
}
#endif
}
