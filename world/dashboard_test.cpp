// Dashboard access and privacy through the same HTTP surface as a browser.
#include "front.h"
#include "api.h"
#include <cctype>
#include <cstdio>
using namespace world;namespace id=world::identity;
static unsigned failures=0,counter=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"dashboard oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
struct Server {
    World w{[]{return "token"+std::to_string(++counter);}};Front f{w,"secret"};int64_t now=1800000000;
    id::Keys owner=id::makeKeys(),ann=id::makeKeys(),bob=id::makeKeys();
    Server(){w.setOwner(id::account(owner.pub));auto p=w.policy();setPolicy(p,"identity=keys");w.setPolicy(p);session(ann,"Ann");session(bob,"Bob");}
    std::string session(const id::Keys& keys,const std::string& name){auto ticket=w.apiTicket(id::account(keys.pub),now,name).get("ticket").string();
        auto r=w.signInTicket(ticket,"","g",now);CHECK(r.status==200);return json::parse(r.body).get("session").get("token").string();}
    Reply raw(const std::string& method,const std::string& path,const std::string& token="",const std::string& body=""){
        return f.handle({method,path,body,{{"x-coop-token",token}}},now);}
    Reply signedCall(const id::Keys& keys,const std::string& method="GET",const std::string& call="dashboard"){
        const std::string path="/secret/coop/"+call;Request r{method,path,"",{}};
        for(auto h:id::signRequest(keys,method,path,w.serverId(),"",now,id::newNonce())){for(auto& c:h.first)c=char(std::tolower(static_cast<unsigned char>(c)));r.headers[h.first]=h.second;}
        return f.handle(r,now);}
    std::string mint(const id::Keys& keys){auto r=signedCall(keys,"POST","dashboard-token");CHECK(r.status==200);return json::parse(r.body).get("token").string();}
    Reply read(const std::string& t){return raw("GET","/secret/coop/dashboard",t);}
    void set(const char* text){auto p=w.policy();setPolicy(p,text);w.setPolicy(p);}
    json::Value doc(const std::string& t){auto r=read(t);CHECK(r.status==200);return json::parse(r.body);}
};
int main(){
    Server s;const auto owner=s.mint(s.owner);
    CHECK(s.read("").status==403&&s.read("wrong").status==403);
    CHECK(s.signedCall(s.ann).status==403&&s.signedCall(s.bob).status==403);
    CHECK(s.signedCall(s.ann,"POST","dashboard-token").status==403);
    CHECK(s.raw("POST","/secret/coop/dashboard-token").status==403);
    CHECK(s.raw("GET","/coop/dashboard",owner).status==404);
    CHECK(s.raw("POST","/secret/coop/dashboard",owner).status!=200);
    CHECK(s.raw("GET","/secret/dashboard").contentType=="text/html; charset=utf-8");
    auto js=s.raw("GET","/secret/dashboard.js");CHECK(js.status==200&&js.contentType=="text/javascript; charset=utf-8");
    CHECK(js.body.find("textContent")!=std::string::npos&&js.body.find("innerHTML")==std::string::npos);
    // The group story section: the same page, its own poll of the story state, and the order title as the game writes it.
    CHECK(s.raw("GET","/secret/dashboard").body.find("<h2>Group story</h2>")!=std::string::npos);
    CHECK(js.body.find("coop/story-state")!=std::string::npos&&js.body.find("No shared story order.")!=std::string::npos);
    CHECK(js.body.find("[Order No. ")!=std::string::npos);   // MUTANT_DASH_STORY_TITLE: the title is only the kind
    // The job editor's script: served like the page's, text only, no storage, no external fetch; the page loads it after the dashboard's.
    auto editor=s.raw("GET","/secret/dashboard-editor.js");CHECK(editor.status==200&&editor.contentType=="text/javascript; charset=utf-8");
    CHECK(editor.body.find("JobEditorCore")!=std::string::npos&&editor.body.find("innerHTML")==std::string::npos&&editor.body.find("localStorage")==std::string::npos);
    CHECK(editor.body.find("eval(")==std::string::npos&&editor.body.find("https://")==std::string::npos&&editor.body.find("document.write")==std::string::npos);
    CHECK(s.raw("GET","/secret/dashboard").body.find("./dashboard-editor.js")!=std::string::npos&&s.raw("POST","/secret/dashboard-editor.js").status==404);
    CHECK(s.raw("GET","/secret/coop/dashboard?token="+owner).status==403);
    CHECK(s.signedCall(s.owner).status==200);
    s.set("dashboard=players");auto ann=s.mint(s.ann),bob=s.mint(s.bob);
    CHECK(s.read(ann).status==200&&s.read(bob).status==200);
    CHECK(s.signedCall(id::makeKeys(),"POST","dashboard-token").status==403);
    CHECK(s.read(json::parse(s.w.apiNoticeToken(id::account(s.bob.pub),s.now).dump()).get("token").string()).status==200);
    s.f.dashboardHealth=[]{auto v=json::Value::object();v.set("connections",3);return v;};
    Spot spot;spot.x=12.5;spot.y=20;spot.z=3;spot.at=s.now;spot.name="Bob";spot.area=226;s.w.noteSpot(id::relayId(s.bob.pub),spot);s.w.setOnline({"Ann","Bob"});
    const std::string account=id::account(s.ann.pub);
    auto notice=json::parse(s.w.apiNoticeToken(account,s.now).dump()).get("token").string();
    CHECK(s.raw("POST","/secret/coop/chat",notice,R"({"text":"hello <script>"})").status==200);
    CHECK(s.raw("POST","/secret/coop/events",notice,R"({"kind":"mule","key":3,"value":1})").status==200);
    const auto session=s.session(s.ann,"Ann");
    auto make=[&](int x){auto r=s.w.call(session,"createObject","{\"t\":\"b\",\"q\":226,\"px\":"+std::to_string(x)+",\"py\":2000,\"pz\":300,\"exp\":2,\"secret\":\"192.0.2.1 steam-id\"}",s.now);CHECK(r.status==200);return json::parse(r.body).get("id").string();};
    const auto object=make(1250);uint64_t hash=1469598103934665603ull;for(unsigned char c:object){hash^=c;hash*=1099511628211ull;}
    CHECK(s.raw("POST","/secret/coop/events",notice,"{\"kind\":\"level\",\"key\":"+std::to_string(hash&((uint64_t(1)<<52)-1))+",\"value\":3}").status==200);
    auto d=s.doc(bob);CHECK(d.get("players").items().size()==2&&d.get("positions").items().size()==1&&d.get("structures").items().size()==1);
    CHECK(d.get("structures").items()[0].get("level").integer()==3&&d.get("structures").items()[0].get("x").real()==12.5);
    CHECK(d.get("health").get("connections").integer()==3&&d.get("chat").items().size()==1&&d.get("events").items().size()==2);
    auto text=d.dump();CHECK(text.find(account)==std::string::npos&&text.find(notice)==std::string::npos&&text.find("192.0.2.1")==std::string::npos&&text.find("steam-id")==std::string::npos);
    s.set("offer_builds=no");make(1500);CHECK(s.doc(bob).get("structures").items().size()==1&&s.doc(owner).get("structures").items().size()==2);
    s.w.apiSetFriends(id::account(s.bob.pub),{}, {},"nobody");CHECK(s.doc(bob).get("positions").items().empty());
    s.w.apiSetFriends(id::account(s.bob.pub),{}, {},"everyone");
    s.set("enemies=off");CHECK(s.doc(owner).get("events").items().size()==1);s.set("enemies=on");
    s.set("map=off");s.set("chat=off");d=s.doc(owner);CHECK(d.get("positions").items().empty()&&d.get("chat").items().empty());
    s.set("map=on");s.now+=MapFreshSeconds+1;CHECK(s.doc(owner).get("positions").items().empty());
    s.set("dashboard=owner");CHECK(s.read(bob).status==403&&s.read(owner).status==200);
    s.set("dashboard=off");CHECK(s.read(owner).status==403&&s.signedCall(s.owner).status==403&&s.signedCall(s.owner,"POST","dashboard-token").status==403);
    s.set("dashboard=players");auto replacement=s.mint(s.ann);CHECK(s.read(ann).status==403&&s.read(replacement).status==200);
    s.w.kick(playerId(account));CHECK(s.read(replacement).status==403);
    auto expired=s.mint(s.bob);s.now+=NoticeTokenUnusedSeconds+1;CHECK(s.read(expired).status==403);
    auto idle=s.mint(s.bob);CHECK(s.read(idle).status==200);s.now+=NoticeTokenIdleSeconds+1;CHECK(s.read(idle).status==403);
    s.now+=EventKeepSeconds;
    CHECK(s.doc(idle=s.mint(s.bob)).get("events").items().size()==1); // MULE expired, level retained
    s.w.ban(playerId(id::account(s.bob.pub)),true);CHECK(s.read(idle).status==403&&s.signedCall(s.bob,"POST","dashboard-token").status==403);
    auto snapshot=s.w.snapshot();CHECK(snapshot.dump().find(idle)==std::string::npos);
    s.w.restore(snapshot);CHECK(s.read(owner).status==403);
    World restored;restored.restore(snapshot);CHECK(restored.policy().dashboard=="players");
    CHECK(restored.dashboardRead(bob,"",s.now,json::Value::object()).status==403);
    auto p=s.w.policy();bool refused=false;try{setPolicy(p,"dashboard=everyone");}catch(const std::exception&){refused=true;}CHECK(refused);
    if(!failures)std::puts("dashboard checks passed");
    return failures?1:0;
}
