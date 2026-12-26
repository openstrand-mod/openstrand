#pragma once
// The mod's side of the server's jobs (world/README.md "Jobs (`/coop/job*`)", docs/reference/features/jobs.md "Interfaces as built:
// the server"): the server's job policy over the config, the list, a published job fetched by id, and one run's
// reports (job-run-start at the go with the convoy id, its events at most EventsPerCall a call and one call a second,
// the result once with its DJT1 track; the referee's verdict back). Pure but for the Worker, a thread that sends the
// calls in order (the game thread never waits on the server). The job token goes in X-Coop-Job-Token.
#include "../common/factions.h"
#include "../common/lands.h"
#include "../common/porterlevel.h"
#include "../common/weekgoal.h"
#include "jobaction.h"
#include "jobs.h"
#include "passers.h"
#include "places.h"
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <map>
#include <optional>
#include <string>
#include <thread>
#include <vector>
namespace mod::jobclient {
constexpr size_t EventsPerCall=64;constexpr uint64_t EventEveryMs=1100;   // the server: 64 a call, one call a second
constexpr unsigned CallMs=3000;                                           // to connect and for each read
struct Request { std::string tag,method,path,body; };    // path below the server's API base (core/api.h)
struct Answer { int status=0;std::string body; };         // status 0: no answer
// The server's job policy (GET jobs "policy").
struct Policy { std::string jobs="everyone";jobs::Tier actions=jobs::Tier::Boss;bool saves=false,fallback=false,board=true,hostile=false;
    hostiledmg::Level damage=hostiledmg::Level::Stamina;float hitCap=hostiledmg::AmountCap,budget=hostiledmg::BudgetPerWindow,roundBlood=0; };   // hostile, damage, hitCap, budget: the server's `hostile`, `hostile_damage`, `hostile_hit_cap`, `hostile_budget` (an older server says none of the last three: stamina)
std::optional<Policy> policyOf(const std::string& body);
// The facts the gates use, with the server's policy over the config's when the server said it.
void apply(const std::optional<Policy>&,jobaction::Facts&);
struct Listed { std::string id,name,digest,tier;unsigned version=0;int64_t runs=0,likes=0;std::vector<std::string> modes,traps;
    // For the job finder (finder.h): match: played for points, with its ladder's first; best: the board's fastest. place: it has a start.
    std::string text,author,best;bool match=false,place=false,trial=false,shoot=false;unsigned teamMin=1,teamMax=8,region=0;double lengthM=0;int64_t published=0;jobs::Point at{};
    bool today=false;int64_t todayLeft=0,todayPlayers=0;std::string todayBest;   // the job of the day: seconds left of it, who played it today, and the best of them
    int side=-1;std::string after,afterName,locked;bool mine=false; };   // for one side only; opens after that job (id, name); locked: "faction" or "after", why he may not play it yet
struct Asking { uint64_t player=0;std::string name,mode;uint32_t digest=0;int64_t ago=0;bool event=false;
    uint32_t team=0;int64_t since=0;unsigned players=0; };   // team: not a wish but a run under way that takes others, its convoy; since: for so many seconds   // who wants to play what (the rule open_play); event: the server itself invites everyone (job_events)
std::vector<Asking> askingOf(const std::string& body);
struct Building { std::string id,name,by;unsigned building=0; };           // a job that players build together now (buildalong.h): whoever wants may build along
std::vector<Building> buildingOf(const std::string& body);
std::vector<Listed> listOf(const std::string& body);
// The porters of the week: the ten best, and this player's own row wherever it is.
struct Porter { uint64_t id=0;unsigned place=0;std::string name;int64_t points=0,jobs=0,wins=0,best=0,made=0;bool mine=false; };
struct Goal { int64_t points=0,target=0,helped=0;bool met=false,me=false; };   // the goal of the week (common/weekgoal.h); target 0: a server without one; helped: how many brought something in; me: he did
struct Week { std::vector<Porter> rows;Goal goal;int64_t left=0,players=0;bool sided=false;std::array<std::pair<int64_t,int64_t>,factions::Count> sides{};std::array<int,lands::Count> held=nobodys(); static std::array<int,lands::Count> nobodys(){std::array<int,lands::Count> a{};a.fill(-1);return a;} };   // held: which side holds each land (../common/lands.h), -1 nobody; left: seconds; sided: a server with sides (../common/factions.h), what each did this week and how many players
// The place a player has this week, as his name tag and his card say it: "1st this week"; "" beyond the third, or not known.
std::string medalOf(const std::optional<Week>&,uint64_t id);
std::optional<Week> weekOf(const std::string& body);                  // nothing: a server without it
// The porter level (../common/porterlevel.h): his own with all he did here, everybody's who is here now, and the ten who did most.
struct OnSide { int side=-1;int64_t standing=0; };                       // whose side somebody is on (-1 nobody's) and what they did for it
struct Standing { int64_t points=0;OnSide his;int64_t changeIn=0;std::map<uint64_t,OnSide> sides;std::map<uint64_t,std::string> marks;porterlevel::Deeds deeds{};bool me=false;std::map<uint64_t,int64_t> here;std::vector<Porter> best; };
// The crews of the server (world/crews.h): his own with everybody in it and who waits for his answer when he leads it, those that asked him along, those that did most this week.
struct Crew { uint64_t id=0,lead=0;std::string name,mark,by;bool open=true,asked=false;int64_t players=0,here=0,points=0; };   // lead: who leads it; by: who asked him along; asked: he waits for its answer
struct Mate { uint64_t id=0;std::string name;bool here=false,lead=false;int64_t points=0; };
struct Crews { std::optional<Crew> mine;bool leads=false;int64_t place=0;std::vector<Mate> mates;std::vector<std::pair<uint64_t,std::string>> asks;std::vector<Crew> rows,invites; };
std::optional<Crews> crewsOf(const std::string& body);                    // nullopt: a server without them
std::string rankText(const OnSide&);                                  // "Raider", "" for nobody's
std::optional<Standing> standingOf(const std::string& body);          // nothing: a server without it
// The next world event (docs/reference/features/world-events.md): at: when it begins by this game's clock (ms); who: whoever signed up, the first first (the first 32 of `signedUp`).
struct WorldEvent { std::string id,name,digest,mode="coop";int64_t start=0;uint64_t at=0;unsigned signedUp=0;bool me=false;std::vector<std::pair<uint64_t,std::string>> who; };
// The places that stay in the server's world (places.h). same: nothing changed since the answer whose number was sent along, `all` is empty then.
struct PlacesAnswer { int64_t serial=0,homes=0;bool same=false,owner=false;std::vector<places::Listed> all; };
struct WalksAnswer { int64_t now=0,most=0;std::vector<passers::Way> ways; };
std::optional<WalksAnswer> walksOf(const std::string& body);                  // the paths people walk on near him
std::string walkText(unsigned region,const std::vector<jobs::Point>&);        // one he walked, as it is sent
std::optional<PlacesAnswer> placesOf(const std::string& body);
std::optional<places::Listed> placeOf(const std::string& body);               // one of them: what a put answers, and with `job` what a fetch does
std::optional<WorldEvent> eventOf(const std::string& body,uint64_t now);   // nothing: none is planned
std::string levelText(int64_t points);                                // "Level 12, Courier"
struct Got { std::string job,digest,paste;bool mine=false; };             // job: the canonical document as JSON text
std::optional<Got> jobOf(const std::string& body,std::string* why=nullptr);
inline bool trialId(const std::string& id){return id.rfind("try",0)==0;}   // a draft tried with others: nobody's published job, so no runs are told, no board, no like
bool serverId(const std::string& id);                     // a published job's id (12 of the server's base32)
struct Verdict { std::string verdict,reason;int64_t place=0,likes=0;std::vector<std::string> convoy; };
std::optional<Verdict> verdictOf(int status,const std::string& body);
std::string text(const Verdict&);                         // what the player reads: "Number 1 on this server. 2 likes"; how it was checked is only in the log
std::string errorOf(const std::string& body);             // the server's {"error": ...}, or ""

// One run's reports. The caller sends what next() gives and hands its answer to answer(). A call with no answer, a 429
// or a 5xx is sent again with what it carried: after EventEveryMs, twice that after a second failure in a row, up to
// BackoffMax times EventEveryMs. Another refusal (400, 403) is final.
constexpr unsigned BackoffMax=64;
uint64_t backoff(unsigned fails);         // the wait after `fails` failures in a row (0: none)
class Reporter {
public:
    Reporter(std::string id,unsigned version,std::string digest,std::string mode,uint32_t team);
    explicit Reporter(const jobs::Runner&);   // free starts report team 0; relay convoy ids also exist for free starts
    void event(const jobs::TeamEvent&,uint64_t ms);       // the runner's own events, ms on the run's clock
    void end(const std::string& outcome,uint64_t ms,const std::string& track,const std::string& score="null");   // finished, failed, abandoned
    void side(unsigned n){side_=n;}   // his team in a points match
    std::optional<Request> next(uint64_t now);            // nothing while a call is out, or nothing to send yet
    void answer(const Request&,const Answer&,uint64_t now);
    bool done() const {return done_;}
    const std::string& run() const {return run_;}
    const std::optional<Verdict>& verdict() const {return verdict_;}
    const std::string& refused() const {return refused_;}  // the start refused (403 ...): why
    size_t queued() const {return events_.size();}
    uint64_t sent() const {return sentEvents_;}
private:
    std::string id_,digest_,mode_;unsigned version_;uint32_t team_;
    std::string run_,refused_,outcome_,track_,score_="null";uint64_t ms_=0,lastEvents_=0,sentEvents_=0,resultAt_=0;unsigned side_=0;
    unsigned eventFails_=0,resultFails_=0;   // calls in a row with no answer, 429 or 5xx: each waits twice as long (Backoff)
    bool startSent_=false,busy_=false,ended_=false,resultSent_=false,done_=false;
    struct E { jobs::TeamEvent e;uint64_t ms; };std::deque<E> events_;std::vector<E> out_;
    std::optional<Verdict> verdict_;
    std::string batch(size_t most);
};
// The reports of the loaded run, one report at a time (mod.cpp's jobReports, every tick, also with no job loaded): a
// report starts when a published job's run is under way, takes the runner's own events and ends with the run, or as
// abandoned once the run it was for is gone (unloaded, another job loaded). The run is named by the glue's serial
// (jobrunner::Glue::serial), never by the runner's address: the next job's runner may be made at the same address.
class Reports {
public:
    struct Tick { std::vector<std::string> notes;std::optional<Request> post;std::optional<std::string> verdict; };   // verdict: for this run's caption
    // r: the loaded runner (nullptr: none); own: its events taken this tick; track: the run's DJT1 text, asked at its end.
    Tick tick(const jobs::Runner* r,uint64_t serial,const std::vector<std::pair<jobs::TeamEvent,uint64_t>>& own,const std::function<std::string()>& track,uint64_t now,const std::string& score="null");
    void answer(const Request& q,const Answer& a,uint64_t now){if(report_)report_->answer(q,a,now);}
    const Reporter* reporter() const {return report_.get();}
private:
    std::unique_ptr<Reporter> report_;uint64_t serial_=0;const jobs::Runner* for_=nullptr;bool ended_=false,told_=false;
    bool same(const jobs::Runner* r,uint64_t serial) const;
};
// The calls on a thread of their own, in order. send(request) is the HTTP exchange in the mod, a test's function in a test.
// Nothing is dropped: a call posted while QueueMax wait is answered at once with status 0 (no answer), so a caller
// waiting for its answer (a Reporter) always gets one.
constexpr size_t QueueMax=64;
class Worker {
public:
    explicit Worker(std::function<Answer(const Request&)> send);
    ~Worker();
    void post(Request);
    std::vector<std::pair<Request,Answer>> take();
    size_t pending() const;
private:
    void run();
    std::function<Answer(const Request&)> send_;mutable std::mutex lock_;std::condition_variable wake_;
    std::deque<Request> in_;std::vector<std::pair<Request,Answer>> out_;bool stop_=false,sending_=false;std::thread thread_;
};
}
