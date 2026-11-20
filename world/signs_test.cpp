// Signs, at once (world.h signs) through the HTTP surface: with the notice token only; every sign another player put up
// here that this player may be handed on a first read, only what changed after a version of this process later (a
// like counts as a change), and the ids of what was removed or is no longer handed to him; never his own, never a
// structure (built lists those), never what is held for its builder. Each sign carries its kind and its comment, whose
// likes are the sign's likes on this server; a like for another player's sign reaches its builder's like history.
#include "front.h"
#include "api.h"
#include <algorithm>
#include <cstdio>
using namespace world;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"signs oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static unsigned counter=0;
constexpr int64_t Now=1800000000;
struct Server {
    World w;Front f;int64_t now=Now;
    explicit Server(const char* preset="friends",std::vector<const char*> settings={}):w([]{return "tok"+std::to_string(++counter);}),f(w,"s3cret"){
        Policy p=presetPolicy(preset);p.identity="none";for(auto s:settings)setPolicy(p,s);w.setPolicy(p);}
    Reply raw(const char* method,const std::string& target,const std::string& body="",std::map<std::string,std::string> headers={}){
        Request r;r.method=method;r.target=target;r.body=body;r.headers=std::move(headers);r.headers["host"]="10.0.0.2:8089";return f.handle(r,now);}
    std::string token(const std::string& key){auto r=raw("POST","/s3cret/coop/notice-token","{\"player\":\""+key+"\"}");CHECK(r.status==200);
        return r.status==200?json::parse(r.body).get("token").string():std::string();}
    Reply read(const std::string& token,const std::string& since="",const char* what="signs"){
        return raw("GET",std::string("/s3cret/coop/")+what+(since.empty()?std::string():"?since="+since),"",{{"x-coop-token",token}});}
    json::Value doc(const std::string& token,const std::string& since="",const char* what="signs"){auto r=read(token,since,what);CHECK(r.status==200);return r.status==200?json::parse(r.body):json::Value();}
    std::string signIn(const std::string& key,const std::string& name){return json::parse(w.signIn(key,name,"g").body).get("session").get("token").string();}
    // A sign as the game uploads it (game_offsets.md, "Signs"): the kind's name in st, one comment in c.
    std::string sign(const std::string& session,int x,const char* kind="Type1001"){
        auto r=w.call(session,"createObject",std::string("{\"t\":\"t\",\"x\":9,\"y\":7,\"m\":22123,\"q\":226,\"px\":")+std::to_string(x)+",\"py\":200000,\"pz\":30000,"
                      "\"rx\":0,\"ry\":0,\"rz\":9000000,\"exp\":5,\"st\":\""+kind+"\",\"p\":0,\"lp\":0,"
                      "\"c\":{\"p\":[12,40],\"r\":\"\",\"pi\":-1,\"d\":false,\"wr\":\"\"}}",now);
        CHECK(r.status==200);return r.status==200?json::parse(r.body).get("id").string():std::string();}
    std::string make(const std::string& session,const char* type,int x){
        auto r=w.call(session,"createObject",std::string("{\"t\":\"")+type+"\",\"q\":226,\"px\":"+std::to_string(x)+",\"py\":2,\"pz\":3}",now);CHECK(r.status==200);
        return r.status==200?json::parse(r.body).get("id").string():std::string();}
};
static std::vector<std::string> sorted(std::vector<std::string> v){std::sort(v.begin(),v.end());return v;}
static std::vector<std::string> ids(const json::Value& d,const char* field="signs"){
    std::vector<std::string> out;for(auto& o:d.get(field).items())out.push_back(o.isString()?o.string():o.get("id").string());return sorted(out);}
