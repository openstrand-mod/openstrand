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
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::jobrunner {
constexpr uint64_t CountdownMs=5000;    // as route challenges (RaceGo: ds::broadcast::RaceCountdownMs)
constexpr size_t SendQueueMax=64,PostsKept=16;
// Traps in a convoy (docs/reference/features/jobs.md, "Traps in a convoy"). A trap fires once for the convoy, in the game
// of the member who set it off; the others hear of it through the convoy's JobEvent (a trigger fired) and each makes its
// part of it when its porter is within ConvoyTrapMetres (flat) of the trap's place, the reach of a fight's offer
// (bts::FightRange):
// - a MULE trap: the same `mulereinforce N X Y Z K` in this game (its own MULEs at the same place: reinforcements have no
//   locator UUID that group_enemies or group_enemy_authority could match across games), cleaned up as its own trap is
//   (`mulerelease 0 K`, its own key, when the stage it fired in or the run ends);
// - a catcher boss trap: no second fight. The member who set it off owns the fight and offers it (host_fights); this
//   game joins it as a visitor (join_fights, fights.h) and shows its copy. When the trap's stage or the run ends, the
//   copy is ended with the trap's own cleanup (`catcherat_end 101`), posted with `visit`: mod.cpp posts it only while
//   this game shows a fight as a visitor, so a fight of its own is never ended.
// - a titan or whale trap (bosstrap.h): no copy and no visit. Its fight runs in the game of the member who set it off
//   and is never offered to visitors (fights.h: the arena driver's fight counts as a boss fight there); the others are
//   told it is that member's. A visitor's shown copy is the catcher command at the porter, which would be another boss.
constexpr double ConvoyTrapMetres=300;
constexpr double NearestClearMetres=4;   // games nearest: so much nearer is clear in both games; half of it and less, the lower number has it
// A titan or whale trap as this game's job wants it (bosstrap.h Want, mod.cpp runs the driver): nothing; its arena
// loaded ahead (the porter within the preload distance, flat, of an arena trap's place whose trigger has not fired for
// this runner, the run loaded, ready or under way); or its fight at the trap's place, from when it fired until its
// stage or the run ends (serial: that trap's, a new one each time one fires). The nearest trap ahead wins; one already
// preloading keeps it for PreloadSlackMetres more.
constexpr double PreloadSlackMetres=100;
struct ArenaWant { bool on=false,fight=false;std::string boss;jobs::Point at{};uint32_t serial=0;unsigned trigger=0; };
struct SignalOut { ds::broadcast::SignalKind kind=ds::broadcast::SignalKind::JobJoin;uint32_t serial=0;uint64_t target=0; };
struct SignalIn { uint64_t source=0;std::string name;ds::broadcast::SignalKind kind=ds::broadcast::SignalKind::JobJoin;uint32_t serial=0;uint64_t target=0; };
struct Post { std::string file,text;bool visit=false;uint32_t key=0; };  // "VERB ARGS": the poster adds the stamp (commands::line);
                                                           // visit: only while this game shows a fight as a visitor
struct Mark { jobs::Point at;uint64_t until=0;std::string what; };
struct Hit { uint64_t source=0;uint32_t serial=0;std::string name;bool battery=false; };   // hostile mode: a shove that passed the gate, for the caller to apply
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
// The common telop's one owner among the mod's two captions (the job's and Strandbox's): the game keeps one queue of
// telops, so a show while the other caption is up hides that first (live jb7), and a caption hides only while it is the
// one up (the other may have taken the telop since).
class Telop {
public:
    enum class Who : uint8_t { None, Job, Editor, Early };
    bool show(Who w){bool other=owner_!=Who::None&&owner_!=w;
#ifdef MUTANT_JOB_TELOP_OWNER
        other=false;
#endif
        owner_=w;return other;}                                   // true: hide the other caption first
    bool hide(Who w){if(owner_!=w)return false;owner_=Who::None;return true;}   // true: hide it
    Who owner() const {return owner_;}
private:
    Who owner_=Who::None;
};
// A story job's standard order (jobs.h StoryKind::StandardOrder) as the game holds it, read by mod.cpp once a second:
// the order record (orders.h: state 1 available, 4 under way, 8 failed, 16 success, 32 cancelled; result 4 completed;
// category detail 2 a standard delivery, 3 a standard collection) and its cargo units (delivered of all).
struct OrderSeen { bool found=false;uint16_t state=0;uint8_t result=0,detail=255;unsigned delivered=0,units=0; };
std::string orderStateName(uint16_t);
constexpr uint64_t OrderStartMs=15000;  // the game must have the order under way this soon after its start request
// Before the start: may the order start here (seen, a standard order, available)? After the request: under way, then
// completed (success, or result completed) or failed (failed, cancelled, given up, gone, or never under way).
class OrderWatch {
public:
    OrderWatch()=default;
    explicit OrderWatch(uint64_t id):id_(id){}
    uint64_t id() const {return id_;}
    std::string ready() const;                          // "" when the order may be started now, else why not
    void ask(uint64_t now){asked_=true;askedAt_=now;}
    bool asked() const {return asked_;}
    enum class Step : uint8_t { None, Started, Done, Failed };
    Step see(const OrderSeen&,uint64_t now,std::string* why);
    bool started() const {return started_;}
    bool seen() const {return seen_;}
    const OrderSeen& last() const {return last_;}
private:
    uint64_t id_=0,askedAt_=0;bool asked_=false,started_=false,seen_=false,over_=false;OrderSeen last_;unsigned most_=0;
};
class Glue {
public:
    explicit Glue(uint64_t self):self_(self){}
    uint64_t self() const {return self_;}
    // This player's name (a spawn trap's games=player names who makes it).
    void selfName(const std::string& n){selfName_=n;}
    // Where the other players are as this game sees them, and the height of the ground at a point (nullopt: not found): for enemies that
    // come to a runner.
    void others(std::map<uint64_t,jobs::Point> at);
    void floor(std::function<std::optional<double>(const jobs::Point&)> f){floor_=std::move(f);}
    // The convoy's host for games=host: who started it together (RaceGo's sender; alone: this player). Whoever came later knows him by the number of the team, once
    // this game has seen him or heard of him in the run (tick); Nobody until then.
    static constexpr uint64_t Nobody=~uint64_t(0);
    uint64_t host() const {return starter_?starter_:self_;}
    // Who started this run, told by the number of its team, which came with the start and is known to who came later as well; nullopt: none of these.
    std::optional<uint64_t> startedBy(const std::set<uint64_t>& others) const;
    void fall(const std::string& why,uint64_t now);   // he is out of the run (Runner::fall)
    void knockedOut(uint64_t by);                     // he is knocked out, by whoever hit him last (0 nobody): the run is told
    void whereabouts(const std::string& person,const jobs::Point& at){if(runner_)runner_->whereabouts(person,at);}   // where somebody who walks is by now
    void delayed(const std::string& person,int64_t ms){if(!runner_)return;jobs::Out o;runner_->delayed(person,ms,o);if(!o.send.empty())pending_.push_back(std::move(o));}
    void lead(const std::string& person,bool comes);void arrived(const std::string& person);   // somebody who walks comes along with him from now on, or waits; is where the job wants them (jobs.h Runner)
    void talked(const std::string& person,unsigned answer);   // he has heard a person of the job out, and gave that answer (0: none was asked for)
    bool mayHost() const {return host()==self_;}
    // A job from a paste string (DSJ1-), a route challenge (DSR1-) or a document; mode "coop", "race" or "" (the
    // job's first). false with `why`: unreadable, no such mode, or above what this server allows.
    bool load(const std::string& text,const std::string& mode,const jobaction::Facts&,std::string* why);
    bool loaded() const {return runner_!=nullptr;}
    // Which run this is: a new number at every load (a runner's address may be reused by the next one).
    uint64_t serial() const {return serial_;}
    void abandon(const std::string& why,uint64_t now);
    void unload();
    // Start together: "" when asked (a RaceStart to send, or alone and offline a countdown here), else why not.
    std::string go(uint64_t now,bool online);
    void signal(const SignalIn&,uint64_t now);
    // What a spawner command this job posted did (mod.cpp from the handler: verb "catcherat" or "mulereinforce", the
    // refusal or "" when it ran). A refusal is the trap's message in the info log; the run goes on.
    // key: the trap's (a spawn line's tag), which names the trap exactly; 0: the first one waiting with that verb.
    void spawnResult(const std::string& verb,const std::string& refused,uint32_t key=0);
    // A trap's line the caller could not post: the trap did not start.
    void postRefused(const Post&,const std::string& why);
    size_t trapsOpen() const {return traps_.size();}
    // The spawn traps this game made and has not cleaned up: trigger index and registry tag (spawnreg ownerOfTag), so the
    // caller reads each trap's state into Sample::spawns (the `cleared` trigger, a spawn trap's `defeat`).
    std::vector<std::pair<unsigned,uint32_t>> spawnTraps() const {std::vector<std::pair<unsigned,uint32_t>> v;
        for(auto& k:traps_)if(k.kind==jobs::ActionKind::Spawn&&k.key)v.push_back({k.trigger,k.key});return v;}
    // A convoy's spawn traps made in every game (games=all): their members in the same place (trapsteer.h). The trap's
    // registry tag, the convoy's id, and its owner: the player who set it off (the convoy's winner of the trigger) or the
    // host (owner=host). Only while a convoy runs.
    struct SteerTrap { unsigned trigger=0;uint32_t key=0,team=0;uint64_t owner=0; };
    std::vector<SteerTrap> steerTraps() const;
    // Titan and whale traps (bosstrap.h): what the arena driver is to do now, and what it did with a fight this job
    // wanted: running, or not (refused, or lost in a load): then the trap's message, and the run goes on.
    // One want per boss (index 0 titan, 1 whale: one arena driver each): a titan trap's and a whale trap's fights may
    // run at once (jobs::MaxArenaTraps); one more of a boss whose fight runs is refused. The preload (nothing fired yet)
    // is the nearest arena trap ahead, for a boss with no fight wanted. arenaWant: the first of them (a fight first).
    std::array<ArenaWant,2> arenaWants(const jobs::Point& here,double preloadMetres);
    ArenaWant arenaWant(const jobs::Point& here,double preloadMetres);
    void arenaFight(uint32_t serial,bool running,const std::string& why);
    // A story job's standard order: its native id while the run needs reading it (0 none), and what mod.cpp read.
    uint64_t storyOrder() const;
    void orderSeen(const OrderSeen&,uint64_t now);
    const OrderWatch& order() const {return order_;}
    // The server's side (jobclient.h): this runner's own events with the run's clock, taken by the reporter; the track
    // of the run (DJT1-, from the start's place); the referee's verdict, shown in the caption and said in the info log.
    std::vector<std::pair<jobs::TeamEvent,uint64_t>> takeOwn(){auto v=std::move(own_);own_.clear();return v;}
    std::string trackText() const;
    void verdict(const std::string& text){verdict_=text;if(last_run_&&last_run_->serial==serial_)last_run_->verdict=text;say(runner_?runner_->job().name+": "+text+".":text);}
    // The last run that ended here (finished, failed or abandoned), kept after the job is unloaded and over later loads
    // until another run ends (the lab read `lastrun`, docs/design/strandbox-dream.md). started: it had been under way
    // (an abandoned load that never started is one too, with started false); time: the result with penalties (finished),
    // the time it ran (failed), the clock at the end (abandoned); endedAt: the caller's clock at the end; dry: a
    // Strandbox dry run (markDry after its load); verdict: the referee's, when it came for this run.
    struct LastRun { uint64_t serial=0,timeMs=0,endedAt=0;jobs::State state=jobs::State::Idle;bool started=false,dry=false;
                     std::string id,name,digest,mode,reason,verdict;unsigned stage=0,stages=0; };
    const std::optional<LastRun>& lastRun() const {return last_run_;}
    void markDry(){dry_=true;}
    // `LASTRUN {json}`'s object: {"run":false,"outcome":"none"} before any run ended, else outcome (finished, failed,
    // abandoned), started, serial, id, name, digest, mode, time_ms, reason, verdict, stage, stages, ended_ms, ago_ms (now
    // less endedAt), dry, and loaded (a job is loaded now) and current (the last run is the job loaded now).
    std::string lastRunJson(uint64_t now) const;
    const std::string& verdictText() const {return verdict_;}
    void tick(const jobs::Sample&,const jobaction::Facts&,uint64_t now);
    // What the caller does with it, taken each tick.
    std::vector<Post> takePosts(){auto v=std::move(posts_);posts_.clear();return v;}
    const std::deque<SignalOut>& signals() const {return out_;}
    void sent(size_t n){while(n--&&!out_.empty())out_.pop_front();}
    std::optional<unsigned> takeSong(){auto v=song_;song_.reset();return v;}   // the song that begins now, 0 silence
    std::optional<jobs::LightNow> takeLight(){auto v=light_;light_.reset();return v;}   // the light from now on
    bool takeBack(){const bool b=back_;back_=false;return b;}   // something sends him back to his last checkpoint now
    void held(const std::string& route,bool on){if(runner_)runner_->held(route,on);}   // an enemy stands beside what goes along it (escort.h)
    void shove(uint64_t player);void strand(uint16_t word);void pain(uint16_t word);std::vector<std::pair<uint64_t,uint16_t>> takePains(){auto v=std::move(pains_);pains_.clear();return v;}   // he shoves somebody; where his strand holds now (shove.h)
    std::vector<std::pair<uint64_t,uint16_t>> pains_;   // whose pain has not been felt yet (pain.h)
    std::vector<uint64_t> takeShoves(){auto v=std::move(shoved_);shoved_.clear();return v;}   // who shoved him since the last look
    std::vector<std::pair<uint64_t,uint64_t>> takeCatches(){auto v=std::move(catches_);catches_.clear();return v;}   // who caught whom since the last look (chase.h)
    const std::map<uint64_t,uint16_t>& strands() const {return strands_;}   // where the others' strands hold, as they last said
    std::vector<picks::Took> takePicks(){auto v=std::move(picked_);picked_.clear();return v;}   // what somebody has taken of what lies about (picks.h), in the order it was
    std::vector<std::string> takeShots(){auto v=std::move(shots_);shots_.clear();return v;}   // cameras whose picture is shown now, one after the other
    std::vector<std::string> takeTold(){auto v=std::move(moved_);moved_.clear();return v;}   // pieces of scenery that are told to move (motion.h tell), in the order they were
    std::vector<std::string> takeLines(){auto v=std::move(lines_);lines_.clear();return v;}   // the info log's
    std::vector<std::string> takeLog(){auto v=std::move(log_);log_.clear();return v;}         // the mod log's rows
    std::string telop(const jobs::Point& here,uint64_t now) const;   // "": nothing to show
    std::vector<Mark> marks(uint64_t now) const;
    std::string statusJson() const;
    // Hostile mode (hostile.h): a shove at the nearest rival of this hostile race within reach, among `rivals` (the other
    // players this game shows): "" when it is queued (HostileHit), else why not.
    std::string shove(const jobs::Point& here,const std::vector<hostile::Rival>& rivals,uint64_t now,bool battery=false);
    std::string scoreJson() const;
    void bossTotals(double own,double total,bool known);
    // Shoves that landed here (the gate passed): the caller drains the stamina and says how it went.
    std::vector<Hit> takeHits(){auto v=std::move(hits_);hits_.clear();return v;}
    void landed(const Hit&,float before,float after);   // drained: the shover is answered (HostileAck)
    void missed(const Hit&,const std::string& why);     // not drained (no gauge, at its floor, ...)
    void drawn(bool yes){drawn_=yes;}                     // the overlay counts down in the middle of the picture: not in the messages too
    uint64_t goAt() const {return countdown_.armed()?countdown_.go():0;}   // when the countdown under way ends, 0 none
    bool hostileRun() const {return runner_&&runner_->mode()==jobs::Mode::Hostile&&(runner_->state()==jobs::State::Running||runner_->state()==jobs::State::Suspended||runner_->state()==jobs::State::Held);}
    // A race's place: 1 + the runners ahead, of the field (0, 0: not a race started together, or nobody else in it).
    std::pair<unsigned,unsigned> place() const;
    // Everyone of a race started together, the best first: who finished by his time, then the others by their checkpoints, who is out last (ms: when he was). Not of a points match.
    struct Runner_ { std::string name;unsigned done=0;uint64_t ms=0;bool finished=false,out=false,mine=false; };std::vector<Runner_> field() const;
    // Of the job loaded: how many others stand at its start, and how many are on their way (said within the last half minute).
    unsigned here(uint64_t now) const {unsigned n=0;for(auto& x:joiners_)n+=now<x.second+jobs::JoinFreshMs;return n;}
    // Into a run under way: at its start now (Ready), its convoy and when it began (this game's clock). "" when he is on his way in, else why not.
    std::string join(uint32_t team,uint64_t startedMs,uint64_t now);
    unsigned coming(uint64_t now) const {unsigned n=0;for(auto& x:coming_)n+=now<x.second+30000;return n;}
    // How a points match stands: who a row of Runner::scores is, and what is said at the end.
    std::string nameOf(const jobs::Runner::Score&) const;
    std::string nameOf(uint64_t player) const {const auto i=names_.find(player);return i==names_.end()?std::string():i->second;}   // "" not known
    std::string outcome() const;
    const jobs::Runner* runner() const {return runner_.get();}
    // The catcher notify feed reset its outcomes (a load or world change): the run's traps forget theirs too.
    void resetCatchOutcomes(){if(runner_)runner_->resetCatchOutcomes();}
    const std::vector<std::string>& posted() const {return posted_;}
    const std::vector<std::string>& refused() const {return refused_;}
    // Hostile mode's facts now, for the damage filter on our Sam (hostiledmg.h, shotsync.h): the same ones the shove's gate reads.
    hostile::Facts hostile() const {return hostileFacts();}
    // The runners of this hostile race who can be hurt now (the ones the shove would pick among): not finished and not out.
    std::set<uint64_t> rivalIds() const;
    bool shoots() const {return runner_&&runner_->mode()==jobs::Mode::Hostile&&hostileOk_&&hostileLevel_==hostiledmg::Level::Full;}   // the players of this run can shoot each other
private:
    void handle(jobs::Out&,const jobaction::Facts&,uint64_t now,const jobs::Point& here);
    uint32_t nextTrapKey(){if(++trapKey_>0xffffff)trapKey_=1;return trapKey_;}
    void post(const jobaction::Line&,const std::string& what,bool visit=false,uint32_t key=0);
    std::map<unsigned,std::string> notMade_;   // triggers whose spawn group did not start here, and why: looked at once in the next tick
    void notMade(unsigned trigger,const std::string& why){notMade_[trigger]=why;}
    void cleanupTraps(const std::string& why);   // every trap still open: its cleanup line
    // stage: the one it fired in (trapStage); key: a MULE trap's; visit: a convoy member's boss trap shown here
    struct Trap { jobs::ActionKind kind;unsigned trigger=0,stage=0;uint32_t key=0;bool visit=false,arena=false;uint32_t serial=0;bool run=false,remote=false;
                  bool all=false,authority=false;std::string owner;bool clearedElsewhere=false;uint64_t clearedAt=0; };   // clearedElsewhere: beaten in a member's game, its copies here given FallMs to fall by their conditions   // all: games=all (one trap in every game: trapsteer); owner: its owner option   // arena: a titan or whale trap (its serial); run: until.after=run (kept to the run's end)
    // A sync=authority trap beaten elsewhere: what has not fallen here FallMs later (its authority's copies left the world
    // without a word on them) is given back, before a silent authority's members would be taken over and woken (3 s).
    static constexpr uint64_t FallMs=1400;
    void fallTick(const jobs::Sample&,uint64_t now);
    void cleanup(const Trap&,const std::string& what);
    unsigned remoteStage() const;
    // A spawn a convoy member set off while this porter was too far for his copy: made once he comes near, as long as it is not over.
    // Far: once he is within range of its place. Held: he cannot get it now (a BT holds him, he lies there, a cutscene runs). Unseen: it
    // comes to another player (option near) whose place this game does not know yet.
    enum class Wait : uint8_t { Far, Held, Unseen };
    struct Later { jobs::Dispatch d;double range=0;unsigned stage=0;uint64_t at=0;Wait wait=Wait::Far; };std::vector<Later> later_;static constexpr size_t LaterMax=128;
    void late(const jobaction::Facts&,uint64_t now,const jobs::Point& here);
    // The stage a trap of `trigger` belongs to: `fired` (the one it fired in), or a later stage whose `defeat` names the
    // trigger. A trap set off by the checkpoint that ends its stage, with "defeat it" the next stage's objective, is that
    // stage's whichever sample fired it: the trigger's (10 Hz, every sample in a hitch) or a later one.
    unsigned trapStage(unsigned trigger,unsigned fired) const;
    std::vector<Trap> traps_;std::deque<std::pair<std::string,Trap>> spawns_;   // traps posted and not cleaned up; spawner lines awaiting their result
    std::map<uint32_t,ArenaWant> arenaFights_;uint32_t arenaSerial_=0;std::set<uint32_t> arenaRan_;std::string preloading_;bool arenaOk_=false;   // the titan or whale trap's fight wanted; the boss preloaded; may one run here
    void queue(SignalOut);   // an event of which only the last word counts takes the place of the one that still waits; that somebody was caught goes before the rest
    void tell(const jobs::Note& n){if(drawn_&&n.card)log_.push_back("JOB "+n.text+"\n");else say(n.text,n.warning);}   // what the card at the top says is not said twice
    void say(const std::string& line,bool warning=false){lines_.push_back(line);log_.push_back(std::string("JOB ")+(warning?"warning: ":"")+line+"\n");}
    void ended(jobs::Out&,const std::string& why,uint64_t now);
    uint64_t self_=0,serial_=0;uint32_t trapKey_=0;std::unique_ptr<jobs::Runner> runner_;uint32_t digest32_=0;std::string digestHex_;
    std::string selfName_;uint64_t starter_=0;
    // Which games make a spawn trap (its games option): "" today's rule (the trap's game; a convoy member's non-boss copy
    // within ConvoyTrapMetres); false with why when this game makes none of it.
    bool sentAlready(const jobs::Dispatch&) const;   // games=rival: one of this trigger stands here, or waits
    bool makesHere(const jobs::Dispatch&,double away,std::string& why) const;
    // An enemy with the option `near`: its place is that far ahead of who set it off, towards where he goes next (else the way he walks);
    // what one sends the others (games=rival) comes to each of them. false: where he is is not known here.
    bool toRunner(jobs::Dispatch&,const jobs::Point& here) const;
    // The way somebody walks: from where he was two metres ago (a jump of a hundred is none).
    struct Way { jobs::Point from;double x=0,z=1;bool begun=false;void at(const jobs::Point&); };
    std::map<uint64_t,jobs::Point> others_;std::map<uint64_t,Way> ways_;Way way_;std::function<std::optional<double>(const jobs::Point&)> floor_;
    bool lies_=false;   // by the same look at him that sets off `caught` and `down`: the facts say it a tick later (live ca2: the lion came while BTs still held him)
    void trapSync(const jobs::TrapSync&);   // a convoy trap's shared life or give-back here (trapsync)
    std::vector<Post> posts_;std::deque<SignalOut> out_;std::vector<std::string> lines_,log_,posted_,refused_;std::optional<unsigned> song_;std::optional<jobs::LightNow> light_;std::vector<std::string> moved_,shots_;bool back_=false;std::vector<picks::Took> picked_;std::vector<uint64_t> shoved_;std::map<uint64_t,uint16_t> strands_;std::vector<std::pair<uint64_t,uint64_t>> catches_;
    jobaction::Gate gate_;std::vector<Mark> marks_;std::map<uint64_t,uint64_t> joiners_,coming_;std::map<uint64_t,std::string> names_;
    // What this player told the convoy, the newest of a kind (compact), told once more to each who comes later.
    std::vector<jobs::TeamEvent> history_;std::deque<SignalOut> again_;uint64_t againAt_=0,lateAt_=0;static constexpr uint64_t LateMs=5000,LateAfterMs=8000,JoinRunningMs=10000,AgainEveryMs=400,AloneMs=12000;std::map<uint64_t,std::pair<unsigned,uint64_t>> told_;static constexpr size_t HistoryMax=400;
    unsigned rivalSaid_=0;void leave(unsigned how);
    void remember(const jobs::TeamEvent&);void tellAgain(uint64_t source,uint64_t now);
    std::map<uint64_t,uint32_t> joined_;   // the convoy each player's last JobJoin at the countdown named: only its members' events count
    route::Countdown countdown_;uint64_t joinAt_=0,askedAt_=0,eventsIn_=0,eventsOut_=0,dropped_=0;bool left_=false,drawn_=false;uint64_t beganAt_=0;   // when the run began, this game's clock
    std::vector<std::pair<jobs::TeamEvent,uint64_t>> own_;std::string verdict_;
    std::optional<LastRun> last_run_;bool dry_=false,started_=false;
    void keepEnd(uint64_t now);   // the run's end recorded once (last_run_), after a tick or an abandon
    std::map<std::pair<unsigned,unsigned>,std::pair<unsigned,unsigned>> broughtSaid_;   // of each delivery (its stage, its place in it): brought by all, by him
    std::array<unsigned,3> sideSaid_{};static constexpr uint64_t LastWordMs=1000;uint64_t outcomeAt_=0;jobs::State lastState_=jobs::State::Idle;std::vector<jobs::Out> pending_;   // a convoy's events' effects, handled at the next tick
    OrderWatch order_;std::string orderTold_="-";
    // Hostile mode and a race's places.
    void hostileSignal(const SignalIn&,uint64_t now);
    void standing(uint64_t source,jobs::EventKind,uint16_t seq,uint16_t arg,uint64_t now);
    void mine(const jobs::TeamEvent&);
    hostile::Facts hostileFacts() const;
    hostile::Gate hostileGate_;std::vector<Hit> hits_;std::map<uint32_t,std::pair<uint64_t,bool>> shovesOut_;   // serial -> the runner shoved
    uint8_t shoveSeq_=0;uint64_t shoveAt_=0,shoves_=0,landedOut_=0,hitsIn_=0,hitsLanded_=0,hitsRefused_=0;std::string hostileWhy_;
    double bossOwn_=0,bossTotal_=0,bossPrevOwn_=0,bossPrevTotal_=0;bool bossKnown_=false,bossPrimed_=false;
    hostiledmg::Level hostileLevel_=hostiledmg::Level::Stamina;float hostileHitCap_=hostiledmg::AmountCap,hostileBudget_=hostiledmg::BudgetPerWindow,hostileRoundBlood_=0;
    bool hostileOk_=false,down_=false;std::optional<jobs::Sample> last_;
    std::map<uint64_t,hostile::Standing> standings_;std::set<std::pair<uint64_t,uint16_t>> standSeen_;hostile::Standing mine_;
};
}
