#include "posehook.h"
#include <cstring>
#include <map>
#include <set>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::posehook {
namespace {size_t hashOf(uint64_t o){return size_t((o>>4)*0x9e3779b97f4a7c15ULL>>54);}}
bool Originals::put(uint64_t object,uint64_t entity,uint64_t fn){
    if(!object||!fn)return false;
    for(size_t n=0,i=hashOf(object)%Size;n<Size;++n,i=(i+1)%Size){auto& s=s_[i];const uint64_t o=s.object.load(std::memory_order_acquire);
        if(o!=object&&o)continue;
        s.fn.store(fn,std::memory_order_release);s.entity.store(entity,std::memory_order_release);
        if(!o)s.object.store(object,std::memory_order_release);   // last: a reader that sees the object sees its function
        return true;}
    return false;
}
void Originals::off(uint64_t object){
    for(size_t n=0,i=hashOf(object)%Size;n<Size;++n,i=(i+1)%Size){auto& s=s_[i];const uint64_t o=s.object.load(std::memory_order_acquire);
        if(!o)return;
        if(o==object){s.entity.store(0,std::memory_order_release);return;}}
}
Originals::Found Originals::find(uint64_t object) const {
    if(!object)return {};
    for(size_t n=0,i=hashOf(object)%Size;n<Size;++n,i=(i+1)%Size){const auto& s=s_[i];const uint64_t o=s.object.load(std::memory_order_acquire);
        if(!o)return {};
        if(o==object)return {s.fn.load(std::memory_order_acquire),s.entity.load(std::memory_order_acquire)};}
    return {};
}
size_t Originals::used() const {size_t n=0;for(const auto& s:s_)n+=s.object.load(std::memory_order_relaxed)!=0;return n;}
namespace {
std::atomic<Callback> callback_{nullptr};
Originals& originals(){static Originals o;return o;}
std::set<uint64_t> attached_;                      // game thread only
std::map<uint64_t,std::set<uint64_t>> objects_;    // entity -> its wrapped objects; game thread only
}
Stats& stats(){static Stats s;return s;}
void callback(Callback c){callback_.store(c,std::memory_order_release);}
std::vector<uint64_t> attached(){return {attached_.begin(),attached_.end()};}
#ifdef _WIN32
namespace {
using Fn=void(*)(uint64_t,uint64_t);
// The links below are the message's own and the engine's handlers read them too, so they are read as they read them.
bool plain(uint64_t at,void* out,size_t n){if(at<0x10000||at>=0x800000000000ULL)return false;std::memcpy(out,reinterpret_cast<const void*>(at),n);return true;}
void wrap(uint64_t object,uint64_t message){
    auto& s=stats();s.calls.fetch_add(1,std::memory_order_relaxed);
    const auto o=originals().find(object);
    if(!o.fn){s.lost.fetch_add(1,std::memory_order_relaxed);return;}
    reinterpret_cast<Fn>(o.fn)(object,message);
    if(!o.entity)return;
    auto c=callback_.load(std::memory_order_acquire);if(!c)return;
    const auto j=find(message,plain);
    if(!j.at){s.bad.fetch_add(1,std::memory_order_relaxed);return;}
    s.given.fetch_add(1,std::memory_order_relaxed);
    c(o.entity,reinterpret_cast<void*>(j.at),j.room);
}
bool safe(uint64_t at,void* out,size_t n){SIZE_T got=0;return at>=0x10000&&at<0x800000000000ULL&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(at),out,n,&got)&&got==n;}
struct Lock {   // the entity's, as the dispatcher takes it
    CRITICAL_SECTION* c=nullptr;bool ok=true;
    Lock(uint64_t base,uint64_t entity){uint8_t none=0;if(!safe(base+NoLocks,&none,1)){ok=false;return;}
        if(none)return;
        c=reinterpret_cast<CRITICAL_SECTION*>(entity+MessagingLock);if(!TryEnterCriticalSection(c)){c=nullptr;ok=false;}}
    ~Lock(){if(c)LeaveCriticalSection(c);}
};
}
#endif
size_t attach(uint64_t base,uint64_t entity,std::string& why){
#ifndef _WIN32
    (void)base;(void)entity;why="Windows only";return 0;
#else
    uint16_t id=0;
    if(!safe(base+Descriptor,&id,2)||!id){why="the pose message has no type id";return 0;}
    Lock lock(base,entity);if(!lock.ok){why="the entity's lock is held";return 0;}
    const auto hs=handlers(entity,id,safe);
    if(hs.empty()){why="no pose handlers";return 0;}
    const uint64_t mine=reinterpret_cast<uint64_t>(&wrap);size_t n=0;
    for(const auto& h:hs){
        if(h.fn==mine){if(const auto o=originals().find(h.object);o.fn){if(o.entity!=entity)originals().put(h.object,entity,o.fn);objects_[entity].insert(h.object);++n;continue;}why="a wrapped handler without its original";continue;}
        if(h.fn<base||h.fn>=base+0x8000000){why="a pose handler outside the image";continue;}
        if(!originals().put(h.object,entity,h.fn)){why="the table of originals is full";continue;}
        reinterpret_cast<std::atomic<uint64_t>*>(h.at+8)->store(mine,std::memory_order_release);
        objects_[entity].insert(h.object);++n;}
    if(n)attached_.insert(entity);
    return n;
#endif
}
void detach(uint64_t base,uint64_t entity,bool alive){
#ifdef _WIN32
    if(alive){uint16_t id=0;const uint64_t mine=reinterpret_cast<uint64_t>(&wrap);
        if(safe(base+Descriptor,&id,2)){Lock lock(base,entity);
            if(lock.ok)for(const auto& h:handlers(entity,id,safe))if(h.fn==mine)if(const auto o=originals().find(h.object);o.fn)
                reinterpret_cast<std::atomic<uint64_t>*>(h.at+8)->store(o.fn,std::memory_order_release);}}
#else
    (void)base;(void)alive;
#endif
    if(auto it=objects_.find(entity);it!=objects_.end()){for(auto o:it->second)originals().off(o);objects_.erase(it);}
    attached_.erase(entity);
}
}
