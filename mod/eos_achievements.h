#pragma once
// The achievements guard on the Epic Games Store copy (docs/design/epic.md, docs/reference/features/achievements.md).
// The rule is the Steam copy's, unchanged (achievements.h Guard): what is held back, and when, does not depend on the
// store. Only the path differs. The Epic DeathStranding.exe writes achievements and stats to Epic Online Services
// through two imports of EOSSDK-Win64-Shipping.dll, called through its import table on every use:
//   EOS_Achievements_UnlockAchievements   unlocks achievements by name
//   EOS_Stats_IngestStat                  adds to stats, which can unlock achievements on Epic's side
// This module finds those two slots of the game's import table by name (no address of the Steam build is needed) and
// replaces them through the patch table (codepatch.h), as the Steam guard replaces vtable slots. While the guard blocks,
// a call still reaches EOS, with no achievement or stat in it, so the game gets its completion callback as usual and
// nothing is written; otherwise it passes unchanged.
//
// Pure apart from the process (the tests give the memory, the import table and the originals).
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
namespace mod::eosach {
constexpr char kDll[]="EOSSDK-Win64-Shipping.dll";
constexpr char kUnlock[]="EOS_Achievements_UnlockAchievements",kIngest[]="EOS_Stats_IngestStat";

// PE header: e_lfanew, and the import directory's RVA and size (optional header at +0x18, data directory 1).
namespace pe { constexpr uint64_t Lfanew=0x3c,ImportDir=0x18+0x78,ImportDirSize=0x18+0x7c; }

// ---------------------------------------------------------------- the EOS SDK's layouts (eos_achievements_types.h,
// eos_stats_types.h; x64, natural alignment). Only the fields the guard reads or clears.
struct UnlockOptions {int32_t apiVersion;void* userId;const char** achievementIds;uint32_t achievementsCount;};
struct IngestData {int32_t apiVersion;const char* statName;int32_t ingestAmount;};
struct IngestOptions {int32_t apiVersion;void* localUserId;const IngestData* stats;uint32_t statsCount;void* targetUserId;};
static_assert(sizeof(void*)!=8||(offsetof(UnlockOptions,achievementIds)==16&&offsetof(UnlockOptions,achievementsCount)==24),"EOS layout");
static_assert(sizeof(void*)!=8||(offsetof(IngestOptions,stats)==16&&offsetof(IngestOptions,statsCount)==24&&offsetof(IngestData,ingestAmount)==16),"EOS layout");
using FnUnlock=void(*)(void* handle,const UnlockOptions*,void* clientData,void* callback);
using FnIngest=void(*)(void* handle,const IngestOptions*,void* clientData,void* callback);

// ---------------------------------------------------------------- the import table
using Read=std::function<bool(uint64_t,void*,size_t)>;
// The import-table slots of `function` (by name) imported from `dll` (letter case ignored) by the image at `base`.
// 0 when the image does not import it; why says what was unreadable.
uint64_t importSlot(const Read&,uint64_t base,const std::string& dll,const std::string& function,std::string& why);

// ---------------------------------------------------------------- the hook
class Hook {
public:
    enum class State:uint8_t {Off,Waiting,Installed,Failed};
    struct Env {
        Read read;                                 // guarded read of any address
        uint64_t imageBase=0;                      // the game executable's load address
        std::function<bool(uint64_t)> isCode;      // the address is code of a loaded module
        codepatch::Memory* memory=nullptr;hotload::PatchTable* table=nullptr;   // null: the process's
    };
    explicit Hook(achievements::Guard& g):guard_(g){}
    void arm();
    State step(const Env&,uint64_t now);
    State state() const {return state_.load(std::memory_order_acquire);}
    std::vector<std::string> take();
    bool restore(std::string& why);
    std::string status() const;
    static Hook* current();
    static void detUnlock(void* handle,const UnlockOptions*,void* clientData,void* callback);
    static void detIngest(void* handle,const IngestOptions*,void* clientData,void* callback);
    uint32_t achievements() const {return ach_.load();}
    uint32_t stats() const {return stat_.load();}
    uint32_t blocked() const {return blocked_.load();}
    ~Hook();
private:
    void fail(const std::string& why);
    void say(std::string line);
    std::string nameOf(const char* p);
    achievements::Guard& guard_;std::atomic<State> state_{State::Off};
    std::mutex lock_;std::deque<std::string> lines_;
    Read read_;
    std::atomic<uint32_t> ach_{0},stat_{0},blocked_{0};
    FnUnlock oUnlock_=nullptr;FnIngest oIngest_=nullptr;
    std::unique_ptr<codepatch::Group> group_;
};
}
