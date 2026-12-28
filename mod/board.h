#pragma once
// Read-only delivery summaries and a worker that exchanges only the latest snapshot with the private server.
#include "discovery.h"
#include "orders.h"
#include "fast_timers.h"
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>
namespace mod::board {
constexpr uint64_t WaitMs=10000;
// No snapshot when the mission table cannot be read: a load must not look like all orders ended.
std::optional<std::string> read(const discovery::Sampler&,mod::ImageBase base);
std::optional<std::string> read(const discovery::Sampler&,const orders::Table&);   // a table already read (orders::Snapshot)
std::vector<std::string> lines(const std::string& response);
// The orders others are on, once each, for a list that knows the orders' names: who is on it, and whether this player is too.
struct Order { uint64_t mission=0;int64_t number=-1,cargo=-1;bool premium=false,mine=false;std::vector<std::string> who; };
std::vector<Order> orders(const std::string& response);   // none from an answer that is no such; never throws
class Changes {
    std::string acknowledged_;uint64_t next_=0;bool attempted_=false;
public:
    bool due(const std::string& snapshot,uint64_t now) const;
    void attempted(uint64_t now){attempted_=true;next_=now+mod::activeTimers().boardWaitMs;}
    void forget(){acknowledged_.clear();}
    void accepted(const std::string& snapshot){acknowledged_=snapshot;}
};
struct Result {int status=0;std::string body;};
class Link {
public:
    using Get=std::function<Result()>;using Post=std::function<Result(const std::string&)>;
    Link(Get,Post);~Link();
    void publish(std::string snapshot);
    std::vector<std::string> picture();
    std::vector<Order> underWay();
private:
    void run();
    Get get_;Post post_;std::mutex mutex_;std::condition_variable wake_;bool stop_=false;
    std::optional<std::string> pending_;std::vector<std::string> lines_{"Delivery board: waiting for the server."};std::vector<Order> orders_;std::thread thread_;
};
}
