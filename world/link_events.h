#pragma once
// Opt-in world events between directly linked servers. This wire format is independent of the game and relay
// envelopes. Only a server's own events travel; receiving one never creates a local player or a local event.
#include "../common/json.h"
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
namespace world {
class World;
struct LinkConfig;
using EventKey=std::tuple<std::string,int64_t,int64_t>;
using EventFilter=std::set<std::string>;   // empty: none; an explicit set of known kinds otherwise
EventFilter parseEventFilter(const std::string&); // all, none, or comma-separated known kinds; throws on mistakes
int64_t linkedEventKeep(const std::string& kind);
int64_t linkedLevelKey(const std::string& onlineId);
constexpr size_t LinkEventPage=250,LinkEventMax=20000,LinkEventBytes=1024*1024,LinkEventPeers=16;
struct LinkEvent {
    std::string by,revision,object,objectServer;int64_t value=0,age=0;
    json::Value place,data;
    int64_t at=0;uint64_t stamp=0; // receiving server's clock and cursor; never sent
};
// Fetch receives an HTTP request body and returns the response body (only HTTP 200 counts).
class EventPuller {
public:
    using Fetch=std::function<bool(const std::string&,std::string&)>;
    EventPuller(World&,const LinkConfig&,Fetch);
    bool poll(int64_t now);
    const std::string& why() const {return why_;}
private:
    World& world_;std::string name_,peer_,why_;EventFilter filter_;int64_t lease_;Fetch fetch_;
    std::shared_ptr<const LinkConfig> config_;
};
}
