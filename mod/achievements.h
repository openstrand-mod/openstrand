#pragma once
#include "image.h"
// Steam achievements and stats while the game is played normally, and the guard that keeps them honest
// (docs/reference/features/achievements.md). Owner decision 2026-12-09: in ordinary play, alone or in a group, the game's
// own achievements and stats reach Steam as in the unmodded game; they are held back only while something that is not
// ordinary play is in use.
//
// THE RULE (one place, achievements.h Guard; tested in achievements_test.cpp):
//   A call to SetAchievement, IndicateAchievementProgress, SetStat or StoreStats is held back (answered true without
//   reaching Steam, logged) while any HOLD is on, and for the rest of the game session after any TAINT.
//   HOLD (while it lasts):
//     TestCopy   this is a test copy: a lab build of the mod, or the scripted input of the lab proxy (virtual_pad)
//     TestMode   the group's test mode switches (stamina, blood, battery, materials) are on
//     Panel      the debug menu (F3) or the debug panel (F7) is open
//     Editor     a Strandbox draft is open
//     Godmode    god mode is on
//   TAINT (from the first use to the end of the game session, so a cheat cannot be switched off before the unlock):
//     Spawn      Strandbox, a job's trap or a lab command placed a boss or an enemy
//     Command    a lab command was taken (any line of a puppet.cargo, puppet.debug, puppet.environment or puppet.vehicle file)
//     Action     a debug-menu action ran
//     Godmode    god mode was switched on
//   Held-back writes are not replayed: a boss killed by a cheat-placed spawn does not unlock later. Progress the game
//   makes in the same session by playing normally after the taint is not written either: the session is the unit.
//
// The hook (from Stranded Together, TrollTaylor/stranded-together@937adbe: native/mod/steam_stats.cpp and
// steam_stats_rules.hpp, whose method slots, game thunks and log lines are used here): ds.exe never keeps the
// ISteamUserStats012 pointer; every call goes through nine thunks that JMP [vtable+slot*8]. This module finds the object
// the way ds.exe does (SteamAPI_GetHSteamUser, SteamInternal_FindOrCreateUserInterface("STEAMUSERSTATS_INTERFACE_VERSION012"))
// and replaces five slots of its vtable (SetStat int and float, SetAchievement, StoreStats, IndicateAchievementProgress)
// through the patch table (codepatch.h), so the detours are in the table, are checked, and go back at shutdown. Not
// MinHook: a vtable slot needs no trampoline.
//
// Pure apart from the native lookup (`nativeUserStats`); the tests give the memory, the vtable and the originals.
#include "codepatch.h"
#include "codepins.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
namespace mod::achievements {
// The Steam stats interface's sites in ds.exe (RVAs of the init and the thunks, from Stranded Together; code pins in achievements.cpp).
// Steam only, by design: the Epic copy writes through EOS (eos_achievements.h) and the Xbox app copy through Xbox Live
// (xbl_achievements.h); neither has these thunks or the Steam stats interface, and the runtime starts this hook only on Steam.
constexpr uint64_t StatsInitRva=0x1A1F7B0,SetAchievementRva=0x1A1F930,SetStatIntRva=0x1A1F960,SetStatFloatRva=0x1A1F9A0,StoreStatsRva=0x1A1F9F0;

// ---------------------------------------------------------------- the rule
enum class Source:uint8_t {TestCopy,TestMode,Panel,Editor,Godmode,Spawn,Command,Action};
constexpr unsigned SourceCount=8;
const char* name(Source);
// Held back for the whole session after the first use: the taints; Godmode is both (a hold while it is on, a taint after).
constexpr bool isHold(Source s){return s==Source::TestCopy||s==Source::TestMode||s==Source::Panel||s==Source::Editor||s==Source::Godmode;}
constexpr bool isTaint(Source s){return s==Source::Spawn||s==Source::Command||s==Source::Action||s==Source::Godmode;}

class Guard {
public:
    // A hold is on or off (the caller says it every tick or at each change). Switching a hold on that is also a taint (Godmode) taints.
    void hold(Source s,bool on);
    // The first use: kept until the game session ends. Counted.
    void taint(Source s);
    bool blocked() const {return held_.load(std::memory_order_acquire)||tainted_.load(std::memory_order_acquire);}
    // Why, in words for the log and the status: the first cause by Source order, "held: Godmode" or "tainted: Spawn"; "" when not blocked.
    std::string why() const;
    bool held(Source s) const {return held_.load(std::memory_order_acquire)&1u<<unsigned(s);}
    bool tainted(Source s) const {return tainted_.load(std::memory_order_acquire)&1u<<unsigned(s);}
    uint32_t uses(Source s) const {return uses_[unsigned(s)].load(std::memory_order_relaxed);}
private:
    std::atomic<uint32_t> held_{0},tainted_{0};std::atomic<uint32_t> uses_[SourceCount]{};
};
// The inputs the runtime reads every tick, in one place (tests set them the same way). The taints are one-way events the
// runtime notices as they happen; `commands` is the number of lab lines taken so far, `placed` the groups accepted so far,
// `actions` the debug menu's runs so far.
struct Inputs {bool testCopy=false,testMode=false,panel=false,editor=false,godmode=false;uint64_t commands=0,placed=0,actions=0;};
void apply(Guard&,const Inputs& now,Inputs& before);   // sets the holds, taints on a rise of a counter or godmode

// ---------------------------------------------------------------- the ISteamUserStats012 layout
// ds.exe 0x141A1F7B0 asks for the interface; nine thunks call SteamInternal_ContextInit(0x14485F8B8) and JMP [vtable+slot*8].
// The overloads sit in reverse declaration order (MSVC): GetStat(float*) slot 1 before GetStat(int32*) slot 2, SetStat(float)
// slot 3 before SetStat(int32) slot 4. Slot 13 (IndicateAchievementProgress) is never called by ds.exe; its slot is the SDK's.
constexpr char kInterfaceVersion[]="STEAMUSERSTATS_INTERFACE_VERSION012";
enum class Method:uint8_t {SetAchievement,SetStatInt,SetStatFloat,Progress,Store};
constexpr unsigned kMethods=5;
#ifndef MUTANT_ACH_SLOT_PROGRESS
constexpr unsigned slotOf(Method m){return m==Method::SetAchievement?7:m==Method::SetStatInt?4:m==Method::SetStatFloat?3:m==Method::Progress?13:10;}
#else
constexpr unsigned slotOf(Method m){return m==Method::SetAchievement?7:m==Method::SetStatInt?3:m==Method::SetStatFloat?4:m==Method::Progress?13:10;}
#endif
constexpr uint64_t slotOffset(Method m){return uint64_t(slotOf(m))*8;}
const char* name(Method);
constexpr uint64_t kVersionStringRva=0x3BA7220;   // the string in ds.exe
// The game's thunks, checked by their bytes (the pins; Stranded Together's byte tables, their VA - 0x140000000).
const codepins::Table& pins();
std::vector<int16_t> signature(const std::string& hexWithWildcards);   // "40 53 ?? 48" -> {0x40,0x53,-1,0x48}; empty on a bad token

// ---------------------------------------------------------------- names and lines
// A name read from the caller, made printable (control and non-ASCII bytes '?', cut at cap-1); empty or unread: "<unreadable>".
std::string sanitize(const char* in,size_t n);
constexpr uint32_t kAchLinesMax=256,kProgressLinesMax=64,kStoreLogged=8,kStatNames=96;
std::string achievementLine(const std::string& name,bool blocked,const std::string& why);
std::string statLine(const std::string& name,bool isFloat,double value,bool blocked,const std::string& why);
std::string progressLine(const std::string& name,uint32_t cur,uint32_t max,bool blocked,const std::string& why);
std::string storeLine(unsigned nth,bool blocked,const std::string& why);

// ---------------------------------------------------------------- the hook
struct Counts {uint32_t achievements=0,stats=0,progress=0,store=0,blocked=0;};
class Hook {
public:
    enum class State:uint8_t {Off,Waiting,Installed,Failed};
    // What the hook needs from the game and the process; the runtime gives the real ones, the tests their own.
    struct Env {
        std::function<bool(uint64_t,void*,size_t)> read;        // guarded read of any address
        // The ISteamUserStats012 object, 0 until Steam is ready; why says what is missing for the log (a failure sets `fatal`).
        std::function<uint64_t(std::string& why,bool& fatal)> userStats;
        std::function<bool(uint64_t)> isCode;                     // the address is code of a loaded module
        std::function<std::string()> pinsFailure;                 // "" when ds.exe's thunks are the pinned bytes, else the first difference
        mod::ImageBase imageBase={};                                     // ds.exe's base (the version string is read from it)
        codepatch::Memory* memory=nullptr;hotload::PatchTable* table=nullptr;   // null: the process's
    };
    explicit Hook(Guard& g):guard_(g){}
    // Once the game is running: decides nothing, only arms (Waiting).
    void arm();
    // Game thread, a few times a second until Installed/Failed (a no-op after, apart from the periodic count line).
    State step(const Env&,uint64_t now);
    State state() const {return state_.load(std::memory_order_acquire);}
    Counts counts() const;
    // The lines the detours (any thread) and the steps have to say; the runtime writes them to the mod log.
    std::vector<std::string> take();
    // Puts the vtable back (shutdown, or a test). The patch table's restoreAll does the same for the process.
    bool restore(std::string& why);
    // The detours' view of the guard and of this hook: one hook per process.
    static Hook* current();
    std::string status() const;   // one line for the status document
    // The detours, public for the test that calls them through the vtable.
    static bool detSetAchievement(void* self,const char* name);
    static bool detSetStatInt(void* self,const char* name,int32_t value);
    static bool detSetStatFloat(void* self,const char* name,float value);
    static bool detProgress(void* self,const char* name,uint32_t cur,uint32_t max);
    static bool detStore(void* self);
    using FnAch=bool(*)(void*,const char*);using FnStatI=bool(*)(void*,const char*,int32_t);using FnStatF=bool(*)(void*,const char*,float);
    using FnProgress=bool(*)(void*,const char*,uint32_t,uint32_t);using FnStore=bool(*)(void*);
private:
    void fail(const std::string& why);
    void say(std::string line);
    std::string nameOf(const char* p);
    Guard& guard_;std::atomic<State> state_{State::Off};
    std::mutex lock_;std::deque<std::string> lines_;std::vector<std::string> names_;
    std::atomic<uint32_t> ach_{0},stat_{0},prog_{0},store_{0},blocked_{0};
    std::function<bool(uint64_t,void*,size_t)> read_;
    uint64_t vtable_=0,firstMs_=0,lastCountsMs_=0,nextMs_=0;uint32_t lastSum_=0;
    FnAch oAch_=nullptr;FnStatI oStatI_=nullptr;FnStatF oStatF_=nullptr;FnProgress oProg_=nullptr;FnStore oStore_=nullptr;
    std::unique_ptr<codepatch::Group> group_;
    friend struct HookAccess;
};
#ifdef _WIN32
// The real lookup (steam_api64.dll), for Env::userStats.
uint64_t nativeUserStats(std::string& why,bool& fatal);
#endif
}
