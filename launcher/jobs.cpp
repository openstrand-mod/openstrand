#include "../core/api.h"
#include "jobs.h"
#include "../common/json.h"
#include <algorithm>
#include <stdexcept>
namespace launcher::jobs {
namespace {
using V=json::Value;
[[noreturn]] void bad(const std::string& s){throw std::runtime_error(s);}
bool plain(const std::string& s,size_t most){return s.size()<=most&&std::all_of(s.begin(),s.end(),[](unsigned char c){return c>=32&&c!=127;});}
bool id(const std::string& s){return !s.empty()&&s.size()<=format::IdMax&&s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")==std::string::npos;}
std::string modeText(format::Mode m){return m==format::Mode::Coop?"convoy":format::modeName(m);}
std::string modes(const format::Job& j){std::string s;for(auto m:j.modes)s+=(s.empty()?"":", ")+modeText(m);return s;}
std::string rulesSummary(const format::Job& j){
    std::string s;
    auto add=[&](const std::string& x){s+=(s.empty()?"":", ")+x;};
    if(j.line)add("within "+std::to_string(j.line->width)+" m of the line");
    for(auto& r:j.restrictions){std::string n;using R=format::Rule;
        switch(r.rule){case R::Corridor:if(j.line)continue;n="along the line";break;case R::NoVehicles:n="on foot only";break;case R::TimeLimit:n=r.seconds%60?std::to_string(r.seconds)+" s at most":std::to_string(r.seconds/60)+" min at most";break;
            case R::MinCases:n="carry "+std::to_string(r.cases)+" cases or more";break;case R::NoDeath:n="nobody may die";break;case R::NoDown:n="nobody may go down";break;case R::NoCaught:n="nobody may be caught by BTs";break;case R::NoFastTravel:n="no fast travel";break;}
        add(n+(r.on==format::On::Warn?" (only a warning)":r.on==format::On::Penalty?" (costs time)":""));}
    return s.empty()?"No rules of its own":s;
}
// What is in the way, by the strongest thing the job does.
std::string holds(format::Tier t,bool saves){
    const std::string s=t==format::Tier::Message?"Nobody in the way":t==format::Tier::Weather?"Timefall":t==format::Tier::Enemies?"Enemies":"A boss";
    return s+(saves?", changes your save":"");}
std::string players(unsigned from,unsigned to){return from==to?std::to_string(to)+(to==1?" player":" players"):std::to_string(from)+" to "+std::to_string(to)+" players";}
bool answer(const strand::Target& t,const strand::Transport& io,const std::string& method,const std::string& path,const std::string& body,V& v,std::string& why){
    strand::Http h;if(!strand::call(t,io,method,strand::base(t)+path,body,h)){why="The server did not answer.";return false;}
    if(h.status!=200){why="The server refused the job request (HTTP "+std::to_string(h.status)+").";return false;}
    try{v=json::parseFile(h.body,16*1024*1024);if(!v.isObject())bad("object required");}
    catch(const std::exception&){why="The server's job answer cannot be read.";return false;}return true;
}
format::Mode readMode(const std::string& s){if(s=="coop")return format::Mode::Coop;if(s=="race")return format::Mode::Race;if(s=="hostile")return format::Mode::Hostile;bad("Choose convoy, race or hostile mode.");}
}
std::string damageOf(const strand::Policy& p){
    const auto v=p.value("hostile_damage");
    if(v.empty())return "stamina";
    if(v!="stamina"&&v!="full"&&v!="job")bad("This server's hostile_damage rule is not one this launcher knows.");
    return v;}
Rules rules(const strand::Policy& p){
    Rules r{p.server,format::tierOf(p.value("job_actions")),p.value("job_saves")=="on",p.value("job_fallback")=="on",p.value("job_board")=="on",p.value("hostile")=="on","stamina",{}};
    try{r.damage=damageOf(p);}catch(const std::exception&){r.damage="";}   // an unknown level queues nothing hostile
    for(auto& s:p.settings)if(s.key=="hostile_damage")r.damageText=s.text;
    return r;}
std::string modeLabel(format::Mode m,const Rules& r){
    if(m==format::Mode::Coop)return "Convoy";
    if(m==format::Mode::Race)return "Race";
    return r.damage=="full"?"Hostile: full damage (gunfire and hits cost blood)":r.damage=="job"?"Hostile: as the job says":"Hostile: stamina only";}
std::string refused(const format::Job& j,const Rules& r,format::Mode m){
#ifndef MUTANT_JOBS_POLICY_TIER
    if(!r.actions||format::tier(j)>*r.actions)return "This server does not allow what this job brings.";
#endif
#ifndef MUTANT_JOBS_POLICY_SAVES
    if(format::writesSave(j)&&!r.saves)return "This job changes saves, and this server does not allow that.";
#endif
#ifndef MUTANT_JOBS_POLICY_FALLBACK
    if(format::usesFallback(j)&&!r.fallback)return "This job needs a boss battle from the private room, and this server does not allow that.";
#endif
#ifndef MUTANT_JOBS_POLICY_HOSTILE
    if(m==format::Mode::Hostile&&!r.hostile)return "This server has no hostile races.";
#endif
    if(m==format::Mode::Hostile&&r.damage!="stamina"&&r.damage!="full"&&r.damage!="job")return "This server has a rule for hostile races that this launcher does not know.";
    if(m==format::Mode::Hostile&&format::shoots(j)&&r.damage=="stamina")return "Players shoot each other in this job, and this server does not allow that.";
#ifndef MUTANT_JOBS_MODE
    if(!j.has(m))return "This job does not offer that mode.";
#endif
    return {};
}
// A name with a bar in it is one cell, not two: nobody writes likes of his own into the row.
std::string cell(std::string s){for(auto& c:s)if(c=='|')c='/';return s;}
std::string Listed::text() const{return cell(title)+" | "+cell(author)+" | "+modes+" | "+std::to_string(likes)+(likes==1?" like":" likes")+" | "+summary;}
std::string Detail::text() const {
    std::string s=job.name+"\r\n"+(job.text.empty()?"":job.text+"\r\n")+"Made by "+(job.author?job.author->name:"an unknown player")+"\r\n"+modes(job)+". "+players(job.teamMin,job.teamMax)+"\r\n"+
        holds(format::tier(job),format::writesSave(job))+"\r\n"+rulesSummary(job)+"\r\n";
    if(job.stages.size()>1)s+=std::to_string(job.stages.size())+" stages\r\n";
    return s;
}
Detail imported(const std::string& text){
    const auto a=text.find_first_not_of(" \t\r\n"),b=text.find_last_not_of(" \t\r\n");std::string why;
    auto j=format::decodePaste(a==std::string::npos?std::string():text.substr(a,b-a+1),&why);
#ifndef MUTANT_JOBS_PASTE_CHECK
    if(!j)bad(why);
#else
    if(!j)j=format::Job{};
#endif
    return {*j,format::encodePaste(*j),false,0};
}
bool list(const strand::Target& t,const strand::Transport& io,const std::string& sort,const std::string& mode,std::vector<Listed>& out,std::string& why){
    out.clear();
#ifndef MUTANT_JOBS_FILTER
    if((sort!="new"&&sort!="likes")||(!mode.empty()&&mode!="coop"&&mode!="race"&&mode!="hostile")){why="Choose New or Most liked, and a job mode.";return false;}
#endif
    V v;if(!answer(t,io,"GET",api::Jobs+std::string("?sort=")+sort+"&mode="+mode,"",v,why))return false;
    try{
        if(v.get("format").integer()!=1||!v.get("jobs").isArray()||v.get("jobs").items().size()>500)bad("not a job list");
        std::vector<Listed> next;
        for(auto& x:v.get("jobs").items()){
            Listed r;r.id=x.get("id").string();r.title=x.get("name").string();r.author=x.get("author").string();r.likes=x.get("likes").integer();r.version=unsigned(x.get("version").integer());
#ifndef MUTANT_JOBS_LIST_CHECK
            if(!id(r.id)||!plain(r.title,format::NameMax)||!plain(r.author,128)||!r.version||r.version>format::VersionMax||!x.get("likes").isInt()||r.likes<0||!x.get("modes").isArray()||x.get("modes").items().empty()||!x.get("traps").isArray())bad("damaged job list");
#endif
            for(auto& m:x.get("modes").items())r.modes+=(r.modes.empty()?"":", ")+modeText(readMode(m.string()));
            if(!format::tierOf(x.get("tier").string()))bad("unknown action tier");
            r.summary=holds(*format::tierOf(x.get("tier").string()),x.get("saves").boolean());
            if(x.get("rules_text").isString()&&plain(x.get("rules_text").string(),2048)&&!x.get("rules_text").string().empty())r.summary+=" | "+x.get("rules_text").string();
            next.push_back(r);
        }
        out=std::move(next);
    }catch(const std::exception&){why="The server's job list cannot be read.";return false;}return true;
}
bool detail(const strand::Target& t,const strand::Transport& io,const Listed& row,Detail& out,std::string& why){
    if(!id(row.id)||!row.version){why="Invalid job selection.";return false;}
    V v;if(!answer(t,io,"GET",api::Job+std::string("?id=")+row.id+"&version="+std::to_string(row.version),"",v,why))return false;
    try{auto d=imported(v.get("paste").string());
#ifndef MUTANT_JOBS_DETAIL_CHECK
        if(d.job.id!=row.id||d.job.version!=row.version||format::digestHex(d.job)!=v.get("digest").string())bad("wrong job version");
#endif
        d.liked=v.get("liked").boolean();d.likes=v.has("likes")?v.get("likes").integer():row.likes;out=std::move(d);
    }catch(const std::exception&){why="The server's job details cannot be read.";return false;}return true;
}
bool like(const strand::Target& t,const strand::Transport& io,const std::string& token,Detail& d,bool liked,std::string& why){
#ifndef MUTANT_JOBS_LIKE_AUTH
    if(!id(d.job.id)||t.account.empty()||(!(t.sign&&t.keys)&&token.empty())){why="Connect to the group server before liking a job.";return false;}
    if(!token.empty()&&(token.size()>64||token.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=std::string::npos)){why="Invalid job credential.";return false;}
#endif
    V b=V::object();b.set("id",d.job.id);b.set("player",t.account);b.set("liked",liked);
    // strand::call adds signatures; the token header is preserved by this thin transport adapter.
    auto withToken=[&](const std::string& method,const std::string& path,const strand::Headers& headers,const std::string& body,strand::Http& h){auto hs=headers;if(!token.empty())hs.emplace_back("X-Coop-Job-Token",token);return io(method,path,hs,body,h);};
    V v;if(!answer(t,withToken,"POST",api::JobLike,b.dump(),v,why))return false;
#ifndef MUTANT_JOBS_LIKE_REPLY
    if(v.get("ok").kind()!=V::Bool||!v.get("ok").boolean()||!v.get("likes").isInt()||v.get("likes").integer()<0){why="The server did not confirm the like.";return false;}
#endif
    d.liked=liked;d.likes=v.get("likes").integer();return true;
}
Queue queue(const Detail& d,const Rules& r,format::Mode m){
    auto checked=imported(d.paste);auto why=refused(checked.job,r,m);if(!why.empty())bad(why);
    if(r.server.empty())bad("Read this server's job rules first.");
    return {checked.paste,r.server,format::modeName(m),m==format::Mode::Hostile?r.damage:std::string()};
}
Queue remembered(const std::string& ini){return {strand::iniGet(ini,"launcher","queued_job"),strand::iniGet(ini,"launcher","queued_job_server"),strand::iniGet(ini,"launcher","queued_job_mode"),strand::iniGet(ini,"launcher","queued_job_damage")};}
std::string remember(const std::string& ini,const Queue& q){auto s=strand::iniSet(ini,"launcher","queued_job",q.paste);s=strand::iniSet(s,"launcher","queued_job_server",q.server);s=strand::iniSet(s,"launcher","queued_job_damage",q.damage);return strand::iniSet(s,"launcher","queued_job_mode",q.mode);}
void use(Session& s,const Queue& q){s.queuedJob=q.paste;s.queuedJobServer=q.server;s.queuedJobMode=q.mode;s.queuedJobDamage=q.damage;s.playJobs=!q.paste.empty();}
std::string launched(const std::string& ini,const Session& s,bool started){
#ifndef MUTANT_JOBS_QUEUE_CONSUME
    if(!started||s.group==Group::None||!s.playJobs)return ini;
#else
    (void)s;(void)started;
#endif
    return remember(ini,{});
}
std::string configKeys(const Session& s){
#ifndef MUTANT_JOBS_QUEUE_OPTIN
    if(!s.playJobs)return {};
#else
    if(s.queuedJob.empty())return {};
#endif
#ifndef MUTANT_JOBS_QUEUE_SERVER
    if(s.group==Group::None||s.jobRulesServer.empty()||s.queuedJobServer!=s.jobRulesServer)bad("The queued job belongs to another server. Clear it in Jobs or join that server.");
#endif
    Rules r{s.jobRulesServer,format::tierOf(s.jobActions),s.jobSaves,s.jobFallback,s.jobBoard,s.jobHostile,s.jobHostileDamage,{}};
    const auto mode=readMode(s.queuedJobMode);
    auto q=queue(imported(s.queuedJob),r,mode);
#ifndef MUTANT_JOBS_DAMAGE_ASK_AGAIN
    // The player opted in to one level of hostile damage: a server (or a later change of its rule) that says another asks again.
    if(mode==format::Mode::Hostile&&s.queuedJobDamage!=r.damage)bad("This server's hostile damage is now "+r.damage+", not "+(s.queuedJobDamage.empty()?std::string("what you queued the job under"):s.queuedJobDamage)+". Queue the job again to opt in to it.");
#endif
    V keys=V::object();keys.set("job",q.paste);keys.set("job_mode",q.mode);keys.set("job_actions",s.jobActions);keys.set("job_saves",s.jobSaves);keys.set("job_arena_fallback",s.jobFallback);{const bool open=s.openPlay&&s.jobHostile&&q.mode!="hostile";keys.set("hostile",q.mode=="hostile"||open);if(q.mode=="hostile"||open)keys.set("hostile_damage",open?std::string(s.jobHostileDamage=="job"?"job":"stamina"):q.damage);}
    if(!s.publishJobs){keys.set("jobs",true);if(!s.jobToken.empty())keys.set("job_token",s.jobToken);}
#ifdef MUTANT_JOBS_QUEUE_DROPPED
    keys.set("job","");
#endif
    auto text=keys.dump();return ","+text.substr(1,text.size()-2);
}
}
