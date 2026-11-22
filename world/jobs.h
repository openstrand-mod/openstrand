#pragma once
// Jobs on this server: immutable versions, digest boards and a server-clock/relay referee.
// Format and track replay are provided by the shared mod/jobs core (job_document.cpp).
#include "world.h"
#include <deque>
namespace world {
namespace jobdoc {
struct Document {
    json::Value value;std::string canonical,digest,tier;bool saves=false,fallback=false;
    double length=0; // metres on the ground
};
struct Sample {int64_t ms=0;std::array<double,3> at{};}; // presence axes: x, up, z
struct Replay {int64_t ms=0,finishMs=0;std::vector<Sample> samples;};
Document parse(const json::Value&); // JSON document or DSR1 string; strict shared parser
Replay replay(const Document&,const json::Value& track,int64_t claimed,const std::string& mode,bool together); // shared Runner; throws Refused
}
constexpr size_t JobsMax=500,JobsPerAuthor=50,JobVersionsMax=20,JobRunsMax=1000,JobBoardMax=100;
constexpr size_t JobEventsMax=4096,JobEventBatchMax=64,JobTrackMax=8192,JobActiveMax=1024;
constexpr int64_t JobRunMaxMs=12*3600*1000,JobPublishEveryMs=60000,JobEventEveryMs=1000;
class Jobs {
public:
    struct Version {jobdoc::Document doc;int64_t when=0;std::string signature;};
    struct Entry {std::string id,account,name;bool removed=false;int64_t runs=0;std::vector<Version> versions;std::set<std::string> likes;};
    struct RelaySample {int64_t ms=0;std::array<double,3> at{};};
    struct Run {
        std::string id,job,account,name,digest,mode,team,outcome,verdict;int64_t version=0,start=0,lastEvent=0,lastSeq=0,lastClient=0,ms=0,when=0;
        uint64_t relayId=0;
        bool done=false;json::Value events=json::Value::array(),track,stamps=json::Value::array();
        std::vector<RelaySample> relay;size_t checkpoint=0;int64_t finish=0;bool relayLost=false;
    };
    Reply api(World&,const std::string& method,const std::string& call,const std::string& query,const std::string& body,
              const std::string& signer,const std::string& token,const std::string& signature,int64_t serverMs);
    // Only the authenticated local relay's samples, keyed by account-derived relay id. Never a name or client id.
    void spot(uint64_t relayId,const std::array<double,3>& presenceAt,int64_t serverMs);
    json::Value listing(const Policy&,const std::string& query="",bool geometry=false) const;
    json::Value snapshot() const;
    void restore(const json::Value&);
    bool dirty() const {std::lock_guard<std::mutex> g(lock_);return dirty_;}
    void saved(){std::lock_guard<std::mutex> g(lock_);dirty_=false;}
private:
    mutable std::mutex lock_;std::map<std::string,Entry> entries_;std::map<std::string,Run> runs_;
    std::map<std::string,std::vector<Run>> boards_;std::map<std::string,int64_t> published_;
    uint64_t nextJob_=1,nextRun_=1;bool dirty_=false;
    Entry& entry(const std::string&);const Version& version(const Entry&,int64_t) const;
    json::Value board(const Policy&,const std::string& job,const std::string& digest,size_t shown=10) const;
    json::Value listingLocked(const Policy&,const std::string&,bool) const;
    json::Value runView(const Run&,bool privateData=false) const;
    void prune(int64_t now);
};
bool jobCall(const std::string&);
}
