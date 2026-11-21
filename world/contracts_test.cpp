// Strand contracts (README "Strand contracts", contracts.h): a player's game makes and cancels strand contracts with
// `setStrand` and reads them back with `getRelationships`; only players of this world, never himself, at most the
// game's 30; nobody reads another player's; the builders he has a contract with come first in what his game is handed
// (findQpidObjects, also for the players his game names in `u`), in the shared lockers and in lost cargo (findMissions),
// while the rule `contracts` is on; the world file keeps them and the owner's removal of a player takes them away; the
// launcher reads them (GET …/coop/contracts).
#include "api.h"
#include "world.h"
#include <cstdio>
using namespace world;
using json::Value;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"contracts oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static unsigned counter=0;
constexpr int64_t T0=1700000000;
using Lines=std::vector<std::string>;
static const std::string Ann=playerId("ann"),Bob=playerId("bob"),Carl=playerId("carl"),Dan=playerId("dan");
struct Server {
    World w{[]{return "tok"+std::to_string(++counter);}};
    std::map<std::string,std::string> tokens;
    explicit Server(std::vector<const char*> settings={},const char* preset="friends"){Policy p=presetPolicy(preset);p.identity="none";for(auto s:settings)setPolicy(p,s);w.setPolicy(p);}
    void signIn(const std::string& key,const std::string& name){tokens[key]=json::parse(w.signIn(key,name,"g").body).get("session").get("token").string();}
    Reply call(const std::string& who,const char* name,const std::string& body,int64_t now=T0){return w.call(tokens[who],name,body,now);}
    int strand(const std::string& who,const std::string& body,int64_t now=T0){return call(who,"setStrand",body,now).status;}
    // getRelationships as "uid t" lines: the contracts, then (after "|") the players met.
    Lines relations(const std::string& who,const std::string& uid=""){
        auto r=call(who,"getRelationships",uid.empty()?"{}":"{\"uid\":\""+uid+"\"}");CHECK(r.status==200);
        Lines out;const Value v=r.status==200?json::parse(r.body):Value();
        for(auto& e:v.get("strand").items())out.push_back(e.get("uid").string()+" "+std::to_string(e.get("t").integer()));
        out.push_back("|");
        for(auto& e:v.get("history").items())out.push_back(e.get("uid").string()+" "+std::to_string(e.get("t").integer()));
        return out;}
    std::string build(const std::string& who,int64_t x,int64_t now,const char* type="e"){
        auto r=call(who,"createObject",std::string("{\"t\":\"")+type+"\",\"q\":226,\"px\":"+std::to_string(x)+",\"py\":0,\"pz\":0,\"exp\":2}",now);
        CHECK(r.status==200);return r.status==200?json::parse(r.body).get("id").string():std::string();}
    Lines handed(const std::string& who,const char* counts="{\"e\":1}",const std::string& extra=""){
        auto r=call(who,"findQpidObjects",std::string("{\"q\":226")+extra+",\"o\":{\"ct\":"+counts+"}}");CHECK(r.status==200);
        Lines out;const Value v=json::parse(r.body);for(auto& o:v.get("n").get("oa").items())out.push_back(o.get("id").string());return out;}
    // findMissions at place `qid` as ids of what is handed.
    Lines missions(const std::string& who,const std::string& extra){
        auto r=call(who,"findMissions","{\"areaId\":2,\"qids\":[40,7]"+extra+"}");CHECK(r.status==200);
        Lines out;const Value v=json::parse(r.body);for(auto& m:v.get("missions").items())out.push_back(m.get("id").string());return out;}
    std::string deposit(const std::string& who,bool locker,int64_t now){
        const std::string m=locker?"{\"mid\":0,\"qid\":40,\"mt\":\"LostObject\",\"omt\":\"Private\",\"aid\":2,\"sid\":1201,\"eid\":-1,\"b\":[{\"nm\":5,\"x\":0,\"y\":0,\"z\":0}]}"
                                  :"{\"mid\":0,\"qid\":7,\"mt\":\"LostObject\",\"omt\":\"Private\",\"aid\":2,\"sid\":-1,\"eid\":-1,\"b\":[{\"nm\":9,\"x\":100,\"y\":200,\"z\":3}]}";
        auto r=call(who,"addMissions","{\"ms\":["+m+"]}",now);CHECK(r.status==200);
        return r.status==200?json::parse(r.body).get("ms").items().at(0).get("id").string():std::string();}
};
static void makeAndCancel(){
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");s.signIn("carl","Carl");
    // Nothing yet: the game's answer has both lists, empty.
    CHECK((s.relations("ann")==Lines{"|"}));
    // A contract with each of two players, kept in the order made, with the time made; the same one twice is one.
    CHECK(s.strand("ann","{\"add\":[\""+Bob+"\"]}",T0)==200&&s.strand("ann","{\"add\":[\""+Carl+"\",\""+Bob+"\"]}",T0+5)==200);
    CHECK((s.relations("ann")==Lines{Bob+" "+std::to_string(T0),Carl+" "+std::to_string(T0+5),"|"}));
    // A contract is one player's: Bob has none.
    CHECK((s.relations("bob")==Lines{"|"}));
    // Never with himself, nor with an account that is not a player of this world: answered, and nothing made.
    CHECK(s.strand("ann","{\"add\":[\""+Ann+"\",\""+Dan+"\",\"zygo_nobody\"]}")==200&&s.relations("ann").size()==3);
    // Cancelled: gone; cancelling one he has no contract with changes nothing.
    CHECK(s.strand("ann","{\"del\":[\""+Bob+"\",\""+Dan+"\"]}")==200&&(s.relations("ann")==Lines{Carl+" "+std::to_string(T0+5),"|"}));
    // Both in one call: the cancel first, then the add (a contract made again has its new time).
    CHECK(s.strand("ann","{\"add\":[\""+Carl+"\"],\"del\":[\""+Carl+"\"]}",T0+9)==200&&(s.relations("ann")==Lines{Carl+" "+std::to_string(T0+9),"|"}));
    // A body in another form is refused whole (400) and changes nothing.
    for(auto bad:{std::string("{\"add\":\"")+Bob+"\"}",std::string("{\"add\":[1]}"),std::string("{\"remove\":[]}"),std::string("[]"),std::string("{\"add\":[\"\"]}")})
        CHECK(s.strand("ann",bad)==400);
    {std::string many;for(int i=0;i<65;++i)many+=std::string(many.empty()?"":",")+"\""+Bob+"\"";CHECK(s.strand("ann","{\"add\":["+many+"]}")==400);}
    CHECK((s.relations("ann")==Lines{Carl+" "+std::to_string(T0+9),"|"}));
    // At most the game's own 30: the 31st is left out.
    Server big;big.signIn("ann","Ann");std::string all;
    for(int i=0;i<32;++i){const std::string k="p"+std::to_string(i);big.signIn(k,k);all+=std::string(all.empty()?"":",")+"\""+playerId(k)+"\"";}
    CHECK(big.strand("ann","{\"add\":["+all+"]}")==200&&big.relations("ann").size()==31);
    // A banned player is not contracted.
    Server b;b.signIn("ann","Ann");b.signIn("bob","Bob");b.w.ban(Bob,true);
    CHECK(b.strand("ann","{\"add\":[\""+Bob+"\"]}")==200&&(b.relations("ann")==Lines{"|"}));
}
static void onlyHisOwn(){
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");s.signIn("carl","Carl");s.signIn("dan","Dan");
    s.strand("ann","{\"add\":[\""+Bob+"\"]}",T0);
    // Ann reads hers by her id, her account or with no uid; another player's are not told, to her or to anyone.
    for(auto uid:{std::string(),Ann,std::string("ann")})CHECK(s.relations("ann",uid).front()==Bob+" "+std::to_string(T0));
    CHECK((s.relations("carl",Ann)==Lines{"|"})&&(s.relations("carl","ann")==Lines{"|"}));
    // The players met: whose objects he liked and who liked his, the latest first; not likes between two others.
    const std::string bobs=s.build("bob",0,T0),carls=s.build("carl",2000,T0),anns=s.build("ann",4000,T0);
    auto like=[&](const std::string& who,const std::string& id,int64_t now){return s.call(who,"sendLike","{\"oid\":\""+id+"\",\"ot\":\"e\",\"lt\":\"normal\",\"lp\":1,\"lp2\":0}",now).status;};
    CHECK(like("ann",bobs,T0+10)==200&&like("carl",anns,T0+20)==200&&like("dan",bobs,T0+30)==200&&like("ann",anns,T0+40)==200);
    CHECK((s.relations("ann")==Lines{Bob+" "+std::to_string(T0),"|",Carl+" "+std::to_string(T0+20),Bob+" "+std::to_string(T0+10)}));
    CHECK((s.relations("dan")==Lines{"|",Bob+" "+std::to_string(T0+30)}));
}
static void handedFirst(){
    // Pure: a contracted builder's object before every other, in both orders, and before what was handed there before.
    auto c=[](const std::string& id,const std::string& creator,int64_t updated,int64_t likes,double x){
        Candidate k;k.id=id;k.type="e";k.creator=creator;k.area=226;k.updated=updated;k.likes=likes;k.placed=true;k.x=x;return k;};
    std::vector<Candidate> all{c("e000000000001",Bob,100,0,0),c("e000000000002",Carl,200,9,100),c("e000000000003",Dan,300,5,200)};
    std::map<std::string,int64_t> one{{"e",1}},two{{"e",2}};
    for(auto* preset:{"friends","public"}){
        Policy p=presetPolicy(preset);
        CHECK(curate(Ann,226,&one,all,{},p,{},{Bob}).handed==Lines{"e000000000001"});
        CHECK(curate(Ann,226,&one,all,{"e000000000003"},p,{},{Bob}).handed==Lines{"e000000000001"});
        CHECK((curate(Ann,226,&two,all,{"e000000000003"},p,{},{Bob}).handed==Lines{"e000000000001","e000000000003"}));
        CHECK(curate(Ann,226,&one,all,{},p,{Dan},{Bob}).handed==Lines{"e000000000001"});   // before a friend too
        CHECK(curate(Ann,226,&one,all,{},p,{},{}).handed!=Lines{"e000000000001"});}
    // Through the server: Bob's cairn is the oldest, Carl's the newest; Ann's game asks for one.
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");s.signIn("carl","Carl");
    const std::string bobs=s.build("bob",0,T0),carls=s.build("carl",3000,T0+100);
    CHECK(s.handed("ann")==Lines{carls});
    // Ann makes a contract with Bob: his cairn comes first, though her game was handed Carl's there before.
    s.strand("ann","{\"add\":[\""+Bob+"\"]}");
    CHECK(s.handed("ann")==Lines{bobs});
    CHECK((s.handed("ann","{\"e\":2}")==Lines{bobs,carls}));
    // Cancelled: the order alone again (Bob's is remembered from the last answer, so it stays).
    s.strand("ann","{\"del\":[\""+Bob+"\"]}");CHECK(s.handed("ann")==Lines{bobs});
    // The players Ann's game names in `u` count as hers (only players of this world, never herself).
    Server u;u.signIn("ann","Ann");u.signIn("bob","Bob");u.signIn("carl","Carl");
    const std::string b2=u.build("bob",0,T0),c2=u.build("carl",3000,T0+100);
    CHECK(u.handed("ann","{\"e\":1}",",\"u\":[\"zygo_nobody\",\""+Ann+"\"]")==Lines{c2});
    Server u2;u2.signIn("ann","Ann");u2.signIn("bob","Bob");u2.signIn("carl","Carl");
    const std::string b3=u2.build("bob",0,T0),c3=u2.build("carl",3000,T0+100);
    CHECK(u2.handed("ann","{\"e\":1}",",\"u\":[\""+Bob+"\"]")==Lines{b3});
    // The rule off: contracts are kept and read back, and change no answer.
    Server off({"contracts=off"});off.signIn("ann","Ann");off.signIn("bob","Bob");off.signIn("carl","Carl");
    const std::string b4=off.build("bob",0,T0),c4=off.build("carl",3000,T0+100);
    off.strand("ann","{\"add\":[\""+Bob+"\"]}");
    CHECK(off.relations("ann").front()==Bob+" "+std::to_string(T0)&&off.handed("ann")==Lines{c4});
    CHECK(off.handed("ann","{\"e\":1}",",\"u\":[\""+Bob+"\"]")==Lines{c4});
}
static void missionsFirst(){
    // Shared lockers and lost cargo: Bob's case and lost cargo are older than Carl's; Ann's game asks for one of each.
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");s.signIn("carl","Carl");
    const std::string bl=s.deposit("bob",true,T0),cl=s.deposit("carl",true,T0+50),bo=s.deposit("bob",false,T0),co=s.deposit("carl",false,T0+50);
    CHECK((s.missions("ann",",\"limit\":1")==Lines{cl,co}));
    s.strand("ann","{\"add\":[\""+Bob+"\"]}");
    // His contract's first in each, without a rate from the game too; then the game's own targets as before.
    CHECK((s.missions("ann",",\"limit\":1")==Lines{bl,bo}));
    CHECK((s.missions("ann",",\"limit\":1,\"targetIds\":[\""+Carl+"\"],\"targetRate\":50")==Lines{bl,bo}));
    CHECK((s.missions("carl",",\"limit\":1")==Lines{bl,bo}));   // the newest for Carl, whose own are not handed to him
    Server off({"contracts=off"});off.signIn("ann","Ann");off.signIn("bob","Bob");off.signIn("carl","Carl");
    off.deposit("bob",true,T0);const std::string cl2=off.deposit("carl",true,T0+50);off.deposit("bob",false,T0);const std::string co2=off.deposit("carl",false,T0+50);
    off.strand("ann","{\"add\":[\""+Bob+"\"]}");
    CHECK((off.missions("ann",",\"limit\":1")==Lines{cl2,co2}));
}
static void keptAndRemoved(){
    Server s;s.signIn("ann","Ann");s.signIn("bob","Bob");s.signIn("carl","Carl");
    s.strand("ann","{\"add\":[\""+Bob+"\",\""+Carl+"\"]}",T0);s.strand("carl","{\"add\":[\""+Bob+"\"]}",T0+1);s.strand("bob","{\"add\":[\""+Ann+"\"]}",T0+2);
    // The world file keeps them, and a world restored from it answers the same.
    const Value saved=s.w.snapshot();
    Server back;back.w.restore(saved);back.signIn("ann","Ann");back.signIn("carl","Carl");
    CHECK((back.relations("ann")==Lines{Bob+" "+std::to_string(T0),Carl+" "+std::to_string(T0),"|"}));
    // A world file without them loads with none; one naming a player who is not there, or himself, is refused.
    {Value old=saved;old.erase("contracts");Server o;o.w.restore(old);o.signIn("ann","Ann");CHECK((o.relations("ann")==Lines{"|"}));}
    for(auto bad:{std::string("[{\"player\":\"zygo_nobody\",\"with\":[{\"id\":\"")+Bob+"\",\"since\":1}]}]",
                  std::string("[{\"player\":\"")+Ann+"\",\"with\":[{\"id\":\""+Ann+"\",\"since\":1}]}]",
                  std::string("[{\"player\":\"")+Ann+"\",\"with\":[{\"id\":\""+Bob+"\",\"since\":1},{\"id\":\""+Bob+"\",\"since\":2}]}]",
                  std::string("{}")}){
        Value v=saved;v.set("contracts",json::parse(bad));World w;bool threw=false;try{w.restore(v);}catch(const std::exception&){threw=true;}CHECK(threw);}
    // The launcher reads a player's contracts, with names.
    const Value api=json::parse(launcherApi(s.w,"GET","contracts","ann","").body);
    CHECK(api.get("known").boolean()&&api.get("on").boolean()&&api.get("most").integer()==30&&api.get("contracts").items().size()==2
          &&api.get("contracts").items()[0].get("id").string()==Bob&&api.get("contracts").items()[0].get("name").string()=="Bob");
    CHECK(launcherApi(s.w,"POST","contracts","ann","{}").status==404);
    // The owner removes Bob: his contracts go, and everyone's with him.
    s.w.saved();s.w.removePlayer(Bob);CHECK(s.w.dirty());
    CHECK((s.relations("ann")==Lines{Carl+" "+std::to_string(T0),"|"})&&(s.relations("carl")==Lines{"|"})&&(s.relations("bob")==Lines{"|"}));
}
int main(){
    makeAndCancel();onlyHisOwn();handedFirst();missionsFirst();keptAndRemoved();
    if(failures){std::fprintf(stderr,"%u contracts oracle failures\n",failures);return 1;}
    std::puts("contracts ok");return 0;
}
