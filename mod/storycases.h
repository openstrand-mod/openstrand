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
struct Settings {bool sharing=false,needsOrders=false;std::string finish="each";bool hostFinish=false,storySave=false;std::string earlyFinish="allow";bool earlyByServer=false;std::string lead="each";};   // lead: each | one (story_lead: whether one player leads each story order)
class Policy {
public:
    void read(const std::string& body,uint64_t now);
    bool noticeOrders(const Settings&);   // once per session when the server asks for unavailable group orders
    Settings settings(bool own,bool groupOrders,uint64_t now,const std::string& finish="each",const std::string& early="allow",const std::string& lead="each") const;
    uint64_t readAt() const {return read_?at_:0;}   // when the last good answer was read (0: none)
private:
    std::string finish_="players",early_="players",cases_="players",lead_="players";uint64_t at_=0;bool read_=false,ordersTold_=false;
    bool hostFinish_=false,storySave_=false;
};
// An order's displayed number, category and localized name (mod/ordernames.h): the story document and the readiness
// announcements report it, so a server's document has the same text without reading a game.
struct OrderText {uint32_t number=0;int category=-1;std::string name;};
struct View {
    uint64_t wall=0;   // milliseconds since 1970 (0: the tests' own clock)
    bool connected=true,sharing=true,loading=false;
    std::string finish="each";
    std::vector<orders::Order> orders;
    std::vector<orders::Unit> units;
    std::optional<Place> porter;
    std::map<uint64_t,Place> goals;
    std::set<uint64_t> multipleGoals;
    std::map<uint64_t,OrderText> texts;   // by mission id (the order reader; empty until it finds one)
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
    // The story orders in progress here while the story's orders are shared, whatever their cargo: the rules about splitting cases
    // and one goal point do not concern an order's countdown (mod_runtime_timers.cpp).
    const std::set<uint64_t>& timed() const {return timed_;}
    bool announcementsRefused() const {return readyRefused_;}
    std::set<int64_t> others(uint64_t mission,uint64_t now) const;
    // For the group story state (../world/storystate.h): the announcements heard and not expired (said: when the sender said it,
    // on this clock), what this game says per order (1 under way, 2 at the destination), and the orders whose meeting latched.
    struct Heard {uint64_t mission=0;int64_t party=0;int value=0;uint64_t said=0;bool own=false;std::string orderName,playerName;};   // orderName: the order's name the sender read, never a player's
    std::vector<Heard> heard(uint64_t now) const;
    const std::map<uint64_t,int>& saying() const {return readySaid_;}
    bool latched(uint64_t mission) const {return together_.count(mission)>0;}
private:
    struct Ready {groupevents::Event e;uint64_t expires=0;};
    std::map<std::pair<uint64_t,int64_t>,Ready> ready_;
    std::map<uint64_t,int> readySaid_;std::map<uint64_t,std::pair<unsigned,unsigned>> readyTold_;
    std::map<uint64_t,Place> goals_;std::set<uint64_t> together_;bool readyRefused_=false,refusalTold_=false;
    std::string epoch_;std::set<std::string> oldEpochs_;
    std::set<uint64_t> active_,timed_;
    uint64_t nextSay_=0,serial_=0;
};
}
