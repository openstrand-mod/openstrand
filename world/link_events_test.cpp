// Two worlds through their real HTTP surfaces and link pollers. Every protection has a mutant in test_mutants.py.
#include "front.h"
#include <cstdio>
using namespace world;
static unsigned failures=0,counter=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"linked events oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
constexpr int64_t Now=1800000000;
static LinkConfig config(const std::string& name){LinkConfig c;c.name=name;c.key="pair-secret";c.importFilter=c.exportFilter=parseFilter("all");c.eventImport=c.eventExport=parseEventFilter("all");return c;}
struct Server {
    World w;LinkConfig c;Front f;std::string token,session;
    explicit Server(const std::string& name):w([]{return "tok"+std::to_string(++counter);}),c(config(name)),f(w,"secret",{c}){
        w.setServerId(name);auto p=presetPolicy("friends");p.identity="none";p.spread=0;w.setPolicy(p);
        session=json::parse(w.signIn("sam","Sam","g").body).get("session").get("token").string();
        Request r;r.method="POST";r.target="/secret/coop/notice-token";r.body=R"({"player":"sam"})";auto t=f.handle(r,Now);CHECK(t.status==200);token=json::parse(t.body).get("token").string();}
    Reply raw(const std::string& body,int64_t now=Now,const std::string& key="pair-secret"){
        Request r;r.method="POST";r.target="/secret/link/events";r.body=body;r.headers["authorization"]="Link "+key;return f.handle(r,now);}
    int say(const std::string& body,int64_t now=Now){return w.eventSay(token,body,now).status;}
    json::Value read(int64_t now=Now,const std::string& since=""){auto r=w.eventRead(token,since,now);CHECK(r.status==200);return json::parse(r.body);}
    EventPuller pullFrom(Server& from,LinkConfig cfg){return EventPuller(w,cfg,[&from](const std::string& ask,std::string& reply){auto r=from.raw(ask);reply=r.body;return r.status==200;});}
    std::string make(){auto r=w.call(session,"createObject",R"({"t":"l","q":226,"px":1,"py":2,"pz":3})",Now);CHECK(r.status==200);return json::parse(r.body).get("id").string();}
};
static std::string event(const std::string& kind,int64_t key=123,int value=1){return "{\"kind\":\""+kind+"\",\"key\":"+std::to_string(key)+",\"value\":"+std::to_string(value)+"}";}
static size_t size(const json::Value& d){return d.get("events").items().size();}
static bool has(const json::Value& d,const std::string& kind,int64_t key,int value){for(auto& v:d.get("events").items())if(v.get("kind").string()==kind&&v.get("key").integer()==key&&v.get("value").integer()==value)return true;return false;}
static bool throws(const std::string& s){try{parseEventFilter(s);return false;}catch(const std::exception&){return true;}}
int main(){
    CHECK(parseEventFilter("all").size()==9&&parseEventFilter("none").empty()&&parseEventFilter("rain,mule").size()==2);
    for(auto s:{"","all,mule","rain,","rain,rain","frog","Rain"," rain"})CHECK(throws(s));
    {Server a("north"),b("south");auto p=b.pullFrom(a,b.c);auto q=a.pullFrom(b,a.c);
        for(auto k:{"mule","camp","gazer","rain","replay","bosslife"})CHECK(a.say(event(k))==200);
        CHECK(a.say(R"({"kind":"order","key":2,"value":1,"party":42,"place":[1,2,3]})")==200);
        CHECK(a.say(R"({"kind":"unit","key":2,"value":1,"party":42,"data":[9999999999,1,0.5]})")==200);
        CHECK(b.say(event("camp",456))==200&&p.poll(Now)&&q.poll(Now));
        CHECK(size(b.read())==8&&size(a.read())==1); // identical local account keys do not hide the other server's player
        auto before=b.read();CHECK(p.poll(Now+1));auto after=b.read(Now+1,before.get("version").string());CHECK(size(after)==0);
        auto got=b.read();for(auto& v:got.get("events").items())if(v.get("kind").string()=="unit")CHECK(v.get("data").items()[0].integer()==9999999999LL);
        // Imported events do not travel again. South exports only its own camp event, never north's records.
        auto answer=b.raw(R"({"format":1,"server":"third","after":0})");CHECK(answer.status==200&&size(json::parse(answer.body))==1);
        // Neither a local party leader nor a local enemy record can be overwritten by a peer's matching key.
        CHECK(b.say(event("mule",123,9))==200);CHECK(!has(b.read(),"mule",123,1));
        CHECK(b.say(R"({"kind":"order","key":2,"value":3,"party":42})")==403);
        CHECK(b.say(R"({"kind":"order","key":2,"value":1,"party":42})")==403);
        CHECK(b.say(R"({"kind":"order","key":2,"value":2,"party":42})")==200&&q.poll(Now+2));CHECK(has(a.read(),"order",2,2));
        // Even if north invents a conflicting start, the party that south already leads remains south's.
        CHECK(b.say(R"({"kind":"order","key":3,"value":1,"party":43})")==200);
        CHECK(a.say(R"({"kind":"order","key":3,"value":3,"party":43})")==200&&p.poll(Now+2));CHECK(!has(b.read(),"order",3,3));
        // Silent links lose their records; repeated snapshots do not rejuvenate rain or a replay.
        CHECK(size(b.read(Now+18))==0);CHECK(p.poll(Now+59));CHECK(!has(b.read(Now+61),"rain",123,1));
        CHECK(p.poll(Now+299));CHECK(!has(b.read(Now+301),"replay",123,1));
    }
    {Server a("north"),b("south");a.c.eventExport=parseEventFilter("mule");Front narrow(a.w,"secret",{a.c});
        CHECK(a.say(event("rain"))==200&&a.say(event("mule"))==200);
        EventPuller p(b.w,b.c,[&](const std::string& ask,std::string& out){Request r;r.method="POST";r.target="/secret/link/events";r.body=ask;r.headers["authorization"]="Link pair-secret";auto v=narrow.handle(r,Now);out=v.body;return v.status==200;});
        CHECK(p.poll(Now)&&size(b.read())==1&&has(b.read(),"mule",123,1));
        auto c=b.c;c.eventImport=parseEventFilter("rain");auto q=b.pullFrom(a,c);CHECK(q.poll(Now));CHECK(size(b.read())==1&&has(b.read(),"rain",123,1));
        c.eventImport.clear();auto none=b.pullFrom(a,c);CHECK(none.poll(Now)&&size(b.read())==0);
        // Each server applies its own rules, even when they change after the event was said or imported.
        CHECK(q.poll(Now));auto off=b.w.policy();off.enemies="off";b.w.setPolicy(off);CHECK(size(b.read())==0);
        off=a.w.policy();off.enemies="off";a.w.setPolicy(off);off=b.w.policy();off.enemies="on";b.w.setPolicy(off);CHECK(q.poll(Now)&&size(b.read())==0);
        CHECK(a.raw("{}",Now,"wrong-key").status==404);Request r;r.method="POST";r.target="/secret/link/events";r.body="{}";r.headers["authorization"]="Bearer "+a.session;CHECK(a.f.handle(r,Now).status==404);
        for(auto s:{"{}","[]",R"({"format":1,"server":"north","after":0})",R"({"format":1,"server":"third","after":-1})",R"({"format":1,"server":"third","after":0,"extra":1})"})CHECK(a.raw(s).status==400);
        Front disabled(a.w,"secret",{config("south")});auto d=config("south");d.eventExport.clear();Front no(a.w,"secret",{d});r.headers["authorization"]="Link pair-secret";CHECK(no.handle(r,Now).status==404);
    }
    {Server a("north"),b("south");auto id=a.make();CHECK(a.say(event("level",linkedLevelKey(id),3))==200);
        auto p=b.pullFrom(a,b.c);CHECK(p.poll(Now)&&size(b.read())==0); // no structure accepted yet
        b.w.importObjects(a.w.exportObjects(a.c.exportFilter,b.w.serverId(),Now),b.c.importFilter,true,Now);
        auto objects=b.w.snapshot().get("objects").items();CHECK(objects.size()==1);auto mapped=objects[0].get("id").string();
        CHECK(mapped!=id&&has(b.read(),"level",linkedLevelKey(mapped),3)&&!has(b.read(),"level",linkedLevelKey(id),3));
        // An object's level is subject to the very same export filter as its object.
        auto c=a.c;c.exportFilter=parseFilter("none");Front filtered(a.w,"secret",{c});Request r;r.method="POST";r.target="/secret/link/events";r.body=R"({"format":1,"server":"south","after":0})";r.headers["authorization"]="Link pair-secret";
        CHECK(size(json::parse(filtered.handle(r,Now).body))==0);
        b.w.forget(a.w.serverId());CHECK(size(b.read())==0);
    }
    {// A level the other server says of one of this server's own structures comes back under its id here, and only
     // while this server's own export filter for that link still gives the structure.
        Server a("north"),b("south");
        auto bea=json::parse(b.w.signIn("bea","Bea","g").body).get("session").get("token").string();
        auto made=b.w.call(bea,"createObject",R"({"t":"l","q":226,"px":9,"py":2,"pz":3})",Now);CHECK(made.status==200);
        const auto own=json::parse(made.body).get("id").string();
        a.w.importObjects(b.w.exportObjects(b.c.exportFilter,a.w.serverId(),Now),a.c.importFilter,true,Now);
        auto objects=a.w.snapshot().get("objects").items();CHECK(objects.size()==1);const auto there=objects[0].get("id").string();
        CHECK(a.say(event("level",linkedLevelKey(there),2))==200);
        auto p=b.pullFrom(a,b.c);CHECK(p.poll(Now)&&has(b.read(),"level",linkedLevelKey(own),2));
        auto c=b.c;c.exportFilter=parseFilter("none");auto q=b.pullFrom(a,c);CHECK(q.poll(Now+1)&&!has(b.read(Now+1),"level",linkedLevelKey(own),2));
    }
    {Server a("north"),b("south");for(size_t i=0;i<LinkEventPage+1;++i)CHECK(a.say(event("mule",int64_t(i)))==200);
        auto p=b.pullFrom(a,b.c);CHECK(p.poll(Now)&&size(b.read())==LinkEventPage+1);
        // Polls are transactional: corruption or a changed source on page two keeps the earlier snapshot intact.
        unsigned calls=0;EventPuller changed(b.w,b.c,[&](const std::string& ask,std::string& out){auto r=a.raw(ask);auto d=json::parse(r.body);if(++calls==2)d.set("version","another-version");out=d.dump();return true;});
        CHECK(!changed.poll(Now+1)&&size(b.read())==LinkEventPage+1);
        EventPuller bad(b.w,b.c,[&](const std::string&,std::string& out){out=R"({"format":1,"kind":"coop-world-events","server":"north","version":"v","events":[{}],"next":1,"more":false})";return true;});CHECK(!bad.poll(Now));
        // A key stays pinned to the first server it described, even after a restart.
        Server other("third");bool swap=false;EventPuller pin(b.w,b.c,[&](const std::string& ask,std::string& out){auto r=(swap?other:a).raw(ask);out=r.body;return r.status==200;});
        CHECK(pin.poll(Now));swap=true;CHECK(!pin.poll(Now+1));
        // A full, valid empty snapshot withdraws this link's records, without touching another link or local state.
        auto c=b.c;c.name="other";auto own=b.pullFrom(other,c);CHECK(other.say(event("gazer"))==200&&own.poll(Now));
        auto empty=a.c;empty.eventExport=parseEventFilter("rain");Front front(a.w,"secret",{empty});EventPuller clear(b.w,b.c,[&](const std::string& ask,std::string& out){Request r;r.method="POST";r.target="/secret/link/events";r.body=ask;r.headers["authorization"]="Link pair-secret";auto v=front.handle(r,Now);out=v.body;return v.status==200;});CHECK(clear.poll(Now)&&size(b.read())==1);
    }
    if(!failures)std::puts("linked events checks passed");
    return failures?1:0;
}
