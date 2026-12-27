// The places that stay (places.h): made of a Strandbox draft, kept for good, changed only by whoever made them, with land between them.
#include "../mod/forceart.h"
#include "places.h"
#include "ready_world.h"
#include "api.h"
#include "front.h"
#include "identity.h"
#include "jobs.h"
#include "../common/test_support.h"
#include "../mod/places.h"
#include <cctype>
#include <cstdio>
using namespace world;
using json::Value;
namespace pl=mod::places;
static unsigned counter=0;
struct Server {
    World w;Jobs jobs;Places places;Front front;int64_t now=1800000000000;
    explicit Server(const char* preset="friends"):w([]{return "pass"+std::to_string(++counter);}),front(w,"secret"){
        w.setPolicy(presetPolicy(preset));policy("ready_world=off");const auto tok=[](const Request& r){const auto t=r.headers.find("x-coop-job-token");return t==r.headers.end()?std::string():t->second;};
        front.jobs=[this,tok](const Request& r,const std::string& call,const std::string& q,const std::string& signer,int64_t){return jobs.api(w,r.method,call,q,r.body,signer,tok(r),"",now);};
        front.places=[this,tok](const Request& r,const std::string& call,const std::string& q,const std::string& signer,int64_t){return places.api(w,r.method,call,q,r.body,signer,tok(r),now,{},[this](const std::string& who){return jobs.crewOf(who);});};}
    void policy(const char* s){auto p=w.policy();setPolicy(p,s);w.setPolicy(p);}
    Reply call(const char* method,const std::string& name,const Value& body=Value(),const std::string& token="",const identity::Keys* k=nullptr){
        Request r;r.method=method;r.target="/secret/coop/"+name;r.body=body.isNull()?"":body.dump();r.headers["host"]="localhost";if(!token.empty())r.headers["x-coop-job-token"]=token;
        if(k)for(const auto& h:identity::signRequest(*k,method,r.target,w.serverId(),r.body,now/1000,identity::newNonce())){auto n=h.first;for(auto& c:n)c=char(std::tolower(static_cast<unsigned char>(c)));r.headers[n]=h.second;}
        return front.handle(r,now/1000);}
    std::string token(const std::string& who,const identity::Keys* k=nullptr){auto b=Value::object();b.set("player",who);b.set("publish",true);auto r=call("POST","job-token",b,"",k);CHECK(r.status==200);return json::parse(r.body).get("token").string();}
    Reply put(const Value& job,const std::string& tok,const std::string& id="",bool hub=false){auto b=Value::object();b.set("job",job);if(!id.empty())b.set("id",id);if(hub)b.set("hub",true);now+=PlaceEveryMs;return call("POST","place-put",b,tok);}
    Value list(const std::string& tok=""){auto r=call("GET","places",Value(),tok);CHECK(r.status==200);return json::parse(r.body);}
};
static Value draft(double x,double z,const char* name="My home",const char* more=""){
    char at[160];std::snprintf(at,sizeof at,"\"at\":[%.0f,10,%.0f]",x,z);const std::string a=at;
    return json::parse(R"({"format":5,"name":")"+std::string(name)+R"(","start":{)"+a+R"(,"radius":10},"stages":[{"id":"s1","objectives":[]}],"objects":[{"id":"o1","asset":"scenery:mnmd_tent_p025",)"+a+R"(,"yaw":90},{"id":"o2","asset":"sign",)"+a+
        R"(,"text":"Come in"})"+more+"]}");}
