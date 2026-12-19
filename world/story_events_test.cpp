// The story cutscene plans (kind `cutplan`, mod/cutfollow.h) and the mission step stream (kind `step`, mod/missionsteps.h) of the
// events surface: the notice token only; the rule `cutscene_skip` decides the plans; the key, the state and the numbers are
// checked; one entry per row and player under his own party; per-player limits and flood limits; the others read them with their
// age, never their own; they are gone after their keep time. The small kinds (world/orderflags.h): order completion claims (the
// server names the holder), order hide state, the settings the games compare, subtitle lines.
#include "front.h"
#include "api.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace world;
static unsigned counter=0;
constexpr int64_t ClaimRenewForTest=10;
constexpr int64_t Now=1800000000;
struct Server {
    World w;Front f;int64_t now=Now;
    explicit Server(std::vector<const char*> settings={}):w([]{return "tok"+std::to_string(++counter);}),f(w,"s3cret"){
        Policy p=presetPolicy("friends");p.identity="none";for(auto s:settings)setPolicy(p,s);w.setPolicy(p);w.setName("North");}
    Reply raw(const char* method,const std::string& target,const std::string& body="",std::map<std::string,std::string> headers={}){
        Request r;r.method=method;r.target=target;r.body=body;r.headers=std::move(headers);r.headers["host"]="10.0.0.2:8089";return f.handle(r,now);}
    std::string token(const std::string& key){w.signIn(key,key,"g");auto r=raw("POST","/s3cret/coop/notice-token","{\"player\":\""+key+"\"}");CHECK(r.status==200);
        return r.status==200?json::parse(r.body).get("token").string():std::string();}
    int say(const std::string& t,const std::string& body){return raw("POST","/s3cret/coop/events",body,{{"x-coop-token",t}}).status;}
    std::vector<json::Value> read(const std::string& t,const std::string& kind){
        std::vector<json::Value> out;auto r=raw("GET","/s3cret/coop/events","",{{"x-coop-token",t}});CHECK(r.status==200);if(r.status!=200)return out;
        const auto doc=json::parse(r.body);
        for(auto& e:doc.get("events").items())if(e.get("kind").string()==kind)out.push_back(e);
        return out;}
};
static std::string plan(int64_t key,int state,double area=3,double x=10,double y=-20,double z=30.5){
    char b[256];std::snprintf(b,sizeof b,R"({"kind":"cutplan","key":%lld,"value":%d,"data":[%.0f,%g,%g,%g]})",(long long)key,state,area,x,y,z);return b;}
static std::string step(int64_t mission,int64_t msg,int value=1){
    char b[160];std::snprintf(b,sizeof b,R"({"kind":"step","key":%lld,"value":%d})",(long long)((mission<<32)|msg),value);return b;}
