#pragma once
// The job runner's glue (docs/jobs-design.md, "The mod: the job runner"): one loaded job, its Runner fed with the
// porter's samples, the convoy's relay signals (JobJoin, JobEvent, JobLeave; RaceStart and RaceGo for the countdown),
// the actions turned into command lines through jobaction.h's gates, the info log's lines, the HUD caption and markers,
// and mod_status's `job`. Pure: no game, no sockets; mod.cpp gives it samples and facts and sends what it asks for.
#include "jobaction.h"
#include "jobs.h"
#include "../core/broadcast.h"
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
namespace mod::jobrunner {
constexpr uint64_t CountdownMs=5000;    // as route challenges (RaceGo: ds::broadcast::RaceCountdownMs)
constexpr size_t SendQueueMax=64,PostsKept=16;
struct SignalOut { ds::broadcast::SignalKind kind=ds::broadcast::SignalKind::JobJoin;uint32_t serial=0;uint64_t target=0; };
struct SignalIn { uint64_t source=0;std::string name;ds::broadcast::SignalKind kind=ds::broadcast::SignalKind::JobJoin;uint32_t serial=0;uint64_t target=0; };
struct Post { std::string file,text; };  // "VERB ARGS": the poster adds the stamp (commands::line)
struct Mark { jobs::Point at;uint64_t until=0;std::string what; };
class Glue {
public:
    explicit Glue(uint64_t self):self_(self){}
    // A job from a paste string (DSJ1-), a route challenge (DSR1-) or a document; mode "coop", "race" or "" (the
    // job's first). false with `why`: unreadable, no such mode, or above what this server allows.
    bool load(const std::string& text,const std::string& mode,const jobaction::Facts&,std::string* why);
    bool loaded() const {return runner_!=nullptr;}
    void abandon(const std::string& why,uint64_t now);
    void unload(){runner_.reset();}
    // Start together: "" when asked (a RaceStart to send, or alone and offline a countdown here), else why not.
    std::string go(uint64_t now,bool online);
    void signal(const SignalIn&,uint64_t now);
    void tick(const jobs::Sample&,const jobaction::Facts&,uint64_t now);
    // What the caller does with it, taken each tick.
    std::vector<Post> takePosts(){auto v=std::move(posts_);posts_.clear();return v;}
    const std::deque<SignalOut>& signals() const {return out_;}
    void sent(size_t n){while(n--&&!out_.empty())out_.pop_front();}
    std::vector<std::string> takeLines(){auto v=std::move(lines_);lines_.clear();return v;}   // the info log's
    std::vector<std::string> takeLog(){auto v=std::move(log_);log_.clear();return v;}         // the mod log's rows
    std::string telop(const jobs::Point& here,uint64_t now) const;   // "": nothing to show
    std::vector<Mark> marks(uint64_t now) const;
    std::string statusJson() const;
    const jobs::Runner* runner() const {return runner_.get();}
    const std::vector<std::string>& posted() const {return posted_;}
    const std::vector<std::string>& refused() const {return refused_;}
private:
    void handle(jobs::Out&,const jobaction::Facts&,uint64_t now);
    void queue(SignalOut s){if(out_.size()<SendQueueMax)out_.push_back(s);else ++dropped_;}
    void say(const std::string& line,bool warning=false){lines_.push_back(line);log_.push_back(std::string("JOB ")+(warning?"warning: ":"")+line+"\n");}
    uint64_t self_=0;std::unique_ptr<jobs::Runner> runner_;uint32_t digest32_=0;std::string digestHex_;
    std::vector<Post> posts_;std::deque<SignalOut> out_;std::vector<std::string> lines_,log_,posted_,refused_;
    jobaction::Gate gate_;std::vector<Mark> marks_;std::map<uint64_t,uint64_t> joiners_;std::map<uint64_t,std::string> names_;
    route::Countdown countdown_;uint64_t joinAt_=0,askedAt_=0,eventsIn_=0,eventsOut_=0,dropped_=0;bool left_=false;
    jobs::State lastState_=jobs::State::Idle;std::vector<jobs::Out> pending_;   // a convoy's events' effects, handled at the next tick
};
}
