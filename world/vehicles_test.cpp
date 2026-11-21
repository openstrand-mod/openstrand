// Vehicles left for the others (world.h vehicleSay, vehicleRead; README "Vehicles left for the others") through the HTTP
// surface: with the notice token only; a vehicle one player leaves is listed to the others (never to him) with its kind,
// look, place and rotation, until someone takes it (the first take wins, never his own), its owner drives it back (only
// he), or a week passes; a player has at most four lying, the oldest goes; the world file keeps them; the rule `cargo`
// off shares none.
#include "front.h"
#include "api.h"
#include "idtag.h"
#include <algorithm>
#include <cstdio>
using namespace world;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"vehicles oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static unsigned counter=0;
constexpr int64_t Now=1800000000;
struct Server {
    World w;Front f;int64_t now=Now;
    explicit Server(const char* preset="friends",std::vector<const char*> settings={}):w([]{return "tok"+std::to_string(++counter);}),f(w,"s3cret"){
        Policy p=presetPolicy(preset);p.identity="none";for(auto s:settings)setPolicy(p,s);w.setPolicy(p);w.setName("North");}
    Reply raw(const char* method,const std::string& target,const std::string& body="",std::map<std::string,std::string> headers={}){
        Request r;r.method=method;r.target=target;r.body=body;r.headers=std::move(headers);r.headers["host"]="10.0.0.2:8089";return f.handle(r,now);}
    std::string token(const std::string& key){auto r=raw("POST","/s3cret/coop/notice-token","{\"player\":\""+key+"\"}");CHECK(r.status==200);
        return r.status==200?json::parse(r.body).get("token").string():std::string();}
    std::string signIn(const std::string& key,const std::string& name){return json::parse(w.signIn(key,name,"g").body).get("session").get("token").string();}
    Reply say(const std::string& t,const std::string& body){return raw("POST","/s3cret/coop/vehicles",body,{{"x-coop-token",t}});}
    json::Value read(const std::string& t,const std::string& since=""){auto r=raw("GET","/s3cret/coop/vehicles"+(since.empty()?std::string():"?since="+since),"",{{"x-coop-token",t}});
        CHECK(r.status==200);return r.status==200?json::parse(r.body):json::Value();}
    std::string park(const std::string& t,double x=1030.5,int kind=2){
        auto r=say(t,"{\"op\":\"park\",\"kind\":"+std::to_string(kind)+",\"variant\":0,\"paint\":71,\"x\":"+std::to_string(x)
                   +",\"y\":-490.25,\"z\":156,\"rot\":[0,-1,0,1,0,0,0,0,1],\"area\":226,\"pid\":281474976710657}");
        CHECK(r.status==200);return r.status==200?json::parse(r.body).get("id").string():std::string();}
};
static std::vector<std::string> ids(const json::Value& d,const char* field="vehicles"){
    std::vector<std::string> out;for(auto& o:d.get(field).items())out.push_back(o.isString()?o.string():o.get("id").string());std::sort(out.begin(),out.end());return out;}
