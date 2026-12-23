// comfort.dll: the normal game with only the comfort switches (docs/design/comfort-mode.md). It has the steps of comfortstep.h and what they
// need, and nothing else of the mod: no players, no server, no commands, no overlay, no files of the game, and no way to open a connection
// (comfort_audit.py checks what is linked in). The proxy loads it only for a start ticket that asks for the game's own network.
//
// It runs on the game thread, in the main loop's empty PeekMessage, at most every 50 ms, after checking that the call comes from there. The
// first thing that is not as expected turns it off for the rest of the run, with the reason in the log: the game then runs as it is.
#include "areachange.h"
#include "cargolabels.h"
#include "comfort.h"
#include "comfortstep.h"
#include "game_thread.h"
#include "gamelayout.h"
#include "hudmarkers.h"
#include "localplayer.h"
#include "ui.h"
#include "../common/diag_log.h"
#include "../common/utf8.h"
#include "../redirect/iat_patch.h"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
namespace {
using namespace mod;
struct Comfort {
    comfort::Settings set;std::unique_ptr<discovery::Sampler> sampler;std::unique_ptr<comfort::Step> step;diag::Session log;
    cutstate::Tracker cut;bool cutOk=false;cargo::Snapshot snapshot;cargolabels::Board labels;hudmarkers::Board none;bool hooked=false;
    uint64_t imageSize=0,peekReturn=0,at=0,ticks=0;DWORD thread=0;std::string error;
    void note(const std::string& line){log.Line(line.empty()||line.back()!='\n'?line:line.substr(0,line.size()-1));}
    void tick(uint64_t now) {
        const auto me=localplayer::resolve(*sampler);
        const auto screen=ui::read(*sampler,sampler->base,me.entity!=0);const bool world=me.entity&&screen.flagsKnown&&!((screen.flags|screen.next)&ui::LoadingMask);
        if(!ticks++)note("COMFORT running on the game thread");
        if(cutOk)cut.feed(cutstate::read(*sampler,me.entity),double(now));
        if(set.results)step->results();
        if(set.btCamera)step->camera(me.entity!=0,now);
        if(set.loadingWait)step->loading(now);
        step->scenes(set.scenes,cut.now(),false,nullptr,now);
        if(set.labels!=cargolabels::Show::All&&world)label(now);
    }
    uint64_t labelsAt=0;
    void label(uint64_t now) {
        if(now<labelsAt+200)return;
        labelsAt=now;uint64_t manager=0;
        if(!sampler->read(sampler->base+game::DSBaggage2Manager::Slot,&manager,8)||!manager)return;
        if(!hooked){hooked=true;hudmarkers::attachLabels(labels);hudmarkers::install(*sampler,none);note("COMFORT labels: on");}
        labels.publish(cargolabels::hidden(comfort::loaded(*sampler,manager,snapshot.take(*sampler,manager,sampler->base+game::DSBaggage2Manager::Vtable,now,1000)),set.labels));
    }
};
Comfort* on=nullptr;std::atomic<bool> running{false};std::string why;
using Peek=BOOL(WINAPI*)(LPMSG,HWND,UINT,UINT,UINT);Peek realPeek=nullptr;
// The main loop's empty PeekMessage, told by its return address, its stack and its thread.
void frame(uint64_t caller) {
    if(!running.load(std::memory_order_acquire)||caller!=on->peekReturn)return;
    const uint64_t now=GetTickCount64();if(now<on->at+50)return;
    if(on->thread&&on->thread!=GetCurrentThreadId())return;
    void* raw[32]{};const auto count=CaptureStackBackTrace(0,32,raw,nullptr);uint64_t frames[32]{};
    for(unsigned i=0;i<count;++i)frames[i]=reinterpret_cast<uint64_t>(raw[i]);
    if(!dispatch::frameStack(frames,count,on->sampler->base,on->imageSize))return;
    on->thread=GetCurrentThreadId();on->at=now;
    try{on->tick(now);}catch(const std::exception& e){running.store(false,std::memory_order_release);try{on->note(std::string("COMFORT off for the rest of this run: ")+e.what());}catch(...){}}
}
__attribute__((noinline)) BOOL WINAPI peekHook(LPMSG msg,HWND window,UINT low,UINT high,UINT remove) {
    const auto caller=reinterpret_cast<uint64_t>(__builtin_return_address(0));
    const BOOL got=realPeek(msg,window,low,high,remove);const DWORD error=GetLastError();
    if(!got)frame(caller);
    SetLastError(error);return got;
}
// The game's own import of PeekMessageA.
bool hookPeek() {
    auto* base=reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));auto* nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const auto user=GetModuleHandleW(L"user32.dll");const auto peek=user?reinterpret_cast<ULONG_PTR>(GetProcAddress(user,"PeekMessageA")):0;
    const auto imports=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];if(!peek||!imports.VirtualAddress)return false;
    realPeek=reinterpret_cast<Peek>(reinterpret_cast<void*>(peek));
    for(auto* d=reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base+imports.VirtualAddress);d->Name;++d)
        for(auto* slot=reinterpret_cast<IMAGE_THUNK_DATA64*>(base+d->FirstThunk);slot->u1.Function;++slot)
            if(slot->u1.Function==peek)return redirect::write_import(reinterpret_cast<ULONG_PTR*>(&slot->u1.Function),reinterpret_cast<ULONG_PTR>(&peekHook))==redirect::IatWrite::ok;
    return false;
}
}
// Once, outside the loader. config: comfort.json, already read and accepted by the proxy; read and parsed again here, the same way.
// own: 1 finds the main loop by itself; 0 waits for comfort_frame (the kit's copies, whose proxy has the hook already).
extern "C" __declspec(dllexport) int comfort_start(const wchar_t* config,int own) {
    if(on)return 0;
    try{
        auto c=std::make_unique<Comfort>();
        std::ifstream file(std::filesystem::path(config),std::ios::binary);std::stringstream text;text<<file.rdbuf();if(!file)throw std::runtime_error("comfort.json cannot be read");
        c->set=comfort::parse(text.str());if(!c->set.any())throw std::runtime_error("no comfort switch is on");
        c->log.Open(diag::DefaultLogsDir(),"comfort");c->note("COMFORT the normal game with: "+comfort::words(c->set));
        try{
            try{c->sampler=discovery::openHostSampler(discovery::PinnedHash);}catch(const std::exception& e){c->note(e.what());throw std::runtime_error("this version of the game is not one it knows");}
            const auto* build=c->sampler->base.map();c->note(std::string("GAME build ")+(build?build->name:"steam"));
            dispatch::validateSites(*c->sampler,dispatch::PinnedSites);
            for(auto& s:c->sampler->sections)c->imageSize=std::max(c->imageSize,c->sampler->base.offset(s.address)+s.size);
            c->peekReturn=c->sampler->base+dispatch::PeekReturn;
            auto* log=c.get();c->step=std::make_unique<comfort::Step>(*c->sampler,comfort::gameWrite(),[log](const std::string& line){log->note(line);});
            const auto cut=cutstate::verify(*c->sampler);c->cutOk=cut.empty();if(!c->cutOk)c->note("COMFORT the game's repeated scenes are not known on this build: "+cut);
            on=c.release();
            if(own&&!hookPeek())throw std::runtime_error("the game's main loop was not found");
        }catch(const std::exception& e){(on?on:c.get())->note(std::string("COMFORT off: ")+e.what());throw;}
        running.store(true,std::memory_order_release);return 1;
    }catch(const std::exception& e){why=e.what();return 0;}
}
extern "C" __declspec(dllexport) void comfort_frame(uint64_t caller) {frame(caller);}
extern "C" __declspec(dllexport) const char* comfort_error() {return why.c_str();}
BOOL WINAPI DllMain(HINSTANCE self,DWORD reason,LPVOID) {if(reason==DLL_PROCESS_ATTACH)DisableThreadLibraryCalls(self);return TRUE;}
