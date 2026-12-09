// Mission event timers kept in step (world.h TimerKeepSeconds; kind `timer` of the events surface) through the HTTP
// surface: the notice token only; the rule `cargo` decides; the key, the state and the four numbers are checked; one
// entry per timer and player under his own party; a player keeps at most TimerPerPlayer and says TimerBurst per window;
// the others read it with its age, never their own; it is gone after TimerKeepSeconds.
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
    std::vector<json::Value> timers(const std::string& t){
        std::vector<json::Value> out;auto r=raw("GET","/s3cret/coop/events","",{{"x-coop-token",t}});CHECK(r.status==200);if(r.status!=200)return out;
        const auto doc=json::parse(r.body);
        for(auto& e:doc.get("events").items()){if(e.get("kind").string()=="timer")out.push_back(e);}
        return out;}
};
static int64_t keyOf(int64_t mission,int64_t id){return (mission<<20)|id;}
static std::string body(int64_t key,int state,double id,double limit=600,double elapsed=12.5,int display=1){
    char b[256];std::snprintf(b,sizeof b,R"({"kind":"timer","key":%lld,"value":%d,"data":[%.0f,%g,%g,%d]})",(long long)key,state,id,limit,elapsed,display);return b;}
static void basics(){
    Server s;auto ta=s.token("ann"),tb=s.token("bob");const int64_t k=keyOf(60,2);
    CHECK(s.say("nope",body(k,1,2))==403);
    CHECK(s.say(ta,body(k,1,2))==200);
    auto r=s.timers(tb);CHECK(r.size()==1);
    if(r.size()==1){auto& e=r[0];CHECK(e.get("key").integer()==k&&e.get("value").integer()==1&&e.get("party").integer()!=0&&e.get("age").integer()==0);
        CHECK(e.get("name").string()=="ann"&&e.get("data").items().size()==4&&e.get("data").items()[1].integer()==600&&e.get("data").items()[2].real()==12.5);}
    CHECK(s.timers(ta).empty());                                   // never his own
    s.now+=5;CHECK(s.say(ta,body(k,1,2,600,17.5))==200);          // said again: the same entry, newer
    r=s.timers(tb);CHECK(r.size()==1&&r[0].get("age").integer()==0);
    // Two players: two entries under two parties.
    CHECK(s.say(tb,body(k,1,2,600,3))==200);
    auto ra=s.timers(ta);CHECK(ra.size()==1&&ra[0].get("name").string()=="bob");
    CHECK(s.timers(tb).size()==1&&s.timers(tb)[0].get("party").integer()!=ra[0].get("party").integer());
}
static void checks(){
    Server s;auto ta=s.token("ann");const int64_t k=keyOf(60,2);
    CHECK(s.say(ta,body(k,5,2))==400);                              // a state above 4
    CHECK(s.say(ta,body(k,1,3))==400);                              // another timer id than the key's
    CHECK(s.say(ta,body(0,1,0))==400);                              // no key
    CHECK(s.say(ta,body(k,1,2,-1))==400&&s.say(ta,body(k,1,2,600,-1))==400&&s.say(ta,body(k,1,2,1e8))==400);
    CHECK(s.say(ta,body(k,1,2,600,12,3))==400);                     // a display above 2
    CHECK(s.say(ta,R"({"kind":"timer","key":122880002,"value":1,"data":[2,600,1]})")==400);
    CHECK(s.say(ta,R"({"kind":"timer","key":122880002,"value":1})")==400);
    CHECK(s.say(ta,R"({"kind":"timer","key":62914562,"value":1,"data":[2.5,600,1,1]})")==400);
    CHECK(s.say(ta,body(k,4,2,600,600,2))==200);
}
static void rule(){
    Server off({"cargo=off"});auto ta=off.token("ann"),tb=off.token("bob");
    CHECK(off.say(ta,body(keyOf(60,2),1,2))==403);
    Server on;auto xa=on.token("ann"),xb=on.token("bob");CHECK(on.say(xa,body(keyOf(60,2),1,2))==200&&on.timers(xb).size()==1);
    on.w.setPolicy([]{Policy p=presetPolicy("friends");p.identity="none";setPolicy(p,"cargo=off");return p;}());
    CHECK(on.timers(xb).empty());                                   // read under the rule too
    (void)ta;(void)tb;
}
static void limits(){
    Server s;auto ta=s.token("ann"),tb=s.token("bob");
    for(int i=0;i<16;++i)CHECK(s.say(ta,body(keyOf(60,i),1,i))==200);
    CHECK(s.say(ta,body(keyOf(60,16),1,16))==429);                  // the 17th timer
    CHECK(s.say(ta,body(keyOf(60,3),1,3))==200);                    // one he has: no new entry
    CHECK(s.say(tb,body(keyOf(60,16),1,16))==200);                  // his limit is his own
    // Flood: 60 says in 10 s.
    Server f;auto fa=f.token("ann");int ok=0;for(int i=0;i<70;++i)if(f.say(fa,body(keyOf(60,1),1,1,600,i))==200)++ok;
    CHECK(ok==60);f.now+=10;CHECK(f.say(fa,body(keyOf(60,1),1,1))==200);
}
static void keep(){
    Server s;auto ta=s.token("ann"),tb=s.token("bob");CHECK(s.say(ta,body(keyOf(60,2),1,2))==200);
    s.now+=29;CHECK(s.timers(tb).size()==1&&s.timers(tb)[0].get("age").integer()==29);
    s.now+=2;CHECK(s.timers(tb).empty());
}
int main(){basics();checks();rule();limits();keep();std::puts(failures?"timers test FAILED":"timers test passed");return failures?1:0;}
