// Shared lockers (README "Shared lockers", lockers.h): what a player leaves in a facility's shared locker (the game's
// addMissions) is handed to the other players whose games ask for that facility (findMissions), and to nobody else; the
// first player who takes it (setMissionProgress) has it and every later taker is refused; its depositor's game reads what
// became of it (getOrderedMissions) and he gets a like for each player's take, at most what that player's game gives
// (sendLike) and never one from himself; only he deletes it; the server's rule `lockers` and a ban decide whether it is
// handed out; a deposit expires, a world keeps them in its file, and the owner's removal of a player takes his away.
#include "world.h"
#include <cstdio>
using namespace world;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"lockers oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static unsigned counter=0;
using json::Value;
// Two facilities of the game (construction id, place id) and a time.
constexpr int64_t Knot=1201,KnotPlace=40,Port=1310,PortPlace=41,T0=1700000000;
struct Server {
    World w{[]{return "tok"+std::to_string(++counter);}};
    explicit Server(const char* preset="friends",std::vector<const char*> settings={}){Policy p=presetPolicy(preset);p.identity="none";for(auto s:settings)setPolicy(p,s);w.setPolicy(p);}
    std::string signIn(const std::string& key,const std::string& name){return json::parse(w.signIn(key,name,"g").body).get("session").get("token").string();}
    // A case left at a facility (mt LostObject, as the game sends a case put in a shared locker), a supply, lost cargo
    // lying in the open (no start place).
    static std::string caseAt(int64_t facility,int64_t place,const char* omt="Private",int64_t hash=1234){
        return "{\"mid\":0,\"qid\":"+std::to_string(place)+",\"mt\":\"LostObject\",\"omt\":\""+omt+"\",\"aid\":12,\"sid\":"+std::to_string(facility)+",\"eid\":-1,"
               "\"b\":[{\"nm\":"+std::to_string(hash)+",\"ui\":0,\"x\":0,\"y\":0,\"z\":0,\"a\":1.0,\"am\":[],\"ret\":0}]}";}
    static std::string supplyAt(int64_t facility,int64_t place){
        return "{\"mid\":0,\"qid\":"+std::to_string(place)+",\"mt\":\"Supply\",\"omt\":\"Online_Supply\",\"aid\":12,\"sid\":-1,\"eid\":"+std::to_string(facility)+",\"si\":{}}";}
    static std::string inTheOpen(){return "{\"mid\":0,\"qid\":7,\"mt\":\"LostObject\",\"omt\":\"Dynamic\",\"aid\":12,\"sid\":-1,\"eid\":-1,\"b\":[{\"nm\":9,\"x\":100,\"y\":200,\"z\":3}]}";}
    Value add(const std::string& token,const std::string& items,int64_t now=T0,int status=200){
        auto r=w.call(token,"addMissions","{\"ms\":["+items+"]}",now);CHECK(r.status==status);return r.status==200?json::parse(r.body):Value();}
    std::vector<std::string> find(const std::string& token,const std::string& qids,const std::string& extra="",int64_t now=T0+10){
        auto r=w.call(token,"findMissions","{\"areaId\":12,\"qids\":"+qids+extra+"}",now);CHECK(r.status==200);
        std::vector<std::string> ids;const Value v=r.status==200?json::parse(r.body):Value();for(auto& m:v.get("missions").items())ids.push_back(m.get("id").string());
        return ids;}
    Reply take(const std::string& token,const std::string& creator,const std::string& id,const char* pr="Progress",int64_t now=T0+20){
        return w.call(token,"setMissionProgress","{\"cr\":\""+creator+"\",\"id\":\""+id+"\",\"pr\":\""+pr+"\",\"bgs\":[],\"did\":-1,\"qid\":"+std::to_string(KnotPlace)+"}",now);}
    std::vector<std::string> ordered(const std::string& token,int64_t now=T0+30){
        auto r=w.call(token,"getOrderedMissions","",now);CHECK(r.status==200);std::vector<std::string> out;
        const Value v=r.status==200?json::parse(r.body):Value();for(auto& m:v.get("missions").items())out.push_back(m.get("id").string()+" "+m.get("wkr").string()+" "+m.get("pr").string());
        return out;}
    // A player's like history as "object from points auto" lines.
    std::vector<std::string> likes(const std::string& token,int64_t now=T0+40){
        auto r=w.call(token,"getLikeHistory","{\"since\":0}",now);CHECK(r.status==200);std::vector<std::string> out;
        const Value v=r.status==200?json::parse(r.body):Value();for(auto& l:v.get("like_histories").items())out.push_back(l.get("oid").string()+" "+l.get("uid").string()+" "+std::to_string(l.get("lp").integer())+" "+std::to_string(l.get("lp2").integer()));
        return out;}
    Reply like(const std::string& token,const std::string& id,int64_t lp,int64_t lp2=0,int64_t now=T0+50){
        return w.call(token,"sendLike","{\"oid\":\""+id+"\",\"ot\":\"m\",\"lt\":\"normal\",\"lp\":"+std::to_string(lp)+",\"lp2\":"+std::to_string(lp2)+",\"idx\":0,\"u\":\"\"}",now);}
    size_t kept(){auto s=w.snapshot();return s.get("lockers").get("missions").items().size();}
};
using Lines=std::vector<std::string>;
static const std::string Ann=playerId("ann"),Bob=playerId("bob"),Carl=playerId("carl");
static std::vector<std::string> ids(const Value& added){std::vector<std::string> out;for(auto& m:added.get("ms").items())out.push_back(m.get("id").string());return out;}
static void deposits(){
    Server s;auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob"),carl=s.signIn("carl","Carl");
    // One answer per mission, in the order sent, in the game's shape: ids of the game's form, the depositor, open, times in ms.
    auto a=s.add(ann,Server::caseAt(Knot,KnotPlace)+","+Server::inTheOpen()+","+Server::supplyAt(Port,PortPlace)+","+Server::caseAt(Knot,KnotPlace,"Static",77));
    auto id=ids(a);
    CHECK(id.size()==4);
    if(id.size()!=4)return;
    for(auto& m:a.get("ms").items())CHECK(Lockers::idText(m.get("id").string())&&m.get("cr").string()==Ann&&m.get("wkr").string().empty()&&m.get("pr").string()=="Available"
                                           &&m.get("rt").integer()==T0*1000&&m.get("et").integer()>T0*1000&&m.get("rels").isArray());
    CHECK(a.get("ms").items()[0].get("sid").integer()==Knot&&a.get("ms").items()[0].get("b").items().size()==1&&a.get("ms").items()[2].get("mt").string()=="Supply");
    CHECK(id[0]!=id[1]&&id[1]!=id[2]&&id[2]!=id[3]&&id[0]!=id[3]);
    // The cases at the facility and the supply are kept; lost cargo in the open is not a locker's.
    CHECK(s.kept()==3);
    // Bob at the facility is handed Ann's two cases (newest first, then by id), at the other place her supply.
    CHECK(s.find(bob,"[40]").size()==2);
    CHECK((s.find(bob,"[41]")==Lines{id[2]}));
    CHECK(s.find(bob,"[40,41]").size()==3&&s.find(bob,"[40,41]",",\"limit\":2").size()==2);
    // Not at another place, not without a place, not to Ann herself (her game holds them).
    CHECK(s.find(bob,"[99]").empty()&&s.find(bob,"[7]").size()==1);   // at 7: the cargo lost in the open (lost cargo's, ../world/lostcargo.h)
    {auto none=s.find(bob,"[]");CHECK(none.size()==1);}                    // no place: lost cargo's area search, the same one
    CHECK(s.find(ann,"[40,41]").empty());
    // Per place: at most `mlpp`, and of the cases of a player's own cargo (omt Private) at most `plpp`.
    s.add(carl,Server::caseAt(Knot,KnotPlace,"Dynamic")+","+Server::caseAt(Knot,KnotPlace,"Private"),T0+5);
    CHECK(s.find(bob,"[40]").size()==4);
    CHECK(s.find(bob,"[40]",",\"mlpp\":1").size()==3);     // one of the order cases, both own-cargo cases
    CHECK(s.find(bob,"[40]",",\"plpp\":1").size()==3);     // one own-cargo case, both order cases
    CHECK(s.find(bob,"[40]",",\"mlpp\":1,\"plpp\":1").size()==2);
    // The newest first, unless the game names a player it prefers.
    {auto first=s.find(bob,"[40]");CHECK(!first.empty()&&s.w.snapshot().dump().find(first[0])!=std::string::npos);
     auto carlFirst=s.find(bob,"[40]",",\"limit\":1");auto annFirst=s.find(bob,"[40]",",\"limit\":1,\"targetIds\":[\""+Ann+"\"]");
     CHECK(carlFirst.size()==1&&annFirst.size()==1&&(annFirst[0]==id[0]||annFirst[0]==id[3])&&carlFirst[0]!=id[0]&&carlFirst[0]!=id[3]);}
    // Bodies in the wrong form are refused and change nothing.
    auto before=s.w.snapshot().dump();
    for(const char* bad:{"{\"ms\":{}}","{\"ms\":[1]}","{\"ms\":[{\"omt\":\"Private\"}]}","{\"ms\":[{\"mt\":\"Supply\"}]}","{\"ms\":[{\"mt\":\"Supply\",\"omt\":\"Online_Supply\",\"b\":{}}]}"})
        CHECK(s.w.call(ann,"addMissions",bad,T0).status==400);
    {std::string many;for(int i=0;i<65;++i)many+=(i?",":"")+Server::caseAt(Knot,KnotPlace);CHECK(s.w.call(ann,"addMissions","{\"ms\":["+many+"]}",T0).status==400);}
    {std::string cases;for(int i=0;i<17;++i)cases+=(i?",":"")+std::string("{\"nm\":1}");CHECK(s.w.call(ann,"addMissions","{\"ms\":[{\"mt\":\"LostObject\",\"omt\":\"Private\",\"sid\":1,\"b\":["+cases+"]}]}",T0).status==400);}
    for(const char* bad:{"{\"qids\":5}","{\"qids\":[\"40\"]}"})CHECK(s.w.call(bob,"findMissions",bad,T0).status==400);
    CHECK(s.w.snapshot().dump()==before);
    CHECK(s.w.call("nobody","findMissions","{\"qids\":[40]}",T0).status==401);
    // A depositor keeps at most LockersPerPlayer here: more are answered and not handed out.
    {Server t;auto dan=t.signIn("dan","Dan");size_t answered=0;
     for(size_t k=0;k<=LockersPerPlayer/LockerBatch;++k){std::string batch;for(size_t i=0;i<LockerBatch;++i)batch+=(i?",":"")+Server::caseAt(Knot,KnotPlace);answered+=t.add(dan,batch).get("ms").items().size();}
     CHECK(answered==(LockersPerPlayer/LockerBatch+1)*LockerBatch&&t.kept()==LockersPerPlayer);}
}
static void takes(){
    Server s;auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob"),carl=s.signIn("carl","Carl");
    auto id=ids(s.add(ann,Server::caseAt(Knot,KnotPlace)+","+Server::caseAt(Knot,KnotPlace,"Static")));
    CHECK(id.size()==2);if(id.size()!=2)return;
    // Bob takes the first: it is his, the answer says so.
    auto r=s.take(bob,Ann,id[0]);CHECK(r.status==200);
    {auto m=json::parse(r.body);CHECK(m.get("id").string()==id[0]&&m.get("wkr").string()==Bob&&m.get("pr").string()=="Progress"&&m.get("cr").string()==Ann);}
    // Carl comes second: refused, and the locker no longer hands it out.
    CHECK(s.take(carl,Ann,id[0]).status==409);
    CHECK((s.find(carl,"[40]")==Lines{id[1]}));
    // Bob may go on with it; it is under way for him.
    CHECK(s.take(bob,Ann,id[0],"Progress",T0+21).status==200);
    {auto in=json::parse(s.w.call(bob,"getMissionsInProgress","",T0+22).body);CHECK(in.get("missions").items().size()==1&&in.get("missions").items()[0].get("id").string()==id[0]);}
    // Ann's game reads what became of hers: the one Bob took, not the one still in the locker.
    CHECK((s.ordered(ann)==Lines{id[0]+" "+Bob+" Progress"}));
    CHECK(s.ordered(bob).empty());
    // Ann got Bob's like for the take, once.
    CHECK((s.likes(ann)==Lines{id[0]+" "+Bob+" 0 1"}));
    CHECK(s.likes(bob).empty());
    // His game's own like for it reaches her only for what it gives beyond that: 1 nothing more, 3 two more.
    CHECK(s.like(bob,id[0],1).status==200&&s.likes(ann).size()==1);
    CHECK(s.like(bob,id[0],3).status==200&&(s.likes(ann)==Lines{id[0]+" "+Bob+" 0 1",id[0]+" "+Bob+" 2 0"}));
    CHECK(s.like(bob,id[0],3).status==200&&s.likes(ann).size()==2);
    // Never her own like; a like count out of range is refused.
    CHECK(s.like(ann,id[1],5).status==200&&s.likes(ann).size()==2);
    CHECK(s.like(bob,id[0],-1).status==400&&s.like(bob,id[0],LockerMaxLike+1).status==400);
    // Bob delivers it: Ann reads that too; Carl still cannot take it.
    CHECK(s.take(bob,Ann,id[0],"Success",T0+60).status==200);
    CHECK((s.ordered(ann,T0+61)==Lines{id[0]+" "+Bob+" Success"}));
    CHECK(s.take(carl,Ann,id[0],"Progress",T0+62).status==409);
    // The second: Bob takes it and puts it back, then Carl has it, and Ann gets a like from each.
    CHECK(s.take(bob,Ann,id[1],"Progress",T0+70).status==200&&s.find(carl,"[40]",",\"limit\":5",T0+71).empty());
    CHECK(s.take(bob,Ann,id[1],"Available",T0+72).status==200&&(s.find(carl,"[40]","",T0+73)==Lines{id[1]}));
    CHECK(s.take(carl,Ann,id[1],"Progress",T0+74).status==200&&s.take(bob,Ann,id[1],"Progress",T0+75).status==409);
    CHECK(s.likes(ann,T0+76).size()==4);
    // A state that is not the game's is refused; a mission that is not here is not this store's: lost cargo's, which has
    // none of that id either (404).
    CHECK(s.take(carl,Ann,id[1],"Gone").status==400);
    CHECK(s.take(carl,Ann,"mNOTHERE00000").status==404&&s.w.call(carl,"setMissionProgress","{\"cr\":\""+Bob+"\",\"id\":\""+id[1]+"\",\"pr\":\"Success\"}",T0+77).status==404);
    CHECK(json::parse(s.take(carl,Ann,id[1],"Success",T0+78).body).get("pr").string()=="Success");
    // Its depositor ends his own whenever he likes; then nobody takes it.
    auto more=ids(s.add(ann,Server::caseAt(Knot,KnotPlace),T0+80));
    CHECK(more.size()==1&&s.take(ann,Ann,more[0],"Cancel",T0+81).status==200&&s.take(bob,Ann,more[0],"Progress",T0+82).status==409&&s.find(bob,"[40]","",T0+83).empty());
}
static void rule(){
    // The rule off (solo): deposits are answered and kept for nobody.
    {Server s("solo");auto ann=s.signIn("ann","Ann");CHECK(ids(s.add(ann,Server::caseAt(Knot,KnotPlace))).size()==1&&s.kept()==0);}
    Server s;auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob");
    auto id=ids(s.add(ann,Server::caseAt(Knot,KnotPlace)));CHECK(id.size()==1);if(id.size()!=1)return;
    CHECK(s.find(bob,"[40]").size()==1);
    // Turned off: nothing is handed out or taken; turned on again, it is there.
    {Policy p=presetPolicy("friends");p.identity="none";setPolicy(p,"lockers=off");s.w.setPolicy(p);}
    CHECK(s.find(bob,"[40]").empty()&&s.take(bob,Ann,id[0]).status==403);
    CHECK(s.add(ann,Server::caseAt(Knot,KnotPlace)).get("ms").items().size()==1&&s.kept()==1);
    {Policy p=presetPolicy("friends");p.identity="none";s.w.setPolicy(p);}
    CHECK(s.find(bob,"[40]").size()==1);
    // A banned depositor's cargo is handed to nobody.
    s.w.ban(Ann,true);
    CHECK(s.find(bob,"[40]").empty()&&s.take(bob,Ann,id[0]).status==403);
    s.w.ban(Ann,false);
    CHECK(s.find(bob,"[40]").size()==1);
    // The setting is the server's: shown with the others, refused with a value it does not know.
    {Policy p=presetPolicy("friends");bool shown=false;for(auto& i:policyItems(p))shown|=i.first=="lockers"&&i.second=="on";CHECK(shown);
     bool refused=false;try{setPolicy(p,"lockers=maybe");}catch(const std::exception&){refused=true;}CHECK(refused&&p.lockers=="on");
     CHECK(presetPolicy("public").lockers=="on"&&presetPolicy("solo").lockers=="off");}
}
static void removal(){
    Server s;auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob"),carl=s.signIn("carl","Carl");
    auto id=ids(s.add(ann,Server::caseAt(Knot,KnotPlace)+","+Server::caseAt(Knot,KnotPlace)));CHECK(id.size()==2);if(id.size()!=2)return;
    auto carls=ids(s.add(carl,Server::caseAt(Port,PortPlace)));CHECK(carls.size()==1);if(carls.size()!=1)return;
    CHECK(s.take(bob,Ann,id[0]).status==200&&s.likes(ann).size()==1);
    // Only its depositor deletes it: Bob's delete changes nothing, Ann's takes it and its likes away.
    CHECK(s.w.call(bob,"deleteMissions","{\"missions\":[{\"cr\":\""+Ann+"\",\"id\":\""+id[1]+"\"}]}",T0+30).status==200&&s.kept()==3);
    CHECK(s.w.call(ann,"deleteMissions","{\"missions\":[{\"cr\":\""+Ann+"\",\"id\":\""+id[0]+"\"},{\"cr\":\""+Ann+"\",\"id\":\"mNOTHERE00000\"}]}",T0+31).status==200&&s.kept()==2);
    CHECK(s.likes(ann).empty()&&s.ordered(ann).empty());
    CHECK(s.w.call(ann,"deleteMissions","{\"missions\":5}",T0+32).status==400);
    // The world file keeps them, with who took what and the likes given.
    CHECK(s.take(bob,Carl,carls[0],"Progress",T0+33).status==200);
    auto file=s.w.snapshot();
    {Server t;t.w.restore(file);auto bob2=t.signIn("bob","Bob");auto carl2=t.signIn("carl","Carl");
     CHECK(t.kept()==2&&(t.find(bob2,"[40]")==Lines{id[1]})&&(t.ordered(carl2)==Lines{carls[0]+" "+Bob+" Progress"})&&t.take(t.signIn("ann","Ann"),Carl,carls[0]).status==409);}
    // A world file with a locker mission in the wrong form is refused.
    for(const char* bad:{"{\"next\":1,\"missions\":5}","{\"next\":0,\"missions\":[]}","{\"next\":1,\"missions\":[{\"id\":\"x\"}]}"}){
        auto f=file;f.set("lockers",json::parse(bad));Server t;bool refused=false;try{t.w.restore(f);}catch(const std::exception&){refused=true;}CHECK(refused);}
    {auto f=file;Value l=f.get("lockers");Value list=Value::array();for(auto m:l.get("missions").items()){m.set("creator","zygo_nobody");list.push(m);}l.set("missions",list);f.set("lockers",l);
     Server t;bool refused=false;try{t.w.restore(f);}catch(const std::exception&){refused=true;}CHECK(refused);}
    // The owner removes Bob, the taker of Carl's: Carl's stays taken and the file still loads. Removing Ann takes hers.
    s.w.saved();CHECK(s.w.removePlayer(Bob)==0&&s.w.dirty());
    {Server t;bool loaded=true;try{t.w.restore(s.w.snapshot());}catch(const std::exception&){loaded=false;}CHECK(loaded&&t.kept()==2);}
    s.w.removePlayer(Ann);
    CHECK(s.kept()==1&&s.find(carl,"[40]").empty());
    // A world without lockers is written as before.
    {Server t;CHECK(!t.w.snapshot().has("lockers"));}
}
static void expiry(){
    Server s;auto ann=s.signIn("ann","Ann"),bob=s.signIn("bob","Bob");
    auto id=ids(s.add(ann,Server::caseAt(Knot,KnotPlace)+","+Server::caseAt(Knot,KnotPlace)));CHECK(id.size()==2);if(id.size()!=2)return;
    CHECK(s.take(bob,Ann,id[0],"Progress",T0+LockerKeepSeconds-10).status==200);
    // Nobody took the second for LockerKeepSeconds: it is gone. The taken one stays LockerDoneSeconds for Ann to read.
    CHECK(s.find(bob,"[40]","",T0+LockerKeepSeconds+1).empty()&&s.kept()==1);
    CHECK(s.ordered(ann,T0+LockerKeepSeconds+LockerDoneSeconds-20).size()==1);
    CHECK(s.ordered(ann,T0+LockerKeepSeconds+LockerDoneSeconds+1).empty()&&s.kept()==0);
}
// A live run's two deposits at one facility (Lake Knot, construction and place 226, area 22123), with the members the
// world file kept of each: a stand-in's (sent by the lab, `am` present) and a real game's (the Share Locker menu: a case
// of 40, `z` 13, no `am`). Both are LostObject / Private. A third player's game asks with the body it sent live; it is
// handed both, newest first. The depositor's own game is handed only the other's: the one answer live (313 characters)
// was his, not the visitor's (whose game asked nothing more in that time).
static void liveDeposits(){
    Server s;auto host=s.signIn("host","Host Sam"),visitor=s.signIn("visitor","Visiting Sam"),standin=s.signIn("standin","Stand In");
    const std::string standinCase="{\"mid\":0,\"qid\":226,\"mt\":\"LostObject\",\"omt\":\"Private\",\"aid\":22123,\"sid\":226,\"eid\":-1,"
                                  "\"b\":[{\"nm\":125983117,\"ui\":0,\"x\":0,\"y\":0,\"z\":0,\"a\":1,\"am\":[],\"ret\":0}]}";
    const std::string gameCase="{\"mid\":0,\"qid\":226,\"mt\":\"LostObject\",\"omt\":\"Private\",\"aid\":22123,\"sid\":226,\"eid\":-1,"
                               "\"b\":[{\"nm\":125983117,\"ui\":0,\"x\":0,\"y\":0,\"z\":13,\"a\":40,\"ret\":0}]}";
    auto a=ids(s.add(standin,standinCase,T0));
    // Part A: the visitor's game asks on arrival, before the host's deposit.
    const std::string body=",\"limit\":7,\"targetRate\":60,\"lpb\":2,\"mlpp\":6,\"plpp\":4";
    CHECK((s.find(visitor,"[226]",body,T0+100)==a));
    auto b=ids(s.add(host,gameCase,T0+215));
    CHECK(a.size()==1&&b.size()==1&&s.kept()==2);
    if(a.size()!=1||b.size()!=1)return;
    // Part B: his next ask (the game's timer) hands him the host's case too, the newest first.
    CHECK((s.find(visitor,"[226]",body,T0+1281)==Lines{b[0],a[0]}));
    CHECK((s.find(host,"[226]",body,T0+1281)==Lines{a[0]}));
    CHECK((s.find(standin,"[226]",body,T0+1281)==Lines{b[0]}));
    // The case as the visitor's game reads it: the members the host's game sent, his name and open.
    {auto r=s.w.call(visitor,"findMissions","{\"areaId\":22123,\"qids\":[226]"+body+"}",T0+1282);auto m=json::parse(r.body).get("missions").items();
     CHECK(r.status==200&&m.size()==2&&m[0].get("cr").string()==playerId("host")&&m[0].get("pr").string()=="Available"&&m[0].get("wkr").string().empty()
           &&m[0].get("sid").integer()==226&&m[0].get("aid").integer()==22123&&m[0].get("b").items().size()==1&&m[0].get("b").items()[0].get("a").integer()==40);}
}
int main(){
    deposits();takes();rule();removal();expiry();liveDeposits();
    if(failures){std::fprintf(stderr,"%u lockers checks failed\n",failures);return 1;}
    std::puts("lockers: ok");return 0;
}
