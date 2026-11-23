#include "jobs.h"
#include "api.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
namespace world {
namespace {
using json::Value;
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
std::string key(const std::string& id,const std::string& digest){return id+":"+digest;}
// What a runner and the launcher are told of this server's rules for jobs (the mod's config job_actions and job_saves,
// and whether its arena fallback may run here).
Value policyView(const Policy& p){auto v=Value::object();v.set("jobs",p.jobs);v.set("job_actions",p.jobActions);v.set("job_saves",p.jobSaves);v.set("job_fallback",p.jobFallback);v.set("job_board",p.jobBoard);v.set("hostile",p.hostile);return v;}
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
// Event kinds by name, in mod::jobs::EventKind's order (1..11).
bool eventKind(const std::string& k){
    for(const char* n:{"started","checkpoint","stage","trigger","delivered","objective","breach","area_in","area_out","finished","failed"})if(k==n)return true;
    return false;}
std::string newId(uint64_t n){const char* digits="0123456789abcdefghjkmnpqrstvwxyz";std::string out(12,'0');for(size_t i=12;i>0;){out[--i]=digits[n&31];n>>=5;}return out;}
void eventBatch(Jobs::Run& r,const Value& events,int64_t now,bool finishing){
    if(!events.isArray()||events.items().size()>JobEventBatchMax||r.events.items().size()+events.items().size()>JobEventsMax)fail(400,"too many events");
#ifndef MUTANT_JOB_EVENT_RATE
    if(!finishing&&r.lastEvent&&now-r.lastEvent<JobEventEveryMs)fail(429,"one event call a second");
#endif
    for(auto e:events.items()){
        // The runner's events (mod/jobs.h EventKind, named): its sequence (per player and run, from 1), the kind, the
        // argument as the convoy's JobEvent carries it, and the run's clock.
        fields(e,{"seq","kind","arg","ms"});
        const auto seq=number(e,"seq",1,65535),ms=number(e,"ms",0,JobRunMaxMs);number(e,"arg",0,65535);
        if(!eventKind(str(e,"kind",16)))fail(400,"unknown event kind");
#ifndef MUTANT_JOB_EVENT_ORDER
        if(seq<=r.lastSeq||ms<r.lastClient||now<r.start||ms>now-r.start+3000)fail(403,"events out of order or ahead of server clock");
#endif
        r.lastSeq=seq;r.lastClient=ms;e.set("server_ms",now);r.events.push(e);
    }
    if(!finishing)r.lastEvent=now;
}
Value runSaved(const Jobs::Run& r){
    Value v=Value::object();v.set("id",r.id);v.set("job",r.job);v.set("account",r.account);v.set("name",r.name);v.set("version",r.version);v.set("digest",r.digest);v.set("mode",r.mode);v.set("team",r.team);v.set("start",r.start);
    v.set("last_event",r.lastEvent);v.set("last_seq",r.lastSeq);v.set("last_client",r.lastClient);v.set("done",r.done);v.set("outcome",r.outcome);v.set("verdict",r.verdict);v.set("ms",r.ms);v.set("when",r.when);v.set("events",r.events);v.set("track",r.track);v.set("stamps",r.stamps);
    v.set("reason",r.reason);v.set("convoy",r.convoy);return v;
}
}
bool jobCall(const std::string& c){return c=="jobs"||c=="job"||c=="job-publish"||c=="job-remove"||c=="job-like"||c=="job-token"||c=="job-run-start"||c=="job-run-event"||c=="job-run-result"||c=="job-board"||c=="job-runs";}
Jobs::Entry& Jobs::entry(const std::string& id){auto i=entries_.find(id);if(i==entries_.end())fail(404,"unknown job");return i->second;}
const Jobs::Version& Jobs::version(const Entry& e,int64_t n) const {
    if(n==0&&!e.versions.empty())return e.versions.back();
    for(const auto& v:e.versions)if(v.doc.value.get("version").integer()==n)return v;
    fail(404,"unknown job version");
}
Value Jobs::runView(const Run& r,bool priv) const {
    auto v=Value::object();v.set("run",r.id);v.set("id",r.job);v.set("version",r.version);v.set("digest",r.digest);v.set("mode",r.mode);v.set("team",r.team);v.set("name",r.name);v.set("server_ms",r.start);
    v.set("outcome",r.outcome);v.set("ms",r.ms);v.set("verified",r.verdict=="verified");v.set("verdict",r.verdict);v.set("when",r.when);v.set("done",r.done);
    if(r.mode=="coop")v.set("convoy",r.convoy);
    if(!r.reason.empty())v.set("reason",r.reason);
    if(priv){v.set("events",r.events);v.set("track",r.track);v.set("stamps",r.stamps);}return v;
}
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
    out.set("board",rows);return out;
}
Value Jobs::listingLocked(const Policy& p,const std::string& query,bool geometry) const {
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
        row.set("id",e->id);row.set("version",d.get("version"));row.set("digest",v.doc.digest);row.set("name",d.get("name"));row.set("text",d.get("text"));row.set("author",e->name);row.set("modes",d.get("modes"));row.set("team",d.get("team"));row.set("tier",v.doc.tier);row.set("traps",v.doc.traps);row.set("saves",v.doc.saves);row.set("length_m",v.doc.length);row.set("runs",e->runs);row.set("likes",int64_t(e->likes.size()));row.set("published",v.when);
        row.set("best",board(p,e->id,v.doc.digest,3).get("board"));
        if(geometry){row.set("start",d.get("start"));row.set("finish",d.get("finish"));row.set("route",d.get("route"));row.set("checkpoints",d.get("checkpoints"));row.set("areas",d.get("areas"));}
        list.push(row);}
    out.set("jobs",list);return out;
}
Value Jobs::listing(const Policy& p,const std::string& q,bool geometry) const {std::lock_guard<std::mutex> g(lock_);return listingLocked(p,q,geometry);}
void Jobs::prune(int64_t now){
    for(auto i=runs_.begin();i!=runs_.end();){if(!i->second.done&&now-i->second.start>JobRunMaxMs){i->second.done=true;i->second.outcome="abandoned";i->second.when=now;dirty_=true;}++i;}
    size_t finished=0;for(const auto& r:runs_)if(r.second.done)++finished;
    while(finished>JobRunsMax){auto old=runs_.end();for(auto i=runs_.begin();i!=runs_.end();++i)if(i->second.done&&(old==runs_.end()||i->second.when<old->second.when))old=i;if(old==runs_.end())break;runs_.erase(old);--finished;}
}
Reply Jobs::api(World& w,const std::string& method,const std::string& call,const std::string& query,const std::string& body,const std::string& signer,const std::string& token,const std::string& signature,int64_t now){
    try{
        if(!jobCall(call))return error(404,"not found");
        const auto p=w.policy();const bool read=call=="jobs"||call=="job"||call=="job-board"||call=="job-runs";
        if(method!=(read?"GET":"POST"))return error(404,"not found");
        Value in=Value::object();auto q=queryFields(query);
        if(!read){if(body.size()>1024*1024)fail(400,"job body too large");in=json::parse(body);}
        if(call=="jobs"){std::lock_guard<std::mutex> g(lock_);return ok(listingLocked(p,query,false));}
        if(call=="job-token"){
            fields(in,{"player","publish"});const auto account=str(in,"player");
            if(in.has("publish")&&in.get("publish").kind()!=Value::Bool)fail(400,"publish is boolean");
#ifndef MUTANT_JOB_SIGNER
            if((p.identity=="keys"||identity::accountIsKey(account))&&signer.empty())fail(401,"job token needs a signed call");
            if(!signer.empty()&&signer!=account)fail(403,"call acts only for its signer");
#endif
            if(!accountKeyText(account)||w.banned(account))fail(403,"invalid or banned player");
            return ok(w.apiJobToken(account,in.get("publish").boolean(),now/1000));
        }
        std::string account=signer;bool publishing=call=="job-publish";
        if(account.empty()&&!token.empty())account=w.jobAccount(token,publishing,now/1000);
        if(account.empty()&&!read)fail(403,"a job token or signed call is required");
        if(!account.empty()&&w.banned(account))fail(403,"player is banned");
        if(in.has("player")){
            const auto named=str(in,"player");
#ifndef MUTANT_JOB_SCOPE
            if(named!=account)fail(403,"job token and signed calls act only for their player");
#endif
        }
        const bool owner=!signer.empty()&&signer==w.owner();
        std::lock_guard<std::mutex> g(lock_);prune(now);
        if(call=="job-runs"){
            if(q.size()>1||(!q.empty()&&!q.count("player")))fail(400,"unknown runs query");
            if(account.empty()||(!q["player"].empty()&&q["player"]!=account))fail(403,"only your own runs");
            auto out=Value::object(),list=Value::array();for(const auto& r:runs_)if(r.second.account==account)list.push(runView(r.second,true));out.set("runs",list);return ok(out);
        }
        if(call=="job"||call=="job-board"){
            for(const auto& f:q)if(f.first!="id"&&f.first!=(call=="job"?"version":"digest"))fail(400,"unknown job query");
            auto& e=entry(q["id"]);
            if(e.removed){
                bool own=e.account==account;
                for(const auto& r:runs_)if(r.second.job==e.id&&r.second.account==account)own=true;
                for(const auto& b:boards_)for(const auto& r:b.second)if(r.job==e.id&&r.account==account)own=true;
                if(!own&&!owner)fail(404,"job is hidden");
            }
            if(call=="job-board"){const auto digest=q["digest"].empty()?e.versions.back().doc.digest:q["digest"];return ok(board(p,e.id,digest));}
            const auto& v=version(e,q["version"].empty()?0:queryInt(q["version"]));auto out=Value::object();out.set("job",v.doc.value);out.set("digest",v.doc.digest);out.set("paste",jobdoc::paste(v.doc));out.set("tier",v.doc.tier);out.set("traps",v.doc.traps);return ok(out);
        }
        if(call=="job-publish"){
            fields(in,{"player","job"});
#ifndef MUTANT_JOB_POLICY
            if(p.jobs=="nobody"||(p.jobs=="owner"&&!owner)||(p.jobs=="members"&&!w.apiMe(account).get("member").boolean()))fail(403,"publishing is restricted by jobs policy");
#endif
#ifndef MUTANT_JOB_PUBLISH_RATE
            if(published_.count(account)&&now-published_.at(account)<JobPublishEveryMs)fail(429,"one publish a minute");
#endif
            auto d=jobdoc::parse(in.get("job"));allowed(p,d);const auto wanted=d.value.get("id").string();
            auto existing=entries_.find(wanted);Entry e;
            if(existing!=entries_.end()){
#ifndef MUTANT_JOB_AUTHOR
                if(existing->second.account!=account)fail(403,"only the author publishes a new version; fork with a local id");
#endif
                e=existing->second;
            }else{
#ifndef MUTANT_JOB_LIMITS
                size_t own=0;for(const auto& v:entries_)if(v.second.account==account)++own;
                if(entries_.size()>=JobsMax||own>=JobsPerAuthor)fail(403,"job storage limit reached");
#endif
                e.id=newId(nextJob_);e.account=account;
            }
#ifndef MUTANT_JOB_VERSIONS
            if(e.versions.size()>=JobVersionsMax)fail(403,"job has twenty versions");
#endif
            int64_t n=e.versions.empty()?1:e.versions.back().doc.value.get("version").integer()+1;
            // The server assigns identity; an imported author's label never grants ownership.
            std::string name=cutText(w.jobPlayerName(account),24,96);
            auto author=Value::object();author.set("key",account);author.set("name",name);
            d.value.set("id",e.id);d.value.set("version",n);d.value.set("author",author);d=jobdoc::parse(d.value);
            e.name=name;e.removed=false;e.versions.push_back({d,now,signature});entries_[e.id]=e;
            if(existing==entries_.end())++nextJob_;
            published_[account]=now;dirty_=true;auto out=Value::object();out.set("id",e.id);out.set("version",n);out.set("digest",d.digest);return ok(out);
        }
        if(call=="job-remove"||call=="job-like"){
            fields(in,{"player","id"});auto& e=entry(str(in,"id"));
            if(call=="job-remove"){
                if(!owner&&account!=e.account)fail(403,"only the author or owner removes a job");
                e.removed=true;
            }else{
                if(e.removed)fail(404,"job is hidden");
                
#ifndef MUTANT_JOB_LIKES
                e.likes.insert(account);
#else
                e.likes.insert(account+std::to_string(now)+std::to_string(e.likes.size()));
#endif
            }
            dirty_=true;auto out=Value::object();out.set("ok",true);out.set("likes",int64_t(e.likes.size()));return ok(out);
        }
        if(call=="job-run-start"){
            fields(in,{"id","version","digest","mode","team"});auto& e=entry(str(in,"id"));if(e.removed)fail(404,"job is hidden");
            const auto& v=version(e,number(in,"version",1,20));const auto digest=str(in,"digest",32),mode=str(in,"mode",8);const int64_t team=number(in,"team",0,0xffffff);
#ifndef MUTANT_JOB_DIGEST
            if(digest!=v.doc.digest)fail(403,"job digest does not match version");
#endif
            allowed(p,v.doc);bool supported=false;for(const auto& m:v.doc.value.get("modes").items())if(m.string()==mode)supported=true;if(!supported)fail(403,"job does not support this mode");
#ifndef MUTANT_JOB_HOSTILE_POLICY
            if(mode=="hostile"&&p.hostile!="on")fail(403,"hostile mode is off on this server (hostile)");
#endif
#ifndef MUTANT_JOB_HOSTILE_ALONE
            if(mode=="hostile"&&!team)fail(403,"a hostile race starts together");
#endif
            size_t active=0,members=0;int64_t start=now;
            for(const auto& r:runs_)if(!r.second.done){++active;if(r.second.account==account)fail(409,"finish or abandon your active run first");
                if(team&&r.second.team==team){if(r.second.job!=e.id||r.second.digest!=digest||r.second.mode!=mode||now-r.second.start>10000)fail(403,"team belongs to another job or countdown");++members;start=std::min(start,r.second.start);}}
            if(active>=JobActiveMax||members>=size_t(v.doc.value.get("team").get("max").integer()))fail(403,"run or team limit");
            Run r;r.id="run-"+std::to_string(nextRun_++);r.job=e.id;r.account=account;r.name=w.jobPlayerName(account);
            identity::PublicKey pub{};if(identity::keyOf(account,pub))r.relayId=identity::relayId(pub);
            r.version=in.get("version").integer();r.digest=digest;r.mode=mode;r.team=team;r.start=start;runs_[r.id]=r;dirty_=true;return ok(runView(r));
        }
        if(call=="job-run-event"||call=="job-run-result"){
            if(call=="job-run-event")fields(in,{"run","events"});else fields(in,{"run","outcome","ms","events","track"});
            const auto id=str(in,"run",64);auto found=runs_.find(id);if(found==runs_.end())fail(404,"unknown run");Run r=found->second;
#ifndef MUTANT_JOB_RUN_SCOPE
            if(r.account!=account)fail(403,"only your own run");
#endif
#ifndef MUTANT_JOB_RESULT_ONCE
            if(r.done)fail(409,"run already ended");
#endif
            const bool result=call=="job-run-result";eventBatch(r,in.get("events"),now,result);
            if(!result){found->second=r;dirty_=true;auto out=Value::object();out.set("ok",true);out.set("stamps",r.stamps);return ok(out);}
            r.outcome=str(in,"outcome",16);r.ms=number(in,"ms",0,JobRunMaxMs);r.track=in.get("track");r.when=now;r.done=true;
            if(r.outcome!="finished"&&r.outcome!="failed"&&r.outcome!="abandoned")fail(400,"unknown run outcome");
            int64_t place=0;
            if(r.outcome=="finished"){
                const auto& d=version(entry(r.job),r.version).doc;
                if(!r.track.isString())fail(400,"a finished run carries its track (DJT1)");
                // The referee. A refusal (403) ends the run: it is kept with the reason in the player's runs, never
                // on a board, and the same run cannot be offered again with another time or track.
                try{
#ifndef MUTANT_JOB_TEAM_MIN
                    if(r.mode=="coop"){
                        size_t members=0;
                        for(const auto& other:runs_)if(other.second.job==r.job&&other.second.digest==r.digest&&other.second.mode==r.mode&&other.second.team==r.team&&other.second.start==r.start)++members;
                        const auto minimum=size_t(d.value.get("team").get("min").integer());
                        if(members<minimum||(minimum>1&&!r.team))fail(403,"the convoy did not have its minimum team at the start");
                    }
#endif
                    // 1. The track replayed through the mod's Runner (the claimed time within its slack).
                    auto replay=jobdoc::replay(d,r.track,r.ms,r.mode,r.team!=0);
                    // 2. The server's clock: not sooner than the line at 60 m/s, nor a track longer than the time since the start.
#ifndef MUTANT_JOB_CLOCK
                    if(now<r.start||double(now-r.start)<d.length*1000.0/60.0||replay.samples.empty()||replay.samples.back().ms>now-r.start+3000)fail(403,"the finish arrived sooner than the server's clock allows");
#endif
                    // 3. The relay's places of the runner (identity keys only: a relay id is an account there).
                    r.verdict="track-only";
                    if(p.identity=="keys"&&!r.relay.empty()){
                        size_t matched=0,observed=0;int64_t finishStamp=0;
                        for(const auto& s:r.relay){const int64_t t=s.ms-r.start;
                            if(t>replay.finishMs+1000)continue;
                            ++observed;
                            if(std::abs(t-replay.finishMs)<=1000&&inside(d.value.get("finish"),s.at)&&!finishStamp)finishStamp=s.ms;
                            auto at=std::lower_bound(replay.samples.begin(),replay.samples.end(),t,[](const jobdoc::Sample& a,int64_t b){return a.ms<b;});
                            if(at==replay.samples.end()){if(t<=replay.samples.back().ms+1000)at=std::prev(replay.samples.end());else continue;}
                            auto pos=at->at;
                            if(at!=replay.samples.begin()){const auto& a=*std::prev(at);if(at->ms>a.ms&&t>=a.ms){double f=double(t-a.ms)/double(at->ms-a.ms);for(size_t i=0;i<3;++i)pos[i]=a.at[i]+f*(at->at[i]-a.at[i]);}}
                            if(distance(pos,s.at)<=JobRelayMetres)++matched;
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
                }catch(const Refused& e){
                    if(e.status!=403)throw;
#ifndef MUTANT_JOB_REFUSED_OPEN
                    r.verdict="refused";r.reason=e.what();found->second=r;dirty_=true;
#endif
                    throw;
                }
                // Convoy: the members who started together, by name, on every member's row.
                if(r.mode=="coop"&&r.team)for(const auto& other:runs_)
                    if(other.second.job==r.job&&other.second.digest==r.digest&&other.second.mode=="coop"&&other.second.team==r.team&&other.second.start==r.start)r.convoy.push(other.second.name);
                auto& b=boards_[key(r.job,r.digest)];
                auto mine=std::find_if(b.begin(),b.end(),[&](const Run& a){return a.account==r.account&&a.mode==r.mode;});
#ifndef MUTANT_JOB_BEST
                if(mine==b.end()||r.ms<mine->ms||(mine->verdict!="verified"&&r.verdict=="verified")){
#else
                {
#endif
                    if(mine!=b.end())b.erase(mine);
                    b.push_back(r);
                    std::sort(b.begin(),b.end(),[](const Run& a,const Run& b){return a.ms!=b.ms?a.ms<b.ms:a.when<b.when;});if(b.size()>JobBoardMax)b.resize(JobBoardMax);
                }
                if(p.jobBoard=="on"){
                    int64_t rank=0;
                    for(const auto& row:b){
                        if(!ranked(p,row))continue;
                        ++rank;if(row.account==r.account&&row.mode==r.mode){place=rank;break;}
                    }
                }
                ++entry(r.job).runs;
                // Convoy finishers: the board place and one like each, saved in the game's like history.
                if(r.mode=="coop")w.jobReward(r.account,r.id,now/1000);
            }
            found->second=r;dirty_=true;auto out=runView(r);out.set("place",place);out.set("likes",r.outcome=="finished"&&r.mode=="coop"?1:0);return ok(out);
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
        r.relay.push_back({now,at});const auto& d=version(entry(r.job),r.version).doc.value;
        // The server's own stamps: a checkpoint the first time his relay place is inside it (any order), the finish
        // once every checkpoint is stamped.
        const auto& cps=d.get("checkpoints").items();
        for(const auto& c:cps)if(!r.stamped.count(c.get("id").string())&&inside(c,at)){
            r.stamped.insert(c.get("id").string());auto stamp=Value::object();stamp.set("id",c.get("id"));stamp.set("server_ms",now);r.stamps.push(stamp);}
        if(!r.finish&&r.stamped.size()==cps.size()&&inside(d.get("finish"),at)){r.finish=now;auto stamp=Value::object();stamp.set("id","finish");stamp.set("server_ms",now);r.stamps.push(stamp);}
    }
}
Value Jobs::snapshot() const {
    std::lock_guard<std::mutex> g(lock_);auto out=Value::object();out.set("format",1);out.set("next_job",nextJob_);out.set("next_run",nextRun_);auto entries=Value::array();
    for(const auto& item:entries_){const auto& e=item.second;auto v=Value::object();v.set("id",e.id);v.set("account",e.account);v.set("name",e.name);v.set("removed",e.removed);v.set("runs",e.runs);auto versions=Value::array(),likes=Value::array();
        for(const auto& x:e.versions){auto j=Value::object();j.set("job",x.doc.value);j.set("digest",x.doc.digest);j.set("when",x.when);j.set("signature",x.signature);versions.push(j);}for(const auto& a:e.likes)likes.push(a);
        v.set("versions",versions);v.set("likes",likes);entries.push(v);}
    out.set("entries",entries);auto runs=Value::array();for(const auto& r:runs_)runs.push(runSaved(r.second));out.set("runs",runs);
    auto boards=Value::array();for(const auto& b:boards_){auto v=Value::object(),rows=Value::array();v.set("key",b.first);for(const auto& r:b.second)rows.push(runSaved(r));v.set("rows",rows);boards.push(v);}out.set("boards",boards);
    auto pub=Value::object();for(const auto& p:published_)pub.set(p.first,p.second);out.set("published",pub);return out;
}
void Jobs::restore(const Value& in){
    if(in.isNull()){std::lock_guard<std::mutex> g(lock_);entries_.clear();runs_.clear();boards_.clear();published_.clear();nextJob_=nextRun_=1;dirty_=false;return;}
    Jobs next;fields(in,{"format","next_job","next_run","entries","runs","boards","published"});
    if(number(in,"format",1,1)!=1)fail(400,"world file: unknown jobs format");
    next.nextJob_=uint64_t(number(in,"next_job",1,INT64_MAX));next.nextRun_=uint64_t(number(in,"next_run",1,INT64_MAX));
    if(!in.get("entries").isArray()||in.get("entries").items().size()>JobsMax)fail(400,"world file: jobs limit");
    std::map<std::string,size_t> counts;
    for(const auto& v:in.get("entries").items()){
        fields(v,{"id","account","name","removed","runs","versions","likes"});
        Entry e;e.id=str(v,"id",12);e.account=str(v,"account");e.name=str(v,"name",96);e.runs=number(v,"runs",0,INT64_MAX);e.removed=v.get("removed").boolean();
        if(e.id.size()!=12||e.id.find_first_not_of("0123456789abcdefghjkmnpqrstvwxyz")!=std::string::npos||!accountKeyText(e.account)||++counts[e.account]>JobsPerAuthor||next.entries_.count(e.id))fail(400,"world file: bad job identity");
        if(!v.get("versions").isArray()||v.get("versions").items().empty()||v.get("versions").items().size()>JobVersionsMax)fail(400,"world file: bad job versions");
        for(const auto& ver:v.get("versions").items()){
            fields(ver,{"job","digest","when","signature"});
            Version x;x.doc=jobdoc::parse(ver.get("job"));x.when=number(ver,"when",0,INT64_MAX);x.signature=str(ver,"signature",1024,true);
#ifndef MUTANT_JOB_RESTORE
            if(x.doc.digest!=str(ver,"digest",32)||x.doc.value.get("id").string()!=e.id||x.doc.value.get("author").get("key").string()!=e.account||x.doc.value.get("version").integer()!=int64_t(e.versions.size()+1))fail(400,"world file: inconsistent job version");
#endif
            e.versions.push_back(x);}
        if(!v.get("likes").isArray()||v.get("likes").items().size()>MaxAccounts)fail(400,"world file: bad job likes");
        for(const auto& a:v.get("likes").items())if(!accountKeyText(a.string())||!e.likes.insert(a.string()).second)fail(400,"world file: bad job like");
        uint64_t serial=0;const std::string alphabet="0123456789abcdefghjkmnpqrstvwxyz";
        for(char c:e.id)serial=serial*32+alphabet.find(c);
        if(next.nextJob_<=serial)fail(400,"world file: job counter reused");
        next.entries_.emplace(e.id,e);
    }
    auto readRun=[&](const Value& v){
        fields(v,{"id","job","account","name","version","digest","mode","team","start","last_event","last_seq","last_client","done","outcome","verdict","ms","when","events","track","stamps","reason","convoy"});
        Run r;r.id=str(v,"id",64);r.job=str(v,"job",12);r.account=str(v,"account");r.name=str(v,"name",96);r.version=number(v,"version",1,20);r.digest=str(v,"digest",32);r.mode=str(v,"mode",8);r.team=number(v,"team",0,0xffffff);r.start=number(v,"start",0,INT64_MAX-JobRunMaxMs);
        r.lastEvent=number(v,"last_event",0,INT64_MAX);r.lastSeq=number(v,"last_seq",0,1000000000);r.lastClient=number(v,"last_client",0,JobRunMaxMs);r.ms=number(v,"ms",0,JobRunMaxMs);r.when=number(v,"when",0,INT64_MAX);r.done=v.get("done").boolean();r.outcome=str(v,"outcome",16,true);r.verdict=str(v,"verdict",16,true);r.events=v.get("events");r.track=v.get("track");r.stamps=v.get("stamps");r.reason=str(v,"reason",200,true);r.convoy=v.get("convoy");
        if(!r.convoy.isArray()||r.convoy.items().size()>32)fail(400,"world file: malformed run");
        for(const auto& n:r.convoy.items())if(!n.isString()||n.string().size()>96)fail(400,"world file: malformed run");
        if(!accountKeyText(r.account)||(r.mode!="race"&&r.mode!="coop"&&r.mode!="hostile")||!r.events.isArray()||r.events.items().size()>JobEventsMax||!r.stamps.isArray()||r.stamps.items().size()>201)fail(400,"world file: malformed run");
        if(r.id.compare(0,4,"run-")!=0||r.id.size()<=4||r.id.substr(4).find_first_not_of("0123456789")!=std::string::npos||r.id.size()>22)fail(400,"world file: bad run id");
        uint64_t serial=0;try{serial=std::stoull(r.id.substr(4));}catch(...){fail(400,"world file: bad run id");}
        if(!serial||serial>=next.nextRun_)fail(400,"world file: run counter reused");
        if(v.get("done").kind()!=Value::Bool||(!r.verdict.empty()&&r.verdict!="verified"&&r.verdict!="track-only"&&r.verdict!="refused")||
           (r.done&&r.outcome!="finished"&&r.outcome!="failed"&&r.outcome!="abandoned")||
           (r.outcome=="finished"&&(!r.track.isString()||r.track.string().size()>64*1024)))fail(400,"world file: bad run result");
        const auto& d=next.version(next.entry(r.job),r.version).doc;if(d.digest!=r.digest)fail(400,"world file: run digest mismatch");
        // Interrupted runs cannot become verified after losing their relay evidence on restart.
        if(!r.done){r.done=true;r.outcome="abandoned";r.verdict="";}return r;};
    if(!in.get("runs").isArray()||in.get("runs").items().size()>JobRunsMax+JobActiveMax)fail(400,"world file: runs limit");
    for(const auto& v:in.get("runs").items()){auto r=readRun(v);if(!next.runs_.emplace(r.id,r).second)fail(400,"world file: duplicate run");}
    if(!in.get("boards").isArray()||in.get("boards").items().size()>JobsMax*JobVersionsMax)fail(400,"world file: boards limit");
    for(const auto& b:in.get("boards").items()){const auto k=str(b,"key",64);if(next.boards_.count(k)||!b.get("rows").isArray()||b.get("rows").items().size()>JobBoardMax)fail(400,"world file: malformed board");std::set<std::string> seen;
        for(const auto& v:b.get("rows").items()){auto r=readRun(v);if(!r.done||r.outcome!="finished"||(r.verdict!="verified"&&r.verdict!="track-only")||key(r.job,r.digest)!=k||!seen.insert(r.account+":"+r.mode).second)fail(400,"world file: inconsistent board");next.boards_[k].push_back(r);}
        std::sort(next.boards_[k].begin(),next.boards_[k].end(),[](const Run& a,const Run& b){return a.ms!=b.ms?a.ms<b.ms:a.when<b.when;});}
    if(!in.get("published").isObject())fail(400,"world file: publish rates");
    for(const auto& p:in.get("published").members()){if(!accountKeyText(p.first)||!p.second.isInt()||p.second.integer()<0)fail(400,"world file: publish rate");next.published_[p.first]=p.second.integer();}
    std::lock_guard<std::mutex> g(lock_);entries_=std::move(next.entries_);runs_=std::move(next.runs_);boards_=std::move(next.boards_);published_=std::move(next.published_);nextJob_=next.nextJob_;nextRun_=next.nextRun_;dirty_=false;
}
}
