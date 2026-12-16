#if defined(MUTANT_POSEHOOK_OBJECT_FIRST)
#define POSEHOOK_TEST 1
#endif
#include "posehook.h"
#include "image.h"
#include "wrapguard.h"
#include <cstring>
#include <map>
#include <set>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::posehook {
namespace {
constexpr uint64_t Tomb=~uint64_t(0);   // no object is this (an address, flag bit stripped)
size_t hashOf(uint64_t o){return size_t((o>>4)*0x9e3779b97f4a7c15ULL>>52);}
#ifdef POSEHOOK_TEST
std::string& publishTrace(){static std::string s;return s;}
std::atomic<bool> publishTraceOn{false};
void markPublish(char c){if(publishTraceOn.load(std::memory_order_relaxed))publishTrace().push_back(c);}
#endif
}
size_t Originals::startOf(uint64_t object){return hashOf(object)%Size;}
bool Originals::put(uint64_t object,uint64_t entity,uint64_t fn){
    if(!object||object==Tomb||!fn)return false;
    size_t spare=Size;
    for(size_t n=0,i=hashOf(object)%Size;n<Size;++n,i=(i+1)%Size){auto& s=s_[i];const uint64_t o=s.object.load(std::memory_order_acquire);
        if(o!=object){
            if(o==Tomb){if(spare==Size)spare=i;continue;}
            if(o)continue;
            if(spare==Size)spare=i;
            break;}   // an empty slot ends the chain: the object is not in it
        retired_[i]=false;   // attached again before its slot was freed
        s.fn.store(fn,std::memory_order_release);s.entity.store(entity,std::memory_order_release);return true;}
    if(spare==Size)return false;
    auto& s=s_[spare];retired_[spare]=false;
#ifndef MUTANT_POSEHOOK_OBJECT_FIRST
    s.fn.store(fn,std::memory_order_release);
#ifdef POSEHOOK_TEST
    markPublish('f');
#endif
    s.entity.store(entity,std::memory_order_release);
#ifdef POSEHOOK_TEST
    markPublish('e');
#endif
    s.object.store(object,std::memory_order_release);   // last: a reader that sees the object sees its function
#ifdef POSEHOOK_TEST
    markPublish('o');
#endif
#else
    s.object.store(object,std::memory_order_release);   // mutant: object first, before its function
#ifdef POSEHOOK_TEST
    markPublish('o');
#endif
    s.fn.store(fn,std::memory_order_release);
#ifdef POSEHOOK_TEST
    markPublish('f');
#endif
    s.entity.store(entity,std::memory_order_release);
#ifdef POSEHOOK_TEST
    markPublish('e');
#endif
#endif
    return true;
}
void Originals::off(uint64_t object){
    if(!object||object==Tomb)return;
    for(size_t n=0,i=hashOf(object)%Size;n<Size;++n,i=(i+1)%Size){auto& s=s_[i];const uint64_t o=s.object.load(std::memory_order_acquire);
        if(!o)return;
        if(o==object){s.entity.store(0,std::memory_order_release);
#ifdef MUTANT_POSEHOOK_OFF_FORGETS
            s.fn.store(0,std::memory_order_release);
#endif
            return;}}
}
void Originals::retire(uint64_t object,uint32_t nowMs){
    off(object);
    if(!object||object==Tomb)return;
    for(size_t n=0,i=hashOf(object)%Size;n<Size;++n,i=(i+1)%Size){const uint64_t o=s_[i].object.load(std::memory_order_acquire);
        if(!o)return;
        if(o==object){retired_[i]=true;retiredAt_[i]=nowMs;return;}}
}
size_t Originals::reap(uint32_t nowMs){
    size_t freed=0;
#ifndef MUTANT_POSEHOOK_NO_REAP
    for(size_t i=0;i<Size;++i){
#ifndef MUTANT_POSEHOOK_REAP_EARLY
        if(!retired_[i]||int32_t(nowMs-retiredAt_[i])<int32_t(QuiesceMs))continue;
#else
        if(!retired_[i])continue;   // the mutant: freed at once
#endif
        auto& s=s_[i];
        s.object.store(Tomb,std::memory_order_release);s.fn.store(0,std::memory_order_release);s.entity.store(0,std::memory_order_release);
        retired_[i]=false;++freed;
        if(s_[(i+1)%Size].object.load(std::memory_order_acquire)==0)   // the chain ends here: this and the tombstones before it are empty again
            for(size_t j=i,n=0;n<Size&&s_[j].object.load(std::memory_order_relaxed)==Tomb;++n,j=(j+Size-1)%Size)s_[j].object.store(0,std::memory_order_release);}
#else
    (void)nowMs;
#endif
    return freed;
}
Originals::Found Originals::find(uint64_t object) const {
    if(!object||object==Tomb)return {};
    for(size_t n=0,i=hashOf(object)%Size;n<Size;++n,i=(i+1)%Size){const auto& s=s_[i];const uint64_t o=s.object.load(std::memory_order_acquire);
#ifdef MUTANT_POSEHOOK_TOMB_STOPS
        if(!o||o==Tomb)return {};   // the mutant: a tombstone ends the chain
#else
        if(!o)return {};
        if(o==Tomb)continue;
#endif
        if(o==object)return {s.fn.load(std::memory_order_acquire),s.entity.load(std::memory_order_acquire)};}
    return {};
}
size_t Originals::used() const {size_t n=0;for(const auto& s:s_){const uint64_t o=s.object.load(std::memory_order_relaxed);n+=o!=0&&o!=Tomb;}return n;}
#ifdef POSEHOOK_TEST
void Originals::clearPublishTrace(){publishTrace().clear();}
void Originals::setPublishTrace(bool on){publishTraceOn.store(on,std::memory_order_relaxed);}
std::string Originals::publishTraceValue(){return publishTrace();}
Originals::Raw Originals::raw(uint64_t object) const {
    Raw r;
    if(!object)return r;
    for(size_t n=0,i=hashOf(object)%Size;n<Size;++n,i=(i+1)%Size){const auto& s=s_[i];const uint64_t o=s.object.load(std::memory_order_acquire);
        if(!o)return r;
        if(o==object){r.object=o;r.fn=s.fn.load(std::memory_order_acquire);r.entity=s.entity.load(std::memory_order_acquire);return r;}}
    return r;
}
#endif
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
    const wrapguard::Scope inside;   // the module may not go while a worker is in here (wrapguard.h)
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
    Lock(mod::ImageBase base,uint64_t entity){uint8_t none=0;if(!safe(base+NoLocks,&none,1)){ok=false;return;}
        if(none)return;
        c=reinterpret_cast<CRITICAL_SECTION*>(entity+MessagingLock);if(!TryEnterCriticalSection(c)){c=nullptr;ok=false;}}
    ~Lock(){if(c)LeaveCriticalSection(c);}
};
}
#endif
size_t attach(mod::ImageBase base,uint64_t entity,std::string& why){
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
        if(h.fn<base||h.fn>=base.address()+0x8000000){why="a pose handler outside the image";continue;}
        if(!originals().put(h.object,entity,h.fn)){why="the table of originals is full";continue;}
        reinterpret_cast<std::atomic<uint64_t>*>(h.at+8)->store(mine,std::memory_order_release);
        objects_[entity].insert(h.object);++n;}
    if(n)attached_.insert(entity);
    return n;
#endif
}
bool detach(mod::ImageBase base,uint64_t entity,bool alive,uint32_t nowMs){
    bool restored=true;
#ifdef _WIN32
    if(alive){uint16_t id=0;const uint64_t mine=reinterpret_cast<uint64_t>(&wrap);
        restored=false;
        if(safe(base+Descriptor,&id,2)){Lock lock(base,entity);
            if(lock.ok){restored=true;
                for(const auto& h:handlers(entity,id,safe))if(h.fn==mine)if(const auto o=originals().find(h.object);o.fn)
                    reinterpret_cast<std::atomic<uint64_t>*>(h.at+8)->store(o.fn,std::memory_order_release);}}}
#else
    (void)base;(void)alive;
#endif
    if(auto it=objects_.find(entity);it!=objects_.end()){
        for(auto o:it->second){if(restored)originals().retire(o,nowMs);else originals().off(o);}   // not restored: the engine still calls the wrap, which needs its original
        if(restored)objects_.erase(it);}
    if(restored)attached_.erase(entity);
    return restored;
}
void tick(uint32_t nowMs){originals().reap(nowMs);}
size_t originalsUsed(){return originals().used();}
}
