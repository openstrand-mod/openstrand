// Jobs tab oracle: real shared format/config readers, fake HTTP, signed requests; no game clients.
#include "jobs.h"
#include "../common/json.h"
#include "../world/signatures.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#define TEST_LABEL "launcher job board"
#include "../common/test_support.h"
namespace jb=launcher::jobs;
namespace j=mod::jobs;
namespace st=launcher::strand;
namespace id=world::identity;
using V=json::Value;
template<class F> static bool refuses(F f){try{f();return false;}catch(const std::exception&){return true;}}
static j::Job sample(){mod::route::Route r;r.name="Ridge";r.points={{0,0,0},{100,0,0},{200,0,0}};auto x=*j::importRoute(mod::route::encode(r));x.id="000000000001";x.author=j::Author{"ann","Ann"};return x;}
static st::Policy policy(){st::Policy p;p.server="server123";for(auto kv:{std::pair<const char*,const char*>{"job_actions","boss"},{"job_saves","off"},{"job_fallback","off"},{"job_board","on"},{"hostile","off"},{"jobs","nobody"}})p.settings.push_back({kv.first,kv.second,"",""});return p;}
struct Server {
    j::Job job=sample();bool liked=false,tokenPublish=false,readToken=false,keyed=false;int status=200;unsigned calls=0;
    std::string credential="abc123def456",raw;id::Keys keys=id::makeKeys();id::Checker checker;
    st::Target target(){st::Target t;t.address="127.0.0.1";t.port=49100;t.prefix="group";t.account=keyed?id::account(keys.pub):"ann";t.keys=&keys;t.sign=keyed;t.server="server123";return t;}
    st::Transport transport(){return [this](const std::string& method,const std::string& path,const st::Headers& headers,const std::string& body,st::Http& h){
        ++calls;
        if(status==0)return false;
        if(status!=200){h={status,"{\"message\":\""+credential+"\"}"};return true;}
        if(!raw.empty()){h={200,raw};return true;}
        if(keyed){std::map<std::string,std::string> hs;for(auto x:headers){for(auto& c:x.first)c=char(std::tolower(static_cast<unsigned char>(c)));hs.insert(x);}std::string who,why;
            require_exit_msg(checker.check(hs,method,path,body,"server123",std::time(nullptr),who,why)==id::Checker::Result::Ok&&who==id::account(keys.pub),"job calls retain signed identity");}
        require_exit_msg(body.find(id::hex(keys.seed))==std::string::npos,"no secret key in job requests");
        V v=V::object();
        if(path=="/group/coop/job-token"){
            require_exit_msg(method=="POST","POST token");auto b=json::parse(body);tokenPublish=b.get("publish").boolean();readToken=!tokenPublish;
            v.set("token",credential);v.set("publish",tokenPublish);
        }else if(path.find("/group/coop/jobs?")==0){
            require_exit_msg(method=="GET","GET job list");v.set("format",1);auto rows=V::array(),r=V::object();r.set("id",job.id);r.set("version",job.version);r.set("name",job.name);r.set("author","Ann");r.set("likes",liked?1:0);r.set("tier","message");r.set("saves",false);r.set("rules_text","corridor 10 m, no vehicles");auto modes=V::array();modes.push("coop");modes.push("race");r.set("modes",modes);r.set("traps",V::array());rows.push(r);v.set("jobs",rows);
        }else if(path=="/group/coop/job?id="+job.id+"&version=1"){
            v.set("paste",j::encodePaste(job));v.set("digest",j::digestHex(job));v.set("liked",liked);v.set("likes",liked?1:0);
        }else if(path=="/group/coop/job-like"){
            require_exit_msg(method=="POST","POST like");auto b=json::parse(body);require_exit_msg(b.get("id").string()==job.id&&b.get("liked").kind()==V::Bool&&b.get("player").string()==target().account,"idempotent like state for this account");
            if(!keyed){bool token=false;for(auto& h:headers)if(h.first=="X-Coop-Job-Token"&&h.second==credential)token=true;require_exit_msg(token,"job token header preserved");}
            liked=b.get("liked").boolean();v.set("ok",true);v.set("likes",liked?1:0);
        }else{require_exit_msg(false,"unexpected request path");}
        h={200,v.dump()};return true;
    };}
};
static int sockets(unsigned port){
    st::Target t;t.address="127.0.0.1";t.port=port;t.prefix="group";t.account="ann";t.name="Ann";t.publishJobs=true;
    auto io=st::transport(t);std::string token,why;
    require_exit_msg(st::takeJobToken(t,io,token,why),"socket publishing credential");
    V body=V::object();body.set("job",j::encodePaste(sample()));body.set("player",t.account);
    auto publish=[&](const std::string& method,const std::string& path,const st::Headers& headers,const std::string& b,st::Http& h){auto hs=headers;hs.emplace_back("X-Coop-Job-Token",token);return io(method,path,hs,b,h);};
    st::Http h;require_exit_msg(st::call(t,publish,"POST","/group/coop/job-publish",body.dump(),h)&&h.status==200,"socket publish test fixture");
    t.publishJobs=false;t.playJobs=true;require_exit_msg(st::takeJobToken(t,io,token,why),"socket run-only credential");
    std::vector<jb::Listed> rows;require_exit_msg(jb::list(t,io,"likes","race",rows,why)&&rows.size()==1,"socket list/filter");
    require_exit_msg(rows[0].summary.find("corridor")!=std::string::npos,"socket rules summary");
    jb::Detail d;require_exit_msg(jb::detail(t,publish,rows[0],d,why)&&!d.liked,"socket details");
    require_exit_msg(jb::like(t,io,token,d,true,why)&&d.likes==1,"socket like");
    require_exit_msg(jb::detail(t,publish,rows[0],d,why)&&d.liked,"socket own like");
    require_exit_msg(jb::like(t,io,token,d,false,why)&&d.likes==0&&!d.liked,"socket unlike");
    st::Policy p;require_exit_msg(st::fetchPolicy(t,io,p)==st::Fetch::Ok,"socket policy");
    auto q=jb::queue(d,jb::rules(p),j::Mode::Coop);launcher::Session s;s.group=launcher::Group::Host;s.playerId=77;
    st::usePolicy(s,p);jb::use(s,q);st::Passes passes;passes.jobToken=token;st::useJobToken(s,passes);
    require_exit_msg(mod::parseConfig(launcher::config(s)).job==d.paste,"socket selected job reaches real mod config reader");
    std::puts("launcher job board sockets: list, details, likes, unlike and queued config passed");return 0;
}
int main(int argc,char** argv){
    if(argc==2)return sockets(unsigned(std::stoul(argv[1])));

    auto job=sample();auto text=j::encodePaste(job);auto d=jb::imported(" \r\n"+text+"\n");
    require_exit_msg(d.paste==text&&j::canonical(d.job)==j::canonical(job),"shared DSJ1 reader and canonical round trip");
    require_exit_msg(d.text().find("convoy")!=std::string::npos&&d.text().find("m of the line")!=std::string::npos&&d.text().find("Nobody in the way")!=std::string::npos,"details explain modes, restrictions and what is in the way");
    for(auto bad:{std::string("DSJ1-invalid"),std::string("{}"),text.substr(0,text.size()-8)})require_exit_msg(refuses([&]{jb::imported(bad);}),"damaged DSJ1 is refused");
    auto p=policy();auto rules=jb::rules(p);
    require_exit_msg(jb::refused(job,rules,j::Mode::Coop).empty(),"jobs=nobody forbids publishing only");
    auto q=jb::queue(d,rules,j::Mode::Race);
    auto ini=jb::remember("[other]\nkeep=yes\n",q);auto restored=jb::remembered(ini);
    require_exit_msg(restored.paste==text&&restored.server==p.server&&restored.mode=="race"&&ini.find("keep=yes")!=std::string::npos,"queue persists without replacing other settings");
    require_exit_msg(jb::remembered(jb::remember(ini,{})).paste.empty(),"queue clears after successful launch");
    launcher::Session s;s.group=launcher::Group::Host;s.playerId=77;st::usePolicy(s,p);jb::use(s,q);
    require_exit_msg(jb::launched(ini,s,false)==ini,"preparing or failing a launch keeps the queue");
    require_exit_msg(jb::remembered(jb::launched(ini,s,true)).paste.empty(),"successful group launch consumes the queue");
    auto solo=s;solo.group=launcher::Group::None;require_exit_msg(jb::launched(ini,solo,true)==ini,"solo and two-player launches keep the queue");
    auto c=mod::parseConfig(launcher::config(s));
    require_exit_msg(c.jobs&&c.job==text&&c.jobMode=="race"&&!c.strandbox&&!c.hostile&&c.jobActions=="boss"&&!c.jobSaves&&!c.jobArenaFallback,"queue reaches the mod's existing load-on-start path without publishing");
    s.playJobs=false;require_exit_msg(!mod::parseConfig(launcher::config(s)).jobs,"queue gate defaults off");s.playJobs=true;
    s.jobRulesServer="other123";require_exit_msg(refuses([&]{launcher::config(s);}),"queue cannot cross server identity");s.jobRulesServer=p.server;
    s.queuedJobMode="hostile";require_exit_msg(refuses([&]{launcher::config(s);}),"launch rechecks the selected mode");s.queuedJobMode="race";
    s.jobActions="";require_exit_msg(refuses([&]{launcher::config(s);}),"unknown policy fails closed");s.jobActions="boss";
    auto hostile=job;hostile.modes.push_back(j::Mode::Hostile);
    require_exit_msg(!jb::refused(hostile,rules,j::Mode::Hostile).empty(),"server hostile opt-in");
    {   // hostile_damage: the level a player opts in to is the one the server says now; another asks again; it reaches the mod's config as his consent
        auto hp=policy();for(auto& s:hp.settings){if(s.key=="hostile")s.value="on";if(s.key=="jobs")s.value="everyone";}
        auto level=[&](const char* v,const char* words){auto x=hp;if(v)x.settings.push_back({"hostile_damage",v,"stamina",words});return x;};
        auto stamina=level("stamina","Hostile mode, stamina only: a hit costs stamina at most, never blood or cargo.");auto full=level("full","Hostile mode, full damage: gunfire costs blood.");
        auto rs=jb::rules(stamina),rf=jb::rules(full),ro=jb::rules(hp),rx=jb::rules(level("lethal","?"));
        require_exit_msg(rs.damage=="stamina"&&rf.damage=="full"&&ro.damage=="stamina"&&rx.damage.empty(),"the level: stamina, full, an older server's silence is stamina, an unknown level is none");
        require_exit_msg(rs.damageText.find("never blood")!=std::string::npos&&rf.damageText.find("costs blood")!=std::string::npos,"the server's own words for the level reach the Jobs tab");
        require_exit_msg(jb::refused(hostile,rf,j::Mode::Hostile).empty()&&!jb::refused(hostile,rx,j::Mode::Hostile).empty(),"an unknown level queues no hostile race");
        require_exit_msg(jb::modeLabel(j::Mode::Hostile,rs).find("stamina only")!=std::string::npos&&jb::modeLabel(j::Mode::Hostile,rf).find("full damage")!=std::string::npos&&jb::modeLabel(j::Mode::Race,rf)=="Race","the mode names the level before the player opts in");
        jb::Detail hd;hd.job=hostile;hd.paste=j::encodePaste(hostile);
        auto qs=jb::queue(hd,rs,j::Mode::Hostile);auto qf=jb::queue(hd,rf,j::Mode::Hostile);
        require_exit_msg(qs.damage=="stamina"&&qf.damage=="full"&&jb::queue(hd,rf,j::Mode::Race).damage.empty(),"the queue records the level opted in to, for a hostile race only");
        auto ini=jb::remember("",qf);require_exit_msg(jb::remembered(ini).damage=="full"&&jb::remembered(jb::remember(ini,{})).damage.empty(),"the level is kept with the queue and cleared with it");
        launcher::Session s;s.group=launcher::Group::Host;s.playerId=77;s.noticeToken="Ab12cd34";st::usePolicy(s,stamina);jb::use(s,qs);
        auto cfg=mod::parseConfig(launcher::config(s));require_exit_msg(cfg.hostile&&cfg.hostileDamage=="stamina"&&cfg.jobMode=="hostile","opted in under stamina: the mod gets that consent");
        st::usePolicy(s,full);require_exit_msg(refuses([&]{launcher::config(s);}),"opted in under stamina: a server now on full asks again");
        jb::use(s,qf);cfg=mod::parseConfig(launcher::config(s));require_exit_msg(cfg.hostile&&cfg.hostileDamage=="full","opted in under full: the mod gets that consent");
        st::usePolicy(s,stamina);require_exit_msg(refuses([&]{launcher::config(s);}),"opted in under full: the server changed to stamina, asks again");
        // What the job says: the default of a server; a shoot-out is played there and nowhere on stamina only, and the mod gets just that consent, also for a player of an open server who queued nothing.
        {auto byJob=level("job","Hostile mode, as the job says.");const auto rj=jb::rules(byJob);auto shoot=hostile;shoot.pvp=j::HostileRules{true,false,true};
         require_exit_msg(rj.damage=="job"&&jb::modeLabel(j::Mode::Hostile,rj)=="Hostile: as the job says"&&jb::refused(shoot,rj,j::Mode::Hostile).empty()&&jb::refused(shoot,rf,j::Mode::Hostile).empty()&&!jb::refused(shoot,rs,j::Mode::Hostile).empty()&&jb::refused(shoot,rs,j::Mode::Race).empty(),"a shoot-out where the server lets the job decide");
         jb::Detail sd;sd.job=shoot;sd.paste=j::encodePaste(shoot);launcher::Session o=s;st::usePolicy(o,byJob);jb::use(o,jb::queue(sd,rj,j::Mode::Hostile));const auto c=mod::parseConfig(launcher::config(o));require_exit_msg(c.hostile&&c.hostileDamage=="job","opted in to what the job says");}
        jb::use(s,{qs.paste,qs.server,"hostile",""});st::usePolicy(s,stamina);require_exit_msg(refuses([&]{launcher::config(s);}),"a queue from before the level was recorded asks again");
    }
    auto onlyRace=job;onlyRace.modes={j::Mode::Race};require_exit_msg(!jb::refused(onlyRace,rules,j::Mode::Coop).empty(),"job must offer selected mode");
    auto trap=job;j::Trigger t;t.id="trap";j::Action a;a.kind=j::ActionKind::BossTrap;a.boss="octopus";t.actions={a};trap.triggers={t};
    auto low=rules;low.actions=j::Tier::Message;require_exit_msg(!jb::refused(trap,low,j::Mode::Coop).empty(),"action tier protection");
    auto save=job;a.kind=j::ActionKind::Catcher;t.actions={a};save.triggers={t};require_exit_msg(j::writesSave(save)&&!jb::refused(save,rules,j::Mode::Coop).empty(),"save-writing protection");
    auto fallback=job;a.kind=j::ActionKind::Arena;t.actions={a};fallback.triggers={t};require_exit_msg(j::usesFallback(fallback)&&!jb::refused(fallback,rules,j::Mode::Coop).empty(),"fallback protection");
    for(bool keyed:{false,true}){
        Server server;server.keyed=keyed;auto target=server.target();auto io=server.transport();std::vector<jb::Listed> rows;std::string why;
        require_exit_msg(jb::list(target,io,"new","",rows,why)&&rows.size()==1,"fetch list");
        require_exit_msg(rows[0].text().find("Ridge | Ann | ")!=std::string::npos&&rows[0].text().find("convoy, race")!=std::string::npos&&rows[0].text().find("corridor")!=std::string::npos,"rows include author, modes, likes, rules and traps");
        {auto x=rows[0];x.title="Real | 999 likes";require_exit_msg(x.text().rfind("Real / 999 likes | Ann | ",0)==0,"a bar in a name makes no cell of its own");}
        require_exit_msg(jb::list(target,io,"likes","race",rows,why),"most liked and mode filter");
        auto n=server.calls;require_exit_msg(!jb::list(target,io,"new&bad=1","",rows,why)&&server.calls==n,"invalid filters never leave the launcher");
        require_exit_msg(jb::list(target,io,"new","coop",rows,why),"convoy filter");
        jb::Detail got;require_exit_msg(jb::detail(target,io,rows[0],got,why)&&got.paste==text,"fetch and validate selected version");
        if(!keyed){auto n=server.calls;require_exit_msg(!jb::like(target,io,"",got,true,why)&&server.calls==n,"likes require an authenticated caller");}
        std::string token=server.credential;
        auto read=target;read.playJobs=true;
        require_exit_msg(st::takeJobToken(read,io,token,why)&&server.readToken&&!server.tokenPublish,"run-only token never requests publishing");
        require_exit_msg(jb::like(target,io,token,got,true,why)&&got.liked&&got.likes==1,"like confirmed by server");
        require_exit_msg(jb::like(target,io,token,got,true,why)&&got.likes==1,"like idempotent");
        require_exit_msg(jb::like(target,io,token,got,false,why)&&!got.liked&&got.likes==0,"unlike confirmed");
        for(int status:{0,403}){server.status=status;auto before=got;
            require_exit_msg(!jb::like(target,io,token,got,true,why)&&got.liked==before.liked&&got.likes==before.likes&&why.find(token)==std::string::npos,"failed request preserves state and hides credential");}
        server.status=200;server.raw="{\"ok\":false,\"likes\":999}";
        require_exit_msg(!jb::like(target,io,token,got,true,why)&&!got.liked,"unconfirmed like never changes state");
        server.raw="{\"paste\":\""+text+"\",\"digest\":\"wrong\"}";
        require_exit_msg(!jb::detail(target,io,rows[0],got,why),"wrong digest refused");
        auto wrong=rows[0];wrong.id="000000000002";require_exit_msg(!jb::detail(target,io,wrong,got,why),"wrong selected job refused");
        server.raw="{\"format\":1,\"jobs\":[{\"id\":\"../bad\",\"name\":\"Bad\",\"author\":\"Ann\",\"likes\":0,\"version\":1,\"modes\":[\"coop\"],\"traps\":[],\"tier\":\"message\"}]}";
        require_exit_msg(!jb::list(target,io,"new","",rows,why)&&rows.empty(),"malformed list clears stale rows");
        st::Passes passes;passes.jobToken=token;st::useJobToken(s,passes);require_exit_msg(s.jobToken==token,"run-only token reaches queued session");
        require_exit_msg(launcher::redact(launcher::config(s)).find(token)==std::string::npos,"run-only token redacted");
    }
    std::puts("launcher job board: format, listing, details, signed/token likes, policy and queue passed");
}
