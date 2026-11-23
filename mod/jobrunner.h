#pragma once
// The job runner's glue (docs/reference/features/jobs.md, "The mod: the job runner"): one loaded job, its Runner fed with the
// porter's samples, the convoy's relay signals (JobJoin, JobEvent, JobLeave; RaceStart and RaceGo for the countdown),
// the actions turned into command lines through jobaction.h's gates, the info log's lines, the HUD caption and markers,
// and mod_status's `job`. Pure: no game, no sockets; mod.cpp gives it samples and facts and sends what it asks for.
#include "hostile.h"
#include "jobaction.h"
#include "jobs.h"
#include "../core/broadcast.h"
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::jobrunner {
constexpr uint64_t CountdownMs=5000;    // as route challenges (RaceGo: ds::broadcast::RaceCountdownMs)
constexpr size_t SendQueueMax=64,PostsKept=16;
struct SignalOut { ds::broadcast::SignalKind kind=ds::broadcast::SignalKind::JobJoin;uint32_t serial=0;uint64_t target=0; };
struct SignalIn { uint64_t source=0;std::string name;ds::broadcast::SignalKind kind=ds::broadcast::SignalKind::JobJoin;uint32_t serial=0;uint64_t target=0; };
struct Post { std::string file,text; };  // "VERB ARGS": the poster adds the stamp (commands::line)
struct Mark { jobs::Point at;uint64_t until=0;std::string what; };
struct Hit { uint64_t source=0;uint32_t serial=0;std::string name; };   // hostile mode: a shove that passed the gate, for the caller to apply
// The job's caption on the common telop (help.h). Every show queues one more telop in the game, which the HUD's own
// task (not the game thread) walks while the old ones fade out; showing a few times a second let that queue grow and the
// game read a freed record (live jb7: an access violation in the telop's HUD update, 0x30507bf <- 0x303db78). So: hidden
// first whenever one is up (the game drops the queue at once, as chat and the debug panel do), at most one show every
// CaptionEveryMs, only when the text changed, never re-shown unchanged, and the clock in whole seconds.
constexpr uint64_t CaptionEveryMs=1000;
class Caption {
public:
    struct Step { bool hide=false,show=false; };
    // text "": nothing to show. busy: another caption has the telop (do not touch it; ours is gone).
    Step tick(const std::string& text,bool busy,uint64_t now);
    bool up() const {return up_;}
    const std::string& shown() const {return shown_;}
private:
    std::string shown_;uint64_t at_=0;bool up_=false;
};
class Glue {
public:
    explicit Glue(uint64_t self):self_(self){}
    // A job from a paste string (DSJ1-), a route challenge (DSR1-) or a document; mode "coop", "race" or "" (the
    // job's first). false with `why`: unreadable, no such mode, or above what this server allows.
    bool load(const std::string& text,const std::string& mode,const jobaction::Facts&,std::string* why);
    bool loaded() const {return runner_!=nullptr;}
    void abandon(const std::string& why,uint64_t now);
    void unload(){cleanupTraps("unloaded");runner_.reset();}
    // Start together: "" when asked (a RaceStart to send, or alone and offline a countdown here), else why not.
    std::string go(uint64_t now,bool online);
    void signal(const SignalIn&,uint64_t now);
    // What a spawner command this job posted did (mod.cpp from the handler: verb "catcherat" or "mulereinforce", the
    // refusal or "" when it ran). A refusal is the trap's message in the info log; the run goes on.
    void spawnResult(const std::string& verb,const std::string& refused);
    size_t trapsOpen() const {return traps_.size();}
    // The server's side (jobclient.h): this runner's own events with the run's clock, taken by the reporter; the track
    // of the run (DJT1-, from the start's place); the referee's verdict, shown in the caption and said in the info log.
    std::vector<std::pair<jobs::TeamEvent,uint64_t>> takeOwn(){auto v=std::move(own_);own_.clear();return v;}
    std::string trackText() const;
    void verdict(const std::string& text){verdict_=text;say(runner_?runner_->job().name+": "+text+".":text);}
    const std::string& verdictText() const {return verdict_;}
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
    // Hostile mode (hostile.h): a shove at the nearest rival of this hostile race within reach, among `rivals` (the other
    // players this game shows): "" when it is queued (HostileHit), else why not.
    std::string shove(const jobs::Point& here,const std::vector<hostile::Rival>& rivals,uint64_t now);
    // Shoves that landed here (the gate passed): the caller drains the stamina and says how it went.
    std::vector<Hit> takeHits(){auto v=std::move(hits_);hits_.clear();return v;}
    void landed(const Hit&,float before,float after);   // drained: the shover is answered (HostileAck)
    void missed(const Hit&,const std::string& why);     // not drained (no gauge, at its floor, ...)
    bool hostileRun() const {return runner_&&runner_->mode()==jobs::Mode::Hostile&&(runner_->state()==jobs::State::Running||runner_->state()==jobs::State::Suspended||runner_->state()==jobs::State::Held);}
    // A race's place: 1 + the runners ahead, of the field (0, 0: not a race started together, or nobody else in it).
    std::pair<unsigned,unsigned> place() const;
    const jobs::Runner* runner() const {return runner_.get();}
    const std::vector<std::string>& posted() const {return posted_;}
    const std::vector<std::string>& refused() const {return refused_;}
private:
    void handle(jobs::Out&,const jobaction::Facts&,uint64_t now);
    void post(const jobaction::Line&,const std::string& what);
    void cleanupTraps(const std::string& why);   // every trap still open: its cleanup line
    struct Trap { jobs::ActionKind kind;unsigned trigger=0,stage=0; };
    std::vector<Trap> traps_;std::deque<std::pair<std::string,Trap>> spawns_;   // traps posted and not cleaned up; spawner lines awaiting their result
    void queue(SignalOut s){if(out_.size()<SendQueueMax)out_.push_back(s);else ++dropped_;}
    void say(const std::string& line,bool warning=false){lines_.push_back(line);log_.push_back(std::string("JOB ")+(warning?"warning: ":"")+line+"\n");}
    uint64_t self_=0;std::unique_ptr<jobs::Runner> runner_;uint32_t digest32_=0;std::string digestHex_;
    std::vector<Post> posts_;std::deque<SignalOut> out_;std::vector<std::string> lines_,log_,posted_,refused_;
    jobaction::Gate gate_;std::vector<Mark> marks_;std::map<uint64_t,uint64_t> joiners_;std::map<uint64_t,std::string> names_;
    route::Countdown countdown_;uint64_t joinAt_=0,askedAt_=0,eventsIn_=0,eventsOut_=0,dropped_=0;bool left_=false;
    std::vector<std::pair<jobs::TeamEvent,uint64_t>> own_;std::string verdict_;
    jobs::State lastState_=jobs::State::Idle;std::vector<jobs::Out> pending_;   // a convoy's events' effects, handled at the next tick
    // Hostile mode and a race's places.
    void hostileSignal(const SignalIn&,uint64_t now);
    void standing(uint64_t source,jobs::EventKind,uint16_t seq,uint64_t now);
    void mine(const jobs::TeamEvent&);
    hostile::Facts hostileFacts() const;
    hostile::Gate hostileGate_;std::vector<Hit> hits_;std::map<uint32_t,uint64_t> shovesOut_;   // serial -> the runner shoved
    uint8_t shoveSeq_=0;uint64_t shoveAt_=0,shoves_=0,landedOut_=0,hitsIn_=0,hitsLanded_=0,hitsRefused_=0;std::string hostileWhy_;
    bool hostileOk_=false,down_=false;std::optional<jobs::Sample> last_;
    std::map<uint64_t,hostile::Standing> standings_;std::set<std::pair<uint64_t,uint16_t>> standSeen_;hostile::Standing mine_;
};
}
