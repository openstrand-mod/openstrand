#pragma once
// Deliveries made together in group play (opt-in `group_together`; the server's rule `together`; README "Deliveries
// made together"; ../world/together.h). When this porter completes a standard order (a delivery or a collection,
// premium or not) while other players were near him, his game says it to the server with who they were: the players
// the broadcast relay showed here within NearMetres of him at some time in the last WindowMs (a rider is next to his
// driver). The server checks that against its own record of places and credits each helper once, with likes from this
// porter in his like history. Every game reads its own credits and tells each one once in the info log ("Delivered
// together with Ann: order no. 414, 3 cases. 3 likes."); the porter is told who was credited.
// Never said: a story order, an order completed by the mod's own request (a party's success, group_orders), one under
// way when the game loaded, one completed with nobody near. Nothing here writes the game: the order record and the
// save are the game's, and the likes reach the helper's game through its own like history (no fake order, no stats).
// Pure but for the order reader and the courier's thread (together.cpp); the glue is mod.cpp tickGroupTogether.
#include "discovery.h"
#include "orders.h"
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
namespace mod::together {
constexpr double NearMetres=30;               // within this of the porter
constexpr uint64_t WindowMs=60000;            // ... at some time in the last minute
constexpr size_t HelpersMax=16;               // what the server takes in one delivery
constexpr int64_t FreshSeconds=300;           // a credit older than this on the first read is not told (it is in the like history)
constexpr uint16_t SuccessState=16;           // the order record's state (+0x2c) after a success (game_offsets.md, "Orders")
constexpr uint32_t PremiumFlag=1u<<9;         // the order record's flags (+0x30): DSMissionInfo_IsPremium (game_offsets.md)
constexpr uint64_t WaitMinMs=2000,WaitMaxMs=60000,FailWaitMs=10000;
using Place=std::array<double,3>;
// What the order record says beside orders.h's read: its flags and the order number shown to the player.
struct Facts { uint32_t flags=0; uint16_t number=0; };
// The records of these missions (the static orders, image+0x7c0aff8 +0x108): flags at +0x30, the resource's number at +0x40.
std::map<uint64_t,Facts> readFacts(const discovery::Sampler&,mod::ImageBase base,const std::set<uint64_t>& missions);
std::map<uint64_t,Facts> readFacts(const discovery::Sampler&,const orders::Table&,const std::set<uint64_t>& missions);   // a table already read (orders::Snapshot)
// Another player as shown here: his relay id, name and place in the core's axes (x, y up, z), like this porter's.
struct Near { uint64_t id=0; std::string name; Place at{}; };
// One delivery to say. `place`: where this porter stood, in the game's axes (x, y on the ground, z up; the server's).
struct Delivery { uint64_t order=0; uint16_t number=0; int cases=0; bool premium=false; Place place{}; std::vector<uint64_t> helpers; std::vector<std::string> names; };
struct Step { std::vector<Delivery> deliveries; std::vector<std::string> log; };
class Watch {
public:
    // One look: the orders and unit rows as read (orders.h), the facts of the orders under way, where this porter is
    // (core axes; none when unknown) and the others shown here. The first look after construction or reset() learns.
    Step step(uint64_t nowMs,const std::vector<orders::Order>&,const std::vector<orders::Unit>&,const std::map<uint64_t,Facts>&,
              const std::optional<Place>& porter,const std::vector<Near>& others);
    // The mod completed this order here by request (a party's success): not this porter's delivery.
    void skip(uint64_t mission){skip_.insert(mission);}
    void reset(){primed_=false;seen_.clear();runs_.clear();skip_.clear();near_.clear();}
    std::set<uint64_t> underWay() const {std::set<uint64_t> out;for(auto& r:runs_)out.insert(r.first);return out;}
    size_t near() const {return near_.size();}
private:
    struct Run { int cases=0; Facts facts; };
    struct Seen { uint64_t at=0; std::string name; };
    bool primed_=false; std::map<uint64_t,orders::Order> seen_; std::map<uint64_t,Run> runs_; std::set<uint64_t> skip_;
    std::map<uint64_t,Seen> near_;   // relay id -> when he was last near this porter, and his name
};
// What the server says (../world/together.h): this player's credits, and its answer to a delivery said.
struct Credit { std::string id,from; int64_t order=0,number=0,cases=0,likes=0,age=0; bool premium=false; std::vector<std::string> with; };
struct Read { bool read=false,on=true,known=true,full=false; std::string version; uint64_t waitMs=5000; std::vector<Credit> credits; };
Read parseRead(const std::string&);
struct Said { int status=0; std::vector<std::pair<uint64_t,std::string>> credited; size_t refused=0; std::string message; };
Said parseSaid(int status,const std::string&);
std::string body(const Delivery&,uint64_t me);   // the POST body (`me`: this game's relay id)
// The info log's lines.
std::u16string creditLine(const Credit&);                        // to a helper
std::u16string deliveredLine(const std::vector<std::string>& names);   // to the porter: who was credited
// Each credit told once; on the first read only those younger than FreshSeconds.
class Told {
public:
    std::vector<Credit> take(const Read&);
    size_t told() const {return told_.size();}
private:
    bool first_=true; std::set<std::string> told_;
};
// One thread talks to the server: the deliveries said (POST) and this player's credits read (GET since a version).
struct Result { int status=0; std::string body; };
class Courier {
public:
    using Get=std::function<Result(const std::string& since)>;
    using Post=std::function<Result(const std::string& body)>;
    Courier(Get,Post,std::function<void(const std::string&)> log);
    ~Courier();
    void send(std::string body);
    std::vector<Read> reads();
    std::vector<Said> said();
private:
    void run();
    Get get_;Post post_;std::function<void(const std::string&)> log_;std::deque<std::string> out_;std::vector<Read> reads_;std::vector<Said> said_;
    std::mutex lock_;std::condition_variable wake_;bool stop_=false;std::thread thread_;
};
}
