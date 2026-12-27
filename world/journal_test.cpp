// What happened to a player's cargo while they were away (journal.h, docs/design/group-menu.md): whose line it is, one line for the same again, what can
// be taken back, what waits and is fetched one by one, and who may read it.
#include "front.h"
#include <cstdio>
#define TEST_LABEL "journal"
#include "../common/test_support.h"
using namespace world;
using json::Value;
struct Server {
    unsigned counter=0;World w;Front f;int64_t now=1800000000;int refs=0;std::map<std::string,std::string> tokens;
    explicit Server(std::vector<const char*> settings={},const char* preset="friends"):w([this]{return "tok"+std::to_string(++counter);}),f(w,"s"){
        Policy p=presetPolicy(preset);p.identity="none";p.cargo="on";for(auto s:settings)setPolicy(p,s);w.setPolicy(p);
        for(auto who:{"ann","bob","cee"})w.signIn(who,std::string(1,char(who[0]-32))+(who+1),"g");
        sign();near();}
    void sign(){uint64_t relay=0;for(auto who:{"ann","bob","cee"})tokens[who]=w.apiNoticeToken(who,now,"",++relay).get("token").string();}
    void near(){for(uint64_t n=1;n<=3;++n)w.noteTravel(n,1,{0,0,0},0,uint64_t(now)*1000,now);}
    void later(int64_t s){now+=s;near();}
    Reply raw(const char* method,const std::string& target,const std::string& body,const std::string& who){
        Request r;r.method=method;r.target="/s/coop/"+target;r.body=body;if(tokens.count(who))r.headers["x-coop-token"]=tokens[who];r.headers["host"]="h";return f.handle(r,now);}
    Value ask(const std::string& who,const Value& d,int status=200){auto r=raw("POST","cases",d.dump(),who);if(r.status!=status)std::printf("cases %s -> %d %s\n",d.dump().c_str(),r.status,r.body.c_str());CHECK(r.status==status);return json::parse(r.body);}
    // A thing on his back; hash says what it is.
    std::string make(const std::string& who,uint32_t hash,double amount=0,const char* id=nullptr,int64_t mission=0){
        auto d=json::parse("{\"op\":\"make\",\"item\":0,\"life\":[1,2],\"where\":\"porter\",\"x\":0,\"y\":0,\"z\":0,\"area\":1}");d.set("hash",hash);d.set("amount",amount);
        if(id){d.set("id",id);d.set("mission",mission);}else d.set("ref",++refs);
        return ask(who,d).get("case").get("id").string();}
    std::string whereIs(const std::string& id,const char* field="where"){const auto snap=w.snapshot();for(auto& c:snap.get("cases").get("records").items())if(c.get("id").string()==id)return c.get(field).string();return {};}
    Value move(const std::string& who,const std::string& id,const std::string& op,const char* extra="{}",int status=200){
        auto d=json::parse(extra);auto from=Value::object();from.set("where",whereIs(id));from.set("holder",whereIs(id,"holder"));
        d.set("op",op);d.set("id",id);d.set("from",from);return ask(who,d,status);}
    void drop(const std::string& who,const std::string& id){move(who,id,"put","{\"where\":\"ground\",\"x\":0,\"y\":0,\"z\":0,\"area\":1}");}
    void lose(const std::string& who,const std::string& id){move(who,id,"lose","{\"x\":0,\"y\":0,\"z\":0,\"area\":1}");}
    Value read(const std::string& who,const std::string& version=""){auto r=raw("GET","journal"+(version.empty()?std::string():"?version="+version),"",who);CHECK(r.status==200);return r.status==200?json::parse(r.body):Value();}
    Value say(const std::string& who,const char* op,int64_t id,int status=200){auto r=raw("POST","journal","{\"op\":\""+std::string(op)+"\",\"id\":"+std::to_string(id)+"}",who);if(r.status!=status)std::printf("journal %s -> %d %s\n",op,r.status,r.body.c_str());CHECK(r.status==status);return json::parse(r.body);}
    // Everything that waits, or things of one batch.
    Value fetch(const std::string& who,const std::string& batch="",std::vector<int> items={},int status=200){auto d=Value::object();d.set("op","restore");if(!batch.empty())d.set("batch",batch);if(!items.empty()){auto l=Value::array();for(int n:items)l.push(n);d.set("items",l);}return ask(who,d,status);}
};
static Value line(const Value& doc,const std::string& kind,uint32_t hash=0){const auto list=doc.get("lines");for(auto& l:list.items())if(l.get("kind").string()==kind&&(!hash||l.get("hash").integer()==hash))return l;return {};}
static size_t lines(const Value& d){const auto l=d.get("lines");return l.items().size();}
static size_t waits(const Value& d){size_t n=0;const auto w=d.get("waiting");for(auto& b:w.items()){const auto i=b.get("items");n+=i.items().size();}return n;}

