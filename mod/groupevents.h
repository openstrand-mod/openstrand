#pragma once
// What happens to the world's enemies, in group play (opt-in `group_enemies`; the server's rule `enemies`;
// ../world/README.md, "What happens to the world's enemies"). Each game runs its own MULEs; what is shared is who is
// down and which camp is alarmed, as two-player play shares it (enemies.h: the MULE's locator UUID is the same in
// every game), through the server instead of the partner: an event said once (`…/coop/events`, POST), and the others'
// read every two seconds (GET since the last version). One thread of its own talks to the server (Courier).
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
namespace mod::groupevents {
constexpr uint64_t WaitMinMs=1000,WaitMaxMs=60000,FailWaitMs=10000;
// A structure's level is said under the hash of its online id (52 bits of FNV-1a: the server's keys are integers).
int64_t levelKey(const std::string& online);
constexpr size_t SupplyCounts=12;   // kind `supply` (groupsupply.h): six material and six repair counts in `data`, the server's party
// Kinds `order` and `unit` (grouporders.h) also carry their party, where an order was taken (place, three numbers or
// none), a unit's packed word and conditions (three numbers; story parties may append item, name, flags and type),
// and, as read, how many seconds ago it was said.
struct Event { std::string kind; int64_t key=0, value=0, party=0; std::vector<double> place{}, data{}; int64_t age=0; std::string name{};
    uint64_t stamp=0;bool own=false;uint64_t serial=0;   // server revision, acknowledgement, sender's hold sequence
    int64_t number=0;std::string category{};            // caseready: the order's displayed number and category (mod/ordernames.h)
    std::string byName{};                                 // caseready: the announcing player's name, as the server knows him
    bool leader=false;                                    // fact (storyfacts.h): the server's leader said it last
    int64_t since=0;                                      // orderclaim (ordergate.h): the server's place in line of the claim, a stamp
    std::string text{},speaker{};                         // subtitle (subrelay.h): the line and who says it
    int64_t dealt=-1;                                     // bosslife of a gazer (bts.h GazerHp): what this player took of its life altogether, permille; -1: not said
    bool operator==(const Event& o) const {return kind==o.kind&&key==o.key&&value==o.value&&party==o.party&&place==o.place&&data==o.data;} };
struct Answer { bool read=false,on=true,orders=true,full=false,readyRefused=false,finishRefused=false; int64_t you=0; std::string version; uint64_t waitMs=2000; std::vector<Event> events; };
Answer parse(const std::string& body);
std::string body(const Event&);
uint64_t delayAfter(const Answer&,unsigned& failures);
struct Result { int status=0; std::string body; };
class Refusals {
public:
    bool log(const Event&,int status);
private:
    std::set<int64_t> held_;bool finish_=false;
};
class Courier {
public:
    using Get=std::function<Result(const std::string& since)>;
    using Post=std::function<Result(const std::string& body)>;
    Courier(Get,Post,std::function<void(const std::string&)> log);
    ~Courier();
    void send(std::vector<Event>);
    std::vector<Answer> reads();
    uint64_t sent() const {return sent_.load(std::memory_order_relaxed);}
private:
    void run();
    Get get_;Post post_;std::function<void(const std::string&)> log_;std::deque<Event> out_;std::vector<Answer> reads_;
    std::atomic<uint64_t> sent_{0};std::mutex lock_;std::condition_variable wake_;bool stop_=false;std::thread thread_;
};
}
