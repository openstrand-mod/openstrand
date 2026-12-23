// What other players built, read by each game while it plays (world.h built) through the HTTP surface: with the
// notice token only; every structure another player built here that this player may be handed on a first read, only
// what changed after a version of this process later, and the ids of what was removed or is no longer handed to him;
// never his own, never a kind the construction manager does not make (a sign), never what is held for its builder.
#include "front.h"
#include "api.h"
#include "idtag.h"
#include <algorithm>
#include <cstdio>
#include <sstream>
#include "../common/test_support.h"
using namespace world;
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
    Reply read(const std::string& token,const std::string& since=""){return raw("GET","/s3cret/coop/built"+(since.empty()?std::string():"?since="+since),"",{{"x-coop-token",token}});}
    json::Value doc(const std::string& token,const std::string& since=""){auto r=read(token,since);CHECK(r.status==200);return r.status==200?json::parse(r.body):json::Value();}
    std::string signIn(const std::string& key,const std::string& name){return json::parse(w.signIn(key,name,"g").body).get("session").get("token").string();}
    std::string make(const std::string& session,const char* type="l",int x=1){
        auto r=w.call(session,"createObject",std::string("{\"t\":\"")+type+"\",\"q\":226,\"px\":"+std::to_string(x)+",\"py\":2,\"pz\":3}",now);CHECK(r.status==200);
        return r.status==200?json::parse(r.body).get("id").string():std::string();}
    void remove(const std::string& session,const std::string& id){CHECK(w.call(session,"deleteObject","{\"id\":\""+id+"\"}",now).status==200);}
};
static std::vector<std::string> sorted(std::vector<std::string> v){std::sort(v.begin(),v.end());return v;}
static std::vector<std::string> ids(const json::Value& d,const char* field="objects"){
    std::vector<std::string> out;for(auto& o:d.get(field).items())out.push_back(o.isString()?o.string():o.get("id").string());return sorted(out);}
