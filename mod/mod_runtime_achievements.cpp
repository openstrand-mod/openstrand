// The achievements guard on the game thread (achievements.h; docs/reference/features/achievements.md). Every tick it tells the rule
// what is in use (test copy, test mode, the debug panel, a Strandbox draft, god mode) and what has happened (a lab line taken, a boss
// or enemy placed, a debug-menu action run), and runs the hook's set-up until the game's Steam stats object is patched. Lines the
// detours (any thread) have to say are written to the mod log here, on the game thread.
#include "runtime.h"
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#endif

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    void Runtime::tickAchievements(uint64_t now){
        if(!config.achievementGuard)return;
        mod::achievements::Inputs in;
#ifndef COOP_RELEASE
        in.testCopy=true;   // a lab build of the mod is never a player's
#endif
        in.testCopy=in.testCopy||config.virtualPad;
        in.testMode=config.testMode.on;
        in.panel=(debugPanel&&debugPanel->isOpen())||(debugMenu&&debugMenu->open());
        in.editor=editor&&editor->shown();
        in.godmode=godmode.isOn()||godmode.automaticOn();
        in.commands=achCommands;in.placed=achPlaced;
        in.actions=(debugPanel?debugPanel->runs():0)+(debugMenu?debugMenu->switches():0);
        mod::achievements::apply(achGuard,in,achSeen);
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(!sampler)return;
        // The Epic Games Store copy (docs/design/epic.md) has no Steam stats: the same rule holds its two EOS imports
        // (eos_achievements.h). Another mapped store's copy would have neither, and is told once.
        if(const auto* m=sampler->base.map()){
            if(std::string(m->name)=="epic"){
                if(!achEos){achEos=std::make_unique<mod::eosach::Hook>(achGuard);achEos->arm();}
                if(achEos->state()==mod::eosach::Hook::State::Waiting){
                    mod::eosach::Hook::Env e;
                    e.read=[this](uint64_t a,void* o,size_t n){return sampler&&sampler->read(a,o,n);};
                    e.imageBase=sampler->base.address();
                    e.isCode=[](uint64_t a){HMODULE h=nullptr;return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(uintptr_t(a)),&h)&&h;};
                    achEos->step(e,now);
                }
                for(const auto& line:achEos->take())note(line.c_str());
                return;
            }
            // The Xbox app's copy (docs/design/xbox.md): the same rule on the TrophySystem worker's one Xbox Live call (xbl_achievements.h).
            if(std::string(m->name)=="xbox"){
                if(!achXbl){achXbl=std::make_unique<mod::xblach::Hook>(achGuard);achXbl->arm();}
                if(achXbl->state()==mod::xblach::Hook::State::Waiting){
                    mod::xblach::Hook::Env e;
                    e.read=[this](uint64_t a,void* o,size_t n){return sampler&&sampler->read(a,o,n);};
                    e.imageBase=sampler->base.address();
                    achXbl->step(e,now);
                }
                for(const auto& line:achXbl->take())note(line.c_str());
                return;
            }
            if(!achSteamOnly){achSteamOnly=true;note((std::string("ACHIEVEMENTS guard off: Steam stats only; the ")+m->name+" copy's achievements are not reached by this guard\n").c_str());}
            return;}
        if(!achHook){achHook=std::make_unique<mod::achievements::Hook>(achGuard);achHook->arm();}
        if(achHook->state()==mod::achievements::Hook::State::Waiting){
            mod::achievements::Hook::Env e;
            e.read=[this](uint64_t a,void* o,size_t n){return sampler&&sampler->read(a,o,n);};
            e.userStats=[](std::string& why,bool& fatal){return mod::achievements::nativeUserStats(why,fatal);};
            e.isCode=[](uint64_t a){HMODULE h=nullptr;return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(uintptr_t(a)),&h)&&h;};
            e.pinsFailure=[this]{return mod::codepins::check(*sampler,mod::achievements::pins());};
            e.imageBase=sampler->base;
            achHook->step(e,now);
        }else achHook->step(mod::achievements::Hook::Env{},now);   // installed: only the periodic count line
        for(const auto& line:achHook->take())note(line.c_str());
#else
        (void)now;
#endif
    }
    std::string Runtime::achievementsJson() const {
        std::ostringstream o;
        auto list=[&](bool taints){
            o<<'[';bool first=true;
            for(unsigned i=0;i<mod::achievements::SourceCount;++i){
                const auto s=mod::achievements::Source(i);
                if(taints?!achGuard.tainted(s):!achGuard.held(s))continue;
                o<<(first?"":",")<<'"'<<mod::achievements::name(s)<<'"';first=false;}
            o<<']';};
        o<<"{\"on\":"<<(config.achievementGuard?"true":"false")<<",\"blocked\":"<<(config.achievementGuard&&achGuard.blocked()?"true":"false")
         <<",\"why\":\""<<(config.achievementGuard?achGuard.why():std::string())<<"\",\"held\":";list(false);o<<",\"tainted\":";list(true);
        o<<",\"hook\":\""<<(achHook?achHook->status():achEos?achEos->status():achXbl?achXbl->status():std::string("not started"))<<"\"}";
        return o.str();
    }
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
