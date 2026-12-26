#pragma once
// The paths people of this server walk on (../docs/reference/features/passers.md): walked by players, sent by their games, kept without a name. In the world
// file under `passers`. What a path is and who is on it: ../mod/passers.h.
#include "dirty.h"
#include "world.h"
#include "../mod/passers.h"
#include <map>
#include <mutex>
namespace world {
constexpr size_t WalksMax=3000,WalksToldMost=40;constexpr int64_t WalkEveryMs=60000,WalkRenewsS=14*86400;constexpr double WalksToldM=1500;
class Passers {
public:
    struct Walk { mod::passers::Way way;int64_t when=0; };
    Reply api(World&,const std::string& method,const std::string& call,const std::string& query,const std::string& body,
              const std::string& signer,const std::string& token,int64_t serverMs);
    json::Value snapshot(uint64_t* generation=nullptr) const;
    size_t restore(const json::Value&);                 // how many damaged ones were left out
    bool dirty() const {std::lock_guard<std::mutex> g(lock_);return bool(dirty_);}
    void saved(uint64_t generation=UINT64_MAX){std::lock_guard<std::mutex> g(lock_);dirty_.savedUpTo(generation);}
private:
    mutable std::mutex lock_;std::map<uint64_t,Walk> all_;uint64_t next_=1;Dirty dirty_;
    std::map<std::string,int64_t> sent_;                // in memory: when an account last sent one
};
bool passerCall(const std::string&);
}
