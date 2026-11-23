#pragma once
// Jobs on this server (../docs/reference/features/jobs.md "The server", "Interfaces as built"): every published version kept as its
// canonical document, boards by rules digest, the job token, runs with their events and track, and the referee (the
// track replayed by the mod's own Runner, the server's clock, the relay's places of the runner under identity keys).
// The document, its digest, the paste string and the track are the shared pure core ../mod/jobs.* (job_document.cpp
// adapts it); the server has no reading of a job of its own.
#include "world.h"
#include <deque>
namespace world {
namespace jobdoc {
struct Document {
    json::Value value;std::string canonical,digest,tier;bool saves=false,fallback=false;
    double length=0; // metres on the ground
    json::Value traps; // the trap kinds it uses: boss_trap (open-world), mule_trap (alarm, mules_to), arena (the fallback), catcher
};
struct Sample {int64_t ms=0;std::array<double,3> at{};}; // presence axes: x, up, z
struct Replay {int64_t ms=0,finishMs=0,penaltyMs=0;std::vector<Sample> samples;};   // finishMs: on the track's clock
Document parse(const json::Value&); // a JSON document, a DSR1 line or a DSJ1 paste string; the shared parser, 400 with its reason
std::string paste(const Document&); // the DSJ1 paste string
Replay replay(const Document&,const json::Value& track,int64_t claimed,const std::string& mode,bool together); // shared Runner; throws Refused
}
constexpr size_t JobsMax=500,JobsPerAuthor=50,JobVersionsMax=20,JobRunsMax=1000,JobBoardMax=100;
constexpr size_t JobEventsMax=4096,JobEventBatchMax=64,JobTrackMax=8192,JobActiveMax=1024;
constexpr int64_t JobRunMaxMs=12*3600*1000,JobPublishEveryMs=60000,JobEventEveryMs=1000;
constexpr double JobRelayMetres=30;   // the referee: a relay place within this of the track's place at the same time
class Jobs {
public:
    struct Version {jobdoc::Document doc;int64_t when=0;std::string signature;};
    struct Entry {std::string id,account,name;bool removed=false;int64_t runs=0;std::vector<Version> versions;std::set<std::string> likes;};
    struct RelaySample {int64_t ms=0;std::array<double,3> at{};};
    struct Run {
        std::string id,job,account,name,digest,mode,outcome,verdict,reason;int64_t team=0,version=0,start=0,lastEvent=0,lastSeq=0,lastClient=0,ms=0,when=0;
        uint64_t relayId=0;
        bool done=false;json::Value events=json::Value::array(),track,stamps=json::Value::array(),convoy=json::Value::array();
        // In memory only: the relay's places of the runner (about one a second), the checkpoints the server saw him
        // enter, the finish he entered. A restart abandons a run that has not ended (its evidence is gone).
        std::vector<RelaySample> relay;std::set<std::string> stamped;int64_t finish=0;bool relayLost=false;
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
