// Game-free tests for the Xbox achievements guard (xbl_achievements.h): the Xbox build's worker call checked by its
// bytes and targets in a fake image, patched through the patch table, and every call through the detour: passed in
// ordinary play, held back while the guard blocks (the library never called, the worker's flag set, the call failed at
// once). Each MUTANT_XBLACH_* build must fail.
#include "xbl_achievements.h"
#include "codepatch_fake.h"
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include "../common/test_support.h"

namespace xa=mod::xblach;namespace cp=mod::codepatch;using mod::achievements::Source;

static uint32_t gCalls=0,gPercent=0,gTitle=0;static uint64_t gXuid=0;static const char* gId=nullptr;static void* gAsync=nullptr;
static int32_t realUpdate(void*,uint64_t xuid,uint32_t title,const char*,const char* id,uint32_t percent,void* async){
    ++gCalls;gXuid=xuid;gTitle=title;gId=id;gPercent=percent;gAsync=async;return 0;}

struct Image {
    std::map<uint64_t,uint8_t> bytes;uint64_t base;uint64_t flag;
    void put(uint64_t at,const void* p,size_t n){for(size_t i=0;i<n;++i)bytes[at+i]=static_cast<const uint8_t*>(p)[i];}
    void rel(uint64_t at,unsigned relOff,unsigned len,uint64_t to){const int32_t r=int32_t(int64_t(to-(at+len)));put(at+relOff,&r,4);}
    explicit Image(uint64_t b):base(b),flag(b+0x548d706){
        for(const auto& p:xa::pins())for(size_t i=0;i<p.bytes.size();++i)bytes[base+p.rva+i]=p.bytes[i]<0?0xcc:uint8_t(p.bytes[i]);
        rel(base+xa::CallSite,1,5,base+xa::Update);
        rel(base+xa::CallbackLea,3,7,base+xa::Callback);
        for(uint64_t at:{xa::FlagClear,xa::FlagSet,xa::WaitCmp1,xa::WaitCmp2})rel(base+at,2,7,flag);
        bytes[flag]=0;
    }
};

