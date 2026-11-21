// Wasted cargo (README "Wasted cargo", wasted.h): what a player's game puts as wasted at a place
// (putWastedBaggages) is kept with an id of the server's; the other players' games are handed it when they ask for that
// place (getWastedBaggages), never their own, never what came before the date they send, as the rule `cargo` shares it;
// one game that takes it (deleteWastedBaggages, owner and id) takes it for everyone; caps per place drop the oldest; a
// body in the wrong form changes nothing; old ones go; the world file keeps them; a withdrawal and the owner's removal
// take them back.
#include "world.h"
#include <cstdio>
using namespace world;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"wasted oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static unsigned counter=0;
static const std::string Ann=playerId("ann"),Bob=playerId("bob"),Carl=playerId("carl");
constexpr int64_t T0=1000000;
static std::string bag(int64_t h,int64_t x,int64_t y=0,int64_t z=0,int64_t broken=0){
    return "{\"h\":"+std::to_string(h)+",\"b\":"+std::to_string(broken)+",\"x\":"+std::to_string(x)+",\"y\":"+std::to_string(y)+",\"z\":"+std::to_string(z)+"}";}
static std::string put(int64_t qid,const std::vector<std::string>& bags){
    std::string list;for(auto& b:bags)list+=(list.empty()?"":",")+b;
    return "{\"qid\":"+std::to_string(qid)+",\"wbs\":["+list+"]}";}