// Whose line it is, and what it says.
static void whose(){
    Server s;for(auto who:{"ann","bob","cee"})CHECK(lines(s.read(who))==0);
    const auto a=s.make("ann",11);s.drop("ann",a);CHECK(lines(s.read("ann"))==0);          // her own doings with her own thing are no news
    s.move("ann",a,"take");s.drop("ann",a);CHECK(lines(s.read("ann"))==0);
    s.move("bob",a,"take");auto d=s.read("ann");const auto l=line(d,"taken",11);
    CHECK(lines(d)==1&&l.get("by").string()=="Bob"&&!l.get("mine").boolean()&&l.get("count").integer()==1&&!l.has("undo"));
    CHECK(d.dump().find("bob")==std::string::npos&&d.dump().find(s.whereIs(a,"holder"))==std::string::npos);                                           // no account ids
    CHECK(lines(s.read("cee"))==0);                                                            // nobody else's business
    const auto b=line(s.read("bob"),"taken",11);CHECK(b.get("mine").boolean()&&b.get("whom").string()=="Ann");
    s.move("bob",a,"deliver");CHECK(line(s.read("ann"),"delivered",11).get("by").string()=="Bob");
    // Given: it is his now, and what becomes of it later is his to know.
    const auto g=s.make("ann",12);{const auto h=s.make("bob",19);s.move("ann",g,"give",("{\"dest\":\"porter\",\"to\":\""+s.whereIs(h,"holder")+"\"}").c_str());}CHECK(line(s.read("bob"),"given",12).get("by").string()=="Ann");
    s.move("bob",g,"gone");CHECK(line(s.read("ann"),"gone",12).isNull()&&line(s.read("bob"),"gone",12).get("mine").boolean());
    // An order's case handed in is everybody's news.
    s.make("ann",13,0,"u77.0",77);s.move("ann","u77.0","deliver");
    for(auto who:{"bob","cee"}){const auto n=line(s.read(who),"delivered",13);CHECK(n.get("everybody").boolean()&&n.get("by").string()=="Ann"&&n.get("order").integer()==77);}
    // A MULE took it: nobody's name.
    const auto m=s.make("ann",14);s.drop("ann",m);s.move("bob",m,"put","{\"where\":\"mule\",\"carrier\":\"0123456789abcdef0123456789abcdef\",\"x\":0,\"y\":0,\"z\":0,\"area\":1}");
    const auto stolen=line(s.read("ann"),"stolen",14);CHECK(!stolen.isNull()&&stolen.get("by").string().empty()&&lines(s.read("cee"))==1);
    CHECK(s.raw("GET","journal","","nobody").status==403&&s.raw("POST","journal","{\"op\":\"seen\",\"id\":1}","nobody").status==403&&s.raw("PUT","journal","","ann").status==404);
}
// The same again is one line; what somebody has read does not change behind their back.
static void one(){
    Server s;const auto take=[&](uint32_t hash,int64_t wait){const auto id=s.make("ann",hash);s.drop("ann",id);s.later(wait);s.move("bob",id,"take");};
    s.read("ann");take(21,1);take(21,1);take(22,1);take(21,1);auto d=s.read("ann");
    CHECK(lines(d)==2&&line(d,"taken",21).get("count").integer()==3&&line(d,"taken",22).get("count").integer()==1);
    const auto first=d.get("lines");CHECK(!first.items().empty()&&first.items()[0].get("hash").integer()==21);   // the newest first
    take(21,journal::SameSeconds+1);CHECK(lines(s.read("ann"))==3);
    d=s.read("ann");const auto top=d.get("lines");s.say("ann","seen",top.items().empty()?0:top.items()[0].get("id").integer());
    take(21,1);d=s.read("ann");CHECK(lines(d)==4&&line(d,"taken",21).get("count").integer()==1&&line(d,"taken",21).get("id").integer()>d.get("seen").integer());
}
// What he had read, over a restart; a newcomer has nothing to catch up on.
static void seen(){
    Server s;s.read("ann");const auto id=s.make("ann",31);s.drop("ann",id);s.move("bob",id,"take");
    auto d=s.read("ann");const auto n=line(d,"taken").get("id").integer();CHECK(d.get("seen").integer()<n);
    const auto version=d.get("version").string();CHECK(s.read("ann",version).get("unchanged").boolean()&&!s.read("ann","x").get("unchanged").boolean());
    s.say("ann","seen",n);CHECK(!s.read("ann",version).get("unchanged").boolean()&&s.read("ann").get("seen").integer()==n);
    s.say("ann","seen",0);CHECK(s.read("ann").get("seen").integer()==n);s.say("ann","seen",999999);CHECK(s.read("ann").get("seen").integer()==n);
    s.make("ann",32,0,"u78.0",78);s.move("ann","u78.0","deliver");d=s.read("cee");CHECK(lines(d)==1&&d.get("seen").integer()==d.get("lines").items()[0].get("id").integer());
    unsigned c=0;World again([&]{return "x"+std::to_string(++c);});again.restore(s.w.snapshot());CHECK(again.snapshot().get("journal").dump()==s.w.snapshot().get("journal").dump());
    auto old=s.w.snapshot();old.erase("journal");World before([&]{return "y"+std::to_string(++c);});before.restore(old);CHECK(!before.snapshot().has("journal"));
    s.say("ann","undo",-1,400);CHECK(s.raw("POST","journal","{","ann").status==400&&s.raw("POST","journal","{\"op\":\"burn\",\"id\":1}","ann").status==400);
}
// Used up by mistake: it waits, once, for whoever did it, and only for a week and where the server allows it.
static void undo(){
    Server s;s.read("ann");const auto id=s.make("ann",41,80);s.move("ann",id,"gone");s.move("ann",s.make("ann",41,40),"gone");
    auto l=line(s.read("ann"),"gone",41);CHECK(l.get("undo").integer()==2&&l.get("count").integer()==2);
    s.say("bob","undo",l.get("id").integer(),409);CHECK(s.say("ann","undo",l.get("id").integer()).get("waiting").integer()==2);
    auto d=s.read("ann");CHECK(waits(d)==2&&line(d,"gone",41).get("undone").boolean()&&!line(d,"gone",41).has("undo"));
    s.say("ann","undo",l.get("id").integer(),409);CHECK(waits(s.read("ann"))==2&&waits(s.read("bob"))==0);
    CHECK(s.fetch("ann").get("restored").integer()==2&&waits(s.read("ann"))==0);
    double amount=0;const auto snap=s.w.snapshot();for(auto& c:snap.get("cases").get("records").items())if(c.get("hash").integer()==41&&c.get("where").string()=="porter")amount+=c.get("amount").real();CHECK(amount==120);
    // A friend's thing: whoever used it up has it back.
    const auto his=s.make("ann",42);s.drop("ann",his);s.move("bob",his,"take");s.move("bob",his,"gone");
    l=line(s.read("ann"),"gone",42);CHECK(l.get("by").string()=="Bob"&&!l.has("undo"));CHECK(line(s.read("bob"),"gone",42).get("undo").integer()==1);
    // Lost: it lies somewhere until it is given back, and is over then. Somebody else had it first: nothing to give back.
    const auto lost=s.make("ann",43);s.lose("ann",lost);l=line(s.read("ann"),"lost",43);CHECK(l.get("undo").integer()==1);
    s.say("ann","undo",l.get("id").integer());CHECK(s.whereIs(lost)=="gone"&&waits(s.read("ann"))==1);
    const auto found=s.make("ann",44);s.lose("ann",found);auto snapFound=s.w.snapshot();
    {auto cases=snapFound.get("cases");auto list=Value::array();for(auto c:cases.get("records").items()){if(c.get("id").string()==found)c.set("where","gone");list.push(c);}cases.set("records",list);snapFound.set("cases",cases);s.w.restore(snapFound);s.sign();}
    s.say("ann","undo",line(s.read("ann"),"lost",44).get("id").integer(),409);CHECK(waits(s.read("ann"))==1);
    const auto late=s.make("ann",45);s.move("ann",late,"gone");s.later(journal::UndoSeconds+1);s.sign();l=line(s.read("ann"),"gone",45);CHECK(!l.isNull()&&!l.has("undo"));s.say("ann","undo",l.get("id").integer(),409);
    Server off({"cargo_undo=off"});const auto x=off.make("ann",46);off.move("ann",x,"gone");l=line(off.read("ann"),"gone",46);CHECK(!l.isNull()&&!l.has("undo"));off.say("ann","undo",l.get("id").integer(),403);
    CHECK(presetPolicy("friends").cargoUndo=="on"&&presetPolicy("public").cargoUndo=="off");
}
// Where his things are that are not with him.
static void elsewhere(){
    Server s;const auto read=[&](const std::string& who){auto r=s.raw("GET","journal?where=1","",who);CHECK(r.status==200);return r.status==200?json::parse(r.body):Value();};
    CHECK(!s.read("ann").has("elsewhere")&&read("ann").get("elsewhere").items().empty());
    const auto mine=s.make("ann",61),far=s.make("ann",62),lent=s.make("ann",63);s.make("bob",64);s.drop("ann",far);s.drop("ann",lent);s.move("bob",lent,"take");s.make("bob",65,0,"u88.0",88);
    const auto d=read("ann");const auto& l=d.get("elsewhere").items();CHECK(l.size()==3);if(l.size()!=3)return;
    size_t good=0;for(auto& e:l){const auto h=e.get("hash").integer();good+=(h==62&&e.get("where").string()=="ground"&&e.has("x")&&!e.has("who"))||(h==63&&e.get("who").string()=="Bob"&&!e.has("x"))||(h==65&&e.get("order").integer()==88&&e.get("who").string()=="Bob");}
    CHECK(good==3&&d.dump().find(s.whereIs(lent,"holder"))==std::string::npos);
    auto same=json::parse(s.raw("GET","journal?where=1&version="+d.get("version").string(),"","ann").body);CHECK(same.get("unchanged").boolean());
    s.move("bob",lent,"put","{\"where\":\"ground\",\"x\":5,\"y\":0,\"z\":0,\"area\":1}");same=json::parse(s.raw("GET","journal?where=1&version="+d.get("version").string(),"","ann").body);CHECK(!same.has("unchanged"));
}
// One thing of what waits, the rest later, and back again what was not meant.
static void chosen(){
    Server s;for(uint32_t h:{51u,52u,53u}){const auto id=s.make("ann",h);s.move("ann",id,"gone");s.say("ann","undo",line(s.read("ann"),"gone",h).get("id").integer());}
    auto d=s.read("ann");CHECK(waits(d)==3);const auto batches=d.get("waiting");CHECK(batches.items().size()==3);if(batches.items().size()!=3)return;
    const auto batch=batches.items()[1].get("batch").string();CHECK(batches.items()[1].get("ready").boolean());
    auto r=s.fetch("ann",batch,{1});CHECK(r.get("restored").integer()==1);const auto got=r.get("cases");CHECK(got.items().size()==1);if(got.items().empty())return;
    const auto id=got.items()[0].get("id").string();CHECK(s.whereIs(id)=="porter"&&got.items()[0].get("hash").integer()==52&&waits(s.read("ann"))==2);
    s.fetch("ann",batch,{},404);s.fetch("ann","",{1},400);s.fetch("bob",batches.items()[0].get("batch").string(),{},404);
    CHECK(line(s.read("ann"),"fetched",52).get("mine").boolean());
    const auto aside=[&](const std::string& who,std::vector<std::string> ids,int status){auto q=Value::object();q.set("op","aside");auto l=Value::array();for(auto& i:ids)l.push(i);q.set("ids",l);return s.ask(who,q,status);};
    const auto other=s.make("ann",54);{const auto r=s.read("ann");const auto& f=r.get("fetched").items();CHECK(f.size()==1&&f[0].string()==id&&s.read("bob").get("fetched").items().empty());}
    aside("ann",{other},403);aside("bob",{id},403);aside("ann",{id,id},400);aside("ann",{},400);aside("ann",{"c999"},404);
    CHECK(s.whereIs(id)=="porter"&&aside("ann",{id},200).get("aside").integer()==1&&s.whereIs(id)=="gone"&&waits(s.read("ann"))==3&&s.read("ann").get("fetched").items().empty());
    CHECK(s.fetch("ann").get("restored").integer()==3&&waits(s.read("ann"))==0);
    // Two of one batch, one of them fetched.
    for(int i=0;i<2;++i)s.move("ann",s.make("ann",55),"gone");
    s.say("ann","undo",line(s.read("ann"),"gone",55).get("id").integer());const auto two=s.read("ann").get("waiting");CHECK(two.items().size()==1);if(two.items().empty())return;
    CHECK(s.fetch("ann",two.items()[0].get("batch").string(),{2}).get("restored").integer()==1);const auto rest=s.read("ann").get("waiting");CHECK(waits(s.read("ann"))==1&&rest.items()[0].get("items").items()[0].get("n").integer()==1);
}
// He used something up and then plays on from a save of before: it is in that save. He has it once, whichever came first, the save or the taking back.
static void reloaded(){
    Server s;const auto first=s.make("ann",71),second=s.make("ann",71),third=s.make("ann",72);
    const auto book=s.ask("ann",json::parse("{\"op\":\"hello\",\"held\":[]}")).get("book").string();CHECK(!book.empty());
    for(auto& id:{first,second,third})s.move("ann",id,"gone");
    auto load=[&](const std::string& id,int hash){auto d=json::parse("{\"op\":\"hello\",\"held\":[{\"life\":[1,2],\"ended\":true}]}");auto e=d.get("held").items()[0];e.set("hash",hash);e.set("was",id);e.set("book",book);auto h=Value::array();h.push(e);d.set("held",h);
        const auto a=s.ask("ann",d).get("answers");return a.items()[0].get("do").string();};
    CHECK(line(s.read("ann"),"gone",71).get("undo").integer()==2);const auto version=s.read("ann").get("version").string();
    CHECK(load(first,71)=="adopt");CHECK(line(s.read("ann"),"gone",71).get("undo").integer()==1);CHECK(!version.empty()&&s.read("ann",version).get("version").string()!=version);
    CHECK(load(first,71)=="adopt"&&line(s.read("ann"),"gone",71).get("undo").integer()==1);    // the same save once more
    CHECK(load(second,71)=="adopt"&&!line(s.read("ann"),"gone",71).has("undo"));
    s.say("ann","undo",line(s.read("ann"),"gone",71).get("id").integer(),409);
    s.say("ann","undo",line(s.read("ann"),"gone",72).get("id").integer());CHECK(waits(s.read("ann"))==1);CHECK(load(third,72)=="remove"&&waits(s.read("ann"))==1);   // it waits for him already
}
// After a catch-up: what was done with his gear, and a fetched thing put back still ends when the catch-up is undone.
static void gear(){
    Server s;s.read("ann");const auto hello=[&](const char* text){auto d=json::parse(text);return s.ask("ann",d);};
    hello("{\"op\":\"hello\",\"held\":[{\"hash\":61,\"life\":[0,1]},{\"hash\":62,\"life\":[0,1]}],\"own\":{\"undo\":[],\"take\":{\"batch\":\"t1\",\"choice\":\"own\",\"fresh\":true,\"items\":["
          "{\"hash\":61,\"life\":[0,1],\"where\":\"porter\"},{\"hash\":63,\"life\":[0,1],\"where\":\"porter\"},{\"hash\":64,\"life\":[0,1],\"where\":\"vehicle\",\"carrier\":\"12\"}]}}}");
    auto d=s.read("ann");auto l=line(d,"gear");CHECK(l.get("kept").integer()==1&&l.get("made").integer()==1&&l.get("waiting").integer()==2);
    const auto w=d.get("waiting");CHECK(w.items().size()==2&&waits(d)==2);if(w.items().size()!=2)return;
    CHECK(!w.items()[0].get("ready").boolean()&&w.items()[1].get("ready").boolean());         // the game has not said yet that it took the other player's thing away
    const auto r=s.fetch("ann",w.items()[1].get("batch").string());const auto got=r.get("cases");CHECK(got.items().size()==1&&got.items()[0].get("hash").integer()==64);if(got.items().empty())return;
    auto q=Value::object();q.set("op","aside");auto ids=Value::array();ids.push(got.items()[0].get("id"));q.set("ids",ids);s.ask("ann",q);CHECK(waits(s.read("ann"))==2);
    hello("{\"op\":\"hello\",\"held\":[],\"own\":{\"undo\":[\"t1\"]}}");CHECK(waits(s.read("ann"))==0);
}
static void caps(){
    journal::Book b;const auto put=[&](const std::string& whom,uint32_t hash,int64_t now){journal::Line l;l.kind="gone";l.by=l.whom=whom;l.hash=hash;l.things.push_back({});l.things[0].hash=hash;l.things[0].where="porter";l.cases.push_back("c1");b.note(l,now);};
    for(uint32_t i=1;i<=journal::PlayerMax+5;++i)put("ann",i,1000);
    put("bob",1,1000);CHECK(b.of("ann").size()==journal::PlayerMax&&b.size()==journal::PlayerMax+1&&b.of("ann").back()->hash==6&&b.of("bob").size()==1);
    for(uint32_t i=0;i<journal::LinesMax;++i)put("p"+std::to_string(i),1,1000);
    CHECK(b.size()==journal::LinesMax);
    for(int i=0;i<100;++i)put("dee",7,1000);
    CHECK(b.of("dee").size()==1&&b.of("dee")[0]->count==100&&b.of("dee")[0]->things.size()==journal::ThingsMax);
    journal::Book c;c.load(b.save());CHECK(c.save().dump()==b.save().dump());
    for(auto bad:{"{}","{\"counter\":1,\"version\":0,\"lines\":[{\"id\":2,\"at\":1,\"kind\":\"gone\",\"whom\":\"a\",\"count\":1}]}","{\"counter\":2,\"version\":0,\"lines\":[{\"id\":2,\"at\":1,\"kind\":\"burnt\",\"whom\":\"a\",\"count\":1}]}"}){
        bool threw=false;try{c.load(json::parse(bad));}catch(const std::exception&){threw=true;}CHECK(threw);}
}
int main(){
    try{whose();elsewhere();one();seen();undo();reloaded();chosen();gear();caps();}catch(const std::exception& e){std::fprintf(stderr,TEST_LABEL " oracle: %s\n",e.what());return 1;}
    if(failures)return 1;
    std::printf("journal tests: ok\n");return 0;}
