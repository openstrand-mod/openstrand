#pragma once
// Split the cases of main/sub orders already under way here. Pure planner: the glue persists remembered cases
// before removing any copy. Friends' hand-ins arrive as cases at the destination; only the game delivers rows.
#include "cargo.h"
#include "groupevents.h"
#include "orders.h"
#include "orderload.h"
#include "../world/storycases.h"
#include <optional>
namespace mod::storycases {
using Place=std::array<double,3>;
constexpr uint64_t HeartbeatMs=10000,HoldMs=world::storycases::HoldSeconds*1000,SettleMs=3000;
constexpr uint64_t TakeoverMs=HeartbeatMs+5000;   // a freed case waits this long for another player who carries one to claim it
// The public policy answer is refreshed without opening the server page. Failed/old answers mean players.
constexpr uint64_t PolicyReadMs=groupevents::FailWaitMs,PolicyAgeMs=groupevents::WaitMaxMs;
struct Settings {bool sharing=false,needsOrders=false;std::string finish="each",lastCase="delivered",deliveredCargo="remove",takeCases="keep";bool hostFinish=false,storySave=false;std::string earlyFinish="allow";bool earlyByServer=false;};
class Policy {
public:
    void read(const std::string& body,uint64_t now);
    bool noticeOrders(const Settings&);   // once per session when the server asks for unavailable group orders
    Settings settings(bool own,bool groupOrders,const std::string& last,const std::string& delivered,uint64_t now,const std::string& take="keep",const std::string& finish="each",const std::string& early="allow") const;
private:
    std::string finish_="players",take_="players",early_="players",cases_="players",last_="players",delivered_="players";uint64_t at_=0;bool read_=false,ordersTold_=false;
    bool hostFinish_=false,storySave_=false;
};
struct View {
    uint64_t wall=0;   // milliseconds since 1970 (0: the tests' own clock)
    bool recordsKnown=true,connected=true,sharing=true,gated=false,event=false,loading=false;
    std::string finish="each",lastCase="delivered",deliveredCargo="remove",takeCases="keep";
    std::vector<orders::Order> orders;
    std::vector<orders::Unit> units;
    std::vector<cargo::Record> records;
    std::optional<Place> porter;
    std::map<uint64_t,Place> goals;
    std::set<uint64_t> multipleGoals;
};
struct Step {
    std::vector<groupevents::Event> say;
    std::vector<uint32_t> remove;
    std::map<uint64_t,unsigned> taking;
    std::map<uint32_t,uint64_t> redundant;   // carried copies removed because another player delivered their unit
    std::vector<orderload::Case> make;
    std::set<uint64_t> destination;
    std::map<uint64_t,unsigned> waiting;
    std::vector<std::string> log,info;
};
struct Ops {
    std::function<bool(const std::string&)> persist;
    std::function<void(uint32_t)> remove;
    std::function<bool(const orderload::Case&)> make;
    std::function<void(const std::string&)> log;
    std::function<void(const std::string&)> info;
};
class Share {
public:
    void hear(const groupevents::Answer&,uint64_t now);
    Step step(const View&,uint64_t now);
    bool apply(const Step&,const Ops&);   // persist first; failed writes/remakes are retried on the next look
    // A load changes the local baseline, never the recovery ledger or arrivals. A server epoch change forgets leases.
    void reset();
    std::string dump() const;
    bool load(const std::string&);   // all-or-nothing, bounded, no I/O
    bool made(const cargo::Record& r) const {return made_.count(orders::UnitSync::key(r.mission,r.unit))!=0;}
    // For finishing early (earlyfinish.h): the orders split here now, the cases a friend handed in, and the other players
    // whose announcement for an order is fresh.
    const std::set<uint64_t>& underWay() const {return active_;}
    const std::set<uint64_t>& arrived() const {return arrived_;}
    bool announcementsRefused() const {return readyRefused_;}
    std::set<int64_t> others(uint64_t mission,uint64_t now) const;
private:
    struct Ready {groupevents::Event e;uint64_t expires=0;};
    std::map<std::pair<uint64_t,int64_t>,Ready> ready_;
    std::map<uint64_t,int> readySaid_;std::map<uint64_t,std::pair<unsigned,unsigned>> readyTold_;
    std::map<uint64_t,Place> goals_;std::set<uint64_t> together_;bool readyRefused_=false,refusalTold_=false;
    struct Hold { groupevents::Event e; uint64_t expires=0,freed=0; };   // freed: when the release was first heard
    std::string epoch_;std::set<std::string> oldEpochs_;
    std::map<uint64_t,Hold> holds_;
    std::map<uint64_t,groupevents::Event> heard_,said_;
    std::map<uint64_t,uint64_t> revisions_;
    std::map<uint64_t,uint16_t> seen_;
    std::set<uint64_t> arrived_,carried_,released_,arrivalTold_,unknownTold_,goalTold_,waitingTold_,cargoTold_,active_,made_;
    std::map<uint64_t,uint64_t> settling_,lost_,logged_,missing_;
    std::map<uint64_t,unsigned> waitingCount_;
    std::map<uint64_t,orderload::Case> remembered_;
    std::map<uint64_t,uint16_t> orderStates_;
    std::map<uint64_t,uint64_t> takenAt_;
    std::set<uint64_t> porterBefore_,takeBefore_,takeNew_,taken_,takeTold_,takenGated_;bool porterSeen_=false;
    uint64_t nextSay_=0,serial_=0;
};
}
