// Game-free tests for the Epic achievements guard (eos_achievements.h): the two EOS imports found by name in a fake
// game's import table, patched through the patch table, and every call through the patched slots: passed in ordinary
// play, reaching EOS empty while the guard blocks. Each MUTANT_EOSACH_* build must fail.
#include "eos_achievements.h"
#include "codepatch_fake.h"
#include <cstring>
#include <map>
#include <string>
#include "../common/test_support.h"

namespace ea=mod::eosach;namespace cp=mod::codepatch;using mod::achievements::Source;

// The fake SDK: the originals record what reached them, and in what order (t = a tick, u = an unlock, i = a stat).
static std::string gOrder;
static uint32_t gUnlockCalls=0,gUnlockCount=99,gIngestCalls=0,gIngestCount=99,gDecoyCalls=0;
static const char** gUnlockIds=nullptr;static void* gClient=nullptr;static void* gCallback=nullptr;
static void realUnlock(void*,const ea::UnlockOptions* o,void* c,void* cb){gOrder+='u';++gUnlockCalls;gUnlockCount=o?o->achievementsCount:99;gUnlockIds=o?const_cast<const char**>(o->achievementIds):nullptr;gClient=c;gCallback=cb;}
static void realIngest(void*,const ea::IngestOptions* o,void* c,void* cb){gOrder+='i';++gIngestCalls;gIngestCount=o?o->statsCount:99;gClient=c;gCallback=cb;}
static void decoy(void*,const void*,void*,void*){++gDecoyCalls;}
static void realTick(void*){gOrder+='t';}

struct Image {
    std::map<uint64_t,uint8_t> bytes;static constexpr uint64_t base=0x140000000ull;
    void put(uint64_t rva,const void* p,size_t n){for(size_t i=0;i<n;++i)bytes[base+rva+i]=static_cast<const uint8_t*>(p)[i];}
    template<class T> void put(uint64_t rva,T v){put(rva,&v,sizeof v);}
    void str(uint64_t rva,const char* s){put(rva,s,std::strlen(s)+1);}
    void name(uint64_t rva,const char* s){put<uint16_t>(rva,0);str(rva+2,s);}
    uint64_t at(uint64_t a){uint64_t v=0;for(int i=0;i<8;++i)v|=uint64_t(bytes.at(a+i))<<(8*i);return v;}
    // Two DLLs: a decoy that imports functions of the same names first, then the SDK (named in another letter case).
    Image(){
        put<uint32_t>(0x3c,0x80);put<uint32_t>(0x80+0x18+0x78,0x1000);put<uint32_t>(0x80+0x18+0x7c,60);
        const uint32_t decoyDesc[5]={0x2000,0,0,0x3000,0x2800};
        const uint32_t sdkDesc[5]={0x2100,0,0,0x3020,0x2900};
        const uint32_t end[5]={};
        put(0x1000,decoyDesc,20);put(0x1014,sdkDesc,20);put(0x1028,end,20);
        str(0x3000,"DECOY.dll");str(0x3020,"eossdk-win64-shipping.DLL");
        name(0x3100,"EOS_Achievements_UnlockAchievements");name(0x3140,"EOS_Stats_IngestStat");name(0x3180,"EOS_Platform_Tick");
        // decoy: its two functions, the same names
        put<uint64_t>(0x2000,0x3100);put<uint64_t>(0x2008,0x3140);put<uint64_t>(0x2010,0);
        put<uint64_t>(0x2800,uint64_t(uintptr_t(&decoy)));put<uint64_t>(0x2808,uint64_t(uintptr_t(&decoy)));put<uint64_t>(0x2810,0);
        // the SDK: one by ordinal, Tick, UnlockAchievements, IngestStat
        put<uint64_t>(0x2100,(1ull<<63)|7);put<uint64_t>(0x2108,0x3180);put<uint64_t>(0x2110,0x3100);put<uint64_t>(0x2118,0x3140);put<uint64_t>(0x2120,0);
        put<uint64_t>(0x2900,0x1111);put<uint64_t>(0x2908,uint64_t(uintptr_t(&realTick)));put<uint64_t>(0x2910,uint64_t(uintptr_t(&realUnlock)));
        put<uint64_t>(0x2918,uint64_t(uintptr_t(&realIngest)));put<uint64_t>(0x2920,0);
    }
};

