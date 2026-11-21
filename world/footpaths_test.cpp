// Footpaths walked together (README "Footpaths walked together"; footpaths.h, footpaths_world.h): a road the game
// uploads (createRoad) is stored in the game's shape and answered with its new id; a malformed one changes nothing; the
// game's road ask (findQpidObjects with `ro`) is answered with other players' walks that touch the asked location or
// areas, never the asker's own, of the asked data version, the most walked routes first, at most two walks of one route
// and at most the asked number; a road-only ask hands no objects; getRoadData hands the path only to whom it is shared;
// deleteRoads takes back only the asker's own; walks fade after the policy's days; a player keeps three walks of a route;
// the rule `footpaths` decides whose walks are shared; the mod's read counts new walks of others; withdrawal and the
// owner's removal take a player's walks; the world file keeps them.
#include "front.h"
#include "api.h"
#include <algorithm>
#include <cstdio>
using namespace world;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"footpath oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static unsigned counter=0;
constexpr int64_t Now=1800000000,Day=86400;
// Two of the game's locations (delivery terminals), the areas they stand in, and another route far off.
constexpr int64_t TerminalA=2101,TerminalB=2102,AreaA=226,AreaB=227,TerminalC=2301,TerminalD=2302,AreaC=230;
static const std::string Path="QUJDREVGR0hJSktMTU5PUFFSU1RVVldYWVo0NTY3ODk=";   // base64 of 32 bytes
struct Server {
    World w;Front f;int64_t now=Now;
    explicit Server(const char* preset="friends",std::vector<const char*> settings={}):w([]{return "tok"+std::to_string(++counter);}),f(w,"s3cret"){
        Policy p=presetPolicy(preset);p.identity="none";for(auto s:settings)setPolicy(p,s);w.setPolicy(p);}
    void rule(const char* setting){Policy p=w.policy();setPolicy(p,setting);w.setPolicy(p);}
    Reply raw(const char* method,const std::string& target,const std::string& body="",std::map<std::string,std::string> headers={}){
        Request r;r.method=method;r.target=target;r.body=body;r.headers=std::move(headers);r.headers["host"]="10.0.0.2:8089";return f.handle(r,now);}
    std::string token(const std::string& key){auto r=raw("POST","/s3cret/coop/notice-token","{\"player\":\""+key+"\"}");CHECK(r.status==200);
        return r.status==200?json::parse(r.body).get("token").string():std::string();}
    std::string signIn(const std::string& key,const std::string& name){return json::parse(w.signIn(key,name,"g").body).get("session").get("token").string();}
    // A walk through the game's own gateway path (POST <gateway>/e/createRoad).
    Reply walkRaw(const std::string& session,const std::string& body){return raw("POST","/s3cret/gate/e/createRoad",body,{{"authorization","Bearer "+session}});}
    static std::string road(int64_t from,int64_t to,int64_t sq,int64_t eq,int64_t ver=4,const std::string& data=Path){
        return "{\"sid\":"+std::to_string(from)+",\"eid\":"+std::to_string(to)+",\"aid\":22123,\"ver\":"+std::to_string(ver)+",\"len\":1234,\"hdif\":40,\"sq\":"+std::to_string(sq)
              +",\"eq\":"+std::to_string(eq)+",\"vq\":["+std::to_string(sq)+","+std::to_string(eq)+"],\"data\":\""+data+"\"}";}
    std::string walk(const std::string& session,int64_t from=TerminalA,int64_t to=TerminalB,int64_t sq=AreaA,int64_t eq=AreaB){
        auto r=walkRaw(session,road(from,to,sq,eq));CHECK(r.status==200);return r.status==200?json::parse(r.body).get("id").string():std::string();}
    json::Value ask(const std::string& session,int64_t q,const std::string& ro,const std::string& more=""){
        auto r=w.call(session,"findQpidObjects","{\"q\":"+std::to_string(q)+",\"aid\":22123,\"ro\":"+ro+more+"}",now);CHECK(r.status==200);
        return r.status==200?json::parse(r.body).get("n"):json::Value();}
    static std::string ro(int64_t rlid=-1,std::vector<int64_t> qe={},int64_t ct=10,int64_t ver=4,int64_t plid=-1){
        std::string e;for(auto q:qe)e+=(e.empty()?"":",")+std::to_string(q);
        return "{\"qe\":["+e+"],\"rlid\":"+std::to_string(rlid)+",\"plid\":"+std::to_string(plid)+",\"ver\":"+std::to_string(ver)+",\"ct\":"+std::to_string(ct)+"}";}
    std::vector<std::string> roads(const std::string& session,int64_t q,const std::string& r=ro()){
        std::vector<std::string> out;const json::Value n=ask(session,q,r);for(auto& x:n.get("ro").items())out.push_back(x.get("id").string());return out;}
    json::Value read(const std::string& token,const std::string& since=""){
        auto r=raw("GET","/s3cret/coop/footpaths"+(since.empty()?std::string():"?since="+since),"",{{"x-coop-token",token}});CHECK(r.status==200);
        return r.status==200?json::parse(r.body):json::Value();}
};
static const std::string Ann=playerId("ann"),Bob=playerId("bob");
static void uploads(){
    Server s;auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob");
    auto r=s.walkRaw(ann,Server::road(TerminalA,TerminalB,AreaA,AreaB));CHECK(r.status==200);
    auto a=json::parse(r.body);const std::string id=a.get("id").string();
    // The answer is the game's OTGCRoadResponse: its new id has the shape of the game's road ids ("o" and 22 characters).
    CHECK(id.size()==23&&id[0]=='o'&&a.get("uid").string()==id&&a.get("url").string().empty());
    CHECK(a.get("sid").integer()==TerminalA&&a.get("eid").integer()==TerminalB&&a.get("sq").integer()==AreaA&&a.get("eq").integer()==AreaB&&a.get("ver").integer()==4&&a.get("aid").integer()==22123);
    CHECK(a.get("cr").string()==Ann&&a.get("lp").integer()==0);
    // A malformed walk is refused whole and changes nothing.
    const std::string before=s.w.snapshot().dump();
    for(const std::string& bad:{std::string("{}"),Server::road(0,TerminalB,AreaA,AreaB),Server::road(TerminalA,-5,AreaA,AreaB),Server::road(TerminalA,TerminalB,AreaA,AreaB,-1),
                                Server::road(TerminalA,TerminalB,AreaA,AreaB,4,"not base64!"),Server::road(TerminalA,TerminalB,AreaA,AreaB,4,"QUJD"),
                                Server::road(TerminalA,TerminalB,AreaA,AreaB,4,std::string(footpaths::MaxDataChars+4,'A')),Server::road(TerminalA,TerminalB,AreaA,AreaB,4,"QUJDREVGR0hJSktMTU5PUFFSU1RVVldYWVo0NTY3OD=A"),
                                std::string("{\"sid\":1,\"eid\":2,\"vq\":[")+std::string(200,'1')+"],\"data\":\""+Path+"\"}",
                                std::string("{\"sid\":1,\"eid\":2,\"data\":\"")+Path+"\",\"vq\":\"x\"}"}){
        CHECK(s.walkRaw(ann,bad).status==400);}
    CHECK(s.w.snapshot().dump()==before);
    // No session, no walk.
    CHECK(s.walkRaw("nope",Server::road(TerminalA,TerminalB,AreaA,AreaB)).status==401);
    // The path is handed back unchanged, to another player and to its walker; an unknown id is 404.
    auto d=s.w.call(bob,"getRoadData","{\"id\":\""+id+"\"}",s.now);CHECK(d.status==200&&json::parse(d.body).get("data").string()==Path);
    CHECK(s.w.call(ann,"getRoadData","{\"id\":\""+id+"\"}",s.now).status==200);
    CHECK(s.w.call(bob,"getRoadData","{\"id\":\"o0000000000000000000000\"}",s.now).status==404);
}
static void asks(){
    Server s;auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob");
    const std::string id=s.walk(ann);
    // An object in the same area, to see that a road-only ask hands no objects.
    CHECK(s.w.call(ann,"createObject","{\"t\":\"l\",\"q\":226,\"px\":1,\"py\":2,\"pz\":3}",s.now).status==200);
    // Bob near the start, near the end, by the location, or by a far-end area: Ann's walk. The road-only ask: no objects.
    for(auto& r:{std::make_pair(AreaA,Server::ro()),std::make_pair(AreaB,Server::ro()),std::make_pair(int64_t(999),Server::ro(TerminalB)),std::make_pair(int64_t(999),Server::ro(-1,{AreaA}))}){
        auto n=s.ask(bob,r.first,r.second);
        CHECK(n.get("ro").items().size()==1&&n.get("ro").items()[0].get("id").string()==id&&n.get("ro").items()[0].get("cr").string()==Ann);
        CHECK(n.get("oa").isArray()&&n.get("oa").items().empty()&&n.get("m").isArray());}
    // Elsewhere, another data version, or no room asked: nothing.
    CHECK(s.roads(bob,AreaC).empty()&&s.roads(bob,AreaA,Server::ro(-1,{},10,5)).empty()&&s.roads(bob,AreaA,Server::ro(-1,{},0)).empty());
    // Never his own: Ann's game has her walk.
    CHECK(s.roads(ann,AreaA).empty());
    // An ask for objects and roads together answers both.
    auto both=s.ask(bob,AreaA,Server::ro(),",\"o\":{\"ct\":{\"l\":3}}");
    CHECK(both.get("ro").items().size()==1&&both.get("oa").items().size()==1);
    // An ask for objects alone gets no roads, as before.
    auto plain=s.w.call(bob,"findQpidObjects","{\"q\":226,\"o\":{\"ct\":{\"l\":3}}}",s.now);
    CHECK(plain.status==200&&json::parse(plain.body).get("n").get("ro").items().empty()&&json::parse(plain.body).get("n").get("oa").items().size()==1);
}
static void ranking(){
    Server s;std::map<std::string,std::string> who;
    for(auto n:{"ann","bob","carl","dan","eve"})who[n]=s.signIn(n,n);
    // The route between A and B was walked by three porters (Carl's the other way round), the route between C and D by
    // one, later.
    const std::string a1=s.walk(who["ann"]);s.now+=10;const std::string a2=s.walk(who["carl"],TerminalB,TerminalA,AreaB,AreaA);s.now+=10;const std::string a3=s.walk(who["dan"]);
    s.now+=100;const std::string c1=s.walk(who["eve"],TerminalC,TerminalD,AreaA,AreaC);
    // Bob: the busy route first, two walks of it (the newer first), then the other.
    auto got=s.roads(who["bob"],AreaA);
    CHECK(got.size()==3&&got[0]==a3&&got[1]==a2&&got[2]==c1);
    // One asked: one walk of the busy route. The prioritized location first.
    CHECK((s.roads(who["bob"],AreaA,Server::ro(-1,{},1))==std::vector<std::string>{a3}));
    CHECK(s.roads(who["bob"],AreaA,Server::ro(-1,{},10,4,TerminalD)).front()==c1);
    // Walks fade: a month on, the old busy route weighs less than a fresh walk (Eve walks C-D again), and past the
    // policy's days nothing old is handed or kept.
    s.now+=25*Day;const std::string c2=s.walk(who["eve"],TerminalC,TerminalD,AreaA,AreaC);
    got=s.roads(who["bob"],AreaA);CHECK(got.size()==4&&got[0]==c2);
    s.now+=6*Day;   // 31 days after the first walks, 6 after c2: only c2 is still fresh under footpath_days 30
    CHECK((s.roads(who["bob"],AreaA)==std::vector<std::string>{c2}));
    CHECK(s.w.call(who["bob"],"getRoadData","{\"id\":\""+a1+"\"}",s.now).status==404);
    // footpath_days 0: walks never fade.
    Server k("friends",{"footpath_days=0"});auto x=k.signIn("ann","Ann"),y=k.signIn("bob","Bob");const std::string old=k.walk(x);
    k.now+=400*Day;CHECK((k.roads(y,AreaA)==std::vector<std::string>{old}));
}
static void bounds(){
    Server s;auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob");
    // A player keeps his three newest walks of one route; another route is another.
    std::vector<std::string> ids;for(int i=0;i<5;++i){ids.push_back(s.walk(ann));s.now+=5;}
    const std::string other=s.walk(ann,TerminalC,TerminalD,AreaA,AreaC);
    for(int i=0;i<2;++i)CHECK(s.w.call(bob,"getRoadData","{\"id\":\""+ids[size_t(i)]+"\"}",s.now).status==404);
    for(int i=2;i<5;++i)CHECK(s.w.call(bob,"getRoadData","{\"id\":\""+ids[size_t(i)]+"\"}",s.now).status==200);
    CHECK(s.w.call(bob,"getRoadData","{\"id\":\""+other+"\"}",s.now).status==200);
    // At most MaxPerPlayer roads of one player: the oldest go.
    Server m;auto p=m.signIn("ann","Ann"),q=m.signIn("bob","Bob");std::string first;
    for(size_t i=0;i<footpaths::MaxPerPlayer+3;++i){auto id=m.walk(p,int64_t(10+i),int64_t(100000+i));if(i==0)first=id;m.now+=1;}
    CHECK(m.w.call(q,"getRoadData","{\"id\":\""+first+"\"}",m.now).status==404);
    CHECK(json::parse(m.w.snapshot().dump()).get("footpaths").items().size()==footpaths::MaxPerPlayer);
    // deleteRoads takes back his own only, under whatever key the ids come.
    const std::string mine=s.walk(ann,TerminalC,TerminalA,AreaC,AreaA),bobs=s.walk(bob,TerminalC,TerminalA,AreaC,AreaA);
    CHECK(s.w.call(ann,"deleteRoads","{\"ids\":[\""+mine+"\",\""+bobs+"\"]}",s.now).status==200);
    CHECK(s.w.call(bob,"getRoadData","{\"id\":\""+mine+"\"}",s.now).status==404&&s.w.call(ann,"getRoadData","{\"id\":\""+bobs+"\"}",s.now).status==200);
    CHECK(s.w.call(bob,"deleteRoads","{\"roads\":[{\"id\":\""+bobs+"\"}]}",s.now).status==200&&s.w.call(ann,"getRoadData","{\"id\":\""+bobs+"\"}",s.now).status==404);
}
static void policy(){
    Server s;auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob");const std::string id=s.walk(ann);
    s.rule("footpaths=nobody");
    CHECK(s.roads(bob,AreaA).empty()&&s.w.call(bob,"getRoadData","{\"id\":\""+id+"\"}",s.now).status==404);
    // His walk is still his: kept, and his game may fetch it.
    CHECK(s.w.call(ann,"getRoadData","{\"id\":\""+id+"\"}",s.now).status==200);
    s.rule("footpaths=members");CHECK(s.roads(bob,AreaA).empty());
    s.w.setPlayer(Ann,"member=yes");CHECK((s.roads(bob,AreaA)==std::vector<std::string>{id}));
    s.rule("footpaths=everyone");s.w.setPlayer(Ann,"member=no");CHECK((s.roads(bob,AreaA)==std::vector<std::string>{id}));
    // A banned player's walks are nobody's.
    s.w.ban(Ann,true);CHECK(s.roads(bob,AreaA).empty());s.w.ban(Ann,false);
    // The presets, and the settings' bounds.
    CHECK(presetPolicy("friends").footpaths=="everyone"&&presetPolicy("public").footpaths=="members"&&presetPolicy("solo").footpaths=="nobody");
    Policy p=presetPolicy("friends");
    for(const char* wrong:{"footpaths=all","footpaths=","footpath_days=-1","footpath_days=366","footpath_days=x"}){Policy before=p;bool threw=false;try{setPolicy(p,wrong);}catch(const std::exception&){threw=true;}CHECK(threw&&policyItems(p)==policyItems(before));}
    setPolicy(p,"footpath_days=7");CHECK(p.footpathDays==7&&[&]{auto it=policyItems(p);return std::find(it.begin(),it.end(),std::make_pair(std::string("footpath_days"),std::string("7")))!=it.end();}());
    CHECK(settingText("footpaths","members",0).size()>20&&settingText("footpath_days","0",0).find("never")!=std::string::npos);
}
static void reads(){
    Server s;auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob"),carl=s.signIn("carl","Carl");auto tb=s.token("bob"),ta=s.token("ann");
    CHECK(s.raw("GET","/s3cret/coop/footpaths").status==403&&s.raw("GET","/s3cret/coop/footpaths","",{{"x-coop-token","nope"}}).status==403);
    CHECK(s.raw("POST","/s3cret/coop/footpaths","",{{"x-coop-token",tb}}).status==404);
    s.walk(ann);
    auto d=s.read(tb);
    CHECK(d.get("format").integer()==1&&d.get("on").boolean()&&d.get("full").boolean()&&d.get("count").integer()==1&&d.get("wait_ms").integer()==FootpathWaitMs);
    CHECK(d.get("areas").items().size()==2&&d.get("areas").items()[0].integer()==AreaA&&d.get("areas").items()[1].integer()==AreaB);
    // Since that version: nothing new, then Carl's walk.
    auto e=s.read(tb,d.get("version").string());CHECK(!e.get("full").boolean()&&e.get("count").integer()==0);
    s.walk(carl,TerminalC,TerminalD,AreaC,AreaC);
    auto f=s.read(tb,e.get("version").string());CHECK(f.get("count").integer()==1&&f.get("areas").items().size()==1&&f.get("areas").items()[0].integer()==AreaC);
    // Ann's own walk is never counted for her; a version of another process reads everything again.
    CHECK(s.read(ta).get("count").integer()==1&&s.read(tb,"elsewhere-3").get("full").boolean());
    s.rule("footpaths=nobody");auto g=s.read(tb);CHECK(!g.get("on").boolean()&&g.get("count").integer()==0);
    (void)bob;
}
static void kept(){
    Server s;auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob");const std::string id=s.walk(ann);
    auto snap=s.w.snapshot();
    CHECK(snap.get("footpaths").items().size()==1&&snap.get("footpaths").items()[0].get("data").string()==Path);
    World r([]{return "tok"+std::to_string(++counter);});r.restore(json::parse(snap.dump()));
    CHECK(json::parse(r.snapshot().dump()).get("footpaths").dump()==snap.get("footpaths").dump());
    auto rb=json::parse(r.signIn("bob","Bob","g").body).get("session").get("token").string();
    auto n=json::parse(r.call(rb,"findQpidObjects","{\"q\":226,\"ro\":"+Server::ro()+"}",s.now).body).get("n");
    CHECK(n.get("ro").items().size()==1&&n.get("ro").items()[0].get("id").string()==id);
    // A world file with a bad walk is refused.
    for(auto change:{std::string("\"creator\":\"")+Ann+"\"",std::string("\"id\":\"")+id+"\"",std::string("\"data\":\"")+Path+"\""}){
        std::string text=snap.dump();auto at=text.find(change);CHECK(at!=std::string::npos);if(at==std::string::npos)continue;
        std::string broken=text;broken.replace(at,change.size(),change.substr(0,change.find(':')+1)+"\"x\"");
        World w2([]{return "t";});bool threw=false;try{w2.restore(json::parse(broken));}catch(const std::exception&){threw=true;}CHECK(threw);}
    // A world file from before has none.
    auto old=json::parse(snap.dump());old.erase("footpaths");World w3([]{return "t";});w3.restore(old);CHECK(!json::parse(w3.snapshot().dump()).has("footpaths"));
    // Withdrawing everything takes his walks; one object does not. The owner's removal takes them too.
    CHECK(s.w.call(ann,"createObject","{\"t\":\"l\",\"q\":226,\"px\":1,\"py\":2,\"pz\":3}",s.now).status==200);
    auto obj=json::parse(s.w.call(ann,"createObject","{\"t\":\"l\",\"q\":226,\"px\":5,\"py\":2,\"pz\":3}",s.now).body).get("id").string();
    s.w.withdraw(Ann,obj);CHECK(s.roads(bob,AreaA).size()==1);
    s.w.withdraw(Ann,"");CHECK(s.roads(bob,AreaA).empty());
    s.walk(ann);CHECK(s.roads(bob,AreaA).size()==1);s.w.removePlayer(Ann);CHECK(s.roads(bob,AreaA).empty());
}
int main(){
    uploads();asks();ranking();bounds();policy();reads();kept();
    if(failures){std::fprintf(stderr,"%u footpath oracle failures\n",failures);return 1;}
    std::puts("footpaths: uploads, asks, ranking and fading, bounds, policy, the mod's read and the world file hold");
    return 0;
}
