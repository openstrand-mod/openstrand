#pragma once
#include "image.h"
// The game's own last word on an animated pose (research/multi-sam-authority.md, "The final pose"). After an entity's
// animation network has run and before its model is skinned, the engine sends MsgModifyAnimatedPose (descriptor
// image+0x4b047a0) to the entity: the handlers of its components and movers (IK, damage sink, head aim, ...) change
// joints there. An entity keeps its own handlers (its messaging, entity+0x2b0, under the lock entity+0x288):
//   +0 u32 message types, +8 -> 12 bytes each, sorted: u16 type id, i32 how deep in a dispatch, u32 first handler (bits
//   0..13) | number (bits 14..23) | flags; +0x10 u32 handlers, +0x18 -> 16 bytes each: object (bit 0 a flag), function.
// The dispatcher (0x237c430) calls function(object, message) for each. For an entity that is attached the mod swaps the
// function of every pose handler for one wrap: it runs the original, then gives the pose to the callback, so the
// callback has the last word whatever their order (it must be idempotent). Nothing of another entity is touched, and
// detaching puts the originals back. The wrap runs on the game's animation workers.
//
// The message: +0x10 the pose, +0x20 the frame time. The pose: +0x38 its buffer. The buffer: +0x10 blocks, +0x1c how
// many, +0x20 the block stride, +0x24 the bytes of a block's local joints, which come first (0x1a20260); a joint is 0x30
// bytes: quaternion, translation, scale. The last block is the pose being made.
//
// Pure: find, handlers, Originals. Windows only: attach, detach.
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace mod::posehook {
constexpr uint64_t Descriptor=0x4b047a0;
constexpr uint64_t Messaging=0x2b0,MessagingLock=0x288,NoLocks=0x7bc4e7c;   // NoLocks: a byte; nonzero: the engine takes no entity locks
constexpr size_t TypeBytes=12,HandlerBytes=16,TypesMax=4096,HandlersMax=0x4000,EntityHandlersMax=32;
constexpr size_t JointBytes=0x30,JointsMax=512;
struct Joints {uint64_t at=0;uint32_t room=0;};   // the local joints of a pose being made, and how many fit its block
// The joints named by a message, through `read` (n bytes at an address; false: unreadable).
template<class Read> Joints find(uint64_t message,const Read& read){
    uint64_t pose=0,buf=0,blocks=0;uint32_t count=0,stride=0,bytes=0;
    if(!message||!read(message+0x10,&pose,8)||!pose||!read(pose+0x38,&buf,8)||!buf||!read(buf+0x10,&blocks,8)||!blocks
       ||!read(buf+0x1c,&count,4)||!read(buf+0x20,&stride,4)||!read(buf+0x24,&bytes,4))return {};
#ifndef MUTANT_POSEHOOK_ANY_BLOCK
    if(!count||count>64||!stride||stride>0x100000||bytes<JointBytes||bytes>JointsMax*JointBytes||bytes>stride)return {};
#endif
#ifdef MUTANT_POSEHOOK_FIRST_BLOCK
    return {blocks,uint32_t(bytes/JointBytes)};
#else
    return {blocks+uint64_t(count-1)*stride,uint32_t(bytes/JointBytes)};
#endif
}
struct Handler {uint64_t at=0,object=0,fn=0;};   // at: the pair's address; object without its flag bit
// The entity's handlers of the message type `id` (the u16 its descriptor starts with). Empty: none, or a list that does
// not read as one.
template<class Read> std::vector<Handler> handlers(uint64_t entity,uint16_t id,const Read& read){
    uint32_t types=0,all=0;uint64_t typeList=0,list=0;
    if(!entity||!read(entity+Messaging,&types,4)||!types||types>TypesMax||!read(entity+Messaging+8,&typeList,8)||!typeList
       ||!read(entity+Messaging+0x10,&all,4)||!all||all>HandlersMax||!read(entity+Messaging+0x18,&list,8)||!list)return {};
    for(uint32_t i=0;i<types;++i){uint8_t t[TypeBytes];if(!read(typeList+uint64_t(i)*TypeBytes,t,TypeBytes))return {};
        const uint16_t tid=uint16_t(t[0]|t[1]<<8);if(tid!=id)continue;
        const uint32_t packed=uint32_t(t[8])|uint32_t(t[9])<<8|uint32_t(t[10])<<16|uint32_t(t[11])<<24;
        const uint32_t first=packed&0x3fff,n=packed>>14&0x3ff;
#ifndef MUTANT_POSEHOOK_ANY_RANGE
        if(n>EntityHandlersMax||first+n>all)return {};
#endif
        std::vector<Handler> out;
        for(uint32_t k=0;k<n;++k){Handler h;h.at=list+uint64_t(first+k)*HandlerBytes;uint64_t pair[2]{};
            if(!read(h.at,pair,16))return {};
#ifdef MUTANT_POSEHOOK_KEEP_FLAG
            h.object=pair[0];
#else
            h.object=pair[0]&~uint64_t(1);
#endif
            h.fn=pair[1];
            if(h.object&&h.fn)out.push_back(h);}   // an empty object: a handler on its way out
        return out;}
    return {};
}
// object -> its original function and its entity. Written by one thread, read by every animation worker without a lock.
// A slot is never reused for another object while any reader could hold it: an object stays until its handler is back in the
// engine's list and QuiesceMs have passed (a worker that read the wrapped handler a moment before is long gone), then its slot
// becomes a tombstone (a lookup goes past it; a new object may take it) and, when the slot after it is empty, empty again.
// One attached again before that gets its slot back.
class Originals {
public:
    static constexpr size_t Size=4096;
    static constexpr uint32_t QuiesceMs=2000;
    struct Found {uint64_t fn=0,entity=0;};
    bool put(uint64_t object,uint64_t entity,uint64_t fn);   // false: full
    void off(uint64_t object);                               // no longer given to the callback; its original stays known
    void retire(uint64_t object,uint32_t nowMs);             // off, and the slot may be freed QuiesceMs from now (the handler is restored, or its entity is gone)
    size_t reap(uint32_t nowMs);                             // frees the retired slots whose time has come; how many
    Found find(uint64_t object) const;                       // fn 0: unknown; entity 0: known, not attached
    size_t used() const;
    static size_t startOf(uint64_t object);                  // the slot a lookup starts at
#ifdef POSEHOOK_TEST
    // Test-only hooks for the deterministic publish-order check and the raw-slot reader (never in the game build).
    struct Raw {uint64_t object=0,fn=0,entity=0;};
    Raw raw(uint64_t object) const;
    static void clearPublishTrace();
    static void setPublishTrace(bool on);
    static std::string publishTraceValue();
#endif
private:
    struct Slot {std::atomic<uint64_t> object{0},fn{0},entity{0};};
    std::array<Slot,Size> s_{};
    std::array<uint32_t,Size> retiredAt_{};std::array<bool,Size> retired_{};   // the writer's own
};
// What is known of an attached entity, to prove it is still the same object later: the entity, the actor that owns it and
// the entity's vtable (its first word) when the handlers were wrapped.
struct Attachment {uint64_t entity=0,actor=0,vtable=0;};
// The entity may be touched only when the actor still owns exactly this entity and the entity still reads as the same class;
// anything else (it was freed, another body took its place) is gone: only the table forgets it.
inline bool alive(const Attachment& a,uint64_t actorEntityNow,uint64_t vtableNow){
#ifdef MUTANT_POSEHOOK_TRUST_KEY
    (void)actorEntityNow;(void)vtableNow;return a.entity!=0;   // the mutant: a member key that is still there is taken for the entity
#else
    return a.entity&&a.actor&&a.vtable&&actorEntityNow==a.entity&&vtableNow==a.vtable;
#endif
}
// Whether an entity may be wrapped at all: only one whose owning actor is known and owns it now, so that alive() can
// prove it when its handlers are given back. Wrapped without it, a detach takes it for gone: the table forgets the
// originals while the engine still calls the wraps, and the entity's pose stops (a catcher's copy, 2026-12-15).
inline bool provable(uint64_t entity,uint64_t actor,uint64_t actorEntityNow){
#ifdef MUTANT_POSEHOOK_ATTACH_UNPROVEN
    (void)actor;(void)actorEntityNow;return entity!=0;
#else
    return entity&&actor&&actorEntityNow==entity;
#endif
}
// Attachments whose wraps could not be taken out yet (the entity's lock was held by a worker): tried again each tick until
// they are restored or the entity is no longer the one wrapped. proven(a): see alive(). detach(a,alive): true when it is done
// (restored, or forgotten when not alive).
template<class Proven,class Detach> size_t retry(std::vector<Attachment>& left,Proven proven,Detach detach){
    size_t done=0;
    for(auto it=left.begin();it!=left.end();){
        const bool ok=detach(*it,proven(*it));
#ifdef MUTANT_POSEHOOK_FORGET_BUSY
        (void)ok;it=left.erase(it);++done;   // the mutant: a detach that failed is forgotten
#else
        if(ok){it=left.erase(it);++done;}else ++it;
#endif
    }
    return done;}
// entity, its pose's joints (0x30 bytes each), how many the block holds. On the game's animation workers.
using Callback=void(*)(uint64_t entity,void* joints,uint32_t room);
void callback(Callback);
struct Stats {std::atomic<uint64_t> calls{0},given{0},bad{0},lost{0};};   // lost: a wrapped object with no original (never expected)
Stats& stats();
// Windows, game thread: swap (or check again: call it each tick, handlers come and go) the entity's pose handlers. The
// number of its handlers that are wrapped now, 0 when there are none, the list does not read, or its lock is held.
size_t attach(mod::ImageBase imageBase,uint64_t entity,std::string& why);
// The originals back (an entity that is gone or not proven to be the wrapped one: pass alive=false, only the table forgets it).
// True when it is done; false when the entity's lock was held: its wraps stay, no longer given to the callback, and the caller
// asks again (the table keeps their originals until it is done).
bool detach(mod::ImageBase imageBase,uint64_t entity,bool alive,uint32_t nowMs);
// Frees the table's retired slots (each tick).
void tick(uint32_t nowMs);
size_t originalsUsed();
std::vector<uint64_t> attached();
}
