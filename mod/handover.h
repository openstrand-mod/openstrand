#pragma once
// Cargo handed to another player in group play (config `group_handover`, opt-in; README "Handing cargo over in group
// play"; the server's side is ../world/handover.h, `…/coop/handover`, rule `cargo`). One key (H): a porter who holds
// cargo offers it to the nearest other player within ReachMetres; that player's key takes it. The server decides each
// step, so the item leaves the giver's load once and enters the taker's once:
//
//   giver: offer -> (the taker accepts) -> the item is taken out of his load (DeleteBaggage on its record) -> released
//   taker: accept -> (released) -> the item is made in his load (CreateAndAddBaggageToPlayer) -> received
//
// The item is out of the giver's load before it is made in the taker's, so a hand-over cut short never leaves two;
// what the server holds as released is made in the taker's game at its next start if his game dropped out. A giver
// whose hand-over went void after he took the item out (he released too late) gets it back in his load.
//
// What may be handed over: the cargo the porter holds in a hand, else the top case of his back, else any case on him;
// ordinary cargo (record kind 7) that belongs to no order, and his own gear (kind 0, Private) of four kinds: a weapon, a
// PCC, a ladder or a climbing anchor (the item's case type, cargo.h), carried in a cargo slot that is not a hand (the
// back, an arm, the waist or a carrier; a hand may be using it, and with the carrier chain not readable it is not known
// where it is). An order's case stays with its porter: the order is in his save, not the taker's (the game's own way to
// have another porter deliver it is lost cargo: set it down). Other gear stays too (game_offsets.md, "Handing equipment
// over"): boots, suits and the like are worn, an item's or equipment's use is not known to survive the remake.
//
// Game-free here: which item, whom, the messages, the answers and reads, and the Desk that turns them into what the
// game must do. mod.cpp runs it on the game thread with the game's calls (or the fake world's).
#include "cargo.h"
#include "carry_visual.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>
namespace mod::handover {
constexpr unsigned Key=0x48;                 // H: free in the supported build's recorded default bindings
constexpr double ReachMetres=4;              // the nearest other player this near is offered the cargo (server: 10 m)
constexpr double ShowMetres=8;               // an offer to anyone is shown to a player this near its place
constexpr uint64_t RemoveWaitMs=5000,GiveWaitMs=8000,AskAgainMs=3000;
// --- Which item.
struct Choice { uint32_t hash=0,index=0; const char* refused=nullptr; bool gear=false; };   // refused: why nothing is offered
// The gear that may be handed over: a weapon, a PCC, a ladder, a climbing anchor (cargo.h case types).
bool equipment(uint8_t caseType);
// carried: the porter's load as carry_visual reads it (nullopt: not readable); records: the manager's records (the
// case type read for his Private ones, else they stay).
Choice choose(const std::optional<std::vector<carry::Item>>& carried,const std::vector<cargo::Record>& records);
// --- Whom.
struct Near { uint64_t id=0; std::array<double,3> at{}; bool shown=false; std::string name;
              std::optional<unsigned> cases=std::nullopt; };   // game axes (z up); cases only when a complete count is known
std::optional<Near> nearest(const std::array<double,3>& here,const std::vector<Near>&,double range=ReachMetres);
// --- The messages and answers.
enum class Op:uint8_t{Offer,Accept,Withdraw,Released,Cannot,Received};
const char* opName(Op);
// dest: "" a hand-over; "vehicle" or "cart" a load onto the owner's (`to`) vehicle (vehicleload.h), onto: the carrier it goes on.
struct Say { Op op=Op::Offer; std::string id,ref,dest; uint64_t to=0,me=0; uint32_t hash=0,onto=0; std::array<double,3> at{}; int64_t area=0; };
std::string body(const Say&);
std::string hex(uint64_t);
struct Entry { std::string id,state,from,taker,ref,dest; uint32_t hash=0,onto=0; uint64_t to=0; std::array<double,3> at{}; int64_t area=0; };
struct Answer { bool read=false,on=true; uint64_t waitMs=2000; std::vector<Entry> mine,forme; };
Answer parse(const std::string& body);
struct Reply { Say say; int status=0; std::string id,state; };   // a step's answer: 0 when the server was not reached
Reply reply(const Say&,int status,const std::string& body);
// --- What the game must do (game thread).
struct Act { enum Kind:uint8_t{Remove,Give,Drop} kind=Remove; uint32_t hash=0,index=0; std::string id; };
// Remove: DeleteBaggage(index) of the offered record. Give: CreateAndAddBaggageToPlayer(hash). Drop: CreateBaggage(hash)
// at the porter's feet, once, when a Give made nothing (the porter picks it up).
struct Step { std::vector<Say> say; std::vector<Act> act; std::vector<std::u16string> lines; std::vector<std::string> log; };
// The next key action, without changing the Desk. press() reselects from its current inputs.
enum class KeyAction:uint8_t {Offer,Accept,Withdraw,Waiting,NoCargo,NoTarget};
struct Selection {KeyAction action=KeyAction::NoCargo;std::string key,name;};
class Desk {
public:
    Desk(uint64_t me,std::string refBase):me_(me),refBase_(std::move(refBase)){}
    // The key: take an offer shown here, else withdraw this porter's open offer, else offer `choice` to `target`.
    Step press(const Choice& choice,const std::optional<Near>& target,const std::array<double,3>& here,int64_t area,uint64_t now);
    Selection selection(const Choice&,const std::optional<Near>& target) const;
    void answered(const Reply&,uint64_t now);
    void read(const Answer&,uint64_t now);
    // Each game-thread step: the records (to follow the offered item and the one given), where the porter is.
    Step step(const std::vector<cargo::Record>& records,const std::array<double,3>& here,int64_t area,uint64_t now);
    bool busy() const;   // something under way (read quickly)
    bool keyBusy() const;   // the key has a hand-over to do: an offer told to this porter (taken), or his own open one (taken back)
    struct Counts { unsigned offered=0,handed=0,kept=0,taken=0,received=0,restored=0,refused=0,dropped=0; };
    const Counts& counts() const {return counts_;}
    std::string describe() const;   // one line per hand-over under way (status)
private:
    enum class Phase:uint8_t{Asking,Open,Withdrawing,Removing,Removed,Releasing,Cannot,Restore,Done,
                             Shown,Accepting,Accepted,Giving,Dropping,Receiving,Stuck};
    struct Out { std::string ref,id,taker; uint32_t hash=0,index=0; uint64_t to=0,since=0,sentAt=0; Phase phase=Phase::Asking; bool removed=false,adopted=false,gear=false; };
    struct In { std::string id,from; uint32_t hash=0; uint64_t to=0,since=0,sentAt=0; std::array<double,3> at{}; int64_t area=0; Phase phase=Phase::Shown;
                std::set<uint32_t> before; bool told=false; };
    Step pending_;   // what answers and reads decided, handed out with the next step
    std::vector<std::pair<Say,uint64_t>> retry_;   // steps the server was not reached for, said again at that time
    Step take(){Step s;std::swap(s,pending_);return s;}
    uint64_t me_;std::string refBase_;uint64_t serial_=0;
    std::map<std::string,Out> out_;   // by ref
    std::map<std::string,In> in_;     // by id
    std::array<double,3> here_{};int64_t area_=0;Counts counts_;
    Out* outById(const std::string& id);
    void line(const std::u16string& t){pending_.lines.push_back(t);}
    void note(const std::string& t){pending_.log.push_back(t);}
    void send(Say s){pending_.say.push_back(std::move(s));}
};
// --- The one thread that talks to the server: steps in order, then a read at the server's pace (or at once after a
// step). The game thread never waits.
struct Result { int status=0; std::string body; };
class Courier {
public:
    using Get=std::function<Result()>;
    using Post=std::function<Result(const std::string& body)>;
    Courier(Get,Post);
    ~Courier();
    void send(std::vector<Say>);
    std::vector<Reply> replies();
    std::vector<Answer> reads();
    void quick(bool on){quick_.store(on,std::memory_order_relaxed);}   // read at least every AskAgainMs / 500 ms
    uint64_t sent() const {return sent_.load(std::memory_order_relaxed);}
private:
    void run();
    Get get_;Post post_;
    std::deque<Say> out_;std::vector<Reply> replies_;std::vector<Answer> reads_;
    std::atomic<uint64_t> sent_{0};std::atomic<bool> quick_{false};std::mutex lock_;std::condition_variable wake_;bool stop_=false;std::thread thread_;
};
}
