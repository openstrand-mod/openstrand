#include "front.h"
#include "api.h"
#include <cstdio>
using namespace world;using json::Value;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"stats oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
static unsigned sequence=0;
struct Server {
    World w;Front f;int64_t now=1800000000;std::string a,b,session;
    Server():w([]{return "token"+std::to_string(++sequence);}),f(w,"secret"){
        auto auth=json::parse(w.signIn("a","Ann","g").body);session=auth.get("session").get("token").string();
        w.signIn("b","Bob","g");a=w.apiNoticeToken("a",now).get("token").string();b=w.apiNoticeToken("b",now).get("token").string();
    }
    Reply read(const std::string& token,const char* method="GET",const char* path="/secret/coop/stats"){Request r;r.method=method;r.target=path;r.headers["x-coop-token"]=token;return f.handle(r,now);}
    int64_t own(stats::Stat stat){auto doc=json::parse(read(a).body);return doc.get("boards").items()[stat].get("me").get("value").integer(-1);}
};
int main(){
    {stats::Totals t;t.add(stats::LikesGiven,stats::MaxTotal);t.add(stats::LikesGiven,stats::MaxTotal);CHECK(t.values[stats::LikesGiven]==stats::MaxTotal);
        for(int i=0;i<500;++i){t.once("mule:"+std::to_string(i),1);}
        CHECK(t.recent.size()==stats::RecentMax);
        auto doc=t.snapshot();stats::Totals back;back.restore(doc);CHECK(back.values==t.values&&back.recent==t.recent);
        doc.set("likes_given",-1);bool bad=false;try{back.restore(doc);}catch(const std::exception&){bad=true;}CHECK(bad);
        for(auto event:{"order","unit","mule","level"}){stats::Totals n;int value=std::string(event)=="mule"?0:1;n.event(event,42,3,value);auto before=n.values;n.event(event,42,3,value);CHECK(n.values==before);stats::Totals saved;saved.restore(n.snapshot());saved.event(event,42,3,value);CHECK(saved.values==before);}
    }
    {stats::Totals t;stats::Place prev;auto sample=[&](uint64_t ms,double x,uint16_t flags=0,uint32_t area=1){stats::travel(t,prev,{{x,0,0},ms,area,flags,true});};
        sample(1000,0);sample(2000,3);CHECK(t.values[stats::Walked]==300&&t.values[stats::Played]==1000);
        sample(2000,4);CHECK(t.values[stats::Walked]==300);sample(3000,300);CHECK(t.values[stats::Walked]==300);
        sample(10000,301);CHECK(t.values[stats::Played]==2000);sample(11000,302,0,2);CHECK(t.values[stats::Played]==2000);
        sample(12000,302,8,2);sample(13000,322,8,2);CHECK(t.values[stats::Driven]==2000);
        auto walked=t.values[stats::Walked];sample(14000,400,32,2);sample(15000,401,0,2);CHECK(t.values[stats::Walked]==walked);
    }
    {Server s;CHECK(s.read("").status==403&&s.read("bad").status==403);CHECK(s.read(s.a,"POST").status==404&&s.read(s.a,"GET","/coop/stats").status==404);CHECK(s.own(stats::Structures)==0);
        // Session token shape is read from the gateway's auth response, not assumed.
        auto auth=json::parse(s.w.signIn("a","Ann","g").body);s.session=auth.get("session").get("token").string();
        auto r=s.w.call(s.session,"createObject",R"({"t":"l","id":"l000000000001","q":200})",s.now);CHECK(r.status==200);
        s.w.call(s.session,"createObject",R"({"t":"l","id":"l000000000001","q":200})",s.now);CHECK(s.own(stats::Structures)==1);
        s.w.call(s.session,"devoteHighwayResources",R"({"ph":[{"ci":12,"ri":1,"n":23}]})",s.now);CHECK(s.own(stats::RoadMaterials)==23);
        s.w.call(s.session,"devoteHighwayResources",R"({"ph":[{"ci":12,"ri":1,"n":-1}]})",s.now);CHECK(s.own(stats::RoadMaterials)==23);
        s.w.eventSay(s.a,R"({"kind":"order","key":42,"party":4,"value":1})",s.now);s.w.eventSay(s.a,R"({"kind":"order","key":42,"party":4,"value":2})",s.now);CHECK(s.own(stats::Orders)==1&&s.own(stats::Deliveries)==1);
        s.w.eventSay(s.a,R"({"kind":"mule","key":42,"value":0})",s.now);s.w.eventSay(s.a,R"({"kind":"mule","key":42,"value":0})",s.now);CHECK(s.own(stats::Mules)==1);
        s.w.eventSay(s.a,R"({"kind":"level","key":42,"value":2})",s.now);CHECK(s.own(stats::Level2)==1);
        // The case ledger feeds the cargo statistics: a case put down in the world counts, one taken from it counts.
        s.a=s.w.apiNoticeToken("a",s.now,"",5).get("token").string();const auto& cargoToken=s.a;s.w.noteTravel(5,1,{0,0,0},0,uint64_t(s.now)*1000,s.now);
        auto say=[&](const std::string& body){return s.w.casesSay(cargoToken,body,s.now);};
        auto made=say(R"({"op":"make","ref":1,"hash":123,"item":5,"life":[1,1],"x":0,"y":0,"z":0,"yaw":0,"area":1,"where":"porter"})");CHECK(made.status==200&&s.own(stats::CargoPlaced)==0);
        const std::string crate=json::parse(made.body).get("case").get("id").string(),holder=json::parse(made.body).get("case").get("holder").string();
        CHECK(say(R"({"op":"put","where":"ground","x":0,"y":0,"z":0,"yaw":0,"area":1,"from":{"where":"porter","holder":")"+holder+R"("},"id":")"+crate+"\"}").status==200&&s.own(stats::CargoPlaced)==1);
        CHECK(say(R"({"op":"take","from":{"where":"ground","holder":""},"id":")"+crate+"\"}").status==200&&s.own(stats::CargoTaken)==1);
        CHECK(say(R"({"op":"take","from":{"where":"ground","holder":""},"id":")"+crate+"\"}").status!=200&&s.own(stats::CargoTaken)==1);
        auto bobAuth=json::parse(s.w.signIn("b","Bob","g").body);
        s.w.call(bobAuth.get("session").get("token").string(),"sendLike",R"({"oid":"l000000000001","lp":7,"lp2":2})",s.now);CHECK(s.own(stats::LikesReceived)==9);
        auto bobStats=json::parse(s.read(s.b).body);CHECK(bobStats.get("boards").items()[stats::LikesGiven].get("me").get("value").integer()==9);
        auto doc=s.w.snapshot();World back;back.restore(doc);CHECK(back.snapshot().get("players").items()[0].get("stats").get("structures_built").integer()==1);
        CHECK(back.snapshot().get("players").items()[0].get("stats").get("likes_received").integer()==9);
        auto old=doc;auto oldPlayers=Value::array();for(auto p:old.get("players").items()){p.erase("stats");oldPlayers.push(p);}old.set("players",oldPlayers);back.restore(old);CHECK(back.snapshot().get("players").items()[0].get("stats").get("structures_built").integer()==0);
        auto p=s.w.policy();setPolicy(p,"stats=own");s.w.setPolicy(p);auto d=json::parse(s.read(s.a).body);CHECK(!d.get("others").boolean());for(auto& b:d.get("boards").items())CHECK(b.get("leaders").items().empty()&&b.get("me").get("rank").integer()==0);
        s.now+=NoticeTokenIdleSeconds+1;CHECK(s.read(s.a).status==403);
        CHECK(presetPolicy("public").stats=="own"&&presetPolicy("solo").stats=="own");
    }
    {World w;auto keys=identity::makeKeys();const auto account=identity::account(keys.pub);auto token=w.apiNoticeToken(account,100).get("token").string();auto p=w.policy();setPolicy(p,"identity=keys");w.setPolicy(p);
        auto bob=identity::makeKeys();auto bobToken=w.apiNoticeToken(identity::account(bob.pub),100).get("token").string();
        const auto relay=identity::relayId(keys.pub);w.noteLike(relay,identity::relayId(bob.pub),1);w.noteLike(relay,identity::relayId(bob.pub),1);
        CHECK(json::parse(w.statsRead(token,101).body).get("boards").items()[stats::LikesGiven].get("me").get("value").integer()==1);
        CHECK(json::parse(w.statsRead(bobToken,101).body).get("boards").items()[stats::LikesReceived].get("me").get("value").integer()==1);w.noteTravel(relay,1,{0,0,0},0,1000);w.noteTravel(relay,1,{3,0,0},0,2000);
        auto d=json::parse(w.statsRead(token,101).body);CHECK(d.get("boards").items()[stats::Walked].get("me").get("value").integer()==300);
        w.noteTravel(relay+1,1,{3,0,0},0,3000);auto restored=w.snapshot();World back;back.restore(restored);back.noteTravel(relay,1,{300,0,0},0,3000);CHECK(json::parse(back.statsRead(token,102).body).get("boards").items()[stats::Walked].get("me").get("value").integer()==300);
    }
    {std::vector<stats::Player> players;for(int i=0;i<12;++i){stats::Player p;p.id=std::to_string(i);p.name="P";p.values[stats::Structures]=i;players.push_back(p);}auto doc=stats::leaderboard(players,"0",true);auto& b=doc.get("boards").items()[stats::Structures];CHECK(b.get("leaders").items().size()==stats::Top&&b.get("me").get("rank").integer()==12);CHECK(b.get("leaders").items()[0].get("value").integer()==11);}
    return failures?1:0;
}
