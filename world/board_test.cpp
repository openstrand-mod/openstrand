#include <algorithm>
#include "front.h"
#include <cstdio>
using namespace world;
static unsigned failures=0,counter=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"board oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
static std::string summary(int n){return "{\"orders\":[{\"id\":\"ab\",\"number\":12,\"destination\":\"terminal 4\",\"cargo\":"+std::to_string(n)+",\"weight\":\"L\",\"premium\":true,\"grade\":\"S\"}]}";}
struct Server {
    World w{[]{return "tok"+std::to_string(++counter);}};Front f{w,"secret"};int64_t now=1800000000;
    std::string token(const std::string& name){w.signIn(name,name,"g");return w.apiNoticeToken(name,now).get("token").string();}
    Reply call(const std::string& t,const std::string& method,const std::string& body="",const std::string& target="/secret/coop/board"){
        return f.handle({method,target,body,{{"x-coop-token",t}}},now);}
    json::Value read(const std::string& t){auto r=call(t,"GET");CHECK(r.status==200);return json::parse(r.body);}
};
int main(){
    CHECK(presetPolicy("friends").board=="on"&&presetPolicy("public").board=="on"&&presetPolicy("solo").board=="off");
    Policy p;setPolicy(p,"board=off");CHECK(p.board=="off");{auto items=policyItems(p);CHECK(std::count_if(items.begin(),items.end(),[](const auto& i){return i.first=="board"&&i.second=="off";})==1);}   // listed once, with its value
    try{setPolicy(p,"board=maybe");CHECK(false);}catch(const std::exception&){}CHECK(p.board=="off");
    {Server s;auto a=s.token("Ann"),b=s.token("Bob");
     CHECK(s.call(a,"POST",summary(2)).status==200&&s.call(b,"POST",summary(5)).status==200);
     auto read=s.read(a);CHECK(read.get("format").integer()==1&&read.get("on").boolean()&&read.get("wait_ms").integer()==10000);
     CHECK(read.get("players").items().size()==2);
     auto count=[&](const std::string& name){auto rows=s.read(a);for(auto& e:rows.get("players").items())if(e.get("name").string()==name)return e.get("orders").items()[0].get("cargo").integer();return int64_t(-1);};
     CHECK(count("Ann")==2&&count("Bob")==5);s.now+=10;
     CHECK(s.call(a,"POST",summary(3)).status==200);CHECK(count("Ann")==3&&count("Bob")==5);
     CHECK(s.call(a,"POST",summary(4)).status==429);CHECK(s.call(a,"POST",summary(3)).status==200);
     s.now+=10;CHECK(s.call(a,"POST","{\"orders\":[]}").status==200);CHECK(s.read(b).get("players").items().size()==2);
     // Unchanged summaries live while their owner GETs. Nobody else may keep an absent player's row alive.
     for(int i=0;i<7;++i){s.now+=10;s.read(a);}auto d=s.read(a);CHECK(d.get("players").items().size()==1&&d.get("players").items()[0].get("name").string()=="Ann");
     s.now+=61;CHECK(s.read(a).get("players").items().empty());}
    {Server s;auto a=s.token("Ann"),b=s.token("Bob");CHECK(s.call(a,"POST",summary(2)).status==200);
     for(auto method:{"GET","POST"})CHECK(s.call("bad",method,summary(8)).status==403&&s.call("",method,summary(8)).status==403);
     CHECK(s.call(a,"DELETE").status==404&&s.call(a,"GET","","/coop/board").status==404);
     auto p=s.w.policy();p.board="off";s.w.setPolicy(p);
     CHECK(s.call(a,"POST",summary(3)).status==403&&!s.read(a).get("on").boolean()&&s.read(a).get("players").items().empty());
     p.board="on";s.w.setPolicy(p);s.w.setPlayer(playerId("Ann"),"banned=yes");
     CHECK(s.call(a,"GET").status==403&&s.read(b).get("players").items().empty());
     s.now+=NoticeTokenIdleSeconds+1;CHECK(s.call(b,"GET").status==403);}
    {Server s;auto a=s.token("Ann");
     for(auto bad:{"{}","[]","garbage","{\"orders\":[],\"player\":\"Bob\"}","{\"orders\":[{}]}"})CHECK(s.call(a,"POST",bad).status==400);
     auto v=json::parse(summary(2));v.get("orders");auto row=v.get("orders").items()[0];row.set("cargo",-2);auto ar=json::Value::array();ar.push(row);v.set("orders",ar);CHECK(s.call(a,"POST",v.dump()).status==400);
     row=json::parse(summary(2)).get("orders").items()[0];row.set("destination","bad\ntext");ar=json::Value::array();ar.push(row);v.set("orders",ar);CHECK(s.call(a,"POST",v.dump()).status==400);}
    if(failures)return 1;
    std::puts("board tests passed");
}