static void plans(){
    Server s;auto ta=s.token("ann"),tb=s.token("bob");const int64_t k=123456789;
    CHECK(s.say("nope",plan(k,2))==403);
    CHECK(s.say(ta,plan(k,2))==200);
    auto r=s.read(tb,"cutplan");CHECK(r.size()==1);
    if(r.size()==1){auto& e=r[0];CHECK(e.get("key").integer()==k&&e.get("value").integer()==2&&e.get("party").integer()!=0&&e.get("age").integer()==0&&e.get("name").string()=="ann");
        CHECK(e.get("data").items().size()==4&&e.get("data").items()[0].integer()==3&&e.get("data").items()[3].real()==30.5);}
    CHECK(s.read(ta,"cutplan").empty());                            // never his own
    s.now+=5;CHECK(s.say(ta,plan(k,2))==200);CHECK(s.read(tb,"cutplan").size()==1);   // said again: the same entry
    CHECK(s.say(ta,plan(k,3))==200);r=s.read(tb,"cutplan");CHECK(r.size()==1&&r[0].get("value").integer()==3);   // ended
    CHECK(s.say(tb,plan(k,2))==200);auto ra=s.read(ta,"cutplan");CHECK(ra.size()==1&&ra[0].get("name").string()=="bob");   // two leaders, two parties
    CHECK(s.read(tb,"cutplan")[0].get("party").integer()!=ra[0].get("party").integer());
    // the checks
    CHECK(s.say(ta,plan(k,4))==200&&s.say(ta,plan(k,5))==200);       // 4 and 5: the leader's order is handed in
    CHECK(s.say(ta,plan(k,0))==400&&s.say(ta,plan(k,6))==400&&s.say(ta,plan(0,2))==400&&s.say(ta,plan(int64_t(1)<<52,2))==400);
    CHECK(s.say(ta,plan(k,2,40000))==400&&s.say(ta,plan(k,2,-2))==400&&s.say(ta,R"({"kind":"cutplan","key":5,"value":2,"data":[2.5,1,2,3]})")==400);
    CHECK(s.say(ta,plan(k,2,3,2e6))==400);
    CHECK(s.say(ta,R"({"kind":"cutplan","key":5,"value":2,"data":[1,2,3]})")==400&&s.say(ta,R"({"kind":"cutplan","key":5,"value":2})")==400);
    CHECK(s.say(ta,plan(k,2,-1))==200);
    // A fifth number, the scene's transition integer (mod/cutfollow.h): a whole number 1..1000000, passed on as it came.
    Server t;auto x=t.token("ann"),y=t.token("bob");
    CHECK(t.say(x,R"({"kind":"cutplan","key":7,"value":2,"data":[3,1,2,3,5]})")==200);
    auto got=t.read(y,"cutplan");CHECK(got.size()==1&&got[0].get("data").items().size()==5&&got[0].get("data").items()[4].integer()==5);
    for(auto bad:{"0","-1","2.5","1000001"})
        CHECK(t.say(x,std::string(R"({"kind":"cutplan","key":7,"value":2,"data":[3,1,2,3,)")+bad+"]}")==400);
    CHECK(t.say(x,R"({"kind":"cutplan","key":7,"value":2,"data":[3,1,2,3,5,6]})")==400);
    CHECK(t.say(x,R"({"kind":"cutplan","key":7,"value":2,"data":[3,1,2,3,1000000]})")==200);
}
static void rule(){
    Server off({"cutscene_skip=each"});auto ta=off.token("ann");CHECK(off.say(ta,plan(5,2))==403);
    Server on;auto xa=on.token("ann"),xb=on.token("bob");CHECK(on.say(xa,plan(5,2))==200&&on.read(xb,"cutplan").size()==1);
    on.w.setPolicy([]{Policy p=presetPolicy("friends");p.identity="none";setPolicy(p,"cutscene_skip=each");return p;}());
    CHECK(on.read(xb,"cutplan").empty());                            // read under the rule too
}
// cutscene_watch off: no plan is taken (403) and none is read; near and anywhere hand plans out as before (the mods decide the distance); the
// guard flag rides in the area number, which the server passes on untouched (it only checks the range).
static void watchRule(){
    Server off({"cutscene_watch=off"});auto ta=off.token("ann"),tb=off.token("bob");CHECK(off.say(ta,plan(5,2))==403&&off.read(tb,"cutplan").empty());
    Server on;auto xa=on.token("ann"),xb=on.token("bob");CHECK(on.say(xa,plan(5,2,20003))==200);
    auto got=on.read(xb,"cutplan");CHECK(got.size()==1&&got[0].get("data").items()[0].real()==20003);
    on.w.setPolicy([]{Policy p=presetPolicy("friends");p.identity="none";setPolicy(p,"cutscene_watch=off");return p;}());
    CHECK(on.read(xb,"cutplan").empty());                            // read under the rule too
    for(auto name:{"friends","public","solo"})CHECK(presetPolicy(name).cutsceneWatch=="players");
    Policy p=presetPolicy("friends");
    for(auto v:{"players","off","near","anywhere"})setPolicy(p,std::string("cutscene_watch=")+v);
    bool refused=false;try{setPolicy(p,"cutscene_watch=sideways");}catch(...){refused=true;}CHECK(refused);
}
// Cutscene follow is a default-on feature: a server on any preset with its default rule hands the plans out (only an explicit `each` turns them off).
static void presets(){
    for(auto name:{"friends","public","solo"}){
        Server s;s.w.setPolicy([&]{Policy p=presetPolicy(name);p.identity="none";return p;}());
        CHECK(s.w.policy().cutsceneSkip!="each");
        if(std::string(name)=="solo")continue;   // one player: nobody to hand a plan to
        auto ta=s.token("ann"),tb=s.token("bob");
        CHECK(s.say(ta,plan(5,2))==200&&s.read(tb,"cutplan").size()==1);}
}
static void limits(){
    Server s;auto ta=s.token("ann"),tb=s.token("bob");
    for(int i=1;i<=8;++i)CHECK(s.say(ta,plan(i,2))==200);
    CHECK(s.say(ta,plan(9,2))==429);CHECK(s.say(ta,plan(3,2))==200);CHECK(s.say(tb,plan(9,2))==200);
    Server f;auto fa=f.token("ann");int ok=0;for(int i=0;i<30;++i)if(f.say(fa,plan(1,2,3,i))==200)++ok;CHECK(ok==20);
    f.now+=10;CHECK(f.say(fa,plan(1,2))==200);
}
static void steps(){
    Server s;auto ta=s.token("ann"),tb=s.token("bob");
    CHECK(s.say("nope",step(130,77))==403);
    CHECK(s.say(ta,step(130,77))==200);
    auto r=s.read(tb,"step");CHECK(r.size()==1&&r[0].get("key").integer()==((int64_t(130)<<32)|77)&&r[0].get("name").string()=="ann"&&r[0].get("party").integer()!=0);
    CHECK(s.read(ta,"step").empty());
    CHECK(s.say(ta,step(130,77,2))==400&&s.say(ta,step(130,77,0))==400);
    CHECK(s.say(ta,R"({"kind":"step","key":77,"value":1})")==400);        // no mission
    CHECK(s.say(ta,R"({"kind":"step","key":4503599627370496,"value":1})")==400);
    for(int i=1;i<256;++i)CHECK(s.say(ta,step(130,1000+i))==200||i>99);   // the flood limit comes first for a fast player
    Server t;auto xa=t.token("ann");int ok=0;for(int i=0;i<150;++i)if(t.say(xa,step(130,i+1))==200)++ok;CHECK(ok==100);
    t.now+=10;CHECK(t.say(xa,step(130,9999))==200);
    // a player keeps 256 distinct steps (said over time)
    Server u;auto ua=u.token("ann");int made=0;for(int i=0;i<300;++i){u.now+=1;if(u.say(ua,step(130,i+1))==200)++made;}CHECK(made==256);
}
static void keep(){
    Server s;auto ta=s.token("ann"),tb=s.token("bob");CHECK(s.say(ta,plan(5,2))==200&&s.say(ta,step(130,1))==200);
    s.now+=29;CHECK(s.read(tb,"cutplan").size()==1);
    s.now+=2;CHECK(s.read(tb,"cutplan").empty()&&s.read(tb,"step").size()==1);
    s.now+=600;CHECK(s.read(tb,"step").empty());
}
static std::string flag(const char* kind,int64_t mission,int value){
    char b[160];std::snprintf(b,sizeof b,R"({"kind":"%s","key":%lld,"value":%d})",kind,(long long)mission,value);return b;}
