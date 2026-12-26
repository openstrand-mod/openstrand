#pragma once
// Jobs on this server (../docs/reference/features/jobs.md "The server", "Interfaces as built"): every published version kept as its
// canonical document, boards by rules digest, the job token, runs with their events and track, and the referee (the
// track replayed by the mod's own Runner, the server's clock, the relay's places of the runner under identity keys).
// The document, its digest, the paste string and the track are the shared pure core ../mod/jobs.* (job_document.cpp
// adapts it); the server has no reading of a job of its own.
#include "crews.h"
#include "buildrooms.h"
#include "../common/lands.h"
#include "dirty.h"
#include "world.h"
#include <deque>
namespace world {
namespace jobdoc {
struct Document {
    json::Value value;std::string canonical,digest,tier,rules;bool saves=false,fallback=false,shoot=false,swift=false;std::string event;   // event: how it is played as a world event, empty when it is not fit for one (mod/jobs.h eventMode); shoot: its players shoot each other; swift: people are far quicker in it than anywhere else (mod/jobs.h)
    int work=0;      // which side's own kind of work it is (../common/factions.h)
    int land=-1;     // the land it begins in (../common/lands.h), -1 none
    double length=0; // metres on the ground
    json::Value traps; // the trap kinds it uses: boss_trap (open-world), mule_trap (alarm, mules_to), arena (the fallback), catcher, spawn
};
struct Sample {int64_t ms=0;std::array<double,3> at{};}; // presence axes: x, up, z
struct Replay {int64_t ms=0,finishMs=0,penaltyMs=0;std::vector<Sample> samples;};   // finishMs: on the track's clock
Document parse(const json::Value&); // a JSON document, a DSR1 line or a DSJ1 paste string; the shared parser, 400 with its reason
std::string paste(const Document&); // the DSJ1 paste string
int64_t pointsMost(const Document&,int64_t ms); // the most a runner can have scored in it in so many ms (../mod/jobs.h)
Replay replay(const Document&,const json::Value& track,int64_t claimed,const std::string& mode,bool together); // shared Runner; throws Refused
}
// Entries (removed ones included; the oldest removed is purged for a new one), the live ones per author, versions, ended
// runs, rows per board.
constexpr size_t JobsMax=500,JobsPerAuthor=50,JobVersionsMax=20,JobRunsMax=1000,JobBoardMax=100;
constexpr int64_t JobVersionLast=1000000;   // the highest number a version has: a job of the server's own drops its oldest and counts on
constexpr size_t JobEventsMax=4096,JobEventBatchMax=64,JobTrackMax=8192,JobActiveMax=1024;
// What the world file keeps of jobs is bounded (jobs.cpp checks the worst case against MaxWorldFileBytes): a run's first
// JobEventsKept events (the rest are checked, not kept), a track only for a finished run the referee took (canonical, at
// most JobTrackBytes), the convoy's names, board rows without events, track or stamps and JobBoardRowsMax of them on all
// boards together (the oldest row goes first), JobLikesMax likers a job, and the documents' bytes (canonical text and
// signature of every version) JobDocumentBytesMax on the server and JobAuthorBytesMax for one author.
constexpr size_t JobMatchesMax=100,JobMatchRows=4000,JobMatchPlayers=32;   // JobMatchRows: players of all matches kept together
constexpr int64_t WeekJob=10,WeekWin=15,WeekBest=25,WeekMade=2,WeekMadeMost=40,WeekWinsADay=10,WeekEvent=40;   // a world event seen through; points: a job done (each once a day), a match won, a best run set and held, somebody else's run of a job he made
constexpr size_t JobsDoneMost=2000;   // finished jobs kept for each account
constexpr size_t JobEventsKept=128,JobConvoyMax=32,JobBoardRowsMax=5000,JobLikesMax=500;
constexpr size_t JobTrackBytes=30*1024,JobDocumentBytesMax=32u*1024*1024,JobAuthorBytesMax=2u*1024*1024;
constexpr int64_t JobRunMaxMs=12*3600*1000,JobPublishEveryMs=60000,JobEventEveryMs=1000;
// One run-start every JobStartEveryMs for an account; a convoy finisher's like at most once every JobRewardEveryMs for an
// account, and once for a job version.
constexpr int64_t JobStartEveryMs=5000,JobRewardEveryMs=600000;
constexpr double JobRelayMetres=30;   // the referee: a relay place within this of the track's place at the same time
class Jobs {
public:
    struct Version {jobdoc::Document doc;int64_t when=0;std::string signature;};
    // removedBy: "author" (a new version shows it again) or "owner" (the server owner's removal stays; restored worlds
    // from before the field count as the owner's).
    struct Entry {std::string id,account,name,removedBy;bool removed=false;int64_t runs=0;std::vector<Version> versions;std::set<std::string> likes;};
    struct RelaySample {int64_t ms=0;std::array<double,3> at{};};
    struct Run {
        std::string id,job,account,name,digest,mode,outcome,verdict,reason;int64_t team=0,version=0,start=0,lastEvent=0,lastSeq=0,lastClient=0,ms=0,when=0,points=0,side=0;   // points: the last it reported (a points match), side: his team in it
        uint64_t relayId=0;
        json::Value score;
        bool done=false,event=false,closed=false;json::Value events=json::Value::array(),track,stamps=json::Value::array(),convoy=json::Value::array();
        // event: begun as the world event that was due. closed: taken along to a job that is not open to him yet; it counts when somebody it is open to
        // finishes it in the same team.
        // In memory only: the relay's places of the runner (about one a second), the checkpoints the server saw him
        // enter, the finish he entered. A restart abandons a run that has not ended (its evidence is gone).
        std::vector<RelaySample> relay;std::set<std::string> stamped;int64_t finish=0;bool relayLost=false;
    };
    Reply api(World&,const std::string& method,const std::string& call,const std::string& query,const std::string& body,
              const std::string& signer,const std::string& token,const std::string& signature,int64_t serverMs,const AccountSource& source={});
    // The relay's question for a shove or a battery drain: do the rules (`pvp`) of the job with this digest32 allow it.
    bool hostileAllowed(uint32_t digest,bool battery,bool friends) const;
    // Only the authenticated local relay's samples, keyed by account-derived relay id. Never a name or client id.
    void spot(uint64_t relayId,const std::array<double,3>& presenceAt,int64_t serverMs);
    // Who wants to play which job now (the relay's JobJoin without a convoy, under the rule open_play), told in the list for AskSeconds.
    // In memory only. mode: 1 convoy, 2 race, 3 hostile, as the relay's.
    static constexpr int64_t AskSeconds=60;static constexpr size_t AsksMax=64;
    void ask(uint64_t relayId,const std::string& name,uint32_t digest,uint8_t mode,int64_t now);
    void askNoMore(uint64_t relayId,uint32_t digest);
    // Runs under way that take others (their members say so every ten seconds), told in the list as `running` until RunningSeconds after the last.
    static constexpr int64_t RunningSeconds=25;
    void running(uint64_t relayId,const std::string& name,uint32_t digest,uint8_t mode,uint32_t team,int64_t now);
    void ranOut(uint64_t relayId,uint32_t digest,uint32_t team);   // over for him; with the last one the run leaves the list at once
    // The rule job_events: now and then the server asks by itself, for EventSeconds, for the job that waited longest for it (then the most
    // liked). Only with two players or more, and never while a player asks or for a match in which players may be shoved. The name of what
    // it asked for now, "" none. Called every few seconds.
    static constexpr int64_t EventSeconds=120,EventSettleSeconds=180;   // two are here together this long before the first one
    static constexpr uint64_t EventId=UINT64_MAX;
    // The porters of the week (from Monday, UTC), worked out each time from the runs, matches and boards kept anyway. account: whose own row goes with it.
    json::Value week(const Policy&,const std::string& account,int64_t seconds) const;
    // World events: with a job that is fit for one on the list, the rule job_events is a timetable instead: every so many minutes by the
    // server's clock one of those jobs, each in turn. Players sign up before (in memory; the signed-up games bring their players there and begin it, the
    // first on the list first). It is told until EventOnSeconds after its start, then the next one is.
    static constexpr int64_t EventOnSeconds=60,EventLateSeconds=900,EventEarlySeconds=30;static constexpr size_t EventSignedMax=1000;   // Late: a run begun up to so long after counts as the event
    json::Value worldEvent(const Policy&,uint64_t relayId,int64_t seconds);
    bool signUp(const Policy&,int64_t start,uint64_t relayId,const std::string& name,bool on,int64_t seconds);   // false: no such event (any more)
    std::string event(const Policy&,size_t players,int64_t now);
    // A draft tried with others before it is published (job-trial): each account's last one, read by its id and listed by itself (`trials`, not
    // among the jobs), gone TrialSeconds after it was sent. In memory only; no runs, boards or likes.
    static constexpr int64_t TrialSeconds=3*3600;static constexpr size_t TrialsMax=64;static constexpr int64_t TrialEveryMs=5000;
    // Jobs that several players build at the same time (job-build, buildrooms.h): in memory only.
    json::Value listing(const Policy&,const std::string& query="",bool geometry=false) const;
    json::Value snapshot(uint64_t* generation=nullptr) const;   // and the count of changes it holds
    // Lenient below the top level: a damaged entry, run, board row or publish time is skipped (and counted in the answer)
    // instead of refusing the whole world; names, convoys and events past the limits are trimmed.
    size_t restore(const json::Value&);
    uint64_t crewOf(const std::string& account) const {std::lock_guard<std::mutex> g(lock_);const auto* c=crews_.of(account);return c?c->id:0;}   // 0: in none
    std::pair<std::string,std::string> named(const std::string& id) const;   // a job on the list: its name and its author's
    bool dirty() const {std::lock_guard<std::mutex> g(lock_);return bool(dirty_);}
    // The file holds the changes up to `generation` (the count snapshot() gave; by default all of them).
    void saved(uint64_t generation=UINT64_MAX){std::lock_guard<std::mutex> g(lock_);dirty_.savedUpTo(generation);}
private:
    mutable std::mutex lock_;std::map<std::string,Entry> entries_;std::map<std::string,Run> runs_;
    // Points matches (a race job with a `points` objective): what everyone of one start scored. Who won is worked out from it each time, so
    // a result that comes late, or never, cannot leave a wrong winner. By job and digest, the last JobMatchesMax of each.
    struct Player { std::string account,name;int64_t points=0,side=0;bool verified=false; };
    struct Match { std::string mode;int64_t team=0,start=0,when=0;std::vector<Player> players; };
    std::map<std::string,std::vector<Match>> matches_;
    json::Value ladder(const Policy&,const std::string& key,bool sides,size_t shown) const;   // wins, then the best score
    std::map<std::string,std::vector<Run>> boards_;std::map<std::string,int64_t> published_;
    std::map<std::string,int64_t> started_,rewarded_;   // in memory: an account's last run-start and convoy like
    uint64_t nextJob_=1,nextRun_=1;Dirty dirty_;
    Entry& entry(const std::string&);const Version& version(const Entry&,int64_t) const;
    json::Value board(const Policy&,const std::string& job,const std::string& digest,size_t shown=10) const;
    struct Trial {std::string id,name;jobdoc::Document doc;int64_t at=0;};std::map<std::string,Trial> trials_;uint64_t nextTrial_=1;   // at: ms
    BuildRooms rooms_;
    struct Under {std::string name;uint8_t mode=0;int64_t since=0,at=0;std::map<uint64_t,int64_t> who;};std::map<std::pair<uint32_t,uint32_t>,Under> under_;   // by convoy and digest
    struct Ask {std::string name;uint32_t digest=0;uint8_t mode=0;int64_t at=0;};std::map<uint64_t,Ask> asks_;std::map<std::string,int64_t> eventAt_;int64_t eventUntil_=0,eventNext_=0,eventTwo_=0;
    // The job of the day (UTC), the same for everyone and after a restart: which one is worked out from the day, its board from the runs since it began.
    json::Value today(const Policy&,int64_t seconds) const;
    // What everybody did from one moment (ms) to another, by account.
    struct Did { std::string name;int64_t jobs=0,wins=0,best=0,made=0,events=0,when=0,standing=0,crew=0;std::set<std::string> done;int64_t points() const {return jobs*WeekJob+wins*WeekWin+best*WeekBest+made+events*WeekEvent;} };
    std::map<std::string,Did> did(const Policy&,int64_t from,int64_t until,std::array<lands::Points,lands::Count>* land=nullptr) const;   // land: what each side did in each land
    // For good, by account: jobs, wins, best runs, runs of others of his own jobs, world events; of the days closed and of careerDay_ (days since 1970).
    // And whose side he is on, since when (seconds, 0 never), what he did for each side; and the jobs he finished, for those that open after another.
    struct Career { std::string name;std::array<int64_t,5> past{},today{};std::string side;int64_t since=0,earnedToday=0;std::array<int64_t,3> earned{};std::set<std::string> done;int64_t goals=0,goalWeek=0; };   // goals: of the week, those he helped to reach (common/weekgoal.h); goalWeek: the last of them
    struct Goal { int64_t week=0,target=0,points=0,met=0; };                       // week: its Monday, days since 1970; points: the most it came to; met: when it was reached (seconds), 0 not yet
    void together(const Policy&,int64_t seconds);
    void reach(const Policy&,int64_t seconds);
    void ready(const Policy&,int64_t now);std::string readyFor_;                    // the jobs that come with the server (ready_world.h), as these rules want them; readyFor_: the rules looked at last
    static int64_t standing(const Career&,size_t side);
    json::Value sideView(const Career&,int64_t seconds) const;
    std::string locked(const Entry&,const std::string& account) const;   // "faction", "after", or "" for who may play it
    std::map<std::string,Career> careers_;int64_t careerDay_=0;Goal goal_;
    Crews crews_;std::map<std::string,int64_t> crewMade_;                                                // crews.h; Did::crew: what somebody did since he joined his
    json::Value crews(const Policy&,const std::map<std::string,PorterFacts>&,const std::string& account,int64_t seconds) const;
    void tally(const Policy&,int64_t seconds);
    std::vector<const Entry*> fit() const;                                         // the jobs for world events, by id
    struct Signed { std::string job;std::vector<std::pair<uint64_t,std::string>> who; };std::map<int64_t,Signed> events_;   // by start (seconds): the job once it was told, who comes
    Signed* eventAt(const Policy&,int64_t start);
    json::Value porters(const std::map<std::string,PorterFacts>&,const std::string& account,bool others,int64_t seconds) const;
    json::Value listingLocked(const Policy&,const std::string&,bool,const std::string& account={}) const;
    json::Value runView(const Run&,bool privateData=false) const;
    void prune(int64_t now);
    void purge(const std::string& job);                 // a removed entry gone with its runs and boards
    size_t documentBytes(const std::string& account) const;   // every version's text and signature ("" all authors)
    void boardRows();                                   // JobBoardRowsMax on all boards: the oldest rows go
};
bool jobCall(const std::string&);
}