static void reads(){
    Server s;
    auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob");auto ta=s.token("ann"),tb=s.token("bob");
    // The token is the only way in: none, a write, or outside the prefix is refused.
    CHECK(s.raw("GET","/s3cret/coop/built").status==403);
    CHECK(s.raw("GET","/s3cret/coop/built","",{{"x-coop-token","nope"}}).status==403);
    CHECK(s.raw("POST","/s3cret/coop/built","",{{"x-coop-token",tb}}).status==400&&s.raw("PUT","/s3cret/coop/built","",{{"x-coop-token",tb}}).status==404);
    CHECK(s.raw("GET","/coop/built","",{{"x-coop-token",tb}}).status==404);
    // A first read: everything (nothing yet), the pace and a version to go on from.
    auto first=s.doc(tb);
    CHECK(first.get("format").integer()==1&&first.get("full").boolean()&&first.get("objects").items().empty()&&first.get("removed").items().empty());
    CHECK(first.get("wait_ms").integer()==BuiltWaitMs&&!first.get("more").boolean(true));
    const std::string v1=first.get("version").string();CHECK(!v1.empty());
    // Ann builds a ladder, a generator and a sign, Bob a ladder: Bob reads Ann's two structures, not the sign, not his own.
    auto l1=s.make(ann,"l",1),c1=s.make(ann,"c",2),t1=s.make(ann,"t",3),b1=s.make(bob,"l",4);
    auto d=s.doc(tb,v1);
    CHECK(!d.get("full").boolean(true)&&ids(d)==sorted({l1,c1})&&d.get("removed").items().empty());
    CHECK(ids(s.doc(ta))==std::vector<std::string>{b1});
    // Each as findQpidObjects answers it: this server's tagged id, the builder, the kind, the place.
    for(auto& o:d.get("objects").items()){
        CHECK(o.get("c").string()==playerId("ann"));
        CHECK(o.get("t").string()==(o.get("id").string()==l1?"l":"c"));
        CHECK(o.get("l").items().size()==3&&o.get("q").integer()==226);}
    CHECK(idtag::IdChars==l1.size());
    // Nothing new: nothing listed. A removed one: its id, once.
    const std::string v2=d.get("version").string();
    auto none=s.doc(tb,v2);CHECK(ids(none).empty()&&none.get("removed").items().empty()&&none.get("version").string()==v2);
    s.remove(ann,l1);
    auto gone=s.doc(tb,v2);CHECK(ids(gone).empty()&&ids(gone,"removed")==std::vector<std::string>{l1});
    CHECK(ids(s.doc(tb,gone.get("version").string()),"removed").empty());
    // A full read lists what stands now: the generator only.
    CHECK(ids(s.doc(tb))==std::vector<std::string>{c1});
    // Changed twice after a version (two likes, each stamps it again): listed once. Many removed meanwhile: still right.
    {const std::string v3=s.doc(tb).get("version").string();
     for(int i=0;i<2;++i)CHECK(s.w.call(bob,"sendLike","{\"oid\":\""+c1+"\",\"lp\":1}",s.now).status==200);
     CHECK(ids(s.doc(tb,v3))==std::vector<std::string>{c1});
     std::vector<std::string> made;for(int i=0;i<1500;++i)made.push_back(s.make(ann,"l",10+i));
     for(auto& id:made)s.remove(ann,id);
     auto after=s.doc(tb,v3);CHECK(!after.get("full").boolean(true)&&ids(after)==std::vector<std::string>{c1});}
    // A version of another process (a server started again) or a stamp from the future: everything again.
    CHECK(s.doc(tb,"0123456789abcdef-1").get("full").boolean());
    CHECK(s.doc(tb,v2+"999999").get("full").boolean());
    (void)t1;
}
// A game that is signed in to the game's own online service uploads nothing here: its mod says what the player built (world.h builtSay).
static void said(){
    Server s;const auto bob=s.signIn("bob","Bob");auto ta=s.token("ann"),tb=s.token("bob");   // Ann's game never signed in here
    auto say=[&](const std::string& token,const std::string& body){return s.raw("POST","/s3cret/coop/built",body,{{"x-coop-token",token}});};
    const std::string ladder="{\"id\":\"lAbCdEf123456\",\"t\":\"l\",\"px\":100,\"py\":-200,\"pz\":300,\"rx\":0,\"ry\":0,\"rz\":4500000,\"exp\":2,\"mt\":[{\"c\":\"zygo_someone\",\"n\":5}],\"c\":{\"tx\":\"hello\"}}";
    CHECK(say("nope","{\"format\":1}").status==403&&say(ta,"{").status==400&&say(ta,"{\"format\":2}").status==400);
    auto first=say(ta,"{\"format\":1,\"list\":true,\"objects\":["+ladder+",{\"id\":\"tAbCdEf123456\",\"t\":\"t\"},{\"id\":\"l1\",\"t\":\"l\"},{\"id\":\"cAbCdEf123456\",\"t\":\"l\"},7]}");
    CHECK(first.status==200);const auto a=json::parse(first.body);
    CHECK(ids(a,"taken")==std::vector<std::string>{"lAbCdEf123456"}&&a.get("refused").items().size()==4);   // a sign, two ids of another shape, no object
    CHECK(a.get("mine").items().size()==1&&a.get("mine").items()[0].get("l").items()[1].integer()==-200&&a.get("mine").items()[0].get("exp").integer()==2);
    // Bob's game is handed it as any other structure, under the id the service gave it; not to Ann, and with nothing but its place.
    auto d=s.doc(tb);CHECK(ids(d)==std::vector<std::string>{"lAbCdEf123456"}&&ids(s.doc(ta)).empty());
    CHECK(d.get("objects").items()[0].get("mt").items().empty()&&d.get("objects").items()[0].get("cm").items().empty()&&d.get("objects").items()[0].get("builder_name").isString());
    // Said again: the same one. Another player's id is refused, and nobody takes down what is not his or what a game uploaded.
    CHECK(json::parse(say(ta,"{\"format\":1,\"objects\":["+ladder+"]}").body).get("taken").items().size()==1&&ids(s.doc(tb)).size()==1);
    CHECK(json::parse(say(tb,"{\"format\":1,\"objects\":["+ladder+"]}").body).get("refused").items().size()==1);
    const std::string version=d.get("version").string();
    CHECK(say(tb,"{\"format\":1,\"gone\":[\"lAbCdEf123456\"]}").status==200&&ids(s.doc(tb)).size()==1);
    const auto own=s.make(bob,"l",9);
    CHECK(s.doc(ta).get("objects").items()[0].get("said").integer(0)==0&&d.get("objects").items()[0].get("said").integer(0)==1);   // whose ids they are
    auto bobs=json::parse(say(tb,"{\"format\":1,\"list\":true,\"gone\":[\""+own+"\"]}").body);
    CHECK(bobs.get("mine").items().empty()&&ids(s.doc(ta))==std::vector<std::string>{own});
    CHECK(say(ta,"{\"format\":1,\"gone\":[\"lAbCdEf123456\",5,\"lZZZZZZZZZZZZ\"]}").status==200);
    CHECK(ids(s.doc(tb,version),"removed")==std::vector<std::string>{"lAbCdEf123456"}&&ids(s.doc(tb)).empty());
    std::string many="{\"format\":1,\"objects\":[";for(size_t i=0;i<=BuiltSayMax;++i)many+=(i?",":"")+ladder;
    CHECK(say(ta,many+"]}").status==400);
    // What the server's rules hold back for its builder is held here too.
    Server m("friends",{"build=nobody"});auto mt=m.token("ann"),mb=m.token("bob");m.signIn("bob","Bob");
    CHECK(m.raw("POST","/s3cret/coop/built","{\"format\":1,\"objects\":["+ladder+"]}",{{"x-coop-token",mt}}).status==200&&ids(m.doc(mb)).empty());
}
static void held(){
    // Members only: Ann's builds are held for her, so Bob is never handed them; held after his version, it is listed
    // as removed (no longer handed), which his game takes as "not there".
    Server s("friends",{"build=members"});
    auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob");s.w.setPlayer(playerId("bob"),"member=yes");
    auto ta=s.token("ann"),tb=s.token("bob");
    const std::string v=s.doc(tb).get("version").string();
    auto a1=s.make(ann,"n",1),b1=s.make(bob,"n",2);
    auto d=s.doc(tb,v);CHECK(ids(d).empty()&&ids(d,"removed")==std::vector<std::string>{a1});
    CHECK(ids(s.doc(tb)).empty());
    CHECK(ids(s.doc(ta))==std::vector<std::string>{b1});
}
// The retired /coop/cargo: the route is gone, and an older world file's "cargo" section is ignored (the case ledger keeps cargo).
static void cargo(){
    Server s;
    auto ann=s.signIn("ann","Ann");(void)ann;auto ta=s.token("ann");
    CHECK(s.raw("GET","/s3cret/coop/cargo","",{{"x-coop-token",ta}}).status==404);
    CHECK(s.raw("POST","/s3cret/coop/cargo",R"({"op":"place","hash":5,"x":1,"y":2,"z":3})",{{"x-coop-token",ta}}).status==404);
    auto doc=s.w.snapshot();
    json::Value old=json::Value::array(),crate=json::Value::object();crate.set("id","k000000000001");crate.set("creator","ann");crate.set("hash",77);crate.set("x",1);crate.set("y",2);crate.set("z",3);crate.set("yaw",0);crate.set("area",0);crate.set("placed",1);old.push(crate);
    doc.set("cargo",old);
    World again([]{return std::string("t");});again.restore(doc);
    CHECK(!again.snapshot().has("cargo"));
    CHECK(presetPolicy("solo").cargo=="off"&&presetPolicy("friends").cargo=="on"&&presetPolicy("public").cargo=="on");
}
// What happens to the world's enemies (world.h eventSay, eventRead).
static void events(){
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");auto ta=s.token("ann"),tb=s.token("bob");
    auto say=[&](const std::string& t,const std::string& body){return s.raw("POST","/s3cret/coop/events",body,{{"x-coop-token",t}}).status;};
    auto read=[&](const std::string& t,const std::string& since=""){auto r=s.raw("GET","/s3cret/coop/events"+(since.empty()?std::string():"?since="+since),"",{{"x-coop-token",t}});
        CHECK(r.status==200);return r.status==200?json::parse(r.body):json::Value();};
    CHECK(s.raw("GET","/s3cret/coop/events").status==403&&say("nope","{}")==403);
    CHECK(say(ta,R"({"kind":"tank","key":1,"value":0})")==400&&say(ta,R"({"kind":"mule","key":1,"value":2000})")==400&&say(ta,"{")==400);
    auto first=read(tb);CHECK(first.get("on").boolean()&&first.get("events").items().empty()&&first.get("wait_ms").integer()==EventWaitMs);
    const std::string v1=first.get("version").string();
    CHECK(say(ta,R"({"kind":"mule","key":4503599627370495,"value":0})")==200&&say(ta,R"({"kind":"camp","key":77,"value":100})")==200);
    auto d=read(tb,v1);CHECK(d.get("events").items().size()==2&&!d.get("full").boolean(true));
    if(d.get("events").items().size()==2){auto& m=d.get("events").items()[0];CHECK(m.get("kind").string()=="mule"&&m.get("key").integer()==4503599627370495LL&&m.get("value").integer()==0);}
    CHECK(read(ta).get("events").items().empty());                          // never his own
    // The same MULE again (now asleep): one entry, the newest; listed again after the version.
    const std::string v2=d.get("version").string();
    CHECK(say(ta,R"({"kind":"mule","key":4503599627370495,"value":2})")==200);
    auto again=read(tb,v2);CHECK(again.get("events").items().size()==1&&again.get("events").items()[0].get("value").integer()==2);
    CHECK(read(tb).get("events").items().size()==2);
    // Timefall said for a cell lasts a minute (it is said again while it falls).
    {const std::string v3=read(tb).get("version").string();
     CHECK(say(ta,R"({"kind":"rain","key":123,"value":500})")==200);auto w=read(tb,v3).get("events").items();CHECK(w.size()==1&&w[0].get("kind").string()=="rain");
     s.now+=RainKeepSeconds+1;tb=s.token("bob");ta=s.token("ann");
     auto left=read(tb);bool gone=true;for(auto& e:left.get("events").items())if(e.get("kind").string()=="rain")gone=false;CHECK(gone);}
    // A boss replay started (key: mission and fight, value: the menu code) and its boss's life (permille) last five
    // minutes; under the enemies rule like the rest.
    {const std::string v4=read(tb).get("version").string();
     CHECK(say(ta,R"({"kind":"replay","key":1310785,"value":31})")==200&&say(ta,R"({"kind":"bosslife","key":335561216,"value":640})")==200);
     auto w=read(tb,v4).get("events").items();CHECK(w.size()==2);
     bool both=w.size()==2&&w[0].get("kind").string()!=w[1].get("kind").string();for(auto& e:w)both=both&&(e.get("kind").string()=="replay"||e.get("kind").string()=="bosslife");CHECK(both);
     CHECK(say(ta,R"({"kind":"bosslife","key":1,"value":1001})")==400);
     s.now+=ReplayKeepSeconds-10;tb=s.token("bob");ta=s.token("ann");CHECK(read(tb).get("events").items().size()==4);   // mule, camp, replay, bosslife
     s.now+=11;tb=s.token("bob");ta=s.token("ann");
     auto left=read(tb);bool gone=true;for(auto& e:left.get("events").items())if(e.get("kind").string()=="replay"||e.get("kind").string()=="bosslife")gone=false;CHECK(gone);
     // A hurt gazer's share (mod/bts.h GazerHp): a bosslife whose key has the gazer bit (1<<52) set, one entry per gazer, the latest value replaces,
     // read by the other player and not by the one who said it.
     {tb=s.token("bob");ta=s.token("ann");const std::string v5=read(tb).get("version").string();
      CHECK(say(ta,R"({"kind":"bosslife","key":4503599635370315,"value":700})")==200&&say(ta,R"({"kind":"bosslife","key":4503599635370315,"value":400})")==200);
      auto g=read(tb,v5).get("events").items();CHECK(g.size()==1&&g[0].get("kind").string()=="bosslife"&&g[0].get("key").integer()==4503599635370315LL&&g[0].get("value").integer()==400);
      bool mine=false;for(auto& e:read(ta).get("events").items())if(e.get("kind").string()=="bosslife")mine=true;CHECK(!mine);}
     // Two hurt one gazer: what each took adds up, both hear what is left, a say again counts once, a game begun anew goes on from there, and its death ends it.
     {const std::string k="\"kind\":\"bosslife\",\"key\":4503599635370999";auto life=[&](const std::string& token){int64_t v=-1;for(auto& e:read(token).get("events").items())if(e.get("key").integer()==4503599635370999LL)v=e.get("value").integer();return v;};
      ta=s.token("ann");tb=s.token("bob");CHECK(say(ta,"{"+k+",\"value\":700,\"dealt\":300}")==200&&life(tb)==700&&life(ta)==-1);
      CHECK(say(tb,"{"+k+",\"value\":800,\"dealt\":200}")==200&&life(ta)==500&&life(tb)==500);CHECK(say(tb,"{"+k+",\"value\":500,\"dealt\":200}")==200&&life(ta)==500&&life(tb)==-1);
      CHECK(say(ta,"{"+k+",\"value\":450,\"dealt\":50}")==200&&life(tb)==450);CHECK(say(ta,"{"+k+",\"value\":450,\"dealt\":900}")==200&&life(tb)==1);
      CHECK(say(tb,"{\"kind\":\"gazer\",\"key\":8000631999,\"value\":0}")==200);CHECK(say(tb,"{\"kind\":\"gazer\",\"key\":"+std::to_string(4503599635370999LL-(1LL<<52))+",\"value\":0}")==200&&life(ta)==-1);
      CHECK(say(ta,"{"+k+",\"value\":900,\"dealt\":100}")==200&&life(tb)==900);CHECK(say(tb,"{\"kind\":\"bosslife\",\"key\":77,\"value\":600,\"dealt\":900}")==200);
      for(auto& e:read(ta).get("events").items())if(e.get("key").integer()==77)CHECK(e.get("value").integer()==600);}
     Server off("friends",{"enemies=off"});off.signIn("cid","Cid");auto tc=off.token("cid");
     CHECK(off.raw("POST","/s3cret/coop/events",R"({"kind":"replay","key":1,"value":31})",{{"x-coop-token",tc}}).status==403);}
    // A structure's level (key: its online id's hash) stays a month; the rest go after an hour.
    CHECK(say(ta,R"({"kind":"level","key":123456789,"value":3})")==200);
    s.now+=EventKeepSeconds+1;tb=s.token("bob");ta=s.token("ann");
    {auto left=read(tb).get("events").items();CHECK(left.size()==1&&left[0].get("kind").string()=="level"&&left[0].get("value").integer()==3);}
    s.now+=LevelKeepSeconds;tb=s.token("bob");ta=s.token("ann");CHECK(read(tb).get("events").items().empty());
    // At most EventsMax at once: a new one past that is refused, an old one still changes.
    ta=s.token("ann");
    for(size_t i=0;i<EventsMax;++i)CHECK(say(ta,"{\"kind\":\"gazer\",\"key\":"+std::to_string(i)+",\"value\":1}")==200);
    CHECK(say(ta,"{\"kind\":\"gazer\",\"key\":-5,\"value\":1}")==429&&say(ta,"{\"kind\":\"gazer\",\"key\":7,\"value\":2}")==200);
    // The rule off: refused and nothing listed.
    Server off("friends",{"enemies=off"});off.signIn("cid","Cid");auto tc=off.token("cid");
    CHECK(off.raw("POST","/s3cret/coop/events",R"({"kind":"mule","key":1,"value":0})",{{"x-coop-token",tc}}).status==403);
    CHECK(off.raw("POST","/s3cret/coop/events",R"({"kind":"level","key":1,"value":2})",{{"x-coop-token",tc}}).status==200);   // levels follow the structures
    CHECK(presetPolicy("solo").enemies=="off"&&presetPolicy("friends").enemies=="on"&&presetPolicy("public").enemies=="on");
}
// Orders taken together (world.h eventSay, eventRead: kinds order and unit, kept per party).
static void orders(){
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");s.signIn("cid","Cid");auto ta=s.token("ann"),tb=s.token("bob"),tc=s.token("cid");
    auto say=[&](const std::string& t,const std::string& body){return s.raw("POST","/s3cret/coop/events",body,{{"x-coop-token",t}}).status;};
    auto read=[&](const std::string& t,const std::string& since=""){auto r=s.raw("GET","/s3cret/coop/events"+(since.empty()?std::string():"?since="+since),"",{{"x-coop-token",t}});
        CHECK(r.status==200);return r.status==200?json::parse(r.body):json::Value();};
    auto of=[](const json::Value& d,const char* kind){std::vector<json::Value> out;for(auto& e:d.get("events").items())if(e.get("kind").string()==kind)out.push_back(e);return out;};
    const int64_t order=0x36330,unit1=order|(int64_t(1)<<48);
    // A party and a value of the order's kind are needed; place is three numbers, data at most three.
    CHECK(say(ta,R"({"kind":"order","key":222000,"value":1})")==400&&say(ta,R"({"kind":"order","key":222000,"value":1,"party":0})")==400);
    CHECK(say(ta,R"({"kind":"order","key":222000,"value":4,"party":77})")==400&&say(ta,R"({"kind":"unit","key":222000,"value":2,"party":77})")==400);
    CHECK(say(ta,R"({"kind":"order","key":222000,"value":1,"party":77,"place":[1,2]})")==400&&say(ta,R"({"kind":"unit","key":222000,"value":1,"party":77,"data":[1,2,3,4]})")==400);
    CHECK(say(ta,R"({"kind":"order","key":222000,"value":1,"party":77,"place":[1,2,1e9]})")==400&&say(ta,R"({"kind":"order","key":222000,"value":1,"party":9007199254740992})")==400);
    auto first=read(tb);CHECK(first.get("orders").boolean()&&of(first,"order").empty());
    // Ann takes the order for party 77 at a terminal; Cid takes the same order elsewhere for party 88: two entries.
    CHECK(say(ta,"{\"kind\":\"order\",\"key\":"+std::to_string(order)+",\"value\":1,\"party\":77,\"place\":[10,20,30.5]}")==200);
    CHECK(say(tc,"{\"kind\":\"order\",\"key\":"+std::to_string(order)+",\"value\":1,\"party\":88,\"place\":[900,20,30]}")==200);
    {auto d=of(read(tb),"order");CHECK(d.size()==2);
     for(auto& e:d){CHECK(e.get("key").integer()==order&&e.get("value").integer()==1&&e.get("age").integer()==0&&e.get("place").items().size()==3);
         if(e.get("party").integer()==77)CHECK(e.get("place").items()[2].real()==30.5);
         else CHECK(e.get("party").integer()==88&&e.get("place").items()[0].real()==900);}}
    CHECK(of(read(ta),"order").size()==1&&of(read(ta),"order")[0].get("party").integer()==88);   // never his own
    // Bob, who joined party 77, hands in unit 1: Ann reads it with what the hand-in left in the row.
    const std::string v1=read(ta).get("version").string();
    CHECK(say(tb,"{\"kind\":\"unit\",\"key\":"+std::to_string(unit1)+",\"value\":1,\"party\":77,\"data\":[4294967295,0.5,1]}")==200);
    {auto d=read(ta,v1);auto u=of(d,"unit");CHECK(d.get("events").items().size()==1&&u.size()==1);
     if(u.size()==1)CHECK(u[0].get("key").integer()==unit1&&u[0].get("party").integer()==77&&u[0].get("data").items().size()==3&&u[0].get("data").items()[0].integer()==4294967295LL&&u[0].get("data").items()[1].real()==0.5);}
    // Only the leader starts his party again or gives it up for everyone; a member says its success.
    CHECK(say(tb,"{\"kind\":\"order\",\"key\":"+std::to_string(order)+",\"value\":3,\"party\":77}")==403);
    CHECK(say(tb,"{\"kind\":\"order\",\"key\":"+std::to_string(order)+",\"value\":1,\"party\":77,\"place\":[0,0,0]}")==403);
    const std::string v2=read(ta).get("version").string();
    CHECK(say(tb,"{\"kind\":\"order\",\"key\":"+std::to_string(order)+",\"value\":2,\"party\":77}")==200);
    {auto d=of(read(ta,v2),"order");CHECK(d.size()==1&&d[0].get("value").integer()==2&&d[0].get("party").integer()==77);}
    CHECK(say(ta,"{\"kind\":\"order\",\"key\":"+std::to_string(order)+",\"value\":3,\"party\":77}")==200);
    // Kept a day, past the hour of the other events; the age says how long ago.
    s.now+=EventKeepSeconds+100;tb=s.token("bob");
    {auto d=of(read(tb),"order");CHECK(d.size()==2);for(auto& e:d)CHECK(e.get("age").integer()==EventKeepSeconds+100);}
    s.now+=OrderKeepSeconds;tb=s.token("bob");CHECK(read(tb).get("events").items().empty());
    // The rule `cargo` decides, not `enemies`.
    Server off("friends",{"cargo=off"});off.signIn("cid","Cid");auto to=off.token("cid");
    CHECK(off.raw("POST","/s3cret/coop/events",R"({"kind":"order","key":5,"value":1,"party":3})",{{"x-coop-token",to}}).status==403);
    {auto r=off.raw("GET","/s3cret/coop/events","",{{"x-coop-token",to}});CHECK(r.status==200&&!json::parse(r.body).get("orders").boolean(true));}
    Server calm("friends",{"enemies=off"});calm.signIn("cid","Cid");auto tm=calm.token("cid");
    CHECK(calm.raw("POST","/s3cret/coop/events",R"({"kind":"order","key":5,"value":1,"party":3})",{{"x-coop-token",tm}}).status==200);
}
// What players put into structures (kind supply): one entry per structure and player, twelve counts, never one's own,
// the same counts again wake nobody, while he may contribute (the paver rule), kept with the world, half a year.
static void supply(){
    Server s;auto ann=s.signIn("ann","Ann");s.signIn("bob","Bob");s.signIn("cid","Cid");auto ta=s.token("ann"),tb=s.token("bob"),tc=s.token("cid");(void)ann;
    auto say=[&](const std::string& t,const std::string& body){return s.raw("POST","/s3cret/coop/events",body,{{"x-coop-token",t}}).status;};
    auto read=[&](const std::string& t,const std::string& since=""){auto r=s.raw("GET","/s3cret/coop/events"+(since.empty()?std::string():"?since="+since),"",{{"x-coop-token",t}});
        CHECK(r.status==200);return r.status==200?json::parse(r.body):json::Value();};
    auto counts=[](int a,int r){std::string d="[";for(int i=0;i<12;++i)d+=std::to_string(i==0?a:i==7?r:0)+(i<11?",":"]");return d;};
    auto body=[&](int64_t key,int a,int r){return "{\"kind\":\"supply\",\"key\":"+std::to_string(key)+",\"value\":0,\"data\":"+counts(a,r)+"}";};
    auto supplies=[](const json::Value& d){std::vector<json::Value> out;for(auto& e:d.get("events").items())if(e.get("kind").string()=="supply")out.push_back(e);return out;};
    CHECK(say(ta,R"({"kind":"supply","key":7,"value":0})")==400&&say(ta,R"({"kind":"supply","key":7,"value":0,"data":[1,2,3]})")==400);
    CHECK(say(ta,R"({"kind":"supply","key":7,"value":0,"data":[1,2,3,4,5,6,7,8,9,10,11,-1]})")==400&&say(ta,R"({"kind":"supply","key":7,"value":0,"data":[1,2,3,4,5,6,7,8,9,10,11,1.5]})")==400);
    CHECK(say(ta,R"({"kind":"supply","key":7,"value":0,"data":[1,2,3,4,5,6,7,8,9,10,11,1000001]})")==400);
    CHECK(say(ta,body(77,100,0))==200&&say(tc,body(77,40,5))==200&&say(ta,body(78,1,0))==200);
    auto b=supplies(read(tb));CHECK(b.size()==3);
    std::map<int64_t,int64_t> parties;for(auto& e:b){parties[e.get("party").integer()]++;CHECK(e.get("data").items().size()==12&&e.get("party").integer()>=1);}
    CHECK(parties.size()==2&&parties.count(supplyParty("x"))==0);           // one number per player, the same for each structure
    CHECK(supplies(read(ta)).size()==1&&supplies(read(ta))[0].get("data").items()[0].integer()==40);   // never his own
    // The same counts again: nobody reads them again; new counts replace his entry.
    const std::string v=read(tb).get("version").string();
    CHECK(say(ta,body(77,100,0))==200&&supplies(read(tb,v)).empty());
    CHECK(say(ta,body(77,150,3))==200);
    {auto n=supplies(read(tb,v));CHECK(n.size()==1&&n[0].get("key").integer()==77&&n[0].get("data").items()[0].integer()==150&&n[0].get("data").items()[7].integer()==3);}
    // Whatever the enemies rule says.
    {Server off("friends",{"enemies=off"});off.signIn("dee","Dee");auto td=off.token("dee");
     CHECK(off.raw("POST","/s3cret/coop/events",body(1,1,0),{{"x-coop-token",td}}).status==200);}
    // Kept with the world: a restart lists them again.
    {Server t;t.w.restore(s.w.snapshot());auto tb2=t.token("bob");auto r=t.raw("GET","/s3cret/coop/events","",{{"x-coop-token",tb2}});
     CHECK(r.status==200&&supplies(json::parse(r.body)).size()==3);}
    // A player who may no longer build here: refused, and what he put in before is not listed.
    {Policy p=presetPolicy("friends");p.identity="none";p.build="nobody";s.w.setPolicy(p);
     CHECK(say(ta,body(79,1,0))==403&&supplies(read(tb)).empty());
     p.build="everyone";s.w.setPolicy(p);CHECK(supplies(read(tb)).size()==3);}
    // Half a year after it was last said, an entry is gone.
    s.now+=SupplyKeepSeconds-5;ta=s.token("ann");tb=s.token("bob");tc=s.token("cid");CHECK(say(ta,body(77,150,3))==200);   // said again: kept
    s.now+=10;ta=s.token("ann");tb=s.token("bob");
    {auto left=supplies(read(tb));CHECK(left.size()==1&&left[0].get("key").integer()==77);}
    // At most SupplyPerPlayer structures a player: one more is refused, his old ones still change.
    for(size_t i=1;i<SupplyPerPlayer;++i)if(say(ta,body(1000+int64_t(i),1,0))!=200){CHECK(false);break;}
    CHECK(say(ta,body(999999,1,0))==429&&say(ta,body(77,151,3))==200);
}
// Timefall wear kept in step (kind wear): each game says a structure's durability; the others are handed only the one
// to follow (its builder's while he says it, else the lowest party's among those said lately), never their own, while
// the paver rule shares what they put in; a durability and 0 or 1, at most WearPerPlayer structures a player.
static void wear(){
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");s.signIn("cid","Cid");auto ta=s.token("ann"),tb=s.token("bob"),tc=s.token("cid");
    auto say=[&](const std::string& t,int64_t key,double durability,int built){
        std::ostringstream b;b<<"{\"kind\":\"wear\",\"key\":"<<key<<",\"value\":0,\"data\":["<<durability<<","<<built<<"]}";
        return s.raw("POST","/s3cret/coop/events",b.str(),{{"x-coop-token",t}}).status;};
    auto heard=[&](const std::string& t){auto r=s.raw("GET","/s3cret/coop/events","",{{"x-coop-token",t}});CHECK(r.status==200);
        std::map<int64_t,std::pair<double,int64_t>> out;if(r.status!=200)return out;
        const json::Value d=json::parse(r.body);
        for(auto& e:d.get("events").items())if(e.get("kind").string()=="wear"){CHECK(!out.count(e.get("key").integer()));
            out[e.get("key").integer()]={e.get("data").items()[0].real(),e.get("data").items()[1].integer()};}
        return out;};
    for(auto bad:{R"({"kind":"wear","key":7,"value":0})",R"({"kind":"wear","key":7,"value":0,"data":[5]})",R"({"kind":"wear","key":7,"value":0,"data":[5,2]})",
                  R"({"kind":"wear","key":7,"value":0,"data":[-1,0]})",R"({"kind":"wear","key":7,"value":0,"data":[20000000,0]})",R"({"kind":"wear","key":7,"value":0,"data":[5,0.5]})"})
        CHECK(s.raw("POST","/s3cret/coop/events",bad,{{"x-coop-token",ta}}).status==400);
    // Bob built 7; Ann and Cid have copies. Everyone follows his; he hears nobody's.
    CHECK(say(ta,7,500.5,0)==200&&say(tb,7,800,1)==200&&say(tc,7,300,0)==200);
    {auto a=heard(ta),c=heard(tc),b=heard(tb);CHECK(a.size()==1&&a[7].first==800&&a[7].second==1&&c.size()==1&&c[7].first==800&&b.empty());}
    // His game goes quiet (he left, or went far): the lowest party among those said lately leads, the others follow it.
    s.now+=WearFreshSeconds-10;ta=s.token("ann");tb=s.token("bob");tc=s.token("cid");
    CHECK(say(ta,7,490,0)==200&&say(tc,7,290,0)==200);
    s.now+=20;ta=s.token("ann");tb=s.token("bob");tc=s.token("cid");
    {const bool annLeads=supplyParty(playerId("ann"))<supplyParty(playerId("cid"));
     auto a=heard(ta),c=heard(tc),b=heard(tb);
     CHECK(b.size()==1&&b[7].first==(annLeads?490:290));
     CHECK(annLeads?(a.empty()&&c.size()==1&&c[7].first==490):(c.empty()&&a.size()==1&&a[7].first==290));}
    // He says it again: his leads again.
    CHECK(say(tb,7,780,1)==200);{auto a=heard(ta);CHECK(a.size()==1&&a[7].first==780);}
    // Whatever the enemies rule says; nothing on a server where he may not build.
    {Server off("friends",{"enemies=off"});off.signIn("dee","Dee");auto td=off.token("dee");
     CHECK(off.raw("POST","/s3cret/coop/events",R"({"kind":"wear","key":1,"value":0,"data":[1,0]})",{{"x-coop-token",td}}).status==200);}
    {Policy p=presetPolicy("friends");p.identity="none";p.build="nobody";s.w.setPolicy(p);
     CHECK(say(ta,8,1,0)==403&&heard(ta).empty());
     p.build="everyone";s.w.setPolicy(p);}
    // Not kept with the world.
    {Server t;t.w.restore(s.w.snapshot());auto t2=t.token("ann");auto r=t.raw("GET","/s3cret/coop/events","",{{"x-coop-token",t2}});
     CHECK(r.status==200&&json::parse(r.body).get("events").items().empty());}
    // At most WearPerPlayer structures at once.
    for(size_t i=1;i<WearPerPlayer;++i)if(say(tc,1000+int64_t(i),1,0)!=200){CHECK(false);break;}
    CHECK(say(tc,999999,1,0)==429&&say(tc,7,280,0)==200);
}
// A climbing anchor's rope line (ri: pitch, heading, length) reaches the other players' reads as the builder's game sent
// it: their mod builds the rope from it (mod/livebuild.h Rope; without it a rope of no length crashed a tester's game).
static void rope(){
    Server s;
    auto ann=s.signIn("ann","Ann");s.signIn("bob","Bob");auto tb=s.token("bob");
    auto r=s.w.call(ann,"createObject","{\"t\":\"r\",\"st\":\"0\",\"q\":226,\"px\":1,\"py\":2,\"pz\":3,\"exp\":5,\"ri\":{\"p\":-6000000,\"h\":9000000,\"l\":2450000}}",s.now);
    CHECK(r.status==200);
    auto d=s.doc(tb);CHECK(d.get("objects").items().size()==1);
    for(auto& o:d.get("objects").items()){
        CHECK(o.get("t").string()=="r"&&o.get("ri").isObject());
        CHECK(o.get("ri").get("p").integer()==-6000000&&o.get("ri").get("h").integer()==9000000&&o.get("ri").get("l").integer()==2450000);}
}
int main(){
    rope();reads();said();held();cargo();events();orders();supply();wear();
    if(failures){std::fprintf(stderr,"%u built oracle failures\n",failures);return 1;}
    std::puts("built oracles passed");return 0;
}