int main(){
    // The fake image sits near the heap, so the arena's pieces (the test's own pool) are within a call's reach.
    auto anchor=std::make_unique<uint8_t[]>(64);
    const uint64_t base=(uint64_t(uintptr_t(anchor.get()))&~uint64_t(0xffff))-0x4000000;
    {   // Installed: the call site goes to a piece that jumps to the detour.
        Image img(base);cp::MapMemory memory{img.bytes};mod::hotload::PatchTable table;cp::Arena arena(memory,base);
        mod::achievements::Guard guard;xa::Hook hook(guard);hook.arm();
        // The fake image's bytes, else this process's own (the id strings the calls pass are ours).
        xa::Hook::Env e;e.read=[&](uint64_t a,void* o,size_t n){if(memory.read(a,o,n))return true;if(img.bytes.count(a))return false;std::memcpy(o,reinterpret_cast<const void*>(uintptr_t(a)),n);return true;};
        e.write=[&](uint64_t a,const void* p,size_t n){img.put(a,p,n);return true;};
        e.imageBase=base;e.original=&realUpdate;e.memory=&memory;e.table=&table;e.arena=&arena;
        CHECK(hook.step(e,0)==xa::Hook::State::Installed&&xa::Hook::current()==&hook);
        CHECK(img.bytes[base+xa::CallSite]==0xe8&&memory.pool.size()==1);
        const uint64_t piece=uint64_t(uintptr_t(memory.pool[0].data()));
        CHECK(xa::ripTarget(e.read,base+xa::CallSite,1,5)==piece);
        uint64_t to=0;std::memcpy(&to,memory.pool[0].data()+6,8);CHECK(memory.pool[0][0]==0xff&&memory.pool[0][1]==0x25&&to==uint64_t(uintptr_t(&xa::Hook::detUpdate)));
        // Ordinary play: the library gets the call as the game made it; the flag is the completion routine's to set.
        const char* id="17";int block=0;
        CHECK(xa::Hook::detUpdate(nullptr,0x900,0x60c7c4ed,"scid",id,100,&block)==0&&gCalls==1&&gXuid==0x900&&gTitle==0x60c7c4ed&&gId==id&&gPercent==100&&gAsync==&block);
        CHECK(img.bytes[img.flag]==0&&hook.calls()==1&&hook.blocked()==0);
        // A hold: the library never sees it, the worker's flag is set, the call fails at once.
        guard.hold(Source::TestCopy,true);
        CHECK(xa::Hook::detUpdate(nullptr,0x900,0x60c7c4ed,"scid","23",40,&block)==xa::HeldResult);
        CHECK(gCalls==1&&img.bytes[img.flag]==1&&hook.blocked()==1&&hook.calls()==2);
        guard.hold(Source::TestCopy,false);img.bytes[img.flag]=0;
        CHECK(xa::Hook::detUpdate(nullptr,1,2,"s","5",100,&block)==0&&gCalls==2&&img.bytes[img.flag]==0);   // the hold over: passes again
        guard.taint(Source::Spawn);
        CHECK(xa::Hook::detUpdate(nullptr,1,2,"s","5",100,&block)==xa::HeldResult&&gCalls==2&&img.bytes[img.flag]==1);   // a taint: held for the session
        bool sawHeld=false,sawPassed=false;
        for(const auto& l:hook.take()){sawHeld|=l.find("update 23 40% (blocked: held: TestCopy)")!=std::string::npos;sawPassed|=l.find("update 17 100% (passed)")!=std::string::npos;}
        CHECK(sawHeld&&sawPassed);
        std::string why;CHECK(hook.restore(why)&&xa::ripTarget(e.read,base+xa::CallSite,1,5)==base+xa::Update);   // put back
    }
    auto refused=[&](auto spoil){
        Image img(base);spoil(img);cp::MapMemory memory{img.bytes};mod::hotload::PatchTable table;cp::Arena arena(memory,base);
        mod::achievements::Guard guard;xa::Hook hook(guard);hook.arm();
        xa::Hook::Env e;e.read=[&](uint64_t a,void* o,size_t n){return memory.read(a,o,n);};
        e.imageBase=base;e.original=&realUpdate;e.memory=&memory;e.table=&table;e.arena=&arena;
        const bool failed=hook.step(e,0)==xa::Hook::State::Failed&&memory.writes==0&&img.bytes[base+xa::CallSite]==0xe8;
        bool said=false;for(const auto& l:hook.take())said|=l.find("FAILED (Xbox)")!=std::string::npos;
        return failed&&said&&xa::Hook::current()!=&hook;
    };
    // Any step the hold relies on that is not the Xbox build's: nothing patched.
    CHECK(refused([](Image& i){i.bytes[i.base+xa::Protocol+0x60]^=1;}));                              // the failed call's block release
    CHECK(refused([](Image& i){i.bytes[i.base+xa::Update+2]^=1;}));                                   // the library's entry
    CHECK(refused([](Image& i){i.rel(i.base+xa::FlagSet,2,7,i.flag+1);}));                            // the routine sets another byte
    CHECK(refused([](Image& i){i.rel(i.base+xa::WaitCmp2,2,7,i.flag+8);}));                           // the wait reads another byte
    CHECK(refused([](Image& i){i.rel(i.base+xa::CallSite,1,5,i.base+0x100);}));                       // the call goes elsewhere
    CHECK(refused([](Image& i){i.rel(i.base+xa::CallbackLea,3,7,i.base+0x200);}));                    // another completion routine
    CHECK(refused([](Image& i){i.bytes.erase(i.base+xa::FlagClear+1);}));                             // unreadable
    if(failures)return 1;
    std::puts("xblach: all checks passed");return 0;
}