static json::Value sayAnswer(Server& s,const std::string& t,const std::string& body){
    auto r=s.raw("POST","/s3cret/coop/events",body,{{"x-coop-token",t}});CHECK(r.status==200);return r.status==200?json::parse(r.body):json::Value();}
static void claims(){
    Server s;auto ta=s.token("ann"),tb=s.token("bob"),tc=s.token("cid");const int64_t m=130;
    CHECK(s.say("nope",flag("orderclaim",m,1))==403);
    auto a=sayAnswer(s,ta,flag("orderclaim",m,1));CHECK(a.get("granted").boolean()&&a.get("holder").integer()!=0);
    const int64_t annParty=a.get("holder").integer();
    s.now+=3;auto b=sayAnswer(s,tb,flag("orderclaim",m,1));CHECK(!b.get("granted").boolean()&&b.get("holder").integer()==annParty);   // the first claim holds
    // a claim said again keeps its place; a claim of another order is its own
    s.now+=5;a=sayAnswer(s,ta,flag("orderclaim",m,1));CHECK(a.get("granted").boolean());
    auto other=sayAnswer(s,tb,flag("orderclaim",m+1,1));CHECK(other.get("granted").boolean());
    // everybody reads the claims with their place in line; the claimant hears his own
    auto rb=s.read(tb,"orderclaim");CHECK(rb.size()==3);
    int64_t annSince=0,bobSince=0;
    for(auto& e:s.read(tc,"orderclaim"))if(e.get("key").integer()==m){
        if(e.get("name").string()=="ann")annSince=e.get("since").integer();
        if(e.get("name").string()=="bob")bobSince=e.get("since").integer();}
    CHECK(annSince>0&&bobSince>annSince);
    bool own=false;for(auto& e:s.read(ta,"orderclaim"))own=own||e.get("own").boolean();CHECK(own);
    // a release hands the order on; the claim said again later does not take the place back
    CHECK(s.say(ta,flag("orderclaim",m,0))==200);
    b=sayAnswer(s,tb,flag("orderclaim",m,1));CHECK(b.get("granted").boolean());
    s.now+=1;a=sayAnswer(s,ta,flag("orderclaim",m,1));CHECK(!a.get("granted").boolean());
    // a holder who stops saying it loses it after the lease
    s.now+=ClaimRenewForTest*2;
    s.now+=orderflags::ClaimKeepSeconds-ClaimRenewForTest*2-1;sayAnswer(s,ta,flag("orderclaim",m,1));
    s.now+=2;auto c=sayAnswer(s,tc,flag("orderclaim",m,1));CHECK(c.get("holder").integer()==annParty);   // bob's lease ran out; ann said hers again
    CHECK(!c.get("granted").boolean());
    s.now+=orderflags::ClaimKeepSeconds+1;auto d2=sayAnswer(s,tc,flag("orderclaim",m,1));CHECK(d2.get("granted").boolean());   // nobody said it: it is free
    // the checks
    CHECK(s.say(ta,flag("orderclaim",0,1))==400&&s.say(ta,flag("orderclaim",orderflags::MissionMost+1,1))==400&&s.say(ta,flag("orderclaim",5,2))==400);
}
static void claimLimits(){
    Server s;auto ta=s.token("ann");
    for(int i=1;i<=16;++i)CHECK(s.say(ta,flag("orderclaim",i,1))==200);
    CHECK(s.say(ta,flag("orderclaim",17,1))==429);CHECK(s.say(ta,flag("orderclaim",3,1))==200);
    Server f;auto fa=f.token("ann");int ok=0;for(int i=0;i<60;++i)if(f.say(fa,flag("orderhide",1+(i%50),i%2))==200)++ok;CHECK(ok==30);
    f.now+=10;CHECK(f.say(fa,flag("orderhide",1,1))==200);
    Server h;auto ha=h.token("ann");int made=0;for(int i=0;i<100;++i){h.now+=1;if(h.say(ha,flag("orderhide",i+1,1))==200)++made;}CHECK(made==64);
    Server off({"cargo=off"});auto oa=off.token("ann");CHECK(off.say(oa,flag("orderclaim",5,1))==403&&off.say(oa,flag("orderhide",5,1))==403);
    Server on;auto xa=on.token("ann"),xb=on.token("bob");CHECK(on.say(xa,flag("orderhide",5,1))==200&&on.read(xb,"orderhide").size()==1);
    on.w.setPolicy([]{Policy p=presetPolicy("friends");p.identity="none";setPolicy(p,"cargo=off");return p;}());
    CHECK(on.read(xb,"orderhide").empty()&&on.read(xb,"orderclaim").empty());
}
static void hides(){
    Server s;auto ta=s.token("ann"),tb=s.token("bob");
    CHECK(s.say(ta,flag("orderhide",130,1))==200);
    auto r=s.read(tb,"orderhide");CHECK(r.size()==1&&r[0].get("key").integer()==130&&r[0].get("value").integer()==1&&r[0].get("name").string()=="ann"&&r[0].get("party").integer()!=0);
    CHECK(s.read(ta,"orderhide").empty());                                 // never his own
    CHECK(s.say(ta,flag("orderhide",130,0))==200);r=s.read(tb,"orderhide");CHECK(r.size()==1&&r[0].get("value").integer()==0);
    CHECK(s.say(ta,flag("orderhide",130,2))==400&&s.say(ta,flag("orderhide",0,1))==400);
    s.now+=3500;auto tb2=s.token("bob");CHECK(s.read(tb2,"orderhide").size()==1);s.now+=200;auto tb3=s.token("bob");CHECK(s.read(tb3,"orderhide").empty());   // kept an hour
}
static std::string setting(int64_t id,int64_t value){
    char b[160];std::snprintf(b,sizeof b,R"({"kind":"setting","key":%lld,"value":%lld})",(long long)id,(long long)value);return b;}
