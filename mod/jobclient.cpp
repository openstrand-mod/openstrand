#include "../common/utf8.h"
#include "jobclient.h"
#include "../core/api.h"
#include "../world/json.h"
#include <algorithm>
namespace mod::jobclient {
namespace {
std::optional<json::Value> parsed(const std::string& body){try{return json::parse(body);}catch(const std::exception&){return std::nullopt;}}
std::string printable(const std::string& s){std::string o;for(unsigned char c:s)o+=char(c>=0x20&&c<0x7f&&c!='"'&&c!='\\'?c:'?');return o;}   // for the mod log
}
using json::quote;
std::string errorOf(const std::string& body){auto v=parsed(body);if(!v||!v->isObject())return {};return v->get("message").isString()?v->get("message").string():v->get("error").string();}   // the server: {"status","code","message"}
std::optional<Policy> policyOf(const std::string& body){
    auto v=parsed(body);if(!v||!v->isObject()||!v->get("policy").isObject())return std::nullopt;
    const auto& p=v->get("policy");Policy out;
    if(p.get("jobs").isString())out.jobs=p.get("jobs").string();
    if(auto t=jobs::tierOf(p.get("job_actions").string()))out.actions=*t;else return std::nullopt;
    out.saves=p.get("job_saves").string()=="on";out.fallback=p.get("job_fallback").string()=="on";out.board=p.get("job_board").string()!="off";
    out.hostile=p.get("hostile").isString()&&p.get("hostile").string()=="on";   // an older server says nothing: off
    if(p.get("hostile_damage").isString()){if(auto l=hostiledmg::levelOf(p.get("hostile_damage").string()))out.damage=*l;else out.hostile=false;}   // a level this build does not know: no hostile mode
    {const auto c=p.get("hostile_hit_cap").integer(),b=p.get("hostile_budget").integer();if(c>=1&&c<=1000)out.hitCap=float(c);if(b>=1&&b<=10000)out.budget=float(b);}
    {const auto r=p.get("hostile_round_blood").integer();if(r>=0&&r<=1000)out.roundBlood=float(r);}   // an older server says nothing: 0, the game's own effect only
    return out;
}
void apply(const std::optional<Policy>& p,jobaction::Facts& f){
#ifndef MUTANT_JOB_POLICY_LOCAL
    if(!p)return;
    f.limit=p->actions;f.saves=p->saves;f.fallback=p->fallback;f.hostile=f.hostile&&p->hostile;
    // Where a job may say what a hit costs, whoever opted in to stamina has every hostile race whose players do not shoot each other.
    using hostiledmg::Level;const auto rule=p->damage==Level::Job&&f.hostileConsent==Level::Stamina?Level::Stamina:p->damage;
#ifndef MUTANT_JOB_POLICY_CONSENT
    f.hostile=f.hostile&&hostiledmg::covers(f.hostileConsent,rule);   // a server above what this player opted in to: his hostile mode is off until he opts in again
#endif
    f.hostileLevel=f.hostile?rule:Level::Stamina;f.hostileHitCap=p->hitCap;f.hostileBudget=p->budget;f.hostileRoundBlood=p->roundBlood;
#else
    (void)p;(void)f;   // the mutant: the config's tier and switches stand whatever the server says
#endif
}
std::vector<Listed> listOf(const std::string& body){
    std::vector<Listed> out;auto v=parsed(body);if(!v)return out;
    for(const char* key:{"jobs","trials"})for(auto& j:v->get(key).items()){   // trials: drafts tried with others, offered only while someone asks
        Listed l;l.id=j.get("id").string();l.name=j.get("name").string();l.digest=j.get("digest").string();l.tier=j.get("tier").string();
        l.version=unsigned(j.get("version").integer());l.runs=j.get("runs").integer();l.likes=j.get("likes").integer();
        for(auto& m:j.get("modes").items())if(m.string()!="hostile"||!v->get("policy").has("hostile")||v->get("policy").get("hostile").string()=="on")l.modes.push_back(m.string());   // hostile: only where the server has it
        l.shoot=j.get("shoot").boolean(false);if(l.shoot&&(l.modes.empty()||v->get("policy").get("hostile_damage").string()=="stamina"))continue;   // nobody is shot on this server: it has nothing to offer here
        for(auto& t:j.get("traps").items())l.traps.push_back(t.string());
        l.text=j.get("text").string();l.author=j.get("author").string();l.lengthM=j.get("length_m").real();l.published=j.get("published").integer();l.region=unsigned(std::clamp<int64_t>(j.get("region").integer(),0,1000));
        {const auto& t=j.get("team");if(t.isObject()){l.teamMin=unsigned(std::clamp<int64_t>(t.get("min").integer(),1,jobs::TeamMax));l.teamMax=unsigned(std::clamp<int64_t>(t.get("max").integer(),1,jobs::TeamMax));}}
        {const auto& a=j.get("at");if(a.isArray()&&a.items().size()==3){l.at={a.items()[0].real(),a.items()[1].real(),a.items()[2].real()};l.place=std::isfinite(l.at.x)&&std::isfinite(l.at.y)&&std::isfinite(l.at.z)&&std::fabs(l.at.x)<16000&&std::fabs(l.at.z)<16000;}}
        l.match=j.get("ladder").isArray();l.trial=key[0]=='t';
        l.side=factions::index(j.get("faction").string());l.after=j.get("after").string();l.afterName=unicode::first(j.get("after_name").string(),jobs::NameMax);l.locked=j.get("locked").string();l.mine=j.get("mine").boolean(false);
        if(l.match&&!j.get("ladder").items().empty()){const auto& r=j.get("ladder").items()[0];const auto wins=r.get("wins").integer();l.best=r.get("name").string()+", "+std::to_string(wins)+(wins==1?" win":" wins");}
        else if(!l.match&&j.get("best").isArray()&&!j.get("best").items().empty()){const auto& r=j.get("best").items()[0];l.best=r.get("name").string()+", "+route::clock(uint64_t(std::max<int64_t>(0,r.get("ms").integer())));}
        out.push_back(l);}
    if(const auto& t=v->get("today");t.isObject())for(auto& l:out)if(!l.trial&&!l.id.empty()&&l.id==t.get("id").string()){
        l.today=true;l.todayLeft=std::clamp<int64_t>(t.get("left").integer(),0,86400);l.todayPlayers=std::clamp<int64_t>(t.get("players").integer(),0,100000);
        if(const auto& b=t.get("board");b.isArray()&&!b.items().empty()){const auto& r=b.items()[0];l.todayBest=unicode::first(r.get("name").string(),48)+", "+(r.has("points")?std::to_string(r.get("points").integer())+" points":route::clock(uint64_t(std::max<int64_t>(0,r.get("ms").integer()))));}}
    return out;
}
std::string medalOf(const std::optional<Week>& w,uint64_t id){
    if(w&&id)for(auto& r:w->rows)if(r.id==id&&r.place>=1&&r.place<=3&&r.points>0)return r.place==1?"1st this week":r.place==2?"2nd this week":"3rd this week";
    return {};}
std::optional<Week> weekOf(const std::string& body){
    const auto v=parsed(body);if(!v||!v->get("week").isObject())return std::nullopt;
    const auto& w=v->get("week");Week out;auto count=[](const json::Value& x,const char* k){return std::clamp<int64_t>(x.get(k).integer(),0,1000000);};
    out.left=std::clamp<int64_t>(w.get("left").integer(),0,7*86400);out.players=count(w,"players");
    auto row=[&](const json::Value& r){Porter p;p.place=unsigned(count(r,"place"));p.name=unicode::first(r.get("name").string(),48);p.points=count(r,"points");p.jobs=count(r,"jobs");p.wins=count(r,"wins");p.best=count(r,"best");p.made=count(r,"made");if(r.get("id").isString())p.id=std::strtoull(r.get("id").string().c_str(),nullptr,10);return p;};
    for(auto& r:w.get("rows").items())if(out.rows.size()<10&&r.isObject())out.rows.push_back(row(r));
    if(const auto& m=w.get("me");m.isObject()){auto p=row(m);p.mine=true;bool there=false;for(auto& x:out.rows)if(x.place==p.place)there=x.mine=true;if(!there&&p.place)out.rows.push_back(p);}
    if(const auto& g=w.get("goal");g.isObject())out.goal={std::clamp<int64_t>(g.get("points").integer(),0,1000000000),std::clamp<int64_t>(g.get("target").integer(),0,weekgoal::Most),count(g,"helped"),g.get("met").boolean(false),g.get("me").boolean(false)};
    for(auto& x:w.get("sides").items())if(const int s=factions::index(x.get("id").string());s>=0){out.sided=true;out.sides[size_t(s)]={count(x,"points"),count(x,"players")};}
    for(auto& x:w.get("lands").items())if(const int l=lands::index(x.get("id").string());l>=0)out.held[size_t(l)]=factions::index(x.get("side").string());
    return out;}
std::string rankText(const OnSide& s){return s.side<0||size_t(s.side)>=factions::Count?std::string():factions::rankName(size_t(s.side),s.standing);}
std::optional<Standing> standingOf(const std::string& body){
    const auto v=parsed(body);if(!v||!v->get("porters").isObject())return std::nullopt;
    const auto& w=v->get("porters");Standing out;auto id=[](const json::Value& x){return x.get("id").isString()?uint64_t(std::strtoull(x.get("id").string().c_str(),nullptr,10)):0;};
    auto points=[](const json::Value& x){return std::clamp<int64_t>(x.get("points").integer(),0,1000*porterlevel::Most);};
    if(const auto& m=w.get("me");m.isObject()){out.me=true;out.points=points(m);for(size_t i=0;i<porterlevel::Count;++i)out.deeds[i]=std::clamp<int64_t>(m.get("deeds").get(porterlevel::Keys[i]).integer(),0,porterlevel::Most);}
    const auto on=[](const json::Value& x){OnSide s;s.side=factions::index(x.get("faction").string());s.standing=std::clamp<int64_t>(x.get("standing").integer(),0,porterlevel::Most);return s;};
    if(const auto& m=w.get("me").get("side");m.isObject()){out.his=on(m);out.changeIn=std::clamp<int64_t>(m.get("change_in").integer(),0,factions::ChangeSeconds);}
    for(auto& r:w.get("here").items())if(const auto who=id(r);who&&out.here.size()<1024){out.here[who]=points(r);if(const auto m=unicode::first(r.get("crew").string(),8);!m.empty())out.marks[who]=m;if(const auto s=on(r);s.side>=0)out.sides[who]=s;}
    for(auto& r:w.get("best").items())if(out.best.size()<10){Porter p;p.place=unsigned(out.best.size()+1);p.id=id(r);p.name=unicode::first(r.get("name").string(),48);p.points=points(r);out.best.push_back(p);}
    return out;}
std::optional<Crews> crewsOf(const std::string& body){
    const auto v=parsed(body);if(!v||!v->get("crews").isObject())return std::nullopt;
    const auto& w=v->get("crews");Crews out;const auto number=[](const json::Value& x,const char* k){return x.get(k).isString()?uint64_t(std::strtoull(x.get(k).string().c_str(),nullptr,10)):0;};
    const auto count=[](const json::Value& x,const char* k){return std::clamp<int64_t>(x.get(k).integer(),0,1000000);};const auto text=[](const json::Value& x,const char* k,size_t most){return unicode::first(x.get(k).string(),most);};
    const auto crew=[&](const json::Value& x){Crew c;c.id=uint64_t(std::max<int64_t>(0,x.get("id").integer()));c.lead=number(x,"lead");c.name=text(x,"name",48);c.mark=text(x,"mark",8);c.by=text(x,"by",48);c.open=x.get("open").boolean(true);c.asked=x.get("asked").boolean(false);c.players=count(x,"players");c.here=count(x,"here");c.points=count(x,"points");return c;};
    for(auto& x:w.get("rows").items())if(out.rows.size()<20&&x.isObject())out.rows.push_back(crew(x));
    for(auto& x:w.get("invites").items())if(out.invites.size()<20&&x.isObject())out.invites.push_back(crew(x));
    if(const auto& m=w.get("mine");m.isObject()){out.mine=crew(m);out.leads=m.get("leads").boolean(false);out.place=count(m,"place");
        for(auto& x:m.get("members").items())if(out.mates.size()<500)out.mates.push_back({number(x,"id"),text(x,"name",48),x.get("here").boolean(false),x.get("lead").boolean(false),count(x,"points")});
        for(auto& x:m.get("asks").items())if(out.asks.size()<100)out.asks.push_back({number(x,"id"),text(x,"name",48)});
        std::stable_sort(out.mates.begin(),out.mates.end(),[](auto& a,auto& b){return a.here!=b.here?a.here:a.points>b.points;});}
    return out;}
std::optional<WorldEvent> eventOf(const std::string& body,uint64_t now){
    const auto v=parsed(body);if(!v||!v->get("event").isObject())return std::nullopt;
    const auto& e=v->get("event");WorldEvent out;out.id=e.get("id").string();out.name=unicode::first(e.get("name").string(),jobs::NameMax);out.digest=e.get("digest").string();out.start=e.get("start").integer();if(e.get("mode").string()=="race")out.mode="race";
    if(out.id.empty()||out.digest.size()<8||out.start<=0)return std::nullopt;
    const int64_t in=std::clamp<int64_t>(e.get("in").integer(),-3600,86400)*1000;out.at=in<0&&now<uint64_t(-in)?0:uint64_t(int64_t(now)+in);
    out.signedUp=unsigned(std::clamp<int64_t>(e.get("signed").integer(),0,100000));out.me=e.get("me").boolean(false);
    for(auto& w:e.get("who").items())if(out.who.size()<32&&w.get("id").isString())out.who.push_back({std::strtoull(w.get("id").string().c_str(),nullptr,10),unicode::first(w.get("name").string(),48)});
    return out;}
namespace {
std::optional<places::Listed> listedOf(const json::Value& v){
    places::Listed p;p.id=v.get("id").string();if(p.id.empty()||p.id.size()>16||p.id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789")!=std::string::npos||v.get("at").items().size()!=3)return std::nullopt;
    p.name=unicode::first(v.get("name").string(),jobs::NameMax);p.by=unicode::first(v.get("by").string(),48);p.hub=v.get("hub").boolean(false);p.mine=v.get("mine").boolean(false);p.version=v.get("version").integer();p.crew=v.get("crew").boolean(false);p.may=p.mine||v.get("may").boolean(false);if(v.get("last").isString())p.last=unicode::first(v.get("last").string(),48);
    p.region=unsigned(std::clamp<int64_t>(v.get("region").integer(),0,1000));p.metres=double(std::clamp<int64_t>(v.get("metres").integer(),1,1000));
    const auto& at=v.get("at").items();p.at={at[0].real(),at[1].real(),at[2].real()};return p;}
}
std::optional<WalksAnswer> walksOf(const std::string& body){
    const auto v=parsed(body);if(!v||!v->get("now").isInt())return std::nullopt;
    WalksAnswer a;a.now=v->get("now").integer();a.most=std::clamp<int64_t>(v->get("passers").integer(),0,12);
    for(auto& x:v->get("walks").items())if(a.ways.size()<64)try{
        passers::Way w;w.id=x.get("id").string();w.region=unsigned(std::clamp<int64_t>(x.get("region").integer(),0,1000));
        if(w.id.empty()||w.id.size()>16||w.id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789")!=std::string::npos||x.get("points").items().size()>passers::PointsMost)continue;
        for(auto& p:x.get("points").items()){const auto& n=p.items();if(n.size()==3)w.points.push_back({n[0].real(),n[1].real(),n[2].real()});}
        if(passers::usable(w.points))a.ways.push_back(std::move(w));}catch(const std::exception&){}
    return a;}
std::string walkText(unsigned region,const std::vector<jobs::Point>& way){
    std::string s="{\"region\":"+std::to_string(region)+",\"points\":[";char b[96];bool first=true;
    for(auto& p:way){std::snprintf(b,sizeof b,"%s[%.1f,%.1f,%.1f]",first?"":",",p.x,p.y,p.z);s+=b;first=false;}
    return s+"]}";}
std::optional<PlacesAnswer> placesOf(const std::string& body){
    const auto v=parsed(body);if(!v||!v->get("serial").isInt())return std::nullopt;
    PlacesAnswer a;a.serial=v->get("serial").integer();a.homes=v->get("homes").integer();a.same=v->get("same").boolean(false);a.owner=v->get("owner").boolean(false);
    for(auto& x:v->get("places").items())if(a.all.size()<4000)try{if(auto p=listedOf(x))a.all.push_back(std::move(*p));}catch(const std::exception&){}
    return a;}
std::optional<places::Listed> placeOf(const std::string& body){const auto v=parsed(body);if(!v||!v->isObject())return std::nullopt;try{return listedOf(*v);}catch(const std::exception&){return std::nullopt;}}
std::string levelText(int64_t points){const auto l=porterlevel::level(points);return "Level "+std::to_string(l)+", "+porterlevel::title(l);}
std::vector<Building> buildingOf(const std::string& body){
    std::vector<Building> v;const auto l=parsed(body);if(!l)return v;
    for(auto& r:l->get("builds").items()){const auto& id=r.get("id").string();const auto n=r.get("building").integer();if(id.empty()||id.size()>24||v.size()>=16)continue;v.push_back({id,unicode::first(r.get("name").string(),jobs::NameMax),unicode::first(r.get("by").string(),48),unsigned(n>0&&n<1000?n:0)});}
    return v;}
std::vector<Asking> askingOf(const std::string& body){
    std::vector<Asking> out;auto v=parsed(body);if(!v)return out;
    for(auto& a:v->get("asking").items()){
        Asking x;const auto& id=a.get("player").string();if(id.empty()||id.size()>20||id.find_first_not_of("0123456789")!=std::string::npos)continue;
        x.player=std::strtoull(id.c_str(),nullptr,10);x.name=a.get("name").string();x.mode=a.get("mode").string();x.digest=uint32_t(a.get("digest").integer());x.ago=a.get("ago").integer();x.event=a.get("event").boolean();
        if(x.player&&out.size()<64)out.push_back(x);}
    for(auto& a:v->get("running").items()){
        Asking x;const auto team=a.get("team").integer(),players=a.get("players").integer();if(team<1||team>0xffffff||players<1||out.size()>=128)continue;
        x.team=uint32_t(team);x.player=uint64_t(1)<<63|x.team;x.name=a.get("name").string();x.mode=a.get("mode").string();x.digest=uint32_t(a.get("digest").integer());x.since=std::clamp<int64_t>(a.get("since").integer(),0,43200);x.players=unsigned(std::min<int64_t>(players,999));out.push_back(x);}
    return out;
}
std::optional<Got> jobOf(const std::string& body,std::string* why){
    auto v=parsed(body);
    if(!v||!v->isObject()||!v->get("job").isObject()){if(why)*why="the server's answer has no job";return std::nullopt;}
    Got g;g.job=v->get("job").dump();g.digest=v->get("digest").string();g.paste=v->get("paste").string();g.mine=v->get("mine").boolean();return g;
}
bool serverId(const std::string& id){return id.size()==12&&id.find_first_not_of("0123456789abcdefghjkmnpqrstvwxyz")==std::string::npos;}
std::optional<Verdict> verdictOf(int status,const std::string& body){
    auto v=parsed(body);if(!v||!v->isObject())return std::nullopt;
    Verdict d;
    if(status==403){d.verdict="refused";d.reason=errorOf(body);if(d.reason.empty())d.reason=v->get("reason").string();return d;}
    if(status!=200)return std::nullopt;
    d.verdict=v->get("verdict").string();d.reason=v->get("reason").string();d.place=v->get("place").integer();d.likes=v->get("likes").integer();
    for(auto& n:v->get("convoy").items())d.convoy.push_back(n.isString()?n.string():n.get("name").string());
    if(d.verdict.empty())d.verdict=v->get("outcome").string();
    return d;
}
std::string text(const Verdict& d){
    if(d.verdict=="refused")return "The server did not take this result"+(d.reason.empty()?std::string():": "+d.reason);
    if(d.verdict=="not recorded")return "The server could not keep this result";
    std::string s=d.place?"Number "+std::to_string(d.place)+" on this server":std::string("Done");
    if(d.likes)s+=". "+std::to_string(d.likes)+(d.likes==1?" like":" likes");
    return s;
}

// ---- One run's reports ------------------------------------------------------------------------------------------------
Reporter::Reporter(std::string id,unsigned version,std::string digest,std::string mode,uint32_t team)
    :id_(std::move(id)),digest_(std::move(digest)),mode_(std::move(mode)),version_(version),team_(team){}
Reporter::Reporter(const jobs::Runner& r)
    :Reporter(r.job().id,r.job().version,r.digest(),jobs::modeName(r.mode()),
#ifndef MUTANT_JOB_REPORT_FREE_TOGETHER
              r.together()?r.team():0){}
#else
              r.team()){}
#endif
void Reporter::event(const jobs::TeamEvent& e,uint64_t ms){
    if(ended_||done_)return;
    // A match gives points every second: of those still waiting only the newest is worth telling.
    if(e.kind==jobs::EventKind::Points)events_.erase(std::remove_if(events_.begin(),events_.end(),[](const auto& x){return x.e.kind==jobs::EventKind::Points;}),events_.end());
    events_.push_back({e,ms});}
void Reporter::end(const std::string& outcome,uint64_t ms,const std::string& track,const std::string& score){if(ended_)return;score_=score;ended_=true;outcome_=outcome;ms_=ms;track_=track;}
std::string Reporter::batch(size_t most){
#ifdef MUTANT_JOB_REPORT_UNBATCHED
    most=events_.size();   // the mutant: every waiting event in one call
#endif
    out_.clear();std::string s="[";
    while(!events_.empty()&&out_.size()<most){auto e=events_.front();events_.pop_front();out_.push_back(e);
        if(out_.size()>1)s+=",";
        s+="{\"seq\":"+std::to_string(e.e.seq)+",\"kind\":\""+jobs::eventName(e.e.kind)+"\",\"arg\":"+std::to_string(e.e.arg)+",\"ms\":"+std::to_string(e.ms)+"}";}
    return s+"]";
}
uint64_t backoff(unsigned fails){
    if(!fails)return 0;
    uint64_t f=1;for(unsigned i=1;i<fails&&f<BackoffMax;++i)f*=2;
    return EventEveryMs*f;
}
namespace {
// No answer, too many calls, or the server failed: the same call later. 400/403 and the like are the server's word.
bool again(int status){
#ifndef MUTANT_JOB_REPORT_5XX_DROPS
    return status==0||status==429||status>=500;
#else
    return status==0||status==429;
#endif
}
}
std::optional<Request> Reporter::next(uint64_t now){
    if(busy_||done_)return std::nullopt;
    if(run_.empty()){
        if(startSent_)return std::nullopt;
        startSent_=true;busy_=true;
#ifndef MUTANT_JOB_REPORT_TEAM_ZERO
        const uint32_t team=team_;
#else
        const uint32_t team=0;   // the mutant: a convoy's runs each start alone on the server
#endif
        return Request{"run-start","POST",api::JobRunStart,"{\"id\":"+quote(id_)+",\"version\":"+std::to_string(version_)+",\"digest\":"+quote(digest_)
                       +",\"mode\":"+quote(mode_)+",\"team\":"+std::to_string(team)+"}"};}
    if(!events_.empty()&&(!ended_||events_.size()>EventsPerCall)&&(!lastEvents_||now>=lastEvents_+std::max(EventEveryMs,backoff(eventFails_)))){
        busy_=true;lastEvents_=now;return Request{"run-event","POST",api::JobRunEvent,"{\"run\":"+quote(run_)+",\"events\":"+batch(EventsPerCall)+"}"};}
#ifndef MUTANT_JOB_RESULT_STORM
    const bool resultDue=!resultAt_||now>=resultAt_+backoff(resultFails_);
#else
    const bool resultDue=true;   // the mutant: a failed result is sent again at once, every call
#endif
    if(ended_&&!resultSent_&&events_.size()<=EventsPerCall&&resultDue){
        busy_=true;resultSent_=true;
        return Request{"run-result","POST",api::JobRunResult,"{\"run\":"+quote(run_)+",\"outcome\":"+quote(outcome_)+",\"ms\":"+std::to_string(ms_)
                       +",\"events\":"+batch(EventsPerCall)+",\"track\":"+quote(track_)+",\"score\":"+score_+(side_?",\"side\":"+std::to_string(side_):std::string())+"}"};}
    return std::nullopt;
}
void Reporter::answer(const Request& r,const Answer& a,uint64_t now){
    busy_=false;
    if(r.tag=="run-start"){
        if(a.status==200){auto v=parsed(a.body);run_=v?v->get("run").string():std::string();if(run_.empty()){done_=true;refused_="the server's answer has no run";}}
        else{done_=true;refused_=a.status?std::to_string(a.status)+" "+errorOf(a.body):"no answer from the server";}
        return;}
    if(r.tag=="run-event"){
        if(again(a.status)){for(auto it=out_.rbegin();it!=out_.rend();++it)events_.push_front(*it);lastEvents_=now;++eventFails_;}   // again later
        else{eventFails_=0;if(a.status==200)sentEvents_+=out_.size();}
        out_.clear();return;}
    if(r.tag=="run-result"){
        if(again(a.status)){resultSent_=false;resultAt_=now;++resultFails_;for(auto it=out_.rbegin();it!=out_.rend();++it)events_.push_front(*it);out_.clear();return;}
        sentEvents_+=a.status==200?out_.size():0;out_.clear();
        verdict_=verdictOf(a.status,a.body);
        if(!verdict_){Verdict d;d.verdict="not recorded";d.reason=std::to_string(a.status)+" "+errorOf(a.body);verdict_=d;}
        done_=true;}
}

// ---- The loaded run's reports -----------------------------------------------------------------------------------------
bool Reports::same(const jobs::Runner* r,uint64_t serial) const {
#ifndef MUTANT_JOB_REPORT_ADDRESS
    return r&&serial==serial_;
#else
    (void)serial;return r&&r==for_;   // the mutant: the runner's address names the run
#endif
}
Reports::Tick Reports::tick(const jobs::Runner* r,uint64_t serial,const std::vector<std::pair<jobs::TeamEvent,uint64_t>>& own,const std::function<std::string()>& track,uint64_t now,const std::string& score){
    Tick t;
    const auto under=[](jobs::State s){return s==jobs::State::Running||s==jobs::State::Suspended;};
    if(r&&(!report_||report_->done())&&!same(r,serial)&&serverId(r->job().id)&&!trialId(r->job().id)&&!r->isLate()&&under(r->state())){
        report_=std::make_unique<Reporter>(*r);serial_=serial;for_=r;ended_=false;told_=false;
        t.notes.push_back("JOB report: run start, convoy "+std::to_string(r->team())+"\n");}
    // The run this report was for is gone (unloaded, another job loaded): abandoned for the server.
    if(report_&&!ended_&&!same(r,serial)){ended_=true;report_->end("abandoned",0,std::string());}
    if(report_&&same(r,serial)){
        for(auto& e:own)report_->event(e.first,e.second);
        const auto st=r->state();
        if(!ended_&&(st==jobs::State::Finished||st==jobs::State::Failed||st==jobs::State::Abandoned)){
            ended_=true;const bool done=st==jobs::State::Finished;report_->side(r->side());
            report_->end(done?"finished":st==jobs::State::Failed?"failed":"abandoned",done?r->result():r->elapsed(),done&&track?track():std::string(),score);}}
    if(!report_)return t;
    t.post=report_->next(now);
    if(report_->done()&&!told_){told_=true;
        if(auto v=report_->verdict()){
            t.notes.push_back("JOB verdict "+printable(v->verdict)+" place "+std::to_string(v->place)+" likes "+std::to_string(v->likes)+(v->reason.empty()?std::string():" ("+printable(v->reason)+")")+"\n");
            if(same(r,serial))t.verdict=jobs::pointsOf(r->job())&&jobs::racing(r->mode())&&v->place?"Number "+std::to_string(v->place)+" on this server's ladder":text(*v);}
        else t.notes.push_back("JOB run not recorded by the server: "+printable(report_->refused())+"\n");}
    return t;
}

// ---- The worker -------------------------------------------------------------------------------------------------------
Worker::Worker(std::function<Answer(const Request&)> send):send_(std::move(send)){thread_=std::thread([this]{run();});}
Worker::~Worker(){{std::lock_guard<std::mutex> g(lock_);stop_=true;}wake_.notify_all();if(thread_.joinable())thread_.join();}
void Worker::post(Request r){
    {std::lock_guard<std::mutex> g(lock_);
     if(in_.size()<QueueMax)in_.push_back(std::move(r));
#ifndef MUTANT_JOB_WORKER_DROPS
     else out_.push_back({std::move(r),Answer{}});   // full: no answer, at once
#endif
    }
    wake_.notify_all();}
std::vector<std::pair<Request,Answer>> Worker::take(){std::lock_guard<std::mutex> g(lock_);auto v=std::move(out_);out_.clear();return v;}
size_t Worker::pending() const {std::lock_guard<std::mutex> g(lock_);return in_.size()+(sending_?1:0);}
void Worker::run(){
    for(;;){
        Request r;
        {std::unique_lock<std::mutex> g(lock_);wake_.wait(g,[this]{return stop_||!in_.empty();});if(stop_)return;r=std::move(in_.front());in_.pop_front();sending_=true;}
        Answer a=send_(r);
        {std::lock_guard<std::mutex> g(lock_);sending_=false;out_.push_back({std::move(r),std::move(a)});}   // taken every tick
    }
}
}
