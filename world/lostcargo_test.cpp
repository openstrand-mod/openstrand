// Lost cargo (README "Lost cargo", lostcargo.h): what a player's game sends as lost (addMissions) is kept with an id of
// the server's and answered in order; the other players' games are handed it in the pots they ask for (findMissions),
// never their own, never what is taken, delivered or ended, never a case already lying in the world in the case ledger, within the
// game's caps and as the policy shares it; one porter at a time takes and delivers it (setMissionProgress), its owner
// hears of it (getOrderedMissions, a like, the mod's read) and gets likes once; only the owner deletes; a body in the
// wrong form changes nothing; old ones go; the world file keeps them; a withdrawal and the owner's removal take them back.
#include "front.h"
#include "world.h"
#include <cstdio>
using namespace world;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"lost oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static unsigned counter=0;
static const std::string Ann=playerId("ann"),Bob=playerId("bob"),Carl=playerId("carl");
constexpr int64_t T0=1000000;
// One lost case: an item's name hash at a place in metres (the game sends centimetres).
static std::string bag(int64_t nm,double x,double y,double z){
    return "{\"nm\":"+std::to_string(nm)+",\"ui\":0,\"x\":"+std::to_string(int64_t(x*100))+",\"y\":"+std::to_string(int64_t(y*100))+",\"z\":"+std::to_string(int64_t(z*100))+",\"a\":1.0,\"am\":[],\"ret\":0}";}
static std::string mission(const char* omt,int64_t pot,const std::string& bags,const char* mt="LostObject",int64_t area=2){
    return std::string("{\"mid\":0,\"qid\":")+std::to_string(pot)+",\"mt\":\""+mt+"\",\"omt\":\""+omt+"\",\"aid\":"+std::to_string(area)+",\"sid\":-1,\"eid\":-1,\"b\":["+bags+"]}";}