static void settings(){
    Server s;auto ta=s.token("ann"),tb=s.token("bob");
    CHECK(s.say("nope",setting(1,2))==403);
    CHECK(s.say(ta,setting(1,2))==200);CHECK(s.say(tb,setting(1,4))==200);
    auto r=s.read(tb,"setting");CHECK(r.size()==1&&r[0].get("value").integer()==2&&r[0].get("name").string()=="ann");
    CHECK(s.say(ta,setting(1,3))==200);r=s.read(tb,"setting");CHECK(r.size()==1&&r[0].get("value").integer()==3);   // one entry per player and setting
    CHECK(s.say(ta,setting(0,1))==400&&s.say(ta,setting(16,1))==400&&s.say(ta,setting(1,1001))==400);
    for(int i=2;i<=8;++i)CHECK(s.say(ta,setting(i,1))==200);
    CHECK(s.say(ta,setting(9,1))==429);
    s.now+=119;CHECK(s.read(tb,"setting").size()>=1);s.now+=2;CHECK(s.read(tb,"setting").empty());
    Server f;auto fa=f.token("ann");int ok=0;for(int i=0;i<40;++i)if(f.say(fa,setting(1+(i%8),i%5))==200)++ok;CHECK(ok==20);
}
static std::string subtitle(int64_t key,int value,const std::string& text="Hello there",const std::string& speaker="Deadman",const char* data="[1,1065353216,0,0]"){
    json::Value v=json::Value::object();v.set("kind","subtitle");v.set("key",key);v.set("value",int64_t(value));
    if(value==1){v.set("text",text);v.set("speaker",speaker);v.set("data",json::parse(data));}
    return v.dump();}
