#pragma once
// The achievements guard on the Xbox app's copy (docs/design/xbox.md, docs/reference/features/achievements.md).
// The rule is the Steam copy's, unchanged (achievements.h Guard): what is held back, and when, does not depend on the
// store. Only the path differs. The Xbox app's ds.exe (another compile, package 1.4.1961.0) has no Steam stats: its
// TrophySystem worker thread takes each unlock or progress the game queued and writes it to Xbox Live with one call of
// the statically linked Xbox services library, XblAchievementsUpdateAchievementForTitleIdAsync(context, xuid, title id,
// service config id, achievement id, percent complete, async block), then waits (Sleep(1) in a loop) until the async
// block's completion routine sets a done flag; the routine also writes the new percent into the game's trophy table.
// This module replaces that one call (a rel32 call site in the worker) with a call of its own detour:
//   - in ordinary play the detour calls the library as the game would, with the same arguments;
//   - while the guard blocks, the call never reaches the library: the detour sets the worker's done flag and answers
//     E_ABORT at once, which the worker takes as a failed call (it frees its async block itself, as for any call that
//     fails at once, and skips the wait because the flag is set). The completion routine never runs: nothing completes
//     inside the game's call and no lock or thread is waited on (the deadlock the Epic guard once had came from a
//     completion run inside the game's call), and the trophy table keeps the achievement as not unlocked.
//     The worker's 24-byte context for that call is not freed (the completion routine frees it): one per held-back call.
// The places are the Xbox build's own (this module runs only there), each checked by its bytes before anything is
// patched: the call site and the worker's steps the hold relies on (the result test, the async block's release on a
// failed call, the flag wait), the flag's clear before the call and its set in the completion routine reaching the
// same byte, the completion routine given to the block, and the library function's argument checks.
//
// Pure apart from the process (the tests give the memory, the original and the flag).
#include "achievements.h"
#include "codepatch.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
namespace mod::xblach {
// The Xbox build's RVAs (its own, not the pinned build's: nothing here goes through the map).
constexpr uint64_t CallSite=0x26a363f;      // call XblAchievementsUpdateAchievementForTitleIdAsync, in the TrophySystem worker 0x26a3410
constexpr uint64_t Update=0x3b7ff70;        // XblAchievementsUpdateAchievementForTitleIdAsync (checks scid and id, then the internal call)
constexpr uint64_t Protocol=0x26a3624;      // the worker from its argument set-up through the flag wait
constexpr uint64_t FlagClear=0x26a352d;     // mov byte [flag],0 before the call
constexpr uint64_t FlagSet=0x26a392e;       // mov byte [flag],1 in the completion routine
constexpr uint64_t CallbackLea=0x26a358f;   // lea rax,[completion routine], stored in the async block's +0x10
constexpr uint64_t Callback=0x26a38e0;      // the completion routine
constexpr uint64_t WaitCmp1=0x26a3696,WaitCmp2=0x26a36ab;   // the wait's two reads of the flag
constexpr int32_t HeldResult=int32_t(0x80004004);   // E_ABORT: a call that failed at once
using FnUpdate=int32_t(*)(void* context,uint64_t xuid,uint32_t titleId,const char* scid,const char* achievementId,uint32_t percent,void* async);
// The bytes checked before the patch (-1: a displacement, its target checked on its own). The Xbox build's own places
// and bytes, not codepins pins of the pinned build (no Steam counterpart: the Steam copy's worker calls Steam stats).
struct Pin {uint64_t rva;const char* name;std::vector<int16_t> bytes;};
const std::vector<Pin>& pins();
// The address a `c6 05 rel32 imm8` (mov byte [rip+d],imm8), `80 3d rel32 imm8` (cmp byte [rip+d],imm8) or
// `48 8d 05 rel32` (lea rax,[rip+d]) at `at` reaches; 0 when unreadable.
uint64_t ripTarget(const std::function<bool(uint64_t,void*,size_t)>& read,uint64_t at,unsigned relOff,unsigned len);

class Hook {
public:
    enum class State:uint8_t {Off,Waiting,Installed,Failed};
    struct Env {
        std::function<bool(uint64_t,void*,size_t)> read;          // guarded read of any address
        std::function<bool(uint64_t,const void*,size_t)> write;   // a data write (the done flag); null: a plain store
        uint64_t imageBase=0;                                     // the game executable's load address
        FnUpdate original=nullptr;                                // tests: the library function; null: the call's own target
        codepatch::Memory* memory=nullptr;hotload::PatchTable* table=nullptr;codepatch::Arena* arena=nullptr;   // null: the process's
    };
    explicit Hook(achievements::Guard& g):guard_(g){}
    ~Hook();
    void arm();
    State step(const Env&,uint64_t now);
    State state() const {return state_.load(std::memory_order_acquire);}
    std::vector<std::string> take();
    bool restore(std::string& why);
    std::string status() const;
    static Hook* current();
    static int32_t detUpdate(void* context,uint64_t xuid,uint32_t titleId,const char* scid,const char* achievementId,uint32_t percent,void* async);
    uint32_t calls() const {return calls_.load();}
    uint32_t blocked() const {return blocked_.load();}
private:
    void fail(const std::string& why);
    void say(std::string line);
    std::string nameOf(const char* p);
    achievements::Guard& guard_;std::atomic<State> state_{State::Off};
    std::mutex lock_;std::deque<std::string> lines_;
    std::function<bool(uint64_t,void*,size_t)> read_;std::function<bool(uint64_t,const void*,size_t)> write_;
    std::atomic<uint32_t> calls_{0},blocked_{0};
    FnUpdate original_=nullptr;uint64_t flag_=0;
    std::unique_ptr<codepatch::Group> group_;
};
}
