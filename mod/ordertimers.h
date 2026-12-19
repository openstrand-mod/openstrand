#pragma once
// Mission event timers kept in step: the countdowns of the orders (the game's DSMissionEventTimer objects) read from each game, said
// to the others through the server (event kind `timer`), and followed: the player who leads an order is the authority of its timers,
// the others' timers are set to his time and a follower's timer is not left to run out while the authority still has time.
// Layouts and addresses: game_offsets.md, "Mission event timers". The layout, the addresses and the idea of holding a follower's
// end come from Stranded Together (TrollTaylor/stranded-together@937adbe, native/mod/order_timers.cpp, order_rules.hpp), checked
// against this build (CREDITS.md).
//
// No code is patched: the hold is the game's own SetCurTime (vtable +0x28) called once a second to put a follower's elapsed time
// at the authority's, which also keeps it below its limit while the authority has time. The native write is gated: it runs only
// when every pinned function has this build's bytes and the timer's vtable slot is the pinned SetCurTime (verify), and only on a
// follower that has an authority. The read is always safe (guarded reads).
#include "codepins.h"
#include "discovery.h"
#include "groupevents.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace mod::ordertimers {
// The game's timer state (+0x20).
enum State:int {Idle=-1,Running=0,Paused=1,StandBy=2,Ended=3};
// The two timer classes' vtables (18 slots each; the Xbox build keeps them at 0x1445DC2D8 and 0x1445DC380, the same slots, built by
// the same factory on the resource's TimerControlMode +0x40).
constexpr uint64_t Vtable=0x3eb8520,VtableMode1=0x3eb85b0,SetCurSlot=0x28,SetCur=0x33527d0,SetCurMode1=0x3352830;
constexpr uint64_t StartSlot=0x8,StartFn=0x3350e80;   // the scripts' StartMissionEventTimer calls slot +0x8 (0x33c9780)
constexpr uint64_t Timers=0x50,TimersCount=0,TimersList=8;                       // DSMissionSystem +0x50: i32 count, +8 the timer pointers
constexpr uint64_t TRes=0x10,TId=0x1c,TState=0x20,TMission=0x28,TLimit=0x30,TElapsed=0x38,TAsk=0x58,ResDisplay=0x24;
constexpr uint64_t LookupMissionMov=0x33ccdb0+27;   // in the scripts' timer lookup: mov rax,[DSMissionSystem slot] (RIP operand at +3, 7 long;
                                                    // on the Xbox build the same instruction inlined at 0x14399E64B, placed by the map)