static void subtitles(){
    Server s;auto ta=s.token("ann"),tb=s.token("bob");
    CHECK(s.say("nope",subtitle(77,1))==403);
    CHECK(s.say(ta,subtitle(77,1))==200);
    auto r=s.read(tb,"subtitle");
    CHECK(r.size()==1&&r[0].get("text").string()=="Hello there"&&r[0].get("speaker").string()=="Deadman"&&r[0].get("data").items().size()==4&&r[0].get("data").items()[1].integer()==1065353216&&r[0].get("name").string()=="ann");
    CHECK(s.read(ta,"subtitle").empty());
    CHECK(s.say(ta,subtitle(77,0))==200);r=s.read(tb,"subtitle");CHECK(r.size()==1&&r[0].get("value").integer()==0&&r[0].get("text").string().empty());   // removed
    // the checks: the text, the speaker, the data, the key
    CHECK(s.say(ta,subtitle(78,1,""))==400&&s.say(ta,subtitle(78,1,std::string(321,'a')))==400&&s.say(ta,subtitle(78,1,std::string(320,'a')))==200);
    CHECK(s.say(ta,subtitle(79,1,"x",std::string(65,'a')))==400&&s.say(ta,subtitle(79,1,"a\u0001b"))==400&&s.say(ta,subtitle(79,1,"two\nlines"))==200);
    CHECK(s.say(ta,subtitle(80,1,"\xc3\x28"))==400);
    CHECK(s.say(ta,subtitle(81,1,"x","y","[4,0,0,0]"))==400&&s.say(ta,subtitle(81,1,"x","y","[1,0,0,3]"))==400&&s.say(ta,subtitle(81,1,"x","y","[1,0,0]"))==400&&s.say(ta,subtitle(81,1,"x","y","[1,4294967296,0,0]"))==400);
    CHECK(s.say(ta,subtitle(0,1))==400&&s.say(ta,subtitle(int64_t(1)<<52,1))==400&&s.say(ta,R"({"kind":"subtitle","key":5,"value":2})")==400);
    Server l;auto la=l.token("ann");int made=0;for(int i=0;i<12;++i)if(l.say(la,subtitle(100+i,1))==200)++made;CHECK(made==8);
    Server f;auto fa=f.token("ann");int ok=0;for(int i=0;i<30;++i){if(f.say(fa,subtitle(1+(i%8),1))==200)++ok;}CHECK(ok==20);
    Server k;auto ka=k.token("ann"),kb=k.token("bob");CHECK(k.say(ka,subtitle(5,1))==200);k.now+=19;CHECK(k.read(kb,"subtitle").size()==1);k.now+=2;CHECK(k.read(kb,"subtitle").empty());
}
static std::string titleEv(int64_t key,int phase,int64_t nonce,int64_t diff=255,int64_t sType=255,int64_t sIdx=1000,int64_t party=0){
    json::Value v=json::Value::object();v.set("kind","titleflow");v.set("key",key);v.set("value",int64_t(phase));
    if(party)v.set("party",party);
    json::Value d=json::Value::array();d.push(nonce);d.push(diff);d.push(sType);d.push(sIdx);v.set("data",d);
    return v.dump();}
