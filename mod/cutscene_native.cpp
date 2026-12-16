#include "codepins.h"
#include "image.h"
#include "cutscene_game.h"
#include "gamelayout.h"
#include <cstring>
#include <mutex>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::cutscene::native {
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
namespace {
constexpr uint64_t DemoFunctionClass=0x3e685a8,DemoUpdate=0x31023e0,MovieUpdate=0x3257e00;
constexpr uint64_t DemoDestroy=0x3102690,MovieDestroy=0x30ddfa0;
MenuHook demo,movie;Memory memory;mod::ImageBase base={};DWORD thread=0;bool bad=false,inside=false;
Request request;std::function<void()> vote;
std::recursive_mutex lock;
bool read(uint64_t at,void* out,size_t n){SIZE_T got=0;return at&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),out,n,&got)&&got==n;}
bool write(uint64_t at,const void* in,size_t n){SIZE_T got=0;return at&&WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),in,n,&got)&&got==n;}
uint64_t ptr(uint64_t at){uint64_t p=0;read(at,&p,8);return p;}
bool object(uint64_t p,uint64_t vt){return p&&ptr(p)==base+vt;}
bool onThread(){return thread&&thread==GetCurrentThreadId();}
void fail(){bad=true;demo.restore(memory);movie.restore(memory);}
void update(MenuHook& hook,uint64_t self){
    std::lock_guard<std::recursive_mutex> guard(lock);
    auto original=reinterpret_cast<void(*)(uint64_t)>(hook.original(MenuHook::Update));
    const bool ok=hook.dispatch([&]{if(onThread()&&!inside&&hook.object()==self){
        inside=true;
        bool filtered=true;
        try{
            // Refresh flags, identity and the planner at consumption, rather than polling the short request pulse.
            const bool allow=!request||request();auto u=ptr(base+game::UIHub::Slot),skip=object(u,game::UIHub::Vtable)?ptr(u+0x2b0):0;
            filtered=hook.request(memory,skip,base+SkipClass,allow,false,[]{if(vote)vote();},[]{return !request||request();});
        }catch(...){filtered=false;}
        inside=false;
        if(!filtered)fail();
        return filtered;
    }return true;},[&]{original(self);});
    if(!ok)fail();
}
void demoUpdate(uint64_t self){update(demo,self);}
void movieUpdate(uint64_t self){update(movie,self);}
using Deleting=uint64_t(*)(uint64_t,uint64_t,uint64_t,uint64_t);
uint64_t destroy(MenuHook& hook,uint64_t self,uint64_t a,uint64_t b,uint64_t c){
    std::lock_guard<std::recursive_mutex> guard(lock);
    auto original=reinterpret_cast<Deleting>(hook.original(MenuHook::Destroy));
    if(hook.object()==self)hook.died(memory);
    return original(self,a,b,c);
}
uint64_t demoDestroy(uint64_t s,uint64_t a,uint64_t b,uint64_t c){return destroy(demo,s,a,b,c);}
uint64_t movieDestroy(uint64_t s,uint64_t a,uint64_t b,uint64_t c){return destroy(movie,s,a,b,c);}
bool function(const discovery::Sampler& s,uint64_t rva,const std::initializer_list<uint8_t>& expected){
    uint8_t bytes[16]{};return expected.size()<=sizeof bytes&&s.region(s.base+rva,expected.size())&&
        mod::codepins::read(s,s.base+rva,bytes,expected.size())&&!std::memcmp(bytes,expected.begin(),expected.size());
}
bool allowed(const discovery::Sampler& s,const Scene& scene){
    if(!onThread()||!scene.active||!scene.id||!scene.skippable||scene.loading||scene.choice)return false;
    auto state=ui::read(s,s.base,false);const auto flags=state.flags|state.next;
    return state.flagsKnown&&!(flags&(ui::LoadingMask|ui::bit(52)))&&
        (state.flags&(ui::bit(6)|ui::bit(18)|ui::bit(19)|ui::bit(20)))&&!(state.menuKnown&&state.page&&state.pageId==6);
}
}
bool sync(const discovery::Sampler& s,const State& state,bool needed,Request ask,const std::function<void()>& cast){
    std::lock_guard<std::recursive_mutex> guard(lock);
    if(!thread){thread=GetCurrentThreadId();base=s.base;
        memory.read=read;memory.write=write;memory.executable=[&s](uint64_t at,size_t n){
            for(auto& sec:s.sections)if(sec.executable&&at>=sec.address&&at-sec.address<sec.size&&n<=sec.size-(at-sec.address))return true;
            return false;};}
    if(!onThread()||base!=s.base)return false;
    request=std::move(ask);vote=cast;
    if(!needed){bool ok=demo.restore(memory);ok=movie.restore(memory)&&ok;if(!ok)bad=true;return !bad;}
    if(bad)return false;
    // Bounded native UUID map, not a memory scan. A stale copied table is accepted only for its exact live object.
    uint64_t a=0;uint32_t n=0;
    // A menu that is being built or taken down reads as unknown for a moment: not yet, never broken for good.
    if(!state.ui.menuKnown||!read(state.ui.layers+0x58,&a,8)||!read(state.ui.layers+0x64,&n,4))return false;
    if(n>MaxTags||(!a&&n)){fail();return false;}
    uint64_t d=0,m=0;std::vector<uint64_t> buckets(size_t(n)*4);
    if(n&&!read(a,buckets.data(),buckets.size()*8))return false;
    for(size_t i=0;i<buckets.size();i+=4){if(!uint32_t(buckets[i]))continue;auto p=buckets[i+3],vt=ptr(p);
        if(vt==s.base+DemoFunctionClass||(p==demo.object()&&vt==demo.copy())){if(d&&d!=p){fail();return false;}d=p;}
        if(vt==s.base+MovieFunctionClass||(p==movie.object()&&vt==movie.copy())){if(m&&m!=p){fail();return false;}m=p;}}
    if(demo.object()!=d&&!demo.restore(memory)){fail();return false;}
    if(movie.object()!=m&&!movie.restore(memory)){fail();return false;}
    // A menu not constructed yet leaves native skip alone. Try again on the next callback.
    if(!d&&!m)return false;
    if((d&&!demo.install(memory,d,s.base+DemoFunctionClass,s.base+DemoUpdate,s.base+DemoDestroy,
            reinterpret_cast<uint64_t>(demoUpdate),reinterpret_cast<uint64_t>(demoDestroy)))||
       (m&&!movie.install(memory,m,s.base+MovieFunctionClass,s.base+MovieUpdate,s.base+MovieDestroy,
            reinterpret_cast<uint64_t>(movieUpdate),reinterpret_cast<uint64_t>(movieDestroy)))){fail();return false;}
    return true;
}
bool healthy(){std::lock_guard<std::recursive_mutex> guard(lock);return !bad;}
void shutdown(){std::lock_guard<std::recursive_mutex> guard(lock);demo.restore(memory);movie.restore(memory);request={};vote={};}
bool open(const discovery::Sampler& s,const Scene& scene){
    if(!thread){thread=GetCurrentThreadId();base=s.base;}
    if(!allowed(s,scene)||!function(s,0x3112570,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20}))return false;
    auto u=ptr(s.base+game::UIHub::Slot),d=object(u,game::UIHub::Vtable)?ptr(u+0x298):0;if(!object(d,DemoClass))return false;
    auto state=mod::cutscene::read(s);uint8_t mode=0;
    // Use the authored fade mode when the reachable skip policy provides it, as native 0x35705b0 does.
    for(auto& p:state.policies)if(p.fade){mode=*p.fade==1?1:*p.fade==2?2:0;break;}
    reinterpret_cast<void(*)(uint64_t,uint8_t)>(s.base+0x3112570)(d,mode);return true;
}
bool skip(const discovery::Sampler& s,const Scene& scene){
    if(!allowed(s,scene)||!function(s,0x327b090,{0x48,0x83,0xec,0x28,0xe8,0x07,0x75,0xd9,0xff}))return false;
    auto state=ui::read(s,s.base,false);if(!state.menuKnown||!state.page||(state.pageId!=2&&state.pageId!=5))return false;
    if(state.pageId==5){auto fast=readFast(s);if(!fast.bits||!(*fast.bits&1))return false;}
    auto u=ptr(s.base+game::UIHub::Slot);if(!object(u,game::UIHub::Vtable)||!object(ptr(u+0x2b0),SkipClass))return false;
    reinterpret_cast<void(*)()>(s.base+0x327b090)();return true;
}
#else
bool sync(const discovery::Sampler&,const State&,bool,Request,const std::function<void()>&){return false;}
bool healthy(){return true;}
void shutdown(){}
bool open(const discovery::Sampler&,const Scene&){return false;}
bool skip(const discovery::Sampler&,const Scene&){return false;}
#endif
}
