#pragma once
// A save never captures a porter who rides along (config key `save_guard`; game_offsets.md, "The save guard"). The game
// captures the player's entity position in a job it submits once per frame (the save system's "kick"); a porter riding
// along as a passenger (passenger.h) is held at the vehicle's seat by the mod, so a save taken then would put him in the
// vehicle's cab (or wherever the seat was) in the file. Every save (the pause menu's, the checkpoints, the autosaves)
// goes through one pending-save holder, its processor and the save system's executor, which prepares the capture job
// and kicks it. The guard:
//   - never delays or edits a request, a task or the processor (some posters drop a request that is not queued by their
//     next step: delaying the processor loses autosaves);
//   - replaces the save system's vtable entry that holds the kick with its own function: while the capture job is
//     prepared and the porter rides (or is being set down), it returns without calling the game's kick, so the save stays
//     queued with its job prepared and the game's own kick submits it a frame later; meanwhile the ride is asked to end
//     (wantsOff: the runtime sets him down beside the vehicle), and once he is off and settled for 2 kick frames the kick
//     runs. A hold lasts at most 3 s per capture (then the save runs unchanged, logged); the post-load quick save is
//     never held (the load flow waits for it);
//   - tells the runtime a save is pending, queued, captured or being written (busy): boarding is refused then.
// The design, the sites and the numbers are from Stranded Together (TrollTaylor/stranded-together @937adbe,
// native/mod/save_guard.cpp and docs/real-partner-body.md section 24.12), re-verified in the RE atlas and the executable.
// The rules are game-free; only nativeApi touches the game (Windows).
#include "discovery.h"
#include "gamelayout.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
namespace mod::saveguard {
// ---- Game layout (build 13300582) ----------------------------------------------------------------------------------
constexpr uint64_t RequestsGlobal=0x7c0d6b0,Kick=0x362db80,KickSlot=0x3f199f0;
constexpr uint64_t HolderOffset=8;                    // [requests global] +8: the pending-save holder M
constexpr uint64_t HolderType=0xc8,HolderReason=0xc0,HolderId=0xc4;   // M: the pending request's type (0xff none), reason, id
constexpr uint64_t SaveQueueCount=0x88,SaveQueue=0x90,SaveJob=0x98,SaveTask=0xa0,SaveInFlight=0xa8;
constexpr uint64_t TaskState=0x0c,TaskKind=0x48;
constexpr uint8_t PostLoadKind=10,NoRequest=0xff,PostLoadReason=0x0f;
constexpr uint32_t PostLoadId=0x43005559;
// ---- Rules -------------------------------------------------------------------------------------------------------------
constexpr unsigned SettleFrames=2;     // kick frames in a row with the porter off the ride and placed before the kick runs
constexpr uint64_t HoldCapMs=3000;     // the longest hold of one capture
enum class Step : uint8_t {Run,Hold,RunCapped};
// What the game's save system says now.
struct Phase {
    bool request=false,postLoadRequest=false;   // a request in the holder (the post-load one apart)
    int head=0;                                 // the queue head's state (0 none, 1 queued, 2 capture prepared, 3 captured, 4 writing, 5.. other)
    bool job=false;                             // a capture job is prepared and not kicked (S+0x98)
    bool inFlight=false;                        // a job is running
    uint64_t task=0;bool taskPostLoad=false;    // the prepared task (S+0xa0) and whether it is the post-load save's
};
// A save is pending, queued, being captured or written: boarding is refused.
bool busy(const Phase&);
// The capture is not run yet (no job in flight, the head not captured): the guard holds it, or will, if the porter rides.
// `done`: the task whose capture was already released or capped.
bool covers(const Phase&,uint64_t done);
// One capture's hold, decided on each kick frame. The runtime says whether the porter rides or is being set down.
class Hold {
public:
    Step decide(uint64_t task,bool postLoad,bool riding,bool placing,uint64_t nowMs);
    bool holding() const {return holding_;}
    bool wantsOff() const {return holding_&&riding_;}   // the ride must end now
    uint64_t doneTask() const {return done_?task_:0;}
    unsigned held() const {return held_;}
    unsigned capped() const {return capped_;}
    unsigned released() const {return released_;}
private:
    uint64_t task_=0,t0_=0;bool done_=false,holding_=false,riding_=false;unsigned settled_=0,held_=0,capped_=0,released_=0;
};
// The runtime's state, published for the kick (the game thread calls both; atomics keep a read from another thread whole).
struct Published {
    std::atomic<bool> riding{false},placing{false},enabled{true};
    std::atomic<bool> wantOff{false};
    std::atomic<uint64_t> doneTask{0};
};
// ---- The guard -----------------------------------------------------------------------------------------------------
struct Api {
    std::function<Phase()> phase;
    std::function<uint64_t()> now;
};
class Guard {
public:
    // The kick frame: true = call the game's kick, false = hold it.
    bool kick(const Phase&,const Published&,uint64_t now);
    const Hold& hold() const {return hold_;}
private:
    Hold hold_;
};
// Windows: the pinned sites and the kick slot replaced. Throws with the first difference. `published` is read by the kick.
Api nativeApi(discovery::Sampler&,Published&);
void uninstall();
bool installed();
}
