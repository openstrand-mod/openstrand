// Reports to the host (reports.h, World::reportSay): who may say what about whom, one entry for a thing however many say it, what the chat held of him,
// only the host reads and closes them, and they are there after a restart.
#include "front.h"
#include "api.h"
#include "identity.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace world;
namespace id=world::identity;
static unsigned counter=0;
constexpr int64_t Now=1800000000;
struct Server {
    World w;Front f;int64_t now=Now;
    explicit Server(const char* preset="public"):w([]{return "tok"+std::to_string(++counter);}),f(w,"s3cret"){w.setPolicy(presetPolicy(preset));}
    Reply raw(const char* method,const std::string& target,const std::string& body="",std::map<std::string,std::string> headers={}){
        Request r;r.method=method;r.target=target;r.body=body;r.headers=std::move(headers);r.headers["host"]="10.0.0.2:8089";return f.handle(r,now);}
    Reply api(const id::Keys* k,const char* method,const std::string& call,const std::string& body=""){
        std::string target="/s3cret/coop/"+call;std::map<std::string,std::string> h;
        if(k)for(auto& x:id::signRequest(*k,method,target,w.serverId(),body,now,id::newNonce())){
            std::string name=x.first;for(auto& c:name)c=char(std::tolower(static_cast<unsigned char>(c)));h[name]=x.second;}
        return raw(method,target,body,h);}
    Reply post(const id::Keys* k,const std::string& call,const std::string& body){return api(k,"POST",call,body);}
    std::string pass(const id::Keys& k,const char* call){auto r=post(&k,call,"{\"player\":\""+id::account(k.pub)+"\"}");
        return r.status!=200?std::string():json::parse(r.body).get(std::string(call)=="ticket"?"ticket":"token").string();}
    std::string session(const std::string& ticket){auto r=raw("GET","/s3cret/t/"+ticket+"/auth/ds?provider=steam&display_name=&code=00");
        return r.status==200?json::parse(r.body).get("session").get("token").string():"";}
    int gate(const std::string& token){return raw("POST","/s3cret/gate/e/getVersion","{}",{{"authorization","Bearer "+token}}).status;}
};
static int64_t count(const json::Value& v){return int64_t(v.get("reports").items().size());}
int main(){
    auto o=id::makeKeys(),a=id::makeKeys(),b=id::makeKeys(),c=id::makeKeys();
    Server s;s.w.setOwner(id::account(o.pub));Policy p=s.w.policy();setPolicy(p,"chat=on");s.w.setPolicy(p);
    s.w.jobNamed=[](const std::string& id){return id=="jobjobjob123"?std::pair<std::string,std::string>("Rude words","Bea"):std::pair<std::string,std::string>();};
    auto ticket=[&](const id::Keys& k,const char* name){return json::parse(s.post(&k,"notice-token","{\"player\":\""+id::account(k.pub)+"\",\"name\":\""+name+"\"}").body).get("token").string();};
    const std::string ann=ticket(a,"Ann"),bea=ticket(b,"Bea"),cy=ticket(c,"Cy"),idb=std::to_string(id::relayId(b.pub)),beaId=playerId(id::account(b.pub));CHECK(!ann.empty()&&!bea.empty()&&!cy.empty());
    auto tell=[&](const std::string& t,const std::string& body){return s.raw("POST","/s3cret/coop/report",body,{{"x-coop-token",t}});};
    auto list=[&]{auto r=s.api(&o,"GET","owner/reports");CHECK(r.status==200);return json::parse(r.body);};
    const std::string words="{\"player\":\""+idb+"\",\"why\":\"words\"}";
    // What is no report.
    CHECK(tell("nope",words).status==403&&s.raw("GET","/s3cret/coop/report","",{{"x-coop-token",ann}}).status==404);
    for(auto bad:{"","{}","[]","{\"player\":\"5\"}","{\"why\":\"words\"}","{\"player\":\"5\",\"job\":\"x\",\"why\":\"words\"}","{\"player\":\"5\",\"why\":\"broken\"}","{\"job\":\"x\",\"why\":\"play\"}","{\"player\":5,\"why\":\"words\"}"})CHECK(tell(ann,bad).status==400);
    CHECK(tell(ann,"{\"player\":\"5\",\"why\":\"words\"}").status==404&&tell(bea,words).status==404&&tell(ann,"{\"job\":\"another\",\"why\":\"words\"}").status==404);   // nobody, himself, no such job
    CHECK(count(list())==0);
    // One entry for a thing, whoever says it; the last ten lines of his and of nobody else.
    for(int i=0;i<12;++i){s.now+=11;CHECK(s.raw("POST","/s3cret/coop/chat","{\"text\":\"b"+std::to_string(i)+"\"}",{{"x-coop-token",bea}}).status==200);}
    CHECK(s.raw("POST","/s3cret/coop/chat","{\"text\":\"mine\"}",{{"x-coop-token",ann}}).status==200);
    auto r=tell(ann,words);CHECK(r.status==200&&!json::parse(r.body).get("again").boolean());r=tell(ann,words);CHECK(r.status==200&&json::parse(r.body).get("again").boolean());
    CHECK(tell(ann,"{\"job\":\"jobjobjob123\",\"why\":\"words\"}").status==200);CHECK(tell(cy,words).status==200);
    auto l=list().get("reports").items();CHECK(l.size()==2);
    CHECK(l[0].get("player").string()==beaId&&l[0].get("name").string()=="Bea"&&l[0].get("why").string()=="words"&&l[0].get("by").items().size()==2&&l[0].get("by").items()[0].isString()&&l[0].get("said").items().size()==10&&l[0].get("said").items()[0].string()=="b2"&&l[0].get("said").items()[9].string()=="b11");
    CHECK(l[1].get("job").string()=="jobjobjob123"&&l[1].get("name").string()=="Rude words"&&l[1].get("author").string()=="Bea"&&!l[1].has("said"));
    // Only the host.
    CHECK(s.api(nullptr,"GET","owner/reports").status==401&&s.api(&a,"GET","owner/reports").status==403&&s.post(&a,"owner/reports","{\"done\":\"r1\"}").status==403);
    // After a restart the same, and the numbers go on.
    {World again;again.restore(s.w.snapshot());auto k=again.apiReports(s.now).get("reports").items();CHECK(k.size()==2&&k[0].dump()==l[0].dump()&&k[1].dump()==l[1].dump());}
    CHECK(s.post(&o,"owner/reports","{\"done\":\"r9\"}").body.find("false")!=std::string::npos&&s.post(&o,"owner/reports","{\"done\":\""+l[0].get("id").string()+"\"}").body.find("true")!=std::string::npos&&count(list())==1);
    // No flood: ten an hour; and what nobody deals with goes in the end.
    reports::Store t;auto e=[](int i){reports::Entry x;x.about="p"+std::to_string(i);x.why="play";return x;};using T=reports::Store::Told;
    for(int i=0;i<10;++i)CHECK(t.tell("me","Me",e(i),100)==T::New);
    CHECK(t.tell("me","Me",e(10),100)==T::TooMany&&t.tell("me","Me",e(3),100)==T::Again&&t.tell("you","You",e(10),100)==T::New&&t.tell("me","Me",e(10),100+reports::WindowSeconds)==T::New&&t.size()==11);
    for(int i=0;i<400;++i)t.tell("w"+std::to_string(i),"W",e(100+i),200);
    CHECK(t.size()==reports::Most);
    // Full: what one player said goes, not what several did; the first words of somebody stay when others come later.
    {reports::Store f;reports::Entry bad;bad.about="bad";bad.why="words";bad.said={"the insult"};for(auto who:{"a","b","c"}){auto x=bad;if(who[0]=='c')x.said={"hello","the insult"};f.tell(who,who,x,300);}
     for(int i=0;i<900;++i)f.tell("z"+std::to_string(i/9),"Z",e(1000+i),301);
     CHECK(f.size()==reports::Most);const auto l=f.list(false);CHECK(l.items()[0].get("player").string()=="bad"&&l.items()[0].get("said").items().size()==2&&l.items()[0].get("said").items()[0].string()=="the insult");
     for(int i=0;i<60;++i){auto x=bad;x.said={"line "+std::to_string(i)};f.tell("y"+std::to_string(i),"Y",x,302);}
     const auto said=f.list(true);for(auto& r:said.items())if(r.get("player").string()=="bad")CHECK(r.get("said").items().size()==2*reports::SaidMost&&r.get("said").items()[0].string()=="the insult");}
    t.prune(100+reports::WindowSeconds+reports::KeptSeconds);CHECK(t.size()==0);
    if(failures)return 1;
    std::puts("reports: who may say what about whom, one entry for a thing, the host's list, kept over a restart");return 0;}
