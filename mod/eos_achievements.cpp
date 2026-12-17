#include "eos_achievements.h"
#include <cctype>
#include <cstring>

namespace mod::eosach {
namespace {
std::atomic<Hook*> g_hook{nullptr};
constexpr uint64_t kRetryMs=500,kGiveUpMs=180000;
constexpr uint32_t kLinesMax=256;
template<class T> bool get(const Read& r,uint64_t a,T& out){return r(a,&out,sizeof out);}
bool sameNoCase(const std::string& a,const std::string& b){
    if(a.size()!=b.size())return false;
    for(size_t i=0;i<a.size();++i)if(std::tolower(static_cast<unsigned char>(a[i]))!=std::tolower(static_cast<unsigned char>(b[i])))return false;
    return true;
}
std::string cstr(const Read& r,uint64_t a,size_t cap=128){
    std::string s;char c=0;
    for(size_t i=0;i<cap&&r(a+i,&c,1)&&c;++i)s+=c;
    return s;
}
std::string verdict(bool blocked,const std::string& why){return blocked?"blocked"+(why.empty()?std::string():": "+why):"passed";}
}

uint64_t importSlot(const Read& r,uint64_t base,const std::string& dll,const std::string& function,std::string& why){
    uint32_t lfanew=0,importRva=0,importSize=0;
    if(!get(r,base+pe::Lfanew,lfanew)||!get(r,base+lfanew+pe::ImportDir,importRva)||!get(r,base+lfanew+pe::ImportDirSize,importSize)){why="the PE header is unreadable";return 0;}
    if(!importRva){why="the image has no import table";return 0;}
    for(uint64_t d=base+importRva;;d+=20){
        uint32_t desc[5]={};
        if(!r(d,desc,sizeof desc)){why="an import descriptor is unreadable";return 0;}
        if(!desc[0]&&!desc[3]&&!desc[4])break;
#ifndef MUTANT_EOSACH_ANY_DLL
        if(!sameNoCase(cstr(r,base+desc[3]),dll))continue;
#endif
        const uint32_t names=desc[0]?desc[0]:desc[4];
        for(uint64_t i=0;i<65536;++i){
            uint64_t entry=0;
            if(!get(r,base+names+i*8,entry)){why="an import name entry is unreadable";return 0;}
            if(!entry)break;
            if(entry>>63)continue;   // by ordinal
            if(cstr(r,base+uint32_t(entry)+2)==function)return base+desc[4]+i*8;
        }
    }
    why=dll+" does not import "+function;
    return 0;
}

Hook* Hook::current(){return g_hook.load(std::memory_order_acquire);}
Hook::~Hook(){if(g_hook.load()==this)g_hook.store(nullptr);}
void Hook::arm(){State off=State::Off;state_.compare_exchange_strong(off,State::Waiting);}
void Hook::say(std::string line){std::lock_guard<std::mutex> g(lock_);if(lines_.size()<512)lines_.push_back(std::move(line));}
std::vector<std::string> Hook::take(){std::lock_guard<std::mutex> g(lock_);std::vector<std::string> v(lines_.begin(),lines_.end());lines_.clear();return v;}
void Hook::fail(const std::string& why){state_.store(State::Failed);say("ACHIEVEMENTS guard FAILED (Epic): "+why+"; the game's Epic achievements are NOT guarded in this session\n");}
std::string Hook::nameOf(const char* p){
    const uint64_t a=reinterpret_cast<uintptr_t>(p);
    if(!a)return "<unreadable>";
    std::string s=read_?cstr(read_,a,63):std::string(p,strnlen(p,63));
    return achievements::sanitize(s.data(),s.size());
}
std::string Hook::status() const {
    switch(state()){
    case State::Installed:return "Epic: on ("+std::to_string(ach_.load())+" achievement and "+std::to_string(stat_.load())+" stat calls, "+std::to_string(blocked_.load())+" held back)";
    case State::Waiting:return "Epic: waiting";
    case State::Failed:return "Epic: failed";
    default:return "Epic: off";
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
    read_=env.read;
    std::string why;
    const uint64_t unlock=importSlot(env.read,env.imageBase,kDll,kUnlock,why);
    if(!unlock){fail(why);return state();}
    const uint64_t ingest=importSlot(env.read,env.imageBase,kDll,kIngest,why);
    if(!ingest){fail(why);return state();}
    uint64_t tu=0,ti=0;
    // The loader filled the slots before the game ran: each holds the SDK's function.
    if(!get(env.read,unlock,tu)||!tu||(env.isCode&&!env.isCode(tu))){fail(std::string(kUnlock)+"'s import slot does not hold code");return state();}
    if(!get(env.read,ingest,ti)||!ti||(env.isCode&&!env.isCode(ti))){fail(std::string(kIngest)+"'s import slot does not hold code");return state();}
    oUnlock_=reinterpret_cast<FnUnlock>(uintptr_t(tu));oIngest_=reinterpret_cast<FnIngest>(uintptr_t(ti));
    // The tick, where held-back calls reach EOS. Without it they reach EOS at once (as before), and the log says so.
    std::string tickWhy;uint64_t tt=0;
    const uint64_t tick=importSlot(env.read,env.imageBase,kDll,kTick,tickWhy);
    if(tick&&(!get(env.read,tick,tt)||!tt||(env.isCode&&!env.isCode(tt)))){tt=0;tickWhy=std::string(kTick)+"'s import slot does not hold code";}
    oTick_=tt?reinterpret_cast<FnTick>(uintptr_t(tt)):nullptr;
    std::vector<codepatch::Item> items{
        codepatch::slot(std::string("achievements ")+kUnlock,unlock,uint64_t(uintptr_t(&detUnlock)),tu),
#ifndef MUTANT_EOSACH_STATS_UNHOOKED
        codepatch::slot(std::string("achievements ")+kIngest,ingest,uint64_t(uintptr_t(&detIngest)),ti),
#endif
    };
    if(tt)items.push_back(codepatch::slot(std::string("achievements ")+kTick,tick,uint64_t(uintptr_t(&detTick)),tt));
    group_=env.memory&&env.table?std::make_unique<codepatch::Group>("achievements-epic",*env.memory,*env.table):std::make_unique<codepatch::Group>("achievements-epic");
    g_hook.store(this,std::memory_order_release);
    std::string applyWhy;
    if(!group_->apply(items,applyWhy)){g_hook.store(nullptr);fail("the import table could not be patched: "+applyWhy);return state();}
    tickOn_.store(tt!=0,std::memory_order_release);
    state_.store(State::Installed,std::memory_order_release);
    say(std::string("ACHIEVEMENTS guard ON (Epic): ")+kUnlock+" and "+kIngest+" import slots; in ordinary play every call reaches Epic, "
        "held back while a test tool is in use and for the session after a spawn, a lab command or god mode\n");
    say(tt?std::string("ACHIEVEMENTS Epic: a held-back call reaches EOS empty from the game's next ")+kTick+"\n"
          :"ACHIEVEMENTS Epic: a held-back call reaches EOS empty at once ("+tickWhy+")\n");
    return state();
}

void Hook::detUnlock(void* handle,const UnlockOptions* o,void* clientData,void* callback){
    Hook* h=current();if(!h||!h->oUnlock_)return;
#ifndef MUTANT_EOSACH_PASS_ALWAYS
    const bool block=h->guard_.blocked();
#else
    const bool block=false;
#endif
    const uint32_t count=o?o->achievementsCount:0;
    const uint32_t nth=h->ach_.fetch_add(1,std::memory_order_relaxed)+1;
    if(block)h->blocked_.fetch_add(1,std::memory_order_relaxed);
    if(nth<=kLinesMax&&o&&o->achievementIds)
        for(uint32_t i=0;i<count&&i<8;++i){
            const char* id=nullptr;
            if(h->read_&&!h->read_(reinterpret_cast<uintptr_t>(o->achievementIds+i),&id,sizeof id))break;
            if(!h->read_)id=o->achievementIds[i];
            h->say("ACHIEVEMENTS Epic unlock "+h->nameOf(id)+" ("+verdict(block,block?h->guard_.why():std::string())+")\n");
        }
#ifndef MUTANT_EOSACH_BLOCK_FORWARDS
    if(!block||!o){h->oUnlock_(handle,o,clientData,callback);return;}
#else
    {h->oUnlock_(handle,o,clientData,callback);return;}
#endif
    UnlockOptions none=*o;none.achievementsCount=0;none.achievementIds=nullptr;   // reaches EOS empty: the callback still comes
    Pending p;p.unlock=true;p.handle=handle;p.u=none;p.clientData=clientData;p.callback=callback;
    if(!h->later(p))h->oUnlock_(handle,&none,clientData,callback);
}
void Hook::detIngest(void* handle,const IngestOptions* o,void* clientData,void* callback){
    Hook* h=current();if(!h||!h->oIngest_)return;
#ifndef MUTANT_EOSACH_PASS_ALWAYS
    const bool block=h->guard_.blocked();
#else
    const bool block=false;
#endif
    const uint32_t count=o?o->statsCount:0;
    const uint32_t nth=h->stat_.fetch_add(1,std::memory_order_relaxed)+1;
    if(block)h->blocked_.fetch_add(1,std::memory_order_relaxed);
    if(nth<=kLinesMax&&o&&o->stats)
        for(uint32_t i=0;i<count&&i<8;++i){
            IngestData d{};
            if(h->read_){if(!h->read_(reinterpret_cast<uintptr_t>(o->stats+i),&d,sizeof d))break;}else d=o->stats[i];
            h->say("ACHIEVEMENTS Epic stat "+h->nameOf(d.statName)+" +"+std::to_string(d.ingestAmount)+" ("+verdict(block,block?h->guard_.why():std::string())+")\n");
        }
    if(!block||!o){h->oIngest_(handle,o,clientData,callback);return;}
    IngestOptions none=*o;none.statsCount=0;none.stats=nullptr;
    Pending p;p.unlock=false;p.handle=handle;p.i=none;p.clientData=clientData;p.callback=callback;
    if(!h->later(p))h->oIngest_(handle,&none,clientData,callback);
}
bool Hook::later(Pending p){
#ifndef MUTANT_EOSACH_BLOCK_AT_ONCE
    if(!tickOn_.load(std::memory_order_acquire))return false;
    std::lock_guard<std::mutex> g(pendingLock_);pending_.push_back(p);return true;
#else
    (void)p;return false;
#endif
}
uint32_t Hook::waiting() const {std::lock_guard<std::mutex> g(pendingLock_);return uint32_t(pending_.size());}
void Hook::detTick(void* platform){
    Hook* h=current();if(!h||!h->oTick_)return;
    h->oTick_(platform);
    std::vector<Pending> now;{std::lock_guard<std::mutex> g(h->pendingLock_);now.swap(h->pending_);}
    for(auto& p:now){
        if(p.unlock)h->oUnlock_(p.handle,&p.u,p.clientData,p.callback);
        else h->oIngest_(p.handle,&p.i,p.clientData,p.callback);
    }
}
}
