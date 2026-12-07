#pragma once
// Socket-free directory protocol, shared by the directory and the server's opt-in publisher.
#include "../common/json.h"
#include "../world/signatures.h"
#include <functional>

namespace directory {
using Headers=std::map<std::string,std::string>;
struct Request {std::string method,target,body;Headers headers;};
struct Reply {int status=200;std::string body="{}",type="application/json";};
struct Endpoint {std::string address,prefix;int port=0;};
bool endpoint(const std::string& url,Endpoint&);
bool ipv4(const std::string&,bool loopback=false);
bool listing(const json::Value&,bool loopback=false);
std::string answerTarget(const json::Value&,const std::string& challenge,const std::string& digest);
std::string answerText(const std::string& challenge,const std::string& digest);
using Probe=std::function<Reply(const Endpoint&,const Request&)>;
constexpr int HeartbeatSeconds=60,ExpirySeconds=180;
// Placement (GET /v1/place): a player asking again within PlaceHoldSeconds gets the same server; the chosen server of a
// region changes only when another one is PlaceMarginPercent points less full (or the chosen one is full or gone).
constexpr int PlaceHoldSeconds=120,PlaceMarginPercent=10;
constexpr size_t PlaceAssignedMax=4096;
// Region groups: servers that publish the same group tag (from a shared secret) in one region link their presence.
std::string groupTag(const std::string& secret);                                    // 16 hex digits, public
std::string pairKey(const std::string& secret,const std::string& a,const std::string& b);   // the link key of two server ids, 48 characters
bool parseQuery(const std::string& target,std::string& path,std::map<std::string,std::string>& params);

class Publisher {
public:
    explicit Publisher(world::identity::Keys keys):keys_(std::move(keys)){}
    Request heartbeat(const json::Value&,const std::string& instance,int64_t now);
    Reply answer(const Request&) const;
private:
    world::identity::Keys keys_;mutable std::mutex lock_;std::string body_;
};
class Directory {
public:
    explicit Directory(bool loopback=false):instance_(world::identity::newNonce()),loopback_(loopback){}
    Reply handle(const Request&,const std::string& peer,int64_t now,const Probe&);
private:
    struct Entry {json::Value value;std::string key;int64_t seen=0;int reserved=0;};
    struct Assigned {std::string server;int64_t at=0;};
    Reply place(const std::map<std::string,std::string>& query,const std::string& peer,int64_t now);
    std::string instance_;bool loopback_;std::mutex lock_;world::identity::Checker signatures_;
    std::map<std::string,Entry> entries_;
    // Keep failed probes rate limited too. Bounded, removed after the replay window.
    std::map<std::string,int64_t> attempts_;
    // Placement state: the server last chosen for a (region, preset, version) question, and the server a peer was given.
    std::map<std::string,std::string> chosen_;std::map<std::string,Assigned> assigned_;
};
}