constexpr int MaxTimers=64;
// The asked-for change's flag byte ([timer+0x58] points at it): the highest asked-for one wins, so only 0x40 alone keeps a running timer running.
constexpr uint8_t AskPause=0x20,AskStandby=0x10,AskEnd=0x08,AskOther=AskPause|AskStandby|AskEnd;
struct Timer {
    uint32_t mission=0;int32_t id=0;int state=Idle;float limit=0;double elapsed=0;uint8_t ask=0;uint8_t display=0;
    uint64_t address=0;                                  // where it lives in this game (0 for a remote one)
};
// "" when the pinned functions have this build's bytes and the lookup reads the mission system's slot, else why not.
std::string verify(const discovery::Sampler&);
const codepins::Table& pins();
// This game's started timers (state not idle), at most MaxTimers; ok false when the timer list could not be read.
// count: the manager's timer entries (0 when unreadable); unsupported: entries whose vtable is not one of this build's timer
// objects (a diagnostic for a build whose timer class we do not know, distinct from a timer that has not started).
struct Read {bool ok=false;int32_t count=0,unsupported=0;std::vector<Timer> timers;const char* why="";};
Read read(const discovery::Sampler&);
// One exact timer by mission and id (state -1 not started included, which read() leaves out). A lab lookup: it is
// what the Start verb below acts on, never part of the player build's path.
struct Found {bool ok=false;bool unsupported=false;Timer timer;std::string why;};
Found find(const discovery::Sampler&,uint32_t mission,int32_t id);
// ---- the rules (pure) ----
inline bool wouldEnd(int state,uint8_t ask,float limit,double elapsed){return state==Running&&(ask&AskOther)==0&&limit>0.0f&&static_cast<float>(elapsed)>=limit;}
// The timer's elapsed and time left now, when the reading is `ageS` seconds old (a running timer counts on; no limit: left -1).
double elapsedNow(const Timer&,double ageS);
double leftNow(const Timer&,double ageS);
// The key of a timer on the wire: the mission and the id; its low 20 bits are the id (the server checks it). 0 when the mission or id cannot be sent.
int64_t keyOf(uint32_t mission,int32_t id);
// The event for the server: kind timer, value state+1, data {id, limit, elapsed, display}.
groupevents::Event toEvent(const Timer&);
// A timer another player says (a heard event); false when it is not a valid one.
struct Heard {int64_t party=0;Timer timer;double ageS=0;bool ok=false;};
Heard fromEvent(const groupevents::Event&);
// Who leads an order: the grouporders' answer (a party number) or none.
struct Candidate {int64_t party=0;bool leads=false;double elapsed=0;int state=Idle;};
// The authority of one timer among the players that have it: the leader of the order (one candidate leading), else the one whose
// timer has run longest (a running one over any other), ties to the lowest party. 0 when there is none.
int64_t elect(const std::vector<Candidate>&);
// The authority among the players that have one timer. When this game follows a group-order party its own timer is never the
// authority (the party's leader is, and an ahead follower must be brought back, not obeyed); otherwise elect()'s rule (the
// leader, else the longest run). all: every candidate, this game's own included; me: this game's party (0 when unknown).
int64_t authority(bool followsGroupOrder,int64_t me,std::vector<Candidate> all);
// What to do with this game's copy of a timer given the authority's (read ageS ago).
struct Decision {enum Act {None,Set,Hold} act=None;double to=0;const char* why="";};
constexpr double OffS=0.5,NearEndS=2.0,HoldMarginS=0.25;
Decision decide(const Timer& own,const Timer& authority,double ageS,bool led);
// Not more than once per 5 s per timer.
class Limiter {
public:
    bool allow(int64_t key,double nowMs);
    void forget(int64_t key){last_.erase(key);}
private:
    std::map<int64_t,double> last_;
};
constexpr double MinGapMs=5000;
// The game's SetCurTime on a timer of this game: false when the timer's vtable or slot is not the pinned one (or off Windows).
bool setElapsed(const discovery::Sampler&,uint64_t timer,double elapsed);

// ---- the lab's start verb (lab builds only) ----
// "timerstart MISSION TIMER", the stamp last. A lab tool only: it calls the timer's own Start virtual, the function
// the mission graph's StartMissionEventTimer calls, because the game's own script trigger may not run in a fixture.
struct StartAsk {uint32_t mission=0;int32_t id=-1;bool ok=false;};
StartAsk parseStart(const std::string& text,const std::string& stamp);
// Why Start may not be called on this timer now, or "" when it may:
//   state must be StandBy (2) or not started (-1); the request byte must not still ask for stand-by (0x10, which the
//   update's 0x08 > 0x10 > 0x20 > 0x40 priority lets win over Start's 0x40). The flag byte is never written here.
std::string startRefusal(const Timer&);
// Why the Start virtual may not be called on TIMER now, or "": pins(), the pinned timer object, its Start slot and
// startRefusal(). This is the check the verb logs; it makes no call.
std::string startWhy(const discovery::Sampler&,uint64_t timer,const Timer&);
// The game's Start virtual (vtable +0x8) on a timer startWhy() accepted: false when it could not be called (off Windows,
// or the vtable/slot changed between the two checks).
bool start(const discovery::Sampler&,uint64_t timer);
}
