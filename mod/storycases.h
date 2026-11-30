#pragma once
// Split the cases of main/sub orders already under way here. Pure planner: the glue persists remembered cases
// before removing any copy, then reports successful row writes. The final open row is handed in locally.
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
struct Settings {bool sharing=false,needsOrders=false;std::string lastCase="delivered",deliveredCargo="remove",takeCases="keep";};
class Policy {
public:
    void read(const std::string& body,uint64_t now);
    bool noticeOrders(const Settings&);   // once per session when the server asks for unavailable group orders
    Settings settings(bool own,bool groupOrders,const std::string& last,const std::string& delivered,uint64_t now,const std::string& take="keep") const;
private:
    std::string take_="players",cases_="players",last_="players",delivered_="players";uint64_t at_=0;bool read_=false,ordersTold_=false;
};
struct View {
    bool recordsKnown=true,connected=true,sharing=true,gated=false,event=false,loading=false;
    std::string lastCase="delivered",deliveredCargo="remove",takeCases="keep";
    std::vector<orders::Order> orders;
    std::vector<orders::Unit> units;
    std::vector<cargo::Record> records;
    std::optional<Place> porter;
    std::map<uint64_t,Place> goals;
};
struct Step {
    std::vector<groupevents::Event> say;
    std::vector<orders::Unit> deliver;
    std::vector<uint32_t> remove;
    std::map<uint64_t,unsigned> taking;
    std::map<uint32_t,uint64_t> redundant;   // carried copies removed because another player delivered their unit
    std::vector<orderload::Case> make;
    std::vector<std::string> log;
};
struct Ops {
    std::function<bool(const std::string&)> persist;
    std::function<void(uint32_t)> remove;
    std::function<bool(const orderload::Case&)> make;
    std::function<bool(const orders::Unit&)> deliver;
    std::function<void(const std::string&)> log;
    std::function<void(const std::string&)> info;
};
class Share {
public:
    void hear(const groupevents::Answer&,uint64_t now);
    Step step(const View&,uint64_t now);
    void delivered(uint64_t mission,uint8_t unit);
    bool apply(const Step&,const Ops&);   // persist first; failed writes/remakes are retried on the next look
    // A load changes the local baseline, never the recovery ledger. Older saves learn the currently shared rows
    // again; the final open row is still local. A server epoch change forgets leases, never the recovery ledger.
    void reset();
    std::string dump() const;
    bool load(const std::string&);   // all-or-nothing, bounded, no I/O
    bool made(const cargo::Record& r) const {return made_.count(orders::UnitSync::key(r.mission,r.unit))!=0;}
private:
    struct Hold { groupevents::Event e; uint64_t expires=0,freed=0; };   // freed: when the release was first heard
    std::string epoch_;std::set<std::string> oldEpochs_;
    std::map<uint64_t,Hold> holds_;
    std::map<uint64_t,groupevents::Event> heard_,said_;
    std::map<uint64_t,uint64_t> revisions_;
    std::map<uint64_t,uint16_t> seen_;
    std::set<uint64_t> applied_,carried_,released_,lastTold_,waitingTold_,cargoTold_,active_,made_;
    std::map<uint64_t,uint64_t> settling_,lost_,logged_;
    std::map<uint64_t,orderload::Case> remembered_;
    std::map<uint64_t,uint16_t> orderStates_;
    std::map<uint64_t,uint64_t> takenAt_;
    std::set<uint64_t> porterBefore_,takeBefore_,takeNew_,taken_,takeTold_;
    uint64_t nextSay_=0,serial_=0;
};
}
