#pragma once
#include "image.h"
// A narrow guard for one known fault of the game while the mod is in it (game_offsets.md, "Creation callback with
// no function"): the game's entity creation runs its completion callbacks through 0x22bdee0, which calls the
// callback's function pointer unchecked. With a partner connected a callback with a target and no function was
// seen there during the game's own events (a worker thread jumped to address zero and the game hung). The guard
// answers exactly that: an execute fault at address zero whose return address is that call site returns to the
// caller, as the missing function would have done. Everything else is left to the game and the crash recorder.
#include <cstdint>
#include <string>
#include <vector>
namespace mod::guard {
// Where the guarded code is in the running build, as addresses, and which registers and stack slots it keeps its state in. The pinned
// build and the builds that are its image relinked (Epic) share one compile: their places go through the map (image.h). The Xbox app's
// build is another compile of the same code (docs/design/xbox.md), read instruction by instruction beside the pinned one: its queue
// walk (0x23de1f0) holds the rep object in rbp and the node in rbx and stores rbx at its end, where the pinned walk holds them in rsi
// and rbp and stores rbp; its culling job (0x1dea0a0) holds the drawable in rdi, not r14, and its caller's registers lie in other slots.
struct Places {
    uint64_t image=0;                                        // the load address; 0: nothing is guarded
    uint64_t call=0;                                         // the dispatcher of a creation callback: the return address of its call
    uint64_t dispatch=0,dispatchEnd=0;                       // the dispatcher itself
    uint64_t walk=0,walkEnd=0;                               // the queue walk's loop, and where it leaves the loop
    uint64_t afterNode=0,afterDrop=0,afterRun=0;             // the returns of the walk's calls: the node's dispatcher, its payload's two
    uint64_t lock=0,lockEnd=0;                               // the message path while it holds the entity's lock (r12 on both builds)
    uint64_t leafRead=0,blockRead=0,blockRead2=0,cullEnd=0;  // the culling job: the three reads, and its epilogue
    uint64_t manager=0;                                      // the pointer to the culling manager
    bool xbox=false;                                         // the registers of the Xbox app's build
    uint32_t slotAt=0x90,objectAt=0xc0,lowAt=0xc8;           // from the culling job's rsp: its caller's slot, drawable, slot & 15 (0: not kept)
};
inline Places places(const mod::ImageBase& b){
    Places p;if(!b)return p;
#ifndef MUTANT_GUARD_XBOX_PINNED_PLACES
    if(const auto* m=b.map();m&&m->name&&std::string(m->name)=="xbox"){
        p.image=b.address();p.xbox=true;p.manager=b+0x578c130;
        p.call=b.only(image::BuildOnly{"xbox",0x23267d8});p.dispatch=b.only(image::BuildOnly{"xbox",0x2326790});p.dispatchEnd=b.only(image::BuildOnly{"xbox",0x23267df});
        p.walk=b.only(image::BuildOnly{"xbox",0x23de217});p.walkEnd=b.only(image::BuildOnly{"xbox",0x23de282});
        p.afterNode=b.only(image::BuildOnly{"xbox",0x23de260});p.afterDrop=b.only(image::BuildOnly{"xbox",0x23de276});p.afterRun=b.only(image::BuildOnly{"xbox",0x23de27a});
        p.lock=b.only(image::BuildOnly{"xbox",0x23da569});p.lockEnd=b.only(image::BuildOnly{"xbox",0x23da7f5});
        p.leafRead=b.only(image::BuildOnly{"xbox",0x1dea1bb});p.blockRead=b.only(image::BuildOnly{"xbox",0x1dea1c5});p.blockRead2=b.only(image::BuildOnly{"xbox",0x1dea1cb});
        p.cullEnd=b.only(image::BuildOnly{"xbox",0x1dea22c});
        p.slotAt=0x98;p.objectAt=0xb8;p.lowAt=0;   // the caller has reused the register of slot & 15 by the call
        return p;}
#endif
    if(image::unmapped(b+0x22bdf1a))return p;   // a build without the dispatcher: no guard
    p.image=b.address();p.manager=b+0x578c130;
    p.call=b+0x22bdf1a;p.dispatch=b+0x22bdee0;p.dispatchEnd=p.dispatch+0x41;
    p.walk=b+0x237e267;p.walkEnd=b+0x237e2d2;p.afterNode=b+0x237e2b0;p.afterDrop=b+0x237e2c6;p.afterRun=b+0x237e2ca;
    p.lock=b+0x237c469;p.lockEnd=b+0x237c6bc;
    p.leafRead=b+0x1d5cb8a;p.blockRead=b+0x1d5cb94;p.blockRead2=b+0x1d5cb9a;p.cullEnd=b+0x1d5cc09;
    return p;
}
// The registers (a CONTEXT, or the tests' own): the rep object whose queue is walked, the drawable the culling job is at, and leaving
// the walk at its own end, which stores the register that is zero here to both ends of the queue.
template<class C> uint64_t walkRep(const C& c,const Places& p){return p.xbox?c.Rbp:c.Rsi;}
template<class C> uint64_t cullObject(const C& c,const Places& p){return p.xbox?c.Rdi:c.R14;}
template<class C> void leaveWalk(C& c,const Places& p){
#ifdef MUTANT_GUARD_LEAVE_PINNED_REGISTER
    c.Rbp=0;
#else
    if(p.xbox)c.Rbx=0;else c.Rbp=0;
#endif
    c.Rip=p.walkEnd;
}
// Live 2026-11-13: the callback belonged to an object that had been freed (an ArtPartsShaderVariableComponentRep of
// the partner body, after the player moved far at once): its function pointer read as zero at one call and as heap
// garbage at the next, 1.7 s later, and that second fault is what stopped the game. So the guard answers an execute
// fault at the very address called from that site whenever the address is not code of the game (image..imageEnd).
inline bool matches(uint64_t code,uint64_t kind,uint64_t address,uint64_t rip,uint64_t returnAddress,uint64_t callSite,uint64_t image=0,uint64_t imageEnd=0){
#ifdef MUTANT_GUARD_ANY_FAULT
    (void)code;(void)kind;(void)address;(void)rip;(void)image;(void)imageEnd;return returnAddress==callSite||callSite!=0;
#else
    if(!callSite||code!=0xc0000005u||kind!=8||rip!=address||returnAddress!=callSite)return false;
#ifndef MUTANT_GUARD_IN_IMAGE
    if(address>=image&&address<imageEnd)return false;                   // a fault inside the game's own code is not this
#endif
    return true;
#endif
}
// A second known fault (game_offsets.md, "Culling job and a drawable that left the tree"): the render culling job
// (0x1d5ca70, on worker threads) reads a drawable's leaf pointer without the null check the game makes everywhere
// else, and takes no lock against the tree changing. A drawable removed or moved between its two reads (the mod
// removes and shows entities, the game does too) leaves that pointer null and the read faults; the game then sits in
// its crash handler. The answer is the game's own for a drawable that is not in the tree: skip it. The function has
// no loop and has saved every register it changed by then, so execution resumes at its epilogue.
// What that call site really is (static, 2026-11-13): the dispatcher of an entity's queue of deferred calls on its
// components' reps (0x237e240 walks it; the queue's nodes live in a per-frame arena). A bad function pointer there
// means the queue itself dangles: its other fields are as bad, and walking on can fault again or never end (a node
// that points at itself), with the main thread waiting for the job. So when the faulting call was made from that
// walk (the walk's return address 0x30 above), the rest of the queue is abandoned: the walk resumes at its own end,
// which empties the queue (leaveWalk) and returns. `walkReturn` is the stack word.
inline bool abandonsQueue(uint64_t walkReturn,const Places& p){return p.image&&walkReturn==p.afterNode;}
// The walk itself can fault on such a queue (live: a read of zero at 0x237e2c8, the call through a node's payload
// vtable, after five bad functions had been answered): any access violation inside the walk's loop
// (0x237e267..0x237e2d1), or an execute fault at an address outside the game called from the walk itself (the
// node's dispatcher, return 0x237e2b0: live, a pointer into the rep object; the payload calls, 0x237e2c6 / 0x237e2ca),
// leaves the walk the same way. Returns how many bytes to take off the stack
// first (0 or 8), or -1 when the fault is not the walk's.
inline int walkFault(uint64_t code,uint64_t kind,uint64_t address,uint64_t rip,uint64_t returnAddress,const Places& p,uint64_t imageEnd){
    if(!p.image||code!=0xc0000005u)return -1;
#ifndef MUTANT_GUARD_WALK_ANY
    if(kind!=8&&rip>=p.walk&&rip<p.walkEnd)return 0;
#else
    if(kind!=8&&rip>=p.walk-0x27&&rip<p.walkEnd+0x2e)return 0;
#endif
    if(kind==8&&rip==address&&!(address>=p.image&&address<imageEnd)&&(returnAddress==p.afterNode||returnAddress==p.afterDrop||returnAddress==p.afterRun))return 8;
    return -1;
}
// Returns where to resume, 0 when the fault is not this one.
inline uint64_t cullResume(uint64_t code,uint64_t kind,uint64_t rip,uint64_t rax,uint64_t rcx,const Places& p){
    if(!p.image||code!=0xc0000005u||kind!=0)return 0;
#ifdef MUTANT_GUARD_CULL_ANY
    (void)rax;(void)rcx;if(rip>=p.leafRead&&rip<=p.blockRead2)return p.cullEnd;
#else
    if(rip==p.leafRead&&rax==0)return p.cullEnd;                                 // mov rcx,[rax]: no leaf
    if((rip==p.blockRead||rip==p.blockRead2)&&rcx==0)return p.cullEnd;           // the leaf's item block is gone
#endif
    return 0;
}
// The state behind that fault lasts (live: the same object met 300 times a second): the game's bounds update
// (0x1d5a950 -> 0x19402a0, no lock) worked from a stale leaf and left the drawable with no leaf and no index while its
// real slot still lists it; only a tree rebuild would mend it, and the game's later removal of the mesh would fault
// (0x194192b). The slot and leaf the job is walking are in the caller's frame, so the guard can put the two
// back-pointers right, as the game's own rebuild does (0x19415c0): index, then leaf. Only when everything agrees:
struct CullFacts {
    uint64_t object=0,stackObject=0;      // r14, and the caller's copy of it
    uint32_t slot=0,stackSlot=0;          // the slot being walked, and its low four bits as the caller keeps them
    uint64_t leaf=0,nodes=0;uint32_t nodeCount=0,leafCount=0;   // the leaf, the tree's node array, counts
    uint64_t itemPointer=0;               // what the slot lists
    uint64_t objectLeaf=0;uint32_t objectIndex=0,objectFlags=0; // the drawable's own back-pointers and flags
};
inline bool cullRepairable(const CullFacts& f){
#ifdef MUTANT_GUARD_REPAIR_ANY
    return f.object!=0;
#else
    return f.object&&f.stackObject==f.object&&f.stackSlot==(f.slot&15)
        &&f.nodes&&f.leaf>=f.nodes&&f.leaf<f.nodes+uint64_t(f.nodeCount)*24&&(f.leaf-f.nodes)%24==0
        &&f.slot<f.leafCount&&f.itemPointer==f.object+8
        &&f.objectLeaf==0&&f.objectIndex==0xffffffffu&&(f.objectFlags&(1u<<26))&&(f.objectFlags&(1u<<9));
#endif
}
// A dangling queue can also be a ring (a node whose next is itself): the walk then never ends and never faults,
// and the main thread waits for that job for good. No fault handler sees that. A watchdog does: when the game thread
// has been silent, a thread that is found again and again inside the walk's own loop is sent to the walk's end.
inline bool inWalk(uint64_t rip,const Places& p){
#ifdef MUTANT_GUARD_WALK_WIDE
    return p.image&&rip>=p.walk-0x27&&rip<p.walkEnd+0x23;
#else
    return p.image&&rip>=p.walk&&rip<p.walkEnd;
#endif
}
// The walk's message path (0x237c430..0x237c6e1, for nodes without a dispatcher) holds the entity's lock in r12 from
// 0x237c469 until its epilogue at 0x237c6bc: a fault below it must give the lock back before the walk is left.
inline bool holdsEntityLock(uint64_t rip,uint64_t r12,const Places& p){return p.image&&r12&&rip>=p.lock&&rip<p.lockEnd;}
// Inside the walk or what it calls for each node of a ring (the dispatcher 0x22bdee0, which returns at once when the
// node's target is gone): a thread seen here at every look is a candidate.
inline bool nearWalk(uint64_t rip,const Places& p){return inWalk(rip,p)||(p.image&&rip>=p.dispatch&&rip<p.dispatchEnd);}
// The code each answer resumes into, as it was read in each build.
struct Code {std::vector<uint8_t> reads,leave,call,tail;};
inline Code guardedCode(bool xbox){
    Code c;c.leave={0xc5,0xf8,0x28,0xb4,0x24,0x80,0x00,0x00,0x00};   // vmovaps xmm6,[rsp+0x80]
    if(xbox){
        c.reads={0x48,0x8b,0x47,0x08,0x48,0x8b,0x08,0x48,0x8b,0x07,0x48,0x83,0xe1,0xfc};
        c.call={0x48,0x8d,0x4b,0x20,0xff,0xd0,0x48,0x8b,0x73,0x08};
        c.tail={0x48,0x8b,0x7c,0x24,0x38,0x48,0x8b,0x74,0x24,0x30,0x48,0x89,0x9d,0x30,0x02,0x00,0x00,0x48,0x89,0x9d,0x28,0x02,0x00,0x00,0x48,0x8b,0x5c,0x24,0x40,0x48,0x83,0xc4,0x20,0x5d,0xc3};
    }else{
        c.reads={0x49,0x8b,0x46,0x08,0x48,0x8b,0x08,0x49,0x8b,0x06,0x48,0x83,0xe1,0xfc};
        c.call={0x48,0x8d,0x4b,0x20,0xff,0xd0,0x48,0x8b,0x6b,0x08};
        c.tail={0x48,0x8b,0x7c,0x24,0x38,0x48,0x89,0xae,0x30,0x02,0x00,0x00,0x48,0x89,0xae,0x28,0x02,0x00,0x00,0x48,0x8b,0x6c,0x24,0x30,0x48,0x8b,0x5c,0x24,0x40,0x48,0x83,0xc4,0x20,0x5e,0xc3};
    }
    return c;
}
}
#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#include <vector>
#include <cstring>
#include <atomic>
#include <cstdint>
namespace mod::guard {
inline std::atomic<uint64_t> site{0},imageSize{0x8200000};
inline Places at;   // written once, before `site` and the handler
inline std::atomic<bool> walkOk{false};
inline std::atomic<unsigned> abandoned{0},walkLeft{0};
// Evidence: the entities whose queue was left (walkRep; its entity is at +0x80).
inline std::atomic<uint64_t> queueEntity[4];
inline void noteQueue(uint64_t rep){
    if(!rep||IsBadReadPtr(reinterpret_cast<void*>(rep+0x80),8))return;
    uint64_t entity=*reinterpret_cast<uint64_t*>(rep+0x80);
    for(auto& q:queueEntity){uint64_t have=q.load();if(have==entity)return;if(!have){uint64_t none=0;if(q.compare_exchange_strong(none,entity)||none==entity)return;}}
}
inline std::atomic<unsigned> skipped{0};
// Evidence for the first hits: the callback's target object (rcx at the fault) and the first word it holds (its
// vtable, when it is an object of the game), and the two return addresses above the call site.
struct Seen { uint64_t target=0,vtable=0,caller=0,caller2=0; };
inline Seen seen[8];
inline std::atomic<unsigned> cullRepaired{0};
// Reads everything through checked pointers; writes only when cullRepairable agrees.
inline void cullRepair(CONTEXT* c){
    auto ok=[](uint64_t v,size_t n){return v&&!IsBadReadPtr(reinterpret_cast<void*>(v),n);};
    auto q=[](uint64_t v){return *reinterpret_cast<uint64_t*>(v);};auto d=[](uint64_t v){return *reinterpret_cast<uint32_t*>(v);};
    CullFacts f;f.object=cullObject(*c,at);uint64_t sp=c->Rsp;
    if(!ok(sp,0x108)||!ok(f.object,0x30)||!ok(at.manager,8))return;
    f.slot=d(sp+at.slotAt);f.leaf=q(sp+0x100);f.stackObject=q(sp+at.objectAt);f.stackSlot=at.lowAt?d(sp+at.lowAt):f.slot&15;
    uint64_t manager=q(at.manager);if(!ok(manager,0x30))return;
    f.nodes=q(manager+0x28);f.nodeCount=d(manager+0x20);
    if(!ok(f.leaf,0x18))return;
    f.leafCount=d(f.leaf+0xc);uint64_t block=(q(f.leaf)&~uint64_t(3))+uint64_t(f.slot>>4)*0x240;
    if(!ok(block,0x240))return;
    f.itemPointer=q(block+0x1c0+uint64_t(f.slot&15)*8);
    f.objectLeaf=q(f.object+8);f.objectIndex=d(f.object+0x10);f.objectFlags=d(f.object+0x28);
    if(!cullRepairable(f)||IsBadWritePtr(reinterpret_cast<void*>(f.object+8),0x10))return;
    *reinterpret_cast<volatile uint32_t*>(f.object+0x10)=f.slot;
    *reinterpret_cast<volatile uint64_t*>(f.object+8)=f.leaf;
    cullRepaired.fetch_add(1,std::memory_order_relaxed);
}
// Any access violation in something the walk called, however deep (live: a read through a garbage payload vtable in
// the message path 0x237c47d): the frames are unwound with the game's own unwind data until the walk's frame, the
// entity lock the message path holds is given back, and the walk is left through its end. False when the walk is
// not on this stack within a few frames; the context is only changed on success.
inline std::atomic<unsigned> unwound{0};
inline bool unwindToWalk(CONTEXT* c,uint64_t imageEnd){
    CONTEXT u=*c;uint64_t lock=0;
    if(!(u.Rip>=at.image&&u.Rip<imageEnd)){            // a call through a bad pointer: step back to the caller
        if(IsBadReadPtr(reinterpret_cast<void*>(u.Rsp),8))return false;
        u.Rip=*reinterpret_cast<uint64_t*>(u.Rsp);u.Rsp+=8;
    }
    for(int depth=0;depth<10;++depth){
        if(inWalk(u.Rip,at)){
            if(lock)LeaveCriticalSection(reinterpret_cast<LPCRITICAL_SECTION>(lock));
            *c=u;leaveWalk(*c,at);return true;
        }
        if(!(u.Rip>=at.image&&u.Rip<imageEnd))return false;
        if(holdsEntityLock(u.Rip,u.R12,at))lock=u.R12;
        DWORD64 base=0;auto* fn=RtlLookupFunctionEntry(u.Rip,&base,nullptr);
        if(!fn)return false;
        void* handlerData=nullptr;DWORD64 frame=0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER,base,u.Rip,fn,&u,&handlerData,&frame,nullptr);
        if(!u.Rip||IsBadReadPtr(reinterpret_cast<void*>(u.Rsp),8))return false;
    }
    return false;
}
inline std::atomic<bool> cullOk{false};
inline std::atomic<unsigned> cullSkipped{0};
// Evidence: the first few distinct drawables met (cullObject, its vtable, index and flags), how often.
struct CullSeen { std::atomic<uint64_t> object{0}; uint64_t vtable=0; uint32_t index=0,flags=0; std::atomic<unsigned> hits{0}; };
inline CullSeen cullSeen[8];
inline void cullNote(uint64_t object){
    for(auto& s:cullSeen){
        uint64_t have=s.object.load(std::memory_order_acquire);
        if(have==object){s.hits.fetch_add(1,std::memory_order_relaxed);return;}
        if(have)continue;
        uint64_t none=0;
        if(!s.object.compare_exchange_strong(none,object)){if(none==object){s.hits.fetch_add(1,std::memory_order_relaxed);return;}continue;}
        if(!IsBadReadPtr(reinterpret_cast<void*>(object),0x30)){s.vtable=*reinterpret_cast<uint64_t*>(object);s.index=*reinterpret_cast<uint32_t*>(object+0x10);s.flags=*reinterpret_cast<uint32_t*>(object+0x28);}
        s.hits.fetch_add(1,std::memory_order_relaxed);return;
    }
}
inline LONG CALLBACK handler(EXCEPTION_POINTERS* e){
    auto* r=e->ExceptionRecord;auto* c=e->ContextRecord;uint64_t s=site.load(std::memory_order_acquire);
    if(!s)return EXCEPTION_CONTINUE_SEARCH;
    if(cullOk.load(std::memory_order_acquire)&&r->NumberParameters>=2)
        if(uint64_t to=cullResume(r->ExceptionCode,r->ExceptionInformation[0],c->Rip,c->Rax,c->Rcx,at)){
            cullSkipped.fetch_add(1,std::memory_order_relaxed);cullNote(cullObject(*c,at));
            if(c->Rip==at.leafRead)cullRepair(c);
            c->Rip=to;return EXCEPTION_CONTINUE_EXECUTION;}
    if(r->ExceptionCode!=EXCEPTION_ACCESS_VIOLATION||r->NumberParameters<2)return EXCEPTION_CONTINUE_SEARCH;
    if(IsBadReadPtr(reinterpret_cast<void*>(c->Rsp),8))return EXCEPTION_CONTINUE_SEARCH;
    const uint64_t back=*reinterpret_cast<uint64_t*>(c->Rsp);const uint64_t imageEnd=at.image+imageSize.load(std::memory_order_acquire);
    if(walkOk.load(std::memory_order_acquire))
        if(int pop=walkFault(r->ExceptionCode,r->ExceptionInformation[0],r->ExceptionInformation[1],c->Rip,back,at,imageEnd);pop>=0){
            walkLeft.fetch_add(1,std::memory_order_relaxed);noteQueue(walkRep(*c,at));
            c->Rsp+=uint64_t(pop);leaveWalk(*c,at);return EXCEPTION_CONTINUE_EXECUTION;}
    // Anything else that faults below the walk.
    if(walkOk.load(std::memory_order_acquire)&&unwindToWalk(c,imageEnd)){
        unwound.fetch_add(1,std::memory_order_relaxed);walkLeft.fetch_add(1,std::memory_order_relaxed);noteQueue(walkRep(*c,at));
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if(r->ExceptionInformation[0]!=8)return EXCEPTION_CONTINUE_SEARCH;
    if(!matches(r->ExceptionCode,r->ExceptionInformation[0],r->ExceptionInformation[1],c->Rip,back,s,at.image,imageEnd))return EXCEPTION_CONTINUE_SEARCH;
    unsigned n=skipped.fetch_add(1,std::memory_order_relaxed);
    if(n<8){
        Seen& e=seen[n];e.target=c->Rcx;
        if(c->Rcx&&!IsBadReadPtr(reinterpret_cast<void*>(c->Rcx),8))e.vtable=*reinterpret_cast<uint64_t*>(c->Rcx);
        // the dispatcher keeps 0x28 bytes of frame: its own return address is at rsp+8+0x28, the next one is searched for
        auto* sp=reinterpret_cast<uint64_t*>(c->Rsp);
        if(!IsBadReadPtr(sp,0x100)){e.caller=sp[6];for(unsigned i=7;i<32;++i)if(sp[i]>at.image&&sp[i]<imageEnd){e.caller2=sp[i];break;}}
    }
    // From the queue walk (one push and 0x20 of frame; the dispatcher: 0x28 of frame; the same on both builds): leave the walk through its
    // end, which empties the queue. Otherwise (the other dispatcher, 0x23db432) the call is skipped as if it returned.
    auto* sp=reinterpret_cast<uint64_t*>(c->Rsp);
    if(walkOk.load(std::memory_order_acquire)&&!IsBadReadPtr(sp,0x40)&&abandonsQueue(sp[6],at)){
        abandoned.fetch_add(1,std::memory_order_relaxed);noteQueue(walkRep(*c,at));c->Rsp+=0x38;leaveWalk(*c,at);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    c->Rip=back;c->Rsp+=8;
    return EXCEPTION_CONTINUE_EXECUTION;
}
inline std::atomic<unsigned> ringsBroken{0};
// Called from a thread of the mod while the game thread is silent. Looks at every other thread of the process a few
// times, 10 ms apart; a thread that was in or next to the walk at every look, and can be stopped inside the walk's
// own loop, is resumed at the walk's end (leaveWalk: the queue is emptied). Returns how many were sent there.
inline unsigned breakEndlessWalk(){
    uint64_t s=site.load(std::memory_order_acquire);if(!s||!walkOk.load(std::memory_order_acquire))return 0;
    DWORD pid=GetCurrentProcessId(),self=GetCurrentThreadId();
    std::vector<DWORD> threads;
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);if(snap==INVALID_HANDLE_VALUE)return 0;
    THREADENTRY32 te{};te.dwSize=sizeof te;
    if(Thread32First(snap,&te))do{if(te.th32OwnerProcessID==pid&&te.th32ThreadID!=self)threads.push_back(te.th32ThreadID);}while(Thread32Next(snap,&te));
    CloseHandle(snap);
    auto where=[](HANDLE h,uint64_t& rip){alignas(16) CONTEXT c{};c.ContextFlags=CONTEXT_CONTROL;if(!GetThreadContext(h,&c))return false;rip=c.Rip;return true;};
    unsigned sent=0;
    for(DWORD tid:threads){
        HANDLE h=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_SET_CONTEXT,FALSE,tid);if(!h)continue;
        bool stuck=true;
        for(int look=0;look<6&&stuck;++look){
            if(look)Sleep(10);
            uint64_t rip=0;if(SuspendThread(h)==DWORD(-1)){stuck=false;break;}
            stuck=where(h,rip)&&nearWalk(rip,at);ResumeThread(h);
        }
        // Stuck: stop it inside the walk's own loop (a few tries: it also spends time in the dispatcher) and send it out.
        for(int tries=0;stuck&&tries<400;++tries){
            if(SuspendThread(h)==DWORD(-1))break;
            alignas(16) CONTEXT c{};c.ContextFlags=CONTEXT_CONTROL|CONTEXT_INTEGER;
            if(GetThreadContext(h,&c)&&inWalk(c.Rip,at)){
                leaveWalk(c,at);
                if(SetThreadContext(h,&c)){++sent;ringsBroken.fetch_add(1,std::memory_order_relaxed);}
                ResumeThread(h);break;
            }
            ResumeThread(h);
        }
        CloseHandle(h);
    }
    return sent;
}
// base: the game image. Installed once, ahead of the other handlers. False when this build has no such code.
inline bool install(const mod::ImageBase& base){
    if(site.load(std::memory_order_acquire))return true;
    const Places p=places(base);if(!p.image)return false;
    at=p;
    auto is=[](uint64_t where,const std::vector<uint8_t>& bytes){return !mod::image::unmapped(where)&&!IsBadReadPtr(reinterpret_cast<void*>(where),bytes.size())&&!std::memcmp(reinterpret_cast<void*>(where),bytes.data(),bytes.size());};
    const Code code=guardedCode(p.xbox);
    // The culling guard only where the code is the one that was read: the reads and the epilogue it resumes at.
    cullOk.store(is(p.leafRead-4,code.reads)&&is(p.cullEnd,code.leave),std::memory_order_release);
    // Leaving the queue walk through its end only where the walk is the code that was read.
    walkOk.store(is(p.afterNode-6,code.call)&&is(p.walkEnd,code.tail),std::memory_order_release);
    site.store(p.call,std::memory_order_release);
    AddVectoredExceptionHandler(1,handler);
    return true;
}
}
#endif
