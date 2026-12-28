// The orders a group handed in (orderdone.h, kind `orderdone` of the events surface): what is accepted, who may take one back,
// what every player reads, the rule `cargo`, the world file and the keep time. Mutants: world/test_mutants.py.
#include "front.h"
#include "api.h"
#include "orderdone.h"
#include "identity.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace world;
namespace id=world::identity;
using json::Value;
constexpr int64_t Now=1800000000;
struct Server {
    static unsigned& counter(){static unsigned n=0;return n;}
    World w{[]{return "tok"+std::to_string(++counter());}};int64_t now=Now;
    id::Keys anna=id::makeKeys(),bob=id::makeKeys();std::string a,b;
    Server(){w.setOwner(id::account(anna.pub));Policy p=presetPolicy("friends");setPolicy(p,"identity=keys");w.setPolicy(p);enter();}
    void enter(){
        for(auto [keys,name,out]:{std::tuple{&anna,"Anna",&a},std::tuple{&bob,"Bob",&b}}){
            auto ticket=w.apiTicket(id::account(keys->pub),now,name).get("ticket").string();CHECK(w.signInTicket(ticket,"","g",now).status==200);
            *out=w.apiNoticeToken(id::account(keys->pub),now).get("token").string();CHECK(!out->empty());}}
    int say(const std::string& t,int64_t key,int64_t value,const std::string& data=""){
        return w.eventSay(t,"{\"kind\":\"orderdone\",\"key\":"+std::to_string(key)+",\"value\":"+std::to_string(value)+(data.empty()?"":",\"data\":"+data)+"}",now).status;}
    static std::map<int64_t,Value> read(World& w,const std::string& t,int64_t now){
        std::map<int64_t,Value> out;auto r=w.eventRead(t,"",now);CHECK(r.status==200);if(r.status!=200)return out;
        const auto doc=json::parse(r.body);for(auto& e:doc.get("events").items())if(e.get("kind").string()=="orderdone")out[e.get("key").integer()]=e;
        return out;}
    std::map<int64_t,Value> read(const std::string& t){return read(w,t,now);}
};
static int64_t state(const Value& e){return e.get("data").items().size()==3?e.get("data").items()[1].integer():-1;}
static int64_t limit(const Value& e){return e.get("data").items().size()==3?e.get("data").items()[2].integer():-1;}
int main(){
    { Server s;CHECK(s.say(s.a,144,1,"[202,2,2]")==200);
      auto m=s.read(s.b);CHECK(m.size()==1&&m[144].get("value").integer()==1&&state(m[144])==2&&m[144].get("name").string()=="Anna"&&!m[144].get("own").boolean());
      m=s.read(s.a);CHECK(m.size()==1&&m[144].get("own").boolean());
      // Bob hands it in too: Anna stays the one who did, a further state counts, a lower one does not
      CHECK(s.say(s.b,144,1,"[202,1,2]")==200&&state(s.read(s.b)[144])==2);
      CHECK(s.say(s.b,144,1,"[202,3,2]")==200);m=s.read(s.b);CHECK(state(m[144])==3&&m[144].get("name").string()=="Anna");
      CHECK(s.say(s.b,144,1)==200&&state(s.read(s.b)[144])==3);
      // the stars it may give: the most anyone said, on its own too, and never at the cost of the state
      CHECK(s.say(s.b,144,1,"[202,1,4]")==200);m=s.read(s.b);CHECK(state(m[144])==3&&limit(m[144])==4);
      CHECK(s.say(s.b,144,1,"[202,3,1]")==200&&limit(s.read(s.b)[144])==4&&s.say(s.b,144,1,"[203,3,5]")==200);m=s.read(s.b);CHECK(limit(m[144])==4&&m[144].get("data").items()[0].integer()==202);
      // Only the one who said it takes it back; then it may be handed in anew
      CHECK(s.say(s.b,144,0)==200&&s.read(s.a)[144].get("value").integer()==1);
      CHECK(s.say(s.a,144,0)==200&&s.read(s.b)[144].get("value").integer()==0&&s.read(s.b)[144].get("data").items().empty());
      CHECK(s.say(s.b,144,1,"[202,2,2]")==200);m=s.read(s.a);CHECK(m[144].get("value").integer()==1&&m[144].get("name").string()=="Bob"&&state(m[144])==2); }
    { Server s;CHECK(s.say(s.a,142,1)==200&&s.read(s.b)[142].get("data").items().empty());
      for(auto bad:{"[202]","[202,2]","[202,0,2]","[202,4,2]","[-1,2,2]","[202,2,6]","[202,2,-1]","[202,2,1,1]","[202.5,2,2]","{\"a\":1}","[1e9,2,2]"})CHECK(s.say(s.a,143,1,bad)==400);
      CHECK(s.say(s.a,0,1)==400&&s.say(s.a,143,2)==400&&s.say(s.a,int64_t(1)<<40,1)==400&&s.say(s.a,142,0,"[202,2,2]")==400);
      CHECK(s.read(s.a).size()==1);
      CHECK(s.say(s.a,999,0)==200&&s.read(s.a).size()==1); }   // nothing to take back
    // The rule `cargo`: neither said nor read
    { Server s;CHECK(s.say(s.a,144,1)==200);auto p=s.w.policy();p.cargo="off";s.w.setPolicy(p);CHECK(s.say(s.a,146,1)==403&&s.read(s.b).empty()); }
    // The rule itself, in words
    { Server s;auto p=s.w.policy();setPolicy(p,"story_finish=one");CHECK(p.storyFinish=="one");s.w.setPolicy(p);
      bool worded=false;for(auto& [k,v]:policyItems(p))worded|=settingText(k,v,2).find("finishes the order for everyone")!=std::string::npos;CHECK(worded); }
    // Kept across a restart, for longer than a day, and not for ever
    { Server s;CHECK(s.say(s.a,144,1,"[202,2,2]")==200&&s.say(s.b,146,1)==200&&s.say(s.b,146,0)==200);
      const auto snap=s.w.snapshot();World r;r.restore(snap);const std::string t=r.apiNoticeToken(id::account(s.bob.pub),s.now).get("token").string();
      auto m=Server::read(r,t,s.now);CHECK(m.size()==2&&state(m[144])==2&&m[144].get("name").string()=="Anna"&&m[146].get("value").integer()==0);
      auto broken=snap;Value list=Value::array();for(auto v:snap.get("orders_done").items()){v.set("value",int64_t(7));list.push(v);}broken.set("orders_done",list);
      bool threw=false;try{World x;x.restore(broken);}catch(const std::exception&){threw=true;}CHECK(threw&&list.items().size()==2);
      s.now+=30*24*3600;s.enter();CHECK(state(s.read(s.b)[144])==2);
      s.now+=orderdone::KeepSeconds;s.enter();CHECK(s.read(s.b).empty()); }
    if(failures)return 1;
    std::puts("finished order checks passed");
}
