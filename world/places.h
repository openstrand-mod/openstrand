#pragma once
// The places of this server's world that stay (../docs/reference/features/places.md): the homes of players and the hub, each kept as the document
// ../mod/places.h makes of a Strandbox draft. In the world file under `places`.
#include "dirty.h"
#include "world.h"
#include <functional>
#include <map>
#include <mutex>
namespace world {
// All together, one player's under the rule `homes`; a document's bytes and those of all of them.
constexpr size_t PlacesMax=2000,PlaceBytes=48*1024,PlaceBytesMax=24u*1024*1024;constexpr int64_t PlaceEveryMs=5000;
class Places {
public:
    struct Place { std::string id,account,by,name,document;bool hub=false;int64_t version=1,when=0;int64_t region=0;std::array<double,3> at{};
        uint64_t crew=0;std::string last,own; };        // crew: may change it as well (0: nobody else); last: who of them did so last, and what its maker had put there
    Reply api(World&,const std::string& method,const std::string& call,const std::string& query,const std::string& body,
              const std::string& signer,const std::string& token,int64_t serverMs,const AccountSource& source={},const std::function<uint64_t(const std::string&)>& crewOf={});   // crewOf: an account's crew, 0 none
    json::Value snapshot(uint64_t* generation=nullptr) const;
    size_t restore(const json::Value&);                 // how many damaged ones were left out
    bool dirty() const {std::lock_guard<std::mutex> g(lock_);return bool(dirty_);}
    void saved(uint64_t generation=UINT64_MAX){std::lock_guard<std::mutex> g(lock_);dirty_.savedUpTo(generation);}
private:
    mutable std::mutex lock_;std::map<std::string,Place> all_;uint64_t next_=1;int64_t serial_=1;Dirty dirty_;
    bool hubGone_=false;std::string readyFor_;          // the owner took away the hub that comes with the server (ready_world.h); the rules it was looked at with
    void ready(const Policy&,int64_t now);
    std::map<std::string,int64_t> put_;                 // in memory: when an account last put one
    size_t bytes() const {size_t n=0;for(const auto& [id,p]:all_)n+=p.document.size()+p.own.size();return n;}
};
bool placeCall(const std::string&);
}
