#pragma once
// Who may start and complete a story order in a shared story (docs/reference/features/order-gate.md; config `order_gate`,
// `order_gate_apply`). Every player's game runs its own mission system, so two games can complete the same main order, or a game's
// mission graph can start the next order before the group got there. The server decides who leads an order: the first player
// whose game takes a main or sub order (a start or a completion) claims it through the server (event kind `orderclaim`,
// world/orderflags.h); the others' games leave that order's start and success to the holder and take its outcome from the group
// (the story fact mirror, storyfacts.h; the group's orders, grouporders.h). No host is needed: any player may be the holder, a
// holder who goes quiet loses the order after the lease (ClaimKeepSeconds), and the next game that takes the order claims it.
// A game's own calls (a start or success the mod makes for the group) pass.
//
// After a followed story cutscene (cutfollow.h) the game's own mission graph can run ahead of the group's story: a wide lock then
// holds every story order's start and success for a while (Wide). It is the follower's lock only, it lasts `order_gate_wide_s`
// seconds from the cutscene's end (kept longer while the fact mirror still has differences to apply, and shorter never), and a next
// followed cutscene suspends it while it plays.
//
// The game's order start (0x1433B80A0) and success (0x1433B82D0) are detoured only with `order_gate_apply`; without it the rules run
// on what the order table shows, say the claims and log what they would have refused. The order start and success addresses, the
// guest lock that refuses a guest's main-order completions and starts, and the wide lock after a followed cutscene come from
// Stranded Together (TrollTaylor/stranded-together@937adbe, native/mod/story_lock.cpp, cut_diff.cpp, story_rules.hpp "guest lock"),
// checked against this build; the holder, the claims and the wide lock's rules for many players are ours (CREDITS.md).
//
// Pure apart from the hooks at the end (Windows, after verify): the hooks only look at a published view and push refusals to a ring.
#include "codepins.h"
#include "discovery.h"
#include "gamelayout.h"
#include "groupevents.h"
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
namespace mod::ordergate {
// ---- The call and the verdict -------------------------------------------------------------------------------------------------
enum class Call:uint8_t {Start=1,Success=2};
enum class Kind:uint8_t {None,Main,Sub};
// The order's kind from its resource category (orders::Order::detail: 0 main, 1 sub; anything else, or unread, is no story order).
inline Kind kindOf(int detail){return detail==0?Kind::Main:detail==1?Kind::Sub:Kind::None;}
enum class Why:uint8_t {Own,Off,NotStory,Free,Mine,Held,Wide};
const char* whyText(Why);
struct Input {
    Call call=Call::Success;Kind kind=Kind::None;
    bool own=false;          // the mod's own call for the group (Bypass)
    bool sharing=false;      // shared story is on here
    bool wide=false;         // the wide lock is on
    int64_t holder=0,me=0;   // the party that holds the order's claim now (0 nobody), and this game's party
};
struct Verdict {bool allow=true;Why why=Why::Off;};
Verdict decide(const Input&);

// ---- The claims -------------------------------------------------------------------------------------------------------------
// The server's claims on story orders as this game heard them (event kind `orderclaim`). The holder is worked out with the
// server's own function (world/orderflags.h holder) over what was heard, the age said at each read counted on.
class Claims {
public:
    void hear(const groupevents::Event&,double nowMs);
    int64_t holder(uint64_t mission,double nowMs) const;        // the party that holds it, 0 nobody
    std::string holderName(uint64_t mission,double nowMs) const;
    std::map<uint64_t,int64_t> holders(double nowMs) const;     // every held order
    size_t size() const;
    void forget(){m_.clear();}
private:
    struct E {int64_t since=0;double heardAt=0;bool hold=false;std::string name;};
    std::map<uint64_t,std::map<int64_t,E>> m_;
};
constexpr double RenewMs=10000;   // a held claim is said again this often (the lease is world::orderflags::ClaimKeepSeconds)
groupevents::Event claimEvent(uint64_t mission,bool hold);
// What this game says about the story orders it takes. An order in progress here that nobody else holds is claimed at once and
// every RenewMs while it is in progress; one that another player holds is left to him (logged once); an order that left the
// progress list (completed, given up) is let go once. Pure: the glue gives the orders as they are and the claims as heard.
class Holder {
public:
    struct Step {std::vector<groupevents::Event> say;std::vector<std::string> log;};
    Step step(const std::set<uint64_t>& inProgress,const Claims&,int64_t me,double nowMs);
    size_t holding() const {return mine_.size();}
    void newWorld(){mine_.clear();left_.clear();}
private:
    std::map<uint64_t,double> mine_;std::set<uint64_t> left_;
};

// ---- The wide lock ------------------------------------------------------------------------------------------------------------
constexpr int WideSecondsDefault=30,WideSecondsMax=300;
constexpr double WideSettleMs=5000;
class Wide {
public:
    void configure(int seconds);                 // 0 off
    void reset();                                // a new world: no active lock and no counts of the old one
    void followedEnded(double nowMs);            // a followed story cutscene ended: the lock opens (again) for `seconds`
    // Every tick. cutPlaying: a followed cutscene plays now (the lock waits). pending: the fact mirror has differences it applies
    // (the lock stays at least WideSettleMs more, never longer than WideSecondsMax from its opening).
    void step(double nowMs,bool cutPlaying,bool pending);
    bool on(double nowMs) const {return active_&&nowMs<until_;}
    double until() const {return active_?until_:0;}
    double leftMs(double nowMs) const {return on(nowMs)?until_-nowMs:0;}
    int seconds() const {return seconds_;}
    unsigned opened() const {return opened_;}
    unsigned extended() const {return extended_;}
    unsigned suspended() const {return suspended_;}
private:
    int seconds_=WideSecondsDefault;bool active_=false;double until_=0,openedAt_=0;unsigned opened_=0,extended_=0,suspended_=0;
};

// ---- Repeating a refused call --------------------------------------------------------------------------------------------------
// A refused start or success is not asked again by the game: its mission graph asked once and went on. When the order is free
// later (its holder finished it or went quiet, or the wide lock ended) and this game's own order is still where the call left it,
// the mod repeats the follower's own call with the arguments the game gave, so that a refusal never strands a player. A call is
// dropped when the order moved on without it (the group completed it here, a give-up, a load), and given up after RetryTries
// tries. Pure: the glue gives the orders as they are and does the call.
enum class Local:uint8_t {Unknown,Available,Progress,Other};   // an order of this game's table: not in it, not started, under way, anything else
constexpr double RetryFreeMs=4000,RetryEveryMs=10000,RetryForgetMs=600000;
constexpr unsigned RetryTries=3;
constexpr size_t RetryMost=32;
struct Refusal;
class Retry {
public:
    struct Again {Call call=Call::Success;uint64_t mission=0;uint8_t a=0,b=0;unsigned attempt=0;};
    struct Step {std::vector<Again> repeat;std::vector<std::string> log;};
    void refused(const Refusal&,double nowMs);
    // `holders` the claims as heard, `me` this game's party, `wide` the wide lock is on, `settled` the group's changes have all been
    // applied here (the fact mirror has nothing pending), `local` the orders of this game by id.
    Step step(double nowMs,const std::map<uint64_t,int64_t>& holders,int64_t me,bool wide,bool settled,const std::map<uint64_t,Local>& local);
    size_t pending() const {return m_.size();}
    unsigned repeated() const {return repeated_;}
    unsigned dropped() const {return dropped_;}
    unsigned gaveUp() const {return gaveUp_;}
    void newWorld(){m_.clear();}
private:
    struct P {Again what;double at=0,freeSince=-1,last=-1e18;unsigned tries=0;};
    std::map<std::pair<uint64_t,int>,P> m_;
    unsigned repeated_=0,dropped_=0,gaveUp_=0;
};

// ---- What the hooks look at ----------------------------------------------------------------------------------------------------
// The glue publishes a view once a tick (the order kinds, the held orders, this game's party, the sharing flag); the hooks, on the
// game's threads, read it and decide. Bypass marks the mod's own calls (the group's orders applying a start or success, the lab's).
struct View {
    bool sharing=false;int64_t me=0;
    std::map<uint64_t,Kind> kinds;            // the orders of the mission list that are main or sub
    std::map<uint64_t,int64_t> holders;       // order -> the party that holds it now
};
void publish(std::shared_ptr<const View>);
// The world this game was in is over (a load, the title): hooks must not read its orders, claims or wide lock. The
// glue also stores 0 in setWide; publish an empty view so a check on another thread cannot see the old world.
void clearView();
void setWide(double untilMs);                 // 0 ends it; the clock is mod::nowMs()
inline int& bypassHere(){thread_local int n=0;return n;}   // inline: callers that link no ordergate.cpp (orders.cpp) can still mark their calls
struct Bypass {Bypass(){++bypassHere();}~Bypass(){--bypassHere();}Bypass(const Bypass&)=delete;Bypass& operator=(const Bypass&)=delete;};
// The hook's decision for one call (any thread), counted, and a refusal pushed to the ring for the glue to log.
Verdict check(Call,uint64_t mission,double nowMs,uint8_t a=0,uint8_t b=0);
struct Refusal {uint64_t mission=0;Call call=Call::Success;Why why=Why::Held;int64_t holder=0;Kind kind=Kind::None;double at=0;uint8_t a=0,b=0;};   // a, b: the game's own two flags of the call
std::vector<Refusal> takeRefusals();
struct Counts {uint64_t checked=0,refused=0,wide=0,held=0,allowedStory=0,own=0,notStory=0;};
Counts counts();
void resetCounts();
struct Status {
    bool on=false,apply=false,installed=false,sharing=false,wideOn=false;
    int wideSeconds=0;double wideLeftMs=0;
    unsigned opened=0,extended=0,suspended=0;size_t holding=0;
    Counts counts;
    bool lead=true;                                  // one player leads each story order (story_lead one); false: nobody is refused
    size_t waiting=0;unsigned repeated=0,dropped=0,gaveUp=0;   // refused calls waiting to be repeated, repeated, dropped, given up
};
std::string statusLine(const Status&);
std::string wideOpenedLine(int seconds,const char* cutscene,bool detoursInstalled,bool sharing,bool lead=true);
std::string wideClosedLine(const Wide&,const Counts&);

// ---- The game ------------------------------------------------------------------------------------------------------------------
// Pinned: the order start and the order success (the first five bytes of each are whole instructions that move nothing relative).
constexpr uint64_t StartRva=0x33b80a0,SuccessRva=0x33b82d0;
const codepins::Table& pins();
std::string verify(const discovery::Sampler&);
// The detours (Windows only; elsewhere install throws). Not installed unless verify passed. uninstall puts the game's bytes back.
void install(discovery::Sampler&);
// The game's own call again (the follower's refused one), marked as the mod's own so the gate lets it pass. False when the
// mission system is not readable (or off Windows).
bool repeat(discovery::Sampler&,Call,uint64_t mission,uint8_t a,uint8_t b);
void uninstall();
bool installed();
}
