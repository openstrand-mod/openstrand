#include "front.h"
#include "api.h"
#include "identity.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace world;namespace id=world::identity;
struct Server {
    unsigned count=0;World w;Front f;int64_t now=1800000000;id::Keys a=id::makeKeys(),b=id::makeKeys();std::string ta,tb;
    Server():w([this]{return "tok"+std::to_string(++count);}),f(w,"secret"){
        Policy p=presetPolicy("public");setPolicy(p,"travel=everyone");w.setPolicy(p);ta=token(a);tb=token(b);spot(a,"Ann");spot(b,"Bob");heartbeat(ta);heartbeat(tb);}
    Reply signedCall(const id::Keys& k,const std::string& call,const std::string& body){std::string target="/secret/coop/"+call;Request r{"POST",target,body,{}};
        for(auto& e:id::signRequest(k,"POST",target,w.serverId(),body,now,id::newNonce())){auto n=e.first;for(char& c:n)c=char(std::tolower(static_cast<unsigned char>(c)));r.headers[n]=e.second;}return f.handle(r,now);}
    std::string token(const id::Keys& k){auto r=signedCall(k,"notice-token","{\"player\":\""+id::account(k.pub)+"\"}");CHECK(r.status==200);return json::parse(r.body).get("token").string();}
    void spot(const id::Keys& k,const char* name,uint32_t area=200){Spot s;s.x=100;s.y=200;s.z=30;s.area=area;s.name=name;s.at=now;w.noteSpot(id::relayId(k.pub),s);}
    Reply call(const std::string& token,const std::string& body="",const char* method="POST"){return f.handle({method,"/secret/coop/travel",body,{{"x-coop-token",token}}},now);}
    Reply heartbeat(const std::string& token,const char* state="\"play\":true,\"vehicle\":false,\"cases\":0"){return call(token,"{"+std::string(state)+"}");}
    Reply go(){return call(ta,"{\"play\":true,\"vehicle\":false,\"cases\":0,\"target\":\""+std::to_string(id::relayId(b.pub))+"\"}");}
    void policy(const char* setting){auto p=w.policy();setPolicy(p,setting);w.setPolicy(p);}
};
int main(){
    for(auto name:{"friends","public","solo"})CHECK(presetPolicy(name).travel=="nobody");
    {Server s;CHECK(s.signedCall(s.a,"ticket","{\"player\":\""+id::account(s.a.pub)+"\",\"name\":\"Ann\"}").status==200);
     auto r=s.go();CHECK(r.status==200);auto g=json::parse(r.body);CHECK(g.get("x").real()==100&&g.get("y").real()==200&&g.get("z").real()==30&&g.get("area").integer()==200);
     auto news=json::parse(s.call(s.tb,"","GET").body);CHECK(news.get("news").items().size()==1&&news.get("news").items()[0].string()=="Ann is travelling to you.");CHECK(json::parse(s.call(s.tb,"","GET").body).get("news").items().empty());CHECK(s.go().status==429);
     s.now+=60;s.spot(s.a,"");s.spot(s.b,"");s.heartbeat(s.ta);s.heartbeat(s.tb);
     auto unnamed=json::parse(s.call(s.ta,"","GET").body).get("players");CHECK(unnamed.items().size()==1&&unnamed.items()[0].get("name").string()=="Porter");
     CHECK(s.go().status==200);}
    {Server s;CHECK(s.call("bad").status==403);CHECK(s.call(s.ta,"","PUT").status==404);CHECK(s.f.handle({"GET","/coop/travel","",{{"x-coop-token",s.ta}}},s.now).status==404);s.policy("travel=nobody");CHECK(s.go().status==403);CHECK(!json::parse(s.call(s.ta,"","GET").body).get("on").boolean());}
    {Server s;s.policy("travel=friends");CHECK(s.go().status==403);auto A=id::account(s.a.pub),B=id::account(s.b.pub);CHECK(s.signedCall(s.a,"friends","{\"player\":\""+A+"\",\"add\":[\""+B+"\"]}").status==200);CHECK(s.go().status==403);CHECK(s.signedCall(s.b,"friends","{\"player\":\""+B+"\",\"add\":[\""+A+"\"]}").status==200);CHECK(s.go().status==200);}
    // Whom he goes to: out in the world is enough (also resting, riding or carrying more than the rule), said by his own game.
    for(auto state:{"\"play\":false,\"vehicle\":false,\"cases\":0","\"play\":true,\"vehicle\":true,\"cases\":0","\"play\":true,\"vehicle\":false,\"cases\":0,\"open\":false"}){Server s;CHECK(s.heartbeat(s.tb,state).status==200);CHECK(s.go().status==403);}
    for(auto state:{"\"play\":false,\"vehicle\":true,\"cases\":-1,\"open\":true","\"play\":true,\"vehicle\":false,\"cases\":1"}){Server s;CHECK(s.heartbeat(s.tb,state).status==200);CHECK(s.go().status==200);}
    {Server s;CHECK(s.heartbeat(s.tb,"\"play\":true,\"vehicle\":false,\"cases\":0,\"open\":1").status==400);}
    {Server s;s.policy("travel_cases=2");s.heartbeat(s.tb,"\"play\":true,\"vehicle\":false,\"cases\":2");CHECK(s.go().status==200);}
    {Server s;s.now+=4;s.heartbeat(s.tb);CHECK(s.go().status==403);s.spot(s.a,"Ann");s.spot(s.b,"Bob");s.now+=4;CHECK(s.go().status==403);}
    {Server s;s.spot(s.b,"Bob",100);CHECK(s.go().status==403);}
    {Server s;auto list=json::parse(s.call(s.ta,"","GET").body).get("players");CHECK(list.items().size()==1&&list.items()[0].get("id").string()==std::to_string(id::relayId(s.b.pub)));
     CHECK(s.signedCall(s.b,"friends","{\"player\":\""+id::account(s.b.pub)+"\",\"show_others\":\"nobody\"}").status==200);CHECK(s.go().status==403);CHECK(json::parse(s.call(s.ta,"","GET").body).get("players").items().empty());}
    for(auto state:{"\"play\":false,\"vehicle\":false,\"cases\":0","\"play\":true,\"vehicle\":true,\"cases\":0","\"play\":true,\"vehicle\":false,\"cases\":-1","\"play\":true,\"vehicle\":false,\"cases\":1"}){
        Server s;CHECK(s.call(s.ta,"{"+std::string(state)+",\"target\":\""+std::to_string(id::relayId(s.b.pub))+"\"}").status==403);}
    // Who is here: how far, and why he cannot be gone to now; who does not want to be seen is not told, nor who left.
    {Server s;const auto list=[&]{return json::parse(s.call(s.ta,"","GET").body).get("here").items();};const auto why=[&]{const auto l=list();return l.size()==1?l[0].get("why").string():std::string("?");};
     auto l=list();CHECK(l.size()==1&&l[0].get("name").string()=="Bob"&&l[0].get("id").string()==std::to_string(id::relayId(s.b.pub))&&l[0].get("metres").integer()==0&&why().empty());
     {Spot p;p.x=100+300;p.y=200+404;p.z=30;p.area=200;p.name="Bob";p.at=s.now;s.w.noteSpot(id::relayId(s.b.pub),p);}l=list();CHECK(l.size()==1&&l[0].get("metres").integer()==500);
     s.heartbeat(s.tb,"\"play\":true,\"vehicle\":true,\"cases\":0");CHECK(why()=="busy");s.heartbeat(s.tb);s.heartbeat(s.ta,"\"play\":true,\"vehicle\":true,\"cases\":0");CHECK(why()=="you");s.heartbeat(s.ta);
     s.spot(s.b,"Bob",100);CHECK(why()=="region"&&!list()[0].has("metres"));s.spot(s.b,"Bob");s.policy("travel=friends");CHECK(why()=="friends");s.policy("travel=nobody");CHECK(why()=="rule");s.policy("travel=everyone");CHECK(why().empty());
     CHECK(s.signedCall(s.b,"friends","{\"player\":\""+id::account(s.b.pub)+"\",\"show_others\":\"nobody\"}").status==200&&list().empty());
     s.now+=20;s.heartbeat(s.ta);s.heartbeat(s.tb);s.spot(s.a,"Ann");s.spot(s.b,"Bob");CHECK(s.signedCall(s.b,"friends","{\"player\":\""+id::account(s.b.pub)+"\",\"show_others\":\"everyone\"}").status==200);
     {const auto ticket=json::parse(s.signedCall(s.b,"ticket","{\"player\":\""+id::account(s.b.pub)+"\"}").body).get("ticket").string();const auto t=json::parse(s.w.signInTicket(ticket,"","g",s.now).body).get("session").get("token").string();
      CHECK(!list()[0].has("likes")&&s.w.call(t,"setPlayerProfile","{\"b\":{\"rlo\":15165,\"rln\":25052,\"md\":119600,\"db\":237}}",s.now).status==200);const auto row=list()[0];CHECK(row.get("likes").integer()==40217&&row.get("walked").integer()==119600&&row.get("pieces").integer()==237);}
     Server t;t.now+=11;t.spot(t.a,"Ann");t.heartbeat(t.ta);CHECK(json::parse(t.call(t.ta,"","GET").body).get("here").items().empty());}
    {Server s;s.ta=s.token(s.a);CHECK(s.go().status==200);s.ta=s.token(s.a);CHECK(s.go().status==429);}
    {Server s;s.policy("identity=none");CHECK(s.go().status==403);
     for(auto r:{s.call(s.ta,"","GET"),s.heartbeat(s.ta)}){CHECK(r.status==200);if(r.status==200){auto d=json::parse(r.body);CHECK(d.get("format").integer()==1&&!d.get("on").boolean()&&d.get("players").items().empty());}}
     CHECK(s.call(s.ta,"bad").status==403);}
    {Server s;auto target=std::to_string(id::relayId(s.b.pub));CHECK(s.call(s.ta,"{\"play\":true,\"vehicle\":false,\"cases\":0,\"target\":\""+std::to_string(id::relayId(s.a.pub))+"\"}").status==403);
     auto r=s.call(s.ta,"{\"play\":true,\"vehicle\":false,\"cases\":0,\"target\":\""+target+"\",\"x\":999,\"y\":999,\"z\":999}");CHECK(r.status==200&&json::parse(r.body).get("x").real()==100);}
    {Server s;CHECK(s.call(s.ta,"{}").status==400);CHECK(s.call(s.ta,"{\"play\":true,\"vehicle\":false,\"cases\":1.5}").status==400);
     auto p=s.w.policy();World restored;restored.restore(s.w.snapshot());CHECK(restored.policy().travel=="everyone");for(auto value:{"travel=anyone","travel_cases=-1","travel_cooldown=0"}){bool bad=false;try{setPolicy(p,value);}catch(...){bad=true;}CHECK(bad);}}
    if(failures)return 1;
    std::puts("travel server tests passed");
}
