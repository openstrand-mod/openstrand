#include "../common/weekgoal.h"
#include "jobs.h"
#include "../mod/jobs.h"
#include "front.h"
#include "api.h"
#include <set>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include "../common/factions.h"
#include "ready_world.h"
#include "../common/test_support.h"
using namespace world;
namespace j=mod::jobs;
namespace rt=mod::route;
namespace id=world::identity;
using json::Value;
static unsigned counter=0;
static constexpr int64_t Now=1800000000000;
static Value object(std::initializer_list<std::pair<std::string,Value>> fields){auto o=Value::object();for(const auto& f:fields)o.set(f.first,f.second);return o;}
static Value events(){return Value::array();}
static Value first(const Value& list){return list.items().empty()?Value():list.items()[0];}   // a failed check, not a crash
struct Server {
    World w;Jobs jobs;Front front;int64_t now=Now;
    explicit Server(const char* preset="friends"):w([]{return "pass"+std::to_string(++counter);}),front(w,"secret"){
        w.setPolicy(presetPolicy(preset));policy("ready_world=off");policy("job_events=0");   // (its own test turns it on: everything else counts what it published itself)
        front.jobs=[this](const Request& r,const std::string& call,const std::string& q,const std::string& signer,int64_t){
            // As main.cpp: the job token, else the token of the dashboard.
            auto t=r.headers.find("x-coop-job-token"),s=r.headers.find("x-coop-signature");if(t==r.headers.end())t=r.headers.find("x-coop-token");
            return jobs.api(w,r.method,call,q,r.body,signer,t==r.headers.end()?"":t->second,s==r.headers.end()?"":s->second,now);};
        front.dashboardJobs=[this]{return jobs.listing(w.policy(),"",true);};
    }
    void policy(const char* setting){auto p=w.policy();setPolicy(p,setting);w.setPolicy(p);}
    Reply call(const char* method,const std::string& name,const Value& body=Value(),const std::string& token="",const id::Keys* k=nullptr,const char* header="x-coop-job-token"){
        Request r;r.method=method;r.target="/secret/coop/"+name;r.body=body.isNull()?"":body.dump();r.headers["host"]="localhost";
        if(!token.empty())r.headers[header]=token;
        if(k)for(const auto& h:id::signRequest(*k,method,r.target,w.serverId(),r.body,now/1000,id::newNonce())){auto n=h.first;for(auto& c:n)c=char(std::tolower(static_cast<unsigned char>(c)));r.headers[n]=h.second;}
        return front.handle(r,now/1000);
    }
    std::string token(const std::string& who,bool publish=true,const id::Keys* k=nullptr){auto r=call("POST","job-token",object({{"player",who},{"publish",publish}}),"",k);CHECK(r.status==200);return json::parse(r.body).get("token").string();}
    Value publish(const Value& doc,const std::string& tok){auto r=call("POST","job-publish",object({{"job",doc}}),tok);if(r.status!=200)std::fprintf(stderr,"jobs oracle: publish %d %s\n",r.status,r.body.c_str());CHECK(r.status==200);return json::parse(r.body);}
    Value fetch(const Value& pub){auto r=call("GET","job?id="+pub.get("id").string()+"&version="+std::to_string(pub.get("version").integer()));CHECK(r.status==200);return json::parse(r.body).get("job");}
    Value start(const Value& pub,const std::string& tok,const char* mode="race",int64_t team=0){
        auto v=pub;v.set("mode",mode);v.set("team",team);auto r=call("POST","job-run-start",v,tok);if(r.status!=200)std::fprintf(stderr,"jobs oracle: publish %d %s\n",r.status,r.body.c_str());CHECK(r.status==200);return json::parse(r.body);}
    Reply end(const Value& run,const std::string& tok,const std::string& track,int64_t ms,const char* outcome="finished",const Value& ev=events()){
        return call("POST","job-run-result",object({{"run",run.get("run")},{"outcome",outcome},{"ms",ms},{"events",ev},{"track",track}}),tok);
    }
    Value board(const Value& pub){auto r=call("GET","job-board?id="+pub.get("id").string()+"&digest="+pub.get("digest").string());CHECK(r.status==200);return json::parse(r.body).get("board");}
};
static Value document(double length=300){
    rt::Route r;r.name="Ridge";r.points={{0,0,0},{length/2,0,0},{length,0,0}};
    auto job=j::importRoute(rt::encode(r));CHECK(job.has_value());return json::parse(j::canonical(*job));
}
struct Track {std::string text;int64_t ms=0,last=0;std::vector<j::TrackPoint> points;};
static Track track(const Value& doc,double speed=6,bool jump=false,bool vehicle=false){
    auto job=j::parse(doc.dump());CHECK(job.has_value());Track out;if(!job)return out;
    // A second encoder's simple trace: a ready point, then 2 s on foot between points until the finish.
    out.points.push_back({0,{0,0,0},vehicle,false});out.points.push_back({200,{5,0,0},vehicle,false});
    const double finish=job->finish->at.x;uint64_t t=1000;
    for(double x=12;x<=finish+0.01;x+=speed*2){out.points.push_back({t,{x,0,0},vehicle,false});t+=2000;}
    if(out.points.back().at.x<finish)out.points.push_back({t,{finish,0,0},vehicle,false});
    j::Runner runner(*job,1,j::Mode::Race);runner.quiet(true);runner.trustUnseen(true);
    for(const auto& p:out.points){j::Sample s;s.ms=p.ms+1;s.at=p.at;s.vehicle=p.vehicle;j::Out ignored;runner.feed(s,ignored);}
    out.ms=int64_t(runner.result());out.last=int64_t(out.points.back().ms);
    if(jump&&out.points.size()>6)out.points[5].at.z+=500;
    out.text=j::encodeTrack({j::digest32(*job),uint64_t(out.ms),out.points},job->start.at);return out;
}
static void publishAndRead(){
    Server s;auto a=s.token("ann"),b=s.token("bob");const auto pub=s.publish(document(),a),doc=s.fetch(pub);
    CHECK(pub.get("id").string().size()==12&&pub.get("version").integer()==1&&pub.get("digest").string().size()==32);
    CHECK(doc.get("author").get("key").string()=="ann");
    auto out=s.call("GET","jobs?sort=near&x=0&z=0&mode=race&search=Ridge");CHECK(out.status==200&&json::parse(out.body).get("jobs").items().size()==1);
    CHECK(s.call("GET","jobs?sort=bogus").status==400&&s.call("GET","jobs?sort=near&x=NaN&z=0").status==400);
    CHECK(s.call("POST","job-publish",object({{"job",doc},{"unknown",true}}),a).status==400);
    CHECK(s.call("POST","job-publish",object({{"job",doc},{"player","bob"}}),a).status==403);
    CHECK(s.call("POST","job-publish",object({{"job",doc}}),b).status==403);
    CHECK(s.call("POST","job-publish",object({{"job",doc}}),a).status==429);
    auto renamed=doc;renamed.set("name","Renamed");s.now+=60000;const auto v2=s.publish(renamed,a);CHECK(v2.get("version").integer()==2&&v2.get("digest").string()==pub.get("digest").string());
    auto moved=s.fetch(v2);auto f=moved.get("finish");auto at=f.get("at");auto pts=at.items();pts[0]=350;at=Value::array();for(const auto& v:pts)at.push(v);f.set("at",at);moved.set("finish",f);
    s.now+=60000;const auto v3=s.publish(moved,a);CHECK(v3.get("digest").string()!=pub.get("digest").string());
    CHECK(s.call("POST","job-like",object({{"id",pub.get("id")}}),b).status==200);CHECK(s.call("POST","job-like",object({{"id",pub.get("id")}}),b).status==200);
    auto list=json::parse(s.call("GET","jobs?sort=likes").body).get("jobs");CHECK(first(list).get("likes").integer()==1);
    CHECK(!first(list).get("rules_text").string().empty());
    const auto jobPath="job?id="+pub.get("id").string();
    CHECK(json::parse(s.call("GET",jobPath,Value(),b).body).get("liked").boolean());
    CHECK(!json::parse(s.call("GET",jobPath,Value(),a).body).get("liked").boolean());
    CHECK(s.call("POST","job-like",object({{"id",pub.get("id")},{"liked","no"}}),b).status==400);
    CHECK(s.call("POST","job-like",object({{"id",pub.get("id")},{"liked",false},{"player","ann"}}),b).status==403);
    for(unsigned i=0;i<2;++i){auto unlike=s.call("POST","job-like",object({{"id",pub.get("id")},{"liked",false}}),b);
        CHECK(unlike.status==200&&json::parse(unlike.body).get("likes").integer()==0);}
    CHECK(!json::parse(s.call("GET",jobPath,Value(),b).body).get("liked").boolean());
    CHECK(s.call("POST","job-remove",object({{"id",pub.get("id")}}),b).status==403);CHECK(s.call("POST","job-remove",object({{"id",pub.get("id")}}),a).status==200);
    CHECK(json::parse(s.call("GET","jobs").body).get("jobs").items().empty());CHECK(s.call("GET","job?id="+pub.get("id").string()).status==404);
    CHECK(s.call("GET","job?id="+pub.get("id").string(),Value(),a).status==200);
    // DSR1 imports coexist; DSJ1 compressed paste strings use the same parser.
    rt::Route r;r.name="Old line";r.points={{0,0,0},{200,0,0}};s.now+=60000;CHECK(!s.publish(rt::encode(r),b).get("id").string().empty());
    auto jdoc=j::parse(document(220).dump());s.now+=60000;CHECK(!s.publish(j::encodePaste(*jdoc),b).get("id").string().empty());
    // A signature carrying a different account cannot mint that account's credential.
    auto k=id::makeKeys();CHECK(s.call("POST","job-token",object({{"player","ann"}}),"",&k).status==403);
}
// A draft tried with others: fetched by its id while it is new, listed by itself, a job of nobody; the publishing rules hold.
static void trials(){
    Server s;s.now=int64_t(std::time(nullptr))*1000;auto t=s.token("ann"),b=s.token("bob");auto send=[&](const std::string& tok,double m=300){return s.call("POST","job-trial",object({{"job",document(m)}}),tok);};
    CHECK(send(t).status==403);s.policy("open_play=on");CHECK(send("").status==403&&send(s.token("cat",false)).status==403);
    auto r=send(t);CHECK(r.status==200);const auto one=json::parse(r.body);const auto id=one.get("id").string();CHECK(id.size()==12&&id.rfind("try",0)==0&&send(t).status==429);
    auto got=s.call("GET","job?id="+id);CHECK(got.status==200);const auto v=json::parse(got.body);CHECK(v.get("trial").boolean()&&v.get("digest").string()==one.get("digest").string()&&[&]{auto d=*j::parse(document().dump());d.id=id;return j::digestHex(d);}()==one.get("digest").string());
    auto list=json::parse(s.jobs.listing(s.w.policy()).dump());CHECK(list.get("jobs").items().empty()&&list.get("trials").items().size()==1&&list.get("trials").items()[0].get("author").string()==v.get("job").get("author").get("name").string());
    CHECK(s.call("POST","job-run-start",object({{"id",id},{"version",1},{"digest",one.get("digest")},{"mode","race"},{"team",0}}),b).status!=200&&s.call("POST","job-like",object({{"id",id},{"liked",true}}),b).status==404);
    s.now+=6000;r=send(t,310);CHECK(r.status==200&&s.call("GET","job?id="+id).status==404&&json::parse(s.jobs.listing(s.w.policy()).dump()).get("trials").items().size()==1);   // his last one
    const auto next=json::parse(r.body).get("id").string();CHECK(s.jobs.snapshot().dump().find(next)==std::string::npos);
    s.now+=Jobs::TrialSeconds*1000+1;CHECK(s.call("GET","job?id="+next).status==404);
    s.policy("jobs=nobody");CHECK(send(t).status==403);
}
// A job that several build at once: opened, gone along with, each change on top of the newest, listed while someone is there; the publishing rules hold.
static void buildRooms(){
    Server s;s.now=int64_t(std::time(nullptr))*1000;auto t=s.token("ann"),b=s.token("bob");auto call=[&](const std::string& tok,const Value& v){return s.call("POST","job-build",v,tok);};auto doc=[&](const char* name){auto d=*j::parse(document().dump());d.name=name;return j::canonical(d);};
    CHECK(call("",object({{"job",doc("One")}})).status==403&&call(s.token("cat",false),object({{"job",doc("One")}})).status==403&&call(t,object({{"job","{}"}})).status==400&&call(t,object({{"job",doc("One")},{"x",1}})).status==400);
    auto r=call(t,object({{"job",doc("One")}}));CHECK(r.status==200);auto v=json::parse(r.body);const auto id=v.get("id").string();CHECK(v.get("rev").integer()==1&&v.get("mine").boolean()&&v.get("tail").string().empty()&&!v.has("job"));
    v=json::parse(call(b,object({{"id",id},{"rev",0}})).body);CHECK(v.get("job").string()==doc("One")&&v.get("rev").integer()==1&&v.get("tail").string()=="b"&&!v.get("mine").boolean()&&v.get("who").items().size()==1);
    v=json::parse(call(b,object({{"id",id},{"rev",1},{"job",doc("Two")}})).body);CHECK(v.get("rev").integer()==2&&!v.has("job"));
    v=json::parse(call(t,object({{"id",id},{"rev",1},{"job",doc("Three")}})).body);CHECK(v.get("rev").integer()==2&&v.get("job").string()==doc("Two"));   // behind: not taken, the newest comes back
    auto list=json::parse(s.jobs.listing(s.w.policy()).dump());CHECK(list.get("builds").items().size()==1&&list.get("builds").items()[0].get("name").string()=="Two"&&list.get("builds").items()[0].get("building").integer()==2&&list.get("jobs").items().empty());
    CHECK(s.jobs.snapshot().dump().find(id+"\"")==std::string::npos&&call(b,object({{"id",id},{"leave",true}})).status==200&&call(t,object({{"id",id},{"leave",true}})).status==200&&call(t,object({{"id",id},{"rev",2}})).status==404&&!json::parse(s.jobs.listing(s.w.policy()).dump()).has("builds"));
    CHECK(call(t,object({{"job",doc("One")}})).status==200);s.now+=(world::BuildRooms::RoomSeconds+1)*1000;CHECK(call(b,object({{"id","b99"},{"rev",0}})).status==404);
    s.policy("jobs=nobody");CHECK(call(t,object({{"job",doc("One")}})).status==403);
}
static void tokensAndPolicy(){
    Server s;const auto no=s.token("ann",false);CHECK(s.call("POST","job-publish",object({{"job",document()}}),no).status==403);
    const auto yes=s.token("ann",true);CHECK(s.w.jobAccount(no,false,s.now/1000).empty());CHECK(!s.w.jobAccount(yes,true,s.now/1000).empty());
    CHECK(s.w.jobAccount(yes,false,s.now/1000+NoticeTokenIdleSeconds+1).empty());
    const auto idle=s.token("idle");CHECK(s.w.jobAccount(idle,false,s.now/1000+NoticeTokenUnusedSeconds+1).empty());
    auto notice=s.w.apiNoticeToken("bob",s.now/1000).get("token").string();CHECK(s.call("POST","job-publish",object({{"job",document()}}),notice).status==403);
    CHECK(s.w.notices(yes,"",s.now/1000).status==403);CHECK(s.w.call(yes,"getVersion","{}",s.now/1000).status==401);
    s.w.kick(playerId("ann"));CHECK(s.w.jobAccount(yes,false,s.now/1000).empty());
    const auto fresh=s.token("ann");s.w.ban(playerId("ann"),true);CHECK(s.w.jobAccount(fresh,false,s.now/1000).empty());CHECK(s.call("POST","job-token",object({{"player","ann"}})).status==403);
    Server publicServer("public");CHECK(publicServer.w.policy().jobActions=="enemies"&&publicServer.w.policy().jobs=="members");
    CHECK(publicServer.call("POST","job-token",object({{"player","bob"}})).status==401);
    auto keys=id::makeKeys();const auto who=id::account(keys.pub);auto t=publicServer.token(who,true,&keys);
    CHECK(publicServer.call("POST","job-publish",object({{"job",document()}}),t).status==403);
    publicServer.w.setPlayer(playerId(who),"member=yes");auto pub=publicServer.publish(document(),t);CHECK(!pub.get("id").string().empty());
    publicServer.policy("jobs=nobody");publicServer.now+=60000;CHECK(publicServer.call("POST","job-publish",object({{"job",document(310)}}),t).status==403);
    auto boss=document();auto triggers=Value::array();auto actions=Value::array();actions.push(object({{"arena",object({{"replay",289}})}}));triggers.push(object({{"id","t1"},{"when",object({{"after",10}})},{"do",actions}}));boss.set("triggers",triggers);
    Server tiers;auto tt=tiers.token("ann");CHECK(tiers.call("POST","job-publish",object({{"job",boss}}),tt).status==403); // fallback off
    tiers.policy("job_fallback=on");tiers.policy("job_actions=enemies");CHECK(tiers.call("POST","job-publish",object({{"job",boss}}),tt).status==403);
    tiers.policy("job_actions=boss");auto p=tiers.publish(boss,tt);tiers.policy("job_actions=message");auto start=p;start.set("mode","race");start.set("team",0);CHECK(tiers.call("POST","job-run-start",start,tt).status==403);
    auto save=document();actions=Value::array();actions.push(object({{"catcher",true}}));triggers=Value::array();triggers.push(object({{"id","t1"},{"when",object({{"after",10}})},{"do",actions}}));save.set("triggers",triggers);
    Server saves;auto st=saves.token("ann");CHECK(saves.call("POST","job-publish",object({{"job",save}}),st).status==403);saves.policy("job_saves=on");saves.publish(save,st);
    // A titan trap (the arena load, ../mod/bosstrap.h) is a boss-tier action under job_actions; no other key; its boss in
    // the digest as before.
    auto trapped=[&](const char* boss){auto d=document();
        d.set("triggers",json::parse(std::string(R"([{"id":"t1","when":{"after":10},"do":[{"boss_trap":{"boss":")")+boss+R"(","at":[10,0,5]}}]}])"));return d;};
    auto titan=trapped("titan");
    Server arenas;auto at=arenas.token("ann");arenas.policy("job_actions=enemies");CHECK(arenas.call("POST","job-publish",object({{"job",titan}}),at).status==403);
    arenas.policy("job_actions=boss");CHECK(!arenas.publish(titan,at).get("id").string().empty());
    CHECK(world::jobdoc::parse(trapped("whale")).digest!=world::jobdoc::parse(titan).digest&&world::jobdoc::parse(titan).tier=="boss");
    // A spawn action (format 2, ../mod/spawnkinds.h): any registry kind; a boss kind is the boss tier, the others enemies.
    auto spawned=[&](const char* kind){auto d=document();d.set("format",2);
        d.set("triggers",json::parse(std::string(R"([{"id":"t1","when":{"after":10},"do":[{"spawn":{"kind":")")+kind+R"(","count":6,"at":[10,0,5]}}]}])"));return d;};
    {Server sp;auto st=sp.token("ann");sp.policy("job_actions=enemies");CHECK(sp.call("POST","job-publish",object({{"job",spawned("titan")}}),st).status==403);
     auto soldiers=sp.publish(spawned("soldier"),st);CHECK(!soldiers.get("id").string().empty());
     const auto doc=world::jobdoc::parse(spawned("soldier"));CHECK(doc.tier=="enemies"&&doc.traps.items().size()==1&&doc.traps.items()[0].string()=="spawn"&&doc.canonical.rfind("{\"format\":4,",0)==0&&doc.canonical.find("\"asset\":\"soldier\"")!=std::string::npos);
     sp.policy("job_actions=boss");sp.now+=60000;CHECK(!sp.publish(spawned("titan"),st).get("id").string().empty());}
    // Trap options (../mod/trapopts.h): the server reads them with the same parser and keeps them in the canonical form.
    {Server sp;auto st=sp.token("ann");sp.policy("job_actions=enemies");
     auto d=document();d.set("format",3);
     d.set("triggers",json::parse(R"([{"id":"t1","when":{"after":10},"do":[{"spawn":{"kind":"soldier","count":6,"at":[10,0,5],"behaviour":"hold","options":{"move":{"radius":12},"life":150}}}]}])"));
     const auto doc=world::jobdoc::parse(d);CHECK(doc.canonical.rfind("{\"format\":4,",0)==0&&doc.canonical.find("\"options\":{\"move\":{\"radius\":12},\"life\":150}")!=std::string::npos);
     CHECK(!sp.publish(d,st).get("id").string().empty());}
    // Publish, fetch and restore the actual stored job document without losing a player's spelling.
    for(const std::string name:{"Ana", "Ana D", "Ana  D", "A\"B", "A=B", "A\\B", "Zoë 山", "😀 D"}){
        Server sp;const auto token=sp.token("ann");sp.policy("job_actions=enemies");
        auto job=j::parse(document().dump());CHECK(job);if(!job)continue;
        j::Trigger t;t.id="t1";t.when.kind=j::WhenKind::After;t.when.seconds=10;
        j::Action a;a.kind=j::ActionKind::Spawn;a.spawn="soldier";a.count=1;a.at={10,0,5};
        CHECK(mod::trapopts::put(a.options,"games","player").empty()&&mod::trapopts::put(a.options,"player",name).empty());
        t.actions.push_back(a);job->triggers.push_back(t);
        const auto pub=sp.publish(json::parse(j::canonical(*job)),token),doc=sp.fetch(pub);
        auto back=j::parse(doc.dump());CHECK(back&&back->triggers[0].actions[0].options.get("player")==name);
        const auto disk=sp.jobs.snapshot().dump();Jobs restored;CHECK(restored.restore(json::parse(disk))==0);
        CHECK(restored.snapshot().dump()==disk);
        CHECK(sp.jobs.restore(json::parse(disk))==0);const auto fetched=sp.fetch(pub);
        back=j::parse(fetched.dump());CHECK(back&&back->triggers[0].actions[0].options.get("player")==name&&j::digestHex(*back)==pub.get("digest").string());
    }
    // Every policy setting survives the world's existing save path and rejects invalid values.
    World restored;restored.restore(tiers.w.snapshot());CHECK(restored.policy().jobFallback=="on"&&restored.policy().jobActions=="message");
    auto policy=s.w.policy();for(const char* bad:{"jobs=bad","job_actions=voidout","job_saves=yes","job_board=no","job_fallback=yes"}){bool refused=false;try{setPolicy(policy,bad);}catch(...){refused=true;}CHECK(refused);}
}
static void runsAndReferee(){
    // Every kind of event a game reports is taken, and none that only the others in the run need (the game leaves those out: mod/jobs.h convoyOnly).
    {Server t;const auto who=t.token("ann");auto kinds=t.start(t.publish(document(),who),who);int64_t seq=0;for(unsigned k=1;k<=mod::jobs::EventKindLast;++k){const auto kind=mod::jobs::EventKind(k);t.now+=1000;auto one=Value::array();one.push(object({{"seq",++seq},{"kind",mod::jobs::eventName(kind)},{"arg",0},{"ms",0}}));
        CHECK(t.call("POST","job-run-event",object({{"run",kinds.get("run")},{"events",one}}),who).status==(mod::jobs::convoyOnly(kind)?400:200));}
     CHECK(mod::jobs::convoyOnly(mod::jobs::EventKind::Rolls)&&!mod::jobs::convoyOnly(mod::jobs::EventKind::Arrived));}
    Server s;const auto a=s.token("ann"),b=s.token("bob");const auto pub=s.publish(document(),a),doc=s.fetch(pub);auto trace=track(doc);CHECK(trace.ms>0);
    auto run=s.start(pub,a);CHECK(s.call("GET","job-runs?player=bob",Value(),a).status==403);
    CHECK(s.end(run,b,trace.text,trace.ms).status==403);
    auto ev=Value::array();ev.push(object({{"seq",1},{"kind","checkpoint"},{"arg",0},{"ms",0}}));
    CHECK(s.call("POST","job-run-event",object({{"run",run.get("run")},{"events",ev}}),a).status==200);
    ev=Value::array();ev.push(object({{"seq",2},{"kind","stage"},{"arg",0},{"ms",0}}));CHECK(s.call("POST","job-run-event",object({{"run",run.get("run")},{"events",ev}}),a).status==429);
    s.now+=1000;ev=Value::array();ev.push(object({{"seq",2},{"kind","end"},{"arg",0},{"ms",0}}));CHECK(s.call("POST","job-run-event",object({{"run",run.get("run")},{"events",ev}}),a).status==400);
    ev=Value::array();ev.push(object({{"seq",1},{"kind","stage"},{"arg",0},{"ms",0}}));CHECK(s.call("POST","job-run-event",object({{"run",run.get("run")},{"events",ev}}),a).status==403);
    ev=Value::array();ev.push(object({{"seq",2},{"kind","stage"},{"arg",0},{"ms",100000}}));CHECK(s.call("POST","job-run-event",object({{"run",run.get("run")},{"events",ev}}),a).status==403);
    // Each refusal ends its run (kept with the reason, never on a board; the same run cannot be offered again).
    auto refuse=[&](const Value& run,const std::string& text,int64_t ms){
        auto r=s.end(run,a,text,ms);CHECK(r.status==403);CHECK(s.end(run,a,trace.text,trace.ms).status==409);
        auto runs=json::parse(s.call("GET","job-runs",Value(),a).body).get("runs");bool kept=false;
        for(const auto& x:runs.items())if(x.get("run").string()==run.get("run").string())kept=x.get("verdict").string()=="refused"&&!x.get("reason").string().empty();
        CHECK(kept);};
    refuse(run,trace.text,trace.ms); // too soon for the trace, regardless of its valid shape
    CHECK(s.call("POST","job-run-start",[&]{auto v=pub;v.set("mode","race");v.set("team",0);return v;}(),a).status==429);   // one start every 5 s
    s.now+=JobStartEveryMs;run=s.start(pub,a);s.now+=trace.last;refuse(run,track(doc,6,true).text,trace.ms);   // a jump in the track
    run=s.start(pub,a);s.now+=trace.last+50000;refuse(run,trace.text,trace.ms+50000);   // a claimed time the replay does not give
    auto job=j::parse(doc.dump());auto suspended=trace.points;suspended[5].suspended=true;
    const auto suspendedText=j::encodeTrack({j::digest32(*job),uint64_t(trace.ms),suspended},job->start.at);
    run=s.start(pub,a);s.now+=trace.last;refuse(run,suspendedText,trace.ms);   // suspended without the fallback
    CHECK(s.board(pub).items().empty());
    run=s.start(pub,a);s.now+=trace.last;
    auto r=s.end(run,a,trace.text,trace.ms);CHECK(r.status==200&&json::parse(r.body).get("verdict").string()=="track-only"&&json::parse(r.body).get("place").integer()==1);
    CHECK(s.end(run,a,trace.text,trace.ms).status==409);
    CHECK(s.board(pub).items().size()==1);
    s.policy("job_board=off");CHECK(s.board(pub).items().empty());s.policy("job_board=on");
    auto slower=track(doc,4);run=s.start(pub,a);s.now+=slower.last;CHECK(s.end(run,a,slower.text,slower.ms).status==200);CHECK(first(s.board(pub)).get("ms").integer()==trace.ms);
    // A caller must bind the exact retained version and digest.
    auto wrong=pub;wrong.set("digest",std::string(32,'f'));wrong.set("mode","race");wrong.set("team",0);CHECK(s.call("POST","job-run-start",wrong,b).status==403);
    // Convoy members share the start, are counted once, and each finisher gets a place and one saved like.
    auto ra=s.start(pub,a,"coop",123),rb=s.start(pub,b,"coop",123);CHECK(ra.get("server_ms").integer()==rb.get("server_ms").integer());s.now+=trace.last;
    CHECK(s.end(ra,a,trace.text,trace.ms).status==200);r=s.end(rb,b,trace.text,trace.ms);CHECK(r.status==200&&json::parse(r.body).get("likes").integer()==1&&json::parse(r.body).get("place").integer()>0&&json::parse(r.body).get("convoy").items().size()==2);
    World rw;rw.restore(s.w.snapshot());CHECK(!rw.jobAccount(a,false,s.now/1000).empty());
    auto data=s.jobs.snapshot();Jobs copy;copy.restore(data);CHECK(first(copy.listing(s.w.policy()).get("jobs")).get("runs").integer()==4);
    // A world file from before format 4: its jobs, their runs and their boards are all there, under the digests they have now.
    {const std::string want=copy.snapshot().dump();std::string old=want;size_t swaps=0;
     auto all=[&](const std::string& a,const std::string& b){size_t n=0;for(size_t at=0;(at=old.find(a,at))!=std::string::npos;at+=b.size()){old.replace(at,a.size(),b);++n;}return n;};
     swaps+=all("{\"format\":4,\"id\"","{\"format\":1,\"id\"");CHECK(swaps>0&&all(",\"objects\":[]","")==swaps&&all(",\"paths\":[]","")==swaps);
     const auto now=json::parse(want);std::set<std::string> digests;for(const auto& e:now.get("entries").items())for(const auto& v:e.get("versions").items())digests.insert(v.get("digest").string());
     char c='a';for(const auto& d:digests)CHECK(all(d,std::string(31,'0')+c++)>0);
     Jobs before;CHECK(before.restore(json::parse(old))==0&&before.snapshot().dump()==want);CHECK(!digests.empty()&&now.get("boards").items().size()>0&&now.get("runs").items().size()>0);}
    data.set("format",2);bool refused=false;try{copy.restore(data);}catch(...){refused=true;}CHECK(refused);
    auto corrupt=s.jobs.snapshot();auto en=corrupt.get("entries").items();auto vs=en[0].get("versions").items();vs[0].set("digest",std::string(32,'f'));auto ver=Value::array();for(const auto& v:vs)ver.push(v);en[0].set("versions",ver);auto entries=Value::array();for(const auto& v:en)entries.push(v);corrupt.set("entries",entries);CHECK(copy.restore(corrupt)>=1&&copy.listing(s.w.policy()).get("jobs").items().empty());   // the damaged entry alone is skipped
}
static void relayReferee(){
    Server s("public");s.policy("jobs=everyone");auto ka=id::makeKeys(),kb=id::makeKeys();const auto aa=id::account(ka.pub),bb=id::account(kb.pub);
    const auto a=s.token(aa,true,&ka),b=s.token(bb,true,&kb);const auto pub=s.publish(document(),a),doc=s.fetch(pub);auto trace=track(doc);
    auto run=s.start(pub,a);const auto start=s.now;s.now+=trace.last;auto r=s.end(run,a,trace.text,trace.ms);CHECK(r.status==200&&json::parse(r.body).get("place").integer()==0&&s.board(pub).items().empty());
    run=s.start(pub,b);const auto base=s.now;
    for(const auto& pt:trace.points){s.jobs.spot(id::relayId(kb.pub),{pt.at.x,pt.at.y,pt.at.z},base+int64_t(pt.ms));}
    // A free start keeps the replayed time (the server does not see him leave the start zone).
    s.now+=trace.last;r=s.end(run,b,trace.text,trace.ms);CHECK(r.status==200&&json::parse(r.body).get("verdict").string()=="verified"&&json::parse(r.body).get("ms").integer()==trace.ms);
    CHECK(s.board(pub).items().size()==1&&trace.ms!=trace.last);
    // A race started together ranks by the server's finish stamp from the common start.
    s.now+=60000;run=s.start(pub,b,"race",77);const auto go=s.now;
    for(const auto& pt:trace.points)s.jobs.spot(id::relayId(kb.pub),{pt.at.x,pt.at.y,pt.at.z},go+int64_t(pt.ms));
    s.now+=trace.last;r=s.end(run,b,trace.text,trace.ms);
    CHECK(r.status==200&&json::parse(r.body).get("verdict").string()=="verified"&&json::parse(r.body).get("ms").integer()==trace.last);
    {auto stamps=json::parse(s.call("GET","job-runs",Value(),b).body).get("runs");bool finish=false;
     for(const auto& x:stamps.items())for(const auto& st:x.get("stamps").items())finish=finish||st.get("id").string()=="finish";
     CHECK(finish);}
    // A fabricated trace made later is refused against the authenticated account's relay places.
    run=s.start(pub,a);const auto at=s.now;for(const auto& pt:trace.points)s.jobs.spot(id::relayId(ka.pub),{pt.at.x+500,pt.at.y,pt.at.z},at+int64_t(pt.ms));
    s.now+=trace.last;CHECK(s.end(run,a,trace.text,trace.ms).status==403);
    // New run evidence from another identity cannot verify this player's run.
    CHECK(start<base);
}
// Going down cost him time, and no track shows that: taken at his word, and in a race started together it is in his place on the board. Where nothing costs time, a
// claim longer than the track is a wrong one.
static void penalties(){
    for(const bool costs:{true,false}){
        Server s("public");s.policy("jobs=everyone");auto k=id::makeKeys();const auto tok=s.token(id::account(k.pub),true,&k);auto doc=document();
        auto rules=doc.get("restrictions");rules.push(json::parse(costs?R"({"rule":"no_down","on":"penalty","penalty":45})":R"({"rule":"no_down","on":"warn"})"));doc.set("restrictions",rules);
        const auto pub=s.publish(doc,tok);doc=s.fetch(pub);const auto trace=track(doc);const auto job=j::parse(doc.dump());CHECK(job.has_value());if(!job)return;
        for(const int64_t team:{0,77}){const auto ran=team?trace.last:trace.ms,claimed=ran+45000;const auto text=j::encodeTrack({j::digest32(*job),uint64_t(claimed),trace.points},job->start.at);s.now+=600000;   // (together it counts from the common start)
            const auto run=s.start(pub,tok,"race",team);const auto go=s.now;for(const auto& pt:trace.points)s.jobs.spot(id::relayId(k.pub),{pt.at.x,pt.at.y,pt.at.z},go+int64_t(pt.ms));
            s.now+=trace.last;const auto r=s.end(run,tok,text,claimed);CHECK(r.status==(costs?200:403));if(!costs)continue;
            const auto v=json::parse(r.body);CHECK(v.get("verdict").string()=="verified"&&v.get("ms").integer()==claimed);}
        CHECK(s.board(pub).items().size()==(costs?1u:0u));}
}
// A race through gates in the air at 300 m/s: the server follows his way between the relay's few places, a moment late, and takes it; without
// anything in the job that gives such a speed it is a teleport, gates or not.
static void skyRace(){
    for(const int with:{2,1,0}){const bool gates=with>0;
        Server s("public");s.policy("jobs=everyone");auto k=id::makeKeys();auto tok=s.token(id::account(k.pub),true,&k);
        auto doc=json::parse(std::string(R"({"format":5,"name":"Up and away","modes":["race"],"start":{"at":[0,0,0],"countdown":false},"checkpoints":[{"id":"c1","at":[1500,0,0],"radius":14)")+(gates?R"(,"gate":{"yaw":90,"up":60}},{"id":"c2","at":[4500,0,200],"radius":14,"gate":{"yaw":90,"tilt":10,"up":200}})":R"(},{"id":"c2","at":[4500,0,200],"radius":14})")
            +R"(],"stages":[{"id":"s1","objectives":[{"reach":["c1","c2"]}]}],"finish":{"at":[6000,0,300],"radius":15})"+(with==2?R"(,"objects":[{"id":"o1","asset":"truck","at":[5,0,5],"machine":{"jets":60,"wings":true}}]})":"}"));
        auto pub=s.publish(doc,tok);doc=s.fetch(pub);const auto job=j::parse(doc.dump());CHECK(job.has_value());if(!job)return;
        auto run=s.start(pub,tok);const auto base=s.now;j::Runner r(*job,1,j::Mode::Race);j::Out out;uint64_t ms=1000;std::array<double,3> at{0,0,0};
        std::vector<std::pair<uint64_t,std::array<double,3>>> seen;auto feed=[&]{j::Sample x;x.ms=ms+=50;x.at={at[0],at[1],at[2]};x.vehicle=true;r.feed(x,out);seen.push_back({ms,at});};
        for(int i=0;i<20;++i)feed();
        for(const auto& to:std::vector<std::array<double,3>>{{1500,59,0},{4500,199,200},{6000,20,300}}){const auto from=at;const double far=std::hypot(to[0]-from[0],to[1]-from[1],to[2]-from[2]);for(double m=0;m<far;){m=std::min(far,m+15.);for(size_t i=0;i<3;++i)at[i]=from[i]+(to[i]-from[i])*m/far;feed();}}
        if(with<2){CHECK(r.state()==j::State::Failed&&r.reason()=="teleported");continue;}   // his own game does not take it either
        CHECK(r.state()==j::State::Finished);const auto trace=j::encodeTrack({j::digest32(*job),r.result(),r.track()},job->start.at);const auto last=r.track().back().ms-r.track().front().ms;
        const auto began=r.track().front().ms;for(uint64_t t=200;t<last+1000;t+=1000){auto i=std::lower_bound(seen.begin(),seen.end(),t+began,[](const auto& a,uint64_t b){return a.first<b;});if(i!=seen.end())s.jobs.spot(id::relayId(k.pub),i->second,base+int64_t(t)+300);}
        s.now=base+int64_t(last)+500;const auto e=s.end(run,tok,trace,int64_t(r.result()));
        CHECK(e.status==200&&json::parse(e.body).get("verdict").string()=="verified");
        size_t stamps=0;const auto mine=json::parse(s.call("GET","job-runs",Value(),tok).body);for(const auto& x:mine.get("runs").items())stamps+=x.get("stamps").items().size();CHECK(stamps>=2);}
}
static void delayedFinish(){
    Server s("public");s.policy("jobs=everyone");auto k=id::makeKeys();auto tok=s.token(id::account(k.pub),true,&k);
    auto doc=document();auto stages=doc.get("stages");auto stage=stages.items()[0];auto objectives=stage.get("objectives");
    objectives.push(object({{"survive",object({{"seconds",60}})}}));stage.set("objectives",objectives);stages=Value::array();stages.push(stage);doc.set("stages",stages);
    auto pub=s.publish(doc,tok);doc=s.fetch(pub);auto job=j::parse(doc.dump());auto tr=track(doc);auto points=tr.points;
    for(uint64_t t=50000;t<=65000;t+=1000)points.push_back({t,{300,0,0},false,false});
    j::Runner runner(*job,1,j::Mode::Race);runner.quiet(true);runner.trustUnseen(true);uint64_t finish=0;
    for(const auto& p:points){j::Sample sample;sample.ms=p.ms+1;sample.at=p.at;j::Out ignored;runner.feed(sample,ignored);if(runner.state()==j::State::Finished){finish=p.ms;break;}}
    CHECK(finish>=60000);while(points.back().ms>finish)points.pop_back();
    auto run=s.start(pub,tok);const auto base=s.now;for(const auto& p:points)s.jobs.spot(id::relayId(k.pub),{p.at.x,p.at.y,p.at.z},base+int64_t(p.ms));s.now+=int64_t(finish);
    auto r=s.end(run,tok,j::encodeTrack({j::digest32(*job),runner.result(),points},job->start.at),int64_t(runner.result()));
    CHECK(r.status==200&&json::parse(r.body).get("ms").integer()>=59000);
    Server minimum;auto t=minimum.token("ann");doc=document();doc.set("team",object({{"min",2},{"max",2}}));pub=minimum.publish(doc,t);doc=minimum.fetch(pub);tr=track(doc);run=minimum.start(pub,t,"coop",123);minimum.now+=tr.last;CHECK(minimum.end(run,t,tr.text,tr.ms).status==403);
}
static void freeRoundedStart(){
    Server s;auto token=s.token("ann");
    auto doc=json::parse(R"({"format":1,"name":"Rounded free start","modes":["race"],
        "start":{"at":[0,0,0],"radius":10,"countdown":false},
        "checkpoints":[{"id":"c1","at":[12,0,0],"radius":2},{"id":"c2","at":[30,0,0],"radius":2}],
        "stages":[{"id":"s1","objectives":[{"reach":["c1","c2"]}]}]})");
    auto pub=s.publish(doc,token);auto job=j::parse(s.fetch(pub).dump());CHECK(job.has_value());if(!job)return;
    // Independently supplied exact places: the early checkpoint is reached by the first running sample only.
    std::vector<j::TrackPoint> points={{1000,{9.9,0,0}},{1100,{10.1,0,0}},{3100,{18,0,0}},{6100,{28.1,0,0}}};
    const auto trace=j::encodeTrack({j::digest32(*job),5000,points},job->start.at);
    auto run=s.start(pub,token,"race",0);s.now+=5100;
    auto reply=s.end(run,token,trace,5000);
    CHECK(reply.status==200&&json::parse(reply.body).get("ms").integer()==5000&&s.board(pub).items().size()==1);
}
static void limitsAndVersions(){
    Server s;auto t=s.token("ann");auto pub=s.publish(document(),t);auto doc=s.fetch(pub);
    for(int i=2;i<=20;++i){s.now+=60000;pub=s.publish(doc,t);CHECK(pub.get("version").integer()==i);doc=s.fetch(pub);}
    s.now+=60000;CHECK(s.call("POST","job-publish",object({{"job",doc}}),t).status==403);
    Server cap;auto tok=cap.token("ann");
    for(size_t i=0;i<JobsPerAuthor;++i){cap.now+=60000;cap.publish(document(300+double(i)),tok);}
    cap.now+=60000;CHECK(cap.call("POST","job-publish",object({{"job",document(600)}}),tok).status==403);
    // A removed job no longer counts against them.
    auto listed=json::parse(cap.call("GET","jobs").body).get("jobs");CHECK(cap.call("POST","job-remove",object({{"id",first(listed).get("id")}}),tok).status==200);
    CHECK(cap.call("POST","job-publish",object({{"job",document(600)}}),tok).status==200);
}
static Value runsOf(Server& s,const std::string& tok){return json::parse(s.call("GET","job-runs",Value(),tok).body).get("runs");}
static Value runOf(Server& s,const std::string& tok,const Value& run){const auto runs=runsOf(s,tok);for(const auto& x:runs.items())if(x.get("run").string()==run.get("run").string())return x;return Value();}
static Value eventsOf(int from,int n){auto v=Value::array();for(int i=0;i<n;++i)v.push(object({{"seq",from+i},{"kind","checkpoint"},{"arg",0},{"ms",0}}));return v;}
// What the world file keeps of runs (review 2026-11-23: ~520 failed runs with 1 MB tracks passed the 512 MB load limit):
// no track on a run that did not finish, the first JobEventsKept events, a finished track in its canonical spelling,
// board rows without events or stamps (the best of a mode with its track), and likes up to JobLikesMax.
static void storageBounds(){
    Server s;auto a=s.token("ann");auto pub=s.publish(document(),a),doc=s.fetch(pub);auto trace=track(doc);
    auto run=s.start(pub,a);s.now+=1000;
    CHECK(s.call("POST","job-run-event",object({{"run",run.get("run")},{"events",eventsOf(1,64)}}),a).status==200);s.now+=1000;
    CHECK(s.call("POST","job-run-event",object({{"run",run.get("run")},{"events",eventsOf(65,64)}}),a).status==200);s.now+=1000;
    CHECK(s.call("POST","job-run-event",object({{"run",run.get("run")},{"events",eventsOf(129,64)}}),a).status==200);
    const std::string big(900*1024,'x');
    CHECK(s.end(run,a,big,0,"failed").status==200);
    {auto r=runOf(s,a,run);CHECK(r.get("track").isNull()&&r.get("events").items().size()==JobEventsKept&&r.get("outcome").string()=="failed");}
    CHECK(s.jobs.snapshot().dump().size()<200*1024);
    // A finished track padded with separators is kept as the encoder spells it; the board's row, the best of its mode, carries it so.
    s.now+=JobStartEveryMs;run=s.start(pub,a);s.now+=trace.last;
    auto padded=trace.text;padded.insert(5,std::string(4000,'-'));
    CHECK(s.end(run,a,padded,trace.ms).status==200);
    CHECK(runOf(s,a,run).get("track").string()==trace.text);
    {auto snap=s.jobs.snapshot();auto row=first(first(snap.get("boards")).get("rows"));
     CHECK(row.get("track").string()==trace.text&&row.get("events").items().empty()&&row.get("stamps").items().empty()&&row.get("account").string()=="ann");}
    // Likes: at most JobLikesMax likers a job.
    for(size_t i=0;i<JobLikesMax;++i)CHECK(s.call("POST","job-like",object({{"id",pub.get("id")}}),s.token("fan"+std::to_string(i),false)).status==200);
    CHECK(s.call("POST","job-like",object({{"id",pub.get("id")}}),s.token("late",false)).status==403);
}
// Names the document takes (review: a name of spaces became "" and the world file was refused): letters of
// any language, no space at either end, "Porter" when nothing is left; a convoy row names each member once.
static void namesAndConvoys(){
    Server s;s.w.signIn("ann","   ","g");s.w.signIn("bob","Zo\xC3\xAB ","g");auto a=s.token("ann"),b=s.token("bob");
    auto pub=s.publish(document(),a);CHECK(s.fetch(pub).get("author").get("name").string()=="Porter");
    s.now+=60000;auto pubB=s.publish(document(310),b);CHECK(s.fetch(pubB).get("author").get("name").string()=="Zo\xC3\xAB");
    auto doc=s.fetch(pub);auto trace=track(doc);
    // Ann starts convoy 5, Bob joins, Ann starts again within the countdown's window (her first run abandoned): the
    // convoy is the two of them, once each.
    auto ra=s.start(pub,a,"coop",5),rb=s.start(pub,b,"coop",5);s.now+=JobStartEveryMs;auto ra2=s.start(pub,a,"coop",5);
    CHECK(ra2.get("server_ms").integer()==ra.get("server_ms").integer()&&runOf(s,a,ra).get("outcome").string()=="abandoned");
    s.now+=trace.last;auto r=s.end(rb,b,trace.text,trace.ms);CHECK(r.status==200);
    {auto convoy=json::parse(r.body).get("convoy");CHECK(convoy.items().size()==2);}
    // The world file reads past damage: an entry that is not one is skipped, a convoy of 40 trimmed, a nameless run named.
    auto snap=s.jobs.snapshot();
    auto entries=snap.get("entries");entries.push(object({{"id","bad"}}));snap.set("entries",entries);
    auto runs=Value::array();
    for(auto x:snap.get("runs").items()){if(x.get("run").isNull()&&x.get("id").string()==rb.get("run").string()){auto c=Value::array();for(int i=0;i<40;++i)c.push("P"+std::to_string(i));x.set("convoy",c);x.set("name","");}runs.push(x);}
    snap.set("runs",runs);
    Jobs copy;size_t skipped=0;bool threw=false;try{skipped=copy.restore(snap);}catch(const std::exception& e){std::fprintf(stderr,"jobs oracle: restore threw %s\n",e.what());threw=true;}
    CHECK(!threw&&skipped==1&&copy.listing(s.w.policy()).get("jobs").items().size()==2);
    {bool seen=false;const auto back=copy.snapshot();for(const auto& x:back.get("runs").items())if(x.get("id").string()==rb.get("run").string()){seen=true;CHECK(x.get("convoy").items().size()==JobConvoyMax&&x.get("name").string()=="Porter");}CHECK(seen);}
}
// A convoy result's claimed time (review: two points and ms 0 took first place and a like, again and again): not shorter
// than the line at 60 m/s, nor than the track (mod verify); one like every JobRewardEveryMs and once for a job version.
static void convoyClaims(){
    Server s;auto a=s.token("ann");auto pub=s.publish(document(),a),doc=s.fetch(pub);auto trace=track(doc);auto job=j::parse(doc.dump());
    std::vector<j::TrackPoint> few(trace.points.begin(),trace.points.begin()+4);const uint64_t span=few.back().ms-few[1].ms;
    auto run=s.start(pub,a,"coop");s.now+=6000;
    CHECK(s.end(run,a,j::encodeTrack({j::digest32(*job),span,few},job->start.at),int64_t(span)).status==403);   // 2.8 s for 300 m
    CHECK(s.board(pub).items().empty());
    s.now+=JobStartEveryMs;run=s.start(pub,a,"coop");s.now+=trace.last;
    CHECK(s.end(run,a,j::encodeTrack({j::digest32(*job),0,trace.points},job->start.at),0).status==403);          // ms 0
    // Likes: the first convoy finish gives one; the same job again, or another within JobRewardEveryMs, none.
    auto ends=[&](const Value& p,const Track& t){s.now+=JobStartEveryMs;auto r=s.start(p,a,"coop");s.now+=t.last;auto x=s.end(r,a,t.text,t.ms);CHECK(x.status==200);return json::parse(x.body).get("likes").integer();};
    CHECK(ends(pub,trace)==1);
    s.now+=60000;auto other=s.publish(document(320),a);auto otherTrace=track(s.fetch(other));
    CHECK(ends(other,otherTrace)==0);                       // within JobRewardEveryMs
    s.now+=JobRewardEveryMs;CHECK(ends(pub,trace)==0);      // the same job version again
    CHECK(ends(other,otherTrace)==1);
}
// The best run of a mode comes with its track, whoever asks; a slower one does not take it, a better one does, the board's others carry none,
// the world file keeps it, and a server without boards says nothing.
static void bestRun(){
    Server s;auto a=s.token("ann"),b=s.token("bob");auto pub=s.publish(document(),a),doc=s.fetch(pub);const auto fast=track(doc),slow=track(doc,4);
    const auto best=[&](Server& x,const std::string& tok,const std::string& more=""){return x.call("GET","job-best?id="+pub.get("id").string()+more,Value(),tok);};
    CHECK(best(s,a).status==404);auto run=s.start(pub,a);s.now+=slow.last;CHECK(s.end(run,a,slow.text,slow.ms).status==200);
    auto r=best(s,a);CHECK(r.status==200);auto v=json::parse(r.body);CHECK(v.get("track").string()==slow.text);CHECK(v.get("ms").integer()==slow.ms&&!v.get("name").string().empty()&&v.get("mine").boolean());
    run=s.start(pub,b);s.now+=fast.last;CHECK(s.end(run,b,fast.text,fast.ms).status==200);v=json::parse(best(s,a).body);CHECK(v.get("track").string()==fast.text&&v.get("ms").integer()==first(s.board(pub)).get("ms").integer()&&!v.get("mine").boolean());
    CHECK(best(s,a,"&mode=coop").status==404&&best(s,a,"&mode=race&digest="+pub.get("digest").string()).status==200&&best(s,a,"&digest=0").status==404&&best(s,a,"&who=me").status==400&&best(s,"").status==200);
    size_t with=0;const auto saved=s.jobs.snapshot();for(const auto& x:saved.get("boards").items())for(const auto& y:x.get("rows").items())with+=y.get("track").isString();CHECK(with==1);
    Server t;CHECK(t.jobs.restore(saved)==0);CHECK(json::parse(best(t,"").body).get("track").string()==fast.text);
    s.policy("job_board=off");CHECK(best(s,a).status==404);
}
// The job of the day: one of the server's, the same each time it is asked, with who did it best today; only where players find each other.
static void jobOfTheDay(){
    Server s;s.policy("open_play=on");CHECK(json::parse(s.jobs.listing(s.w.policy()).dump()).get("today").isNull());
    auto a=s.token("ann"),b=s.token("bob");std::vector<Value> pubs;for(double l:{300.,320.,340.}){pubs.push_back(s.publish(document(l),a));s.now+=61000;}
    const auto today=[&]{return json::parse(s.jobs.listing(s.w.policy()).dump()).get("today");};const auto id=today().get("id").string();
    CHECK(!id.empty()&&today().get("id").string()==id&&today().get("board").items().empty()&&today().get("left").integer()>0&&today().get("left").integer()<=86400);
    Value pub;for(auto& x:pubs)if(x.get("id").string()==id)pub=x;CHECK(!pub.isNull());const auto doc=s.fetch(pub);const auto fast=track(doc),slow=track(doc,4);
    auto run=s.start(pub,a);s.now+=slow.last;CHECK(s.end(run,a,slow.text,slow.ms).status==200);run=s.start(pub,b);s.now+=fast.last;CHECK(s.end(run,b,fast.text,fast.ms).status==200);
    const auto t=today();CHECK(t.get("players").integer()==2&&t.get("board").items().size()==2&&t.get("board").items()[0].get("ms").integer()==fast.ms&&t.get("board").items()[1].get("ms").integer()==slow.ms);
    s.policy("job_board=off");CHECK(today().get("board").items().empty()&&today().get("players").integer()==2);
    CHECK(s.call("POST","job-remove",object({{"id",Value(id)}}),a).status==200&&today().get("id").string()!=id);s.policy("open_play=off");CHECK(today().isNull());
}
// The porters of the week: a job done counts once a day, a best run only when somebody was beaten, the maker gets something of the others' runs; his own row goes to who asks.
static void weekOfPorters(){
    Server s;s.policy("open_play=on");auto a=s.token("ann"),b=s.token("bob");auto pub=s.publish(document(),a),doc=s.fetch(pub);const auto fast=track(doc),slow=track(doc,4);
    const auto week=[&](const std::string& tok){auto r=s.call("GET","jobs",Value(),tok);CHECK(r.status==200);return json::parse(r.body).get("week");};
    CHECK(week("").get("rows").items().empty()&&week("").get("left").integer()>0&&week("").get("left").integer()<=7*86400&&week(a).get("me").isNull());
    auto run=s.start(pub,a);s.now+=slow.last;CHECK(s.end(run,a,slow.text,slow.ms).status==200);auto w=week(a);CHECK(w.get("rows").items().size()==1&&w.get("me").get("points").integer()==WeekJob);      // alone on the board, and his own job
    run=s.start(pub,b);s.now+=fast.last;CHECK(s.end(run,b,fast.text,fast.ms).status==200);run=s.start(pub,b);s.now+=fast.last;CHECK(s.end(run,b,fast.text,fast.ms).status==200);
    w=week(b);CHECK(w.get("players").integer()==2&&w.get("rows").items()[0].get("points").integer()==WeekJob+WeekBest&&w.get("me").get("place").integer()==1&&w.get("me").get("jobs").integer()==1&&w.get("me").get("best").integer()==1);
    CHECK(w.get("rows").items()[1].get("points").integer()==WeekJob+WeekMade&&week(a).get("me").get("place").integer()==2);
    CHECK(s.call("POST","job-remove",object({{"id",pub.get("id")}}),a).status==200&&week(a).get("rows").items().empty());s.policy("open_play=off");CHECK(week(a).isNull());
}
// The porter level's count: what the week counts, for good. A job removed, a best run beaten, another day or a restart takes nothing away.
static void portersForGood(){
    using namespace porterlevel;
    CHECK(level(0)==1&&level(49)==1&&level(50)==2&&level(149)==2&&level(150)==3&&level(500)==5&&level(from(77))==77&&level(from(77)-1)==76&&level(INT64_MAX)==LevelMost);
    CHECK(std::string(title(1))=="Newcomer"&&std::string(title(4))=="Newcomer"&&std::string(title(5))=="Runner"&&std::string(title(500))=="Legend"&&titleAt(5)&&!titleAt(6)&&!titleAt(1));
    Deeds d{};CHECK(medals(d).empty());d[Walked]=250;d[porterlevel::Jobs]=10;auto m=medals(d);CHECK(m.size()==2&&m[0].medal->deed==Walked&&m[0].grade==2&&m[1].grade==1&&points(d)==600);
    Server s;s.policy("open_play=on");auto a=s.token("ann"),b=s.token("bob");auto pub=s.publish(document(),a),doc=s.fetch(pub);const auto fast=track(doc),slow=track(doc,4);
    const auto of=[&](Server& x,const std::string& tok){auto r=x.call("GET","jobs",Value(),tok);CHECK(r.status==200);return json::parse(r.body).get("porters");};
    CHECK(of(s,a).get("me").get("points").integer()==0&&of(s,"").get("me").isNull()&&of(s,a).get("best").items().empty());
    auto run=s.start(pub,a);s.now+=slow.last;CHECK(s.end(run,a,slow.text,slow.ms).status==200);CHECK(of(s,a).get("me").get("points").integer()==10);
    run=s.start(pub,b);s.now+=fast.last;CHECK(s.end(run,b,fast.text,fast.ms).status==200);
    CHECK(of(s,b).get("me").get("points").integer()==35&&of(s,a).get("me").get("points").integer()==12);const auto me=of(s,b).get("me").get("deeds");CHECK(me.get("jobs").integer()==1&&me.get("best").integer()==1&&!me.has("wins"));
    CHECK(of(s,a).get("best").items().size()==2&&of(s,a).get("best").items()[0].get("points").integer()==35);s.policy("job_board=off");CHECK(of(s,a).get("best").items().empty()&&of(s,a).get("me").get("points").integer()==12);s.policy("job_board=on");
    CHECK(s.call("POST","job-remove",object({{"id",pub.get("id")}}),a).status==200&&of(s,b).get("me").get("points").integer()==35&&of(s,a).get("me").get("points").integer()==12);
    s.now+=86400000;a=s.token("ann");b=s.token("bob");CHECK(of(s,b).get("me").get("points").integer()==35);s.now+=9*int64_t(86400000);a=s.token("ann");b=s.token("bob");CHECK(of(s,b).get("me").get("points").integer()==35&&of(s,a).get("me").get("points").integer()==12);
    pub=s.publish(document(320),a);doc=s.fetch(pub);const auto quick=track(doc),mid=track(doc,5),late=track(doc,4);
    for(const auto& [who,t]:{std::pair{a,late},{b,mid}}){run=s.start(pub,who);s.now+=t.last;CHECK(s.end(run,who,t.text,t.ms).status==200);}CHECK(of(s,b).get("me").get("points").integer()==70);
    run=s.start(pub,a);s.now+=quick.last;CHECK(s.end(run,a,quick.text,quick.ms).status==200);CHECK(of(s,b).get("me").get("points").integer()==70);   // beaten the same day
    const auto saved=s.jobs.snapshot();world::Jobs again;CHECK(again.restore(saved)==0&&again.snapshot().get("careers").dump()==saved.get("careers").dump()&&again.snapshot().get("career_day").integer()==saved.get("career_day").integer()&&saved.get("careers").items().size()==2);
    s.policy("open_play=off");CHECK(of(s,b).isNull());
}
// The goal of the week: what all of them bring in together. Reached once for each week, for everyone who helped, also after it was; a restart forgets nothing; the next asks for more.
static void goalOfTheWeek(){
    using namespace weekgoal;CHECK(target(0)==300&&target(272)==300&&target(280)==350&&target(1000)==1100&&target(1001)==1150&&target(INT64_MAX)==Most&&percent(0,300)==0&&percent(299,300)==99&&percent(300,300)==100&&percent(900,300)==100&&percent(5,0)==0);
    Server s;s.now=int64_t(std::time(nullptr))*1000;s.policy("open_play=on");auto a=s.token("ann"),b=s.token("bob"),c=s.token("cid");auto pub=s.publish(document(),a),doc=s.fetch(pub);const auto t=track(doc);
    const auto view=[&](const std::string& tok){auto r=s.call("GET","jobs",Value(),tok);CHECK(r.status==200);return json::parse(r.body);};
    const auto goal=[&](const std::string& tok){return view(tok).get("week").get("goal");};const auto had=[&](const std::string& tok){return view(tok).get("porters").get("me").get("deeds").get("goals").integer();};
    const auto run=[&](const std::string& tok){auto r=s.start(pub,tok);s.now+=t.last;CHECK(s.end(r,tok,t.text,t.ms).status==200);};
    auto g=goal(a);CHECK(g.get("target").integer()==Least&&g.get("points").integer()==0&&!g.get("met").boolean(true)&&!g.get("me").boolean(true)&&g.get("helped").integer()==0);
    run(a);g=goal(a);CHECK(g.get("points").integer()==WeekJob&&g.get("me").boolean(false)&&!goal(b).get("me").boolean(true)&&g.get("helped").integer()==1&&had(a)==0);
    // Nearly there: what is missing is set in the world file, as many jobs would do.
    {auto w=s.jobs.snapshot();auto x=w.get("goal");x.set("target",20);w.set("goal",x);CHECK(s.jobs.restore(w)==0);}CHECK(had(a)==0&&!goal(a).get("met").boolean(true));
    run(b);g=goal(a);CHECK(g.get("met").boolean(false)&&g.get("points").integer()>=2*WeekJob&&g.get("helped").integer()==2&&had(a)==1&&had(b)==1&&had(c)==0);
    CHECK(view(b).get("porters").get("me").get("points").integer()>=WeekJob+50);run(c);CHECK(had(c)==1&&had(a)==1&&had(b)==1);   // cid came after it, the same week
    const auto saved=s.jobs.snapshot();world::Jobs again;CHECK(again.restore(saved)==0&&again.snapshot().get("goal").dump()==saved.get("goal").dump()&&again.snapshot().get("careers").dump()==saved.get("careers").dump());CHECK(s.jobs.restore(saved)==0&&had(a)==1);
    const auto came=goal(a).get("points").integer();CHECK(s.call("POST","job-remove",object({{"id",pub.get("id")}}),a).status==200&&goal(a).get("met").boolean(false)&&goal(a).get("points").integer()==came);   // a job that is removed takes nothing away
    // The next week begins at nothing and asks for a tenth more than this one brought.
    s.now+=7*int64_t(86400000);a=s.token("ann");CHECK(had(a)==1);const auto next=s.jobs.snapshot().get("goal");CHECK(next.get("points").integer()==0&&next.get("met").integer()==0&&next.get("target").integer()==target(came)&&next.get("week").integer()==saved.get("goal").get("week").integer()+7);
    s.policy("open_play=off");CHECK(view(a).get("week").isNull());
}
// The jobs that come with the server: there from the first look, gone with the rule and back with it, the next version of one that changed, and never again one the owner took away.
static void readyWorld(){
    Server s;s.policy("open_play=on");const auto all=std::size(ReadyJobs);auto a=s.token("ann");
    const auto list=[&]{auto r=s.call("GET","jobs",Value(),a);CHECK(r.status==200);std::map<std::string,Value> m;const auto told=json::parse(r.body);for(const auto& j:told.get("jobs").items())m[j.get("id").string()]=j;return m;};
    CHECK(list().empty());s.policy("ready_world=on");auto l=list();CHECK(l.size()==all&&l.size()>=11);
    CHECK(l["ready0000b02"].get("locked").string()=="faction"&&l["ready0000e01"].get("locked").isNull());
    {auto r=s.call("GET","jobs",Value(),a);const auto t=json::parse(r.body).get("today").get("id").string();CHECK(t.rfind("ready0000e",0)==0);}   // the job of the day is one everybody may play
    for(const auto& r:ReadyJobs){auto d=s.call("GET","job?id="+std::string(r.id),Value(),a);CHECK(d.status==200);}
    s.policy("open_play=off");CHECK(list().empty());s.policy("open_play=on");CHECK(list().size()==all);s.policy("ready_world=off");CHECK(list().empty());s.policy("ready_world=on");
    // A restart changes nothing; with another version of the server the job goes on to its next one.
    CHECK(list().size()==all);auto w=s.jobs.snapshot();CHECK(s.jobs.restore(w)==0&&list().size()==all&&s.jobs.snapshot().get("entries").dump()==w.get("entries").dump());
    const auto version=[&]{return json::parse(s.call("GET","job?id=ready0000e01",Value(),a).body).get("job").get("version").integer();};CHECK(version()==1);
    {auto old=Value::array();for(const auto& e:w.get("entries").items()){auto x=e;if(e.get("id").string()=="ready0000e01"){auto v=e.get("versions").items()[0];auto doc=v.get("job");doc.set("name","MULE rain");v.set("job",doc);v.set("digest",jobdoc::parse(doc).digest);auto vs=Value::array();vs.push(v);x.set("versions",vs);}old.push(x);}
     w.set("entries",old);CHECK(s.jobs.restore(w)==0&&version()==1);CHECK(list()["ready0000e01"].get("name").string()=="MULE storm"&&version()==2);}
    // However often it changed, it can be begun: its versions count on beyond the twenty that are kept.
    {auto far=s.jobs.snapshot();auto es=Value::array();const auto entries=far.get("entries");for(const auto& e:entries.items()){auto x=e;if(e.get("id").string()=="ready0000e01"){const auto kept=e.get("versions");auto v=kept.items().back();auto doc=v.get("job");doc.set("version",int64_t(25));v.set("job",doc);v.set("digest",jobdoc::parse(doc).digest);auto vs=Value::array();vs.push(v);x.set("versions",vs);}es.push(x);}
     far.set("entries",es);CHECK(s.jobs.restore(far)==0&&version()==25);const auto j=list()["ready0000e01"];CHECK(s.call("POST","job-run-start",object({{"id","ready0000e01"},{"version",25},{"digest",j.get("digest")},{"mode","coop"},{"team",7}}),a).status==200);
     const auto kept=s.jobs.snapshot();CHECK(s.jobs.restore(kept)==0&&s.jobs.snapshot().get("runs").items().size()==kept.get("runs").items().size()&&kept.get("runs").items().size()>=1);}
    // The owner's word is the last one.
    const auto k=id::makeKeys();const auto owner=id::account(k.pub);s.w.setOwner(owner);CHECK(s.call("POST","job-remove",object({{"id","ready0000e01"}}),"",&k).status==200);s.policy("ready_world=off");CHECK(list().empty());s.policy("ready_world=on");CHECK(list().size()==all-1);
    CHECK(s.jobs.restore(s.jobs.snapshot())==0&&list().size()==all-1);
    // Nobody is OpenStrand, and a player's play brings it no points.
    CHECK(s.call("POST","job-token",object({{"player",ReadyAccount},{"publish",true}})).status!=200||s.call("POST","job-publish",object({{"job",document()}}),s.token(ReadyAccount)).status==403);
}
// A convoy member's track against the relay over all of it (review: only its first second was compared).
static void convoyRelay(){
    Server s("public");s.policy("jobs=everyone");auto k=id::makeKeys();const auto who=id::account(k.pub);auto tok=s.token(who,true,&k);
    auto pub=s.publish(document(),tok),doc=s.fetch(pub);auto trace=track(doc);
    auto run=s.start(pub,tok,"coop");const auto base=s.now;
    for(const auto& pt:trace.points)s.jobs.spot(id::relayId(k.pub),{pt.at.x+(pt.ms>2000?500:0),pt.at.y,pt.at.z},base+int64_t(pt.ms));
    s.now+=trace.last;CHECK(s.end(run,tok,trace.text,trace.ms).status==403);
    s.now+=JobStartEveryMs;run=s.start(pub,tok,"coop");const auto again=s.now;
    for(const auto& pt:trace.points)s.jobs.spot(id::relayId(k.pub),{pt.at.x,pt.at.y,pt.at.z},again+int64_t(pt.ms));
    s.now+=trace.last;auto r=s.end(run,tok,trace.text,trace.ms);CHECK(r.status==200&&json::parse(r.body).get("verdict").string()=="verified");
}
// One active run never blocks an account (review: 409 for 12 h): a new start abandons it; a result whose events are
// refused ends the run refused.
static void activeRuns(){
    Server s;auto a=s.token("ann");auto pub=s.publish(document(),a);
    auto first=s.start(pub,a);s.now+=JobStartEveryMs;auto second=s.start(pub,a);
    CHECK(first.get("run").string()!=second.get("run").string()&&runOf(s,a,first).get("outcome").string()=="abandoned");
    auto ahead=Value::array();ahead.push(object({{"seq",1},{"kind","checkpoint"},{"arg",0},{"ms",JobRunMaxMs}}));
    CHECK(s.end(second,a,"",0,"failed",ahead).status==403);
    {auto r=runOf(s,a,second);CHECK(r.get("done").boolean()&&r.get("verdict").string()=="refused");}
    CHECK(s.end(second,a,"",0,"failed").status==409);
}
// Removal: the server owner's stays (review: a new version showed it again), the author's own does not; the owner acts
// with his job token as with a signed call; removed jobs do not count against the limits and make room when the server
// holds JobsMax entries (the oldest removed one is purged with its runs and boards).
static void removalAndRoom(){
    Server s;auto k=id::makeKeys();const auto owner=id::account(k.pub);s.w.setOwner(owner);
    auto a=s.token("ann"),o=s.token(owner,true,&k);auto pub=s.publish(document(),a);auto doc=s.fetch(pub);
    CHECK(s.call("POST","job-remove",object({{"id",pub.get("id")}}),o).status==200);
    s.now+=60000;CHECK(s.call("POST","job-publish",object({{"job",doc}}),a).status==403);
    CHECK(s.call("POST","job-remove",object({{"id",pub.get("id")}}),a).status==200);   // the author's removal does not lift it
    s.now+=60000;CHECK(s.call("POST","job-publish",object({{"job",doc}}),a).status==403);
    auto mine=s.publish(document(310),a);auto mineDoc=s.fetch(mine);
    CHECK(s.call("POST","job-remove",object({{"id",mine.get("id")}}),a).status==200);
    s.now+=60000;CHECK(s.publish(mineDoc,a).get("version").integer()==2);           // shown again by its author
    {Jobs copy;copy.restore(s.jobs.snapshot());auto snap=copy.snapshot();bool sticky=false;
     for(const auto& e:snap.get("entries").items())if(e.get("id").string()==pub.get("id").string())sticky=e.get("removed_by").string()=="owner";
     CHECK(sticky);}
    // The server full of entries: ten authors, JobsMax jobs.
    // (One of the server's own that the owner took away is among them, the oldest of all: it makes no room, or the next start would bring it back.)
    Server full;full.policy("open_play=on");full.policy("ready_world=on");full.w.setOwner(owner);const auto had=full.jobs.snapshot().get("entries").items().size();
    const auto first_=full.token("au0");CHECK(full.call("GET","jobs",Value(),first_).status==200);const size_t own=full.jobs.snapshot().get("entries").items().size();CHECK(!had&&own>=11);
    CHECK(full.call("POST","job-remove",object({{"id","ready0000e01"}}),"",&k).status==200);
    std::vector<std::string> tokens;for(int i=0;i<10;++i)tokens.push_back(full.token("au"+std::to_string(i)));
    std::vector<Value> pubs;
    for(size_t n=own;n<JobsMax;){for(int i=0;i<10&&n<JobsMax;++i,++n)pubs.push_back(full.publish(document(200+double(n)),tokens[size_t(i)]));full.now+=60000;}
    CHECK(full.call("POST","job-publish",object({{"job",document(900)}}),tokens[0]).status==403);   // the server's 500
    // A finished run on the job about to go, then its author removes it: a new job takes its place.
    auto doomed=pubs[0];auto doomedTrace=track(full.fetch(doomed));auto run=full.start(doomed,tokens[0]);full.now+=doomedTrace.last;
    CHECK(full.end(run,tokens[0],doomedTrace.text,doomedTrace.ms).status==200);
    auto boardTemplate=first(first(full.jobs.snapshot().get("boards")).get("rows"));
    CHECK(full.call("POST","job-remove",object({{"id",doomed.get("id")}}),tokens[0]).status==200);
    full.now+=60000;auto fresh=full.publish(document(900),tokens[0]);CHECK(!fresh.get("id").isNull());
    CHECK(full.call("GET","job?id="+doomed.get("id").string(),Value(),tokens[0]).status==404&&runsOf(full,tokens[0]).items().empty());
    CHECK(full.jobs.snapshot().get("entries").items().size()==JobsMax);
    // Board rows on all boards together: at most JobBoardRowsMax, the oldest dropped (a world file with more is trimmed).
    auto snap=full.jobs.snapshot();snap.set("next_run",int64_t(1000000));auto boards=Value::array();int64_t serial=1;
    for(size_t b=1;b<=JobBoardRowsMax/JobBoardMax+1;++b){const auto& p=pubs[b];auto rows=Value::array();
        for(size_t i=0;i<JobBoardMax;++i){auto row=boardTemplate;row.set("id","run-"+std::to_string(serial));row.set("when",serial);++serial;
            row.set("job",p.get("id"));row.set("digest",p.get("digest"));row.set("version",int64_t(1));row.set("account","r"+std::to_string(i));rows.push(row);}
        boards.push(object({{"key",p.get("id").string()+":"+p.get("digest").string()},{"rows",rows}}));}
    snap.set("boards",boards);Jobs copy;CHECK(copy.restore(snap)==0);
    size_t rows=0;int64_t oldest=INT64_MAX;const auto back=copy.snapshot();for(const auto& b:back.get("boards").items())for(const auto& r:b.get("rows").items()){++rows;oldest=std::min(oldest,r.get("when").integer());}
    CHECK(rows==JobBoardRowsMax&&oldest==serial-int64_t(JobBoardRowsMax));
}
// An author's documents fill at most JobAuthorBytesMax.
static void documentBytes(){
    Server s;auto t=s.token("ann");
    auto doc=document();auto cps=Value::array();std::vector<std::string> ids;
    for(int i=1;i<=200;++i){ids.push_back("c"+std::to_string(i));auto at=Value::array();at.push(double(i));at.push(0.0);at.push(1000.0);cps.push(object({{"id",ids.back()},{"at",at},{"radius",int64_t(2)}}));}
    doc.set("checkpoints",cps);auto stages=Value::array();
    for(int st=0;st<5;++st){auto objs=Value::array();for(int o=0;o<8;++o){auto reach=Value::array();for(const auto& id:ids)reach.push(id);objs.push(object({{"reach",reach},{"order",false}}));}
        stages.push(object({{"id","s"+std::to_string(st)},{"objectives",objs}}));}
    doc.set("stages",stages);
    auto pub=s.publish(doc,t);const size_t each=s.fetch(pub).dump().size();
    CHECK(each>40000);auto current=s.fetch(pub);size_t total=each,versions=1;bool refused=false;
    // Versions of one job, then a new job, until his share is full: the next is refused.
    for(int n=0;n<200&&!refused;++n){s.now+=60000;const bool fresh=versions==JobVersionsMax;
        auto r=s.call("POST","job-publish",object({{"job",fresh?doc:current}}),t);
        if(total+each+64>JobAuthorBytesMax){CHECK(r.status==403);refused=true;}
        else{CHECK(r.status==200);total+=each;versions=fresh?1:versions+1;if(fresh&&r.status==200)current=s.fetch(json::parse(r.body));}}
    CHECK(refused&&total>JobAuthorBytesMax/2);
}
// Story jobs (../mod/jobs.h, the built-in catalogue): a Boss Battle replay is a boss-tier job (refused where the policy
// allows less), its run is suspended while the porter is in the private room without the arena fallback, and the
// replay finishes where the track marks the story's end; a track with no such mark does not finish.
static void storyRuns(){
    Server s;auto t=s.token("ann");
    auto doc=json::parse(R"({"format":1,"name":"Titan again","kind":"story","content":{"catalogue":"ds-dc-13300582","entry":"boss-titan"},
        "modes":["race"],"stages":[{"id":"s1","objectives":[{"story":true}]}]})");
    {Server low;auto lt=low.token("ann");low.policy("job_actions=enemies");CHECK(low.call("POST","job-publish",object({{"job",doc}}),lt).status==403);}   // the public preset's tier
    auto unverified=doc;auto c=unverified.get("content");c.set("entry","boss-cliff2");unverified.set("content",c);
    CHECK(s.call("POST","job-publish",object({{"job",unverified}}),t).status==400);
    s.now+=60000;auto pub=s.publish(doc,t);
    auto job=j::parse(s.fetch(pub).dump());CHECK(job&&job->story&&job->start.anywhere);if(!job)return;
    // Ready where he stood, the room, the fight, the boss beaten (the story mark; the run ends there), back in the world.
    std::vector<j::TrackPoint> points={{0,{500,0,500}},{100,{500,0,500}},{2000,{9000,0,9000},false,true},{60000,{9000,0,9000},false,true},
                                       {61000,{9000,0,9000},false,true,true},{70000,{640,0,640},false,false,true}};
    const uint64_t ms=61000-100;   // beaten is the job's end (the first point is the ready one)
    auto marked=j::encodeTrack({j::digest32(*job),ms,points},job->start.at);
    auto run=s.start(pub,t,"race",123);s.now+=70000;
    auto r=s.end(run,t,marked,int64_t(ms));CHECK(r.status==200&&json::parse(r.body).get("place").integer()==1);
    for(auto& p:points)p.story=false;
    auto unmarked=j::encodeTrack({j::digest32(*job),ms,points},job->start.at);
    run=s.start(pub,t,"race",123);s.now+=70000;CHECK(s.end(run,t,unmarked,int64_t(ms)).status==403);
}
// Hostile mode: a run in mode hostile only while the policy `hostile` is on (off in every preset) and only started
// together; the policy view tells the mod; its result is refereed as a race's.
static void hostileScores(){
    Server s;s.policy("hostile=on");auto tok=s.token("ann");auto doc=document();auto modes=Value::array();modes.push("hostile");doc.set("modes",modes);
    doc.set("pvp",object({{"actions",json::parse("[\"shove\",\"battery\"]")},{"friendly_fire",false}}));
    auto pub=s.publish(doc,tok);
    const auto crc=j::digest32(pub.get("digest").string());
    CHECK(s.jobs.hostileAllowed(crc,true,false)&&s.jobs.hostileAllowed(crc,false,false));
    CHECK(!s.jobs.hostileAllowed(crc,true,true)&&!s.jobs.hostileAllowed(crc,false,true));
    CHECK(!s.jobs.hostileAllowed(crc^1,true,false)&&s.jobs.hostileAllowed(crc^1,false,true)&&s.jobs.hostileAllowed(crc^1,false,false));   // a job not held here: the shove only, friends left to the policy
    auto trace=track(s.fetch(pub));auto score=object({{"hits_landed",2},{"hits_taken",1},{"boss_damage_milli",25000},{"boss_total_milli",100000},{"boss_share_bp",9999},{"ms",trace.ms}});
    auto finish=[&](const Value& run,const Value& value){return s.call("POST","job-run-result",object({{"run",run.get("run")},{"outcome","finished"},{"ms",trace.ms},{"track",trace.text},{"events",events()},{"score",value}}),tok);};
    auto run=s.start(pub,tok,"hostile",55);s.now+=trace.last;auto reply=finish(run,score);CHECK(reply.status==200);
    auto got=json::parse(reply.body).get("score");CHECK(got.get("hits_landed").integer()==2&&got.get("boss_share_bp").integer()==2500);
    CHECK(first(s.board(pub)).get("score").dump()==got.dump());
    Jobs restored;CHECK(restored.restore(s.jobs.snapshot())==0);CHECK(restored.snapshot().dump()==s.jobs.snapshot().dump());
    for(auto field:{"hits_landed","hits_taken","boss_damage_milli","ms"}){
        s.now+=6000;auto next=s.start(pub,tok,"hostile",56);s.now+=trace.last;
        auto bad=score;bad.set(field,field==std::string("ms")?trace.ms+1:99999999);auto status=finish(next,bad).status;CHECK(status==403||status==400);}
}
static void hostileRuns(){
    Server s;const auto a=s.token("ann"),b=s.token("bob");auto doc=document();auto modes=Value::array();modes.push(Value("race"));modes.push(Value("hostile"));doc.set("modes",modes);
    const auto pub=s.publish(doc,a);auto start=[&](const std::string& tok,int64_t team,const char* mode="hostile"){auto v=pub;v.set("mode",mode);v.set("team",team);return s.call("POST","job-run-start",v,tok);};
    CHECK(json::parse(s.call("GET","jobs").body).get("policy").get("hostile").string()=="off");
    CHECK(start(a,55).status==403);                                   // the policy is off
    {auto pol=json::parse(s.call("GET","jobs").body).get("policy");CHECK(pol.get("hostile_damage").string()=="job"&&pol.get("hostile_hit_cap").integer()==100&&pol.get("hostile_budget").integer()==450&&pol.get("hostile_round_blood").integer()==0);}   // the level and caps a player is told
    s.policy("hostile=on");CHECK(json::parse(s.call("GET","jobs").body).get("policy").get("hostile").string()=="on");
    s.policy("hostile_damage=full");s.policy("hostile_hit_cap=40");{auto pol=json::parse(s.call("GET","jobs").body).get("policy");CHECK(pol.get("hostile_damage").string()=="full"&&pol.get("hostile_hit_cap").integer()==40);}
    s.policy("hostile_damage=stamina");s.policy("hostile_hit_cap=100");
    CHECK(start(a,0).status==403);                                    // alone: a hostile race starts together
    s.now+=60000;auto plain=s.publish(document(320),a);{auto v=plain;v.set("mode","hostile");v.set("team",56);CHECK(s.call("POST","job-run-start",v,a).status==403);}   // not a mode of that job
    auto ra=start(a,55),rb=start(b,55);CHECK(ra.status==200&&rb.status==200);
    if(ra.status==200){auto run=json::parse(ra.body);CHECK(run.get("mode").string()=="hostile");auto trace=track(s.fetch(pub));s.now+=trace.last;CHECK(s.end(run,a,trace.text,trace.ms).status==200);}
    CHECK(json::parse(s.call("GET","jobs?mode=hostile").body).get("jobs").items().size()==1);
}
// The job editor of the dashboard (dashboard-editor.js) publishes with the browser token, and with it only publishes.
static void dashboardEditor(){
    Server s;s.token("ann");s.token("bob");s.policy("dashboard=players");
    auto mint=[&](const char* who){auto r=s.w.dashboardToken(who,s.now/1000);CHECK(r.status==200);return json::parse(r.body).get("token").string();};
    auto post=[&](const std::string& call,const Value& body,const std::string& token){return s.call("POST",call,body,token,nullptr,"x-coop-token");};
    const auto t=mint("ann");
    auto doc=document();auto r=post("job-publish",object({{"job",doc}}),t);CHECK(r.status==200);
    const auto pub=json::parse(r.body);CHECK(pub.get("id").string().size()==12&&pub.get("version").integer()==1);
    CHECK(s.fetch(pub).get("author").get("key").string()=="ann");
    // The one publish a minute and the job policy are the ordinary ones.
    CHECK(post("job-publish",object({{"job",doc}}),t).status==429);
    s.now+=60000;auto next=document(260);CHECK(post("job-publish",object({{"job",next}}),t).status==200);
    // The browser token is no other credential: no likes, removals, runs; and a wrong, copied or notice token is nothing.
    CHECK(post("job-like",object({{"id",pub.get("id")}}),t).status==403&&post("job-remove",object({{"id",pub.get("id")}}),t).status==403);
    CHECK(post("job-run-start",object({{"id",pub.get("id")},{"version",1},{"digest",pub.get("digest")},{"mode","race"},{"team",0}}),t).status==403);
    CHECK(s.call("GET","job-runs",Value(),t,nullptr,"x-coop-token").status==403);
    CHECK(post("job-publish",object({{"job",doc}}),"nonsense").status==403&&post("job-publish",object({{"job",doc}}),"").status==403);
    CHECK(s.w.jobAccount(t,false,s.now/1000).empty()&&s.w.jobAccount(t,true,s.now/1000)=="ann");
    // The player may not publish for another player; the policy for publishing holds.
    CHECK(post("job-publish",object({{"job",doc},{"player","bob"}}),t).status==403);
    s.now+=60000;s.policy("jobs=owner");CHECK(post("job-publish",object({{"job",document(270)}}),t).status==403);
    s.policy("jobs=nobody");CHECK(post("job-publish",object({{"job",document(270)}}),t).status==403);
    s.policy("jobs=everyone");CHECK(post("job-publish",object({{"job",document(270)}}),t).status==200);
    // The dashboard's own rule: off, or back to the owner only, ends the token's use.
    s.now+=60000;s.policy("dashboard=owner");CHECK(post("job-publish",object({{"job",document(280)}}),t).status==403);
    s.policy("dashboard=off");CHECK(post("job-publish",object({{"job",document(280)}}),t).status==403);
    s.policy("dashboard=players");CHECK(post("job-publish",object({{"job",document(280)}}),t).status==200);
    // Idle and unused tokens end, a ban and a kick end the token.
    s.now+=60000;const auto stale=mint("bob");s.now+=(NoticeTokenUnusedSeconds+1)*1000;CHECK(post("job-publish",object({{"job",document(290)}}),stale).status==403);
    const auto idle=mint("bob");CHECK(post("job-publish",object({{"job",document(300)}}),idle).status==200);
    s.now+=(NoticeTokenIdleSeconds+1)*1000;CHECK(post("job-publish",object({{"job",document(310)}}),idle).status==403);
    const auto fresh=mint("ann");s.w.ban(playerId("ann"),true);CHECK(post("job-publish",object({{"job",document(320)}}),fresh).status==403);
    // The owner's browser token publishes as the owner, under the owner's rules.
    Server o;auto keys=id::makeKeys();const auto owner=id::account(keys.pub);o.w.setOwner(owner);o.policy("jobs=owner");
    auto minted=o.w.dashboardToken(owner,o.now/1000);CHECK(minted.status==200);const auto ot=json::parse(minted.body).get("token").string();
    auto published=o.call("POST","job-publish",object({{"job",document()}}),ot,nullptr,"x-coop-token");CHECK(published.status==200);
    CHECK(o.fetch(json::parse(published.body)).get("author").get("key").string()==owner);
    o.now+=60000;o.policy("dashboard=off");CHECK(o.call("POST","job-publish",object({{"job",document(330)}}),ot,nullptr,"x-coop-token").status==403);
    o.policy("dashboard=owner");CHECK(o.call("POST","job-publish",object({{"job",document(330)}}),ot,nullptr,"x-coop-token").status==200);
}
// Points matches: the winner is worked out from what everyone of one start scored, whoever reports first; not by time, not alone,
// not in a draw, not with more points than the time gives; and it is all there after a restart.
static void ladders(){
    const auto doc=[](int teams){return json::parse(R"({"format":4,"name":"Hill","start":{"at":[0,0,0],"countdown":false},"modes":["race"],"areas":[{"id":"z1","circle":{"at":[20,0,0],"radius":10},"capture":true}],"checkpoints":[{"id":"c1","at":[40,0,0]}],"stages":[{"id":"s1","objectives":[{"points":{"to":100,"seconds":300,"teams":)"+std::to_string(teams)+"}}]}]}");};
    auto run=[](Server& s,const Value& run,const std::string& tok,const Value& published,int64_t points,int64_t side,int64_t ms=120000){
        const auto full=s.fetch(published);const auto job=j::parse(full.dump());CHECK(job.has_value());j::Track t;t.digest32=j::digest32(*job);t.claimedMs=uint64_t(ms);
        t.points.push_back({0,{0,0,0},false,false});t.points.push_back({200,{12,0,0},false,false});for(int64_t at=2000;at<=ms+200;at+=2000)t.points.push_back({uint64_t(at),{20,0,0},false,false});if(int64_t(t.points.back().ms)<ms+200)t.points.push_back({uint64_t(ms+200),{20,0,0},false,false});
        auto e=Value::array();e.push(object({{"seq",int64_t(2)},{"kind","points"},{"arg",points/2},{"ms",int64_t(1000)}}));e.push(object({{"seq",int64_t(3)},{"kind","points"},{"arg",points},{"ms",ms-1000}}));
        auto r=s.call("POST","job-run-result",object({{"run",run.get("run")},{"outcome","finished"},{"ms",ms},{"events",e},{"track",j::encodeTrack(t,job->start.at)},{"side",side}}),tok);return r;};
    auto ladder=[](Server& s,const Value& p){auto r=s.call("GET","job-board?id="+p.get("id").string()+"&digest="+p.get("digest").string());CHECK(r.status==200);const auto v=json::parse(r.body);CHECK(v.get("board").items().empty());return v.get("ladder");};
    auto row=[](const Value& l,const std::string& name)->Value{for(const auto& x:l.items())if(x.get("name").string()==name)return x;return Value();};
    {Server s;const auto a=s.token("ann"),b=s.token("bob");const auto p=s.publish(doc(0),a);
     auto match=[&](int64_t team,int64_t pa,int64_t pb){s.now+=600000;const auto ra=s.start(p,a,"race",team),rb=s.start(p,b,"race",team);s.now+=125000;const auto x=run(s,ra,a,p,pa,0),y=run(s,rb,b,p,pb,0);if(x.status!=200)std::puts(x.body.c_str());CHECK(x.status==200&&y.status==200);return json::parse(y.body);};
     match(5,40,100);auto l=ladder(s,p);CHECK(l.items().size()==2&&l.items()[0].get("wins").integer()==1&&l.items()[0].get("best").integer()==100&&l.items()[1].get("wins").integer()==0&&l.items()[1].get("played").integer()==1);
     const auto y=match(6,100,30);CHECK(y.get("place").integer()==2||y.get("place").integer()==1);match(7,100,20);match(8,50,50);l=ladder(s,p);   // the last a draw
     CHECK(l.items()[0].get("wins").integer()==2&&l.items()[0].get("played").integer()==4&&l.items()[1].get("wins").integer()==1);
     const auto c=s.token("cat");
     // Alone: played, not won. More than the time gives: refused, and not in it.
     s.now+=600000;{const auto r=s.start(p,c,"race",0);s.now+=125000;CHECK(run(s,r,c,p,100,0).status==200);}CHECK(ladder(s,p).items().size()==2);
     s.now+=600000;{const auto r=s.start(p,c,"race",9);s.now+=125000;CHECK(run(s,r,c,p,900,0).status==403);}CHECK(ladder(s,p).items().size()==2);
     const auto kept=s.jobs.snapshot();world::Jobs again;CHECK(again.restore(kept)==0&&again.snapshot().dump()==kept.dump());
     auto old=kept;old.erase("matches");Jobs before;CHECK(before.restore(old)==0);
     const auto list=json::parse(s.call("GET","jobs").body).get("jobs").items();CHECK(list.size()==1&&list[0].get("ladder").items().size()==2);}
    // Two sides: the side wins, not only its best.
    {Server s;std::vector<std::string> t;for(int i=0;i<4;++i)t.push_back(s.token("p"+std::to_string(i)));const auto p=s.publish(doc(2),t[0]);s.now+=600000;std::vector<Value> r;for(auto& x:t)r.push_back(s.start(p,x,"race",5));s.now+=125000;
     const int64_t pts[]={60,90,55,10};for(int i=3;i>=0;--i)CHECK(run(s,r[size_t(i)],t[size_t(i)],p,pts[i],i%2).status==200);
     int won=0,lost=0;const auto table=ladder(s,p);for(const auto& x:table.items()){won+=x.get("wins").integer()==1&&(x.get("best").integer()==60||x.get("best").integer()==55);lost+=x.get("wins").integer()==0;}CHECK(won==2&&lost==2);}
    // The sides of the server against each other: that is the own work of every one of them.
    {Server s;const auto a=s.token("ann"),b=s.token("bob");s.policy("open_play=on");const std::pair<const std::string*,const char*> who[]={{&a,"drowned"},{&b,"bridges"}};for(auto& [tok,side]:who)CHECK(s.call("POST","job-faction",object({{"faction",side}}),*tok).status==200);
     auto text=doc(3).dump();for(auto& [from,to]:{std::pair<std::string,std::string>{"\"teams\":3","\"teams\":3,\"factions\":true"},{"\"format\":4","\"format\":8"}})text.replace(text.find(from),from.size(),to);const auto own=json::parse(text);const auto p=s.publish(own,a);s.now+=600000;const auto ra=s.start(p,a,"race",5),rb=s.start(p,b,"race",5);s.now+=125000;
     CHECK(run(s,ra,a,p,100,2).status==200&&run(s,rb,b,p,40,0).status==200);
     const auto standing=[&](const std::string& tok){return json::parse(s.call("GET","jobs",Value(),tok).body).get("porters").get("me").get("side").get("standing").integer();};
     CHECK(standing(a)==factions::Own*(factions::Job+factions::Win)&&standing(b)==factions::Own*factions::Job);
     // On the timetable it is a world event, played as the match it is: seeing it through counts.
     CHECK(json::parse(s.call("GET","jobs",Value(),a).body).get("event").isNull());s.policy("job_events=20");s.now=(s.now/1200000+2)*1200000-10000;
     auto e=json::parse(s.call("GET","jobs",Value(),a).body).get("event");CHECK(e.get("mode").string()=="race"&&e.get("in").integer()==10&&e.get("id").string()==p.get("id").string());
     const auto t=s.token("ann");const auto was=standing(t);const auto again=s.start(p,t,"race",6);s.now+=125000;CHECK(run(s,again,t,p,100,2).status==200&&standing(t)>=was+factions::Event);}
    // What gives points besides: crystals as often as they come back, the crates of the others, knock-outs; and never more than that.
    {const auto rush=json::parse(R"({"format":6,"name":"Rush","start":{"at":[0,0,0],"countdown":false},"modes":["race"],"objects":[{"id":"o1","asset":"pick:crystal","at":[20,0,0],"worth":100,"back":30}],"stages":[{"id":"s1","objectives":[{"points":{"to":300,"seconds":300,"teams":0}}]}]})"),
        steal=json::parse(R"({"format":6,"name":"Steal","start":{"at":[0,0,0],"countdown":false},"modes":["race"],"areas":[{"id":"b1","circle":{"at":[-60,0,0],"radius":9},"side":1},{"id":"b2","circle":{"at":[60,0,0],"radius":9},"side":2}],"stages":[{"id":"s1","objectives":[{"points":{"to":100,"teams":2,"back":5,"crate":50}}]}]})");
     // Free while they are caught; and whoever beats the enemies there.
     const auto tag=json::parse(R"({"format":7,"name":"Tag","start":{"at":[0,0,0],"countdown":false},"modes":["race"],"stages":[{"id":"s1","objectives":[{"points":{"to":300,"seconds":300,"catch":"tag","lead":5}}]}]})"),
        foes=json::parse(R"({"format":4,"name":"Foes","start":{"at":[0,0,0],"countdown":false},"modes":["race"],"checkpoints":[{"id":"c1","at":[40,0,0]}],"triggers":[{"id":"t1","when":{"after":5},"do":[{"spawn":{"kind":"soldier","count":2,"at":[10,0,5]}}]},{"id":"t2","when":{"after":9},"do":[{"spawn":{"kind":"mule","count":2,"at":[10,0,5]}}]}],"stages":[{"id":"s1","objectives":[{"points":{"to":100,"seconds":300}}]}]})");
     for(const auto* d:{&rush,&steal,&tag,&foes}){Server s;s.policy("job_actions=boss");const auto a=s.token("ann"),b=s.token("bob");const auto p=s.publish(*d,a);const int64_t fits=d==&rush?500:d==&steal?2050:d==&tag?128:60,most=d==&rush?300:d==&steal?100:d==&tag?120:60;
        s.now+=600000;{const auto ra=s.start(p,a,"race",5),rb=s.start(p,b,"race",5);s.now+=125000;const auto x=run(s,ra,a,p,most,0),y=run(s,rb,b,p,50,1);if(x.status!=200)std::puts(x.body.c_str());CHECK(x.status==200&&y.status==200);}CHECK(ladder(s,p).items().size()==2);
        s.now+=600000;{const auto r=s.start(p,a,"race",6);s.now+=125000;CHECK(run(s,r,a,p,fits+200,0).status==403);}}}
    (void)row;
}
// Runs under way that take others: listed by convoy with how long and how many, gone soon after nobody says so any more.
static void underWay(){
    Server s;const int64_t t=int64_t(std::time(nullptr));auto list=[&]{return json::parse(s.jobs.listing(s.w.policy()).dump()).get("running");};
    s.jobs.ask(1,"Ann",9,2,t);s.jobs.ask(5,"Di",9,2,t);s.jobs.running(1,"Ann",9,2,77,t-60);CHECK(list().isNull());s.policy("open_play=on");CHECK(list().items().empty()&&json::parse(s.jobs.listing(s.w.policy()).dump()).get("asking").items().size()==1);   // an old one; and Ann asks no more
    s.jobs.running(1,"Ann",9,2,77,t-20);s.jobs.running(1,"Ann",9,2,77,t-10);s.jobs.running(2,"Bob",9,2,77,t-5);s.jobs.running(3,"Cy",9,1,78,t);
    const auto v=list().items();CHECK(v.size()==2&&v[0].get("team").integer()==77&&v[0].get("digest").integer()==9&&v[0].get("name").string()=="Ann"&&v[0].get("mode").string()=="race"&&v[0].get("players").integer()==2&&v[0].get("since").integer()>=20&&v[0].get("since").integer()<=22&&v[1].get("mode").string()=="coop");
    // Whoever is through is not counted any more, and with the last one the run is off the list at once.
    s.jobs.ranOut(1,9,78);s.jobs.ranOut(1,8,77);s.jobs.ranOut(6,9,77);CHECK(list().items().size()==2&&list().items()[0].get("players").integer()==2);
    s.jobs.ranOut(1,9,77);CHECK(list().items().size()==2&&list().items()[0].get("players").integer()==1);s.jobs.ranOut(2,9,77);CHECK(list().items().size()==1&&list().items()[0].get("team").integer()==78);
}
// The rule job_events: the server invites everyone by itself, one job after another, and never over a player's own wish.
static void serverEvents(){
    Server s("friends");for(auto r:{"jobs=everyone","open_play=on","job_events=20"})s.policy(r);
    auto one=document(),two=document();one.set("name","First");two.set("name","Second");const auto tok=s.token("Ann");s.publish(one,tok);s.now+=61000;s.publish(two,tok);
    int64_t t=int64_t(std::time(nullptr))-20000;auto run=[&](size_t players,int64_t seconds){std::string said;for(int64_t e=t+seconds;t<e;t+=5)if(const auto n=s.jobs.event(s.w.policy(),players,t);!n.empty())said+=n+";";return said;};
    CHECK(run(1,3600).empty());                                     // nobody to play with
    CHECK(run(2,175).empty()&&run(1,5).empty()&&run(2,175).empty());   // the second one is still on the way in; and then he left and came again
    const auto first=run(2,90);CHECK(first=="First;"||first=="Second;");
    CHECK(run(2,1100).empty());const auto second=run(2,200);CHECK(second==(first=="First;"?"Second;":"First;"));   // twenty minutes on, the other one
    CHECK(run(2,1000).empty());s.jobs.ask(7,"Bob",1,2,t);for(int i=0;i<40;++i){CHECK(run(2,5).empty());s.jobs.ask(7,"Bob",1,2,t);}      // Bob asks: the server waits
    CHECK(run(2,300)==first);
    // What a game reads: the invitation is new for as long as it stands, and is marked as the server's.
    t=int64_t(std::time(nullptr))-3;Server u("friends");for(auto r:{"jobs=everyone","open_play=on","job_events=20"})u.policy(r);u.publish(one,u.token("Ann"));
    u.jobs.event(u.w.policy(),2,t-400);CHECK(u.jobs.event(u.w.policy(),2,t-30)=="First");u.jobs.event(u.w.policy(),2,t);
    const auto rows=json::parse(u.jobs.listing(u.w.policy()).dump()).get("asking").items();
    CHECK(rows.size()==1&&rows[0].get("name").string()=="OpenStrand"&&rows[0].get("event").boolean()&&rows[0].get("ago").integer()<10&&rows[0].get("mode").string()==json::parse(one.dump()).get("modes").items()[0].string());
    u.policy("job_events=0");u.jobs.event(u.w.policy(),2,t+5);CHECK(json::parse(u.jobs.listing(u.w.policy()).dump()).get("asking").items().empty());
    for(auto bad:{"job_events=121","job_events=yes"}){bool refused=false;try{s.policy(bad);}catch(const std::exception&){refused=true;}CHECK(refused);}
}
// World events: with a job on the list that grows with the players, a timetable instead of the asking; signing up, the order in which those begin it, the points for seeing it through.
static void worldEvents(){
    Server s;for(auto r:{"jobs=everyone","open_play=on","job_events=20"})s.policy(r);s.now=(s.now/1200000+5)*1200000+600000;auto a=s.token("ann"),c=s.token("cid");auto plain=document();plain.set("name","Plain");s.publish(plain,a);
    const auto read=[&](const std::string& tok){auto r=s.call("GET","jobs",Value(),tok);CHECK(r.status==200);return json::parse(r.body);};CHECK(read(a).get("event").isNull());
    const auto grows=[&](const char* name){auto d=document(320);d.set("name",name);d.set("format",int64_t(8));auto t=json::parse(R"([{"id":"t9","when":{"enter":"z1"},"who":"first","once":true,"do":[{"spawn":{"kind":"mule","count":2,"at":[60,0,0],"options":{"crowd":50}}}]}])");
        auto areas=json::parse(R"([{"id":"z1","circle":{"at":[0,0,0],"radius":20}}])");d.set("areas",areas);d.set("triggers",t);d.set("modes",json::parse(R"(["coop"])"));return d;};
    const auto one=s.publish(grows("Storm"),c);   // ten minutes to go
    auto e=read(a).get("event");CHECK(e.get("name").string()=="Storm"&&e.get("id").string()==one.get("id").string()&&e.get("in").integer()==600&&e.get("every").integer()==1200&&e.get("signed").integer()==0&&!e.get("me").boolean());
    for(int i=0;i<900;++i)CHECK(s.jobs.event(s.w.policy(),9,s.now/1000+i*5).empty());
    const int64_t start=e.get("start").integer();CHECK(start%1200==0);
    const auto p=s.w.policy();CHECK(s.jobs.signUp(p,start,7,"Ann",true,s.now/1000)&&s.jobs.signUp(p,start,9,"Bob",true,s.now/1000)&&s.jobs.signUp(p,start,7,"Anna",true,s.now/1000)&&!s.jobs.signUp(p,start+1,7,"Ann",true,s.now/1000)&&!s.jobs.signUp(p,start+2400,7,"Ann",true,s.now/1000)&&!s.jobs.signUp(p,start-1200,7,"Ann",true,s.now/1000));
    e=s.jobs.worldEvent(p,9,s.now/1000);CHECK(e.get("signed").integer()==2&&e.get("me").boolean()&&e.get("who").items()[0].get("name").string()=="Anna"&&e.get("who").items()[1].get("id").string()=="9");
    CHECK(s.jobs.signUp(p,start,7,"Ann",false,s.now/1000)&&s.jobs.worldEvent(p,7,s.now/1000).get("signed").integer()==1&&!s.jobs.worldEvent(p,7,s.now/1000).get("me").boolean());
    CHECK(s.call("POST","job-event",object({{"start",start},{"on",true}}),c).status==403);s.w.apiNoticeToken("cid",s.now/1000,"",77);
    CHECK(s.call("POST","job-event",object({{"start",start},{"on",true}}),c).status==200&&read(c).get("event").get("me").boolean()&&s.call("POST","job-event",object({{"start",start+5},{"on",true}}),c).status==404&&s.call("POST","job-event",object({{"start",start},{"on",true}}),"").status==403);
    // It is told until a minute after it began; then the next. A run begun in time counts, once; one begun much later does not.
    s.now=start*1000+59000;CHECK(s.jobs.worldEvent(p,0,s.now/1000).get("in").integer()==-59);s.now+=2000;CHECK(s.jobs.worldEvent(p,0,s.now/1000).get("in").integer()==1200-61);
    s.now=start*1000-10000;c=s.token("cid");const auto doc=s.fetch(one);const auto way=track(doc);
    const auto events=[&]{return read(c).get("porters").get("me").get("deeds").get("events").integer();};
    for(int i=0;i<2;++i){auto run=s.start(one,c,"coop",50+i);s.now+=way.last;const auto r=s.end(run,c,way.text,way.ms);if(r.status!=200)std::fprintf(stderr,"jobs oracle: event %d %s\n",r.status,r.body.c_str());CHECK(r.status==200&&events()==1);s.now=start*1000+30000;}
    s.now=(start+2300)*1000;c=s.token("cid");auto run=s.start(one,c,"coop",60);s.now+=way.last;CHECK(s.end(run,c,way.text,way.ms).status==200&&events()==1);
    // Each in turn, and one taken back makes room for another. Only a run of the one that was due counts.
    const auto two=s.publish(grows("Tide"),c);
    {   const int64_t next=start+2400;s.now=next*1000-20000;c=s.token("cid");const bool first=s.jobs.worldEvent(p,0,s.now/1000).get("id").string()==one.get("id").string();
        const auto go=[&](const Value& pub,int64_t team){const auto w=track(s.fetch(pub));auto r=s.start(pub,c,"coop",team);s.now+=w.last;CHECK(s.end(r,c,w.text,w.ms).status==200);return events();};
        const auto was=events();CHECK(go(first?two:one,61)==was);s.now=next*1000+60000;CHECK(go(first?one:two,62)==was+1);}
    std::set<std::string> seen;for(int i=4;i<=5;++i)seen.insert(s.jobs.worldEvent(p,0,start+1200*i-60).get("name").string());CHECK(seen.size()==2);
    const auto before=s.jobs.worldEvent(p,0,s.now/1000).get("id").string();CHECK(s.call("POST","job-remove",object({{"id",Value(before)}}),c).status==200);CHECK(s.jobs.worldEvent(p,0,s.now/1000).get("id").string()==(before==one.get("id").string()?two:one).get("id").string());
    a=s.token("ann");s.policy("job_events=0");CHECK(read(a).get("event").isNull());
}
// Sides: chosen at once, changed after a while; work counts double for the side whose kind it is, only from when he is on it; jobs for one side only, and those that open after another.
static void sides(){
    CHECK(factions::index("mules")==1&&factions::index("")==-1&&std::string(factions::rankName(0,99))=="Recruit"&&std::string(factions::rankName(0,100))=="Carrier"&&factions::next(2,2500)==6000&&factions::next(2,6000)==0);
    Server s;auto a=s.token("ann"),b=s.token("bob");const auto join=[&](const std::string& tok,const char* who){return s.call("POST","job-faction",object({{"faction",who}}),tok);};
    CHECK(join(b,"bridges").status==404);s.policy("open_play=on");
    const auto me=[&](const std::string& tok){auto r=s.call("GET","jobs",Value(),tok);CHECK(r.status==200);return json::parse(r.body).get("porters").get("me").get("side");};
    const auto row=[&](const Value& pub,const std::string& tok){const auto list=json::parse(s.call("GET","jobs",Value(),tok).body);for(const auto& j:list.get("jobs").items())if(j.get("id").string()==pub.get("id").string())return j;return Value();};
    const auto run=[&](const Value& pub,const std::string& tok){const auto doc=s.fetch(pub);const auto way=track(doc);auto r=s.start(pub,tok);s.now+=way.last;CHECK(s.end(r,tok,way.text,way.ms).status==200);};
    const auto first=s.publish(document(),a);run(first,b);CHECK(join(b,"pirates").status==400&&join("","mules").status==403);
    // What he did before he joined is nobody's.
    s.now+=1000;auto r=join(b,"bridges");CHECK(r.status==200&&json::parse(r.body).get("faction").string()=="bridges"&&me(b).get("standing").integer()==0);
    auto d=document(320);d.set("name","Second");s.now+=60000;const auto second=s.publish(d,a);run(second,b);CHECK(me(b).get("standing").integer()==factions::Job*factions::Own&&me(b).get("change_in").integer()>0);   // a race: their own kind of work
    const auto week=json::parse(s.call("GET","jobs",Value(),b).body).get("week").get("sides").items();CHECK(week.size()==3&&week[0].get("id").string()=="bridges"&&week[0].get("points").integer()==20&&week[0].get("players").integer()==1&&week[1].get("points").integer()==0);
    // Another side only after a while; what he did for the first stays his, and comes back with him.
    CHECK(join(b,"mules").status==403&&join(b,"none").status==403&&join(b,"bridges").status==200);s.now+=factions::ChangeSeconds*1000+1000;a=s.token("ann");b=s.token("bob");
    CHECK(join(b,"mules").status==200&&me(b).get("standing").integer()==0&&me(b).get("earned").items()[0].integer()==20);
    d=document(340);d.set("name","Third");const auto third=s.publish(d,a);run(third,b);CHECK(me(b).get("standing").integer()==factions::Job&&me(b).get("earned").items()[0].integer()==20);   // not a MULE's own work
    // For one side only: its maker and that side may, others are told why; alone it is refused, with others it is not.
    d=document(360);d.set("name","For the tar");d.set("format",int64_t(8));d.set("faction","drowned");s.now+=60000;const auto tar=s.publish(d,a);CHECK(row(tar,b).get("locked").string()=="faction"&&row(tar,b).get("faction").string()=="drowned"&&!row(tar,a).has("locked")&&!row(tar,"").has("locked"));
    const auto begin=[&](const Value& pub,const std::string& tok){auto v=pub;v.set("mode","race");v.set("team",0);return s.call("POST","job-run-start",v,tok).status;};CHECK(begin(tar,b)==403&&begin(tar,a)==200);
    // Taken along to it by somebody it is open to: it counts for him when they finish it too. A team of his own opens nothing.
    {   const auto led=[&](int64_t team,bool both){const auto way=track(s.fetch(tar));s.now+=JobStartEveryMs;auto rb=s.start(tar,b,"race",team);Value ra;if(both)ra=s.start(tar,a,"race",team);s.now+=way.last;
            CHECK(s.end(rb,b,way.text,way.ms).status==200);const auto alone=me(b).get("standing").integer();if(both)CHECK(s.end(ra,a,way.text,way.ms).status==200);return std::make_pair(alone,me(b).get("standing").integer());};
        const auto was=me(b).get("standing").integer();const auto own=led(70,false);CHECK(own.first==was&&own.second==was);
        const auto with=led(71,true);CHECK(with.first==was&&with.second==was+factions::Job);}
    // After another: open once that one is done, whenever that was; one that is gone holds nobody up.
    d=document(380);d.set("name","Next");d.set("format",int64_t(8));d.set("after",third.get("id").string());s.now+=60000;const auto next=s.publish(d,a);auto c=s.token("cid");
    CHECK(row(next,c).get("locked").string()=="after"&&row(next,c).get("after_name").string()=="Third"&&!row(next,b).has("locked")&&begin(next,c)==403&&begin(next,b)==200);
    run(third,c);CHECK(!row(next,c).has("locked")&&begin(next,c)==200);
    auto e=s.token("eve");CHECK(row(next,e).get("locked").string()=="after"&&s.call("POST","job-remove",object({{"id",third.get("id")}}),a).status==200&&!row(next,e).has("locked"));
    d.set("faction","pirates");s.now+=60000;CHECK(s.call("POST","job-publish",object({{"job",d}}),a).status==400);
    const auto saved=s.jobs.snapshot();world::Jobs again;CHECK(again.restore(saved)==0&&again.snapshot().get("careers").dump()==saved.get("careers").dump()&&saved.get("careers").dump().find("\"mules\"")!=std::string::npos);
}
// The land a side holds: where a job begins, what was done there within seven days, the side with the most; two with as much hold nothing.
static void heldLand(){
    CHECK(lands::at(200,91,-1619)==lands::index("farm")&&lands::at(100,1400,700)==lands::index("capital")&&lands::at(0,91,-1619)==-1&&lands::at(200,9000,9000)==-1&&lands::index("")==-1);
    CHECK(lands::holder({19,0,0})==-1&&lands::holder({20,0,0})==0&&lands::holder({30,40,0})==1&&lands::holder({40,40,0})==-1&&lands::holder({40,40,50})==2&&lands::holder({30,30,30})==-1);
    Server s;auto a=s.token("ann"),b=s.token("bob"),c=s.token("cid");s.policy("open_play=on");
    const auto join=[&](const std::string& tok,const char* who){CHECK(s.call("POST","job-faction",object({{"faction",who}}),tok).status==200);};join(b,"bridges");join(c,"mules");
    CHECK(json::parse(s.call("GET","jobs",Value(),"").body).get("week").get("lands").isArray());
    const auto held=[&]{return s.jobs.week(s.w.policy(),"",s.now/1000).get("lands");};
    const auto publish=[&](int metres,const char* name,int64_t region){auto d=document(metres);d.set("name",name);auto start=d.get("start");start.set("region",region);d.set("start",start);s.now+=60000;return s.publish(d,a);};
    const auto run=[&](const Value& pub,const std::string& tok){const auto doc=s.fetch(pub);const auto way=track(doc);auto r=s.start(pub,tok);s.now+=way.last;CHECK(s.end(r,tok,way.text,way.ms).status==200);};
    CHECK(held().items().empty());const auto one=publish(320,"One",200),two=publish(340,"Two",200),three=publish(360,"Three",0);
    run(three,b);CHECK(held().items().empty());                                       // nobody knows where
    run(one,b);auto l=held();CHECK(l.items().size()==1&&l.items()[0].get("id").string()=="weather"&&l.items()[0].get("side").string()=="bridges"&&l.items()[0].get("points").integer()==factions::Job*factions::Own);
    run(one,c);run(two,c);CHECK(held().items().empty());                               // as much as the others: nobody's
    run(two,b);CHECK(held().items().size()==1&&held().items()[0].get("points").integer()==40);
    s.now+=lands::Days*86400000ll-600000;CHECK(held().items().size()==1);s.now+=1200000;CHECK(held().items().empty());
}
// Crews: founded by a name, joined at once or after asking, or along with whoever belongs to it; led by one; what its members did since they joined.
static void crews(){
    Server s;auto a=s.token("ann"),b=s.token("bob"),c=s.token("cid");size_t n=11;for(auto who:{"ann","bob","cid"})s.w.apiNoticeToken(who,s.now/1000,"",n++);
    const auto ask=[&](const std::string& tok,const char* what,std::vector<std::pair<std::string,Value>> more={}){auto v=object({{"do",what}});for(auto& [k,x]:more)v.set(k,x);return s.call("POST","job-crew",v,tok);};
    const auto list=[&](const std::string& tok){return json::parse(s.call("GET","jobs",Value(),tok).body).get("crews");};const auto mine=[&](const std::string& tok){return list(tok).get("mine");};
    CHECK(ask(a,"make",{{"name","Ghost Riders"}}).status==404&&list(a).isNull());s.policy("open_play=on");
    CHECK(ask("","make",{{"name","Ghost Riders"}}).status==403&&ask(a,"make",{{"name","ab"}}).status==403&&ask(a,"dance").status==400&&ask(a,"leave").status==403&&mine(a).isNull());
    auto r=ask(a,"make",{{"name"," Ghost Riders "}});CHECK(r.status==200);auto m=json::parse(r.body).get("mine");const Value id=m.get("id");
    CHECK(m.get("name").string()=="Ghost Riders"&&m.get("mark").string()=="GR"&&m.get("leads").boolean()&&m.get("open").boolean()&&m.get("players").integer()==1&&m.get("lead").string()=="11");
    CHECK(ask(a,"make",{{"name","Another"}}).status==403&&ask(b,"make",{{"name","ghost riders"}}).status==403);
    // A mark is taken once; a single word gives its first three letters.
    CHECK(ask(b,"make",{{"name","Green Rabbits"}}).status==200&&mine(b).get("mark").string()=="GR2"&&ask(b,"leave").status==200&&mine(b).isNull()&&list(b).get("rows").items().size()==1);
    s.now+=61000;CHECK(ask(b,"make",{{"name","Wolves"}}).status==200&&mine(b).get("mark").string()=="WLV"&&ask(b,"leave").status==200&&ask(b,"make",{{"name","Again"}}).status==429);
    // An open one is joined at once, a closed one has to be asked; only who leads it answers, and only they are told who asks.
    CHECK(ask(b,"join",{{"id",id}}).status==200&&mine(b).get("members").items().size()==2&&!mine(b).get("leads").boolean()&&ask(b,"closed").status==403&&ask(a,"closed").status==200&&!mine(b).get("open").boolean());
    CHECK(ask(c,"join",{{"id",id}}).status==200&&mine(c).isNull()&&list(c).get("rows").items()[0].get("asked").boolean()&&mine(a).get("asks").items().size()==1&&mine(b).get("asks").items().empty()&&ask(b,"take",{{"who","13"}}).status==403);
    CHECK(ask(a,"refuse",{{"who","13"}}).status==200&&mine(a).get("asks").items().empty()&&ask(a,"take",{{"who","13"}}).status==403);
    CHECK(ask(c,"join",{{"id",id}}).status==200&&ask(a,"take",{{"who","13"}}).status==200&&mine(c).get("members").items().size()==3);
    // Sent away; asked along by any member he walks in, also into a closed one.
    CHECK(ask(b,"out",{{"who","13"}}).status==403&&ask(a,"out",{{"who","11"}}).status==403&&ask(a,"out",{{"who","13"}}).status==200&&mine(c).isNull());
    CHECK(ask(b,"invite",{{"who","12"}}).status==403&&ask(b,"invite",{{"who","13"}}).status==200&&list(c).get("invites").items().size()==1&&list(c).get("invites").items()[0].get("by").isString()&&list(a).get("invites").items().empty());
    CHECK(ask(c,"no",{{"id",id}}).status==200&&list(c).get("invites").items().empty()&&ask(c,"no",{{"id",id}}).status==403&&ask(b,"invite",{{"who","13"}}).status==200);
    CHECK(ask(c,"join",{{"id",id}}).status==200&&mine(c).get("players").integer()==3&&list(c).get("invites").items().empty());
    // What they do from now on is the crew's, what they did before is not.
    const auto run=[&](const Value& pub,const std::string& tok){const auto doc=s.fetch(pub);const auto way=track(doc);auto q=s.start(pub,tok);s.now+=way.last;CHECK(s.end(q,tok,way.text,way.ms).status==200);};
    CHECK(ask(c,"leave").status==200);s.now+=1000;const auto first=s.publish(document(),a);run(first,c);s.now+=1000;CHECK(ask(a,"open").status==200&&ask(c,"join",{{"id",id}}).status==200&&mine(a).get("points").integer()==0);
    s.now+=1000;run(first,b);m=mine(a);CHECK(m.get("points").integer()==10&&m.get("place").integer()==1&&list("").get("rows").items()[0].get("points").integer()==10);
    size_t tens=0;for(auto& x:m.get("members").items())tens+=x.get("points").integer()==10&&x.get("id").string()=="12";CHECK(tens==1);
    const auto saved=s.jobs.snapshot();world::Jobs again;CHECK(again.restore(saved)==0&&again.snapshot().get("crews").dump()==saved.get("crews").dump());
    // Who led it leaves: the one who has been in it longest leads now. The last one takes it away with them; so does the owner of the server, nobody else.
    CHECK(ask(a,"leave").status==200&&mine(b).get("leads").boolean()&&mine(c).get("lead").string()=="12"&&ask(c,"away",{{"id",id}}).status==400);
    CHECK(ask(b,"leave").status==200&&mine(c).get("leads").boolean()&&ask(c,"leave").status==200&&list(c).get("rows").items().empty()&&ask(c,"join",{{"id",id}}).status==403);
    // A file somebody spoiled costs that crew, not the others.
    auto v=json::parse(R"({"next":1,"all":[{"id":3,"name":"One","mark":"ONE","leader":"x","members":[{"account":"ann","name":"Ann","since":5,"id":"11"}]},{"id":3,"name":"Two","mark":"TWO","members":[{"account":"bob","name":"Bob"}]},{"id":4,"name":"Three","mark":"THR","members":[]}]})");
    world::Crews k;CHECK(k.load(v)==2&&k.all().size()==1&&k.of("ann")->leader=="ann"&&k.make("bob",12,"Bob","Four Five",9).empty()&&k.of("bob")->id==4&&k.of("bob")->mark=="FF");
    {world::Crews c;const auto mark=[&](const char* who,const char* name){return c.make(who,1,who,name,9).empty()?c.of(who)->mark:std::string("none");};   // no word of its own by chance
     CHECK(mark("a","Nightowls")=="NGH"&&mark("b","Kind King Kong")=="KND"&&mark("c","Silent Storm")=="SLN"&&mark("d","Aeio")=="AEI"&&mark("f","Assassins")=="A"&&mark("e","\xe3\x82\xa2\xe3\x82\xa4\xe3\x82\xa6\xe3\x82\xa8")=="\xe3\x82\xa2\xe3\x82\xa4\xe3\x82\xa6");}
}
int main(){
    worldEvents();serverEvents();underWay();
    ladders();
    for(auto part:{crews,sides,heldLand,publishAndRead,trials,buildRooms,bestRun,jobOfTheDay,weekOfPorters,portersForGood,goalOfTheWeek,readyWorld,tokensAndPolicy,dashboardEditor,runsAndReferee,relayReferee,penalties,skyRace,delayedFinish,freeRoundedStart,limitsAndVersions,
                   storageBounds,namesAndConvoys,convoyClaims,convoyRelay,activeRuns,removalAndRoom,documentBytes,storyRuns,hostileRuns,hostileScores})
        try{part();}catch(const std::exception& e){std::fprintf(stderr,"jobs oracle: exception %s\n",e.what());++failures;}
    if(failures)std::fprintf(stderr,"jobs oracle: %u failures\n",failures);else std::puts("jobs: storage, versions, tokens, policy, runs, clocks, relay, boards, limits and persistence passed");return failures?1:0;}
