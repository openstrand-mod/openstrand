// Real server + three fake games: a cleared area said by one game reaches the others, is held as long as the sphere lasts
// (a late reader gets what is left of it), ends with it, follows the enemies rule and refuses malformed input.
#include "front.h"
#include "../mod/groupcleared.h"
#include "clearedareas.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace world;
int main(){
    unsigned n=0;World server([&]{return "token"+std::to_string(++n);});Front front(server,"test");
    auto policy=presetPolicy("friends");policy.identity="none";server.setPolicy(policy);int64_t now=1800000000;
    auto call=[&](const char* method,const std::string& path,const std::string& body,const std::string& token){
        Request r;r.method=method;r.target="/test/coop/"+path;r.body=body;r.headers["x-coop-token"]=token;r.headers["host"]="127.0.0.1";return front.handle(r,now);};
    auto token=[&](const std::string& name){CHECK(server.signIn(name,name,"g").status==200);auto r=call("POST","notice-token","{\"player\":\""+name+"\"}","");CHECK(r.status==200);return json::parse(r.body).get("token").string();};
    auto ann=token("Ann"),bob=token("Bob"),cid=token("Cid");
    auto read=[&](const std::string& t,const std::string& since=""){
        auto r=call("GET","events"+(since.empty()?std::string():"?since="+since),"",t);CHECK(r.status==200);return mod::groupevents::parse(r.body);};
    const mod::groupcleared::Sphere sphere{717.f,252.f,230.f,300.f};
    const auto event=mod::groupcleared::encode(sphere,3);const auto body=mod::groupevents::body(event);
    // Said by Ann: Bob and Cid read it with her name; she is not told her own.
    CHECK(call("POST","events",body,"").status==403);
    CHECK(call("POST","events",body,ann).status==200);
    auto bobs=read(bob);CHECK(bobs.events.size()==1&&bobs.events[0].kind=="cleared"&&bobs.events[0].name=="Ann"&&read(ann).events.empty());
    auto got=mod::groupcleared::decode(bobs.events[0]);CHECK(got&&got->area==3&&got->sphere[0]==717.f&&got->sphere[2]==230.f&&got->sphere[3]==300.f);
    CHECK(read(bob,bobs.version).events.empty());
    // Said again (a later fight in the same territory): one entry, news again.
    now+=60;CHECK(call("POST","events",body,ann).status==200);
    auto again=read(bob,bobs.version);CHECK(again.events.size()==1&&again.events[0].age==0);
    // A reader who arrives later gets it with its age; it ends with the sphere, not before and not after.
    now+=100;auto late=read(cid);CHECK(late.events.size()==1&&late.events[0].age==100);
    now+=world::clearedareas::KeepSeconds-100-1;CHECK(read(cid).events.size()==1);
    now+=2;CHECK(read(cid).events.empty());
    // Nothing is saved: the sphere is gone from the world file as it is from the game.
    CHECK(call("POST","events",body,ann).status==200);auto saved=server.snapshot();CHECK(!saved.has("cleared")&&!saved.has("clearedareas"));
    // The enemies rule stops both writes and reads; a sender's own name is never trusted.
    policy.enemies="off";server.setPolicy(policy);CHECK(call("POST","events",body,ann).status==403&&read(bob).events.empty());policy.enemies="on";server.setPolicy(policy);
    for(auto bad:{R"({"kind":"cleared","key":1,"value":1})",R"({"kind":"cleared","key":1,"value":1,"place":[1,2,0],"data":[0,100,3]})",
        R"({"kind":"cleared","key":1,"value":1,"place":[1,2,0],"data":[230,100,65535]})",R"({"kind":"cleared","key":1,"value":1,"place":[100000,2,0],"data":[230,100,3]})",
        R"({"kind":"cleared","key":1,"value":1,"place":[1,2,0],"data":[230,601,3]})",R"({"kind":"cleared","key":1,"value":0,"place":[1,2,0],"data":[230,100,3]})",
        R"({"kind":"cleared","key":-1,"value":1,"place":[1,2,0],"data":[230,100,3]})",R"({"kind":"cleared","key":1,"value":1,"place":[1,2],"data":[230,100,3]})"})
        CHECK(call("POST","events",bad,ann).status==400);
    if(failures)return 1;
    std::puts("cleared areas server and fake-world oracles passed");return 0;
}