struct Server {
    World w{[]{return "tok"+std::to_string(++counter);}};
    std::map<std::string,std::string> tokens;
    explicit Server(const char* preset="friends",std::vector<const char*> settings={}){Policy p=presetPolicy(preset);p.identity="none";for(auto s:settings)setPolicy(p,s);w.setPolicy(p);}
    std::string signIn(const std::string& key,const std::string& name){auto t=json::parse(w.signIn(key,name,"g").body).get("session").get("token").string();tokens[key]=t;return t;}
    Reply call(const std::string& who,const char* name,const std::string& body,int64_t now=T0){return w.call(tokens[who],name,body,now);}
    // The missions of one answer ("ms" for addMissions, "missions" for the others).
    std::vector<json::Value> add(const std::string& who,const std::vector<std::string>& ms,int64_t now=T0){
        std::string body;for(auto& m:ms)body+=(body.empty()?"":",")+m;
        auto r=call(who,"addMissions","{\"ms\":["+body+"]}",now);CHECK(r.status==200);
        if(r.status!=200)return {};
        const json::Value a=json::parse(r.body);return a.get("ms").items();}
    std::vector<std::string> find(const std::string& who,const std::string& extra="\"qids\":[100]",int64_t now=T0){
        auto r=call(who,"findMissions","{\"areaId\":2,"+extra+"}",now);CHECK(r.status==200);
        std::vector<std::string> ids;if(r.status!=200)return ids;
        const json::Value a=json::parse(r.body);for(auto& m:a.get("missions").items())ids.push_back(m.get("id").string());return ids;}
    Reply set(const std::string& who,const json::Value& m,const char* state,int64_t now=T0){
        return call(who,"setMissionProgress","{\"cr\":\""+m.get("cr").string()+"\",\"id\":\""+m.get("id").string()+"\",\"pr\":\""+state+"\",\"bgs\":[],\"did\":7,\"qid\":100}",now);}
    std::string notice(const std::string& key){return w.apiNoticeToken(key,T0).get("token").string();}
};
using Ids=std::vector<std::string>;
static void pure(){
    lost::Mission m;
    CHECK(lost::read(json::parse(mission("Dynamic",100,bag(77,1,2,3)+","+bag(78,4,5,6))),m).empty()&&m.mt=="LostObject"&&m.omt=="Dynamic"&&m.qid==100&&m.aid==2&&m.b.items().size()==2
          &&m.b.items()[0].get("x").integer()==100&&m.b.items()[1].get("nm").integer()==78);
    // Only the game's own names and shapes.
    for(auto bad:{mission("Dynamic",100,"","Lost"),mission("Dyn",100,""),mission("Dynamic",100,"{\"nm\":\"x\"}"),mission("Dynamic",100,"{\"nm\":1,\"x\":1,\"y\":2}"),
                  mission("Dynamic",100,"{\"nm\":1,\"x\":1,\"y\":2,\"z\":3,\"am\":[1]}"),std::string("{\"mt\":\"LostObject\",\"dsi\":{\"id\":\"a\"}}"),std::string("[]"),
                  std::string("{\"mt\":\"LostObject\",\"qid\":-2}"),std::string("{\"mt\":\"LostObject\",\"an\":{\"r\":1}}")}){lost::Mission x;CHECK(!lost::read(json::parse(bad),x).empty());}
    {std::string many;for(size_t i=0;i<=lost::MaxBaggages;++i)many+=(i?",":"")+bag(1,0,0,0);lost::Mission x;CHECK(!lost::read(json::parse(mission("Private",1,many)),x).empty());}
    // The answer has the game's keys, times in milliseconds.
    m.id="m1";m.creator=Ann;m.registered=5;m.expires=9;
    auto r=lost::response(m);CHECK(r.get("rt").integer()==5000&&r.get("et").integer()==9000&&r.get("pr").string()=="Available"&&r.get("cr").string()==Ann&&r.get("rels").isArray()&&r.get("b").items().size()==2);
    // Expired lost cargo is not handed, even before it is pruned.
    lost::Ask a;a.qids={100};
    CHECK(lost::pick(Bob,a,{&m},8).size()==1&&lost::pick(Bob,a,{&m},9).empty());
    // A crate is matched once, by owner, item and place.
    std::vector<lost::Crate> crates{{Ann,77,1,2,3}};
    lost::Mission one;CHECK(lost::read(json::parse(mission("Private",100,bag(77,1.5,2,3))),one).empty());one.creator=Ann;
    CHECK(lost::sharedAsCargo(one,crates)&&!lost::sharedAsCargo(one,{{Bob,77,1,2,3}})&&!lost::sharedAsCargo(one,{{Ann,76,1,2,3}})&&!lost::sharedAsCargo(one,{{Ann,77,9,2,3}}));
    CHECK(!lost::sharedAsCargo(m,{{Ann,77,1,2,3}})&&lost::sharedAsCargo(m,{{Ann,77,1,2,3},{Ann,78,4,5,6}}));
    lost::Mission two;CHECK(lost::read(json::parse(mission("Private",100,bag(77,1,2,3)+","+bag(77,1,2,3))),two).empty());two.creator=Ann;
    CHECK(!lost::sharedAsCargo(two,crates)&&lost::sharedAsCargo(two,{{Ann,77,1,2,3},{Ann,77,1,2,3.5}}));
}
static void shared(){
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");s.signIn("carl","Carl");
    // Answered in order, each with an id of the server's, its owner, Available, the times in milliseconds.
    auto ms=s.add("ann",{mission("Private",100,bag(11,10,0,0)),mission("Dynamic",100,bag(12,20,0,0)+","+bag(13,20,1,0)),mission("Online_Supply",300,bag(14,30,0,0),"Supply")});
    CHECK(ms.size()==3);if(ms.size()!=3)return;
    CHECK(ms[0].get("id").string()!=ms[1].get("id").string()&&ms[0].get("cr").string()==Ann&&ms[1].get("pr").string()=="Available"&&ms[1].get("b").items().size()==2
          &&ms[2].get("mt").string()=="Supply"&&ms[0].get("rt").integer()==T0*1000&&ms[0].get("et").integer()>ms[0].get("rt").integer()&&ms[0].get("wkr").string().empty());
    // Bob is handed Ann's lost cargo in the pot he asks for; not her other missions, not in another pot.
    Ids lostOnes{ms[0].get("id").string(),ms[1].get("id").string()};std::sort(lostOnes.begin(),lostOnes.end());
    auto got=s.find("bob");std::sort(got.begin(),got.end());CHECK(got==lostOnes);
    CHECK(s.find("bob","\"qids\":[101]").empty());
    // No pot named: the area.
    {auto a=s.find("bob","\"qids\":[]");std::sort(a.begin(),a.end());CHECK(a==lostOnes);CHECK(json::parse(s.call("bob","findMissions","{\"areaId\":3}").body).get("missions").items().empty());}
    // Never her own.
    CHECK(s.find("ann").empty());
    // Bob takes the order's case; Carl is too late, and is no longer handed it.
    auto r=s.set("bob",ms[1],"Progress");CHECK(r.status==200&&json::parse(r.body).get("wkr").string()==Bob&&json::parse(r.body).get("pr").string()=="Progress");
    CHECK(s.set("carl",ms[1],"Progress").status==409&&s.set("carl",ms[1],"Success").status==409);
    CHECK((s.find("carl")==Ids{ms[0].get("id").string()}));
    {auto p=s.call("bob","getMissionsInProgress","{}");CHECK(p.status==200&&json::parse(p.body).get("missions").items().size()==1);}
    // He delivers it: Ann hears of it in her ordered missions, her like history and the mod's read, with the likes, once.
    r=s.set("bob",ms[1],"Success");CHECK(r.status==200&&json::parse(r.body).get("pr").string()=="Success"&&json::parse(r.body).get("did").integer()==7);
    CHECK(s.set("bob",ms[1],"Success").status==200);
    {auto o=s.call("ann","getOrderedMissions","{}");CHECK(o.status==200);bool seen=false;const json::Value answer=json::parse(o.body);
     for(auto& m:answer.get("missions").items())if(m.get("id").string()==ms[1].get("id").string())seen=m.get("pr").string()=="Success"&&m.get("wkr").string()==Bob;
     CHECK(seen);CHECK(json::parse(o.body).get("missions").items().size()==2);}   // her supply is the lockers' (unchanged: not listed)
    CHECK(json::parse(s.call("bob","getOrderedMissions","{}").body).get("missions").items().empty());
    {const json::Value answer=json::parse(s.call("ann","getLikeHistory","{\"uid\":\"\",\"since\":0}").body);auto h=answer.get("like_histories").items();
     CHECK(h.size()==1&&h[0].get("oid").string()==ms[1].get("id").string()&&h[0].get("uid").string()==Bob&&h[0].get("lp").integer()==lost::LikesPerDelivery);}
    {auto t=s.notice("ann");auto a=json::parse(s.w.lostRead(t,"",T0).body);auto d=a.get("delivered").items();
     CHECK(a.get("on").boolean()&&a.get("full").boolean()&&d.size()==1&&d[0].get("by").string()=="Bob"&&d[0].get("cases").integer()==2&&d[0].get("likes").integer()==lost::LikesPerDelivery);
     // Nothing new since; the next delivery only.
     auto again=json::parse(s.w.lostRead(t,a.get("version").string(),T0).body);CHECK(!again.get("full").boolean()&&again.get("delivered").items().empty());
     CHECK(s.set("carl",ms[0],"Success").status==200);
     const json::Value nextAnswer=json::parse(s.w.lostRead(t,a.get("version").string(),T0).body);auto next=nextAnswer.get("delivered").items();CHECK(next.size()==1&&next[0].get("by").string()=="Carl");
     // Bob's read is his own: nothing of Ann's.
     CHECK(json::parse(s.w.lostRead(s.notice("bob"),"",T0).body).get("delivered").items().empty());
     CHECK(s.w.lostRead("nobody","",T0).status==403);}
    CHECK(s.find("bob").empty());
    // Her supply, sent in the same call, is the shared lockers' (lockers_test.cpp), answered in its place above.
    // Her own she may set as she likes; given up, nobody is handed it; a porter who puts it back makes it there again.
    auto more=s.add("ann",{mission("Private",100,bag(21,40,0,0))});CHECK(more.size()==1);
    CHECK(s.set("ann",more[0],"Cancel").status==200&&s.find("bob").empty());
    CHECK(s.set("ann",more[0],"Available").status==200&&s.find("bob").size()==1);
    CHECK(s.set("bob",more[0],"Progress").status==200&&s.find("carl").empty()&&s.set("bob",more[0],"Available").status==200&&s.find("carl").size()==1);
    CHECK(s.set("bob",more[0],"Bogus").status==400&&s.set("bob",more[0],"Invalid").status==400);
    CHECK(s.call("bob","setMissionProgress","{\"cr\":\""+Bob+"\",\"id\":\""+more[0].get("id").string()+"\",\"pr\":\"Progress\"}").status==404);
}
static void choosing(){
    // The newest first, the game's limit, its caps per pot, its contracts first.
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");s.signIn("carl","Carl");
    Ids newest;
    for(int i=0;i<6;++i){auto m=s.add("ann",{mission(i%2?"Dynamic":"Private",100,bag(30+i,double(i*10),0,0))},T0+i);if(!m.empty())newest.insert(newest.begin(),m[0].get("id").string());}
    CHECK(newest.size()==6);if(newest.size()!=6)return;   // (a mutant that keeps none would index past the end below)
    CHECK(s.find("bob","\"qids\":[100]",T0+10)==newest);
    CHECK((s.find("bob","\"qids\":[100],\"limit\":2",T0+10)==Ids{newest[0],newest[1]}));
    // Per pot: order missions (Dynamic) and the others (Private) apart, and cases.
    CHECK((s.find("bob","\"qids\":[100],\"mlpp\":1",T0+10)==Ids{newest[0],newest[1],newest[3],newest[5]}));
    CHECK((s.find("bob","\"qids\":[100],\"plpp\":1",T0+10)==Ids{newest[0],newest[1],newest[2],newest[4]}));
    CHECK((s.find("bob","\"qids\":[100],\"lpb\":3",T0+10)==Ids{newest[0],newest[1],newest[2]}));
    // Carl's contract first, when the game gives a rate.
    auto c=s.add("carl",{mission("Private",100,bag(50,0,0,0))},T0-1);CHECK(c.size()==1);if(c.size()!=1)return;
    {const Ids first=s.find("bob","\"qids\":[100],\"targetIds\":[\""+Carl+"\"],\"targetRate\":50",T0+10);CHECK(!first.empty()&&first.front()==c[0].get("id").string());}
    {const Ids last=s.find("bob","\"qids\":[100],\"targetIds\":[\""+Carl+"\"],\"targetRate\":0",T0+10);CHECK(!last.empty()&&last.back()==c[0].get("id").string());}
}
static void policy(){
    // The rule `cargo`, the owner's choice and the rule `build` decide whose lost cargo is handed, when the others ask.
    {Server s("friends",{"cargo=off"});s.signIn("ann","Ann");s.signIn("bob","Bob");CHECK(s.add("ann",{mission("Private",100,bag(1,0,0,0))}).size()==1&&s.find("bob").empty());
     auto p=s.w.policy();setPolicy(p,"cargo=on");s.w.setPolicy(p);CHECK(s.find("bob").size()==1);}
    {Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");CHECK(s.add("ann",{mission("Private",100,bag(1,0,0,0))}).size()==1);
     s.w.setPlayer(Ann,"offer_builds=no");CHECK(s.find("bob").empty());s.w.setPlayer(Ann,"offer_builds=ask");CHECK(s.find("bob").size()==1);}
    {Server s("friends",{"build=members"});s.signIn("ann","Ann");s.signIn("bob","Bob");CHECK(s.add("ann",{mission("Private",100,bag(1,0,0,0))}).size()==1);
     CHECK(s.find("bob").empty());s.w.setPlayer(Ann,"member=yes");CHECK(s.find("bob").size()==1);
     auto p=s.w.policy();setPolicy(p,"build=nobody");s.w.setPolicy(p);CHECK(s.find("bob").empty());}
    // Under public rules (review, members): a member's lost cargo is handed; nobody reviews it.
    {Server s("public");s.signIn("ann","Ann");s.signIn("bob","Bob");s.w.setPlayer(Ann,"member=yes");CHECK(s.add("ann",{mission("Private",100,bag(1,0,0,0))}).size()==1&&s.find("bob").size()==1);}
}
static void once(){
    // A case Ann has lying in the world for the others (the case ledger) is not handed again as her lost cargo; one far from it is.
    // A case she carries is not lying anywhere: lost cargo of it is handed.
    auto make=[](const char* hash,const char* where){return std::string("{\"op\":\"make\",\"ref\":")+hash+",\"hash\":"+hash+",\"item\":5,\"life\":[1,1],\"x\":100.0,\"y\":5.0,\"z\":200.0,\"yaw\":0,\"area\":2,\"where\":\""+where+"\"}";};
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");
    auto t=s.notice("ann");
    CHECK(s.w.casesSay(t,make("777","ground"),T0).status==200);
    CHECK(s.w.casesSay(t,make("779","porter"),T0).status==200);
    auto ms=s.add("ann",{mission("Private",100,bag(777,100.5,5,200)),mission("Private",100,bag(777,140,5,200)),mission("Private",100,bag(778,100,5,200)),mission("Private",100,bag(779,100,5,200))});
    CHECK(ms.size()==4);if(ms.size()!=4)return;
    auto got=s.find("bob");std::sort(got.begin(),got.end());Ids want{ms[1].get("id").string(),ms[2].get("id").string(),ms[3].get("id").string()};std::sort(want.begin(),want.end());
    CHECK(got==want);
    // Bob's case is not Ann's.
    Server o;o.signIn("ann","Ann");o.signIn("bob","Bob");
    CHECK(o.w.casesSay(o.notice("bob"),make("777","ground"),T0).status==200);
    CHECK(o.add("ann",{mission("Private",100,bag(777,100,5,200))}).size()==1&&o.find("bob").size()==1);
}
static void bounded(){
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");
    auto before=s.w.snapshot().dump();
    // A body in the wrong form changes nothing.
    for(auto bad:{std::string("{\"ms\":{}}"),"{\"ms\":["+mission("Private",1,bag(1,0,0,0))+",{\"mt\":\"Nope\"}]}",std::string("{}")})CHECK(s.call("ann","addMissions",bad).status==400);
    CHECK(s.call("bob","findMissions","{\"qids\":[\"a\"]}").status==400&&s.call("bob","findMissions","{\"limit\":-1}").status==400);
    CHECK(s.w.snapshot().dump()==before);
    // A player keeps at most MaxPerPlayer.
    std::vector<std::string> many(lost::MaxPerCall,mission("Private",1,bag(1,0,0,0)));
    size_t kept=0;for(int i=0;i<10;++i){std::string body;for(auto& m:many)body+=(body.empty()?"":",")+m;if(s.call("ann","addMissions","{\"ms\":["+body+"]}").status==200)kept+=many.size();}
    CHECK(kept==lost::MaxPerPlayer);
    CHECK(s.call("ann","addMissions","{\"ms\":["+mission("Private",1,"")+"]}").status==403&&s.call("bob","addMissions","{\"ms\":["+mission("Private",1,"")+"]}").status==200);
    // What nobody delivered goes after KeepSeconds; a delivered one stays a while for its owner, then goes too.
    Server t;t.signIn("ann","Ann");t.signIn("bob","Bob");
    auto ms=t.add("ann",{mission("Private",100,bag(1,0,0,0)),mission("Private",100,bag(2,0,0,0))});CHECK(ms.size()==2);
    CHECK(t.set("bob",ms[0],"Success",T0+10).status==200);
    CHECK(t.find("bob","\"qids\":[100]",T0+lost::KeepSeconds-1).size()==1&&t.find("bob","\"qids\":[100]",T0+lost::KeepSeconds).empty());
    CHECK(json::parse(t.call("ann","getOrderedMissions","{}",T0+lost::KeepSeconds).body).get("missions").items().size()==1);
    CHECK(json::parse(t.call("ann","getOrderedMissions","{}",T0+lost::KeepSeconds+lost::EndedSeconds).body).get("missions").items().empty());
}
static void kept(){
    // The world file keeps them as they are; a bad entry is refused whole.
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");
    auto ms=s.add("ann",{mission("Dynamic",100,bag(1,1,2,3)),mission("Private",100,bag(2,0,0,0))});CHECK(ms.size()==2);
    CHECK(s.set("bob",ms[0],"Progress").status==200);
    auto file=s.w.snapshot();
    World w2([]{return "tok"+std::to_string(++counter);});w2.restore(file);CHECK(w2.snapshot().dump()==file.dump());
    auto bobToken=json::parse(w2.signIn("bob","Bob","g").body).get("session").get("token").string();
    CHECK(json::parse(w2.call(bobToken,"findMissions","{\"qids\":[100]}",T0).body).get("missions").items().size()==1);
    CHECK(w2.call(bobToken,"setMissionProgress","{\"cr\":\""+Ann+"\",\"id\":\""+ms[0].get("id").string()+"\",\"pr\":\"Success\"}",T0).status==200);
    auto broken=json::parse(file.dump());json::Value list=json::Value::array();
    for(auto m:file.get("missions").items()){m.set("cr","zygo_nobody");list.push(m);}
    broken.set("missions",list);
    World w3;bool refused=false;try{w3.restore(broken);}catch(const std::exception&){refused=true;}CHECK(refused);
    // Taking back everything takes his lost cargo back; the owner's removal too, and what he was delivering is free again.
    Server t;t.signIn("ann","Ann");t.signIn("bob","Bob");t.signIn("carl","Carl");
    auto a=t.add("ann",{mission("Private",100,bag(1,0,0,0)),mission("Private",100,bag(4,0,0,0))});auto b=t.add("bob",{mission("Private",100,bag(2,0,0,0))});CHECK(a.size()==2&&b.size()==1);
    CHECK(t.set("bob",a[0],"Progress").status==200);
    t.w.withdraw(Carl,"");CHECK(t.find("carl").size()==2);
    t.w.withdraw(Ann,"");CHECK((t.find("carl")==Ids{b[0].get("id").string()}));
    CHECK(json::parse(t.call("ann","getOrderedMissions","{}").body).get("missions").items().empty());
    auto c=t.add("carl",{mission("Private",100,bag(3,0,0,0))});CHECK(c.size()==1&&t.set("bob",c[0],"Progress").status==200&&t.find("ann").size()==1);
    t.w.removePlayer(Bob);
    CHECK((t.find("ann")==Ids{c[0].get("id").string()}));
}
static void front(){
    // The mod's read over HTTP: GET [/PREFIX]/coop/lost with the notice token in X-Coop-Token, nothing else.
    Server s;s.signIn("ann","Ann");Front f(s.w,"P");const std::string t=s.notice("ann");
    auto get=[&](const std::string& method,const std::string& target,const std::string& token){Request r;r.method=method;r.target=target;if(!token.empty())r.headers["x-coop-token"]=token;return f.handle(r,T0);};
    auto r=get("GET","/P/coop/lost?since=",t);CHECK(r.status==200&&json::parse(r.body).get("delivered").isArray()&&json::parse(r.body).get("format").integer()==1);
    CHECK(get("GET","/P/coop/lost","").status==403&&get("POST","/P/coop/lost",t).status==404&&get("GET","/coop/lost",t).status==404);
}
// A mission that is neither lost cargo nor a locker's (an order's delivery, no place) is kept and handed to nobody.
static void kinds(){
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");
    // A call with lost cargo and a locker's case the lockers refuse (17 cases) is refused whole: nothing is kept.
    {std::string bags;for(int i=0;i<17;++i)bags+=(i?",":"")+bag(1,0,0,0);
     const std::string locker="{\"mid\":0,\"qid\":40,\"mt\":\"LostObject\",\"omt\":\"Private\",\"aid\":2,\"sid\":1,\"eid\":-1,\"b\":["+bags+"]}";
     CHECK(s.call("ann","addMissions","{\"ms\":["+mission("Private",100,bag(9,1,0,0))+","+locker+"]}").status==400);
     CHECK(s.find("bob").empty());}
    auto ms=s.add("ann",{mission("Private",100,bag(15,40,0,0),"Delivery"),mission("Private",100,bag(16,40,0,0))});
    CHECK(ms.size()==2&&ms[0].get("mt").string()=="Delivery");
    if(ms.size()==2)CHECK((s.find("bob")==Ids{ms[1].get("id").string()}));
    // Nobody but its owner changes it; she does.
    if(ms.size()==2)CHECK(s.set("bob",ms[0],"Progress").status==403&&s.set("ann",ms[0],"Progress").status==200);
    // Nobody but its owner deletes it either.
    if(ms.size()==2){
        const std::string del="{\"missions\":[{\"cr\":\""+Ann+"\",\"id\":\""+ms[0].get("id").string()+"\"}]}";
        CHECK(s.call("bob","deleteMissions",del).status==200&&json::parse(s.call("ann","getOrderedMissions","{}").body).get("missions").items().size()==2);
        CHECK(s.call("ann","deleteMissions",del).status==200&&json::parse(s.call("ann","getOrderedMissions","{}").body).get("missions").items().size()==1);}
}
int main(){
    pure();shared();kinds();choosing();policy();once();bounded();kept();front();
    if(failures){std::fprintf(stderr,"%u lost cargo checks failed\n",failures);return 1;}
    std::puts("lost cargo: ok");return 0;
}