struct Server {
    World w{[]{return "tok"+std::to_string(++counter);}};
    std::map<std::string,std::string> tokens;
    explicit Server(std::vector<const char*> settings={}){Policy p=presetPolicy("friends");p.identity="none";for(auto s:settings)setPolicy(p,s);w.setPolicy(p);}
    void signIn(const std::string& key,const std::string& name){tokens[key]=json::parse(w.signIn(key,name,"g").body).get("session").get("token").string();}
    Reply call(const std::string& who,const char* name,const std::string& body,int64_t now=T0){return w.call(tokens[who],name,body,now);}
    int waste(const std::string& who,int64_t qid,const std::vector<std::string>& bags,int64_t now=T0){return call(who,"putWastedBaggages",put(qid,bags),now).status;}
    // One answer of getWastedBaggages for places (id, lgd).
    std::vector<json::Value> get(const std::string& who,const std::vector<std::pair<int64_t,int64_t>>& places,int64_t now=T0,int64_t* ud=nullptr){
        std::string q;for(auto& [id,lgd]:places)q+=(q.empty()?"":",")+std::string("{\"id\":")+std::to_string(id)+",\"lgd\":"+std::to_string(lgd)+"}";
        auto r=call(who,"getWastedBaggages","{\"qpids\":["+q+"]}",now);CHECK(r.status==200);
        if(r.status!=200)return {};
        const json::Value a=json::parse(r.body);if(ud)*ud=a.get("ud").integer();return a.get("ws").items();}
    int take(const std::string& who,const std::string& uid,const std::string& bid,int64_t now=T0){
        return call(who,"deleteWastedBaggages","{\"reqs\":[{\"uid\":\""+uid+"\",\"bid\":\""+bid+"\"}]}",now).status;}
};
static void pure(){
    std::vector<wasted::Bag> out;
    CHECK(wasted::readPut(json::parse(put(102,{bag(77,100,-200,300,1),bag(78,4)})),out).empty()&&out.size()==2&&out[0].qid==102&&out[0].hash==77
          &&out[0].x==100&&out[0].y==-200&&out[0].z==300&&out[0].broken==1&&out[1].hash==78);
    // Only the game's shapes: a place, at most 64 cases, each a hash and three integers.
    for(auto bad:{std::string("{\"wbs\":[]}"),std::string("{\"qid\":-1,\"wbs\":[]}"),std::string("{\"qid\":1}"),put(1,{"{\"h\":1,\"x\":1,\"y\":2}"}),
                  put(1,{"{\"h\":\"a\",\"x\":1,\"y\":2,\"z\":3}"}),put(1,{"{\"h\":1,\"x\":1.5,\"y\":2,\"z\":3}"}),std::string("[]")}){
        std::vector<wasted::Bag> x;CHECK(!wasted::readPut(json::parse(bad),x).empty()&&x.empty());}
    {std::vector<std::string> many(wasted::MaxPerCall+1,bag(1,0));std::vector<wasted::Bag> x;CHECK(!wasted::readPut(json::parse(put(1,many)),x).empty());}
    std::map<int64_t,int64_t> asks;
    CHECK(wasted::readGet(json::parse("{\"qpids\":[{\"id\":102,\"lgd\":5},{\"id\":102,\"lgd\":3},{\"id\":7}]}"),asks).empty()&&asks.size()==2&&asks[102]==3&&asks[7]==0);
    for(auto bad:{"{}","{\"qpids\":[1]}","{\"qpids\":[{\"id\":-1}]}","{\"qpids\":[{\"id\":1,\"lgd\":\"x\"}]}"}){std::map<int64_t,int64_t> a;CHECK(!wasted::readGet(json::parse(bad),a).empty());}
    std::vector<std::pair<std::string,std::string>> reqs;
    CHECK(wasted::readDelete(json::parse("{\"reqs\":[{\"uid\":\"u\",\"bid\":\"b\"}]}"),reqs).empty()&&reqs.size()==1&&reqs[0].first=="u");
    for(auto bad:{"{}","{\"reqs\":[{\"uid\":\"u\"}]}","{\"reqs\":[{\"uid\":\"\",\"bid\":\"b\"}]}"}){std::vector<std::pair<std::string,std::string>> r;CHECK(!wasted::readDelete(json::parse(bad),r).empty());}
    CHECK(wasted::sinceSeconds(0)==0&&wasted::sinceSeconds(-5)==0&&wasted::sinceSeconds(1700000000)==1700000000&&wasted::sinceSeconds(1700000000123ll)==1700000000);
    // The answer has the game's keys.
    wasted::Bag b;b.id="w1";b.creator=Ann;b.qid=102;b.hash=77;b.broken=1;b.x=1;b.y=2;b.z=3;
    // Handed when put at or after the asked date, in seconds or milliseconds; not his own; not at another place.
    b.put=1700000020;b.stamp=1;const int64_t now=1700000030;
    CHECK(wasted::pick(Bob,{{102,1700000020}},{&b},now).size()==1&&wasted::pick(Bob,{{102,1700000021}},{&b},now).empty());
    CHECK(wasted::pick(Bob,{{102,1700000020000ll}},{&b},now).size()==1&&wasted::pick(Bob,{{102,1700000021000ll}},{&b},now).empty());
    CHECK(wasted::pick(Ann,{{102,0}},{&b},now).empty()&&wasted::pick(Bob,{{103,0}},{&b},now).empty());
    auto r=wasted::response(b);
    CHECK(r.get("qid").integer()==102&&r.get("uid").string()==Ann&&r.get("bid").string()=="w1"&&r.get("wb").get("h").integer()==77&&r.get("wb").get("b").integer()==1&&r.get("wb").get("z").integer()==3);
}
static void shared(){
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");s.signIn("carl","Carl");
    CHECK(s.waste("ann",102,{bag(11,100),bag(12,200)})==200&&s.waste("ann",103,{bag(13,300)})==200);
    // Bob asks at 102: Ann's two, newest first, each with her id and one of the server's; never at another place.
    auto got=s.get("bob",{{102,0}});
    CHECK(got.size()==2);
    if(got.size()==2)CHECK(got[0].get("uid").string()==Ann&&got[0].get("qid").integer()==102&&got[0].get("wb").get("h").integer()==12&&got[1].get("wb").get("h").integer()==11
                           &&got[0].get("bid").string()!=got[1].get("bid").string()&&!got[0].get("bid").string().empty());
    CHECK(s.get("bob",{{104,0}}).empty()&&s.get("bob",{{102,0},{103,0}}).size()==3);
    // Never her own.
    CHECK(s.get("ann",{{102,0},{103,0}}).empty());
    // A game that sends back the date it was given is handed only what came since.
    int64_t ud=0;CHECK(s.get("carl",{{102,0}},T0+5,&ud).size()==2&&ud==T0+5);
    CHECK(s.waste("ann",102,{bag(14,400)},T0+20)==200);
    auto later=s.get("carl",{{102,ud}},T0+30);CHECK(later.size()==1&&later[0].get("wb").get("h").integer()==14);
    // Bob takes one: gone for everyone. Named with the wrong owner, nothing happens.
    if(got.size()==2){
        const std::string bid=got[0].get("bid").string();
        CHECK(s.take("bob",Bob,bid)==200&&s.get("carl",{{102,0}},T0+30).size()==3);
        CHECK(s.take("bob",Ann,bid)==200&&s.get("carl",{{102,0}},T0+30).size()==2&&s.get("bob",{{102,0}},T0+30).size()==2);
        CHECK(s.take("carl",Ann,bid)==200);}   // taken already: nothing
    CHECK(s.call("bob","deleteWastedBaggages","{\"reqs\":[{\"uid\":1}]}").status==400&&s.call("bob","putWastedBaggages","{\"qid\":1,\"wbs\":[{\"h\":1}]}").status==400);
    CHECK(s.get("carl",{{102,0}},T0+30).size()==2);
}
static void policy(){
    // The rule `cargo` (as for lost cargo): off, nobody is handed anyone's, and nobody takes another's.
    Server s({"cargo=off"});s.signIn("ann","Ann");s.signIn("bob","Bob");
    CHECK(s.waste("ann",102,{bag(1,0)})==200&&s.get("bob",{{102,0}}).empty());
    Server on;on.signIn("ann","Ann");on.signIn("bob","Bob");CHECK(on.waste("ann",102,{bag(1,0)})==200);
    auto got=on.get("bob",{{102,0}});CHECK(got.size()==1);
    Policy p=presetPolicy("friends");p.identity="none";setPolicy(p,"cargo=off");on.w.setPolicy(p);
    CHECK(on.get("bob",{{102,0}}).empty());
    if(got.size()==1){CHECK(on.take("bob",Ann,got[0].get("bid").string())==200);
        setPolicy(p,"cargo=on");on.w.setPolicy(p);CHECK(on.get("bob",{{102,0}}).size()==1);   // not shared with him then: not taken
        CHECK(on.take("ann",Ann,got[0].get("bid").string())==200&&on.get("bob",{{102,0}}).empty());}   // its owner removes his own
    // A player who says no to sharing what he makes here: his is handed to nobody.
    Server no({"offer_builds=no"});no.signIn("ann","Ann");no.signIn("bob","Bob");CHECK(no.waste("ann",102,{bag(1,0)})==200&&no.get("bob",{{102,0}}).empty());
}
static void bounded(){
    // His own at one place: the oldest go first.
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");
    for(int64_t i=0;i<int64_t(wasted::MaxPerPlayerArea)+10;++i)CHECK(s.waste("ann",5,{bag(1000+i,i)},T0+i)==200);
    auto got=s.get("bob",{{5,0}},T0+100);CHECK(got.size()==wasted::MaxPerPlayerArea);
    if(!got.empty())CHECK(got.front().get("wb").get("h").integer()==1000+int64_t(wasted::MaxPerPlayerArea)+9&&got.back().get("wb").get("h").integer()==1010);
    // One place in all: the oldest of anyone go first.
    const char* names[]={"p1","p2","p3","p4","p5"};
    for(auto n:names){s.signIn(n,n);for(size_t i=0;i<wasted::MaxPerPlayerArea;++i)CHECK(s.waste(n,6,{bag(1,int64_t(i))},T0+200)==200);}
    CHECK(s.get("bob",{{6,0}},T0+300).size()==wasted::MaxPerArea);
    // Old ones go.
    CHECK(s.get("bob",{{5,0}},T0+wasted::KeepSeconds).size()==wasted::MaxPerPlayerArea&&s.get("bob",{{5,0}},T0+60+wasted::KeepSeconds+1).empty());
}
static void kept(){
    // The world file keeps them as they are; a bad entry is refused whole.
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");
    CHECK(s.waste("ann",102,{bag(1,1,2,3),bag(2,4,5,6,1)})==200);
    auto file=s.w.snapshot();CHECK(file.get("wasted").items().size()==2);
    World w2([]{return "tok"+std::to_string(++counter);});w2.restore(file);CHECK(w2.snapshot().dump()==file.dump());
    auto bobToken=json::parse(w2.signIn("bob","Bob","g").body).get("session").get("token").string();
    auto r=w2.call(bobToken,"getWastedBaggages","{\"qpids\":[{\"id\":102,\"lgd\":0}]}",T0);
    CHECK(r.status==200&&json::parse(r.body).get("ws").items().size()==2);
    auto broken=json::parse(file.dump());json::Value list=json::Value::array();
    for(auto m:file.get("wasted").items()){m.set("uid","zygo_nobody");list.push(m);}
    broken.set("wasted",list);
    World w3;bool refused=false;try{w3.restore(broken);}catch(const std::exception&){refused=true;}CHECK(refused);
    // Taking back everything takes his wasted cargo back; the owner's removal too.
    Server t;t.signIn("ann","Ann");t.signIn("bob","Bob");t.signIn("carl","Carl");
    CHECK(t.waste("ann",102,{bag(1,0)})==200&&t.waste("bob",102,{bag(2,0)})==200);
    t.w.withdraw(Bob,"");CHECK(t.get("carl",{{102,0}}).size()==1);
    t.w.withdraw(Ann,"");CHECK(t.get("carl",{{102,0}}).empty());
    CHECK(t.waste("bob",102,{bag(3,0)})==200&&t.get("carl",{{102,0}}).size()==1);
    t.w.removePlayer(Bob);CHECK(t.get("carl",{{102,0}}).empty());
}
int main(){
    pure();shared();policy();bounded();kept();
    if(failures){std::fprintf(stderr,"%u wasted cargo checks failed\n",failures);return 1;}
    std::puts("wasted cargo: ok");return 0;
}