static std::string op(const char* what,const std::string& id){return std::string("{\"op\":\"")+what+"\",\"id\":\""+id+"\"}";}
static void parking(){
    Server s;
    s.signIn("ann","Ann");s.signIn("bob","Bob");s.signIn("cid","Cid");auto ta=s.token("ann"),tb=s.token("bob"),tc=s.token("cid");
    // The token is the only way in; a malformed park is refused.
    CHECK(s.raw("GET","/s3cret/coop/vehicles").status==403&&s.say("nope","{}").status==403);
    CHECK(s.raw("PUT","/s3cret/coop/vehicles","",{{"x-coop-token",tb}}).status==404);
    CHECK(s.say(ta,"{").status==400&&s.say(ta,R"({"op":"drive"})").status==400);
    CHECK(s.say(ta,R"({"op":"park","kind":3,"x":1,"y":2,"z":3,"rot":[1,0,0,0,1,0,0,0,1]})").status==400);   // the speed car: no
    CHECK(s.say(ta,R"({"op":"park","kind":2,"x":1,"y":2,"z":3})").status==400);                             // no rotation
    CHECK(s.say(ta,R"({"op":"park","kind":2,"x":1,"y":2,"z":3,"rot":[1,0,0,0,9,0,0,0,1]})").status==400);   // not a rotation
    CHECK(s.say(ta,R"({"op":"park","kind":2,"variant":64,"x":1,"y":2,"z":3,"rot":[1,0,0,0,1,0,0,0,1]})").status==400);
    auto first=s.read(tb);
    CHECK(first.get("on").boolean()&&first.get("full").boolean()&&ids(first).empty()&&first.get("wait_ms").integer()==VehicleWaitMs);
    const std::string v1=first.get("version").string();
    // Ann leaves her truck: an id of this server back; Bob and Cid read it with everything a game needs, Ann does not.
    auto y1=s.park(ta);
    CHECK(y1.size()==idtag::IdChars&&y1[0]=='y');
    auto d=s.read(tb,v1);CHECK(!d.get("full").boolean(true)&&ids(d)==std::vector<std::string>{y1});
    if(d.get("vehicles").items().size()==1){auto& v=d.get("vehicles").items()[0];
        CHECK(v.get("kind").integer()==2&&v.get("variant").integer()==0&&v.get("paint").integer()==71&&v.get("x").real()==1030.5&&v.get("y").real()==-490.25
              &&v.get("z").real()==156&&v.get("area").integer()==226&&v.get("pid").integer()==281474976710657LL&&v.get("rot").items().size()==9
              &&v.get("rot").items()[1].real()==-1&&v.get("rot").items()[3].real()==1);}
    CHECK(ids(s.read(ta)).empty()&&ids(s.read(tc))==std::vector<std::string>{y1});
    // Her own: she cannot take it; Bob cannot drive it back.
    CHECK(s.say(ta,op("take",y1)).status==409&&s.say(tb,op("back",y1)).status==403);
    // Bob takes it first; Cid's take comes too late, and so does Ann's back; the others read it as removed, once.
    const std::string v2=d.get("version").string();
    CHECK(s.say(tb,op("take",y1)).status==200);
    CHECK(s.say(tc,op("take",y1)).status==409&&s.say(ta,op("back",y1)).status==409);
    auto gone=s.read(tc,v2);CHECK(ids(gone).empty()&&ids(gone,"removed")==std::vector<std::string>{y1});
    CHECK(ids(s.read(tc,gone.get("version").string()),"removed").empty()&&ids(s.read(tc)).empty());
    // Ann leaves her bike; she drives it again: it goes from the others' worlds.
    auto y2=s.park(ta,10,1);const std::string v3=s.read(tb).get("version").string();
    CHECK(s.say(ta,op("back",y2)).status==200&&ids(s.read(tb,v3),"removed")==std::vector<std::string>{y2}&&ids(s.read(tb)).empty());
    // At most four of one player lie here: a fifth takes his oldest away.
    std::vector<std::string> mine;for(int i=0;i<4;++i){s.now+=1;mine.push_back(s.park(ta,100+i));}
    const std::string v4=s.read(tb).get("version").string();
    s.now+=1;auto y7=s.park(ta,200);
    auto five=s.read(tb,v4);CHECK(ids(five)==std::vector<std::string>{y7}&&ids(five,"removed")==std::vector<std::string>{mine[0]});
    CHECK(ids(s.read(tb)).size()==VehiclesPerPlayer);
    // The world file keeps them, every field.
    World again([]{return std::string("t");});again.restore(s.w.snapshot());
    CHECK(again.snapshot().get("vehicles").items().size()==VehiclesPerPlayer);
    {Front f2(again,"s3cret");Request r;r.method="GET";r.target="/s3cret/coop/vehicles";r.headers["host"]="10.0.0.2:8089";
     auto t=json::parse(f2.handle([&]{Request n;n.method="POST";n.target="/s3cret/coop/notice-token";n.body="{\"player\":\"bob\"}";n.headers["host"]="10.0.0.2:8089";return n;}(),s.now).body).get("token").string();
     r.headers["x-coop-token"]=t;auto back=json::parse(f2.handle(r,s.now).body);CHECK(ids(back)==ids(s.read(tb)));
     for(auto& v:back.get("vehicles").items())CHECK(v.get("paint").integer()==71&&v.get("rot").items().size()==9&&v.get("rot").items()[1].real()==-1&&v.get("pid").integer()==281474976710657LL);}
    // A week later nobody took them: they go, and readers are told.
    const std::string v5=s.read(tb).get("version").string();
    s.now+=VehicleKeepSeconds+2;ta=s.token("ann");tb=s.token("bob");auto old=s.read(tb,v5);CHECK(ids(old).empty()&&ids(old,"removed").size()==VehiclesPerPlayer);
    // The rule `cargo` off: nothing left is taken, nothing is listed.
    Server off("friends",{"cargo=off"});off.signIn("cid","Cid");auto to=off.token("cid");
    CHECK(off.say(to,R"({"op":"park","kind":2,"x":1,"y":2,"z":3,"rot":[1,0,0,0,1,0,0,0,1]})").status==403);
    auto r=off.raw("GET","/s3cret/coop/vehicles","",{{"x-coop-token",to}});CHECK(r.status==200&&!json::parse(r.body).get("on").boolean(true));
}
int main(){
    parking();
    if(failures){std::fprintf(stderr,"%u vehicles oracle failures\n",failures);return 1;}
    std::puts("vehicles oracles passed");return 0;
}