static const json::Value* find(const json::Value& d,const std::string& id){for(auto& o:d.get("signs").items())if(o.get("id").string()==id)return &o;return nullptr;}
static void reads(){
    Server s;
    auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob");auto ta=s.token("ann"),tb=s.token("bob");
    // The token is the only way in: none, a wrong one, a write, or outside the prefix is refused.
    CHECK(s.raw("GET","/s3cret/coop/signs").status==403);
    CHECK(s.raw("GET","/s3cret/coop/signs","",{{"x-coop-token","nope"}}).status==403);
    CHECK(s.raw("POST","/s3cret/coop/signs","",{{"x-coop-token",tb}}).status==404);
    CHECK(s.raw("GET","/coop/signs","",{{"x-coop-token",tb}}).status==404);
    auto first=s.doc(tb);
    CHECK(first.get("format").integer()==1&&first.get("full").boolean()&&first.get("signs").items().empty()&&first.get("removed").items().empty());
    CHECK(first.get("wait_ms").integer()==SignsWaitMs&&!first.get("more").boolean(true));
    const std::string v1=first.get("version").string();CHECK(!v1.empty());
    // Ann puts up two signs and builds a ladder, Bob a sign: Bob reads Ann's two signs, not the ladder, not his own.
    auto t1=s.sign(ann,100000),t2=s.sign(ann,6000000,"TypeCheckpointYellow"),l1=s.make(ann,"l",1),b1=s.sign(bob,12000000);
    auto d=s.doc(tb,v1);
    CHECK(!d.get("full").boolean(true)&&ids(d)==sorted({t1,t2})&&d.get("removed").items().empty());
    CHECK(ids(s.doc(ta))==std::vector<std::string>{b1});
    // built still leaves signs out, and lists the ladder.
    CHECK(ids(s.doc(tb,"","built"),"objects")==std::vector<std::string>{l1});
    // Each as findQpidObjects answers it: the builder, the kind, the place, its comment.
    if(auto* o=find(d,t1)){
        CHECK(o->get("c").string()==playerId("ann")&&o->get("t").string()=="t"&&o->get("st").string()=="Type1001");
        CHECK(o->get("l").items().size()==3&&o->get("l").items()[0].integer()==100000&&o->get("exp").integer()==5&&o->get("q").integer()==226);
        CHECK(o->get("r").items().size()==3&&o->get("r").items()[2].integer()==9000000&&o->get("m").items().size()==3&&o->get("m").items()[2].integer()==22123);
        auto& cm=o->get("cm").items();CHECK(cm.size()==1);
        if(cm.size()==1){CHECK(cm[0].get("p").items().size()==2&&cm[0].get("p").items()[1].integer()==40&&cm[0].get("pi").integer()==-1&&cm[0].get("lp").integer()==0);}}
    else CHECK(!"t1 listed");
    if(auto* o=find(d,t2))CHECK(o->get("st").string()=="TypeCheckpointYellow");
    // Nothing new: nothing listed.
    const std::string v2=d.get("version").string();
    auto none=s.doc(tb,v2);CHECK(ids(none).empty()&&none.get("removed").items().empty()&&none.get("version").string()==v2);
    // Bob likes Ann's sign: it is listed again with the likes on its comment, and Ann's like history has it.
    CHECK(s.w.call(bob,"sendLike","{\"oid\":\""+t1+"\",\"ot\":\"t\",\"lp\":3,\"lp2\":1,\"idx\":0,\"u\":\"\"}",s.now+5).status==200);
    auto liked=s.doc(tb,v2);CHECK(ids(liked)==std::vector<std::string>{t1});
    if(auto* o=find(liked,t1)){auto& cm=o->get("cm").items();CHECK(cm.size()==1&&cm[0].get("lp").integer()==4&&o->get("lp").integer()==4);}
    auto history=json::parse(s.w.call(ann,"getLikeHistory","{\"uid\":\"\",\"since\":0}",s.now+6).body).get("like_histories").items();
    CHECK(history.size()==1&&history[0].get("oid").string()==t1&&history[0].get("uid").string()==playerId("bob")&&history[0].get("lp").integer()==3);
    // The likes are on the comment wherever the sign is handed, the area's answer too.
    auto area=json::parse(s.w.call(bob,"findQpidObjects","{\"q\":226,\"o\":{\"ct\":{\"t\":33}}}",s.now+7).body);
    bool seen=false;for(auto& o:area.get("n").get("oa").items())if(o.get("id").string()==t1){seen=true;CHECK(o.get("cm").items().size()==1&&o.get("cm").items()[0].get("lp").integer()==4);}
    CHECK(seen);
    const std::string v3=liked.get("version").string();
    // Ann takes her sign down: its id, once; a full read lists the other one only.
    CHECK(s.w.call(ann,"deleteObject","{\"id\":\""+t1+"\"}",s.now+8).status==200);
    auto gone=s.doc(tb,v3);CHECK(ids(gone).empty()&&ids(gone,"removed")==std::vector<std::string>{t1});
    CHECK(ids(s.doc(tb,gone.get("version").string()),"removed").empty());
    CHECK(ids(s.doc(tb))==std::vector<std::string>{t2});
    // A version of another process or from the future: everything again.
    CHECK(s.doc(tb,"0123456789abcdef-1").get("full").boolean());
    CHECK(s.doc(tb,v2+"999999").get("full").boolean());
}
static void held(){
    // Members only: Ann's signs are held for her, so Bob is never handed them; a sign held after his version is listed
    // as removed (no longer handed), which his game takes as "not there".
    Server s("friends",{"build=members"});
    auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob");s.w.setPlayer(playerId("bob"),"member=yes");
    auto ta=s.token("ann"),tb=s.token("bob");
    const std::string v=s.doc(tb).get("version").string();
    auto a1=s.sign(ann,1),b1=s.sign(bob,2);
    auto d=s.doc(tb,v);CHECK(ids(d).empty()&&ids(d,"removed")==std::vector<std::string>{a1});
    CHECK(ids(s.doc(tb)).empty());
    CHECK(ids(s.doc(ta))==std::vector<std::string>{b1});
}
int main(){
    reads();held();
    if(failures){std::fprintf(stderr,"%u signs oracle failures\n",failures);return 1;}
    std::puts("signs: the token, kinds, comments and likes, versions, removals and held signs all as expected");
    return 0;
}
