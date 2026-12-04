#pragma once
// The story orders under way here and what the group says about them: which orders are shared (at least two cases, one goal point),
// where this porter is in relation to their destination (the readiness announcements and the "hand in together" meeting) and
// the server's story rules. The cargo of these orders is kept by the case ledger (caseledger.h); nothing here moves a case.
#include "cargo.h"
#include "groupevents.h"
#include "orders.h"
#include "../world/storycases.h"
#include <optional>
namespace mod::storycases {
using Place=std::array<double,3>;
constexpr uint64_t HeartbeatMs=10000,HoldMs=world::storycases::HoldSeconds*1000;
// The public policy answer is refreshed without opening the server page. Failed/old answers mean players.
constexpr uint64_t PolicyReadMs=groupevents::FailWaitMs,PolicyAgeMs=groupevents::WaitMaxMs;
struct Settings {bool sharing=false,needsOrders=false;std::string finish="each";bool hostFinish=false,storySave=false;std::string earlyFinish="allow";bool earlyByServer=false;};
class Policy {
public:
    void read(const std::string& body,uint64_t now);
    bool noticeOrders(const Settings&);   // once per session when the server asks for unavailable group orders
    Settings settings(bool own,bool groupOrders,uint64_t now,const std::string& finish="each",const std::string& early="allow") const;
private:
    std::string finish_="players",early_="players",cases_="players";uint64_t at_=0;bool read_=false,ordersTold_=false;
    bool hostFinish_=false,storySave_=false;
};
struct View {
    uint64_t wall=0;   // milliseconds since 1970 (0: the tests' own clock)
    bool connected=true,sharing=true,loading=false;
    std::string finish="each";
    std::vector<orders::Order> orders;
    std::vector<orders::Unit> units;
    std::optional<Place> porter;
    std::map<uint64_t,Place> goals;
    std::set<uint64_t> multipleGoals;
};
struct Step {
    std::vector<groupevents::Event> say;
    std::vector<std::string> log,info;
};
class Share {
public:
    void hear(const groupevents::Answer&,uint64_t now);
    Step step(const View&,uint64_t now);
    // A load changes the local baseline. A server epoch change forgets the other players' announcements.
    void reset();
    // For finishing early (earlyfinish.h): the orders shared here now, and the other players whose announcement for an order is fresh.
    const std::set<uint64_t>& underWay() const {return active_;}
    bool announcementsRefused() const {return readyRefused_;}
    std::set<int64_t> others(uint64_t mission,uint64_t now) const;
private:
    struct Ready {groupevents::Event e;uint64_t expires=0;};
    std::map<std::pair<uint64_t,int64_t>,Ready> ready_;
    std::map<uint64_t,int> readySaid_;std::map<uint64_t,std::pair<unsigned,unsigned>> readyTold_;
    std::map<uint64_t,Place> goals_;std::set<uint64_t> together_;bool readyRefused_=false,refusalTold_=false;
    std::string epoch_;std::set<std::string> oldEpochs_;
    std::set<uint64_t> active_;
    uint64_t nextSay_=0,serial_=0;
};
}
