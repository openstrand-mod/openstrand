// The story cutscene plans (kind `cutplan`, mod/cutfollow.h) and the mission step stream (kind `step`, mod/missionsteps.h) of the
// events surface: the notice token only; the rule `cutscene_skip` decides the plans; the key, the state and the numbers are
// checked; one entry per row and player under his own party; per-player limits and flood limits; the others read them with their
// age, never their own; they are gone after their keep time.
#include "front.h"
#include "api.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace world;
static unsigned counter=0;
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
    CHECK(s.say(ta,plan(k,0))==400&&s.say(ta,plan(k,4))==400&&s.say(ta,plan(0,2))==400&&s.say(ta,plan(int64_t(1)<<52,2))==400);
    CHECK(s.say(ta,plan(k,2,40000))==400&&s.say(ta,plan(k,2,-2))==400&&s.say(ta,R"({"kind":"cutplan","key":5,"value":2,"data":[2.5,1,2,3]})")==400);
    CHECK(s.say(ta,plan(k,2,3,2e6))==400);
    CHECK(s.say(ta,R"({"kind":"cutplan","key":5,"value":2,"data":[1,2,3]})")==400&&s.say(ta,R"({"kind":"cutplan","key":5,"value":2})")==400);
    CHECK(s.say(ta,plan(k,2,-1))==200);
}
static void rule(){
    Server off({"cutscene_skip=each"});auto ta=off.token("ann");CHECK(off.say(ta,plan(5,2))==403);
    Server on;auto xa=on.token("ann"),xb=on.token("bob");CHECK(on.say(xa,plan(5,2))==200&&on.read(xb,"cutplan").size()==1);
    on.w.setPolicy([]{Policy p=presetPolicy("friends");p.identity="none";setPolicy(p,"cutscene_skip=each");return p;}());
    CHECK(on.read(xb,"cutplan").empty());                            // read under the rule too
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
int main(){plans();rule();limits();steps();keep();std::puts(failures?"story events test FAILED":"story events test passed");return failures?1:0;}
