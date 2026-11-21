// Fake construction lists and the real strand API in process: no game, sockets or Windows programs.
#include "front.h"
#include "../mod/zipline_levels.h"
#include "../mod/ziplines_fixture.h"
#include <cstdio>
using namespace world;
static unsigned failures=0,counter=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"ziplines world oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
struct Server {
    World w{[]{return "tok"+std::to_string(++counter);}};Front front{w,"ziptest"};int64_t now=1800000000;
    Server(){auto p=presetPolicy("friends");p.identity="none";p.build="everyone";p.enemies="off";w.setPolicy(p);}
    std::string session(const char* name){return json::parse(w.signIn(name,name,"g").body).get("session").get("token").string();}
    std::string token(const char* name){Request r;r.method="POST";r.target="/ziptest/coop/notice-token";
        r.body=std::string("{\"player\":\"")+name+"\"}";auto got=front.handle(r,now);CHECK(got.status==200);return json::parse(got.body).get("token").string();}
    std::string make(const std::string& session,int x){auto r=w.call(session,"createObject","{\"t\":\"z\",\"q\":226,\"px\":"+std::to_string(x)+",\"py\":0,\"pz\":0}",now);
        CHECK(r.status==200);return json::parse(r.body).get("id").string();}
};
struct Game {
    Server& server;std::string token,since;mod::ziplines::Sandbox memory;mod::ziplines::Keeper keeper;mod::ziplines::Levels levels;
    Game(Server& s,std::string t):server(s),token(std::move(t)){}
    void step(bool gated=false){
        auto r=server.w.eventRead(token,since,server.now);CHECK(r.status==200);auto a=mod::groupevents::parse(r.body);
        CHECK(a.read&&!a.on);since=a.version;levels.hear({a});if(gated)return;
        for(auto& l:levels.step(memory.all))CHECK(memory.raise(l.object,l.level));
        auto plan=keeper.step(memory.all,mod::ziplines::check(memory.all));auto api=memory.api();
        for(auto p:plan.unlink)CHECK(api.unlink(p.from,p.to));
        for(auto p:plan.link)CHECK(api.link(p.from,p.to));
        for(auto& l:plan.say){auto said=server.w.eventSay(token,mod::groupevents::body({"level",mod::groupevents::levelKey(l.online),l.level}),server.now);CHECK(said.status==200);}
    }
    uint32_t level(unsigned slot){auto* z=memory.find(mod::ziplines::Sandbox::record(slot));return z?z->level:0;}
    bool linked(unsigned from,unsigned to){auto* z=memory.find(mod::ziplines::Sandbox::record(from));if(!z)return false;
        return std::find(z->links.begin(),z->links.end(),mod::ziplines::Sandbox::record(to))!=z->links.end();}
};
int main(){
    Server s;auto sa=s.session("ann"),sb=s.session("bob");Game a{s,s.token("ann")},b{s,s.token("bob")};
    const auto za=s.make(sa,0),zb=s.make(sb,200);CHECK(!za.empty()&&!zb.empty()&&za!=zb);
    auto served=s.w.built(b.token,"",s.now);CHECK(served.status==200);auto doc=json::parse(served.body);
    CHECK(doc.get("objects").items().size()==1&&doc.get("objects").items()[0].get("id").string()==za&&doc.get("objects").items()[0].get("t").string()=="z");
    const auto version=doc.get("version").string();
    a.memory.put(1,za.c_str(),1,2,0,2);a.memory.put(2,zb.c_str(),2,1,200,2);
    a.step();b.step();b.step(); // level arrives before the receiver has any constructions
    b.memory.put(1,za.c_str(),2,1,0,2);b.memory.put(2,zb.c_str(),1,1,200,2);
    b.memory.put(3,za.c_str(),1,1,1000,2); // same id on a save's own object: never raised
    b.step(true);CHECK(b.level(1)==1);b.step();b.step();a.step();
    CHECK(b.level(1)==2&&b.level(3)==1);CHECK(a.linked(1,2)&&a.linked(2,1)&&b.linked(1,2)&&b.linked(2,1));
    auto echo=mod::groupevents::parse(s.w.eventRead(a.token,"",s.now).body);CHECK(echo.read&&echo.events.empty());
    a.memory.find(mod::ziplines::Sandbox::record(1))->level=3;a.step();b.step();CHECK(b.level(1)==3);
    // A new player reads the stored level, also before the corresponding construction arrives.
    s.session("cee");Game c{s,s.token("cee")};c.step();c.memory.put(1,za.c_str(),2,1,0,2);c.step();CHECK(c.level(1)==3);
    // Real deletion reaches the built stream; the fake receiving game's inactive target must leave its neighbour's list.
    CHECK(s.w.call(sa,"deleteObject","{\"id\":\""+za+"\"}",s.now).status==200);
    auto gone=json::parse(s.w.built(b.token,version,s.now).body).get("removed").items();CHECK(gone.size()==1&&gone[0].string()==za);
    b.memory.find(mod::ziplines::Sandbox::record(1))->state=0;b.step();b.step();CHECK(!b.linked(2,1));
    if(failures)return 1;
    std::puts("ziplines world: uploads, levels with enemies off, late copies, no echo, links and removal pass");return 0;
}