static void titleflows(){
    namespace of=world::orderflags;
    // Policy gating: friends preset (story_save=on, cargo=on) allows; story_save=off, cargo=off, public and solo refuse.
    {Server off({"story_save=off"});auto ta=off.token("ann");CHECK(off.say(ta,titleEv(1,of::TitleWaiting,0))==403);}
    {Server off({"cargo=off"});auto ta=off.token("ann");CHECK(off.say(ta,titleEv(1,of::TitleWaiting,0))==403);}
    {Server pub;pub.w.setPolicy([]{Policy p=presetPolicy("public");p.identity="none";return p;}());auto ta=pub.token("ann");CHECK(pub.say(ta,titleEv(1,of::TitleWaiting,0))==403);}
    {Server solo;solo.w.setPolicy([]{Policy p=presetPolicy("solo");p.identity="none";return p;}());auto ta=solo.token("ann");CHECK(solo.say(ta,titleEv(1,of::TitleWaiting,0))==403);}
    // Owned server (identity=keys): owner-only leader phases, server-stamped party/leader, own read, stale nonce refusal, idempotent repeat.
    Server s({"identity=keys"});
    auto kAnn=identity::makeKeys(),kBob=identity::makeKeys(),kCid=identity::makeKeys();
    const std::string aAnn=identity::account(kAnn.pub),aBob=identity::account(kBob.pub),aCid=identity::account(kCid.pub);
    s.w.setOwner(aAnn);
    auto keyToken=[&](const std::string& acc,const std::string& name){
        auto tk=s.w.apiTicket(acc,s.now,name).get("ticket").string();
        CHECK(s.w.signInTicket(tk,"","g",s.now).status==200);
        return s.w.apiNoticeToken(acc,s.now).get("token").string();};
    auto ta=keyToken(aAnn,"ann"),tb=keyToken(aBob,"bob"),tc=keyToken(aCid,"cid");
    CHECK(!ta.empty()&&!tb.empty()&&!tc.empty());
    CHECK(s.say("nope",titleEv(1,of::TitleWaiting,0))==403);
    CHECK(s.say(ta,titleEv(1,of::TitleWaiting,0))==200);
    CHECK(s.say(tb,titleEv(1,of::TitleWaiting,0))==200);
    // Non-owner cannot post leader phases (StartNewGame, GateLoad, AllowLoad), but can post ReadyNewGame and Idle.
    CHECK(s.say(tb,titleEv(1,of::TitleStartNewGame,1,2))==403);
    CHECK(s.say(tb,titleEv(1,of::TitleGateLoad,1))==403);
    CHECK(s.say(tb,titleEv(1,of::TitleAllowLoad,1))==403);
    CHECK(s.say(tb,titleEv(1,of::TitleReadyNewGame,1,2))==200);
    // Owner can post leader phases; read returns own and others with accurate leader flag.
    auto rOwn=s.read(ta,"titleflow");CHECK(rOwn.size()==2);
    int64_t annParty=0,bobParty=0;bool sawAnnOwn=false,sawBobLeader=false,sawAnnLeader=false;
    for(auto& e:rOwn){
        if(e.get("name").string()=="ann"){annParty=e.get("party").integer();sawAnnOwn=e.get("own").boolean();sawAnnLeader=e.get("leader").boolean();}
        if(e.get("name").string()=="bob"){bobParty=e.get("party").integer();sawBobLeader=e.get("leader").boolean();}
    }
    CHECK(annParty>0&&bobParty>0&&annParty!=bobParty&&sawAnnOwn&&sawAnnLeader&&!sawBobLeader);
    // Client-supplied party is ignored (bob cannot overwrite ann's entry).
    CHECK(s.say(tb,titleEv(1,of::TitleWaiting,1,255,255,1000,annParty))==200);
    for(auto& e:s.read(tc,"titleflow"))if(e.get("party").integer()==annParty)CHECK(e.get("name").string()=="ann");
    // StartNewGame, GateLoad, AllowLoad (with slot and free-pick).
    CHECK(s.say(ta,titleEv(1,of::TitleStartNewGame,2,3))==200);
    auto rBob=s.read(tb,"titleflow");CHECK(rBob.size()==2);
    int64_t stampBefore=0;bool sawAnn=false;
    for(auto& e:rBob)if(e.get("name").string()=="ann"){
        sawAnn=true;
        CHECK(e.get("value").integer()==of::TitleStartNewGame&&e.get("leader").boolean()&&e.get("data").items()[0].integer()==2&&e.get("data").items()[1].integer()==3);
        stampBefore=e.get("stamp").integer();}
    CHECK(sawAnn&&stampBefore>0);
    // Idempotent repeat refreshes expiry without bumping stamp; older nonce is refused (409), Idle (0) still allowed.
    s.now+=5;CHECK(s.say(ta,titleEv(1,of::TitleStartNewGame,2,3))==200);
    bool sawRepeat=false;
    for(auto& e:s.read(tb,"titleflow"))if(e.get("name").string()=="ann"){sawRepeat=true;CHECK(e.get("stamp").integer()==stampBefore&&e.get("age").integer()==0);}
    CHECK(sawRepeat);
    CHECK(s.say(ta,titleEv(1,of::TitleGateLoad,1))==409);
    CHECK(s.say(ta,titleEv(1,of::TitleGateLoad,3))==200);
    CHECK(s.say(ta,titleEv(1,of::TitleAllowLoad,4,255,15,255))==200);
    CHECK(s.say(ta,titleEv(1,of::TitleAllowLoad,5,255,255,1000))==200);
    CHECK(s.say(tb,titleEv(1,of::TitleIdle,0))==200);
    // Payload validation.
    CHECK(s.say(ta,titleEv(0,of::TitleWaiting,0))==400&&s.say(ta,titleEv(of::TitleKeyMost+1,of::TitleWaiting,0))==400);
    CHECK(s.say(ta,titleEv(1,6,1))==400);
    CHECK(s.say(ta,titleEv(1,of::TitleStartNewGame,0,2))==400&&s.say(ta,titleEv(1,of::TitleStartNewGame,6,5))==400);
    CHECK(s.say(ta,titleEv(1,of::TitleStartNewGame,6,2,1,0))==400);
    CHECK(s.say(ta,titleEv(1,of::TitleAllowLoad,6,255,15,1000))==400&&s.say(ta,titleEv(1,of::TitleAllowLoad,6,255,16,0))==400&&s.say(ta,titleEv(1,of::TitleAllowLoad,6,2,255,1000))==400);
    CHECK(s.say(ta,R"({"kind":"titleflow","key":1,"value":1,"data":[0,255,255]})")==400);
    // Turning story_save off hides titleflow on read too.
    s.w.setPolicy([]{Policy p=presetPolicy("friends");setPolicy(p,"identity=keys");setPolicy(p,"story_save=off");return p;}());
    CHECK(s.read(tb,"titleflow").empty());
    s.w.setPolicy([]{Policy p=presetPolicy("friends");setPolicy(p,"identity=keys");return p;}());
    CHECK(!s.read(tb,"titleflow").empty());
    // Kick removes the kicked player's titleflow entry.
    auto bobId=s.w.apiMe(aBob).get("player").string();CHECK(!bobId.empty());
    s.w.kick(bobId);
    for(auto& e:s.read(tc,"titleflow"))CHECK(e.get("name").string()!="bob");
    // A server without keys (the Friends preset a host's launcher starts): the owner key's game never signs in there, so the
    // launcher names the host's game by the account it signs in as (--host-account). That game leads; nobody else does.
    {Server h;h.w.setOwner(aAnn);h.w.setHostAccount("76561198000000001");
     auto th=h.token("76561198000000001"),tg=h.token("p78");
     CHECK(h.raw("POST","/s3cret/coop/events",titleEv(1,of::TitleWaiting,0),{{"x-coop-token",th}}).body.find("\"leader\":true")!=std::string::npos);
     CHECK(h.raw("POST","/s3cret/coop/events",titleEv(1,of::TitleWaiting,0),{{"x-coop-token",tg}}).body.find("\"leader\":false")!=std::string::npos);
     CHECK(h.say(tg,titleEv(1,of::TitleAllowLoad,1,255,15,255))==403&&h.say(tg,titleEv(1,of::TitleGateLoad,1))==403);   // a guest never leads
     CHECK(h.say(th,titleEv(1,of::TitleAllowLoad,1,255,15,255))==200);
     bool hostLeads=false,guestLeads=false;
     for(auto& e:h.read(tg,"titleflow")){if(e.get("name").string()=="76561198000000001")hostLeads=e.get("leader").boolean();if(e.get("name").string()=="p78")guestLeads=e.get("leader").boolean();}
     CHECK(hostLeads&&!guestLeads);
     // Without an owner key too (a server started by hand with --host-account): the host account alone leads.
     Server n;n.w.setHostAccount("p77");auto tn=n.token("p77"),to=n.token("p78");
     CHECK(n.say(to,titleEv(1,of::TitleGateLoad,1))==403&&n.say(tn,titleEv(1,of::TitleGateLoad,1))==200);
     // Under keys the host account names nobody: a name is not proof, and the owner key's game is the host there.
     h.w.setPolicy([]{Policy p=presetPolicy("friends");setPolicy(p,"identity=keys");return p;}());
     {auto r=h.raw("POST","/s3cret/coop/events",titleEv(1,of::TitleGateLoad,2),{{"x-coop-token",th}});CHECK(r.status==403&&r.body.find("titleflow-leader")!=std::string::npos);}
     // A key is never a host account (the owner key is --owner).
     bool refused=false;try{h.w.setHostAccount(aBob);}catch(const std::exception&){refused=true;}CHECK(refused);}
    // Per-player cap (4 sessions) and flood limit (20 per 10 s).
    Server lim;auto la=lim.token("ann");
    for(int i=1;i<=4;++i)CHECK(lim.say(la,titleEv(i,of::TitleWaiting,0))==200);
    CHECK(lim.say(la,titleEv(5,of::TitleWaiting,0))==429);
    CHECK(lim.say(la,titleEv(2,of::TitleWaiting,1))==200);   // updating existing session still allowed
    Server fl;auto fa=fl.token("ann");int ok=0;for(int i=0;i<30;++i)if(fl.say(fa,titleEv(1,of::TitleWaiting,i))==200)++ok;CHECK(ok==20);
    fl.now+=10;CHECK(fl.say(fa,titleEv(1,of::TitleWaiting,100))==200);
    // Expiry after TitleKeepSeconds (60 s).
    Server kp;auto ka=kp.token("ann"),kb=kp.token("bob");CHECK(kp.say(ka,titleEv(1,of::TitleWaiting,0))==200);
    kp.now+=of::TitleKeepSeconds-1;CHECK(kp.read(kb,"titleflow").size()==1);
    kp.now+=2;CHECK(kp.read(kb,"titleflow").empty());
}
int main(){presets();if(failures)return 1;plans();rule();watchRule();limits();steps();keep();claims();claimLimits();hides();settings();subtitles();titleflows();std::puts(failures?"story events test FAILED":"story events test passed");return failures?1:0;}
