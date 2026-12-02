// Game-free ledger oracle: movements, refusals, leases, reconciliation, absence, feed, persistence, caps and HTTP.
#include "front.h"
#include "api.h"
#include <cstdio>
#include <limits>
using namespace world;
using json::Value;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){if(failures<30)std::fprintf(stderr,"cases oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static Value parse(const char* s){return json::parse(s);}
static Value makeBody(int ref=1,const std::string& where="ground",double x=0,int area=1){
    auto v=parse("{\"op\":\"make\",\"hash\":123,\"item\":456,\"life\":[12.5,77],\"x\":0,\"y\":0,\"z\":0,\"yaw\":1.5,\"area\":1,\"mission\":99}");
    v.set("ref",ref);v.set("where",where);v.set("x",x);v.set("area",area);return v;
}
struct Lab {
    cases::Store s;int64_t now=1000,absent=600;
    std::map<std::string,cases::Place> places{{"ann",{0,0,0,0,1,1000,true}},{"bob",{5,0,0,0,1,1000,true}},{"cee",{6,0,0,0,1,1000,true}}};
    cases::Lookup lookup(){return [&](const std::string& who,const std::string&,const std::string&){auto p=places.find(who);return p==places.end()?cases::Place{}:p->second;};}
    cases::Answer say(const std::string& me,const Value& d){return s.say(me,d,now,lookup(),absent);}
    std::string make(const std::string& me="ann",int ref=1,const std::string& where="ground",double x=0,int area=1){auto a=say(me,makeBody(ref,where,x,area));CHECK(a.status==200);return a.body.get("case").get("id").string();}
    Value step(const std::string& id,const std::string& op){auto d=Value::object();d.set("op",op);d.set("id",id);auto from=Value::object();auto c=s.find(id);from.set("where",c?c->where:"");from.set("holder",c?c->holder:"");d.set("from",from);return d;}
    cases::Answer move(const std::string& me,const std::string& id,const std::string& op){return say(me,step(id,op));}
    Value feed(const std::string& me="ann",uint64_t since=0,int area=1,double x=0,double z=0,double r=1500){return s.read(me,since,area,x,z,r,now,lookup(),absent);}
    Value hello(const std::string& id="",const std::string& me="ann"){
        auto d=parse("{\"op\":\"hello\",\"held\":[{\"hash\":123,\"life\":[1,2]}]}");auto held=d.get("held");auto e=held.items()[0];if(!id.empty())e.set("id",id);held=Value::array();held.push(e);d.set("held",held);auto a=say(me,d);CHECK(a.status==200);return a.body.get("answers").items()[0];}
};
static bool has(const Value& list,const std::string& id){for(auto& c:list.items())if(c.get("id").string()==id||c.string()==id)return true;return false;}
static void moves(){
    Lab l;const auto id=l.make();CHECK(id=="c1");CHECK(l.make()==id&&l.s.size()==1);CHECK(l.make("bob")!=id);
    auto c=l.s.find(id);CHECK(c&&c->hash==123&&c->item==456&&c->life[0]==12.5&&c->life[1]==77&&c->mission==99&&c->at.yaw==1.5);
    auto stale=l.step(id,"take");CHECK(l.move("ann",id,"take").status==200);auto refused=l.say("bob",stale);
    CHECK(refused.status==409&&refused.body.get("code").string()=="moved"&&refused.body.get("case").get("holder").string()=="ann");
    CHECK(l.say("ann",makeBody()).body.get("case").get("where").string()=="porter");
    for(auto op:{"reserve","take","put","give","deliver","lose","gone"})CHECK(l.move("bob",id,op).status==403);
    for(auto dest:{"ground","vehicle","cart"}){
        auto put=l.step(id,"put");put.set("where",dest);put.set("carrier","y1");put.set("x",0);put.set("y",0);put.set("z",0);put.set("area",1);
        CHECK(l.say("ann",put).status==200&&l.s.find(id)->where==dest);
        CHECK(l.move("ann",id,"reserve").status==200);
        if(std::string(dest)!="ground")CHECK(l.move("bob",id,"take").status==403);
        CHECK(l.move("ann",id,"take").status==200&&l.s.find(id)->holder=="ann");
    }
    for(auto dest:{"porter","vehicle","cart"}){
        auto give=l.step(id,"give");give.set("to","bob");give.set("dest",dest);give.set("carrier","y1");
        CHECK(l.say("ann",give).status==200&&l.s.find(id)->holder=="bob"&&l.s.find(id)->owner=="bob"&&l.s.find(id)->where==dest);
        CHECK(l.feed("bob").get("wait_ms").integer()==500);
        if(std::string(dest)!="porter")CHECK(l.move("bob",id,"take").status==200);
        auto back=l.step(id,"give");back.set("to","ann");back.set("dest","porter");CHECK(l.say("bob",back).status==200);
    }
    auto life=parse("{\"op\":\"life\",\"cases\":[{\"life\":[4,5]}]}");auto list=life.get("cases");auto e=list.items()[0];e.set("id",id);list=Value::array();list.push(e);life.set("cases",list);
    CHECK(l.say("bob",life).status==403);CHECK(l.say("ann",life).status==200&&l.s.find(id)->life[0]==4);
    e.set("life",parse("[6,7]"));list=Value::array();list.push(e);life.set("cases",list);
    auto stamp=l.s.find(id)->stamp;l.now+=4;CHECK(l.say("ann",life).status==200&&l.s.find(id)->stamp==stamp);
    ++l.now;CHECK(l.say("ann",life).status==200&&l.s.find(id)->life[0]==6);
    CHECK(l.move("ann",id,"deliver").status==200&&l.s.find(id)->where=="delivered");CHECK(l.move("ann",id,"take").status==403);
    for(auto op:{"gone","lose"}){
        auto other=l.make("ann",op[0],"porter");auto d=l.step(other,op);d.set("x",1);d.set("y",2);d.set("z",3);d.set("area",2);d.set("mission",101);
        CHECK(l.say("ann",d).status==200&&l.s.find(other)->where==(std::string(op)=="lose"?"lost":"gone"));
        if(std::string(op)=="lose")CHECK(l.s.find(other)->mission==101&&l.s.find(other)->at.y==2);
    }
    auto ground=l.make("ann",81);CHECK(l.move("bob",ground,"gone").status==200&&l.s.find(ground)->where=="ground");
    CHECK(l.move("bob",ground,"gone").status==200&&l.s.find(ground)->where=="ground");
    cases::Store partial;partial.load(l.s.save());CHECK(partial.find(ground)->destroyed.count("bob")==1);
    CHECK(l.move("cee",ground,"gone").status==200&&l.s.find(ground)->where=="gone");
    auto own=l.make("ann",82);CHECK(l.move("ann",own,"gone").status==200&&l.s.find(own)->where=="gone");
    // Locker movement is deferred, including taking back from a locker.
    CHECK(l.move("ann",id,"store").status==400);
}
static void refusals(){
    Lab l;const auto id=l.make();CHECK(l.move("ann","missing","take").status==404);
    auto nofrom=Value::object();nofrom.set("op","take");nofrom.set("id",id);CHECK(l.say("ann",nofrom).status==409);
    l.places["bob"].x=11;CHECK(l.move("bob",id,"reserve").status==403&&l.move("bob",id,"take").status==403&&l.move("bob",id,"gone").status==403);
    l.places["bob"].x=1;l.places["bob"].area=2;CHECK(l.move("bob",id,"reserve").status==403&&l.move("bob",id,"take").status==403);
    CHECK(l.move("ann",id,"take").status==200);
    auto give=l.step(id,"give");give.set("to","bob");give.set("dest","porter");CHECK(l.say("ann",give).status==403);
    l.places["bob"].area=1;l.places["bob"].x=11;CHECK(l.say("ann",give).status==403);
    give.set("dest","cart");give.set("carrier","cart1");CHECK(l.say("ann",give).status==403);
    give.set("dest","vehicle");l.places["bob"].x=16;CHECK(l.say("ann",give).status==403);
    l.places["bob"].x=15;CHECK(l.say("ann",give).status==200);CHECK(l.move("bob",id,"take").status==200);
    auto bad=l.step(id,"put");bad.set("where","locker");bad.set("x",0);bad.set("y",0);bad.set("z",0);bad.set("area",1);CHECK(l.say("bob",bad).status==400);
    bad.set("where","vehicle");CHECK(l.say("bob",bad).status==400);bad.set("where","ground");bad.erase("x");CHECK(l.say("bob",bad).status==400);
    auto lost=l.step(id,"lose");lost.set("x",0);lost.set("y",0);lost.set("z",0);lost.set("area",1);lost.set("mission",-1);auto before=l.s.save().dump();CHECK(l.say("bob",lost).status==400&&l.s.save().dump()==before);
    give=l.step(id,"give");give.set("dest","porter");give.set("to","bob");CHECK(l.say("bob",give).status==400);give.set("to","unknown");CHECK(l.say("bob",give).status==403);give.set("to","ann");give.set("dest","boat");CHECK(l.say("bob",give).status==400);
    auto life=parse("{\"op\":\"life\",\"cases\":[{\"id\":\"missing\",\"life\":[1,2]}]}");CHECK(l.say("bob",life).status==404);life.set("cases",Value());CHECK(l.say("bob",life).status==400);
    for(auto key:{"ref","hash","item","life","x","area"}){auto d=makeBody(19);d.erase(key);CHECK(l.say("ann",d).status==400);}
    auto d=makeBody(20,"vehicle");CHECK(l.say("ann",d).status==400);d=makeBody(20);d.set("life",parse("[1]"));CHECK(l.say("ann",d).status==400);d=makeBody(20);d.set("hash",int64_t(0x100000000ll));CHECK(l.say("ann",d).status==400);
    CHECK(l.say("ann",parse("[]")).status==400&&l.say("ann",parse("{\"op\":\"hello\"}")).status==400);
}
static void leases(){
    Lab l;auto id=l.make();CHECK(l.move("ann",id,"reserve").status==200&&l.s.find(id)->until==1010);
    CHECK(l.feed().get("wait_ms").integer()==500);CHECK(l.move("bob",id,"reserve").status==403&&l.move("bob",id,"take").status==403);
    l.now=1009;CHECK(l.move("ann",id,"reserve").status==200&&l.s.find(id)->until==1019);
    l.now=1010;CHECK(l.move("bob",id,"take").status==403);l.now=1019;CHECK(l.move("bob",id,"take").status==200&&l.s.find(id)->lease.empty());
    auto race=l.step(id,"give");race.set("to","ann");race.set("dest","porter");CHECK(l.say("bob",race).status==200);
    CHECK(l.say("bob",race).status==409&&l.s.find(id)->holder=="ann");
}
static void release(){
    Lab l;auto id=l.make();CHECK(l.move("ann",id,"reserve").status==200);
    auto r=Value::object();r.set("op","release");r.set("id",id);
    CHECK(l.say("bob",r).status==200&&l.s.find(id)->lease=="ann");      // never another's lease
    CHECK(l.say("ann",r).status==200&&l.s.find(id)->lease.empty());     // his own goes
    CHECK(l.say("ann",r).status==200);                                   // none held: no error
    CHECK(l.move("bob",id,"take").status==200);
    r.set("id","c999");CHECK(l.say("ann",r).status==404);
}
static void absence(){
    Lab l;auto id=l.make("ann",1,"porter");CHECK(l.hello(id).get("do").string()=="keep");
    // An item without an id is his carried case of the same item; a second one, or another item, is new to the ledger.
    CHECK(l.hello().get("do").string()=="keep"&&l.hello().get("case").get("id").string()==id);
    {auto d=parse("{\"op\":\"hello\",\"held\":[{\"hash\":123,\"life\":[1,2]},{\"hash\":123,\"life\":[1,2]},{\"hash\":9,\"life\":[1,2]}]}");
     auto a=l.say("ann",d).body.get("answers").items();CHECK(a.size()==3&&a[0].get("do").string()=="keep"&&a[1].get("do").string()=="adopt"&&a[2].get("do").string()=="adopt");
     auto b=l.say("bob",parse("{\"op\":\"hello\",\"held\":[{\"hash\":123,\"life\":[1,2]}]}")).body.get("answers").items();CHECK(b[0].get("do").string()=="adopt");}
    l.now=1599;CHECK(l.hello(id).get("do").string()=="keep");l.now=2000;CHECK(l.feed().get("cases").items().size()==1&&l.s.find(id)->where=="porter");
    l.places["ann"]={3,4,5,2,1,2010,true};l.now=2010;l.feed();l.now=2609;l.feed();CHECK(l.s.find(id)->where=="porter");
    l.now=2610;l.feed();CHECK(l.s.find(id)->where=="ground"&&l.s.find(id)->holder.empty()&&l.s.find(id)->at.y==4&&l.s.find(id)->owner=="ann");
    // Back before anyone took it: his again, on his porter. Dropped again and taken by another: removed from his game.
    CHECK(l.hello(id).get("do").string()=="keep"&&l.s.find(id)->where=="porter"&&l.s.find(id)->holder=="ann");
    l.places["ann"].seen=2610;l.now=3300;l.feed();CHECK(l.s.find(id)->where=="ground"&&l.s.find(id)->dropped);
    l.places["bob"]={3,4,5,0,1,3300,true};
    CHECK(l.move("bob",id,"take").status==200);CHECK(l.hello(id).get("do").string()=="remove"&&l.hello().get("do").string()=="adopt");
    auto forever=l.make("ann",2,"porter");l.absent=0;l.now+=100000;l.feed();CHECK(l.s.find(forever)->where=="porter");
    CHECK(l.hello("unknown-tag").get("do").string()=="adopt");
    Lab unknown;auto noPlace=unknown.make("ann",1,"porter");unknown.places.clear();unknown.now+=600;unknown.feed();CHECK(unknown.s.find(noPlace)->where=="ground");
}
static void feedAndSave(){
    Lab l;l.absent=0;auto near=l.make(),far=l.make("bob",2,"ground",1501),other=l.make("bob",3,"ground",0,2),own=l.make("ann",4,"porter",9999,3);
    auto read=l.feed();CHECK(has(read.get("cases"),near)&&!has(read.get("cases"),far)&&!has(read.get("cases"),other)&&has(read.get("cases"),own));
    CHECK(has(l.feed("ann",0,1,0,0,2000).get("cases"),far));auto max=l.make("bob",5,"ground",3001);CHECK(!has(l.feed("ann",0,1,0,0,10000).get("cases"),max));
    CHECK(!has(l.feed("ann",0,1,0,20,10).get("cases"),near));
    auto v=l.feed().get("version").integer();CHECK(l.feed("ann",uint64_t(v)).get("cases").items().empty());
    CHECK(l.move("ann",near,"reserve").status==200);auto delta=l.feed("ann",uint64_t(v));CHECK(!delta.get("full").boolean()&&has(delta.get("cases"),near));
    cases::Store back;back.load(json::parse(l.s.save().dump()));CHECK(back.size()==l.s.size()&&back.find(near)->lease.empty()&&back.find(near)->until==0&&back.find(own)->life==l.s.find(own)->life);
    CHECK(back.save().dump()==l.s.save().dump());CHECK(l.feed("ann",l.s.version()+100).get("full").boolean());
    CHECK(back.say("ann",makeBody(),l.now).body.get("case").get("id").string()==near); // caller/ref survives restart
    const auto old=l.s.version();CHECK(l.move("ann",near,"gone").status==200);l.now+=600;l.feed();CHECK(!l.s.find(near)&&has(l.feed("ann",old).get("removed"),near));
    CHECK(l.say("ann",makeBody()).status==404&&l.hello(near).get("do").string()=="remove");
    back.load(l.s.save());CHECK(back.say("ann",makeBody(),l.now).status==404);auto fresh=back.say("ann",makeBody(70),l.now);CHECK(fresh.status==200&&fresh.body.get("case").get("id").string()!=near);
    auto invalid=l.s.save();invalid.set("counter",0);bool threw=false;try{back.load(invalid);}catch(const std::exception&){threw=true;}CHECK(threw);
    cases::Store empty;empty.load(Value());CHECK(empty.size()==0);
    // The feed removes a previously visible case that moved outside this reader's interest.
    auto start=l.s.version();auto move=l.step(own,"put");move.set("where","ground");move.set("x",9000);move.set("y",0);move.set("z",0);move.set("area",1);CHECK(l.say("ann",move).status==200);CHECK(has(l.feed("ann",start).get("removed"),own));
    auto vehicle=l.make("ann",71,"porter");move=l.step(vehicle,"put");move.set("where","vehicle");move.set("carrier","y1");move.set("x",0);move.set("y",0);move.set("z",0);move.set("area",1);CHECK(l.say("ann",move).status==200);
    CHECK(has(l.feed("ann",0,2,9000,9000,1).get("cases"),vehicle));
    move=l.step(vehicle,"take");CHECK(l.say("ann",move).status==200);move=l.step(vehicle,"put");move.set("where","cart");move.set("carrier","cart1");move.set("x",0);move.set("y",0);move.set("z",0);move.set("area",1);CHECK(l.say("ann",move).status==200);
    CHECK(!has(l.feed("ann",0,2,9000,9000,1).get("cases"),vehicle));
}
static void amounts(){
    Lab l;l.places.clear();
    auto d=makeBody(1,"porter");d.set("amount",125.5);
    auto made=l.say("ann",d);const auto id=made.body.get("case").get("id").string();
    CHECK(made.status==200&&l.s.find(id)->amount==125.5&&made.body.get("case").get("amount").real()==125.5);
    d.set("amount",1);CHECK(l.say("ann",d).body.get("case").get("amount").real()==125.5); // idempotent
    auto other=l.make("ann",2,"porter"),ground=l.make("ann",3);
    CHECK(l.s.find(other)->amount==0&&cases::Store::entry(*l.s.find(other)).get("amount").real(-1)==0);
    d=makeBody(4);d.set("amount",1000000);CHECK(l.say("ann",d).status==200&&l.s.find("c4")->amount==1e6);
    d=makeBody(5);d.set("amount",0);CHECK(l.say("ann",d).status==200&&l.s.find("c5")->amount==0);
    auto report=[&](double amount,double condition=12.5){auto v=parse(R"({"op":"life","cases":[]})");auto e=Value::object();e.set("id",id);
        auto life=Value::array();life.push(condition);life.push(77);e.set("life",life);e.set("amount",amount);auto list=Value::array();list.push(e);v.set("cases",list);return v;};
    auto update=report(100.25);
    CHECK(l.say("bob",update).status==403&&l.s.find(id)->amount==125.5);
    auto answer=l.say("ann",update);CHECK(answer.status==200&&l.s.find(id)->amount==100.25&&answer.body.get("cases").items()[0].get("amount").real()==100.25);
    auto version=l.s.version();l.now+=4;
    CHECK(l.say("ann",report(75,9)).status==200&&l.s.version()==version&&l.s.find(id)->amount==100.25&&l.s.find(id)->life[0]==12.5);
    ++l.now;CHECK(l.say("ann",report(75,9)).status==200&&l.s.find(id)->amount==75&&l.s.find(id)->life[0]==9);
    CHECK(l.feed("ann",version).get("cases").items()[0].get("amount").real()==75);
    l.now+=5;update=report(0,9);CHECK(l.say("ann",update).status==200&&l.s.find(id)->amount==0);
    l.now+=5;update=report(25.5,8);
    CHECK(l.say("ann",update).status==200);l.now+=5;
    // A condition-only report preserves the amount.
    auto e=update.get("cases").items()[0];e.erase("amount");e.set("life",parse("[7,77]"));auto list=Value::array();list.push(e);update.set("cases",list);
    CHECK(l.say("ann",update).status==200&&l.s.find(id)->amount==25.5&&l.s.find(id)->life[0]==7);
    // Invalid amounts never create a case, change a batch partially, or replace a loaded store.
    std::vector<Value> invalid{parse("-0.5"),parse("1000000.1"),parse("null"),parse("true"),parse("\"12\""),parse("[]"),
        Value(std::numeric_limits<double>::infinity()),Value(std::numeric_limits<double>::quiet_NaN())};
    for(const auto& bad:invalid){
        d=makeBody(6);d.set("amount",bad);auto before=l.s.save().dump();CHECK(l.say("ann",d).status==400&&l.s.save().dump()==before);
        update=report(2);e=update.get("cases").items()[0];e.set("id",other);e.set("amount",bad);list=update.get("cases");list.push(e);update.set("cases",list);
        l.now+=5;before=l.s.save().dump();CHECK(l.say("ann",update).status==400&&l.s.save().dump()==before);
        auto file=l.s.save();auto records=Value::array();for(auto record:file.get("records").items()){record.set("amount",bad);records.push(record);}file.set("records",records);
        bool threw=false;try{l.s.load(file);}catch(const std::exception&){threw=true;}CHECK(threw&&l.s.save().dump()==before);
    }
    update=report(10);e=update.get("cases").items()[0];e.set("id",ground);list=Value::array();list.push(e);update.set("cases",list);
    CHECK(l.say("ann",update).status==403&&l.s.find(ground)->amount==0);
    cases::Store back;auto saved=json::parse(l.s.save().dump());
    CHECK(saved.get("records").items()[0].get("amount").real(-1)==25.5);
    back.load(saved);CHECK(back.find(id)->amount==25.5&&back.find("c4")->amount==1e6);
    auto records=Value::array();for(auto record:saved.get("records").items()){record.erase("amount");records.push(record);}saved.set("records",records);
    back.load(saved);CHECK(back.find(id)->amount==0&&back.find("c4")->amount==0); // older files
}
static std::string base36(size_t n){std::string s;do{s="0123456789abcdefghijklmnopqrstuvwxyz"[n%36]+s;n/=36;}while(n);return "c"+s;}
static void caps(){
    Lab l;l.absent=0;for(int i=0;i<200;++i)l.make("ann",i);CHECK(l.say("ann",makeBody(200)).status==429);CHECK(l.say("ann",makeBody(0)).status==200);
    auto id="c1";CHECK(l.move("ann",id,"take").status==200&&l.move("ann",id,"deliver").status==200);CHECK(l.say("ann",makeBody(200)).status==200);
    // Construct a full world file to exercise the real world cap without quadratic test setup.
    Lab seed;seed.make();auto file=seed.s.save(),records=Value::array(),refs=Value::array();auto proto=file.get("records").items()[0];
    for(size_t i=0;i<cases::MaxCases;++i){auto c=proto;auto creator="p"+std::to_string(i/200);c.set("id",base36(i+1));c.set("creator",creator);c.set("owner",creator);c.set("ref",uint64_t(i));c.set("stamp",uint64_t(i+1));records.push(c);auto r=Value::object();r.set("caller",creator);r.set("ref",uint64_t(i));r.set("case",base36(i+1));refs.push(r);}
    file.set("records",records);file.set("refs",refs);file.set("counter",uint64_t(cases::MaxCases));file.set("version",uint64_t(cases::MaxCases));cases::Store full;full.load(file);
    CHECK(full.say("new",makeBody(),1000).status==429);
    auto page=full.read("new",0,1,0,0,1500,1000);CHECK(page.get("more").boolean()&&page.get("cases").items().size()==cases::PageMax);
    std::set<std::string> all;unsigned pages=0;uint64_t cursor=0;do{page=full.read("new",cursor,1,0,0,1500,1000);for(auto& c:page.get("cases").items())CHECK(all.insert(c.get("id").string()).second);cursor=uint64_t(page.get("version").integer());++pages;}while(page.get("more").boolean()&&pages<100);CHECK(all.size()==cases::MaxCases);
}
static void http(){
    unsigned n=0;World w([&]{return "token"+std::to_string(++n);});Front front(w,"secret");auto policy=presetPolicy("friends");w.setPolicy(policy);
    auto request=[&](const std::string& method,const std::string& path,const std::string& token,const std::string& body="",int64_t now=1000){Request r;r.method=method;r.target="/secret/coop/"+path;r.body=body;if(!token.empty())r.headers["x-coop-token"]=token;return front.handle(r,now);};
    auto ta=w.apiNoticeToken("ann",1000,"",1).get("token").string(),tb=w.apiNoticeToken("bob",1000,"",2).get("token").string();
    CHECK(request("POST","cases","",makeBody().dump()).status==403&&request("GET","cases?area=1&x=0&z=0","bad").status==403);
    CHECK(request("POST","cases",ta,"{").status==400&&request("GET","cases?x=0&z=0",ta).status==400);
    auto made=request("POST","cases",ta,makeBody().dump());CHECK(made.status==200);auto id=json::parse(made.body).get("case").get("id").string();
    auto take=parse("{\"op\":\"take\",\"from\":{\"where\":\"ground\",\"holder\":\"\"}}");take.set("id",id);CHECK(request("POST","cases",ta,take.dump()).status==403);
    w.noteTravel(1,1,{0,0,0},0,1000,1000);w.noteTravel(2,1,{2,0,0},0,1000,1000);CHECK(request("POST","cases",ta,take.dump()).status==200);
    CHECK(request("POST","cases",tb,take.dump()).status==409);auto read=request("GET","cases?since=0&area=1&x=0&z=0",ta);CHECK(read.status==200&&has(json::parse(read.body).get("cases"),id));
    auto snap=w.snapshot();World back;back.restore(snap);CHECK(back.snapshot().get("cases").get("records").items().size()==1);
    snap.erase("cases");auto p=snap.get("policy");p.erase("case_absent_seconds");snap.set("policy",p);back.restore(snap);CHECK(back.policy().caseAbsentSeconds==600&&back.snapshot().get("cases").get("records").items().empty());
    setPolicy(policy,"case_absent_seconds=12");w.setPolicy(policy);back.restore(w.snapshot());CHECK(back.policy().caseAbsentSeconds==12);
    bool invalid=false;try{setPolicy(policy,"case_absent_seconds=-1");}catch(const std::exception&){invalid=true;}CHECK(invalid);
    auto hello=parse("{\"op\":\"hello\",\"held\":[{\"hash\":123,\"life\":[1,2]}]}");auto e=hello.get("held").items()[0];e.set("id",id);auto held=Value::array();held.push(e);hello.set("held",held);
    auto after=request("POST","cases",ta,hello.dump(),1012);CHECK(after.status==200&&json::parse(after.body).get("answers").items()[0].get("do").string()=="keep"
        &&json::parse(after.body).get("answers").items()[0].get("case").get("where").string()=="porter");   // dropped by absence, nobody took it: his again
    policy.cargo="off";w.setPolicy(policy);CHECK(request("POST","cases",ta,makeBody(5).dump()).status==403&&request("GET","cases?area=1&x=0&z=0",ta).status==403);
    // Key identity derives the relay binding from the authenticated account, rather than a reported relay id.
    World keyed;auto keys=identity::makeKeys();auto keyToken=keyed.apiNoticeToken(identity::account(keys.pub),1000).get("token").string();auto kp=keyed.policy();kp.identity="keys";keyed.setPolicy(kp);
    auto k=keyed.casesSay(keyToken,makeBody().dump(),1000);CHECK(k.status==200);take.set("id",json::parse(k.body).get("case").get("id").string());
    keyed.noteTravel(identity::relayId(keys.pub),1,{0,0,0},0,1000,1000);CHECK(keyed.casesSay(keyToken,take.dump(),1000).status==200);
}
// A give names the receiver by his relay id when the giver's game knows no account (the games see each other by relay id).
static void giveByRelay(){
    unsigned n=0;World w([&]{return "token"+std::to_string(++n);});Front front(w,"secret");auto policy=presetPolicy("friends");w.setPolicy(policy);
    auto request=[&](const std::string& token,const std::string& body,int64_t now=1000){Request r;r.method="POST";r.target="/secret/coop/cases";r.body=body;r.headers["x-coop-token"]=token;return front.handle(r,now);};
    auto ta=w.apiNoticeToken("ann",1000,"",1).get("token").string(),tb=w.apiNoticeToken("bob",1000,"",2).get("token").string();
    w.noteTravel(1,1,{0,0,0},0,1000,1000);w.noteTravel(2,1,{2,0,0},0,1000,1000);
    auto made=request(ta,makeBody().dump());CHECK(made.status==200);auto id=json::parse(made.body).get("case").get("id").string();
    auto take=parse("{\"op\":\"take\",\"from\":{\"where\":\"ground\",\"holder\":\"\"}}");take.set("id",id);CHECK(request(ta,take.dump()).status==200);
    auto mine=json::parse(request(ta,take.dump()).body).get("case").get("holder").string();   // his account, from the 409's case
    auto give=parse("{\"op\":\"give\",\"dest\":\"porter\",\"to_relay\":\"0000000000000002\"}");give.set("id",id);
    auto from=Value::object();from.set("where","porter");from.set("holder",mine);give.set("from",from);
    auto unknown=give;unknown.set("to_relay","00000000000000ff");CHECK(request(ta,unknown.dump()).status==404);
    auto notHex=give;notHex.set("to_relay","bob");CHECK(request(ta,notHex.dump()).status==404);
    w.noteTravel(2,1,{30,0,0},0,1001,1001);CHECK(request(ta,give.dump(),1001).status==403);   // 30 m: refused, still his
    w.noteTravel(2,1,{2,0,0},0,1002,1002);
    auto done=request(ta,give.dump(),1002);CHECK(done.status==200);
    auto c=json::parse(done.body).get("case");CHECK(c.get("where").string()=="porter"&&c.get("holder").string()!=mine&&c.get("holder").string()==c.get("owner").string());
    CHECK(request(tb,give.dump(),1003).status==409);   // not his to give twice from the old holder
}
int main(){giveByRelay();moves();refusals();leases();release();absence();feedAndSave();amounts();caps();http();if(failures){std::fprintf(stderr,"%u cases oracle failures\n",failures);return 1;}std::puts("cases tests passed");return 0;}