static std::string at(double x,double z){char b[96];std::snprintf(b,sizeof b,"\"at\":[%.0f,10,%.0f]",x,z);return b;}
static void whatStays(){
    std::string why;auto m=pl::read(draft(0,0,"My home",(",{\"id\":\"o3\",\"asset\":\"mule\",\"count\":3,"+at(20,0)+"}").c_str()).dump(),pl::HomeMetres,&why);
    CHECK(m&&m->left==1&&m->job.objects.size()==2&&m->job.triggers.empty()&&m->job.name=="My home");
    CHECK(!pl::read(draft(0,0,"Far",(",{\"id\":\"o3\",\"asset\":\"sign\",\"text\":\"x\","+at(61,0)+"}").c_str()).dump(),pl::HomeMetres,&why)&&why.find("60 m")!=std::string::npos);
    CHECK(pl::read(draft(0,0,"Far",(",{\"id\":\"o3\",\"asset\":\"sign\",\"text\":\"x\","+at(61,0)+"}").c_str()).dump(),pl::HubMetres).has_value());
    // Somebody may walk about there, or on a route that lies in it; after nobody, and on no route that leads out of it.
    std::optional<pl::Made> h;const auto someone=[&](const char* walks){return std::string(",{\"id\":\"p9\",\"asset\":\"person:porter\",\"walks\":")+walks+","+at(5,5)+"}";};
    h=pl::read(draft(0,0,"My home",someone("{\"as\":\"about\",\"within\":8}").c_str()).dump(),pl::HomeMetres,&why);CHECK(h&&h->job.objects.back().walks.as=="about");
    h=pl::read(draft(0,0,"My home",someone("{\"as\":\"along\"}").c_str()).dump(),pl::HomeMetres,&why);CHECK(h&&!h->job.objects.back().walks.any());
    for(const bool out:{false,true}){auto d=draft(0,0,"My home",someone("{\"as\":\"route\",\"path\":\"r1\"}").c_str());mod::jobs::Path r;auto l=Value::array(),v=Value::object();v.set("id","r1");v.set("mode","pingpong");
        mod::route::Route way;way.name="Path";way.points={{5,10,5},{out?90.:20.,10,5}};v.set("points",mod::route::encode(way));l.push(v);d.set("paths",l);h=pl::read(d.dump(),pl::HomeMetres,&why);
        CHECK(h&&h->job.objects.back().walks.any()==!out&&h->job.paths.size()==(out?0u:1u));if(h&&!out){const auto all=pl::together({{"p7",&h->job}});CHECK(all.paths.size()==1&&all.objects.back().walks.path=="p7/r1"&&all.paths[0].id=="p7/r1");}}
    const auto empty=json::parse(R"({"format":5,"name":"Bare","start":{"at":[0,0,0]},"stages":[{"id":"s1","objectives":[]}],"objects":[]})");CHECK(!pl::read(empty.dump(),60,&why)&&why.find("nothing in it")!=std::string::npos);
    CHECK(!pl::read("{}",60,&why)&&!why.empty());
    std::string many;for(unsigned i=0;i<pl::ThingsMost;++i)many+=",{\"id\":\"x"+std::to_string(i)+"\",\"asset\":\"scenery:mnmd_tent_p025\","+at(5,5)+"}";
    CHECK(!pl::read(draft(0,0,"Full",many.c_str()).dump(),60,&why)&&why.find("At most 300")!=std::string::npos);
    // It says the same once more, and what a job is told of moving is not in it.
    if(m){const auto twice=pl::read(mod::jobs::canonical(m->job),60);CHECK(twice&&mod::jobs::canonical(twice->job)==mod::jobs::canonical(m->job));
        const auto all=pl::together({{"p1",&m->job},{"p2",&m->job}});CHECK(all.objects.size()==4&&all.objects[0].id=="p1/o1"&&all.objects[3].id=="p2/o2");}
}
// A job on the same ground: the place makes way for whoever has it. Beside it, or far away, it stays.
static void ways(){
    const auto m=pl::read(draft(0,0,"The hub").dump(),pl::HomeMetres);CHECK(m.has_value());if(!m)return;const auto& home=m->job;const auto& first=home.objects.front().spawn.at;
    using namespace mod::jobs;const Point far{first.x+500,first.y,first.z},here{first.x+3,first.y,first.z},beside{first.x+60,first.y,first.z+60};
    const auto job=[&](const Point& at){Job j;j.start.at=at;j.start.radius=10;j.objects.clear();return j;};
    CHECK(pl::inTheWay(home,job(here))&&!pl::inTheWay(home,job(far))&&!pl::inTheWay(home,job(beside)));
    {auto j=job(here);j.start.anywhere=true;CHECK(!pl::inTheWay(home,j));}
    {auto j=job(far);Object o;o.id="o1";o.spawn.at=here;j.objects={o};CHECK(pl::inTheWay(home,j));j.objects[0].spawn.at=beside;CHECK(!pl::inTheWay(home,j));}
    {auto j=job(far);Checkpoint c;c.at=here;j.checkpoints={c};CHECK(pl::inTheWay(home,j));}
    {auto j=job(far);j.finish=Zone{here,10};CHECK(pl::inTheWay(home,j));}
    {auto j=job(far);j.line=Line{};j.line->decoded={far,here};CHECK(pl::inTheWay(home,j));}
    {auto j=job(far);Area a;a.id="z1";a.at={first.x+30,first.y,first.z};a.radius=400;j.areas={a};CHECK(!pl::inTheWay(home,j));   // wide, and only for a trigger
        j.areas[0].radius=30;j.areas[0].capture=true;CHECK(pl::inTheWay(home,j));j.areas[0].capture=false;j.areas[0].side=1;CHECK(pl::inTheWay(home,j));}
}
// Portals stay too: each leads to the other of its own place, and one alone to another place.
static void doors(){
    std::string why;const auto door=[&](const char* id,const char* to,double x){return std::string(",{\"id\":\"")+id+"\",\"asset\":\"portal\""+(*to?std::string(",\"to\":\"")+to+"\"":"")+","+at(x,5)+"}";};
    const auto m=pl::read(draft(0,0,"My home",(door("in","out",5)+door("out","in",20)+door("on","",30)).c_str()).dump(),pl::HomeMetres,&why);CHECK(m&&m->left==0&&m->job.objects.size()==5);if(!m)return;
    const auto all=pl::together({{"p1",&m->job},{"p2",&m->job}});const auto d=mod::forceart::placeDoors(all);
    CHECK(d.all.size()==7&&d.all.back().id==mod::forceart::Beyond&&d.all[0].id=="p1/in"&&d.all[0].to==1&&d.all[1].to==0&&d.all[2].to==6&&d.all[3].to==4&&d.all[4].to==3&&d.all[5].to==6&&d.tints[0]==d.tints[1]&&d.tints[2]==mod::forceart::PortalBeyond);
    const auto one=pl::read(draft(0,0,"One way",(door("in","out",5)+door("out","",20)).c_str()).dump(),pl::HomeMetres,&why);CHECK(one.has_value());if(one){const auto w=mod::forceart::placeDoors(one->job);CHECK(w.all.size()==3&&w.all[0].to==1&&w.all[1].to==-1);}   // where another one ends nobody goes in
    std::vector<pl::Listed> v;for(const char* id:{"h","b","a","far"}){pl::Listed p;p.id=id;p.region=200;v.push_back(p);}
    v[0].hub=true;v[3].region=100;const auto to=[&](const char* from,int64_t t,const std::function<bool(const std::string&)>& hidden={}){const auto* p=pl::beyond(v,from,200,t,hidden);return p?p->id:std::string();};
    CHECK(to("a",0)=="h"&&to("b",99)=="h"&&to("nobody",0).empty());
    CHECK(to("h",0)=="a"&&to("h",pl::BeyondMs-1)=="a"&&to("h",pl::BeyondMs)=="b"&&to("h",2*pl::BeyondMs)=="a"&&to("h",-5)=="a");   // the same for everybody for a while, and none on another map
    CHECK(to("h",0,[](const std::string& id){return id=="a";})=="b"&&to("h",0,[](const std::string&){return true;}).empty());
}
static void nearest(){
    std::vector<pl::Listed> v;for(int i=0;i<20;++i){pl::Listed p;p.id="p"+std::to_string(i);p.at={double(i)*100,0,0};v.push_back(p);}
    auto n=pl::near(v,{0,0,0},0,{});CHECK(n.size()==10&&n[0]->id=="p0"&&n[9]->id=="p9");
    n=pl::near(v,{0,0,0},0,{"p11"});CHECK(n.size()==11&&n.back()->id=="p11");                       // one that is shown stays a little longer
    for(auto& p:v)p.at.x=1;
    CHECK(pl::near(v,{0,0,0},0,{}).size()==pl::ShownMost);
    v[0].region=200;CHECK(pl::near(v,{0,0,0},100,{}).front()->id!="p0"&&pl::near(v,{0,0,0},200,{}).front()->id=="p0");
    CHECK(pl::free(0,0,60,140,0,60)&&!pl::free(0,0,60,139,0,60));
}
static void homes(){
    Server s;s.policy("homes=1");auto a=s.token("ann"),b=s.token("bob");
    auto r=s.put(draft(0,0),a);CHECK(r.status==200);auto one=json::parse(r.body);const auto id=one.get("id").string();CHECK(!id.empty()&&one.get("mine").boolean()&&one.get("version").integer()==1);
    CHECK(s.put(draft(1000,0),a).status==403);                                                    // one each here
    CHECK(s.put(draft(139,0),b).status==403&&s.put(draft(140,0,"Next door"),b).status==200);        // land between two
    auto all=s.list(b);CHECK(all.get("places").items().size()==2&&!all.get("places").items()[0].get("mine").boolean()&&all.get("places").items()[1].get("mine").boolean());
    {auto same=json::parse(s.call("GET","places?since="+std::to_string(all.get("serial").integer())).body);CHECK(same.get("same").boolean()&&same.get("places").isNull());}
    CHECK(s.put(draft(10,0,"Taken over"),b,id).status==403);                                      // another's stays as it is
    r=s.put(draft(-15,0,"Bigger"),a,id);CHECK(r.status==200&&json::parse(r.body).get("version").integer()==2);   // his own, moved a little: it is not in its own way
    auto got=s.call("GET","place?id="+id);CHECK(got.status==200&&json::parse(got.body).get("job").get("name").string()=="Bigger"&&json::parse(got.body).get("job").get("objects").items().size()==2);
    CHECK(s.call("GET","place?id=p99").status==404&&s.put(draft(5000,0),"").status==403);
    // A restart keeps them, with their numbers.
    Places kept;auto doc=json::parse(s.places.snapshot().dump());CHECK(kept.restore(doc)==0&&json::parse(kept.snapshot().dump()).dump()==doc.dump());
    auto items=doc.get("list").items();items[0].set("job","{}");auto l=Value::array();for(auto& i:items)l.push(i);doc.set("list",l);CHECK(kept.restore(doc)==1);
    auto gone=Value::object();gone.set("id",id);CHECK(s.call("POST","place-remove",gone,b).status==403&&s.call("POST","place-remove",gone,a).status==200&&s.call("GET","place?id="+id).status==404);
    CHECK(s.put(draft(1000,0,"A new one"),a).status==200&&s.list().get("places").items().size()==2);
    s.policy("homes=0");CHECK(s.call("GET","places").status==404&&s.put(draft(2000,0),a).status==404);
}
// The hub that comes with the server: it makes room for the owner's own, is theirs once they change it, stays down when they take it down, and goes with the rule.
static void hubThatComes(){
    using world::ReadyName;const auto hubOf=[](Server& s,const std::string& tok){const auto all=s.list(tok);Value h;for(auto& p:all.get("places").items())if(p.get("hub").boolean())h=p;return h;};
    {Server s;s.policy("open_play=on");auto k=identity::makeKeys();const auto owner=identity::account(k.pub);s.w.setOwner(owner);auto a=s.token("ann"),o=s.token(owner,&k);
     CHECK(hubOf(s,a).isNull());s.policy("ready_world=on");auto h=hubOf(s,a);CHECK(h.get("by").string()==ReadyName&&!h.has("may")&&hubOf(s,o).get("may").boolean());const auto id=h.get("id").string();
     auto doc=s.call("GET","place?id="+id,Value(),o);CHECK(doc.status==200);const auto job=json::parse(doc.body).get("job");
     CHECK(s.put(job,a,id).status==403&&s.put(job,a,"",true).status==403);
     s.policy("open_play=off");CHECK(hubOf(s,a).isNull());s.policy("open_play=on");CHECK(!hubOf(s,a).isNull());
     const auto saved=s.places.snapshot();CHECK(s.places.restore(saved)==0&&hubOf(s,a).get("version").integer()==1&&s.places.snapshot().dump()==saved.dump());
     CHECK(s.put(job,o,id).status==200&&hubOf(s,o).get("mine").boolean());s.policy("ready_world=off");CHECK(!hubOf(s,a).isNull());}   // theirs from then on
    {Server s;s.policy("open_play=on");s.policy("ready_world=on");s.w.setHostAccount("dan");auto d=s.token("dan");CHECK(!hubOf(s,d).isNull());
     CHECK(s.put(draft(0,0,"Own hub"),d,"",true).status==200&&hubOf(s,d).get("name").string()=="Own hub"&&s.list(d).get("places").items().size()==1);
     auto gone=Value::object();gone.set("id",hubOf(s,d).get("id"));CHECK(s.call("POST","place-remove",gone,d).status==200&&hubOf(s,d).isNull());s.policy("ready_world=off");s.list(d);s.policy("ready_world=on");CHECK(hubOf(s,d).isNull());
     const auto saved=s.places.snapshot();CHECK(s.places.restore(saved)==0&&hubOf(s,d).isNull());}
    {Server s;s.policy("open_play=on");auto a=s.token("ann");const auto made=mod::places::read(world::ReadyHub,mod::places::HubMetres);CHECK(bool(made));if(!made)return;
     CHECK(s.put(draft(made->job.start.at.x+30,made->job.start.at.z,"Hers"),a).status==200);s.policy("ready_world=on");CHECK(hubOf(s,a).isNull());}   // somebody lives there already
}
static void hub(){
    Server s;auto k=identity::makeKeys();const auto owner=identity::account(k.pub);s.w.setOwner(owner);auto a=s.token("ann"),o=s.token(owner,&k);CHECK(s.put(draft(0,0,"Hub"),a,"",true).status==403);
    CHECK(s.put(draft(0,0,"Hub"),o,"",true).status==200&&s.put(draft(1000,0,"Hub 2"),o,"",true).status==403);
    CHECK(s.put(draft(270,0),a).status==403&&s.put(draft(280,0),a).status==200&&s.put(draft(2000,0,"His own"),o).status==200);   // a hub is no home of its owner
    {Server h;h.w.setHostAccount("dan");auto d=h.token("dan"),e=h.token("eve");CHECK(h.list(d).get("owner").boolean()&&!h.list(e).has("owner")&&h.put(draft(0,0,"Hub"),e,"",true).status==403&&h.put(draft(0,0,"Hub"),d,"",true).status==200);}   // a server without keys: the host's game
    const auto all=s.list(a);auto hubs=0;for(auto& p:all.get("places").items())hubs+=p.get("hub").boolean();CHECK(hubs==1);
    // The hub is changed without saying again that it is one, and keeps its room; a home does not become one by saying so.
    std::string hubId,homeId;for(auto& p:all.get("places").items()){if(p.get("hub").boolean())hubId=p.get("id").string();else if(p.get("name").string()=="His own")homeId=p.get("id").string();}
    const auto wide=[&](double x,const char* name){return draft(x,0,name,(",{\"id\":\"o3\",\"asset\":\"sign\",\"text\":\"x\","+at(x+61,0)+"}").c_str());};
    CHECK(!hubId.empty()&&!homeId.empty()&&s.put(wide(0,"Hub"),o,hubId).status==200&&s.put(wide(2000,"His own"),o,homeId,true).status==400);
    auto gone=Value::object();for(auto& p:all.get("places").items())if(p.get("mine").boolean())gone.set("id",p.get("id"));CHECK(s.call("POST","place-remove",gone,o).status==200);   // the owner clears away what does not belong here
}
// A home its maker opens to the crew: they build on it, where it is; its maker brings back what was there, and one who left changes nothing.
static void crewHome(){
    Server s;s.policy("homes=1");s.policy("open_play=on");auto a=s.token("ann"),b=s.token("bob"),c=s.token("cat");const auto crew=[&](const std::string& tok,const char* what,const char* name=nullptr,int64_t id=0){auto v=Value::object();v.set("do",what);if(name)v.set("name",name);if(id)v.set("id",id);s.now+=61000;return s.call("POST","job-crew",v,tok);};
    const auto share=[&](const std::string& tok,const std::string& id,const char* key,bool on){auto v=Value::object();v.set("id",id);v.set(key,on);return s.call("POST","place-crew",v,tok);};
    const auto id=json::parse(s.put(draft(0,0),a).body).get("id").string();const auto seen=[&](const std::string& tok){return s.list(tok).get("places").items()[0];};
    CHECK(share(a,id,"crew",true).status==403&&share(b,id,"crew",true).status==403);                 // no crew of his; not his home
    CHECK(crew(a,"make","Night Owls").status==200);const int64_t owls=int64_t(s.jobs.crewOf("ann"));CHECK(owls>0&&crew(b,"join",nullptr,owls).status==200&&crew(c,"make","Others").status==200);
    CHECK(s.put(draft(5,0,"Bob was here"),b,id).status==403&&!seen(b).get("may").boolean(false));      // together in a crew, and still not opened
    const auto before=s.list(b).get("serial").integer();CHECK(share(a,id,"crew",true).status==200&&s.list(b).get("serial").integer()!=before&&seen(b).get("may").boolean(false)&&!seen(b).get("mine").boolean()&&!seen(c).get("may").boolean(false)&&seen(a).get("crew").boolean(false));
    CHECK(s.put(draft(5,0,"Cat was here"),c,id).status==403&&s.put(draft(300,0,"Moved away"),b,id).status==403);
    auto r=s.put(draft(5,0,"Bob was here"),b,id);CHECK(r.status==200&&!json::parse(r.body).get("last").string().empty()&&!json::parse(r.body).get("mine").boolean());
    CHECK(s.put(draft(9,0,"Bob again"),b,id).status==200&&s.put(draft(1000,0,"His own"),b).status==200);   // it counts as ann's, not as his
    {auto v=Value::object();v.set("id",id);v.set("job",draft(5,0,"Late"));v.set("version",1);s.now+=PlaceEveryMs;r=s.call("POST","place-put",v,b);CHECK(r.status==409&&r.body.find("changed it while you did")!=std::string::npos);v.set("version",3);s.now+=PlaceEveryMs;CHECK(s.call("POST","place-put",v,b).status==200);}
    {auto gone=Value::object();gone.set("id",id);CHECK(s.call("POST","place-remove",gone,b).status==403);}
    Places kept;const auto doc=json::parse(s.places.snapshot().dump());CHECK(kept.restore(doc)==0&&json::parse(kept.snapshot().dump()).dump()==doc.dump());
    CHECK(share(b,id,"back",true).status==403&&share(a,id,"back",true).status==200&&seen(a).get("name").string()=="My home"&&seen(a).get("last").isNull()&&share(a,id,"back",true).status==404);
    CHECK(crew(a,"leave").status==200&&s.put(draft(5,0,"Too late"),b,id).status==403&&!seen(b).get("may").boolean(false));   // its maker is in that crew no more
    CHECK(share(a,id,"crew",false).status==200&&s.put(draft(5,0),a,id).status==200);
}
int main(){whatStays();ways();doors();nearest();homes();hub();hubThatComes();crewHome();if(failures)return 1;std::puts("places: kept, one each, with land between them, and only its maker changes one");return 0;}