int main(){
    {   // The import table, by name.
        Image img;cp::MapMemory memory{img.bytes};std::string why;
        auto read=[&](uint64_t a,void* o,size_t n){return memory.read(a,o,n);};
        CHECK(ea::importSlot(read,Image::base,ea::kDll,ea::kUnlock,why)==Image::base+0x2910);
        CHECK(ea::importSlot(read,Image::base,ea::kDll,ea::kIngest,why)==Image::base+0x2918);
        CHECK(ea::importSlot(read,Image::base,"DECOY.dll",ea::kUnlock,why)==Image::base+0x2800);
        CHECK(ea::importSlot(read,Image::base,ea::kDll,"EOS_Auth_Login",why)==0&&!why.empty());
        CHECK(ea::importSlot(read,Image::base,"steam_api64.dll",ea::kUnlock,why)==0);
    }
    {   // The hook: ordinary play passes, a hold or a taint sends EOS nothing.
        Image img;cp::MapMemory memory{img.bytes};mod::hotload::PatchTable table;
        mod::achievements::Guard guard;ea::Hook hook(guard);hook.arm();
        // The game's guarded read reaches the whole process: here the fake image, else the test's own memory.
        ea::Hook::Env env;env.read=[&](uint64_t a,void* o,size_t n){
            if(a>=Image::base&&a<Image::base+0x10000)return memory.read(a,o,n);
            std::memcpy(o,reinterpret_cast<const void*>(uintptr_t(a)),n);return true;};
        env.imageBase=Image::base;env.memory=&memory;env.table=&table;
        CHECK(hook.step(env,1)==ea::Hook::State::Installed);
        CHECK(img.at(Image::base+0x2800)==uint64_t(uintptr_t(&decoy)));          // the decoy DLL's slots are not touched
        CHECK(img.at(Image::base+0x2808)==uint64_t(uintptr_t(&decoy)));
        auto unlock=reinterpret_cast<ea::FnUnlock>(uintptr_t(img.at(Image::base+0x2910)));
        auto ingest=reinterpret_cast<ea::FnIngest>(uintptr_t(img.at(Image::base+0x2918)));
        CHECK(unlock!=&realUnlock);CHECK(ingest!=&realIngest);
        const char* ids[2]={"ACH_PORTER","ACH_BRIDGES"};
        ea::UnlockOptions uo{1,nullptr,ids,2};
        ea::IngestData data[1]={{1,"STAT_DELIVERIES",3}};
        ea::IngestOptions io{3,nullptr,data,1,nullptr};
        int client=0,cb=0;
        unlock(nullptr,&uo,&client,&cb);
        CHECK(gUnlockCalls==1&&gUnlockCount==2&&gUnlockIds==ids&&gClient==&client&&gCallback==&cb);
        ingest(nullptr,&io,&client,&cb);
        CHECK(gIngestCalls==1&&gIngestCount==1);
        auto lines=hook.take();std::string all;for(auto& l:lines)all+=l;
        CHECK(all.find("ACHIEVEMENTS guard ON (Epic)")!=std::string::npos);
        CHECK(all.find("Epic unlock ACH_PORTER (passed)")!=std::string::npos);
        CHECK(all.find("Epic unlock ACH_BRIDGES (passed)")!=std::string::npos);
        CHECK(all.find("Epic stat STAT_DELIVERIES +3 (passed)")!=std::string::npos);
        auto tick=reinterpret_cast<ea::FnTick>(uintptr_t(img.at(Image::base+0x2908)));
        CHECK(tick!=&realTick);
        // A hold (the Strandbox editor open): the call reaches EOS empty, with the game's callback, from the game's next
        // tick after the real one, never inside the game's call (EOS answers an empty call at once; the game's callback
        // inside its own call hung the Epic copy, live 2026-12-17).
        guard.hold(Source::Editor,true);
        gOrder.clear();
        unlock(nullptr,&uo,&client,&cb);
        ingest(nullptr,&io,&client,&cb);
        CHECK(gUnlockCalls==1&&gIngestCalls==1&&gOrder.empty()&&hook.waiting()==2);
        tick(nullptr);
        CHECK(gOrder=="tui"&&hook.waiting()==0);
        CHECK(gUnlockCalls==2&&gUnlockCount==0&&gUnlockIds==nullptr&&gClient==&client&&gCallback==&cb);
        CHECK(gIngestCalls==2&&gIngestCount==0);
        tick(nullptr);CHECK(gOrder=="tuit");                                    // given once
        CHECK(uo.achievementsCount==2&&io.statsCount==1);                      // the game's own options are not changed
        lines=hook.take();all.clear();for(auto& l:lines)all+=l;
        CHECK(all.find("Epic unlock ACH_PORTER (blocked: ")!=std::string::npos);
        CHECK(all.find("Epic stat STAT_DELIVERIES +3 (blocked: ")!=std::string::npos);
        // The hold ends, but a Strandbox spawn taints the session: still nothing reaches Epic.
        guard.hold(Source::Editor,false);guard.taint(Source::Spawn);
        unlock(nullptr,&uo,&client,&cb);ingest(nullptr,&io,&client,&cb);tick(nullptr);CHECK(gUnlockCount==0&&gIngestCount==0);
        CHECK(hook.blocked()==4&&hook.achievements()==3&&hook.stats()==3);
        // Shutdown: the slots go back.
        std::string why;CHECK(hook.restore(why));
        CHECK(img.at(Image::base+0x2910)==uint64_t(uintptr_t(&realUnlock)));
        CHECK(img.at(Image::base+0x2918)==uint64_t(uintptr_t(&realIngest)));
        CHECK(img.at(Image::base+0x2908)==uint64_t(uintptr_t(&realTick)));
        CHECK(gDecoyCalls==0);
    }
    {   // No tick import: a held-back call reaches EOS empty at once, as before, and the log says why.
        Image img;img.name(0x3180,"EOS_Platform_Tock");cp::MapMemory memory{img.bytes};mod::hotload::PatchTable table;
        mod::achievements::Guard guard;ea::Hook hook(guard);hook.arm();
        ea::Hook::Env env;env.read=[&](uint64_t a,void* o,size_t n){
            if(a>=Image::base&&a<Image::base+0x10000)return memory.read(a,o,n);
            std::memcpy(o,reinterpret_cast<const void*>(uintptr_t(a)),n);return true;};
        env.imageBase=Image::base;env.memory=&memory;env.table=&table;
        CHECK(hook.step(env,1)==ea::Hook::State::Installed);
        auto lines=hook.take();std::string all;for(auto& l:lines)all+=l;
        CHECK(all.find("reaches EOS empty at once")!=std::string::npos);
        guard.hold(Source::Editor,true);
        const char* ids[1]={"ACH_PORTER"};ea::UnlockOptions uo{1,nullptr,ids,1};int client=0,cb=0;
        const uint32_t before=gUnlockCalls;
        reinterpret_cast<ea::FnUnlock>(uintptr_t(img.at(Image::base+0x2910)))(nullptr,&uo,&client,&cb);
        CHECK(gUnlockCalls==before+1&&gUnlockCount==0&&hook.waiting()==0);
        std::string why;CHECK(hook.restore(why));
    }
    {   // No SDK import (a Steam executable): the guard says it failed, and patches nothing.
        Image img;img.str(0x3020,"steam_api64.dll");cp::MapMemory memory{img.bytes};mod::hotload::PatchTable table;
        mod::achievements::Guard guard;ea::Hook hook(guard);hook.arm();
        ea::Hook::Env env;env.read=[&](uint64_t a,void* o,size_t n){return memory.read(a,o,n);};env.imageBase=Image::base;env.memory=&memory;env.table=&table;
        CHECK(hook.step(env,1)==ea::Hook::State::Failed);
        CHECK(img.at(Image::base+0x2910)==uint64_t(uintptr_t(&realUnlock)));
        auto lines=hook.take();CHECK(!lines.empty()&&lines[0].find("FAILED")!=std::string::npos);
    }
    if(failures){std::printf("%d failure(s)\n",failures);return 1;}
    std::printf("eos achievements test passed: import slots by name, ordinary play passes, holds and taints reach EOS empty from the next tick, restore\n");
    return 0;
}
