// The story fact set (storyfacts.h, kind `fact` of the events surface): the list and its classes, the merge rules, the HTTP surface
// (the notice token, the rule `cargo`, the checks, the flood limit), what each player reads (the whole set, his own entries too),
// three players converging, the leader's priority, the world file (the facts stay across a restart), the keep time, and the
// story state's summary. Mutants: world/test_mutants.py.
#include "front.h"
#include "api.h"
#include "storyfacts.h"
#include "identity.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace world;
namespace sf=world::storyfacts;
namespace id=world::identity;
using json::Value;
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
    json::Value said(const std::string& t,const std::string& body){auto r=raw("POST","/s3cret/coop/events",body,{{"x-coop-token",t}});return r.status==200?json::parse(r.body):json::Value();}
    std::map<int64_t,json::Value> facts(const std::string& t,const std::string& since=""){
        std::map<int64_t,json::Value> out;auto r=raw("GET","/s3cret/coop/events"+(since.empty()?std::string():"?since="+since),"",{{"x-coop-token",t}});CHECK(r.status==200);if(r.status!=200)return out;
        const auto doc=json::parse(r.body);
        for(auto& e:doc.get("events").items())if(e.get("kind").string()=="fact")out[e.get("key").integer()]=e;
        return out;}
    int64_t value(const std::string& t,int64_t id){auto m=facts(t);return m.count(id)?m[id].get("value").integer():-1;}
};
static std::string fact(int64_t id,int64_t value){char b[128];std::snprintf(b,sizeof b,R"({"kind":"fact","key":%lld,"value":%lld})",(long long)id,(long long)value);return b;}
// A server with identity keys: the owner (the leader) and two players, each with a notice token.
struct KeyServer {
    World w{[]{return "ktok"+std::to_string(++counter);}};int64_t now=Now;id::Keys owner=id::makeKeys(),bob=id::makeKeys();std::string lead,other;
    KeyServer(){
        w.setOwner(id::account(owner.pub));Policy p=presetPolicy("friends");setPolicy(p,"identity=keys");w.setPolicy(p);
        for(auto [keys,name,out]:{std::tuple{&owner,"Ann",&lead},std::tuple{&bob,"Bob",&other}}){
            auto ticket=w.apiTicket(id::account(keys->pub),now,name).get("ticket").string();CHECK(w.signInTicket(ticket,"","g",now).status==200);
            *out=w.apiNoticeToken(id::account(keys->pub),now).get("token").string();CHECK(!out->empty());}
    }
    int say(const std::string& t,const std::string& body){return w.eventSay(t,body,now).status;}
    std::map<int64_t,json::Value> facts(const std::string& t){
        std::map<int64_t,json::Value> out;auto r=w.eventRead(t,"",now);CHECK(r.status==200);const auto doc=json::parse(r.body);
        for(auto& e:doc.get("events").items())if(e.get("kind").string()=="fact")out[e.get("key").integer()]=e;
        return out;}
    int64_t value(const std::string& t,int64_t k){auto m=facts(t);return m.count(k)?m[k].get("value").integer():-1;}
};
// One fact of each class.
static int64_t firstOf(sf::Cls cls,sf::Kind kind=sf::Bool){for(auto& r:sf::rows())if(r.cls==cls&&r.kind==kind)return r.id;CHECK(false);return 0;}
static void list(){
    const auto& rows=sf::rows();CHECK(rows.size()==158);
    std::map<int64_t,int> ids;int cls[4]={0,0,0,0},ints=0,risingBad=0;
    for(auto& r:rows){++ids[r.id];++cls[r.cls];ints+=r.kind==sf::Int;CHECK(r.id>=1&&r.id<(int64_t(1)<<52));CHECK(sf::find(r.id)==&r);if(r.rising!=(r.cls!=sf::C))++risingBad;}
    CHECK(ids.size()==rows.size());                                   // no two facts share an id
    CHECK(cls[sf::C]==21&&cls[sf::P]==40&&cls[sf::F]==96&&cls[sf::G]==1&&ints==1&&risingBad==0);
    CHECK(sf::find(0)==nullptr&&sf::find(12345)==nullptr);
    // The first row's GUID ab55a33f-9ad6-7247-b168-47223c77f90d as the game holds it: the id the mod makes from the same bytes.
    const uint8_t guid[16]={0x3f,0xa3,0x55,0xab,0xd6,0x9a,0x47,0x72,0xb1,0x68,0x47,0x22,0x3c,0x77,0xf9,0x0d};
    CHECK(sf::keyOfGuid(guid)==rows[0].id&&std::string(rows[0].name)=="ldf_00010_Cs00S00100_AlreadyPlaying");
    CHECK(std::string(sf::find(firstOf(sf::G,sf::Int))->name)=="ldf_story_progression_int");
}
static void rules(){
    const sf::Row* c=sf::find(firstOf(sf::C));const sf::Row* p=sf::find(firstOf(sf::P));const sf::Row* g=sf::find(firstOf(sf::G,sf::Int));
    sf::Held none;
    auto held=[](int64_t v,bool leader=false,int64_t at=100){sf::Held h;h.have=true;h.value=v;h.leader=leader;h.at=at;return h;};
    CHECK(sf::merge(nullptr,none,1,false,0).bad);                    // not a story fact
    CHECK(sf::merge(p,none,2,false,0).bad&&sf::merge(p,none,-1,false,0).bad&&sf::merge(g,none,sf::ValueMax+1,false,0).bad&&sf::merge(g,none,-1,false,0).bad);
    CHECK(!sf::merge(g,none,sf::ValueMax,false,0).bad);
    CHECK(sf::merge(g,none,1459095,false,0).take);   // a finished story's progression integer, read live
    CHECK(sf::merge(p,none,1,false,0).take&&sf::merge(c,none,0,false,0).take);   // the first say is taken
    CHECK(!sf::merge(p,held(1),1,false,0).take);                     // the same value changes nothing
    CHECK(sf::merge(p,held(0),1,false,0).take&&!sf::merge(p,held(1),0,false,0).take);   // P rises only
    CHECK(sf::merge(g,held(5),9,false,0).take&&!sf::merge(g,held(9),5,false,0).take);   // G takes the higher
    CHECK(sf::merge(c,held(1),0,false,500).take&&sf::merge(c,held(0),1,false,500).take);   // C goes both ways, the last writer wins
    CHECK(!sf::merge(c,held(1,true,100),0,false,101).take);          // the leader's change stands for LeaderSeconds ...
    CHECK(sf::merge(c,held(1,true,100),0,false,100+sf::LeaderSeconds).take);   // ... and then the last writer wins
    CHECK(sf::merge(c,held(1,true,100),0,true,101).take);            // the leader himself may change it again
    CHECK(sf::merge(c,held(1,false,100),0,false,101).take);          // another player's change does not stand
}
static void surface(){
    Server s;auto ta=s.token("ann"),tb=s.token("bob");
    const int64_t p=firstOf(sf::P),c=firstOf(sf::C),g=firstOf(sf::G,sf::Int);
    CHECK(s.say("nope",fact(p,1))==403);
    CHECK(s.say(ta,fact(p,1))==200);
    auto rb=s.facts(tb);CHECK(rb.size()==1&&rb[p].get("value").integer()==1&&rb[p].get("name").string()=="ann"&&!rb[p].get("own").boolean()&&!rb[p].get("leader").boolean());
    CHECK(s.facts(ta).count(p)==1&&s.facts(ta)[p].get("own").boolean());   // his own entry comes back too: he learns what the server holds
    // Rising: a lower value from another player is kept out, and the answer says what the server holds.
    CHECK(s.say(tb,fact(p,0))==200&&s.value(ta,p)==1);
    auto a=s.said(tb,fact(p,0));CHECK(a.get("kept").integer()==1&&a.get("why").string().find("rising")==0);
    CHECK(s.say(ta,fact(g,7))==200&&s.say(tb,fact(g,12))==200&&s.say(ta,fact(g,9))==200&&s.value(tb,g)==12);
    // Scene conditions both ways: the last writer.
    s.now+=10;CHECK(s.say(ta,fact(c,1))==200&&s.value(tb,c)==1);s.now+=10;CHECK(s.say(tb,fact(c,0))==200&&s.value(ta,c)==0);
    // since: only what changed after it.
    auto r=s.raw("GET","/s3cret/coop/events","",{{"x-coop-token",ta}});const std::string version=json::parse(r.body).get("version").string();
    CHECK(s.facts(ta,version).empty());s.now+=1;CHECK(s.say(tb,fact(c,1))==200);auto later=s.facts(ta,version);CHECK(later.size()==1&&later.count(c)==1);
    // The checks.
    CHECK(s.say(ta,fact(12345,1))==400);                                  // not on the list
    CHECK(s.say(ta,fact(p,2))==400&&s.say(ta,fact(p,-1))==400&&s.say(ta,fact(g,sf::ValueMax+1))==400&&s.say(ta,fact(g,sf::ValueMax))==200);
    CHECK(s.say(ta,R"({"kind":"fact","key":1.5,"value":1})")==400&&s.say(ta,R"({"kind":"fact","value":1})")==400);
}
static void rule(){
    Server off({"cargo=off"});auto ta=off.token("ann");CHECK(off.say(ta,fact(firstOf(sf::P),1))==403);
    Server on;auto xa=on.token("ann"),xb=on.token("bob");const int64_t p=firstOf(sf::P);
    CHECK(on.say(xa,fact(p,1))==200&&on.facts(xb).size()==1);
    on.w.setPolicy([]{Policy q=presetPolicy("friends");q.identity="none";setPolicy(q,"cargo=off");return q;}());
    CHECK(on.facts(xb).empty());                                         // read under the rule too
    on.w.setPolicy([]{Policy q=presetPolicy("friends");q.identity="none";return q;}());
    CHECK(on.facts(xb).size()==1);                                       // the set was kept
}
static void leader(){
    KeyServer s;const int64_t c=firstOf(sf::C);
    CHECK(s.say(s.lead,fact(c,1))==200);CHECK(s.facts(s.other)[c].get("leader").boolean());
    s.now+=1;CHECK(s.say(s.other,fact(c,0))==200&&s.value(s.lead,c)==1);   // within 3 s the leader's value stands
    s.now+=3;CHECK(s.say(s.other,fact(c,0))==200&&s.value(s.lead,c)==0);   // later the last writer wins
    CHECK(!s.facts(s.lead)[c].get("leader").boolean());
    s.now+=1;CHECK(s.say(s.lead,fact(c,1))==200&&s.value(s.other,c)==1);   // the leader may take it back at once
    // The leader's flag is the server's: a say cannot claim it.
    s.now+=10;CHECK(s.say(s.other,R"({"kind":"fact","key":)"+std::to_string(c)+R"(,"value":0,"leader":1,"data":[1]})")==200&&!s.facts(s.lead)[c].get("leader").boolean());
}
static void converge(){
    // Three games say what changed in their own worlds in any order; the set is the same for all, and no player's progress is lost.
    Server s;auto t1=s.token("ann"),t2=s.token("bob"),t3=s.token("cy");const int64_t p=firstOf(sf::P),g=firstOf(sf::G,sf::Int);
    int64_t f=0;for(auto& r:sf::rows())if(r.cls==sf::F){f=r.id;break;}
    CHECK(s.say(t1,fact(p,1))==200&&s.say(t2,fact(g,4))==200&&s.say(t3,fact(f,1))==200&&s.say(t3,fact(g,3))==200&&s.say(t1,fact(g,6))==200&&s.say(t2,fact(p,0))==200);
    for(auto* t:{&t1,&t2,&t3}){auto m=s.facts(*t);CHECK(m.size()==3&&m[p].get("value").integer()==1&&m[g].get("value").integer()==6&&m[f].get("value").integer()==1);}
}
static void flood(){
    Server s;auto ta=s.token("ann");int ok=0;
    for(size_t i=0;i<sf::SayBurst+20;++i)if(s.say(ta,fact(sf::rows()[i%sf::rows().size()].id,1))==200)++ok;
    CHECK(ok==int(sf::SayBurst));s.now+=sf::SayWindowSeconds;CHECK(s.say(ta,fact(firstOf(sf::P),1))==200);
    Server t;auto tb=t.token("bob");auto tc=t.token("cy");for(size_t i=0;i<sf::SayBurst;++i)t.say(tb,fact(firstOf(sf::C),i%2));
    CHECK(t.say(tc,fact(firstOf(sf::P),1))==200);                         // his limit is his own
}
static void keep(){
    Server s;auto ta=s.token("ann"),tb=s.token("bob");const int64_t p=firstOf(sf::P);
    CHECK(s.say(ta,fact(p,1))==200);
    s.now+=sf::KeepSeconds-60;tb=s.token("bob");CHECK(s.value(tb,p)==1);       // not an hour: the group's progress stays
    s.now+=120;tb=s.token("bob");CHECK(s.facts(tb).empty());
}
static void saved(){
    KeyServer s;const int64_t p=firstOf(sf::P),c=firstOf(sf::C),g=firstOf(sf::G,sf::Int);
    CHECK(s.say(s.lead,fact(c,1))==200&&s.say(s.other,fact(p,1))==200&&s.say(s.other,fact(g,40))==200);
    auto snap=s.w.snapshot();
    World r;r.restore(snap);
    auto reread=[&](const std::string& t){std::map<int64_t,json::Value> out;auto x=r.eventRead(t,"",s.now);CHECK(x.status==200);const auto doc=json::parse(x.body);
        for(auto& e:doc.get("events").items()){if(e.get("kind").string()=="fact")out[e.get("key").integer()]=e;}
        return out;};
    // The restored world knows the players but not their notice tokens: ask for new ones.
    const std::string t1=r.apiNoticeToken(id::account(s.owner.pub),s.now).get("token").string(),t2=r.apiNoticeToken(id::account(s.bob.pub),s.now).get("token").string();
    auto m=reread(t2);CHECK(m.size()==3&&m[p].get("value").integer()==1&&m[g].get("value").integer()==40&&m[c].get("value").integer()==1);
    CHECK(m[c].get("leader").boolean()&&!m[p].get("leader").boolean());
    CHECK(r.eventSay(t2,fact(p,0),s.now).status==200&&reread(t1)[p].get("value").integer()==1);   // the rules hold after a restart
    // A world file with a fact off the list, or a bool of 5, is refused.
    auto list=snap.get("facts");CHECK(list.items().size()==3);if(list.items().size()!=3)return;
    auto changed=[&](const char* field,int64_t to){Value out=Value::array();for(auto v:list.items()){v.set(field,to);out.push(v);}auto bad=snap;bad.set("facts",out);return bad;};
    bool threw=false;try{World x;x.restore(changed("key",777));}catch(const std::exception&){threw=true;}CHECK(threw);
    threw=false;try{World x;x.restore(changed("value",5));}catch(const std::exception&){threw=true;}CHECK(threw);   // a bool of 5 (and a P fact above 1)
    // A player gone from the world: the fact stays (his name is lost, not the progress).
    Value one=Value::array();{auto v=list.items()[0];v.set("by","nobody");one.push(v);}auto gone=snap;gone.set("facts",one);
    World y;y.restore(gone);
}
static void summary(){
    Server s({"dashboard=players"});auto ta=s.token("ann");const int64_t p=firstOf(sf::P),g=firstOf(sf::G,sf::Int);
    auto read=[&]{auto r=s.w.storyStateRead(ta,"",s.now,"");CHECK(r.status==200);return json::parse(r.body);};
    CHECK(!read().has("facts"));                                         // no fact, no field: the documents before are unchanged
    CHECK(s.say(ta,fact(p,1))==200&&s.say(ta,fact(g,5))==200);
    auto d=read();CHECK(d.has("facts")&&d.get("facts").get("known").integer()==2&&d.get("facts").get("set").integer()==2&&d.get("facts").get("of").integer()==158);
    const auto rev=d.get("revision").integer();
    s.now+=3;CHECK(read().get("revision").integer()==rev);               // time alone changes nothing
    CHECK(s.say(ta,fact(g,6))==200);CHECK(read().get("revision").integer()>rev);   // a value does
    Server off({"cargo=off","dashboard=players"});auto to=off.token("ann");auto r=off.w.storyStateRead(to,"",off.now,"");CHECK(r.status==200&&!json::parse(r.body).has("facts"));
}
int main(){list();rules();surface();rule();leader();converge();flood();keep();saved();summary();std::puts(failures?"story facts test FAILED":"story facts test passed");return failures?1:0;}
