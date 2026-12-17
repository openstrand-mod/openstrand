#include "loginticket.h"
#include "image.h"
#include "codepatch.h"
#include "detour.h"
#include "gamelayout.h"
#include "codepins.h"
#include "wrapguard.h"
#include <atomic>
#ifdef _WIN32
#include "safecopy.h"
#include <cstring>
#endif
namespace mod::loginticket {
Verdict check(const Facts& f){
#ifndef MUTANT_LOGINTICKET_UNREADABLE
    if(!f.readable)return Verdict::Pass;   // unreadable: the game's own handler
#endif
#ifndef MUTANT_LOGINTICKET_UNKNOWN_OWN
    if(!f.own)return Verdict::Pass;        // its own handle is not stored yet: never block a first sign-in
#endif
#ifndef MUTANT_LOGINTICKET_STATE
    if(f.login!=game::SteamLogin::Asked)return Verdict::NotWaiting;
#endif
#ifndef MUTANT_LOGINTICKET_HANDLE
    if(f.handle!=f.own)return Verdict::Foreign;
#endif
    return Verdict::Pass;
}
const char* name(Verdict v){
    switch(v){case Verdict::NotWaiting:return "this game is not waiting for a ticket";case Verdict::Foreign:return "not this game's ticket";default:return "this game's own ticket";}}
std::string ignoredLine(Verdict v,uint32_t handle,uint32_t own,uint8_t login,unsigned n){
    return std::string("ignored a Steam ticket answer (")+name(v)+": handle "+std::to_string(handle)+", ours "+std::to_string(own)+", login state "+std::to_string(login)+
           " stays; another game on this Steam account asked for it) #"+std::to_string(n);}
#ifdef _WIN32
namespace {
// The first 17 bytes of the handler: push rbx; sub rsp,20h; cmp dword [rdx+4],1; lea rbx,[rcx-338h] (whole instructions, none relative).
const detour::Spec Site{"Steam ticket answer handler",game::SteamLogin::Handler,codepatch::Jump::Ind14,
    {0x40,0x53,0x48,0x83,0xec,0x20,0x83,0x7a,0x04,0x01,0x48,0x8d,0x99,0xc8,0xfc,0xff,0xff}};
using Fn=void(*)(uint64_t,const void*);
Fn original=nullptr;bool in=false;mod::ImageBase image={};
codepatch::Group group("loginticket");
std::atomic<unsigned> nPass{0},nIgnore{0};std::atomic<uint64_t> lastIgnored{0};   // verdict | login<<8
std::atomic<uint64_t> lastHandles{0};
bool rd(uint64_t at,void* out,size_t n){return safecopy::copy(out,reinterpret_cast<const void*>(at),n);}
void hook(uint64_t cb,const void* answer){
    wrapguard::Scope scope;
    Facts f;
    const uint64_t mgr=cb-game::SteamLogin::CallbackAt;uint64_t vt=0;uint8_t st=0;uint32_t h=0,own=0;
    if(cb>game::SteamLogin::CallbackAt&&rd(mgr,&vt,8)&&vt==image+game::SteamLogin::Vtable&&rd(mgr+game::SteamLogin::State,&st,1)&&
       rd(reinterpret_cast<uint64_t>(answer),&h,4)&&rd(mgr+game::SteamLogin::TicketHandle,&own,4)){f.readable=true;f.login=st;f.handle=h;f.own=own;}
    const Verdict v=check(f);
    if(v==Verdict::Pass){nPass.fetch_add(1,std::memory_order_relaxed);original(cb,answer);return;}
    lastHandles.store(uint64_t(h)|uint64_t(own)<<32,std::memory_order_relaxed);
    lastIgnored.store(uint64_t(v)|uint64_t(f.login)<<8,std::memory_order_relaxed);
    nIgnore.fetch_add(1,std::memory_order_release);   // the answer is dropped; the runtime says so (counts()), never this thread
}
}
bool install(discovery::Sampler& s,std::string& why){
    if(in)return true;
    image=s.base;
    // Steam only, by design. The Epic and Xbox app copies have no Steam sign-in: the Xbox build (docs/design/xbox.md)
    // has no steam_api64 import and no Steam ticket code, its DSNetLoginManager signs in without a Steam ticket, so
    // these places have no counterpart there and the runtime never installs this guard on a mapped build
    // ("LOGIN Steam ticket guard off: the <build> copy signs in without a Steam ticket"). {"xbox",{}}: absent in that
    // build by design (codepins.h), never read there.
    static const codepins::Table pins={{"Steam login ask",game::SteamLogin::Ask,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20},{{"xbox",{}}}},
                                       {"Steam login: ticket state 2",0x34715d4,{0xc6,0x46,0x38,0x02},{{"xbox",{}}}},
                                       {"Steam login: ticket handle",0x347161a,{0x89,0x86,0x64,0x07,0x00,0x00},{{"xbox",{}}}},
                                       {"Steam login: ticket ready state 3",0x3471534,{0xc6,0x43,0x38,0x03},{{"xbox",{}}}}};
    static codepins::Once checked;
    why=checked.verify(s,pins);if(!why.empty())return false;
    uint64_t run=0,ask=0;
    if(!s.read(s.base+game::SteamLogin::CallbackVtable+game::SteamLogin::CallbackRun,&run,8)||run!=s.base+game::SteamLogin::Handler||
       !s.read(s.base+game::SteamLogin::Vtable+game::SteamLogin::AskSlot,&ask,8)||ask!=s.base+game::SteamLogin::Ask){why="the Steam login manager's vtables differ";return false;}
    if(!safecopy::install()){why="no fault-safe reads";return false;}
    uint64_t entry=0;
    if(!detour::install(group,codepatch::process(),codepatch::arena(),s.base,Site,reinterpret_cast<uint64_t>(&hook),entry,why))return false;
    original=reinterpret_cast<Fn>(entry);in=true;return true;}
bool installed(){return in;}
bool uninstall(std::string& why){if(!in)return true;if(!group.restore(why))return false;in=false;return true;}
Counts counts(){Counts c;c.ignored=nIgnore.load(std::memory_order_acquire);c.passed=nPass.load();const uint64_t a=lastIgnored.load(),b=lastHandles.load();
    c.last=Verdict(a&0xff);c.lastLogin=uint8_t(a>>8);c.lastHandle=uint32_t(b);c.lastOwn=uint32_t(b>>32);return c;}
#else
bool install(discovery::Sampler&,std::string& why){why="needs the game";return false;}
bool installed(){return false;}
bool uninstall(std::string&){return true;}
Counts counts(){return {};}
#endif
}
