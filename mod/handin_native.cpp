#include "handin_gate.h"
#include "image.h"
#include "gamelayout.h"
#include "ui.h"
#include <mutex>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::handin::native {
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
namespace {
Hook hook;Gate gate;Memory memory;mod::ImageBase base={};uint64_t owner=0;DWORD thread=0;
bool bad=false,tracing=false;Decide decide;Log log;std::recursive_mutex lock;
uint64_t logWindow=0;unsigned logs=0,suppressed=0;int result=-1;
bool read(uint64_t at,void* out,size_t n){SIZE_T got=0;return at&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),out,n,&got)&&got==n;}
bool write(uint64_t at,const void* in,size_t n){SIZE_T got=0;return at&&WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),in,n,&got)&&got==n;}
uint64_t ptr(uint64_t at){uint64_t out=0;read(at,&out,8);return out;}
void emit(const std::string& line){try{log(line);}catch(...){}} // diagnostics cannot escape a native callback
void say(const std::string& line,bool force=false){
    if(!log)return;
    auto now=GetTickCount64();
    if(now-logWindow>=1000){if(suppressed)emit("HANDIN trace suppressed="+std::to_string(suppressed)+"\n");logWindow=now;logs=suppressed=0;}
    if(force||logs++<32)emit("HANDIN "+line+"\n");else ++suppressed;
}
bool restore(){if(!hook.restore(memory))return false;owner=0;result=-1;gate.reset();return true;}
void fail(){if(!bad)say("validation failed; native commands pass",true);bad=true;decide={};restore();}
bool live(const discovery::Sampler& s){auto ui=mod::ui::read(s,s.base,false);
    return ui.flagsKnown&&!((ui.flags|ui.next)&ui::LoadingMask);}
bool owned(uint64_t h,uint64_t q){return h&&q&&ptr(h+0x178)==q&&ptr(q+0x30)==h;}
Batch batch(){auto system=ptr(base+game::DSMissionSystem::Slot);return system?readBatch(read,system+0x815c8):Batch{};}
void changed(){uint8_t value=255;
    if(!owner||!read(owner+0x22,&value,1)){result=-1;return;}
    if(result!=value){if(tracing)say("result H+0x22="+std::to_string(value));result=value;}}
void update(uint64_t self,float dt){
    std::lock_guard<std::recursive_mutex> guard(lock);
    auto original=reinterpret_cast<void(*)(uint64_t,float)>(hook.original(Hook::Tick));
    bool ok=hook.dispatch(dt,thread==GetCurrentThreadId(),[&]{
        if(bad||hook.object()!=self||!hook.valid(memory)||!owned(owner,self)){fail();return false;}
        discovery::Sampler checked(read,base);
        if(!live(checked)){decide={};return restore();}
        auto q=readQueue(read,self);auto b=batch();changed();
        if(!q.known){fail();return false;}
        Filter f;if(result==0)f=gate.filter(memory,q,b,decide);else gate.reset();
        if(tracing&&!q.commands.empty()){
            std::ostringstream s;s<<"consume state="<<q.state<<" input=unknown commands=";
            for(auto c:q.commands)s<<std::hex<<c<<",";
            s<<" verdict="<<(f.back?"back":"pass")<<" "<<summary(b);say(s.str());}
        return f.ok;
    },[&](float value){original(self,value);});
    // The original may have destroyed Q. The destructor clears owner before returning to this frame.
    if(owner)changed();
    if(!ok)fail();
}
uint64_t destroy(uint64_t self,uint64_t flags){
    std::lock_guard<std::recursive_mutex> guard(lock);
    auto original=reinterpret_cast<uint64_t(*)(uint64_t,uint64_t)>(hook.original(Hook::Delete));
    if(hook.object()==self){if(tracing)say("page close (destruction)",true);hook.died(memory);gate.reset();owner=0;result=-1;}
    return original(self,flags);
}
}
bool sync(const discovery::Sampler& s,bool needed,bool trace,Decide ask,Log logger){
    std::lock_guard<std::recursive_mutex> guard(lock);
    if(!thread){thread=GetCurrentThreadId();base=s.base;memory.read=read;memory.write=write;
        // Copy executable ranges, never retain a sampler reference across callbacks.
        auto sections=s.sections;memory.executable=[sections](uint64_t at,size_t n){
            for(auto& sec:sections)if(sec.executable&&at>=sec.address&&at-sec.address<sec.size&&n<=sec.size-(at-sec.address))return true;
            return false;};}
    if(thread!=GetCurrentThreadId()||base!=s.base)return false;
    log=std::move(logger);tracing=trace;decide=std::move(ask);
    if(!needed||!live(s)){decide={};if(hook.object()&&tracing)say("page close (disabled/load)",true);if(!restore())fail();return !bad;}
    if(bad)return false;
    auto page=readPage(read,base);auto h=page.owner,q=page.object;
    if(!page.known){if(hook.object())fail();return false;}
    if(hook.object()&&hook.object()!=q){if(tracing)say("page close",true);if(!restore()){fail();return false;}}
    if(!q)return true;
    if(!owned(h,q)){fail();return false;}
    if(!hook.object()){
        // Only the order-mode table. Other hand-over modes have different command semantics.
        if(ptr(q)!=base+Table){fail();return false;}
        if(!hook.install(memory,q,base+Table,base+Update,base+Destroy,reinterpret_cast<uint64_t>(update),reinterpret_cast<uint64_t>(destroy))){fail();return false;}
        owner=h;result=-1;gate.reset();if(tracing)say("page open "+summary(batch()),true);
    }else if(!hook.valid(memory)){fail();return false;}
    changed();return true;
}
bool healthy(){std::lock_guard<std::recursive_mutex> guard(lock);return !bad;}
void shutdown(){std::lock_guard<std::recursive_mutex> guard(lock);if(tracing&&hook.object())say("page close (shutdown)",true);
    decide={};restore();log={};tracing=false;}
std::string state(const discovery::Sampler& s){
    std::lock_guard<std::recursive_mutex> guard(lock);
    uint64_t u=0,h=0,q=0,system=0;uint8_t mode=255,r=255;
    if(s.read(s.base+game::UIHub::Slot,&u,8)&&u&&ptr(u)==s.base+game::UIHub::Vtable&&s.read(u+0x1c8,&h,8)&&h){
        s.read(h+0x20,&mode,1);s.read(h+0x178,&q,8);s.read(h+0x22,&r,1);}
    s.read(s.base+game::DSMissionSystem::Slot,&system,8);
    return "HANDIN installed="+std::to_string(bool(hook.object()))+" healthy="+std::to_string(!bad)+" mode="+std::to_string(mode)
        +" q="+std::to_string(q)+" result="+std::to_string(r)+" "+summary(system?readBatch([&s](uint64_t at,void* out,size_t n){return s.read(at,out,n);},system+0x815c8):Batch{});
}
#else
bool sync(const discovery::Sampler&,bool,bool,Decide,Log){return false;}
bool healthy(){return true;}void shutdown(){}
std::string state(const discovery::Sampler&){return "HANDIN native hook unavailable";}
#endif
}
