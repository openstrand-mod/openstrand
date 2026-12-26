#include "jobs.h"
#include "../common/factions.h"
#include "../common/weekgoal.h"
#include "ready_world.h"
#include "api.h"
#include "../mod/route.h"   // the document's name rule and the track's base32
#include "../mod/jobs.h"    // digest32: the relay names a job by its digest's first four bytes
#include "../common/utf8.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
namespace world {
namespace {
using json::Value;
constexpr size_t JobBodyValues=262144;   // a job call's body (up to 1 MB with a run's track): its values at most
[[noreturn]] void fail(int status,const std::string& why){throw Refused(status,why);}
Reply ok(const Value& v){return {200,v.dump()};}
Reply error(int status,const std::string& why){auto v=Value::object();v.set("status",std::to_string(status));v.set("code",status);v.set("message",why);return {status,v.dump()};}
void fields(const Value& v,std::initializer_list<const char*> names){
    if(!v.isObject())fail(400,"body is a JSON object");
    std::set<std::string> seen;
    for(const auto& m:v.members()){
#ifndef MUTANT_JOB_FIELDS
        if(std::find(names.begin(),names.end(),m.first)==names.end()||!seen.insert(m.first).second)fail(400,"unknown or repeated field "+m.first);
#endif
    }
    (void)names;(void)v;
}
std::string str(const Value& v,const char* key,size_t most=96,bool empty=false){
    const auto& x=v.get(key);if(!x.isString()||x.string().size()>most||(!empty&&x.string().empty()))fail(400,std::string(key)+" is text");return x.string();
}
int64_t number(const Value& v,const char* key,int64_t low,int64_t high){
    const auto& x=v.get(key);if(!x.isInt()||x.integer()<low||x.integer()>high)fail(400,std::string(key)+" is an integer in range");return x.integer();
}
int unhex(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
std::map<std::string,std::string> queryFields(const std::string& q){
    std::map<std::string,std::string> out;std::istringstream in(q);std::string part;
    while(std::getline(in,part,'&')){auto eq=part.find('=');auto key=part.substr(0,eq);std::string value;
        if(eq!=std::string::npos)for(size_t i=eq+1;i<part.size();++i){if(part[i]=='%'&&i+2<part.size()&&unhex(part[i+1])>=0&&unhex(part[i+2])>=0){value+=char(unhex(part[i+1])*16+unhex(part[i+2]));i+=2;}else value+=part[i]=='+'?' ':part[i];}
        if(key.empty()||!out.emplace(key,value).second)fail(400,"bad or repeated query field");}
    return out;
}
int64_t queryInt(const std::string& s){
    if(s.empty()||s.size()>9||s.find_first_not_of("0123456789")!=std::string::npos)fail(400,"invalid version");
    return std::stoll(s);
}
double queryReal(const std::string& s){
    size_t end=0;double v=0;try{v=std::stod(s,&end);}catch(...){fail(400,"invalid coordinates");}
    if(end!=s.size()||!std::isfinite(v)||std::abs(v)>1000000)fail(400,"invalid coordinates");
    return v;
}
int tier(const std::string& s){return s=="message"?0:s=="weather"?1:s=="enemies"?2:s=="boss"?3:99;}
void allowed(const Policy& p,const jobdoc::Document& d){
#ifndef MUTANT_JOB_TIER
    if(tier(d.tier)>tier(p.jobActions))fail(403,"job exceeds this server's job_actions tier");
#endif
#ifndef MUTANT_JOB_SAVES
    if(d.saves&&p.jobSaves!="on")fail(403,"job writes saves; job_saves is off");
#endif
#ifndef MUTANT_JOB_FALLBACK
    if(d.fallback&&p.jobFallback!="on")fail(403,"temporary private-room replay fallback is off (job_fallback)");
#endif
    (void)p;(void)d;
}
std::array<double,3> point(const Value& v){return {v.items().at(0).real(),v.items().at(1).real(),v.items().at(2).real()};}
double distance(const std::array<double,3>& a,const std::array<double,3>& b){double n=0;for(size_t i=0;i<3;++i)n+=(a[i]-b[i])*(a[i]-b[i]);return std::sqrt(n);}
bool inside(const Value& zone,const std::array<double,3>& at){
    if(zone.get("at").items().size()!=3)return false;
    const auto centre=point(zone.get("at"));
    return std::hypot(centre[0]-at[0],centre[2]-at[2])<=zone.get("radius").real();
}
// The runner was at this checkpoint, or on his way between two of the relay's places (about a second apart) through its gate. Generous: it is
// a time to look at, the run is judged by its track.
bool passed(const Value& zone,const std::array<double,3>* from,const std::array<double,3>& at,int64_t ms){
    const auto& g=zone.get("gate");if(!g.isObject())return inside(zone,at);
    if(!from||zone.get("at").items().size()!=3)return false;
    const auto c=point(zone.get("at"));mod::gate::Gate gate;gate.on=true;gate.yaw=unsigned(g.get("yaw").integer());gate.tilt=unsigned(g.get("tilt").integer());gate.up=unsigned(g.get("up").integer());
    const auto p=[](const std::array<double,3>& a){return mod::route::Point{a[0],a[1],a[2]};};
    return mod::gate::through(p(c),zone.get("radius").real(),gate,p(*from),p(at),uint64_t(std::max<int64_t>(ms,0)),4+distance(*from,at)*.15);}
// The quickest a job may be done, metres a second along it: with jets and launch pads there is hardly one.
double quickest(const jobdoc::Document& d){return d.swift?mod::gate::SpeedMost:60.0;}
std::string key(const std::string& id,const std::string& digest){return id+":"+digest;}
// What a runner and the launcher are told of this server's rules for jobs (the mod's config job_actions and job_saves,
// and whether its arena fallback may run here).
Value policyView(const Policy& p){auto v=Value::object();v.set("jobs",p.jobs);v.set("job_actions",p.jobActions);v.set("job_saves",p.jobSaves);v.set("job_fallback",p.jobFallback);v.set("job_board",p.jobBoard);v.set("hostile",p.hostile);v.set("hostile_damage",p.hostileDamage);v.set("hostile_hit_cap",p.hostileHitCap);v.set("hostile_budget",p.hostileBudget);v.set("hostile_round_blood",p.hostileRoundBlood);return v;}
// A race or a hostile race: independent progress, the referee's stamps rank it.
bool racing(const std::string& mode){return mode=="race"||mode=="hostile";}
// Owner decision: a public server's race boards rank only relay-verified runs; a friends server shows every run.
bool ranked(const Policy& p,const Jobs::Run& r){
#ifndef MUTANT_JOB_PUBLIC_BOARD
    if(p.preset=="public"&&racing(r.mode)&&r.verdict!="verified")return false;
#else
    (void)p;(void)r;
#endif
    return true;}
// Of a board only the best run of each mode keeps its track, for `job-best`: the first row, and the first the relay saw (a public server's best).
void bestTracks(std::vector<Jobs::Run>& rows){
    std::set<std::string> any,seen;for(auto& r:rows){const bool first=any.insert(r.mode).second,sure=r.verdict=="verified"&&seen.insert(r.mode).second;if(!first&&!sure)r.track=Value();}}
// Event kinds by name, in mod::jobs::EventKind's order (1..11), and the points of a match (16); the traps' (12..15) stay in the convoy.
bool eventKind(const std::string& k){
    using mod::jobs::EventKind;   // the runner's own names: what a game never reports is refused
    for(unsigned i=1;i<=mod::jobs::EventKindLast;++i)if(!mod::jobs::convoyOnly(EventKind(i))&&k==mod::jobs::eventName(EventKind(i)))return true;
    return false;}
std::string newId(uint64_t n){const char* digits="0123456789abcdefghjkmnpqrstvwxyz";std::string out(12,'0');for(size_t i=12;i>0;){out[--i]=digits[n&31];n>>=5;}return out;}
// A player's name as a job document, a run and a convoy row take it (mod::route::nameText: 1..24 characters
// that show, no space at either end): other characters dropped, spaces at the ends cut, "Porter" when nothing is left.
std::string jobName(const std::string& raw){
    const std::string s=unicode::playerTextOf(raw,mod::route::AuthorMax);
#ifndef MUTANT_JOB_NAME
    if(!mod::route::nameText(s,mod::route::AuthorMax,false))return "Porter";
#endif
    return s;
}
// A run's events: every one checked, the first JobEventsKept kept; the sequence (1..JobEventsMax) bounds how many.
void eventBatch(Jobs::Run& r,const Value& events,int64_t now,bool finishing){
    if(!events.isArray()||events.items().size()>JobEventBatchMax)fail(400,"too many events");
#ifndef MUTANT_JOB_EVENT_RATE
    if(!finishing&&r.lastEvent&&now-r.lastEvent<JobEventEveryMs)fail(429,"one event call a second");
#endif
    for(auto e:events.items()){
        // The runner's events (mod/jobs.h EventKind, named): its sequence (per player and run, from 1), the kind, the
        // argument as the convoy's JobEvent carries it, and the run's clock.
        fields(e,{"seq","kind","arg","ms"});
        const auto seq=number(e,"seq",1,int64_t(JobEventsMax)),ms=number(e,"ms",0,JobRunMaxMs);number(e,"arg",0,65535);
        if(!eventKind(str(e,"kind",16)))fail(400,"unknown event kind");
#ifndef MUTANT_JOB_EVENT_ORDER
        if(seq<=r.lastSeq||ms<r.lastClient||now<r.start||ms>now-r.start+3000)fail(403,"events out of order or ahead of server clock");
#endif
        r.lastSeq=seq;r.lastClient=ms;e.set("server_ms",now);
        if(e.get("kind").string()=="points"){r.points=std::max(r.points,e.get("arg").integer());continue;}   // only the last of them matters
#ifndef MUTANT_JOB_EVENTS_KEPT
        if(r.events.items().size()<JobEventsKept)
#endif
        r.events.push(e);
    }
    if(!finishing)r.lastEvent=now;
}
Value checkedScore(const Value& v,const Jobs::Run& r,int64_t elapsed){
    if(v.isNull())return v;   // old clients and old worlds
    if(r.mode!="hostile")fail(400,"a hostile score belongs to a hostile run");
    fields(v,{"hits_landed","hits_taken","boss_damage_milli","boss_total_milli","boss_share_bp","ms"});
    const auto ms=number(v,"ms",0,JobRunMaxMs),landed=number(v,"hits_landed",0,30000),taken=number(v,"hits_taken",0,5000);
    const auto own=number(v,"boss_damage_milli",0,100000000),total=number(v,"boss_total_milli",0,100000000);
#ifndef MUTANT_JOB_SCORE_BOUNDS
    if(ms!=r.ms||ms>elapsed+3000||landed>1+ms/1500||taken>1+ms/10000||own>total)fail(403,"hostile score outside run bounds");
#else
    (void)elapsed;
#endif
    auto score=v;
    if(!v.get("boss_share_bp").isNull()){
        number(v,"boss_share_bp",0,10000);if(!total)fail(400,"boss share needs observed damage");
        score.set("boss_share_bp",own*10000/total);
    }else if(own||total)fail(400,"observed boss damage needs its share");
    return score;
}
Value runSaved(const Jobs::Run& r){
    Value v=Value::object();v.set("id",r.id);v.set("job",r.job);v.set("account",r.account);v.set("name",r.name);v.set("version",r.version);v.set("digest",r.digest);v.set("mode",r.mode);v.set("team",r.team);v.set("start",r.start);
    v.set("last_event",r.lastEvent);v.set("last_seq",r.lastSeq);v.set("last_client",r.lastClient);v.set("done",r.done);v.set("outcome",r.outcome);v.set("verdict",r.verdict);v.set("ms",r.ms);v.set("when",r.when);v.set("events",r.events);v.set("track",r.track);v.set("stamps",r.stamps);
    v.set("reason",r.reason);v.set("convoy",r.convoy);v.set("score",r.score);if(r.event)v.set("event",true);if(r.closed)v.set("closed",true);return v;
}
// The worst case of what the world file keeps of jobs, every limit full, in bytes of JSON (generous per field): it must
// leave the rest of the world room under MaxWorldFileBytes, which loadWorld refuses to read past.
constexpr size_t RunBytes=1792+JobEventsKept*112+201*64+JobConvoyMax*(4*mod::route::AuthorMax+8);   // fields, events, stamps, convoy
constexpr size_t JobsBytesWorst=JobDocumentBytesMax+JobsMax*(512+JobLikesMax*80)+JobsMax*JobVersionsMax*256   // documents, entries, likes
    +JobRunsMax*(RunBytes+JobTrackBytes)+JobActiveMax*RunBytes+JobBoardRowsMax*(1792+JobConvoyMax*(4*mod::route::AuthorMax+8))
    +JobMatchRows*(256+224)                                                                                      // points matches
    +MaxAccounts*96;                                                                                            // publish times
static_assert(JobsBytesWorst<=MaxWorldFileBytes/20*7,"jobs could fill the world file past what loadWorld reads");
}
// The relay's question for a hostile action (relay.h, hostileAction): does the job the sender runs, known by its digest's
// first four bytes, allow it. A published job with `pvp` rules allows the actions it lists and never one between friends;
// one without rules (`pvp` null) and a job this server does not hold allow the shove only, and leave friends to the
// policy `friendly_fire`. Two documents with the same four bytes: every one of them must allow it.
bool Jobs::hostileAllowed(uint32_t digest,bool battery,bool friends) const {
    std::lock_guard<std::mutex> g(lock_);
#ifndef MUTANT_JOB_HOSTILE_RULES
    bool found=false;
    for(const auto& [id,e]:entries_)if(!e.removed)for(const auto& v:e.versions){
        if(mod::jobs::digest32(v.doc.digest)!=digest)continue;
        const auto& p=v.doc.value.get("pvp");
        if(p.isNull()){if(battery)return false;continue;}
        bool listed=false;for(const auto& a:p.get("actions").items())if(a.isString()&&a.string()==(battery?"battery":"shove"))listed=true;
        if(!listed||friends)return false;
        found=true;}
    return found||!battery;
#else
    (void)digest;(void)battery;(void)friends;return true;   // the mutant: any action, whatever the job says
#endif
}
bool jobCall(const std::string& c){return c=="jobs"||c=="job"||c=="job-best"||c=="job-publish"||c=="job-trial"||c=="job-build"||c=="job-remove"||c=="job-like"||c=="job-token"||c=="job-faction"||c=="job-crew"||c=="job-run-start"||c=="job-run-event"||c=="job-run-result"||c=="job-board"||c=="job-runs"||c=="job-event";}
Jobs::Entry& Jobs::entry(const std::string& id){auto i=entries_.find(id);if(i==entries_.end())fail(404,"unknown job");return i->second;}
const Jobs::Version& Jobs::version(const Entry& e,int64_t n) const {
    if(n==0&&!e.versions.empty())return e.versions.back();
    for(const auto& v:e.versions)if(v.doc.value.get("version").integer()==n)return v;
    fail(404,"unknown job version");
}
Value Jobs::runView(const Run& r,bool priv) const {
    auto v=Value::object();v.set("run",r.id);v.set("id",r.job);v.set("version",r.version);v.set("digest",r.digest);v.set("mode",r.mode);v.set("team",r.team);v.set("name",r.name);v.set("server_ms",r.start);
    v.set("outcome",r.outcome);v.set("ms",r.ms);v.set("verified",r.verdict=="verified");v.set("verdict",r.verdict);v.set("when",r.when);v.set("done",r.done);
    if(r.mode=="hostile")v.set("score",r.score);
    if(r.mode=="coop")v.set("convoy",r.convoy);
    if(!r.reason.empty())v.set("reason",r.reason);
    if(priv){v.set("events",r.events);v.set("track",r.track);v.set("stamps",r.stamps);}return v;
}
namespace {
// The `points` objective of a job's document (its first stage), null none.
Value pointsRule(const Value& d){for(const auto& s:d.get("stages").items()){for(const auto& o:s.get("objectives").items())if(o.has("points"))return o.get("points");break;}return Value();}
}
Value Jobs::ladder(const Policy& p,const std::string& k,bool sides,size_t shown) const {
    struct Row { std::string name;int64_t wins=0,played=0,best=0,when=0; };std::map<std::string,Row> rows;
    const auto found=matches_.find(k);
    if(found!=matches_.end())for(const auto& m:found->second){
        std::map<std::string,int64_t> sum;auto of=[&](const Player& x){return sides?std::to_string(x.side):x.account;};
        std::vector<const Player*> in;for(const auto& x:m.players)if(p.preset!="public"||x.verified)in.push_back(&x);
        for(const auto* x:in)sum[of(*x)]+=x->points;
        int64_t top=0;for(const auto& s:sum)top=std::max(top,s.second);
        int first=0;for(const auto& s:sum)first+=s.second==top;
        for(const auto* x:in){auto& r=rows[x->account];++r.played;r.best=std::max(r.best,x->points);if(m.when>=r.when){r.when=m.when;r.name=x->name;}
            r.wins+=sum.size()>1&&top>0&&first==1&&sum[of(*x)]==top;}}   // alone nobody wins, nor in a draw
    std::vector<std::pair<std::string,Row>> l(rows.begin(),rows.end());
    std::sort(l.begin(),l.end(),[](const auto& a,const auto& b){return a.second.wins!=b.second.wins?a.second.wins>b.second.wins:a.second.best!=b.second.best?a.second.best>b.second.best:a.second.played!=b.second.played?a.second.played<b.second.played:a.first<b.first;});
    auto out=Value::array();for(const auto& [account,r]:l){if(out.items().size()>=shown)break;auto v=Value::object();v.set("place",int64_t(out.items().size()+1));v.set("account",account);v.set("name",r.name);v.set("wins",r.wins);v.set("played",r.played);v.set("best",r.best);out.push(v);}
    return out;}
Value Jobs::board(const Policy& p,const std::string& id,const std::string& digest,size_t shown) const {
    auto out=Value::object(),rows=Value::array();out.set("id",id);out.set("digest",digest);out.set("on",p.jobBoard=="on");
    auto b=boards_.find(key(id,digest));
#ifndef MUTANT_JOB_BOARD_OFF
    if(p.jobBoard=="on"&&b!=boards_.end())
#else
    if(b!=boards_.end())
#endif
    for(const auto& r:b->second){
        if(!ranked(p,r))continue;
        auto v=runView(r);v.set("place",int64_t(rows.items().size()+1));rows.push(v);if(rows.items().size()>=shown)break;
    }
    out.set("board",rows);
    if(const auto e=entries_.find(id);e!=entries_.end()&&!e->second.removed)for(const auto& v:e->second.versions)if(v.doc.digest==digest){const auto rule=pointsRule(v.doc.value);
        if(!rule.isNull())out.set("ladder",p.jobBoard=="on"?ladder(p,key(id,digest),rule.get("teams").integer()>1,shown):Value::array());
        break;}
    return out;
}
Value Jobs::today(const Policy& p,int64_t seconds) const {
    const int64_t day=seconds/86400,from=day*86400*1000;const Entry* pick=nullptr;uint32_t of=0;bool settled=false;
    for(const auto& [id,e]:entries_){if(e.removed||e.versions.empty()||e.versions.back().doc.value.has("faction")||e.versions.back().doc.value.has("after"))continue;   // the job of the day is for everybody
        const bool before=e.versions.front().when<from;const std::string of_=std::to_string(day)+":"+id;const uint32_t h=mod::route::crc32(reinterpret_cast<const uint8_t*>(of_.data()),of_.size());   // one published today does not take the day over
        if(!pick||(before&&!settled)||(before==settled&&h<of)){pick=&e;of=h;settled=before;}}
    if(!pick)return Value();
    const auto& doc=pick->versions.back().doc;const auto rule=pointsRule(doc.value);const bool points=!rule.isNull();
    struct Row { std::string name;int64_t score=0,when=0; };std::map<std::string,Row> rows;
    auto take=[&](const std::string& account,const std::string& name,int64_t score,int64_t when){auto& r=rows[account];if(!r.when||(points?score>r.score:score<r.score))r={name,score,when};};
    if(points){if(const auto m=matches_.find(key(pick->id,doc.digest));m!=matches_.end())for(const auto& x:m->second)if(x.when>=from)for(const auto& q:x.players)if(p.preset!="public"||q.verified)take(q.account,q.name,q.points,x.when);}
    else for(const auto& [id,r]:runs_)if(r.job==pick->id&&r.digest==doc.digest&&r.done&&r.outcome=="finished"&&r.verdict!="refused"&&r.when>=from&&ranked(p,r))take(r.account,r.name,r.ms,r.when);
    std::vector<Row> l;for(auto& x:rows)l.push_back(x.second);std::sort(l.begin(),l.end(),[&](const Row& a,const Row& b){return a.score!=b.score?points?a.score>b.score:a.score<b.score:a.when<b.when;});
    auto out=Value::object(),board=Value::array();out.set("id",pick->id);out.set("left",std::max<int64_t>(0,(day+1)*86400-seconds));out.set("players",int64_t(l.size()));
    if(p.jobBoard=="on")for(const auto& r:l){if(board.items().size()>=3)break;auto v=Value::object();v.set("name",r.name);v.set(points?"points":"ms",r.score);board.push(v);}
    out.set("board",board);return out;}
Value Jobs::week(const Policy& p,const std::string& account,int64_t seconds) const {
    const int64_t day=seconds/86400,monday=(day+3)/7*7-3;                     // 1970 began on a Thursday
    const auto rows=did(p,monday*86400*1000,INT64_MAX);
    std::vector<std::pair<std::string,Did>> l(rows.begin(),rows.end());l.erase(std::remove_if(l.begin(),l.end(),[](const auto& x){return x.second.points()<=0;}),l.end());
    std::sort(l.begin(),l.end(),[](const auto& a,const auto& b){return a.second.points()!=b.second.points()?a.second.points()>b.second.points():a.second.when!=b.second.when?a.second.when<b.second.when:a.first<b.first;});
    auto view=[&](size_t i){const auto& r=l[i].second;auto v=Value::object();v.set("place",int64_t(i+1));v.set("name",r.name);v.set("points",r.points());v.set("jobs",r.jobs);v.set("wins",r.wins);v.set("best",r.best);v.set("made",r.made);v.set("events",r.events);
        identity::PublicKey pub{};if(identity::keyOf(l[i].first,pub))v.set("id",std::to_string(identity::relayId(pub)));return v;};   // id: his number on the relay, for his name tag
    auto out=Value::object(),list=Value::array();out.set("left",(monday+7)*86400-seconds);out.set("players",int64_t(l.size()));
    for(size_t i=0;i<l.size();++i){if(i<10)list.push(view(i));if(!account.empty()&&l[i].first==account)out.set("me",view(i));}
    out.set("rows",list);
    // What all of them do together (common/weekgoal.h).
    if(goal_.week==monday){auto v=Value::object();const auto me=rows.find(account);v.set("points",goal_.points);v.set("target",goal_.target);v.set("met",goal_.met>0);v.set("helped",int64_t(l.size()));v.set("me",me!=rows.end()&&me->second.points()>0);out.set("goal",v);}
    // The sides' week: what their players did for them since Monday.
    std::array<std::pair<int64_t,int64_t>,factions::Count> sides{};for(const auto& [who,d]:rows)if(d.standing>0)if(const auto c=careers_.find(who);c!=careers_.end())if(const int s=factions::index(c->second.side);s>=0){sides[size_t(s)].first+=d.standing;++sides[size_t(s)].second;}
    auto all=Value::array();for(size_t i=0;i<factions::Count;++i){auto v=Value::object();v.set("id",factions::Sides[i].id);v.set("points",sides[i].first);v.set("players",sides[i].second);all.push(v);}out.set("sides",all);
    // And the land a side holds: whoever did most there in the last seven days, not since Monday, so that a new week takes nothing away.
    std::array<lands::Points,lands::Count> land{};did(p,(seconds-lands::Days*86400)*1000,INT64_MAX,&land);auto held=Value::array();
    for(size_t i=0;i<lands::Count;++i)if(const int s=lands::holder(land[i]);s>=0){auto v=Value::object();v.set("id",lands::All[i].id);v.set("side",factions::Sides[size_t(s)].id);v.set("points",land[i][size_t(s)]);held.push(v);}
    out.set("lands",held);
    return out;}
std::map<std::string,Jobs::Did> Jobs::did(const Policy& p,int64_t from,int64_t until,std::array<lands::Points,lands::Count>* land) const {
    std::map<std::string,Did> rows;const auto in=[&](int64_t when){return when>=from&&when<until;};
    // What it is worth to the side he is on, if he was on it by then: more when it is their own kind of work.
    const auto forSide=[&](const std::string& who,int64_t when,int64_t worth,int work,int where)->int64_t{const auto c=careers_.find(who);if(c==careers_.end())return 0;const int side=factions::index(c->second.side);if(side<0)return 0;
#ifndef MUTANT_FACTION_BEFORE
        if(when<c->second.since*1000)return 0;
#endif
        const int64_t n=worth*(work==side||work==factions::Shared?factions::Own:1);if(land&&where>=0)(*land)[size_t(where)][size_t(side)]+=n;return n;};
    // And what it brings his crew: what he did since he belongs to it.
    const auto forCrew=[&](const std::string& who,int64_t when,int64_t worth)->int64_t{const auto* c=crews_.of(who);if(!c)return 0;
#ifndef MUTANT_CREW_BEFORE
        if(when<c->members.at(who).since*1000)return 0;
#endif
        return worth;};
    auto of=[&](const std::string& who,const std::string& name,int64_t when)->Did&{auto& r=rows[who];if(when>=r.when){r.when=when;r.name=name;}return r;};
    std::set<std::tuple<std::string,std::string,int64_t>> done;std::map<std::string,std::set<std::string>> guests;
    // Somebody taken along to a job that is not open to him: with one it is open to, who finished it too.
    std::set<std::tuple<std::string,int64_t,int64_t>> led;for(const auto& [id,r]:runs_)if(r.team&&!r.closed&&r.done&&r.outcome=="finished"&&r.verdict!="refused"&&!r.verdict.empty())led.insert({r.job,r.team,r.start});
    const auto counts=[&](const Run& r){
#ifndef MUTANT_JOB_CLOSED_COUNTS
        if(r.closed&&!led.count({r.job,r.team,r.start}))return false;
#endif
        return in(r.when)&&r.done&&r.outcome=="finished"&&r.verdict!="refused"&&!r.verdict.empty();};
    for(const auto& [id,r]:runs_){if(!counts(r)||!ranked(p,r))continue;
        const auto e=entries_.find(r.job);if(e==entries_.end()||e->second.removed)continue;
        if(done.insert({r.account,r.job,r.when/86400000}).second){auto& d=of(r.account,r.name,r.when);++d.jobs;d.crew+=forCrew(r.account,r.when,WeekJob);d.done.insert(r.job);d.standing+=forSide(r.account,r.when,factions::Job,e->second.versions.back().doc.work,e->second.versions.back().doc.land);}
        if(e->second.account!=r.account&&e->second.account!=ReadyAccount&&guests[r.job].insert(r.account).second){auto& m=rows[e->second.account];if(m.name.empty())m.name=e->second.name;m.made+=WeekMade;}}
    // A world event seen through: a run of its job, begun when it was due (Run::event). Once for each event.
    if(p.jobEvents){std::set<std::pair<std::string,int64_t>> seen;const int64_t every=p.jobEvents*60;
        for(const auto& [id,r]:runs_){if(!r.event||!counts(r))continue;
            const auto e=entries_.find(r.job);if(e==entries_.end()||e->second.removed)continue;
            const int64_t slot=(r.start/1000+EventEarlySeconds)/every*every;
            if(seen.insert({r.account,slot}).second){auto& d=of(r.account,r.name,r.when);++d.events;d.crew+=forCrew(r.account,r.when,WeekEvent);d.standing+=forSide(r.account,r.when,factions::Event,-1,e->second.versions.back().doc.land);}}}
    for(const auto& [job,who]:guests)if(const int64_t over=int64_t(who.size())*WeekMade-WeekMadeMost;over>0)rows[entries_.at(job).account].made-=over;   // one job cannot carry its maker all week
    std::map<std::pair<std::string,int64_t>,int64_t> wins;
    for(const auto& [k,all]:matches_){const auto e=entries_.find(k.substr(0,k.find(':')));if(e==entries_.end()||e->second.removed)continue;const auto rule=pointsRule(e->second.versions.back().doc.value);const bool sides=!rule.isNull()&&rule.get("teams").integer()>1;
        for(const auto& m:all){if(!in(m.when))continue;std::map<std::string,int64_t> sum;auto side=[&](const Player& x){return sides?std::to_string(x.side):x.account;};
            for(const auto& x:m.players)if(p.preset!="public"||x.verified)sum[side(x)]+=x.points;
            int64_t top=0,first=0;for(const auto& x:sum)top=std::max(top,x.second);for(const auto& x:sum)first+=x.second==top;if(sum.size()<2||top<=0||first!=1)continue;
            for(const auto& x:m.players)if((p.preset!="public"||x.verified)&&sum[side(x)]==top&&++wins[{x.account,m.when/86400000}]<=WeekWinsADay){auto& d=of(x.account,x.name,m.when);++d.wins;d.crew+=forCrew(x.account,m.when,WeekWin);d.standing+=forSide(x.account,m.when,factions::Win,e->second.versions.back().doc.work,e->second.versions.back().doc.land);}}}
    for(const auto& [k,b]:boards_){const auto e=entries_.find(k.substr(0,k.find(':')));if(e==entries_.end()||e->second.removed||k!=key(e->first,e->second.versions.back().doc.digest))continue;
        std::map<std::string,std::pair<const Run*,size_t>> best;for(const auto& r:b)if(ranked(p,r)){auto& x=best[r.mode];if(!x.first)x.first=&r;++x.second;}
        for(const auto& [mode,x]:best)if(x.second>1&&in(x.first->when)){auto& d=of(x.first->account,x.first->name,x.first->when);++d.best;d.crew+=forCrew(x.first->account,x.first->when,WeekBest);}}                                                // alone on a board nobody was beaten
    return rows;}
// The lasting count behind the porter level (../common/porterlevel.h): what each day brought, taken as the most it ever came to, so a run that is
// dropped, a job that is removed or a best run that is beaten takes nothing away again. A day is closed when the next one begins; days that nobody
// looked at (the server was off, or a world from before) are worked out from what is still kept of them.
void Jobs::tally(const Policy& p,int64_t seconds){
    const int64_t today=seconds/86400;
    if(!careerDay_){careerDay_=today;for(const auto& r:runs_)if(r.second.done&&r.second.when>0)careerDay_=std::min(careerDay_,r.second.when/86400000);dirty_=true;}
    if(today<careerDay_)return;                                                     // the clock went back: nothing is counted twice
    for(;;++careerDay_){
        for(const auto& [who,d]:did(p,careerDay_*86400000,(careerDay_+1)*86400000)){
            if(!d.points()&&!d.standing)continue;
            auto& c=careers_[who];if(!d.name.empty())c.name=d.name;const std::array<int64_t,5> now{d.jobs,d.wins,d.best,d.made/WeekMade,d.events};
#ifndef MUTANT_CAREER_FALLS
            for(size_t i=0;i<now.size();++i)if(now[i]>c.today[i]){c.today[i]=now[i];dirty_=true;}
#else
            c.today=now;dirty_=true;
#endif
            if(d.standing>c.earnedToday){c.earnedToday=d.standing;dirty_=true;}
            for(const auto& job:d.done)if(c.done.size()<JobsDoneMost&&c.done.insert(job).second)dirty_=true;
        }
        if(careerDay_>=today)break;
        for(auto& [who,c]:careers_)if(c.earnedToday){if(const int s=factions::index(c.side);s>=0)c.earned[size_t(s)]+=c.earnedToday;c.earnedToday=0;}
        for(auto& [who,c]:careers_)for(size_t i=0;i<c.past.size();++i){
#ifndef MUTANT_CAREER_FORGETS
            c.past[i]+=c.today[i];
#endif
            c.today[i]=0;}
        dirty_=true;}
    together(p,seconds);
}
// The goal of the week (../common/weekgoal.h). The week before is looked at once more as the new one begins: what was done after the last look counts.
void Jobs::together(const Policy& p,int64_t seconds){
    const int64_t monday=(seconds/86400+3)/7*7-3;if(monday<goal_.week)return;
    if(monday!=goal_.week){
        if(goal_.week)reach(p,seconds);
        int64_t before=goal_.week==monday-7?goal_.points:0;
        if(!goal_.week)for(const auto& [who,d]:did(p,(monday-7)*86400000,monday*86400000))before+=std::max<int64_t>(0,d.points());
        goal_={monday,weekgoal::target(before),0,0};dirty_=true;}
    reach(p,seconds);
}
void Jobs::reach(const Policy& p,int64_t seconds){
    const auto rows=did(p,goal_.week*86400000,(goal_.week+7)*86400000);int64_t all=0;for(const auto& [who,d]:rows)all+=std::max<int64_t>(0,d.points());
    if(all>goal_.points){goal_.points=all;dirty_=true;}                              // a job that is removed takes nothing away
#ifndef MUTANT_GOAL_BEFORE_REACHED
    if(goal_.points<goal_.target)return;
#endif
    if(!goal_.met){goal_.met=std::max<int64_t>(1,seconds);dirty_=true;}
    for(const auto& [who,d]:rows){if(d.points()<=0)continue;                         // whoever helps after it is reached belongs to it too
        auto& c=careers_[who];
#ifndef MUTANT_GOAL_AGAIN
        if(c.goalWeek>=goal_.week)continue;
#endif
        if(c.name.empty())c.name=d.name;
        ++c.goals;c.goalWeek=goal_.week;dirty_=true;}
}
int64_t Jobs::standing(const Career& c,size_t side){return c.earned[side]+(factions::index(c.side)==int(side)?c.earnedToday:0);}
Value Jobs::sideView(const Career& c,int64_t seconds) const {
    auto v=Value::object();v.set("faction",c.side);const int s=factions::index(c.side);if(s>=0){v.set("standing",standing(c,size_t(s)));v.set("change_in",std::max<int64_t>(0,c.since+factions::ChangeSeconds-seconds));}
    auto all=Value::array();for(size_t i=0;i<factions::Count;++i)all.push(standing(c,i));v.set("earned",all);return v;}
std::string Jobs::locked(const Entry& e,const std::string& account) const {
    const auto& d=e.versions.back().doc.value;const auto side=d.get("faction"),after=d.get("after");if((!side.isString()&&!after.isString())||e.account==account)return {};
    const auto c=careers_.find(account);
    if(side.isString()&&(c==careers_.end()||c->second.side!=side.string()))return "faction";
#ifndef MUTANT_JOB_AFTER_OPEN
    if(after.isString()){const auto first=entries_.find(after.string());if(first!=entries_.end()&&!first->second.removed&&(c==careers_.end()||!c->second.done.count(after.string())))return "after";}   // one that is gone holds nobody up
#endif
    return {};}
// The crews as the list tells them: his own with everybody in it, who asked him along, and those that did most this week.
Value Jobs::crews(const Policy& p,const std::map<std::string,PorterFacts>& facts,const std::string& account,int64_t seconds) const {
    const int64_t monday=(seconds/86400+3)/7*7-3;const auto week=did(p,monday*86400*1000,INT64_MAX);
    const auto here=[&](const std::string& who){const auto f=facts.find(who);return f!=facts.end()&&f->second.here;};
    const auto points=[&](const std::string& who){const auto d=week.find(who);return d==week.end()?int64_t(0):d->second.crew;};
    struct Row {const Crews::Crew* c;int64_t points=0,here=0;};std::vector<Row> rows;auto out=Value::object(),list=Value::array(),asked=Value::array();const auto me=facts.find(account);const auto relay=me==facts.end()?0:me->second.id;
    const auto view=[&](const Row& r){auto v=Value::object();v.set("id",int64_t(r.c->id));v.set("name",r.c->name);v.set("mark",r.c->mark);v.set("lead",std::to_string(r.c->members.at(r.c->leader).relay));v.set("open",r.c->open);v.set("players",int64_t(r.c->members.size()));v.set("here",r.here);v.set("points",r.points);if(r.c->asks.count(account))v.set("asked",true);return v;};
    for(const auto& [id,c]:crews_.all()){Row r;r.c=&c;for(const auto& [who,m]:c.members){r.points+=points(who);r.here+=here(who);}rows.push_back(r);
        if(relay)if(const auto i=c.invites.find(relay);i!=c.invites.end()){auto v=view(r);v.set("by",i->second);asked.push(v);}}
    std::stable_sort(rows.begin(),rows.end(),[](auto& a,auto& b){return a.points!=b.points?a.points>b.points:a.here!=b.here?a.here>b.here:a.c->members.size()>b.c->members.size();});
    for(size_t i=0;i<rows.size();++i){
        if(i<20)list.push(view(rows[i]));
        if(!rows[i].c->members.count(account))continue;
        auto mine=view(rows[i]),all=Value::array(),wait=Value::array();mine.set("place",int64_t(i+1));mine.set("leads",rows[i].c->leader==account);
        for(const auto& [who,m]:rows[i].c->members){auto x=Value::object();x.set("id",std::to_string(m.relay));x.set("name",m.name);x.set("here",here(who));x.set("lead",who==rows[i].c->leader);x.set("points",points(who));all.push(x);}
#ifndef MUTANT_CREW_ASKS_TOLD
        if(rows[i].c->leader==account)
#endif
            for(const auto& [who,m]:rows[i].c->asks){auto x=Value::object();x.set("id",std::to_string(m.relay));x.set("name",m.name);wait.push(x);}
        mine.set("members",all);mine.set("asks",wait);out.set("mine",mine);}
    out.set("rows",list);out.set("invites",asked);return out;}
// Every porter's level as the list tells it: his own with all he did, who is here now, and the ten who did most.
Value Jobs::porters(const std::map<std::string,PorterFacts>& facts,const std::string& account,bool others,int64_t seconds) const {
    const auto tell=[&](Value& v,const std::string& who){if(const auto* crew=crews_.of(who))v.set("crew",crew->mark);const auto c=careers_.find(who);if(c==careers_.end())return;const int s=factions::index(c->second.side);if(s>=0){v.set("faction",c->second.side);v.set("standing",standing(c->second,size_t(s)));}};
    struct Row {const PorterFacts* f;porterlevel::Deeds deeds;int64_t points;std::string who;};std::vector<Row> rows;auto out=Value::object();
    for(const auto& [who,f]:facts){Row r{&f,f.deeds,0,who};
        if(const auto c=careers_.find(who);c!=careers_.end()){size_t i=0;for(auto k:{porterlevel::Jobs,porterlevel::Wins,porterlevel::Best,porterlevel::Made,porterlevel::Events}){r.deeds[k]+=c->second.past[i]+c->second.today[i];++i;}r.deeds[porterlevel::Goals]+=c->second.goals;}
        r.points=porterlevel::points(r.deeds);
        if(who==account){auto me=Value::object(),deeds=Value::object();for(size_t i=0;i<porterlevel::Count;++i)if(r.deeds[i])deeds.set(porterlevel::Keys[i],r.deeds[i]);me.set("points",r.points);me.set("deeds",deeds);if(const auto c=careers_.find(who);c!=careers_.end())me.set("side",sideView(c->second,seconds));out.set("me",me);}
#ifndef MUTANT_CAREER_TELLS_ALL
        if(!others)continue;
#endif
        rows.push_back(r);}
    auto here=Value::array(),best=Value::array();
    for(const auto& r:rows)if(r.f->here&&r.f->id){auto v=Value::object();v.set("id",std::to_string(r.f->id));v.set("points",r.points);tell(v,r.who);here.push(v);}
    std::stable_sort(rows.begin(),rows.end(),[](auto& a,auto& b){return a.points>b.points;});
    for(const auto& r:rows){if(best.items().size()>=10||!r.points)break;auto v=Value::object();v.set("id",std::to_string(r.f->id));v.set("name",r.f->name);v.set("points",r.points);tell(v,r.who);best.push(v);}
    out.set("here",here);out.set("best",best);return out;}
Value Jobs::listingLocked(const Policy& p,const std::string& query,bool geometry,const std::string& account) const {
    auto q=queryFields(query);for(const auto& f:q)if(f.first!="sort"&&f.first!="x"&&f.first!="z"&&f.first!="mode"&&f.first!="search")fail(400,"unknown list query field");
    const std::string sort=q.count("sort")?q["sort"]:"new",mode=q["mode"],search=q["search"];
    if(sort!="new"&&sort!="runs"&&sort!="likes"&&sort!="near")fail(400,"unknown jobs sort");
    if(!mode.empty()&&mode!="race"&&mode!="coop"&&mode!="hostile")fail(400,"unknown job mode");
    const double x=sort=="near"?queryReal(q["x"]):0,z=sort=="near"?queryReal(q["z"]):0;
    std::vector<const Entry*> sorted;
    for(const auto& e:entries_){if(e.second.removed)continue;const auto& d=e.second.versions.back().doc.value;
        if(!mode.empty()){bool has=false;for(const auto& m:d.get("modes").items())if(m.string()==mode)has=true;if(!has)continue;}
        if(!search.empty()&&d.get("name").string().find(search)==std::string::npos&&d.get("text").string().find(search)==std::string::npos&&e.second.name.find(search)==std::string::npos)continue;
        sorted.push_back(&e.second);}
    std::sort(sorted.begin(),sorted.end(),[&](const Entry* a,const Entry* b){
        if(sort=="runs"&&a->runs!=b->runs)return a->runs>b->runs;
        if(sort=="likes"&&a->likes.size()!=b->likes.size())return a->likes.size()>b->likes.size();
        if(sort=="near"){auto dist=[&](const Entry* e){auto at=point(e->versions.back().doc.value.get("start").get("at"));return std::hypot(at[0]-x,at[2]-z);};if(dist(a)!=dist(b))return dist(a)<dist(b);}
        if(a->versions.back().when!=b->versions.back().when)return a->versions.back().when>b->versions.back().when;
        return a->id<b->id;});
    auto out=Value::object(),list=Value::array();out.set("format",1);out.set("policy",policyView(p));
    for(const auto* e:sorted){const auto& v=e->versions.back();const auto& d=v.doc.value;auto row=Value::object();
        row.set("id",e->id);row.set("version",d.get("version"));row.set("digest",v.doc.digest);row.set("name",d.get("name"));row.set("text",d.get("text"));row.set("author",e->name);row.set("modes",d.get("modes"));row.set("team",d.get("team"));row.set("tier",v.doc.tier);row.set("rules_text",v.doc.rules);row.set("traps",v.doc.traps);row.set("saves",v.doc.saves);row.set("length_m",v.doc.length);row.set("runs",e->runs);row.set("likes",int64_t(e->likes.size()));row.set("published",v.when);if(v.doc.shoot)row.set("shoot",true);
        for(const char* k:{"faction","after"})if(d.has(k))row.set(k,d.get(k));
        if(!account.empty()&&e->account==account)row.set("mine",true);
        if(d.has("after")){const auto first=entries_.find(d.get("after").string());if(first!=entries_.end()&&!first->second.removed)row.set("after_name",first->second.versions.back().doc.value.get("name"));}
        if(!account.empty()&&p.openPlay=="on")if(const auto no=locked(*e,account);!no.empty())row.set("locked",no);
        {const auto& start=d.get("start");if(start.isObject()){row.set("at",start.get("at"));if(start.has("region"))row.set("region",start.get("region"));}}
        {const auto b=board(p,e->id,v.doc.digest,3);row.set("best",b.get("board"));if(b.has("ladder"))row.set("ladder",b.get("ladder"));}
        if(geometry){row.set("start",d.get("start"));row.set("finish",d.get("finish"));row.set("route",d.get("route"));row.set("checkpoints",d.get("checkpoints"));row.set("areas",d.get("areas"));}
        list.push(row);}
    out.set("jobs",list);
    if(auto builds=rooms_.listing(int64_t(std::time(nullptr))*1000);!builds.items().empty())out.set("builds",builds);
    if(p.openPlay=="on"){if(auto t=today(p,int64_t(std::time(nullptr)));t.isObject())out.set("today",t);if(p.jobBoard=="on")out.set("week",week(p,account,int64_t(std::time(nullptr))));
        auto asking=Value::array();const int64_t now=int64_t(std::time(nullptr));
        // The drafts tried with others: their own list, so that a game that does not know them never offers one.
        auto trials=Value::array();
        for(const auto& [account,t]:trials_){if(now-t.at/1000>TrialSeconds)continue;const auto& d=t.doc.value;auto row=Value::object();
            row.set("id",t.id);row.set("version",int64_t(1));row.set("digest",t.doc.digest);row.set("name",d.get("name"));row.set("text",d.get("text"));row.set("author",t.name);row.set("modes",d.get("modes"));row.set("team",d.get("team"));row.set("tier",t.doc.tier);row.set("traps",t.doc.traps);row.set("length_m",t.doc.length);if(t.doc.shoot)row.set("shoot",true);
            const auto& start=d.get("start");if(start.isObject()){row.set("at",start.get("at"));if(start.has("region"))row.set("region",start.get("region"));}
            trials.push(row);}
        out.set("trials",trials);
        for(const auto& [id,a]:asks_){if(now-a.at>AskSeconds)continue;auto row=Value::object();row.set("player",std::to_string(id));row.set("name",a.name);row.set("digest",int64_t(a.digest));row.set("mode",a.mode==3?"hostile":a.mode==2?"race":"coop");row.set("ago",std::max<int64_t>(0,now-a.at));if(id==EventId)row.set("event",true);asking.push(row);}
        out.set("asking",asking);
        auto runs=Value::array();
        for(const auto& [key,u]:under_){if(now-u.at>RunningSeconds)continue;auto row=Value::object();int64_t n=0;for(const auto& w:u.who)n+=now-w.second<=RunningSeconds;
            row.set("team",int64_t(key.first));row.set("digest",int64_t(key.second));row.set("name",u.name);row.set("mode",u.mode==3?"hostile":u.mode==2?"race":"coop");row.set("since",std::max<int64_t>(0,now-u.since));row.set("players",n);runs.push(row);}
        out.set("running",runs);}
    return out;
}
void Jobs::ask(uint64_t relayId,const std::string& name,uint32_t digest,uint8_t mode,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    for(auto i=asks_.begin();i!=asks_.end();)i=now-i->second.at>AskSeconds?asks_.erase(i):std::next(i);
    if(asks_.size()<AsksMax||asks_.count(relayId))asks_[relayId]={name.empty()?std::string("A player"):name,digest,mode,now};
}
void Jobs::askNoMore(uint64_t relayId,uint32_t digest){std::lock_guard<std::mutex> g(lock_);const auto i=asks_.find(relayId);if(i!=asks_.end()&&i->second.digest==digest)asks_.erase(i);}
void Jobs::running(uint64_t relayId,const std::string& name,uint32_t digest,uint8_t mode,uint32_t team,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    for(auto i=under_.begin();i!=under_.end();)i=now-i->second.at>RunningSeconds?under_.erase(i):std::next(i);
    if(const auto w=asks_.find(relayId);w!=asks_.end()&&w->second.digest==digest)asks_.erase(w);   // he has what he asked for
    const std::pair<uint32_t,uint32_t> key{team,digest};auto i=under_.find(key);
    if(i==under_.end()){if(under_.size()>=AsksMax)return;i=under_.emplace(key,Under{name.empty()?std::string("A player"):name,mode,now,now,{}}).first;}
    i->second.at=now;if(i->second.who.size()<size_t(mod::jobs::TeamMax)*2||i->second.who.count(relayId))i->second.who[relayId]=now;
}
void Jobs::ranOut(uint64_t relayId,uint32_t digest,uint32_t team){
    std::lock_guard<std::mutex> g(lock_);const auto i=under_.find({team,digest});
    if(i!=under_.end()&&i->second.who.erase(relayId)&&i->second.who.empty())under_.erase(i);
}
std::vector<const Jobs::Entry*> Jobs::fit() const {std::vector<const Entry*> v;for(const auto& e:entries_)if(!e.second.removed&&!e.second.versions.back().doc.event.empty())v.push_back(&e.second);return v;}
Jobs::Signed* Jobs::eventAt(const Policy& p,int64_t start){
    auto& e=events_[start];const auto i=entries_.find(e.job);
    if(i==entries_.end()||i->second.removed||i->second.versions.back().doc.event.empty()){   // not chosen yet, or taken back since: whoever signed up comes to the other one
        const auto l=fit();if(l.empty()){events_.erase(start);return nullptr;}
        e.job=l[size_t(start/(p.jobEvents*60))%l.size()]->id;}
    return &e;}
Value Jobs::worldEvent(const Policy& p,uint64_t relayId,int64_t now){
    if(p.openPlay!="on"||p.jobs=="off"||!p.jobEvents)return Value();
    const int64_t every=p.jobEvents*60,start=now/every*every+(now%every<EventOnSeconds?0:every);
    events_.erase(events_.begin(),events_.lower_bound(start-every));                // one more is kept: who signed up is still asked for while it begins
    const auto* e=eventAt(p,start);if(!e)return Value();
    const auto& job=entries_.at(e->job);const auto& d=job.versions.back().doc;
    auto out=Value::object(),who=Value::array();out.set("id",job.id);out.set("name",d.value.get("name"));out.set("digest",d.digest);out.set("mode",d.event);out.set("start",start);out.set("in",start-now);out.set("every",every);
    bool mine=false;for(const auto& [id,name]:e->who){mine|=id==relayId;if(who.items().size()<32){auto v=Value::object();v.set("id",std::to_string(id));v.set("name",name);who.push(v);}}
    out.set("signed",int64_t(e->who.size()));out.set("who",who);out.set("me",relayId&&mine);return out;}
bool Jobs::signUp(const Policy& p,int64_t start,uint64_t relayId,const std::string& name,bool on,int64_t now){
    const int64_t every=p.jobEvents*60;if(p.openPlay!="on"||p.jobs=="off"||!every||!relayId||start%every||start+EventOnSeconds<now||start>now+every+EventOnSeconds)return false;
    auto* e=eventAt(p,start);if(!e)return false;
    auto i=std::find_if(e->who.begin(),e->who.end(),[&](auto& x){return x.first==relayId;});
    if(!on){if(i!=e->who.end())e->who.erase(i);}else if(i!=e->who.end())i->second=name;else if(e->who.size()<EventSignedMax)e->who.push_back({relayId,name});
    return true;}
std::string Jobs::event(const Policy& p,size_t players,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
#ifndef MUTANT_JOB_EVENT_ASKS_TOO
    if(!fit().empty()){asks_.erase(EventId);eventNext_=0;return {};}               // a timetable instead (worldEvent)
#endif
    if(p.openPlay!="on"||p.jobs=="off"||!p.jobEvents){asks_.erase(EventId);eventNext_=0;return {};}
    if(auto i=asks_.find(EventId);i!=asks_.end()){if(now<eventUntil_){i->second.at=now;return {};}asks_.erase(i);}
    if(!eventNext_)eventNext_=now+60;                                  // a server just started: people come in first
    // Two who have been here together for a while: the first minutes go by at the title and on the way in (main server, 2026-12-23: the
    // first two were asked three seconds after the second came).
    if(players<2){eventTwo_=0;return {};}
    if(!eventTwo_)eventTwo_=now;
#ifndef MUTANT_JOBS_EVENT_AT_ONCE
    if(now<eventTwo_+EventSettleSeconds)return {};
#endif
    if(now<eventNext_)return {};
    for(const auto& a:asks_)if(now-a.second.at<=AskSeconds){eventNext_=now+60;return {};}   // they found something themselves
    const Entry* best=nullptr;std::string mode;std::tuple<int64_t,int64_t> of{};
    for(const auto& e:entries_){if(e.second.removed)continue;const auto& d=e.second.versions.back().doc.value;
        if(d.get("team").get("min").integer()>int64_t(players)||d.has("faction")||d.has("after"))continue;
        std::string m;for(const auto& x:d.get("modes").items())if(x.string()=="race"||x.string()=="coop"){m=x.string();break;}
        if(m.empty())continue;
        const auto i=eventAt_.find(e.first);const std::tuple<int64_t,int64_t> k{i==eventAt_.end()?0:i->second,-(e.second.runs+3*int64_t(e.second.likes.size()))};
        if(!best||k<of){best=&e.second;mode=m;of=k;}}
    eventNext_=now+p.jobEvents*60;if(!best)return {};
    const auto& doc=best->versions.back().doc;eventAt_[best->id]=now;eventUntil_=now+EventSeconds;
    asks_[EventId]={"OpenStrand",mod::jobs::digest32(doc.digest),uint8_t(mode=="race"?2:1),now};
    return doc.value.get("name").string();
}
std::pair<std::string,std::string> Jobs::named(const std::string& id) const {std::lock_guard<std::mutex> g(lock_);const auto i=entries_.find(id);
    if(i==entries_.end()||i->second.removed||i->second.versions.empty())return {};
    return {i->second.versions.back().doc.value.get("name").string(),i->second.name};}
Value Jobs::listing(const Policy& p,const std::string& q,bool geometry) const {std::lock_guard<std::mutex> g(lock_);return listingLocked(p,q,geometry);}
void Jobs::prune(int64_t now){
    for(auto i=runs_.begin();i!=runs_.end();){if(!i->second.done&&now-i->second.start>JobRunMaxMs){i->second.done=true;i->second.outcome="abandoned";i->second.when=now;dirty_=true;}++i;}
    size_t finished=0;for(const auto& r:runs_)if(r.second.done)++finished;
    while(finished>JobRunsMax){auto old=runs_.end();for(auto i=runs_.begin();i!=runs_.end();++i)if(i->second.done&&(old==runs_.end()||i->second.when<old->second.when))old=i;if(old==runs_.end())break;runs_.erase(old);--finished;}
}
void Jobs::purge(const std::string& job){
    entries_.erase(job);
    for(auto i=runs_.begin();i!=runs_.end();)if(i->second.job==job)i=runs_.erase(i);else ++i;
    for(auto i=boards_.begin();i!=boards_.end();)if(i->first.compare(0,job.size()+1,job+":")==0)i=boards_.erase(i);else ++i;
    for(auto i=matches_.begin();i!=matches_.end();)if(i->first.compare(0,job.size()+1,job+":")==0)i=matches_.erase(i);else ++i;
    dirty_=true;
}
// The jobs that come with the server. Looked at when the rules they hang on have changed, and once after a start: one that is missing is put in, one that
// has changed gets its next version, and all of them go when the rule does. One the owner took away stays away.
void Jobs::ready(const Policy& p,int64_t now){
    const std::string rules=p.readyWorld+"|"+p.openPlay+"|"+p.jobs+"|"+p.jobActions+"|"+p.jobSaves+"|"+p.jobFallback;if(rules==readyFor_)return;
    readyFor_=rules;const bool on=p.readyWorld=="on"&&p.openPlay=="on"&&p.jobs!="off";
    for(const auto& r:ReadyJobs){
        const auto i=entries_.find(r.id);std::optional<jobdoc::Document> d;
        if(on)try{auto v=json::parse(r.document);auto author=Value::object();author.set("key",ReadyAccount);author.set("name",ReadyName);
            v.set("id",r.id);v.set("version",i==entries_.end()?int64_t(1):i->second.versions.back().doc.value.get("version").integer());v.set("author",author);auto made=jobdoc::parse(v);allowed(p,made);d=std::move(made);}catch(const std::exception&){}   // more than this server allows: not here
        if(i!=entries_.end()&&i->second.account!=ReadyAccount)continue;
        if(!d){if(i!=entries_.end()&&!i->second.removed){i->second.removed=true;i->second.removedBy="author";dirty_=true;}continue;}
        if(i==entries_.end()){
            if(entries_.size()>=JobsMax||documentBytes("")+d->canonical.size()>JobDocumentBytesMax)continue;
            Entry e;e.id=r.id;e.account=ReadyAccount;e.name=ReadyName;e.versions.push_back({std::move(*d),now,""});entries_[e.id]=std::move(e);dirty_=true;continue;}
        auto& e=i->second;
#ifndef MUTANT_READY_COMES_BACK
        if(e.removed&&e.removedBy!="author")continue;
#endif
        if(e.removed){e.removed=false;e.removedBy.clear();dirty_=true;}
        if(e.versions.back().doc.canonical==d->canonical||documentBytes("")+d->canonical.size()>JobDocumentBytesMax)continue;
        if(e.versions.size()>=JobVersionsMax)e.versions.erase(e.versions.begin());
        auto next=d->value;next.set("version",next.get("version").integer()+1);e.versions.push_back({jobdoc::parse(next),now,""});dirty_=true;}
}
size_t Jobs::documentBytes(const std::string& account) const {
    size_t n=0;
    for(const auto& e:entries_)if(account.empty()||e.second.account==account)for(const auto& v:e.second.versions)n+=v.doc.canonical.size()+v.signature.size();
    return n;
}
void Jobs::boardRows(){
    size_t n=0;for(const auto& b:boards_)n+=b.second.size();
    while(n>JobBoardRowsMax){
        std::vector<Run>* oldest=nullptr;size_t at=0;
        for(auto& b:boards_)for(size_t i=0;i<b.second.size();++i)if(!oldest||b.second[i].when<(*oldest)[at].when){oldest=&b.second;at=i;}
        if(!oldest)break;
        oldest->erase(oldest->begin()+long(at));--n;dirty_=true;}
    for(auto i=boards_.begin();i!=boards_.end();)if(i->second.empty())i=boards_.erase(i);else ++i;
}
Reply Jobs::api(World& w,const std::string& method,const std::string& call,const std::string& query,const std::string& body,const std::string& signer,const std::string& token,const std::string& signature,int64_t now,const AccountSource& remote){
    AccountSource source=remote;source.now=now/1000;
    try{
        if(!jobCall(call))return error(404,"not found");
        const auto p=w.policy();const bool read=call=="jobs"||call=="job"||call=="job-board"||call=="job-best"||call=="job-runs";
        if(method!=(read?"GET":"POST"))return error(404,"not found");
        Value in=Value::object();auto q=queryFields(query);
        if(!read){if(body.size()>1024*1024)fail(400,"job body too large");in=json::parseBody(body,JobBodyValues);}
        if(call=="jobs"){const auto who=!signer.empty()?signer:token.empty()?std::string():w.jobAccount(token,false,now/1000);
            const bool open=p.openPlay=="on";const auto facts=open?w.porterFacts(now/1000):std::map<std::string,PorterFacts>();
            std::lock_guard<std::mutex> g(lock_);ready(p,now);if(open)tally(p,now/1000);auto out=listingLocked(p,query,false,who);   // counted first: a job just done opens the next one
            if(open){out.set("porters",porters(facts,who,p.jobBoard=="on",now/1000));out.set("crews",crews(p,facts,who,now/1000));
                const auto mine=facts.find(who);if(auto e=worldEvent(p,mine!=facts.end()?mine->second.id:0,now/1000);e.isObject())out.set("event",e);}
            return ok(out);}
        if(call=="job-token"){
            fields(in,{"player","publish"});const auto account=str(in,"player");
            if(in.has("publish")&&in.get("publish").kind()!=Value::Bool)fail(400,"publish is boolean");
#ifndef MUTANT_JOB_SIGNER
            if((p.identity=="keys"||identity::accountIsKey(account))&&signer.empty())fail(401,"job token needs a signed call");
            if(!signer.empty()&&signer!=account)fail(403,"call acts only for its signer");
#endif
            if(!accountKeyText(account)||w.banned(account))fail(403,"invalid or banned player");
            return ok(w.apiJobToken(account,in.get("publish").boolean(),now/1000,source));
        }
        std::string account=signer;bool publishing=call=="job-publish"||call=="job-trial"||call=="job-build";
        if(account.empty()&&!token.empty())account=w.jobAccount(token,publishing,now/1000);
        if(account.empty()&&!read)fail(403,"a job token or signed call is required");
        if(!account.empty()&&(w.banned(account)||account==ReadyAccount))fail(403,"player is banned");
        if(in.has("player")){
            const auto named=str(in,"player");
#ifndef MUTANT_JOB_SCOPE
            if(named!=account)fail(403,"job token and signed calls act only for their player");
#endif
        }
        const bool owner=!account.empty()&&account==w.owner();   // signed, or by his job token
        const auto eventFacts=call=="job-event"?w.porterFacts(now/1000):std::map<std::string,PorterFacts>(),crewFacts=call=="job-crew"?w.porterFacts(now/1000):std::map<std::string,PorterFacts>();
        std::lock_guard<std::mutex> g(lock_);if(call=="job-remove"||call=="job-publish"||runs_.size()>=JobRunsMax)tally(p,now/1000);   // before a run or a job goes
        prune(now);
        if(call=="job-event"){
            fields(in,{"player","start","on"});if(in.get("on").kind()!=Value::Bool)fail(400,"on is boolean");
            const auto mine=eventFacts.find(account);if(mine==eventFacts.end()||!mine->second.id)fail(403,"unknown player");
            if(!signUp(p,number(in,"start",0,INT64_MAX/2000),mine->second.id,mine->second.name,in.get("on").boolean(),now/1000))fail(404,"no such world event");
            auto out=Value::object();out.set("event",worldEvent(p,mine->second.id,now/1000));return ok(out);}
        if(call=="job-faction"){
            // Whose side he is on: the first is his choice at once, another one after a while. What he did for the one before stays his.
            fields(in,{"player","faction"});const auto side=str(in,"faction",16);if(side!="none"&&factions::index(side)<0)fail(400,"faction is bridges, mules, drowned or none");if(p.openPlay!="on")fail(404,"this server has no factions");
            tally(p,now/1000);auto& c=careers_[account];const auto to=side=="none"?std::string():side;
            if(to!=c.side){
#ifndef MUTANT_FACTION_HOPS
                if(!c.side.empty()&&now/1000<c.since+factions::ChangeSeconds)fail(403,"You can change sides in "+std::to_string((c.since+factions::ChangeSeconds-now/1000+3599)/3600)+" hours");
#endif
                if(const int s=factions::index(c.side);s>=0)c.earned[size_t(s)]+=c.earnedToday;
                c.earnedToday=0;c.side=to;if(!to.empty())c.since=now/1000;c.name=jobName(w.jobPlayerName(account,source));dirty_=true;}
            return ok(sideView(c,now/1000));}
        if(call=="job-crew"){
            // A crew of his own, or his place in one (crews.h). Its name is a player's text like a job's; who runs the server can take a crew away.
            fields(in,{"player","do","name","id","who"});if(p.openPlay!="on")fail(404,"this server has no crews");
            const auto what=str(in,"do",16);const auto who=in.has("who")?std::strtoull(str(in,"who",24).c_str(),nullptr,10):0;const auto id=in.has("id")?uint64_t(number(in,"id",1,INT64_MAX)):0;
            const auto fact=crewFacts.find(account);const uint64_t relay=fact==crewFacts.end()?0:fact->second.id;const auto name=jobName(w.jobPlayerName(account,source));std::string why;crews_.renamed(account,name);
            if(what=="make"){if(!crews_.of(account)&&crewMade_.count(account)&&now-crewMade_.at(account)<JobPublishEveryMs)fail(429,"One new crew a minute. Try again shortly");why=crews_.make(account,relay,name,str(in,"name",200),now/1000);if(why.empty())crewMade_[account]=now;}
            else if(what=="join")why=crews_.join(account,relay,name,id,now/1000);
            else if(what=="leave")why=crews_.leave(account);
            else if(what=="invite")why=crews_.invite(account,who);
            else if(what=="no")why=crews_.decline(relay,id);
            else if(what=="take"||what=="refuse")why=crews_.answer(account,who,what=="take",now/1000);
            else if(what=="out")why=crews_.out(account,who);
            else if(what=="open"||what=="closed")why=crews_.open(account,what=="open");
#ifndef MUTANT_CREW_ANYONE_ENDS
            else if(what=="away"&&owner)why=crews_.away(id);
#else
            else if(what=="away")why=crews_.away(id);
#endif
            else fail(400,"do is make, join, leave, invite, no, take, refuse, out, open or closed");
            if(!why.empty())fail(403,why);
            dirty_=true;return ok(crews(p,crewFacts,account,now/1000));}
        if(call=="job-runs"){
            if(q.size()>1||(!q.empty()&&!q.count("player")))fail(400,"unknown runs query");
            if(account.empty()||(!q["player"].empty()&&q["player"]!=account))fail(403,"only your own runs");
            auto out=Value::object(),list=Value::array();for(const auto& r:runs_)if(r.second.account==account)list.push(runView(r.second,true));out.set("runs",list);return ok(out);
        }
        if(call=="job-best"){   // the best run of a mode with its track, to run against
            for(const auto& f:q)if(f.first!="id"&&f.first!="digest"&&f.first!="mode")fail(400,"unknown job query");
            const auto& e=entry(q["id"]);const auto mode=q["mode"].empty()?std::string("race"):q["mode"];if(e.removed)fail(404,"job is hidden");
#ifndef MUTANT_JOB_BEST_OFF
            if(p.jobBoard!="on")fail(404,"this server shows no boards");
#endif
            const auto b=boards_.find(key(e.id,q["digest"].empty()?e.versions.back().doc.digest:q["digest"]));
            if(b!=boards_.end())for(const auto& r:b->second)if(r.mode==mode&&ranked(p,r)){if(!r.track.isString())break;
                auto out=Value::object();out.set("id",r.job);out.set("digest",r.digest);out.set("mode",r.mode);out.set("name",r.name);out.set("ms",r.ms);out.set("mine",!account.empty()&&r.account==account);out.set("track",r.track);return ok(out);}
            fail(404,"nobody has finished it yet");}
        if(call=="job"||call=="job-board"){
            for(const auto& f:q)if(f.first!="id"&&f.first!=(call=="job"?"version":"digest"))fail(400,"unknown job query");
            if(call=="job")for(const auto& [who,t]:trials_)if(t.id==q["id"]&&now-t.at<=TrialSeconds*1000){auto out=Value::object();out.set("job",t.doc.value);out.set("digest",t.doc.digest);out.set("paste",jobdoc::paste(t.doc));out.set("tier",t.doc.tier);out.set("traps",t.doc.traps);out.set("trial",true);return ok(out);}
            auto& e=entry(q["id"]);
            if(e.removed){
                bool own=e.account==account;
                for(const auto& r:runs_)if(r.second.job==e.id&&r.second.account==account)own=true;
                for(const auto& b:boards_)for(const auto& r:b.second)if(r.job==e.id&&r.account==account)own=true;
                if(!own&&!owner)fail(404,"job is hidden");
            }
            if(call=="job-board"){const auto digest=q["digest"].empty()?e.versions.back().doc.digest:q["digest"];return ok(board(p,e.id,digest));}
            const auto& v=version(e,q["version"].empty()?0:queryInt(q["version"]));auto out=Value::object();out.set("job",v.doc.value);out.set("digest",v.doc.digest);out.set("paste",jobdoc::paste(v.doc));out.set("tier",v.doc.tier);out.set("traps",v.doc.traps);out.set("liked",!account.empty()&&e.likes.count(account)!=0);out.set("mine",!account.empty()&&e.account==account);out.set("likes",int64_t(e.likes.size()));return ok(out);
        }
        if(call=="job-build"){
            fields(in,{"player","id","rev","job","at","chosen","leave"});
#ifndef MUTANT_JOB_BUILD_POLICY
            if(p.jobs=="nobody"||(p.jobs=="owner"&&!owner)||(p.jobs=="members"&&!w.apiMe(account).get("member").boolean()))fail(403,"building is restricted by jobs policy");
#endif
            try{return ok(rooms_.step(account,jobName(w.jobPlayerName(account,source)),in,now,nextTrial_++));}catch(const BuildRooms::Refused& e){fail(e.status,e.why);}}
        if(call=="job-publish"||call=="job-trial"){
            fields(in,{"player","job"});
#ifndef MUTANT_JOB_POLICY
            if(p.jobs=="nobody"||(p.jobs=="owner"&&!owner)||(p.jobs=="members"&&!w.apiMe(account).get("member").boolean()))fail(403,"publishing is restricted by jobs policy");
#endif
            if(call=="job-trial"){
                if(p.openPlay!="on")fail(403,"trying a draft with others needs a server that is open to everyone (open_play)");
                for(auto i=trials_.begin();i!=trials_.end();)i=now-i->second.at>TrialSeconds*1000?trials_.erase(i):std::next(i);
                const auto had=trials_.find(account);
                if(had!=trials_.end()&&now-had->second.at<TrialEveryMs)fail(429,"one try every five seconds");
                if(had==trials_.end()&&trials_.size()>=TrialsMax)fail(403,"too many drafts are tried here now");
                auto d=jobdoc::parse(in.get("job"));allowed(p,d);
                const std::string name=jobName(w.jobPlayerName(account,source)),id="try"+newId(nextTrial_++).substr(3);   // the same rules, so the same digest as the sender's
                auto author=Value::object();author.set("key",account);author.set("name",name);d.value.set("id",id);d.value.set("version",int64_t(1));d.value.set("author",author);d=jobdoc::parse(d.value);
                trials_[account]={id,name,d,now};auto out=Value::object();out.set("id",id);out.set("digest",d.digest);return ok(out);}
#ifndef MUTANT_JOB_PUBLISH_RATE
            if(published_.count(account)&&now-published_.at(account)<JobPublishEveryMs)fail(429,"one publish a minute");
#endif
            auto d=jobdoc::parse(in.get("job"));allowed(p,d);const auto wanted=d.value.get("id").string();
            auto existing=entries_.find(wanted);Entry e;
            if(existing!=entries_.end()){
#ifndef MUTANT_JOB_AUTHOR
                if(existing->second.account!=account)fail(403,"only the author publishes a new version; fork with a local id");
#endif
#ifndef MUTANT_JOB_REMOVED_STICKY
                if(existing->second.removed&&existing->second.removedBy!="author")fail(403,"the server owner removed this job");
#endif
                e=existing->second;
            }else{
#ifndef MUTANT_JOB_LIMITS
                // Live jobs count; removed ones make room (purged below when the server holds JobsMax entries).
                size_t own=0,live=0;for(const auto& v:entries_)if(!v.second.removed){++live;if(v.second.account==account)++own;}
                if(live>=JobsMax||own>=JobsPerAuthor)fail(403,"job storage limit reached");
#endif
                e.id=newId(nextJob_);e.account=account;
            }
#ifndef MUTANT_JOB_VERSIONS
            if(e.versions.size()>=JobVersionsMax)fail(403,"job has twenty versions");
#endif
            int64_t n=e.versions.empty()?1:e.versions.back().doc.value.get("version").integer()+1;
            // The server assigns identity; an imported author's label never grants ownership.
            std::string name=jobName(w.jobPlayerName(account,source));
            auto author=Value::object();author.set("key",account);author.set("name",name);
            d.value.set("id",e.id);d.value.set("version",n);d.value.set("author",author);d=jobdoc::parse(d.value);
            // The documents' bytes: an author's share, then the server's (the oldest removed entries make room).
            const size_t adding=d.canonical.size()+signature.size();
#ifndef MUTANT_JOB_DOC_BYTES
            if(documentBytes(account)+adding>JobAuthorBytesMax)fail(403,"job storage limit reached: this author's documents fill their share");
#endif
            while((existing==entries_.end()&&entries_.size()>=JobsMax)||documentBytes("")+adding>JobDocumentBytesMax){
                const Entry* old=nullptr;
                for(const auto& v:entries_)if(v.second.removed&&v.first!=e.id&&
#ifndef MUTANT_READY_FORGOTTEN
                    !(v.second.account==ReadyAccount&&v.second.removedBy!="author")&&   // (forgotten, it would come back with the next start)
#endif
                    (!old||v.second.versions.back().when<old->versions.back().when))old=&v.second;
#ifndef MUTANT_JOB_PURGE
                if(!old)
#endif
                fail(403,"job storage limit reached");
                purge(old->id);
            }
            e.name=name;e.removed=false;e.removedBy.clear();e.versions.push_back({d,now,signature});entries_[e.id]=e;
            if(existing==entries_.end())++nextJob_;
            published_[account]=now;dirty_=true;auto out=Value::object();out.set("id",e.id);out.set("version",n);out.set("digest",d.digest);return ok(out);
        }
        if(call=="job-remove"||call=="job-like"){
            fields(in,call=="job-like"?std::initializer_list<const char*>{"player","id","liked"}:std::initializer_list<const char*>{"player","id"});
#ifndef MUTANT_JOB_LIKE_TYPE
            if(call=="job-like"&&in.has("liked")&&in.get("liked").kind()!=Value::Bool)fail(400,"liked is boolean");
#endif
            const bool liked=!in.has("liked")||in.get("liked").boolean();
            auto& e=entry(str(in,"id"));
            if(call=="job-remove"){
                if(!owner&&account!=e.account)fail(403,"only the author or owner removes a job");
                // The owner's removal stays (a new version cannot show it again); the author's own does not.
                if(!(e.removed&&e.removedBy=="owner"))e.removedBy=account==e.account?"author":"owner";
                e.removed=true;
            }else{
                if(e.removed)fail(404,"job is hidden");
#ifndef MUTANT_JOB_LIKES_MAX
                if(liked&&!e.likes.count(account)&&e.likes.size()>=JobLikesMax)fail(403,"this job keeps no more likes");
#endif
#ifndef MUTANT_JOB_LIKES
#ifndef MUTANT_JOB_UNLIKE
                if(!liked)e.likes.erase(account);else
#endif
                e.likes.insert(account);
#else
                e.likes.insert(account+std::to_string(now)+std::to_string(e.likes.size()));
#endif
            }
            dirty_=true;auto out=Value::object();out.set("ok",true);out.set("likes",int64_t(e.likes.size()));return ok(out);
        }
        if(call=="job-run-start"){
            fields(in,{"id","version","digest","mode","team"});auto& e=entry(str(in,"id"));if(e.removed)fail(404,"job is hidden");
            const auto& v=version(e,number(in,"version",1,JobVersionLast));const auto digest=str(in,"digest",32),mode=str(in,"mode",8);const int64_t team=number(in,"team",0,0xffffff);
#ifndef MUTANT_JOB_DIGEST
            if(digest!=v.doc.digest)fail(403,"job digest does not match version");
#endif
            bool closed=false;if(p.openPlay=="on"){tally(p,now/1000);if(const auto no=locked(e,account);!no.empty()){if(!team)fail(403,no=="after"?"this one opens after another job":"this is the work of another side");closed=true;}}   // (with others: whoever may play it takes them along)
            allowed(p,v.doc);bool supported=false;for(const auto& m:v.doc.value.get("modes").items())if(m.string()==mode)supported=true;if(!supported)fail(403,"job does not support this mode");
#ifndef MUTANT_JOB_HOSTILE_POLICY
            if(mode=="hostile"&&p.hostile!="on")fail(403,"hostile mode is off on this server (hostile)");
#endif
#ifndef MUTANT_JOB_HOSTILE_ALONE
            if(mode=="hostile"&&!team)fail(403,"a hostile race starts together");
#endif
#ifndef MUTANT_JOB_START_RATE
            if(started_.count(account)&&now-started_.at(account)<JobStartEveryMs)fail(429,"one run start every 5 s");
#endif
            // His own active run does not count (a new start ends it, below); others' do, and a team's members by account.
            size_t active=0;std::set<std::string> members;int64_t start=now;
            for(const auto& r:runs_)if(!r.second.done&&r.second.account!=account){++active;
                if(team&&r.second.team==team){if(r.second.job!=e.id||r.second.digest!=digest||r.second.mode!=mode||now-r.second.start>10000)fail(403,"team belongs to another job or countdown");members.insert(r.second.account);start=std::min(start,r.second.start);}}
            if(active>=JobActiveMax||members.size()>=size_t(v.doc.value.get("team").get("max").integer()))fail(403,"run or team limit");
            // A new start abandons the account's active run: a lost result or a closed game never blocks him for JobRunMaxMs.
            for(auto& r:runs_)if(!r.second.done&&r.second.account==account){
#ifndef MUTANT_JOB_START_BLOCKS
                r.second.done=true;r.second.outcome="abandoned";r.second.when=now;r.second.track=Value();
#else
                fail(409,"finish or abandon your active run first");
#endif
            }
            Run r;r.id="run-"+std::to_string(nextRun_++);r.job=e.id;r.account=account;r.name=jobName(w.jobPlayerName(account,source));
            identity::PublicKey pub{};if(identity::keyOf(account,pub))r.relayId=identity::relayId(pub);
            r.version=in.get("version").integer();r.digest=digest;r.mode=mode;r.team=team;r.start=start;r.closed=closed;
            if(p.openPlay=="on"&&p.jobEvents&&mode==e.versions.back().doc.event){const int64_t every=p.jobEvents*60,at=start/1000+EventEarlySeconds,slot=at/every*every;const auto* due=eventAt(p,slot);
#ifndef MUTANT_JOB_EVENT_ANY_JOB
                r.event=due&&due->job==e.id;
#else
                r.event=due;
#endif
#ifndef MUTANT_JOB_EVENT_ANYTIME
                if(at-slot>EventLateSeconds+EventEarlySeconds)r.event=false;
#endif
            }
            runs_[r.id]=r;started_[account]=now;dirty_=true;return ok(runView(r));
        }
        if(call=="job-run-event"||call=="job-run-result"){
            if(call=="job-run-event")fields(in,{"run","events"});else fields(in,{"run","outcome","ms","events","track","score","side"});
            const auto id=str(in,"run",64);auto found=runs_.find(id);if(found==runs_.end())fail(404,"unknown run");Run r=found->second;
#ifndef MUTANT_JOB_RUN_SCOPE
            if(r.account!=account)fail(403,"only your own run");
#endif
#ifndef MUTANT_JOB_RESULT_ONCE
            if(r.done)fail(409,"run already ended");
#endif
            const bool result=call=="job-run-result";
            if(!result){eventBatch(r,in.get("events"),now,false);found->second=r;dirty_=true;auto out=Value::object();out.set("ok",true);out.set("stamps",r.stamps);return ok(out);}
            r.outcome=str(in,"outcome",16);r.ms=number(in,"ms",0,JobRunMaxMs);
            if(r.outcome!="finished"&&r.outcome!="failed"&&r.outcome!="abandoned")fail(400,"unknown run outcome");
            if(r.outcome=="finished"&&!in.get("track").isString())fail(400,"a finished run carries its track (DJT1)");
            // Only a finished run keeps its track (canonical, once the referee took it); a failed or abandoned one none.
#ifndef MUTANT_JOB_TRACK_KEPT
            r.track=r.outcome=="finished"?in.get("track"):Value();
#else
            r.track=in.get("track");
#endif
            r.when=now;r.done=true;if(in.has("side"))r.side=number(in,"side",0,mod::jobs::SidesMax-1);
            int64_t place=0,likes=0;
#ifdef MUTANT_JOB_EVENTS_REFUSED
            eventBatch(r,in.get("events"),now,true);
#endif
            // The referee. A refusal (403), of the last events or of the finish, ends the run: it is kept with the reason
            // in the player's runs, never on a board, and the same run cannot be offered again with another time or track.
            try{
#ifndef MUTANT_JOB_EVENTS_REFUSED
                eventBatch(r,in.get("events"),now,true);
#endif
                r.score=checkedScore(in.get("score"),r,now-r.start);
                if(r.outcome=="finished"){
                    const auto& d=version(entry(r.job),r.version).doc;
#ifndef MUTANT_JOB_TEAM_MIN
                    if(r.mode=="coop"){
                        std::set<std::string> members;
                        for(const auto& other:runs_)if(other.second.job==r.job&&other.second.digest==r.digest&&other.second.mode==r.mode&&other.second.team==r.team&&other.second.start==r.start)members.insert(other.second.account);
                        const auto minimum=size_t(d.value.get("team").get("min").integer());
                        if(members.size()<minimum||(minimum>1&&!r.team))fail(403,"the convoy did not have its minimum team at the start");
                    }
#endif
                    // 1. The track replayed through the mod's Runner (the claimed time within its slack).
                    auto replay=jobdoc::replay(d,r.track,r.ms,r.mode,r.team!=0);
                    // 2. The server's clock: not sooner than the line at 60 m/s, nor a track longer than the time since the start;
                    // and no claimed time shorter than the line at 60 m/s (a convoy's time is the members' together).
#ifndef MUTANT_JOB_CLOCK
                    if(now<r.start||double(now-r.start)<d.length*1000.0/quickest(d)||replay.samples.empty()||replay.samples.back().ms>now-r.start+3000)fail(403,"the finish arrived sooner than the server's clock allows");
#endif
#ifndef MUTANT_JOB_CLAIM_FLOOR
                    if(double(r.ms)<d.length*1000.0/quickest(d))fail(403,"the claimed time is shorter than the line at 60 m/s");
#endif
                    // 3. The relay's places of the runner (identity keys only: a relay id is an account there), over the whole
                    // track: to the finish for a race, to the last point for a convoy member (his replay does not finish).
                    r.verdict="track-only";
                    if(p.identity=="keys"&&!r.relay.empty()){
                        size_t matched=0,observed=0;int64_t finishStamp=0;
#ifndef MUTANT_JOB_RELAY_SPAN
                        const int64_t until=replay.finishMs?replay.finishMs:replay.samples.back().ms;
#else
                        const int64_t until=replay.finishMs;
#endif
                        for(const auto& s:r.relay){const int64_t t=s.ms-r.start;
                            if(t>until+1000)continue;
                            ++observed;
                            if(std::abs(t-replay.finishMs)<=1000&&inside(d.value.get("finish"),s.at)&&!finishStamp)finishStamp=s.ms;
                            auto at=std::lower_bound(replay.samples.begin(),replay.samples.end(),t,[](const jobdoc::Sample& a,int64_t b){return a.ms<b;});
                            if(at==replay.samples.end()){if(t<=replay.samples.back().ms+1000)at=std::prev(replay.samples.end());else continue;}
                            auto pos=at->at;double room=JobRelayMetres;
                            if(at!=replay.samples.begin()){const auto& a=*std::prev(at);if(at->ms>a.ms&&t>=a.ms){double f=double(t-a.ms)/double(at->ms-a.ms);for(size_t i=0;i<3;++i)pos[i]=a.at[i]+f*(at->at[i]-a.at[i]);
                                if(d.swift)room+=distance(a.at,at->at)*750/double(at->ms-a.ms);}}   // at 300 m/s a moment is 200 m
                            if(distance(pos,s.at)<=room)++matched;
                        }
#ifndef MUTANT_JOB_RELAY
                        if(r.relayLost||!observed||matched*10<observed*9)fail(403,"the track disagrees with the relay's places of the runner");
#endif
                        r.verdict="verified";
                        // A race started together ranks by the server's own finish stamp (from the common start), with
                        // the run's penalties added; a free start keeps the replayed time (its clock starts on leaving
                        // the start zone, which the server does not see).
#ifndef MUTANT_JOB_FINISH_STAMP
                        if(racing(r.mode)&&r.team&&finishStamp)r.ms=finishStamp-r.start+replay.penaltyMs;
#else
                        if(r.mode=="race"&&r.finish)r.ms=r.finish-r.start;
#endif
                    }
                }
            }catch(const Refused& e){
                if(e.status!=403)throw;
#ifndef MUTANT_JOB_REFUSED_OPEN
                r.verdict="refused";r.reason=std::string(e.what()).substr(0,200);r.track=Value();found->second=r;dirty_=true;
#endif
                throw;
            }
            if(!r.score.isNull())r.score.set("ms",r.ms);
            if(r.outcome=="finished"){
                // The track kept in its canonical spelling (the decoder skips separators: at most JobTrackBytes).
#ifndef MUTANT_JOB_TRACK_CANONICAL
                if(auto bytes=mod::route::unbase32(r.track.string().substr(5)))r.track=Value("DJT1-"+mod::route::base32(*bytes));
#endif
                // Convoy: the members who started together, by name, each account once, at most JobConvoyMax.
                if(r.mode=="coop"&&r.team){std::set<std::string> seen;
                    for(const auto& other:runs_)
                        if(other.second.job==r.job&&other.second.digest==r.digest&&other.second.mode=="coop"&&other.second.team==r.team&&other.second.start==r.start){
#ifndef MUTANT_JOB_CONVOY_CAP
                            if(!seen.insert(other.second.account).second||r.convoy.items().size()>=JobConvoyMax)continue;
#endif
                            r.convoy.push(jobName(other.second.name));}}
                // A points match between runners: its score, not its time, is what counts.
                const auto& matchDoc=version(entry(r.job),r.version).doc;const auto rule=pointsRule(matchDoc.value);
                if(!rule.isNull()&&racing(r.mode)){
#ifndef MUTANT_JOB_POINTS_BOUND
                    if(r.points>jobdoc::pointsMost(matchDoc,now-r.start)){r.verdict="refused";r.reason="more points than the time allows";r.track=Value();found->second=r;dirty_=true;fail(403,"more points than the time allows");}
#endif
                    if(r.team){auto& all=matches_[key(r.job,r.digest)];
                        auto m=std::find_if(all.begin(),all.end(),[&](const Match& x){return x.mode==r.mode&&x.team==r.team&&x.start==r.start;});
                        if(m==all.end()){if(all.size()>=JobMatchesMax)all.erase(std::min_element(all.begin(),all.end(),[](const Match& a,const Match& b){return a.when<b.when;}));all.push_back({r.mode,r.team,r.start,now,{}});m=std::prev(all.end());}
                        if(m->players.size()<JobMatchPlayers&&std::none_of(m->players.begin(),m->players.end(),[&](const Player& x){return x.account==r.account;}))m->players.push_back({r.account,r.name,r.points,r.side,r.verdict=="verified"});
                        size_t total=0;for(const auto& x:matches_)for(const auto& y:x.second)total+=y.players.size();
                        while(total>JobMatchRows){auto old=matches_.end();for(auto i=matches_.begin();i!=matches_.end();++i)if(!i->second.empty()&&(old==matches_.end()||i->second.front().when<old->second.front().when))old=i;if(old==matches_.end())break;total-=old->second.front().players.size();old->second.erase(old->second.begin());if(old->second.empty())matches_.erase(old);}}
                    ++entry(r.job).runs;r.done=true;found->second=r;dirty_=true;
                    int64_t rank=0;const auto all=p.jobBoard=="on"?ladder(p,key(r.job,r.digest),rule.get("teams").integer()>1,SIZE_MAX):Value::array();
                    for(const auto& x:all.items())if(x.get("account").string()==r.account)rank=x.get("place").integer();
                    auto out=runView(r,true);out.set("place",rank);out.set("likes",int64_t(0));out.set("points",r.points);return ok(out);}
                auto& b=boards_[key(r.job,r.digest)];
                auto mine=std::find_if(b.begin(),b.end(),[&](const Run& a){return a.account==r.account&&a.mode==r.mode;});
#ifndef MUTANT_JOB_BEST
                if(mine==b.end()||r.ms<mine->ms||(mine->verdict!="verified"&&r.verdict=="verified")){
#else
                {
#endif
                    if(mine!=b.end())b.erase(mine);
                    // A board row is what a board shows: no events, track or stamps (those stay in the player's runs).
                    Run row=r;
#ifndef MUTANT_JOB_BOARD_STRIP
                    row.events=Value::array();row.stamps=Value::array();row.relay.clear();row.stamped.clear();
#endif
                    b.push_back(row);
                    std::sort(b.begin(),b.end(),[](const Run& a,const Run& b){return a.ms!=b.ms?a.ms<b.ms:a.when<b.when;});if(b.size()>JobBoardMax)b.resize(JobBoardMax);
#ifndef MUTANT_JOB_BOARD_STRIP
                    bestTracks(b);
#endif
                }
                if(p.jobBoard=="on"){
                    int64_t rank=0;
                    for(const auto& row:b){
                        if(!ranked(p,row))continue;
                        ++rank;if(row.account==r.account&&row.mode==r.mode){place=rank;break;}
                    }
                }
#ifndef MUTANT_JOB_BOARD_ROWS
                boardRows();
#endif
                ++entry(r.job).runs;
                // Convoy finishers: the board place and one like, at most one every JobRewardEveryMs for an account and
                // once for a job version (saved in the game's like history).
                if(r.mode=="coop"){
#ifndef MUTANT_JOB_REWARD_RATE
                    if(!rewarded_.count(r.account)||now-rewarded_.at(r.account)>=JobRewardEveryMs)
#endif
#ifndef MUTANT_JOB_REWARD_ONCE
                    if(w.jobReward(r.account,"job:"+r.job+":"+r.digest,r.id,now/1000))
#else
                    if(w.jobReward(r.account,"job:"+r.id,r.id,now/1000))
#endif
                    {rewarded_[r.account]=now;likes=1;}
                }
            }
            found->second=r;dirty_=true;auto out=runView(r);out.set("place",place);out.set("likes",likes);return ok(out);
        }
        return error(404,"not found");
    }catch(const Refused& e){return error(e.status,e.what());}catch(const std::exception& e){return error(400,e.what());}
}
void Jobs::spot(uint64_t relayId,const std::array<double,3>& at,int64_t now){
    for(double n:at)if(!std::isfinite(n))return;
    std::lock_guard<std::mutex> g(lock_);
    for(auto& item:runs_){auto& r=item.second;if(r.done||now<r.start||!r.relayId||r.relayId!=relayId)continue;
        if(!r.relay.empty()&&now-r.relay.back().ms<1000)continue;
        if(r.relay.size()>=43201){r.relayLost=true;continue;}
        const auto last=r.relay.empty()?std::optional<RelaySample>():r.relay.back();
        r.relay.push_back({now,at});const auto& d=version(entry(r.job),r.version).doc.value;
        // The server's own stamps: a checkpoint the first time his relay place is inside it (any order), the finish
        // once every checkpoint is stamped.
        const auto& cps=d.get("checkpoints").items();
        for(const auto& c:cps)if(!r.stamped.count(c.get("id").string())&&passed(c,last?&last->at:nullptr,at,last?now-last->ms:0)){
            r.stamped.insert(c.get("id").string());auto stamp=Value::object();stamp.set("id",c.get("id"));stamp.set("server_ms",now);r.stamps.push(stamp);}
        if(!r.finish&&r.stamped.size()==cps.size()&&inside(d.get("finish"),at)){r.finish=now;auto stamp=Value::object();stamp.set("id","finish");stamp.set("server_ms",now);r.stamps.push(stamp);}
    }
}
Value Jobs::snapshot(uint64_t* generation) const {
    std::lock_guard<std::mutex> g(lock_);if(generation)*generation=dirty_.generation();auto out=Value::object();out.set("format",1);out.set("next_job",nextJob_);out.set("next_run",nextRun_);auto entries=Value::array();
    for(const auto& item:entries_){const auto& e=item.second;auto v=Value::object();v.set("id",e.id);v.set("account",e.account);v.set("name",e.name);v.set("removed",e.removed);if(e.removed)v.set("removed_by",e.removedBy);v.set("runs",e.runs);auto versions=Value::array(),likes=Value::array();
        for(const auto& x:e.versions){auto j=Value::object();j.set("job",x.doc.value);j.set("digest",x.doc.digest);j.set("when",x.when);j.set("signature",x.signature);versions.push(j);}for(const auto& a:e.likes)likes.push(a);
        v.set("versions",versions);v.set("likes",likes);entries.push(v);}
    out.set("entries",entries);auto runs=Value::array();for(const auto& r:runs_)runs.push(runSaved(r.second));out.set("runs",runs);
    auto boards=Value::array();for(const auto& b:boards_){auto v=Value::object(),rows=Value::array();v.set("key",b.first);for(const auto& r:b.second)rows.push(runSaved(r));v.set("rows",rows);boards.push(v);}out.set("boards",boards);
    auto matches=Value::array();for(const auto& x:matches_)for(const auto& m:x.second){auto v=Value::object(),l=Value::array();v.set("key",x.first);v.set("mode",m.mode);v.set("team",m.team);v.set("start",m.start);v.set("when",m.when);
        for(const auto& q:m.players){auto o=Value::object();o.set("account",q.account);o.set("name",q.name);o.set("points",q.points);o.set("side",q.side);o.set("verified",q.verified);l.push(o);}v.set("players",l);matches.push(v);}
    out.set("matches",matches);
    auto careers=Value::array();for(const auto& [who,c]:careers_){auto v=Value::object(),past=Value::array(),day=Value::array();v.set("account",who);v.set("name",c.name);for(auto n:c.past)past.push(n);for(auto n:c.today)day.push(n);v.set("past",past);v.set("today",day);if(c.goals){v.set("goals",c.goals);v.set("goal_week",c.goalWeek);}if(c.since||!c.side.empty()){auto e=Value::array();for(auto n:c.earned)e.push(n);v.set("side",c.side);v.set("since",c.since);v.set("earned",e);v.set("earned_today",c.earnedToday);}if(!c.done.empty()){auto l=Value::array();for(const auto& x:c.done)l.push(x);v.set("done",l);}careers.push(v);}
    out.set("careers",careers);out.set("career_day",careerDay_);if(goal_.week){auto v=Value::object();v.set("week",goal_.week);v.set("target",goal_.target);v.set("points",goal_.points);v.set("met",goal_.met);out.set("goal",v);}out.set("crews",crews_.save());
    auto pub=Value::object();for(const auto& p:published_)pub.set(p.first,p.second);out.set("published",pub);return out;
}
size_t Jobs::restore(const Value& in){
    if(in.isNull()){std::lock_guard<std::mutex> g(lock_);entries_.clear();runs_.clear();boards_.clear();matches_.clear();published_.clear();careers_.clear();careerDay_=0;goal_={};readyFor_.clear();nextJob_=nextRun_=1;dirty_=false;return 0;}
    // The top level is strict (an unknown format is another program's); each entry, run, board row and publish time below
    // is read alone and skipped when damaged, so one bad item never keeps the server from starting.
    Jobs next;size_t skipped=0;fields(in,{"format","next_job","next_run","entries","runs","boards","matches","published","careers","career_day","goal","crews"});
    if(number(in,"format",1,1)!=1)fail(400,"world file: unknown jobs format");
    next.nextJob_=uint64_t(number(in,"next_job",1,INT64_MAX));next.nextRun_=uint64_t(number(in,"next_run",1,INT64_MAX));
    if(!in.get("entries").isArray()||!in.get("runs").isArray()||!in.get("boards").isArray()||!in.get("published").isObject())fail(400,"world file: malformed jobs");
    auto skip=[&](const std::exception& e){
#ifdef MUTANT_JOB_RESTORE_STRICT
        throw e;
#endif
        (void)e;++skipped;};
    std::map<std::string,size_t> counts;
    // A job stored in an older format reads as the present one (mod/jobs.h), so its digest is another: its runs and its
    // board go over to the new one. "job:digest" as stored -> the digest now.
    std::map<std::string,std::string> converted;
    auto now=[&](const std::string& job,const std::string& digest){auto it=converted.find(key(job,digest));return it==converted.end()?digest:it->second;};
    for(const auto& v:in.get("entries").items())try{
        if(next.entries_.size()>=JobsMax)fail(400,"world file: jobs limit");
        fields(v,{"id","account","name","removed","removed_by","runs","versions","likes"});
        Entry e;e.id=str(v,"id",12);e.account=str(v,"account");e.name=jobName(v.get("name").isString()?v.get("name").string():std::string());e.runs=number(v,"runs",0,INT64_MAX);e.removed=v.get("removed").boolean();
        if(e.removed)e.removedBy=v.get("removed_by").isString()&&v.get("removed_by").string()=="author"?"author":"owner";
        if(e.id.size()!=12||e.id.find_first_not_of("0123456789abcdefghjkmnpqrstvwxyz")!=std::string::npos||!accountKeyText(e.account)||next.entries_.count(e.id))fail(400,"world file: bad job identity");
        if(!v.get("versions").isArray()||v.get("versions").items().empty()||v.get("versions").items().size()>JobVersionsMax)fail(400,"world file: bad job versions");
        for(const auto& ver:v.get("versions").items()){
            fields(ver,{"job","digest","when","signature"});
            Version x;x.doc=jobdoc::parse(ver.get("job"));x.when=number(ver,"when",0,INT64_MAX);x.signature=str(ver,"signature",1024,true);
            const auto stored=str(ver,"digest",32);const auto& format=ver.get("job").get("format");
#ifndef MUTANT_JOB_RESTORE_OLD_FORMAT
            const bool old=format.isInt()&&format.integer()<x.doc.value.get("format").integer();
#else
            const bool old=false;(void)format;
#endif
            if(old)converted[key(e.id,stored)]=x.doc.digest;
#ifndef MUTANT_JOB_RESTORE
            if((!old&&x.doc.digest!=stored)||x.doc.value.get("id").string()!=e.id||x.doc.value.get("author").get("key").string()!=e.account||(e.account==ReadyAccount?!e.versions.empty()&&x.doc.value.get("version").integer()<=e.versions.back().doc.value.get("version").integer():x.doc.value.get("version").integer()!=int64_t(e.versions.size()+1)))fail(400,"world file: inconsistent job version");
#endif
            e.versions.push_back(x);}
        // Likes: a damaged one or one past JobLikesMax is dropped.
        if(v.get("likes").isArray())for(const auto& a:v.get("likes").items())if(a.isString()&&accountKeyText(a.string())&&e.likes.size()<JobLikesMax)e.likes.insert(a.string());
        uint64_t serial=0;const std::string alphabet="0123456789abcdefghjkmnpqrstvwxyz";
        for(char c:e.id)serial=serial*32+alphabet.find(c);
        if(next.nextJob_<=serial&&e.account!=ReadyAccount)fail(400,"world file: job counter reused");
        if(!e.removed&&counts[e.account]>=JobsPerAuthor)fail(400,"world file: author's jobs limit");
        if(!e.removed)++counts[e.account];
        next.entries_.emplace(e.id,e);
    }catch(const std::exception& e){skip(e);}
    auto readRun=[&](const Value& v,bool row){
        fields(v,{"id","job","account","name","version","digest","mode","team","start","last_event","last_seq","last_client","done","outcome","verdict","ms","when","events","track","stamps","reason","convoy","score","event","closed"});
        Run r;r.event=v.get("event").boolean();r.closed=v.get("closed").boolean();r.id=str(v,"id",64);r.job=str(v,"job",12);r.account=str(v,"account");r.name=jobName(v.get("name").isString()?v.get("name").string():std::string());r.version=number(v,"version",1,JobVersionLast);r.digest=now(r.job,str(v,"digest",32));r.mode=str(v,"mode",8);r.team=number(v,"team",0,0xffffff);r.start=number(v,"start",0,INT64_MAX-JobRunMaxMs);
        r.lastEvent=number(v,"last_event",0,INT64_MAX);r.lastSeq=number(v,"last_seq",0,1000000000);r.lastClient=number(v,"last_client",0,JobRunMaxMs);r.ms=number(v,"ms",0,JobRunMaxMs);r.when=number(v,"when",0,INT64_MAX);r.done=v.get("done").boolean();r.outcome=str(v,"outcome",16,true);r.verdict=str(v,"verdict",16,true);
        r.reason=v.get("reason").isString()?v.get("reason").string().substr(0,200):std::string();
        // Trimmed to what the API keeps: the convoy's names (each once, at most JobConvoyMax), the first events, the stamps.
        if(v.get("convoy").isArray()){std::set<std::string> seen;for(const auto& n:v.get("convoy").items())if(n.isString()&&r.convoy.items().size()<JobConvoyMax&&seen.insert(jobName(n.string())).second)r.convoy.push(jobName(n.string()));}
        if(!row&&v.get("events").isArray())for(const auto& x:v.get("events").items())if(r.events.items().size()<JobEventsKept)r.events.push(x);
        if(!row&&v.get("stamps").isArray())for(const auto& x:v.get("stamps").items())if(r.stamps.items().size()<201)r.stamps.push(x);
        if(!accountKeyText(r.account)||(r.mode!="race"&&r.mode!="coop"&&r.mode!="hostile"))fail(400,"world file: malformed run");
        if(r.id.compare(0,4,"run-")!=0||r.id.size()<=4||r.id.substr(4).find_first_not_of("0123456789")!=std::string::npos||r.id.size()>22)fail(400,"world file: bad run id");
        uint64_t serial=0;try{serial=std::stoull(r.id.substr(4));}catch(...){fail(400,"world file: bad run id");}
        if(!serial||serial>=next.nextRun_)fail(400,"world file: run counter reused");
        if(v.get("done").kind()!=Value::Bool||(!r.verdict.empty()&&r.verdict!="verified"&&r.verdict!="track-only"&&r.verdict!="refused")||
           (r.done&&r.outcome!="finished"&&r.outcome!="failed"&&r.outcome!="abandoned"))fail(400,"world file: bad run result");
        // A track only on a finished run the referee took (a player's own run, not a board row), at most JobTrackBytes.
        const bool taken=r.done&&r.outcome=="finished"&&(r.verdict=="verified"||r.verdict=="track-only");
        if(taken&&!row){
            auto bytes=v.get("track").isString()&&v.get("track").string().compare(0,5,"DJT1-")==0?mod::route::unbase32(v.get("track").string().substr(5)):std::nullopt;
            if(!bytes)fail(400,"world file: bad run track");
            r.track=Value("DJT1-"+mod::route::base32(*bytes));if(r.track.string().size()>JobTrackBytes)fail(400,"world file: bad run track");}
        if(taken&&row&&v.get("track").isString()&&v.get("track").string().compare(0,5,"DJT1-")==0)if(auto bytes=mod::route::unbase32(v.get("track").string().substr(5))){
            r.track=Value("DJT1-"+mod::route::base32(*bytes));if(r.track.string().size()>JobTrackBytes)r.track=Value();}
        const auto& d=next.version(next.entry(r.job),r.version).doc;if(d.digest!=r.digest)fail(400,"world file: run digest mismatch");
        r.score=checkedScore(v.get("score"),r,JobRunMaxMs);
        // Interrupted runs cannot become verified after losing their relay evidence on restart.
        if(!r.done){r.done=true;r.outcome="abandoned";r.verdict="";}return r;};
    for(const auto& v:in.get("runs").items())try{
        if(next.runs_.size()>=JobRunsMax+JobActiveMax)fail(400,"world file: runs limit");
        auto r=readRun(v,false);if(!next.runs_.emplace(r.id,r).second)fail(400,"world file: duplicate run");
    }catch(const std::exception& e){skip(e);}
    for(const auto& b:in.get("boards").items())try{
        const auto stored=str(b,"key",64);const auto colon=stored.find(':');
        const auto k=colon==std::string::npos?stored:key(stored.substr(0,colon),now(stored.substr(0,colon),stored.substr(colon+1)));if(next.boards_.count(k)||!b.get("rows").isArray())fail(400,"world file: malformed board");std::set<std::string> seen;
        for(const auto& v:b.get("rows").items())try{
            auto r=readRun(v,true);
            if(!r.done||r.outcome!="finished"||(r.verdict!="verified"&&r.verdict!="track-only")||key(r.job,r.digest)!=k||next.boards_[k].size()>=JobBoardMax||!seen.insert(r.account+":"+r.mode).second)fail(400,"world file: inconsistent board");
            next.boards_[k].push_back(r);
        }catch(const std::exception& e){skip(e);}
        auto& rows=next.boards_[k];std::sort(rows.begin(),rows.end(),[](const Run& a,const Run& b){return a.ms!=b.ms?a.ms<b.ms:a.when<b.when;});bestTracks(rows);
    }catch(const std::exception& e){skip(e);}
#ifndef MUTANT_JOB_BOARD_ROWS
    next.boardRows();
#endif
    if(in.has("matches"))for(const auto& v:in.get("matches").items())try{   // worlds before the matches have none
        fields(v,{"key","mode","team","start","when","players"});const auto stored=str(v,"key",64);const auto colon=stored.find(':');if(colon==std::string::npos)fail(400,"world file: malformed match");
        const auto k=key(stored.substr(0,colon),now(stored.substr(0,colon),stored.substr(colon+1)));if(!next.entries_.count(stored.substr(0,colon)))fail(400,"world file: a match of no job");
        Match m;m.mode=str(v,"mode",8);m.team=number(v,"team",1,INT64_MAX);m.start=number(v,"start",0,INT64_MAX);m.when=number(v,"when",0,INT64_MAX);if(!racing(m.mode))fail(400,"world file: malformed match");
        std::set<std::string> seen;for(const auto& q:v.get("players").items()){fields(q,{"account","name","points","side","verified"});Player x;x.account=str(q,"account");x.name=jobName(q.get("name").isString()?q.get("name").string():std::string());x.points=number(q,"points",0,65535);x.side=number(q,"side",0,mod::jobs::SidesMax-1);x.verified=q.get("verified").boolean();
            if(!accountKeyText(x.account)||!seen.insert(x.account).second||m.players.size()>=JobMatchPlayers)fail(400,"world file: malformed match");
            m.players.push_back(x);}
        size_t total=m.players.size();for(const auto& x:next.matches_)for(const auto& y:x.second)total+=y.players.size();
        if(m.players.empty()||next.matches_[k].size()>=JobMatchesMax||total>JobMatchRows)fail(400,"world file: matches limit");
        next.matches_[k].push_back(std::move(m));
    }catch(const std::exception& e){skip(e);}
    for(const auto& p:in.get("published").members()){if(accountKeyText(p.first)&&p.second.isInt()&&p.second.integer()>=0)next.published_[p.first]=p.second.integer();else ++skipped;}
    if(in.has("career_day"))try{next.careerDay_=number(in,"career_day",0,1000000);}catch(const std::exception& e){skip(e);}
    if(in.has("goal"))try{const auto& v=in.get("goal");next.goal_={number(v,"week",1,1000000),number(v,"target",1,weekgoal::Most),number(v,"points",0,INT64_MAX/2),number(v,"met",0,INT64_MAX/2)};}catch(const std::exception& e){skip(e);}
    if(in.has("crews"))skipped+=next.crews_.load(in.get("crews"));
    for(const auto& v:in.get("careers").items())try{
        Career c;const auto who=str(v,"account");if(!accountKeyText(who))fail(400,"world file: malformed career");c.name=v.get("name").isString()?v.get("name").string().substr(0,200):std::string();
        for(auto [k,to]:{std::pair{"past",&c.past},{"today",&c.today}}){const auto& a=v.get(k).items();if(a.size()!=to->size())fail(400,"world file: malformed career");for(size_t i=0;i<a.size();++i){if(!a[i].isInt()||a[i].integer()<0)fail(400,"world file: malformed career");(*to)[i]=std::min(a[i].integer(),porterlevel::Most);}}
        if(v.has("side")){c.side=v.get("side").string();if(!c.side.empty()&&factions::index(c.side)<0)c.side.clear();c.since=std::max<int64_t>(0,v.get("since").integer());c.earnedToday=std::clamp<int64_t>(v.get("earned_today").integer(),0,porterlevel::Most);
            const auto& e=v.get("earned").items();for(size_t i=0;i<c.earned.size()&&i<e.size();++i)c.earned[i]=std::clamp<int64_t>(e[i].integer(),0,porterlevel::Most);}
        for(const auto& x:v.get("done").items())if(x.isString()&&x.string().size()==12&&c.done.size()<JobsDoneMost)c.done.insert(x.string());
        if(v.has("goals")){c.goals=std::clamp<int64_t>(v.get("goals").integer(),0,porterlevel::Most);c.goalWeek=std::max<int64_t>(0,v.get("goal_week").integer());}
        next.careers_[who]=c;
    }catch(const std::exception& e){skip(e);}
    std::lock_guard<std::mutex> g(lock_);entries_=std::move(next.entries_);runs_=std::move(next.runs_);boards_=std::move(next.boards_);matches_=std::move(next.matches_);published_=std::move(next.published_);careers_=std::move(next.careers_);crews_=std::move(next.crews_);careerDay_=next.careerDay_;goal_=next.goal_;readyFor_.clear();nextJob_=next.nextJob_;nextRun_=next.nextRun_;dirty_=false;
    return skipped;
}
}
