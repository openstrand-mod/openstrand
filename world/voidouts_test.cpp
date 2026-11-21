// Real server + three fake games: geometry, no echoes, durable history, policy and malformed input.
#include "front.h"
#include "../mod/groupvoidouts.h"
#include <cstdio>
using namespace world;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"voidouts oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
int main(){
    unsigned n=0;World server([&]{return "token"+std::to_string(++n);});Front front(server,"test");
    auto policy=presetPolicy("friends");policy.identity="none";server.setPolicy(policy);int64_t now=1800000000;
    auto call=[&](const char* method,const std::string& path,const std::string& body,const std::string& token){
        Request r;r.method=method;r.target="/test/coop/"+path;r.body=body;r.headers["x-coop-token"]=token;r.headers["host"]="127.0.0.1";return front.handle(r,now);};
    auto token=[&](const std::string& name){CHECK(server.signIn(name,name,"g").status==200);auto r=call("POST","notice-token","{\"player\":\""+name+"\"}","");CHECK(r.status==200);return json::parse(r.body).get("token").string();};
    auto ann=token("Ann"),bob=token("Bob"),cid=token("Cid");
    auto read=[&](const std::string& t,const std::string& since=""){
        auto r=call("GET","events"+(since.empty()?std::string():"?since="+since),"",t);CHECK(r.status==200);return mod::groupevents::parse(r.body);};
    CHECK(call("POST","events","{}","").status==403&&call("GET","events","","bad").status==403);
    mod::voidout::Crater crater;crater.id=1;crater.position={100,200,30};crater.radius=75;crater.area=3;crater.yaw=.7f;
    mod::voidout::Table table;table.readable=true;
    mod::groupvoidouts::Group a,b,c;
    a.hear({read(ann)},0);b.hear({read(bob)},0);c.hear({read(cid)},0);
    auto noAdd=[](const mod::voidout::Crater&){return 0u;};
    a.step(table,1,3,crater.position,0,noAdd);b.step(table,2,3,crater.position,0,noAdd);c.step(table,3,3,crater.position,0,noAdd);
    auto local=table;local.counter=1;local.craters={crater};auto news=a.step(local,1,3,crater.position,1000,noAdd).say;
    CHECK(news.size()==1);const auto body=mod::groupevents::body(mod::groupvoidouts::encode(crater));
    server.saved();CHECK(call("POST","events",body,ann).status==200&&server.dirty());
    auto events=read(bob);CHECK(events.events.size()==1&&events.events[0].name=="Ann"&&read(ann).events.empty());
    CHECK(read(bob,events.version).events.empty());
    unsigned added=0;
    auto add=[&](const mod::voidout::Crater& k){++added;CHECK(k.position==crater.position&&k.radius==75&&k.area==3);return 1u;};
    b.hear({events},2000);c.hear({read(cid)},2000);
    CHECK(b.step(table,2,3,crater.position,2000,add).added==1&&c.step(table,3,3,crater.position,2000,add).added==1&&added==2);
    CHECK(b.step(local,2,3,crater.position,3000,add).say.empty()&&c.step(local,3,3,crater.position,3000,add).say.empty());
    b.hear({read(bob)},4000);CHECK(b.step(local,2,3,crater.position,4000,add).added==0&&added==2);
    // A crater survives the normal event TTL, pruning on another POST, and server restart.
    now+=8*24*3600;bob=token("Bob");ann=token("Ann");
    CHECK(call("POST","events",R"({"kind":"camp","key":7,"value":100})",ann).status==200);
    auto history=read(bob);bool found=false;for(auto& e:history.events)if(e.kind=="voidout")found=true;CHECK(found);
    auto saved=server.snapshot();CHECK(saved.get("voidouts").items().size()==1);server.restore(json::parse(saved.dump()));
    auto restored=read(bob);found=false;for(auto& e:restored.events)if(e.kind=="voidout"){found=true;CHECK(e.name=="Ann"&&e.age==8*24*3600);}CHECK(found);
    // The enemies rule blocks both reads and writes; no sender-supplied display name is trusted.
    policy.enemies="off";server.setPolicy(policy);CHECK(call("POST","events",body,ann).status==403&&read(bob).events.empty());policy.enemies="on";server.setPolicy(policy);
    for(auto bad:{R"({"kind":"voidout","key":1,"value":1})",R"({"kind":"voidout","key":1,"value":1,"place":[1,2,3],"data":[0,0,3]})",
        R"({"kind":"voidout","key":1,"value":1,"place":[1,2,3],"data":[75,0,65535]})",R"({"kind":"voidout","key":1,"value":1,"place":[100000,2,3],"data":[75,0,3]})"})
        CHECK(call("POST","events",bad,ann).status==400);
    // Corrupt persisted geometry is refused, and old world files remain readable.
    auto broken=saved;
    json::Value rows=json::Value::array(),row=json::Value::object();row.set("key",1);row.set("by","bad");row.set("at",now);rows.push(row);broken.set("voidouts",rows);
    bool refused=false;try{server.restore(broken);}catch(const std::exception&){refused=true;}CHECK(refused);
    World old;auto empty=old.snapshot();server.restore(empty);CHECK(server.snapshot().get("voidouts").items().empty());
    // Persistent history can exceed a single read. Follow the actual courier cursor,
    // with keys deliberately opposite to creation order, and lose no crater.
    ann=token("Ann");bob=token("Bob");
    for(size_t i=0;i<BuiltFullMax+3;++i){auto e=mod::groupvoidouts::encode(crater);e.key=int64_t(BuiltFullMax+3-i);
        CHECK(call("POST","events",mod::groupevents::body(e),ann).status==200);}
    auto page=read(bob);CHECK(page.events.size()==BuiltFullMax);
    auto tail=read(bob,page.version);CHECK(tail.events.size()==3);
    std::set<int64_t> keys;for(auto& e:page.events)keys.insert(e.key);for(auto& e:tail.events)keys.insert(e.key);
    CHECK(keys.size()==BuiltFullMax+3&&read(bob,tail.version).events.empty());
    if(failures)return 1;
    std::puts("voidouts server and fake-world oracles passed");return 0;
}
