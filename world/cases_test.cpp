// Game-free ledger oracle: movements, refusals, leases, reconciliation, absence, feed, persistence, caps and HTTP.
#include "front.h"
#include "api.h"
#include <cstdio>
#include <limits>
#include <tuple>
#include "../common/test_support.h"
using namespace world;
using json::Value;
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
// ---- joiner cargo (docs/design/joiner-cargo.md) ----
struct Item {int hash=100;double life0=1,life1=2,amount=0;std::string tag,where="porter",carrier;bool gear=false;Item(int h=100):hash(h){}};
static Value joinHello(const std::vector<Item>& items,const std::string& origin="host-save",const std::string& gen="g1",const std::string& prefer="",const std::string& answer=""){
    auto d=Value::object();d.set("op","hello");auto held=Value::array();
    for(auto& i:items){auto e=Value::object();e.set("hash",i.hash);auto life=Value::array();life.push(i.life0);life.push(i.life1);e.set("life",life);
        if(i.amount)e.set("amount",i.amount);
        if(!i.tag.empty())e.set("tag",i.tag);
        if(i.where!="porter")e.set("where",i.where);
        if(!i.carrier.empty())e.set("carrier",i.carrier);
        if(i.gear)e.set("gear",true);
        held.push(e);}
    d.set("held",held);if(!origin.empty())d.set("origin",origin);if(!gen.empty())d.set("generation",gen);if(!prefer.empty())d.set("prefer",prefer);if(!answer.empty())d.set("answer",answer);return d;}
// The copies that lie in a save, each named as the case it was: still true, taken by somebody, over, forgotten, and none of this ledger's.
static void lyingCopies(){
    Lab l;l.s.book="b1";
    auto named=[&](const std::string& id,const char* book="b1",int hash=100,double x=5){auto e=Value::object();e.set("id",id);e.set("book",book);e.set("hash",hash);e.set("x",x);e.set("y",0);e.set("z",0);e.set("area",1);return e;};
    auto ask=[&](const char* who,const std::vector<Value>& list,const std::vector<Item>& held={}){auto d=joinHello(held,"","");auto a=Value::array();for(auto& e:list)a.push(e);d.set("lying",a);return l.say(who,d);};
    auto made=[&](int ref,const char* where="ground"){return l.make("ann",ref,where);};
    const auto lies=made(1),taken=made(2),used=made(3),his=made(4),back=made(5);const int hash=int(l.s.find(lies)->hash);
    CHECK(l.move("bob",taken,"take").status==200&&l.move("ann",used,"gone").status==200&&l.move("ann",his,"take").status==200&&l.move("ann",back,"take").status==200);
    const auto a=ask("ann",{named(lies,"b1",hash),named(taken,"b1",hash),named(used,"b1",hash),named(his,"b1",hash,7),named("c9","b1",hash),named(taken,"other",hash),named(taken,"b1",hash+1),named("u5.1","b1",hash)},{Item(hash)});
    CHECK(a.status==200&&a.body.get("book").string()=="b1");const auto& r=a.body.get("lying");CHECK(r.items().size()==8);if(r.items().size()!=8)return;
    auto what=[&](size_t i){return r.items()[i].get("do").string();};
    CHECK(what(0)=="keep"&&r.items()[0].get("case").get("id").string()==lies&&what(1)=="remove"&&what(2)=="remove");
    CHECK(what(3)=="keep"&&l.s.find(his)->where=="ground"&&l.s.find(his)->at.x==7&&l.s.find(his)->holder.empty());      // picked up since that save: it lies there again
    CHECK(a.body.get("answers").items().size()==1&&a.body.get("answers").items()[0].get("case").get("id").string()==back);   // ... and the one on his back is the other one
    CHECK(what(4)=="keep"&&what(5)=="keep"&&what(6)=="keep"&&what(7)=="keep"&&!r.items()[5].has("case"));              // never given; of another world; another thing; an order's
    for(int i=0;i<100;++i){l.now+=1000;l.feed();}CHECK(!l.s.find(used));CHECK(ask("ann",{named(used,"b1",hash)}).body.get("lying").items()[0].get("do").string()=="remove");
    l.s.book.clear();CHECK(!ask("ann",{named(taken,"b1",hash)}).body.has("book"));CHECK(ask("ann",{named(taken,"",hash)}).body.get("lying").items()[0].get("do").string()=="keep");
    auto bad=named(lies);bad.erase("area");CHECK(ask("ann",{bad}).status==400&&ask("ann",std::vector<Value>(201,named(lies))).status==400);
}
// What he carries in a save older than what has happened since: each item named as the case it was when that save was written.
static void carriedInSave(){
    Lab l;l.s.book="b1";std::vector<std::string> asked;std::set<std::string> had;l.s.returned=[&](const std::string& me,const std::string& id){CHECK(me=="ann");asked.push_back(id);return !had.count(id);};
    const int hash=int(l.s.find(l.make("ann",90,"ground"))->hash);   // one that lies there all the time, of the same kind
    auto item=[&](const std::string& was,bool ended=false,const char* book="b1",int h=0){auto e=Value::object();e.set("hash",h?h:hash);auto life=Value::array();life.push(1);life.push(2);e.set("life",life);e.set("was",was);e.set("book",book);if(ended)e.set("ended",true);return e;};
    auto ask=[&](const std::vector<Value>& items){auto d=joinHello({},"","");auto h=Value::array();for(auto& e:items)h.push(e);
        d.set("held",h);const auto a=l.say("ann",d);std::string out;CHECK(a.status==200);
        for(auto& e:a.body.get("answers").items())out+=(out.empty()?"":" ")+e.get("do").string()+(e.has("case")?":"+e.get("case").get("id").string():"");
        return out;};
    auto carried=[&](int ref){return l.make("ann",ref,"porter");};
    const auto his=carried(1),given=carried(2),used=carried(3),usedByBob=carried(4),down=carried(5),other=carried(6);
    auto putDown=[&](const std::string& id){auto p=l.step(id,"put");p.set("where","ground");p.set("x",0);p.set("y",0);p.set("z",0);p.set("area",1);return l.say("ann",p);};
    auto toBob=[&](const std::string& id){CHECK(putDown(id).status==200&&l.move("bob",id,"take").status==200);};
    toBob(given);toBob(usedByBob);CHECK(l.move("bob",usedByBob,"gone").status==200&&l.move("ann",used,"gone").status==200&&putDown(down).status==200);
    // His still; another's; what he used up himself is his again as after any load; what the other used up is not; what he set down lies there.
    CHECK(ask({item(his),item(given),item(used,true),item(usedByBob),item(down)})=="keep:"+his+" remove:"+given+" adopt remove:"+usedByBob+" remove:"+down);
    CHECK(asked==std::vector<std::string>{used});CHECK(l.s.find(down)->where=="ground");
    // Named first: the item that says which one it is gets that one, whatever stands before it.
    CHECK(ask({item("",false,""),item(other),item(his)})=="adopt keep:"+other+" keep:"+his);
    // One case is one thing, however often the save has it.
    CHECK(ask({item(his),item(his)})=="keep:"+his+" remove:"+his);
    // Given back to him since: what his old save has goes, or he would have it twice.
    had.insert(used);CHECK(ask({item(used,true)})=="remove");had.clear();
    // He says it ended, and it did not: what the ledger has counts.
    CHECK(ask({item(given,true)})=="remove:"+given);
    // Of another world, of no world, another thing, never given, an order's: matched by its kind as ever, or his own.
    CHECK(ask({item(given,false,"b2",hash+1)})=="adopt"&&ask({item(given,false,"")})=="keep:"+his&&ask({item(given,false,"b1",hash+1)})=="adopt"&&ask({item("c9zz",false,"b1",hash+1)})=="adopt"&&ask({item("u5.1",false,"b1",hash+1)})=="adopt");
    // Forgotten by the ledger, some minutes after its end.
    for(int i=0;i<100;++i){l.now+=1000;l.places["ann"].seen=l.places["bob"].seen=l.now;l.feed();}
    CHECK(!l.s.find(usedByBob)&&!l.s.find(used));asked.clear();
    CHECK(ask({item(usedByBob),item(used,true)})=="remove adopt"&&asked==std::vector<std::string>{used});
    // A case with him that he used up and one that lies in the save he plays on from: the same rule.
    auto lying=[&](const std::string& id,bool ended){auto d=joinHello({},"","");auto e=item(id,ended);e.set("id",id);e.set("x",5);e.set("y",0);e.set("z",0);e.set("area",1);auto a=Value::array();a.push(e);d.set("lying",a);return l.say("ann",d).body.get("lying").items()[0].get("do").string();};
    CHECK(lying(used,true)=="keep"&&lying(used,false)=="remove");had.insert(used);CHECK(lying(used,true)=="remove");
    auto bad=item(his);bad.set("was",5);auto d=joinHello({},"","");auto h=Value::array();h.push(bad);d.set("held",h);CHECK(l.say("ann",d).status==400);
}
static std::vector<Item> hostCopy(){return {Item(100),Item(101),Item(102)};}
static void firstHello(){
    Lab l;
    // Only an explicit host-save origin with a generation, not seen for this account before, is a first hello.
    auto a=l.say("bob",joinHello(hostCopy(),"",""));CHECK(a.status==200&&!a.body.get("first").boolean()&&l.s.firstsSize()==0);
    a=l.say("bob",joinHello(hostCopy(),"",   "g1"));CHECK(!a.body.get("first").boolean()&&l.s.firstsSize()==0);   // a generation alone is not an origin
    a=l.say("bob",joinHello(hostCopy(),"other","g1"));CHECK(!a.body.get("first").boolean()&&l.s.firstsSize()==0);
    a=l.say("bob",joinHello(hostCopy(),"host-save",""));CHECK(!a.body.get("first").boolean());
    a=l.say("bob",joinHello(hostCopy(),"host-save","bad gen!"));CHECK(!a.body.get("first").boolean()&&l.s.firstsSize()==0);
    a=l.say("bob",joinHello(hostCopy()));CHECK(a.body.get("first").boolean()&&l.s.firstSeen("bob","g1"));
    a=l.say("bob",joinHello(hostCopy()));CHECK(!a.body.get("first").boolean());                    // repeated: never again
    a=l.say("ann",joinHello(hostCopy()));CHECK(a.body.get("first").boolean());                     // another account, same generation
    a=l.say("bob",joinHello(hostCopy(),"host-save","g2"));CHECK(a.body.get("first").boolean());    // another generation (a newer host save taken)
    a=l.say("bob",joinHello(hostCopy(),""));CHECK(!a.body.get("first").boolean());
    // The marker is saved and survives a restart; a bad file is refused.
    cases::Store back;back.load(json::parse(l.s.save().dump()));CHECK(back.firstSeen("bob","g1")&&back.firstSeen("bob","g2")&&back.firstSeen("ann","g1")&&back.firstsSize()==3);
    CHECK(!back.say("bob",joinHello(hostCopy()),2000).body.get("first").boolean());
    auto bad=l.s.save();auto firsts=Value::array();auto e=Value::object();e.set("account","bob");e.set("generation","");e.set("at",1);e.set("state","seen");firsts.push(e);bad.set("firsts",firsts);
    bool threw=false;try{back.load(bad);}catch(const std::exception&){threw=true;}CHECK(threw);
}
static std::vector<std::string> doOf(const cases::Answer& a){std::vector<std::string> out;for(auto& x:a.body.get("answers").items())out.push_back(x.get("do").string());return out;}
static cases::Store::Joiner rule(const std::string& mode,const std::string& fallback="host",const std::string& gear="keep",int64_t timeout=120){cases::Store::Joiner j;j.mode=mode;j.fallback=fallback;j.gear=gear;j.timeout=timeout;return j;}
// The host's cargo copy in a joiner's game: two crates (one with an amount), a weapon (gear), an order's unit.
static std::vector<Item> copyWithGear(){Item crate(100);crate.life0=0.75;crate.life1=0.5;crate.amount=3;Item gear(101);gear.gear=true;Item unit(102);unit.tag="u7.1";Item shelf(103);shelf.where="shelf";shelf.carrier="locker";return {crate,gear,unit,shelf};}
static void joinerAside(){
    using V=std::vector<std::string>;
    // order: the untagged items go to the stash with their condition and amount; gear and units stay.
    {Lab l;l.s.joiner(rule("order"));auto a=l.say("bob",joinHello(copyWithGear()));
     CHECK(a.status==200&&doOf(a)==V({"aside","adopt","adopt","aside"})&&a.body.get("first").boolean()&&a.body.get("aside").integer()==2);
     auto* st=l.s.stashOf("bob");CHECK(st&&st->size()==1&&(*st)[0].items.size()==2&&!(*st)[0].confirmed&&l.s.stashedItems("bob")==2);
     if(st){auto& x=(*st)[0].items[0];CHECK(x.hash==100&&x.life[0]==0.75&&x.life[1]==0.5&&x.amount==3&&x.where=="porter");auto& y=(*st)[0].items[1];CHECK(y.hash==103&&y.where=="shelf"&&y.carrier=="locker");}
     // Without origin, or with a repeat for the same host save: nothing, and no new stash.
     auto none=l.say("bob",joinHello(copyWithGear(),""));CHECK(none.status==200&&doOf(none)==V({"adopt","adopt","adopt","adopt"})&&l.s.stashedItems("bob")==2);
     Lab m;m.s.joiner(rule("order"));auto n=m.say("bob",joinHello(copyWithGear(),"",""));CHECK(doOf(n)==V({"adopt","adopt","adopt","adopt"})&&m.s.stashedItems("bob")==0);
     auto again=l.say("bob",joinHello(copyWithGear()));CHECK(doOf(again)==V({"aside","adopt","adopt","aside"})&&l.s.stashedItems("bob")==2&&l.s.stashOf("bob")->size()==1);   // the answer may have been lost: offered again, not stashed again
     // Not confirmed: nothing to give back yet. The game confirms after deleting; then the items come back as they were.
     auto early=l.say("bob",parse("{\"op\":\"restore\"}"));CHECK(early.body.get("restored").integer()==0&&early.body.get("waiting").integer()==2&&l.s.stashedItems("bob")==2);
     CHECK(l.say("bob",parse("{\"op\":\"confirm\",\"batch\":\"nope\"}")).status==404&&l.say("ann",parse("{\"op\":\"confirm\",\"batch\":\"s1\"}")).status==404);
     CHECK(l.say("bob",parse("{\"op\":\"confirm\",\"batch\":\"s1\"}")).status==200);
     auto other=l.say("bob",joinHello({Item(555)}));CHECK(doOf(other)==V({"adopt"}));   // an item the first hello did not name is never put aside by a repeat
     cases::Store back;back.load(json::parse(l.s.save().dump()));CHECK(back.stashedItems("bob")==2&&back.save().dump()==l.s.save().dump()&&back.stashOf("bob")->at(0).confirmed);   // survives a restart
     auto gone=l.say("bob",joinHello({Item(555)}));CHECK(doOf(gone)==V({"adopt"}));
     auto r=l.say("bob",parse("{\"op\":\"restore\"}"));CHECK(r.status==200&&r.body.get("restored").integer()==2&&r.body.get("remaining").integer()==0&&l.s.stashedItems("bob")==0);
     auto list=r.body.get("cases").items();CHECK(list.size()==2&&list[0].get("hash").integer()==100&&list[0].get("amount").real()==3&&list[0].get("life").items()[0].real()==0.75&&list[0].get("where").string()=="porter"&&list[0].get("holder").string()=="bob");
     if(list.size()==2){auto c=l.s.find(list[0].get("id").string());CHECK(c&&c->holder=="bob"&&c->where=="porter"&&c->life[1]==0.5&&c->amount==3);}   // the check above failed when the list is short
     auto twice=l.say("bob",parse("{\"op\":\"restore\"}"));CHECK(twice.body.get("restored").integer()==0&&l.s.size()==2);   // never more than was put aside
     CHECK(l.say("ann",parse("{\"op\":\"restore\"}")).body.get("restored").integer()==0);
     auto after=l.say("bob",joinHello(copyWithGear()));CHECK(doOf(after)==V({"keep","adopt","adopt","adopt"})&&l.s.stashedItems("bob")==0);}   // the same host save never again (the restored crate is theirs now: kept)
    // gear: kept by default, put aside when the rule says so.
    {Lab l;l.s.joiner(rule("order","host","aside"));auto a=l.say("bob",joinHello(copyWithGear()));CHECK(doOf(a)==V({"aside","aside","adopt","aside"}));}
    // host: today's behaviour, and the marker is still written.
    {Lab l;l.s.joiner(rule("host"));auto a=l.say("bob",joinHello(copyWithGear()));CHECK(doOf(a)==V({"adopt","adopt","adopt","adopt"})&&l.s.stashedItems("bob")==0&&l.s.firstSeen("bob","g1"));}
    // merge: only the items that match a case the ledger holds for another player (by item and condition) go.
    {Lab l;l.s.joiner(rule("merge"));
     auto id=l.make("ann",1,"porter");auto c=l.s.find(id);CHECK(c&&c->hash==123);
     Item match(123);match.life0=12.5;match.life1=77;Item wrongLife(123);wrongLife.life0=1;Item other(9);
     auto a=l.say("bob",joinHello({match,wrongLife,other}));CHECK(doOf(a)==V({"aside","adopt","adopt"})&&l.s.stashedItems("bob")==1);
     Lab m;m.s.joiner(rule("merge"));m.make("ann",1,"porter");Item two(123);two.life0=12.5;two.life1=77;auto b=m.say("bob",joinHello({two,two}));CHECK(doOf(b)==V({"aside","adopt"}));   // one ledger case matches one item
     Lab k;k.s.joiner(rule("merge"));k.make("bob",1,"porter");auto own=k.say("bob",joinHello({two}));CHECK(doOf(own)==V({"keep"}));}   // their own case is kept, never put aside
    // A full stash puts nothing aside (the host copy stays).
    {Lab l;l.s.joiner(rule("order"));for(size_t i=0;i<cases::StashBatchesMax;++i)l.say("bob",joinHello({Item(100)},"host-save","f"+std::to_string(i)));
     auto a=l.say("bob",joinHello({Item(100)},"host-save","last"));CHECK(doOf(a)==V({"adopt"})&&l.s.stashOf("bob")->size()==cases::StashBatchesMax);}
}
static void joinerAsk(){
    using V=std::vector<std::string>;
    auto items=[]{return std::vector<Item>{Item(100),Item(101),[]{Item g(102);g.gear=true;return g;}()};};
    auto asked=[&](const cases::Answer& a){return a.body.has("question");};
    {Lab l;l.s.joiner(rule("ask"));
     auto a=l.say("bob",joinHello(items()));CHECK(doOf(a)==V({"adopt","adopt","adopt"})&&asked(a)&&a.body.get("question").get("have").integer()==3&&a.body.get("question").get("order").integer()==2&&a.body.get("question").get("merge").integer()==0&&a.body.get("question").get("seconds").integer()==120);
     CHECK(l.s.stashedItems("bob")==0);
     l.now+=20;auto reload=l.say("bob",joinHello(items()));CHECK(doOf(reload)==V({"adopt","adopt","adopt"})&&asked(reload)&&reload.body.get("question").get("seconds").integer()==100&&l.s.stashedItems("bob")==0);   // a reload asks again and repeats nothing
     auto ans=l.say("bob",joinHello(items(),"host-save","g1","","order"));CHECK(doOf(ans)==V({"aside","aside","adopt"})&&!asked(ans)&&l.s.stashedItems("bob")==2);
     auto late=l.say("bob",joinHello(items(),"host-save","g1","","host"));CHECK(!asked(late)&&late.body.get("decided").string()=="order"&&doOf(late)==V({"aside","aside","adopt"})&&l.s.stashedItems("bob")==2&&l.s.stashOf("bob")->at(0).items.size()==2);}   // two games of one account: the first answer wins, the other game puts the same copy aside (against the same stash)
    {Lab l;l.s.joiner(rule("ask"));l.say("bob",joinHello(items()));auto a=l.say("bob",joinHello(items(),"host-save","g1","","host"));CHECK(doOf(a)==V({"adopt","adopt","adopt"})&&!asked(a)&&l.s.stashedItems("bob")==0);   // keep it
     auto again=l.say("bob",joinHello(items(),"host-save","g1","","order"));CHECK(doOf(again)==V({"adopt","adopt","adopt"})&&again.body.get("decided").string()=="host"&&l.s.stashedItems("bob")==0);}
    {Lab l;l.s.joiner(rule("ask"));Item a(100);l.make("ann",1,"porter");Item match(123);match.life0=12.5;match.life1=77;l.say("bob",joinHello({match,a}));
     auto ans=l.say("bob",joinHello({match,a},"host-save","g1","","merge"));CHECK(doOf(ans)==V({"aside","adopt"}));}
    // The player's standing answer is used without a question; a nonsense one asks.
    {Lab l;l.s.joiner(rule("ask"));auto a=l.say("bob",joinHello(items(),"host-save","g1","order"));CHECK(!asked(a)&&doOf(a)==V({"aside","aside","adopt"}));
     auto b=l.say("ann",joinHello(items(),"host-save","g1","host"));CHECK(!asked(b)&&doOf(b)==V({"adopt","adopt","adopt"}));
     auto c=l.say("cee",joinHello(items(),"host-save","g1","bogus"));CHECK(asked(c));
     Lab f;f.s.joiner(rule("order"));auto d=f.say("bob",joinHello(items(),"host-save","g1","host"));CHECK(doOf(d)==V({"aside","aside","adopt"}));}   // the server's rule decides when it is not `ask`
    // No answer in time: the fallback. host keeps everything; order puts aside by the rule.
    {Lab l;l.s.joiner(rule("ask","host","keep",30));l.say("bob",joinHello(items()));l.now+=29;CHECK(asked(l.say("bob",joinHello(items()))));
     l.now+=1;auto a=l.say("bob",joinHello(items()));CHECK(!asked(a)&&doOf(a)==V({"adopt","adopt","adopt"})&&l.s.stashedItems("bob")==0);
     auto after=l.say("bob",joinHello(items(),"host-save","g1","","order"));CHECK(!asked(after)&&after.body.get("decided").string()=="timeout"&&l.s.stashedItems("bob")==0);}
    {Lab l;l.s.joiner(rule("ask","order","keep",30));l.say("bob",joinHello(items()));auto a=l.say("bob",joinHello(items(),"host-save","g1","","timeout"));CHECK(doOf(a)==V({"aside","aside","adopt"})&&l.s.stashedItems("bob")==2);}
    {Lab l;l.s.joiner(rule("ask","host"));l.say("bob",joinHello(items()));auto a=l.say("bob",joinHello(items(),"host-save","g1","","timeout"));CHECK(doOf(a)==V({"adopt","adopt","adopt"})&&l.s.stashedItems("bob")==0);}
    // Nothing to put aside (only gear and units are held): nothing is asked.
    {Lab l;l.s.joiner(rule("ask"));Item g(102);g.gear=true;Item u(103);u.tag="u7.1";auto a=l.say("bob",joinHello({g,u}));CHECK(!asked(a)&&l.s.firstSeen("bob","g1"));}
    // The pending question survives a server restart.
    {Lab l;l.s.joiner(rule("ask"));l.say("bob",joinHello(items()));cases::Store back;back.load(json::parse(l.s.save().dump()));back.joiner(rule("ask"));
     auto a=back.say("bob",joinHello(items()),l.now+1);CHECK(asked(a)&&back.stashedItems("bob")==0);}
}
// ---- his own things after he went on from somebody else's save (docs/design/group-story-save.md) ----
struct Mine {Item item;int slot=0;std::string id{};};
static Value ownHello(const std::vector<Item>& held,const std::vector<Mine>& mine,const std::string& batch="b1",const std::string& choice="own",bool fresh=true,const std::vector<std::string>& undo={}){
    auto d=joinHello(held,"","");auto own=Value::object();
    if(!undo.empty()){auto u=Value::array();for(auto& x:undo)u.push(x);own.set("undo",u);}
    if(!batch.empty()){auto t=Value::object(),items=Value::array();t.set("batch",batch);t.set("choice",choice);t.set("fresh",fresh);
        for(auto& m:mine){auto e=joinHello({m.item}).get("held").items()[0];if(m.slot)e.set("slot",m.slot);if(!m.id.empty())e.set("id",m.id);items.push(e);}
        t.set("items",items);own.set("take",t);}
    d.set("own",own);return d;}
static Item thing(int hash,double wear=1,double amount=0,const std::string& where="porter",const std::string& carrier=""){Item i(hash);i.life0=wear;i.amount=amount;i.where=where;i.carrier=carrier;return i;}
static bool worn(const Value& answers,size_t n,double wear){const auto list=answers.items();if(n>=list.size()||!list[n].has("life"))return false;const auto life=list[n].get("life").items();return !life.empty()&&life[0].real()==wear;}
static size_t alive(const cases::Store& s,const std::string& me){size_t n=0;const auto saved=s.save();for(auto& c:saved.get("records").items())n+=c.get("holder").string()==me;return n;}
static void ownThings(){
    using V=std::vector<std::string>;
    // The other save's things: crate 100 as his, boots 101 less worn than his, a gun 200 and a stored crate 201 he never had.
    const auto copy=[]{auto gun=thing(200);gun.gear=true;return std::vector<Item>{thing(100),thing(101,0.9),gun,thing(201,1,0,"shelf","term-201-19")};};
    const auto mine=[]{return std::vector<Mine>{{thing(100)},{thing(101,0.4),14},{thing(104,0.5,5),15},{thing(105,1,2,"shelf","term-205-19")},{thing(106,1,0,"vehicle","77")}};};
    const auto state=[](const cases::Answer& a){return a.body.get("own").get("state").string();};
    {Lab l;l.s.joiner(rule("ask"));auto a=l.say("bob",ownHello(copy(),mine()));
     CHECK(a.status==200&&doOf(a)==V({"adopt","adopt","aside","aside"}));
     auto& own=a.body.get("own");CHECK(state(a)=="done"&&own.get("kept").integer()==2&&own.get("given").integer()==2&&own.get("waiting").integer()==1);
     auto& answers=a.body.get("answers").items();CHECK(!answers[0].has("life")&&worn(a.body.get("answers"),1,0.4));   // the boots become as worn as his
     auto& given=own.get("cases").items();CHECK(given.size()==2);
     if(given.size()==2){auto c=given[0].get("case");CHECK(c.get("hash").integer()==104&&c.get("where").string()=="porter"&&c.get("holder").string()=="bob"&&c.get("amount").real()==5&&c.get("life").items()[0].real()==0.5&&given[0].get("slot").integer()==15);
         c=given[1].get("case");CHECK(c.get("hash").integer()==105&&c.get("where").string()=="shelf"&&c.get("carrier").string()=="term-205-19"&&!given[1].has("slot"));}
     CHECK(l.s.stashedItems("bob")==3&&alive(l.s,"bob")==2);
     // The answer was lost: the same hello offers the same put-aside and gives nothing a second time, also after a restart of the server.
     cases::Store again;again.load(json::parse(l.s.save().dump()));l.s=again;
     auto b=l.say("bob",ownHello(copy(),mine()));CHECK(doOf(b)==V({"adopt","adopt","aside","aside"})&&state(b)=="known"&&b.body.get("batch").string()==a.body.get("batch").string()&&alive(l.s,"bob")==2&&l.s.stashedItems("bob")==3);
     // The game ended before it saved: what it deleted is in the save again and goes again, though the server has been told; played on, nothing goes.
     auto done=Value::object();done.set("op","confirm");done.set("batch",a.body.get("batch"));CHECK(l.say("bob",done).status==200);
     b=l.say("bob",ownHello(copy(),mine()));CHECK(doOf(b)==V({"adopt","adopt","aside","aside"})&&worn(b.body.get("answers"),1,0.4)&&l.s.stashedItems("bob")==3&&alive(l.s,"bob")==2);
     b=l.say("bob",ownHello(copy(),mine(),"b1","own",false));CHECK(doOf(b)==V({"adopt","adopt","adopt","adopt"})&&l.s.stashedItems("bob")==3);
     // It was carried out: his things are his cases, found again by their item and place.
     std::vector<Item> after{thing(100),thing(101,0.4),thing(104,0.5,5),thing(105,1,2,"shelf","term-205-19")};
     auto c=l.say("bob",ownHello(after,mine()));CHECK(doOf(c)==V({"adopt","adopt","keep","keep"})&&alive(l.s,"bob")==2);
     // Everything that waits can be fetched, once.
     auto r=Value::object();r.set("op","restore");auto f=l.say("bob",r);CHECK(f.body.get("restored").integer()==3&&l.s.stashedItems("bob")==0&&l.say("bob",r).body.get("restored").integer()==0);
     CHECK(doOf(l.say("bob",ownHello(copy(),mine())))==V({"adopt","adopt","keep","keep"})&&l.s.stashedItems("bob")==0);   // the fetched gun and crate are his cases now, the crate in the locker it lay in
     // The next start from another save is a batch of its own; another player's batch of the same name too.
     CHECK(state(l.say("bob",ownHello({},{{thing(110)}},"b2")))=="done"&&state(l.say("ann",ownHello({},{{thing(110)}},"b1")))=="done");}
    // Undo: the save of before is back with those things in it, so what was made for him ends and nothing waits; the batch is never carried out after it.
    {Lab l;auto a=l.say("bob",ownHello(copy(),mine()));std::string locker;for(auto& g:a.body.get("own").get("cases").items())if(g.get("case").get("hash").integer()==105)locker=g.get("case").get("id").string();
     std::vector<Item> before;for(auto& m:mine())before.push_back(m.item);
     auto u=l.say("bob",ownHello(before,{},"","own",true,{"b1"}));CHECK(u.status==200&&state(u)=="undone"&&doOf(u)==V({"adopt","adopt","adopt","adopt","adopt"})&&alive(l.s,"bob")==0&&l.s.stashedItems("bob")==0);
     CHECK(l.s.find(locker)&&l.s.find(locker)->where=="gone");
     // Which cases are over is said, also to a game that asks again because the answer was lost: it may have read them a moment before.
     std::set<std::string> over,made;for(auto& g:a.body.get("own").get("cases").items())made.insert(g.get("case").get("id").string());
     const auto e=l.say("bob",ownHello(before,{},"","own",true,{"b1"})).body.get("own").get("ended").items();for(auto& x:e)over.insert(x.string());CHECK(made.size()==2&&over==made);
     CHECK(state(l.say("bob",ownHello(copy(),mine())))=="known"&&alive(l.s,"bob")==0&&l.s.stashedItems("bob")==0);
     // Undone and taken again in one start.
     auto t=l.say("bob",ownHello(copy(),mine(),"b3","own",true,{"b1"}));CHECK(state(t)=="done"&&alive(l.s,"bob")==2);}
    // The save as it was taken once more: where on his body each thing goes is said again, for what is still his to carry.
    const auto places=[](const cases::Answer& a){std::map<std::string,int64_t> out;const auto p=a.body.get("own").get("places");for(auto& x:p.items())out[x.get("id").string()]=x.get("slot").integer();return out;};
    const auto worn=[](const cases::Answer& a){const auto all=a.body.get("answers").items();const auto life=all.empty()?std::vector<Value>{}:all[0].get("life").items();return life.empty()?-1.0:life[0].real();};
    {Lab l;Mine boots{thing(110)},gun{thing(111)};boots.slot=15;gun.slot=2;const std::vector<Mine> all{boots,gun,{thing(112)}};
     const auto first=l.say("bob",ownHello({},all)).body.get("own").get("cases").items();CHECK(first.size()==3);if(first.size()!=3)return;
     std::vector<std::string> ids;for(auto& g:first)ids.push_back(g.get("case").get("id").string());
     auto a=l.say("bob",ownHello({},all));CHECK(state(a)=="known"&&places(a)==(std::map<std::string,int64_t>{{ids[0],15},{ids[1],2}}));
     // By the next take they are cases of the ledger: nothing is made or put aside twice, and their places are said. One that is over, or a friend's now, is not his.
     std::vector<Mine> later=all;for(size_t i=0;i<3;++i)later[i].id=ids[i];
     a=l.say("bob",ownHello({thing(110,0.3),thing(200)},later,"b2"));auto own=a.body.get("own");
     CHECK(state(a)=="done"&&doOf(a)==V({"keep","aside"})&&worn(a)==1&&own.get("given").integer()==0&&own.get("kept").integer()==3&&places(a)==(std::map<std::string,int64_t>{{ids[0],15},{ids[1],2}})&&alive(l.s,"bob")==3);
     CHECK(l.move("bob",ids[0],"gone").status==200);
     a=l.say("bob",ownHello({},later,"b3"));CHECK(places(a)==(std::map<std::string,int64_t>{{ids[1],2}})&&a.body.get("own").get("kept").integer()==2&&alive(l.s,"bob")==2);
     // A name this server never gave (his save is from another one): a thing like any other. World cargo is never made for him.
     later={boots,gun};later[0].id="czzz";later[1].id="g77.0";a=l.say("bob",ownHello({},later,"b4"));CHECK(a.body.get("own").get("given").integer()==1&&alive(l.s,"bob")==3);}
    {Lab l;l.say("bob",ownHello({},{},"","own",true,{"b1"}));CHECK(state(l.say("bob",ownHello(copy(),mine())))=="known"&&alive(l.s,"bob")==0);}   // undone before the game ever started from it
    // What he gave to a friend stays theirs.
    {Lab l;auto a=l.say("bob",ownHello({},{{thing(104)}}));const auto id=a.body.get("own").get("cases").items()[0].get("case").get("id").string();
     auto g=l.step(id,"give");g.set("to","ann");g.set("dest","porter");CHECK(l.say("bob",g).status==200);
     l.say("bob",ownHello({thing(104)},{},"","own",true,{"b1"}));CHECK(l.s.find(id)&&l.s.find(id)->holder=="ann");}
    // A case he had taken off his truck since: the save of before has it on the truck again, and it is that one, not a second.
    {Lab l;const auto id=l.make("bob",7,"porter");auto held=thing(123,12.5,0,"vehicle","42");auto a=l.say("bob",ownHello({held},{},"","own",true,{"b1"}));
     CHECK(doOf(a)==V({"keep"})&&l.s.find(id)->where=="vehicle"&&l.s.find(id)->carrier=="42"&&l.s.find(id)->holder=="bob");
     Lab m;m.make("bob",7,"porter");CHECK(doOf(m.say("bob",joinHello({held},"","")))==V({"adopt"}));}   // without an undo it may be another one
    // Played on before the server heard of it: what the save has may be his own by now, so nothing is put aside, and he gets what is missing.
    {Lab l;auto a=l.say("bob",ownHello(copy(),mine(),"b1","own",false));CHECK(doOf(a)==V({"adopt","adopt","adopt","adopt"})&&a.body.get("own").get("given").integer()==2&&!a.body.get("answers").items()[1].has("life")&&!a.body.has("batch"));}
    {Lab l;auto a=l.say("bob",ownHello(copy(),mine(),"b1","both"));CHECK(doOf(a)==V({"adopt","adopt","adopt","adopt"})&&a.body.get("own").get("given").integer()==2&&l.s.stashedItems("bob")==1);}
    {Lab l;auto a=l.say("bob",ownHello(copy(),mine(),"b1","save"));CHECK(doOf(a)==V({"adopt","adopt","adopt","adopt"})&&a.body.get("own").get("given").integer()==0&&a.body.get("own").get("waiting").integer()==3&&l.s.stashedItems("bob")==3&&alive(l.s,"bob")==0);
     // Asked for later, also after the server started anew: into the locker it lay in, to its place on his body, and what was on a vehicle to him.
     cases::Store again;again.load(json::parse(l.s.save().dump()));l.s=again;
     auto r=Value::object();r.set("op","restore");a=l.say("bob",r);CHECK(a.body.get("restored").integer()==3&&a.body.get("stored").integer()==1);
     std::map<int64_t,std::string> at;const auto back=a.body.get("cases"),slots=a.body.get("places");std::map<std::string,int64_t> on;for(auto& p:slots.items())on[p.get("id").string()]=p.get("slot").integer();
     for(auto& c:back.items())at[c.get("hash").integer()]=c.get("where").string()+"/"+(c.has("carrier")?c.get("carrier").string():"")+"/"+std::to_string(on[c.get("id").string()]);
     CHECK(at==(std::map<int64_t,std::string>{{104,"porter//15"},{105,"shelf/term-205-19/0"},{106,"porter//0"}}));
     // Undone after that: his save has them, so what he fetched ends too and is named, or he would have everything twice.
     std::vector<Item> before;for(auto& m:mine())before.push_back(m.item);
     CHECK(alive(l.s,"bob")==3);a=l.say("bob",ownHello(before,{},"","own",true,{"b1"}));CHECK(doOf(a)==V({"adopt","adopt","adopt","adopt","adopt"})&&alive(l.s,"bob")==0&&a.body.get("own").get("ended").items().size()==3);}
    // The record of a save written without a server names the group's cases he had as well: those are here already and stay one.
    {Lab l;l.make("bob",7,"porter");auto d=ownHello({},{{thing(123,12.5)},{thing(123,12.5)},{thing(104)}});auto o=d.get("own"),t=o.get("take");t.set("apart",false);o.set("take",t);d.set("own",o);
     auto a=l.say("bob",d);CHECK(a.body.get("own").get("given").integer()==2&&alive(l.s,"bob")==3);
     Lab m;m.make("bob",7,"porter");CHECK(m.say("bob",ownHello({},{{thing(123,12.5)}})).body.get("own").get("given").integer()==1&&alive(m.s,"bob")==2);}   // told apart: it is another one
    // It answers the question about the other player's cargo as well.
    {Lab l;l.s.joiner(rule("ask"));auto d=ownHello(copy(),mine());d.set("origin","host-save");d.set("generation","g1");auto a=l.say("bob",d);CHECK(!a.body.has("question")&&state(a)=="done");
     auto e=joinHello({thing(300)});CHECK(!l.say("bob",e).body.has("question"));}
    // No room in the stash: nothing is put aside, so nothing is lost.
    {Lab l;l.s.joiner(rule("order"));for(size_t i=0;i<cases::StashBatchesMax;++i)l.say("bob",joinHello({Item(100)},"host-save","f"+std::to_string(i)));
     auto a=l.say("bob",ownHello(copy(),{}));CHECK(doOf(a)==V({"adopt","adopt","adopt","adopt"}));
     CHECK(doOf(l.say("bob",ownHello(copy(),{})))==V({"adopt","adopt","adopt","adopt"}));}
    // More than one player may have: the rest waits.
    {Lab l;for(size_t i=0;i+1<cases::PerPlayer;++i)l.make("bob",int(i)+1,"porter");auto a=l.say("bob",ownHello({},{{thing(110)},{thing(111)},{thing(112)}}));
     CHECK(a.body.get("own").get("given").integer()==3);CHECK(l.make("bob",500,"porter")!="");}   // his own things do not count as brought in
    {Lab l;std::vector<Mine> many;for(size_t i=0;i<cases::OwnMax-1;++i)many.push_back({thing(int(i)+1)});l.say("bob",ownHello({},many));
     auto a=l.say("bob",ownHello({},{{thing(5000)},{thing(5001)},{thing(5002)}},"b2"));CHECK(a.body.get("own").get("given").integer()==1&&a.body.get("own").get("waiting").integer()==2);
     cases::Store back;bool read=true;try{back.load(json::parse(l.s.save().dump()));}catch(const std::exception&){read=false;}CHECK(read&&alive(back,"bob")==cases::OwnMax);
     many.push_back({thing(1)});many.push_back({thing(2)});CHECK(l.say("bob",ownHello({},many,"b4")).status==400);}
    // The facility's own shelves are nobody's: what lies there stays.
    {Lab l;auto a=l.say("bob",ownHello({thing(1,1,0,"shelf","term-205-22"),thing(2,1,0,"shelf","locker"),thing(3,1,0,"shelf","private-room"),thing(4,1,0,"vehicle","9")},{}));CHECK(doOf(a)==V({"adopt","adopt","aside","aside"}));}
    // Recycled out of his own locker: gone for good, and only he can say so.
    {Lab l;auto a=l.say("bob",ownHello({},{{thing(105,1,2,"shelf","term-205-19")}}));const auto id=a.body.get("own").get("cases").items()[0].get("case").get("id").string();
     CHECK(l.move("ann",id,"gone").status==403&&l.move("bob",id,"gone").status==200&&l.s.find(id)->where=="gone");}
    // A locker of a game before lockers had names is found again by any name.
    {Lab l;l.make("bob",1,"porter");auto id=l.s.save().get("records").items()[0].get("id").string();auto p=l.step(id,"put");p.set("where","shelf");p.set("carrier","locker");p.set("x",0);p.set("y",0);p.set("z",0);p.set("area",1);CHECK(l.say("bob",p).status==200);
     CHECK(doOf(l.say("bob",joinHello({thing(123,12.5,0,"shelf","term-205-19")},"","")))==V({"keep"}));
     CHECK(doOf(l.say("bob",joinHello({thing(123,12.5,0,"shelf","post-205-19")},"","")))==V({"adopt"}));}
    // Malformed: refused whole, nothing done.
    {Lab l;auto bad=[&](const char* text){auto d=joinHello({},"","");d.set("own",parse(text));return l.say("bob",d).status==400;};
     CHECK(bad("1")&&bad("{\"undo\":[1]}")&&bad("{\"undo\":[\"a b\"]}")&&bad("{\"take\":{\"batch\":\"b\",\"choice\":\"mine\",\"items\":[]}}")&&bad("{\"take\":{\"batch\":\"\",\"choice\":\"own\",\"items\":[]}}"));
     CHECK(bad("{\"take\":{\"batch\":\"b\",\"choice\":\"own\",\"items\":[{\"hash\":0,\"life\":[1,1]}]}}")&&bad("{\"take\":{\"batch\":\"b\",\"choice\":\"own\",\"items\":[{\"hash\":1,\"life\":[1,1],\"where\":\"shelf\"}]}}")&&bad("{\"take\":{\"batch\":\"b\",\"choice\":\"own\",\"items\":[{\"hash\":1,\"life\":[1,1],\"slot\":256}]}}"));
     CHECK(l.s.firstsSize()==0&&alive(l.s,"bob")==0);}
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
    CHECK(has(l.feed("ann",0,2,9000,9000,1).get("cases"),vehicle));
}
// Set down through the cargo menu: the place is said again once the menu has let go of it, by who set it down and near it.
static void placedAgain(){
    Lab l;const auto id=l.make("ann",70,"porter");
    auto put=[&](const std::string& who,double x){auto p=l.step(id,"put");p.set("where","ground");p.set("x",x);p.set("y",0);p.set("z",0);p.set("area",1);return l.say(who,p).status;};
    CHECK(put("ann",10)==200&&put("bob",11)==403&&put("ann",11)==200&&l.s.find(id)->at.x==11);
    CHECK(put("ann",40)==403&&l.s.find(id)->at.x==11);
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
    CHECK(l.say("ann",update).status==200&&l.s.find(ground)->amount==0);   // a ground case: the amount is the ledger's, not a reporter's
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
static Value unitBody(const std::string& id,int64_t mission,int unit,const std::string& where="porter",double x=0){
    auto v=parse("{\"op\":\"make\",\"hash\":123,\"item\":456,\"life\":[1,0.5],\"y\":0,\"z\":0,\"area\":1,\"flags\":3,\"type\":1}");
    v.set("id",id);v.set("mission",mission);v.set("unit",unit);v.set("where",where);v.set("x",x);return v;
}
// Story units: one case u<mission>.<unit> for the whole group, made idempotently by id, final once delivered.
static void unitsFar(){
    // Everybody hears of them however far off he is, and who has them: on somebody's back, set down, taken again. Another case he does not.
    Lab l;l.say("ann",unitBody("u100.3",100,3));
    const auto far=[&](const char* who,uint64_t since=0){return l.s.read(who,since,1,9000,9000,300,l.now,l.lookup());};
    const auto holder=[&](const json::Value& v,const std::string& id){for(auto& x:v.get("cases").items())if(x.get("id").string()==id)return x.get("where").string()+" "+x.get("holder").string();return std::string("-");};
    const auto first=far("bob");CHECK(holder(first,"u100.3")=="porter ann");
    const auto plain=l.make("ann",40);CHECK(l.s.find(plain)&&holder(far("bob"),plain)=="-");
    const auto at=uint64_t(far("bob").get("version").integer());auto down=l.step("u100.3","put");down.set("where","ground");down.set("x",0);down.set("y",0);down.set("z",0);down.set("area",1);
    CHECK(l.say("ann",down).status==200);const auto next=far("bob",at);CHECK(holder(next,"u100.3")=="ground "&&next.get("removed").items().empty());
    CHECK(l.move("ann","u100.3","take").status==200&&holder(far("bob",at),"u100.3")=="porter ann");
}
static void units(){
    Lab l;
    auto a=l.say("ann",unitBody("u100.3",100,3));
    CHECK(a.status==200&&a.body.get("case").get("id").string()=="u100.3");
    auto c=l.s.find("u100.3");
    CHECK(c&&c->mission==100&&c->unit==3&&c->hash==123&&c->item==456&&c->flags==3&&c->type==1&&c->where=="porter"&&c->holder=="ann"&&c->owner=="ann");
    auto e=a.body.get("case");CHECK(e.get("unit").integer()==3&&e.get("mission").integer()==100&&e.get("flags").integer()==3&&e.get("type").integer()==1&&e.get("delivered").integer()==0&&e.get("by").string().empty());
    // A second make of the same id answers the existing case: never a second one, and the second maker does not take it.
    auto again=l.say("bob",unitBody("u100.3",100,3));
    CHECK(again.status==200&&again.body.get("case").get("holder").string()=="ann"&&l.s.size()==1&&again.body.get("existing").boolean()&&!a.body.has("existing"));
    auto other=unitBody("u100.3",100,3,"ground");other.set("hash",999);
    again=l.say("cee",other);CHECK(again.status==200&&again.body.get("case").get("hash").integer()==123&&l.s.size()==1&&l.s.find("u100.3")->where=="porter");
    // The id is checked: its form, and that the mission and unit the record carries are the id's.
    for(auto bad:{"u0.1","u1.64","u01.1","u1.01","x1.1","u1.","u.1","u1","u4294967296.1","u1.2.3","u-1.1","u1.a","c1"}){
        auto d=unitBody(bad,1,1);CHECK(l.say("ann",d).status==400);}
    CHECK(l.say("ann",unitBody("u5.1",6,1)).status==400&&l.say("ann",unitBody("u5.1",5,2)).status==400);
    auto noMission=unitBody("u5.1",5,1);noMission.erase("mission");CHECK(l.say("ann",noMission).status==400);
    auto noUnit=unitBody("u5.2",5,2);noUnit.erase("unit");CHECK(l.say("ann",noUnit).status==200&&l.s.find("u5.2")->unit==2);   // the unit is the id's
    auto bigFlags=unitBody("u5.3",5,3);bigFlags.set("flags",256);CHECK(l.say("ann",bigFlags).status==400);
    auto onVehicle=unitBody("u5.3",5,3,"vehicle");CHECK(l.say("ann",onVehicle).status==400&&!l.s.find("u5.3"));
    CHECK(l.s.find("u4294967295.63")==nullptr);CHECK(l.say("ann",unitBody("u4294967295.63",4294967295ll,63,"ground")).status==200);
    // Shared cases keep their ids and their refs; a make with some other id is no shared make.
    CHECK(l.make("ann",1)=="c1");auto stray=makeBody(2);stray.set("id","c7");CHECK(l.say("ann",stray).status==400);
    // Set down, taken by another, set down again: the ordinary moves.
    auto put=l.step("u100.3","put");put.set("where","ground");put.set("x",0);put.set("y",0);put.set("z",0);put.set("area",1);
    CHECK(l.say("ann",put).status==200&&l.s.find("u100.3")->where=="ground");
    CHECK(l.move("bob","u100.3","take").status==200&&l.s.find("u100.3")->holder=="bob");
    auto lose=l.step("u100.3","lose");lose.set("x",0);lose.set("y",0);lose.set("z",0);lose.set("area",1);lose.set("mission",7);
    CHECK(l.say("bob",lose).status==200&&l.s.find("u100.3")->mission==100&&l.s.find("u100.3")->where=="lost");   // the unit's mission is the id's
    // Delivery: from porter X, by X and when; final.
    CHECK(l.make("ann",3)=="c2");   // (a shared case is unaffected by all of this)
    l.say("ann",unitBody("u100.4",100,4));l.now+=7;
    auto del=l.move("ann","u100.4","deliver");
    CHECK(del.status==200&&del.body.get("case").get("where").string()=="delivered"&&del.body.get("case").get("by").string()=="ann"&&del.body.get("case").get("delivered").integer()==l.now&&del.body.get("case").get("holder").string().empty());
    CHECK(l.move("bob","u100.4","deliver").status==409);
    for(auto op:{"reserve","take","put","give","deliver","lose","gone"}){
        auto d=l.step("u100.4",op);d.set("to","bob");d.set("dest","porter");d.set("where","ground");d.set("x",0);d.set("y",0);d.set("z",0);d.set("area",1);
        auto r=l.say("ann",d);CHECK(r.status==409&&r.body.get("code").string()=="delivered"&&l.s.find("u100.4")->where=="delivered"&&l.s.find("u100.4")->by=="ann");
        r=l.say("bob",d);CHECK(r.status==409&&l.s.find("u100.4")->where=="delivered");}
    // Making it again (another game that still has the order) answers delivered: it is not made new, and it is not pruned.
    CHECK(l.say("bob",unitBody("u100.4",100,4)).body.get("case").get("where").string()=="delivered");
    l.now+=cases::EndedSeconds*10;auto feed=l.feed("bob");
    CHECK(l.s.find("u100.4")&&has(feed.get("cases"),"u100.4"));
    for(auto& x:feed.get("cases").items())if(x.get("id").string()=="u100.4")CHECK(x.get("mission").integer()==100&&x.get("unit").integer()==4&&x.get("by").string()=="ann"&&x.get("delivered").integer()==1007);
    CHECK(l.say("cee",unitBody("u100.4",100,4,"ground")).body.get("case").get("where").string()=="delivered"&&l.s.find("u100.4")->by=="ann");
    // Saved and loaded: the tag, who delivered, when; a unit id that disagrees with its record is refused.
    cases::Store back;back.load(json::parse(l.s.save().dump()));
    CHECK(back.save().dump()==l.s.save().dump()&&back.find("u100.4")->by=="ann"&&back.find("u100.4")->unit==4&&back.find("u100.4")->flags==3&&back.find("u100.4")->type==1);
    CHECK(back.say("bob",l.step("u100.4","take"),l.now).status==409);
    for(auto change:{0,1,2}){
        auto file=l.s.save();auto records=Value::array();
        for(auto r:file.get("records").items()){if(r.get("id").string()=="u100.4"){if(change==0)r.set("unit",5);else if(change==1)r.set("mission",101);else r.set("flags",300);}records.push(r);}
        file.set("records",records);bool threw=false;try{back.load(file);}catch(const std::exception&){threw=true;}CHECK(threw);}
    {auto file=l.s.save();auto records=Value::array();for(auto r:file.get("records").items()){if(r.get("id").string()=="c1")r.set("unit",2);records.push(r);}file.set("records",records);bool threw=false;try{back.load(file);}catch(const std::exception&){threw=true;}CHECK(threw);}
    // An older world file (no unit, flags, type, by or delivered) loads.
    {auto file=json::parse(l.s.save().dump());auto records=Value::array();for(auto r:file.get("records").items()){if(r.get("id").string()[0]=='c'){for(auto k:{"unit","flags","type","by","delivered"})r.erase(k);records.push(r);}}
     file.set("records",records);cases::Store old;old.load(file);CHECK(old.find("c1")&&old.find("c1")->unit==-1&&old.find("u100.4")==nullptr);}
    // hello names a carried unit by its id: kept for the holder, removed when delivered or held by another, unknown it is adopted.
    Lab h;h.say("ann",unitBody("u9.1",9,1));h.say("ann",unitBody("u9.2",9,2));h.say("bob",unitBody("u9.3",9,3));h.move("ann","u9.2","deliver");
    auto d=parse("{\"op\":\"hello\",\"held\":[{\"tag\":\"u9.1\",\"hash\":123,\"life\":[1,2]},{\"tag\":\"u9.2\",\"hash\":123,\"life\":[1,2]},{\"tag\":\"u9.3\",\"hash\":123,\"life\":[1,2]},{\"tag\":\"u9.4\",\"hash\":123,\"life\":[1,2]}]}");
    auto answers=h.say("ann",d).body.get("answers").items();
    CHECK(answers.size()==4&&answers[0].get("do").string()=="keep"&&answers[1].get("do").string()=="remove"&&answers[2].get("do").string()=="remove"&&answers[3].get("do").string()=="adopt");
    {Lab r;auto first=r.say("ann",makeBody(40));auto second=r.say("ann",makeBody(40));CHECK(!first.body.has("existing")&&second.body.get("existing").boolean());}   // a repeated ref says so too
    // The caps count units like any case; a delivered one frees its place.
    Lab k;for(int i=0;i<200;++i)CHECK(k.say("ann",unitBody("u77."+std::to_string(i%64)+"",77,i%64)).status==200||i>=64);
    Lab m;for(int mission=1;mission<=200;++mission)CHECK(m.say("ann",unitBody("u"+std::to_string(mission)+".0",mission,0)).status==200);
    CHECK(m.say("ann",unitBody("u201.0",201,0)).status==429&&m.say("ann",unitBody("u1.0",1,0)).status==200);   // an old one still answers
    CHECK(m.move("ann","u1.0","deliver").status==200&&m.say("ann",unitBody("u201.0",201,0)).status==200);
}
// Generated lost cargo: one case g<generator>.<round> for the whole group, made by the first game whose porter takes the item.
static Value genBody(const std::string& id,const std::string& where="porter"){
    auto v=makeBody(1,where);v.erase("ref");v.erase("mission");v.set("id",id);return v;}
static void generated(){
    const std::string id="g3037179189.3702145337";
    Lab l;auto first=l.say("ann",genBody(id));
    CHECK(first.status==200&&first.body.get("case").get("id").string()==id&&first.body.get("case").get("where").string()=="porter"&&first.body.get("case").get("holder").string()=="ann"&&!first.body.has("existing"));
    // The second game's claim is answered with the first game's case, and nothing is made twice.
    auto second=l.say("bob",genBody(id));
    CHECK(second.status==200&&second.body.get("existing").boolean()&&second.body.get("case").get("holder").string()=="ann"&&l.s.size()==1);
    // The form is checked: prefix, generator, round, no leading zeros, nothing else.
    for(const std::string& bad:std::vector<std::string>{"g","g1","g.5","g0.5","g01.5","g1.","g1.05","g1.4294967296","g4294967296.1","g1.x","gx.1","g1.2.3","g-1.2","g1 .2","g1.2"+std::string(20,'0')})
        CHECK(l.say("ann",genBody(bad)).status==400);
    CHECK(l.say("ann",genBody("g4294967295.4294967295")).status==200&&l.say("ann",genBody("g1.0","ground")).status==200);
    // A set-down at the port is a case on the ground; the other game's claim shows it there.
    CHECK(l.say("cee",genBody("g1.0","porter")).body.get("case").get("where").string()=="ground");
    // The ordinary flow: the holder sets it down, another takes it; delivered, it is final for the group.
    CHECK(l.move("ann",id,"take").status==403);   // not on the ground: his already
    auto put=l.step(id,"put");put.set("where","ground");put.set("x",0);put.set("y",0);put.set("z",0);put.set("area",1);CHECK(l.say("ann",put).status==200&&l.s.find(id)->where=="ground");
    CHECK(l.move("bob",id,"take").status==200&&l.s.find(id)->holder=="bob");
    CHECK(l.move("bob",id,"deliver").status==200&&l.s.find(id)->where=="delivered");
    // An ended generated case outlives the feed's ten minutes (a game that never heard must still be told), and a claim of its round
    // is answered with it, delivered, so that game removes its copy.
    l.now+=cases::EndedSeconds+1;l.s.say("ann",parse("{\"op\":\"nothing\"}"),l.now,l.lookup(),l.absent);
    CHECK(l.s.find(id)&&l.s.find(id)->where=="delivered");
    auto late=l.say("cee",genBody(id));CHECK(late.status==200&&late.body.get("existing").boolean()&&late.body.get("case").get("where").string()=="delivered");
    auto used=l.say("bob",genBody("g77.7"));CHECK(used.status==200);auto gone=l.step("g77.7","gone");gone.set("x",0);gone.set("y",0);gone.set("z",0);gone.set("area",1);CHECK(l.say("bob",gone).status==200);
    l.now+=cases::EndedSeconds+1;l.s.say("ann",parse("{\"op\":\"nothing\"}"),l.now,l.lookup(),l.absent);CHECK(l.s.find("g77.7")&&l.s.find("g77.7")->where=="gone");
    // A made ordinary case ends and goes after ten minutes as before.
    auto plain=l.make("ann",5,"porter");CHECK(l.move("ann",plain,"gone").status==200);l.now+=cases::EndedSeconds+1;l.s.say("ann",parse("{\"op\":\"nothing\"}"),l.now,l.lookup(),l.absent);CHECK(!l.s.find(plain));
    // Saved and loaded with its place; a bad id or a unit on a generated case refuses the file.
    cases::Store back;back.load(json::parse(l.s.save().dump()));
    CHECK(back.save().dump()==l.s.save().dump()&&back.find(id)&&back.find(id)->where=="delivered"&&back.find("g1.0")->where=="ground");
    for(int change:{0,1}){auto file=l.s.save();auto records=Value::array();
        for(auto r:file.get("records").items()){if(r.get("id").string()=="g1.0"){if(change==0)r.set("id","g01.0");else r.set("unit",3);}records.push(r);}
        file.set("records",records);bool threw=false;try{back.load(file);}catch(const std::exception&){threw=true;}CHECK(threw);}
    // They are not the porter's own bringing-in: three hundred generated claims by one porter are all answered, and his own cases still count.
    Lab m;for(int i=1;i<=300;++i)CHECK(m.say("ann",genBody("g"+std::to_string(i)+".1")).status==200);
    for(int i=0;i<200;++i)CHECK(m.say("ann",makeBody(1000+i)).status==200);
    CHECK(m.say("ann",makeBody(5000)).status==429);
    cases::Store full;bool loaded=true;try{full.load(json::parse(m.s.save().dump()));}catch(const std::exception&){loaded=false;}CHECK(loaded&&full.size()==500);   // the file with 500 cases of one porter loads: only 200 are his own
    // hello: a carried item named by its generator is kept for its holder, removed when another has it or it ended; unknown, adopted.
    Lab h;h.say("ann",genBody("g5.1"));h.say("bob",genBody("g6.1"));h.say("ann",genBody("g7.1"));h.move("ann","g7.1","deliver");
    auto d=parse("{\"op\":\"hello\",\"held\":[{\"tag\":\"g5.1\",\"hash\":123,\"life\":[1,2]},{\"tag\":\"g6.1\",\"hash\":123,\"life\":[1,2]},{\"tag\":\"g7.1\",\"hash\":123,\"life\":[1,2]},{\"tag\":\"g8.1\",\"hash\":123,\"life\":[1,2]}]}");
    auto answers=h.say("ann",d).body.get("answers").items();
    CHECK(answers.size()==4&&answers[0].get("do").string()=="keep"&&answers[1].get("do").string()=="remove"&&answers[2].get("do").string()=="remove"&&answers[3].get("do").string()=="adopt");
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
    {   // Which run of a job a game is in goes with its read; with the last one out the run's crates are gone in the very answer.
        auto crate=makeBody(60);crate.set("job",77);auto a=request("POST","cases",ta,crate.dump());CHECK(a.status==200);const auto of=json::parse(a.body).get("case").get("id").string();
        const auto where=[&](const std::string& run,int64_t now){auto r=request("GET","cases?since=0&area=1&x=0&z=0"+run,tb,"",now);CHECK(r.status==200);const auto d=json::parse(r.body);for(auto& c:d.get("cases").items())if(c.get("id").string()==of)return c.get("where").string();return std::string();};
        CHECK(where("&job=77",1000)=="ground"&&where("",1001)=="ground");CHECK(request("GET","cases?since=0&area=1&x=0&z=0&job=0",ta,"",1002).status==200&&where("&job=77",1003)=="ground");
        CHECK(request("GET","cases?since=0&area=1&x=0&z=0&job=77&start=x",tb).status==400);auto two=makeBody(61);two.set("job",77);two.set("start",5);
        CHECK(request("GET","cases?since=0&area=1&x=0&z=0&job=77&start=5",ta,"",1003).status==200&&where("&job=77",1003)=="ground");two.set("crate",4);CHECK(request("POST","cases",ta,two.dump()).status==200&&where("&job=77",1003)=="ground");
        // Which of the run's crates have been made goes with every read that names it.
        {const auto d=json::parse(request("GET","cases?since=0&area=1&x=0&z=0&job=77",tb,"",1003).body),none=json::parse(request("GET","cases?since=0&area=1&x=9&z=9&job=0",tb,"",1003).body);
         CHECK(d.get("job").integer()==77&&d.get("made").items().size()==1&&d.get("made").items()[0].integer()==4&&!none.has("job")&&!none.has("made"));}
        CHECK(where("&job=77",1003)=="ground");
        CHECK(request("GET","cases?since=0&area=1&x=0&z=0&job=x",tb).status==400&&request("GET","cases?since=0&area=1&x=0&z=0&job=4294967296",tb).status==400);
        CHECK(request("GET","cases?since=0&area=1&x=0&z=0&job=0",ta,"",1004).status==200&&where("&job=77",1004)=="ground"&&where("&job=0",1004)=="gone");}
    auto snap=w.snapshot();World back;back.restore(snap);CHECK(back.snapshot().get("cases").get("records").items().size()==3);
    snap.erase("cases");auto p=snap.get("policy");p.erase("case_absent_seconds");snap.set("policy",p);back.restore(snap);CHECK(back.policy().caseAbsentSeconds==600&&back.snapshot().get("cases").get("records").items().empty());
    setPolicy(policy,"case_absent_seconds=12");w.setPolicy(policy);back.restore(w.snapshot());CHECK(back.policy().caseAbsentSeconds==12);
    bool invalid=false;try{setPolicy(policy,"case_absent_seconds=-1");}catch(const std::exception&){invalid=true;}CHECK(invalid);
    auto hello=parse("{\"op\":\"hello\",\"held\":[{\"hash\":123,\"life\":[1,2]}]}");auto e=hello.get("held").items()[0];e.set("id",id);auto held=Value::array();held.push(e);hello.set("held",held);
    auto after=request("POST","cases",ta,hello.dump(),1012);CHECK(after.status==200&&json::parse(after.body).get("answers").items()[0].get("do").string()=="keep"
        &&json::parse(after.body).get("answers").items()[0].get("case").get("where").string()=="porter");   // dropped by absence, nobody took it: his again
    auto worldItem=makeBody(100,"porter");worldItem.erase("ref");worldItem.erase("mission");worldItem.set("id","w00112233445566778899aabbccddeeff");
    CHECK(request("POST","cases",ta,worldItem.dump()).status==200);
    setPolicy(policy,"world_cargo=off");w.setPolicy(policy);CHECK(request("POST","cases",tb,worldItem.dump()).status==403);
    auto off=json::parse(request("GET","cases?since=0&area=1&x=0&z=0",ta).body);CHECK(!off.get("world_on").boolean()&&off.get("world_set").items().empty()&&!has(off.get("cases"),"w00112233445566778899aabbccddeeff")&&has(off.get("cases"),id));
    // The rule covers MULE loot too: an m make is refused, the MULE rows and an m case already there leave the feed (a story or ledger case stays).
    auto muleItem=makeBody(101,"porter");muleItem.erase("ref");muleItem.erase("mission");muleItem.set("id","m0123456789abcdef0123456789abcdef.0");
    CHECK(request("POST","cases",ta,muleItem.dump()).status==403);
    setPolicy(policy,"world_cargo=on");w.setPolicy(policy);CHECK(request("POST","cases",ta,muleItem.dump()).status==200&&!json::parse(request("GET","cases?since=0&area=1&x=0&z=0",ta).body).get("mules").items().empty());
    setPolicy(policy,"world_cargo=off");w.setPolicy(policy);
    off=json::parse(request("GET","cases?since=0&area=1&x=0&z=0",ta).body);CHECK(!has(off.get("cases"),"m0123456789abcdef0123456789abcdef.0")&&off.get("mules").items().empty()&&has(off.get("cases"),id));
    setPolicy(policy,"world_cargo=on");w.setPolicy(policy);CHECK(json::parse(request("GET","cases?since=0&area=1&x=0&z=0",ta).body).get("world_on").boolean());
    CHECK(launcherApi(w,"POST","owner/reset-world-cargo","","{\"area\":1}","untrusted").status==403);
    policy.cargo="off";w.setPolicy(policy);CHECK(request("POST","cases",ta,makeBody(5).dump()).status==403&&request("GET","cases?area=1&x=0&z=0",ta).status==403);
    // Key identity derives the relay binding from the authenticated account, rather than a reported relay id.
    World keyed;auto keys=identity::makeKeys();auto keyToken=keyed.apiNoticeToken(identity::account(keys.pub),1000).get("token").string();auto kp=keyed.policy();kp.identity="keys";keyed.setPolicy(kp);
    auto k=keyed.casesSay(keyToken,makeBody().dump(),1000);CHECK(k.status==200);take.set("id",json::parse(k.body).get("case").get("id").string());
    keyed.noteTravel(identity::relayId(keys.pub),1,{0,0,0},0,1000,1000);CHECK(keyed.casesSay(keyToken,take.dump(),1000).status==200);
}
// The server's rules reach the ledger: through the HTTP front, a joiner's first hello is answered by joiner_cargo, and the rule is saved.
static void joinerRule(){
    unsigned n=0;World w([&]{return "token"+std::to_string(++n);});Front front(w,"secret");auto policy=presetPolicy("friends");
    auto request=[&](const std::string& token,const std::string& body,int64_t now=1000){Request r;r.method="POST";r.target="/secret/coop/cases";r.body=body;r.headers["x-coop-token"]=token;return front.handle(r,now);};
    auto ta=w.apiNoticeToken("ann",1000,"",1).get("token").string(),tb=w.apiNoticeToken("bob",1000,"",2).get("token").string(),tc=w.apiNoticeToken("cee",1000,"",3).get("token").string();
    CHECK(policy.joinerCargo=="ask");
    auto asked=request(ta,joinHello(hostCopy()).dump());CHECK(asked.status==200&&json::parse(asked.body).has("question"));   // the default rule asks
    setPolicy(policy,"joiner_cargo=order");w.setPolicy(policy);
    auto a=request(tb,joinHello(hostCopy()).dump());CHECK(a.status==200&&json::parse(a.body).get("aside").integer()==3);
    setPolicy(policy,"joiner_cargo=host");w.setPolicy(policy);
    auto c=request(tc,joinHello(hostCopy()).dump());CHECK(c.status==200&&!json::parse(c.body).has("aside")&&!json::parse(c.body).has("question"));
    World back;back.restore(w.snapshot());CHECK(back.snapshot().get("cases").get("stash").items().size()==1);   // the stash is saved with the world
    auto r=request(tb,"{\"op\":\"restore\"}");CHECK(r.status==200&&json::parse(r.body).get("waiting").integer()==3);
}
// A give names the receiver by his relay id when the giver's game knows no account (the games see each other by relay id).
static void giveByRelay(){
    unsigned n=0;World w([&]{return "token"+std::to_string(++n);});Front front(w,"secret");auto policy=presetPolicy("friends");w.setPolicy(policy);
    auto request=[&](const std::string& token,const std::string& body,int64_t now=1000){Request r;r.method="POST";r.target="/secret/coop/cases";r.body=body;r.headers["x-coop-token"]=token;return front.handle(r,now);};
    auto ta=w.apiNoticeToken("ann",1000,"",1,{},"Ann").get("token").string(),tb=w.apiNoticeToken("bob",1000,"",2,{},"Bob").get("token").string();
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
    CHECK(c.get("holder_name").string()=="Bob");   // a game shows people by name, never an account id
    CHECK(request(tb,give.dump(),1003).status==409);   // not his to give twice from the old holder
    // Bob's game comes back with another relay id: it names him at once, the old one nobody.
    w.apiNoticeToken("bob",1004,"",5,{},"Bob");
    auto moved=give;moved.set("to_relay","0000000000000005");CHECK(request(ta,moved.dump(),1004).status!=404);
    CHECK(request(ta,give.dump(),1004).status==404);
}
static void storagePlaces(){
    for(auto where:{"vehicle","cart","shelf"}){
        Lab l;const auto id=l.make("ann",1,"porter");auto put=l.step(id,"put");
        put.set("where",where);put.set("carrier",std::string(where)=="shelf"?"locker":"131083");
        put.set("x",0);put.set("y",0);put.set("z",0);put.set("area",1);
        auto bad=put;bad.set("carrier",std::string(65,'a'));CHECK(l.say("ann",bad).status==400);
        CHECK(l.say("ann",put).status==200);
        const auto carrier=l.s.find(id)->carrier;
        // A private carried item with the same hash must not steal the stored case's hello match.
        auto carried=l.make("ann",2,"porter");
        auto hello=parse("{\"op\":\"hello\",\"held\":[{\"hash\":123,\"life\":[1,2]}]}");
        auto held=hello.get("held").items()[0];held.set("where",where);held.set("carrier",carrier);
        auto items=Value::array();items.push(held);hello.set("held",items);
        auto first=l.say("ann",hello);CHECK(first.status==200&&first.body.get("answers").items()[0].get("case").get("id").string()==id);

        CHECK(l.move("bob",id,"take").status==403&&l.move("bob",id,"put").status==403);
        CHECK(l.say("ann",put).status==409);   // stale porter source
        l.now+=601;l.places["ann"].x=9000;l.feed();
        CHECK(l.s.find(id)->where==where&&l.s.find(id)->holder=="ann"&&l.s.find(id)->carrier==carrier&&!l.s.find(id)->dropped&&l.s.find(id)->at.x==0);
        CHECK(has(l.feed("ann",0,2,9000,9000,1).get("cases"),id));
        cases::Store saved;saved.load(l.s.save());CHECK(saved.find(id)->where==where&&saved.find(id)->holder=="ann"&&saved.find(id)->carrier==carrier);
        auto answer=l.say("ann",hello);CHECK(answer.status==200&&answer.body.get("answers").items()[0].get("do").string()=="keep");
        CHECK(l.s.find(id)->where==where&&l.s.find(id)->carrier==carrier&&answer.body.get("answers").items()[0].get("case").get("id").string()==id);
        CHECK(l.s.find(carried)->where=="ground");   // the carried case alone was dropped by absence
        // His own storage is taken from wherever the server last saw him (a post's menu, a lagging position); the case lands there.
        l.places["ann"].x=250;
        CHECK(l.move("ann",id,"take").status==200&&l.s.find(id)->at.x==250);
        l.places["ann"].x=0;
        {auto back=l.step(id,"put");back.set("where",where);back.set("carrier",carrier);back.set("x",0);back.set("y",0);back.set("z",0);back.set("area",1);CHECK(l.say("ann",back).status==200);}
        CHECK(l.move("ann",id,"take").status==200&&l.s.find(id)->where=="porter"&&l.s.find(id)->carrier.empty());
        // A put may also move directly from owned storage, with the same source checks.
        l.places["ann"].x=0;
        put=l.step(id,"put");put.set("where",where);put.set("carrier",carrier);put.set("x",0);put.set("y",0);put.set("z",0);put.set("area",1);
        CHECK(l.say("ann",put).status==200);put=l.step(id,"put");put.set("where","ground");put.set("x",1);put.set("y",0);put.set("z",0);put.set("area",1);
        CHECK(l.say("ann",put).status==200&&l.s.find(id)->where=="ground");
    }
}
// Condition on the ground only goes down, and anyone signed in may report the wear; a rise is skipped, not an error.
static void groundLife(){
    Lab l;const auto g=l.make("ann",1,"ground"),p=l.make("ann",2,"porter");   // both [12.5,77]
    auto batch=[&](std::vector<std::tuple<std::string,double,double>> es){auto v=parse(R"({"op":"life","cases":[]})");auto list=Value::array();
        for(auto& [id,a,b]:es){auto e=Value::object();e.set("id",id);auto life=Value::array();life.push(a);life.push(b);e.set("life",life);list.push(e);}v.set("cases",list);return v;};
    auto a=l.say("bob",batch({{g,10,77}}));
    CHECK(a.status==200&&l.s.find(g)->life[0]==10&&l.s.find(g)->life[1]==77&&a.body.get("cases").items()[0].get("life").items()[0].real()==10);
    l.now+=6;a=l.say("cee",batch({{g,11,77}}));CHECK(a.status==200&&l.s.find(g)->life[0]==10);   // a rise is skipped
    CHECK(a.body.get("cases").items()[0].get("life").items()[0].real()==10);
    a=l.say("cee",batch({{g,5,80}}));CHECK(a.status==200&&l.s.find(g)->life[0]==10&&l.s.find(g)->life[1]==77);   // what is in it is not made better
    a=l.say("cee",batch({{g,10,77}}));CHECK(a.status==200&&l.s.find(g)->life[0]==10);                              // equal: nothing
    a=l.say("cee",batch({{g,8,77}}));CHECK(a.status==200&&l.s.find(g)->life[0]==8);
    l.now+=1;a=l.say("bob",batch({{g,7,77}}));CHECK(a.status==200&&l.s.find(g)->life[0]==8);   // rate limit: LifeSeconds
    {const auto h=l.make("ann",3,"ground");l.now+=6;a=l.say("cee",batch({{h,12.5,60}}));CHECK(a.status==200&&l.s.find(h)->life[0]==12.5&&l.s.find(h)->life[1]==60);}   // what is in it was damaged on the ground
    // A skipped ground entry does not fail the holder's entries in the same batch.
    l.now+=6;a=l.say("ann",batch({{g,9,77},{p,4,77}}));
    CHECK(a.status==200&&l.s.find(g)->life[0]==8&&l.s.find(p)->life[0]==4&&a.body.get("cases").items().size()==2);
    // Another player's porter case still fails the whole batch, changing nothing.
    l.now+=6;a=l.say("bob",batch({{g,7,77},{p,1,77}}));CHECK(a.status==403&&l.s.find(g)->life[0]==8&&l.s.find(p)->life[0]==4);
    // Not for a case that is not on the ground or carried by the sender.
    auto d=l.step(g,"take");CHECK(l.say("ann",d).status==200);l.now+=6;
    CHECK(l.say("bob",batch({{g,1,77}})).status==403&&l.s.find(g)->life[0]==8);
}
static void mapCargo(){
    Lab l;auto d=makeBody(1,"porter");d.erase("ref");d.erase("mission");const std::string id="w00112233445566778899aabbccddeeff";d.set("id",id);
    auto a=l.say("ann",d);CHECK(a.status==200&&a.body.get("case").get("id").string()==id);auto b=l.say("bob",d);CHECK(b.status==200&&b.body.get("existing").boolean()&&b.body.get("case").get("holder").string()=="ann");
    CHECK(!cases::Store::counted(*l.s.find(id)));
    // A full world-set census is paginated even when every case is far from the caller.
    Lab pages;for(unsigned i=1;i<=600;++i){char key[40];std::snprintf(key,sizeof key,"w%032x",i);auto one=d;one.set("id",key);CHECK(pages.say("ann",one).status==200);}
    uint64_t cursor=0;std::set<std::string> ids;unsigned count=0;bool more=true;
    while(more&&count++<10){auto page=pages.feed("bob",cursor,2);for(auto& v:page.get("world_set").items())ids.insert(v.string());CHECK(page.get("world_set").items().size()<=cases::PageMax&&page.get("cases").items().empty());cursor=uint64_t(page.get("version").integer());more=page.get("more").boolean();}
    CHECK(ids.size()==600&&count==3);

    for(auto bad:{"w0","w00112233445566778899AABBCCDDEEFF","w00000000000000000000000000000000","w00112233445566778899aabbccddeefg"}){d.set("id",bad);CHECK(l.say("ann",d).status==400);}d.set("id",id);
    CHECK(l.move("ann",id,"deliver").status==200);const auto since=l.s.version()-1;auto f=l.feed("bob",since);CHECK(has(f.get("retired"),id));
    l.now+=601;f=l.feed();CHECK(!l.s.find(id)&&has(f.get("retired"),id)&&l.s.retiredSize()==1);CHECK(l.feed("bob",0,2).get("retired").items().empty());
    cases::Store restored;restored.load(l.s.save());CHECK(restored.retiredSize()==1);auto reply=restored.say("bob",d,l.now);CHECK(reply.status==200&&reply.body.get("existing").boolean()&&reply.body.get("case").get("where").string()=="delivered");
    auto hello=l.hello(id,"bob");CHECK(hello.get("do").string()=="remove");CHECK(l.s.unretire(2)==0&&l.s.unretire(1)==1);CHECK(l.say("bob",d).body.get("case").get("holder").string()=="bob");
}

static void muleFix(){
    const std::string uuid="0123456789abcdef0123456789abcdef",id="m"+uuid+".0";
    Lab l;l.absent=0;auto fix=parse("{\"op\":\"fix\",\"item\":123,\"amount\":125.5}");fix.set("id",id);
    auto first=l.say("ann",fix);CHECK(first.status==200&&l.s.size()==0&&l.s.version()>0&&!l.s.find(id));
    auto row=first.body.get("mule");CHECK(row.get("round").integer(-1)==0&&row.get("item").integer()==123&&row.get("amount").real()==125.5);
    auto version=l.s.version();CHECK(l.say("ann",fix).status==200&&l.s.version()==version);
    auto different=fix;different.set("item",789);auto refused=l.say("bob",different);
    CHECK(refused.status==409&&refused.body.get("mule").dump()==row.dump()&&l.s.version()==version);
    different=fix;different.set("amount",1);CHECK(l.say("bob",different).status==409);
    auto rows=l.feed("bob",version-1,99,100000,100000,0).get("mules");CHECK(l.feed("bob",version,99,100000,100000,0).get("mules").items().empty());   // only MULE rows changed since the cursorCHECK(rows.items().size()==1&&rows.items()[0].dump()==row.dump());
    cases::Store loaded;bool kept=true;try{loaded.load(l.s.save());}catch(const std::exception&){kept=false;}CHECK(kept);
    if(kept){CHECK(loaded.read("bob",0,1,0,0,0,l.now).get("mules").dump()==rows.dump());CHECK(loaded.say("bob",different,l.now).status==409);}
    auto bad=fix;bad.set("id","m"+uuid+".1");CHECK(l.say("ann",bad).status==409);
    for(auto badId:{"c1","m0.0"}){bad=fix;bad.set("id",badId);CHECK(l.say("ann",bad).status==400);}
    for(auto item:{0ll,-1ll,4294967296ll}){bad=fix;bad.set("item",int64_t(item));CHECK(l.say("ann",bad).status==400);}
    bad=fix;bad.erase("amount");CHECK(l.say("ann",bad).status==400);bad.set("amount",-1);CHECK(l.say("ann",bad).status==400);
    auto claim=makeBody(1,"porter");claim.set("id",id);claim.set("amount",125.5);CHECK(l.say("ann",claim).status==200);
    row=l.feed().get("mules").items()[0];CHECK(row.get("round").integer()==1&&!row.has("item")&&!row.has("amount"));
    CHECK(l.say("bob",fix).status==409);fix.set("id","m"+uuid+".1");CHECK(l.say("bob",fix).status==409);
    l.now+=7200;fix.set("item",789);CHECK(l.say("bob",fix).status==200&&l.s.find(id)->holder=="ann");
    row=l.feed().get("mules").items()[0];CHECK(row.get("round").integer()==1&&row.get("item").integer()==789);
    loaded.load(l.s.save());CHECK(loaded.read("ann",0,1,0,0,3000,l.now).get("mules").dump()==l.feed().get("mules").dump());
}
static void muleRounds(){
    const std::string uuid="0123456789abcdef0123456789abcdef",id="m"+uuid+".0";
    Lab l;auto d=makeBody(1,"porter");d.set("id",id);d.erase("mission");auto ans=l.say("ann",d);
    CHECK(ans.status==200&&l.s.find(id)&&l.s.find(id)->holder=="ann");
    ans=l.say("bob",d);CHECK(ans.status==200&&ans.body.get("existing").boolean()&&l.s.find(id)->holder=="ann");
    auto rows=l.feed().get("mules");CHECK(rows.items().size()==1&&rows.items()[0].get("round").integer()==1&&rows.items()[0].get("restock_in").integer()==7200);
    auto next=d;next.set("id","m"+uuid+".1");CHECK(l.say("bob",next).status==409);
    for(auto bad:std::vector<std::string>{"m0.0","m"+uuid+".01","m"+uuid+".-1","m"+uuid+".4294967295","m"+uuid+".d0"}){auto n=d;n.set("id",bad);CHECK(l.say("bob",n).status==400);}
    cases::Store loaded;loaded.load(l.s.save());CHECK(loaded.read("bob",0,1,0,0,3000,l.now).get("mules").dump()==rows.dump());
    CHECK(loaded.say("bob",next,l.now,l.lookup()).status==409);
    l.now+=7200;CHECK(l.say("bob",next).status==200);
    // Old m cases and the round counter persist beyond the normal ten minute ended-case window.
    CHECK(l.move("ann",id,"gone").status==200);l.now+=601;l.s.maintain(l.now,0,l.lookup());CHECK(l.s.find(id));
    // Stolen case holder is the stable UUID, not an account or local actor id. Only a nearby game can land it.
    auto c=l.make("ann",2,"porter");auto put=makeBody();put.set("op","put");put.set("id",c);put.set("from",l.step(c,"put").get("from"));put.set("where","mule");put.set("carrier",uuid);
    CHECK(l.say("ann",put).status==200&&l.s.find(c)->holder==uuid&&l.s.find(c)->where=="mule");
    loaded.load(l.s.save());CHECK(loaded.find(c)&&loaded.find(c)->holder==uuid);
    put.set("from",l.step(c,"put").get("from"));put.set("where","ground");l.places["bob"].x=200;CHECK(l.say("bob",put).status==403);
    l.places["bob"].x=2;CHECK(l.say("bob",put).status==200&&l.s.find(c)->where=="ground");
    auto held=l.make("ann",3,"porter");put.set("id",held);put.set("from",l.step(held,"put").get("from"));put.set("where","mule");put.set("carrier",uuid);
    CHECK(l.say("ann",put).status==200);put.set("from",l.step(held,"put").get("from"));put.set("where","shelf");put.set("carrier","locker");put.set("x",2000);
    CHECK(l.say("ann",put).status==403&&l.s.find(held)->where=="mule");   // a place only named is no landing: it is within reach of the reporting porter
    put.set("x",100);   // the authority's porter is some way from its MULE, not at it
    CHECK(l.say("ann",put).status==200&&l.s.find(held)->where=="shelf");
    Policy policy;setPolicy(policy,"mule_restock_minutes=1");CHECK(policy.muleRestockMinutes==1);World w;w.setPolicy(policy);World back;back.restore(w.snapshot());CHECK(back.policy().muleRestockMinutes==1);
}

static Value generatedBody(const std::string& id){auto d=makeBody(1,"porter");d.set("id",id);d.erase("mission");return d;}
// A stolen case whose custodian has gone silent: the next game that reports the MULE takes it over and can land it.
static void muleCustody(){
    const std::string uuid="0123456789abcdef0123456789abcdef";
    Lab l;auto id=l.make("ann");auto put=l.step(id,"put");put.set("where","mule");put.set("carrier",uuid);put.set("x",0);put.set("y",0);put.set("z",0);put.set("area",1);
    CHECK(l.say("ann",put).status==200&&l.s.find(id)->custodian=="ann");
    l.places["cee"].x=5000;l.places["cee"].z=0;
    auto report=l.step(id,"put");report.set("where","mule");report.set("carrier",uuid);report.set("x",5000);report.set("y",0);report.set("z",0);report.set("area",1);
    CHECK(l.say("cee",report).status==403&&l.s.find(id)->custodian=="ann");   // the custodian is here and well: nobody far takes it over
    l.now+=700;for(auto& who:{"bob","cee"})l.places[who].seen=l.now;   // ann has not been seen for longer than case_absent_seconds
    l.s.maintain(l.now,l.absent,l.lookup());CHECK(l.s.find(id)->custodian.empty()&&l.s.find(id)->where=="mule");
    auto land=l.step(id,"put");land.set("where","ground");land.set("x",5000);land.set("y",0);land.set("z",0);land.set("area",1);
    CHECK(l.say("cee",land).status==403);   // without custody a landing is not accepted: the first report must name the MULE
    CHECK(l.say("cee",report).status==200&&l.s.find(id)->custodian=="cee");   // no 15 m check against the stale place
    CHECK(l.say("cee",land).status==200&&l.s.find(id)->where=="ground"&&l.s.find(id)->at.x==5000);
    cases::Store loaded;l.now=1000;Lab k;auto kid=k.make("ann");auto kp=k.step(kid,"put");kp.set("where","mule");kp.set("carrier",uuid);kp.set("x",0);kp.set("y",0);kp.set("z",0);kp.set("area",1);
    CHECK(k.say("ann",kp).status==200);k.now+=700;for(auto& who:{"bob","cee"})k.places[who].seen=k.now;k.s.maintain(k.now,k.absent,k.lookup());
    loaded.load(k.s.save());CHECK(loaded.find(kid)&&loaded.find(kid)->where=="mule"&&loaded.find(kid)->custodian.empty());   // a file saved without a custodian loads
}
// A put to mule must not turn into a take: a case leaves the MULE only within reach of the porter who reports it.
static void muleNoLongRange(){
    const std::string uuid="0123456789abcdef0123456789abcdef";
    Lab l;auto id=l.make("ann",1,"ground",100);l.places["bob"].x=240;   // 140 m from the case: it may be gathered
    auto toMule=l.step(id,"put");toMule.set("where","mule");toMule.set("carrier",uuid);toMule.set("x",700);toMule.set("y",0);toMule.set("z",0);toMule.set("area",1);
    CHECK(l.say("bob",toMule).status==200&&l.s.find(id)->custodian=="bob");
    for(auto dest:{"shelf","cart"}){
        auto out=l.step(id,"put");out.set("where",dest);out.set("carrier","locker");out.set("x",700);out.set("y",0);out.set("z",0);out.set("area",1);
        CHECK(l.say("bob",out).status==403&&l.s.find(id)->where=="mule");}
    auto beyond=l.step(id,"put");beyond.set("where","ground");beyond.set("x",900);beyond.set("y",0);beyond.set("z",0);beyond.set("area",1);
    CHECK(l.say("bob",beyond).status==403&&l.s.find(id)->where=="mule");   // far from the porter and from the MULE's last place
    auto away=l.step(id,"put");away.set("where","mule");away.set("carrier",uuid);away.set("x",800);away.set("y",0);away.set("z",0);away.set("area",1);
    CHECK(l.say("bob",away).status==403&&l.s.find(id)->at.x==700);   // a MULE 560 m from the reporting porter is not his to report
    auto dropped=l.step(id,"put");dropped.set("where","ground");dropped.set("x",260);dropped.set("y",0);dropped.set("z",0);dropped.set("area",1);
    CHECK(l.say("cee",dropped).status==403);                       // not the custodian, not near the MULE's last place
    CHECK(l.say("bob",dropped).status==200&&l.s.find(id)->where=="ground"&&l.s.find(id)->at.x==260);   // the authority's own landing works
    auto post=l.make("ann",7,"ground",300);auto up=l.step(post,"put");up.set("where","mule");up.set("carrier",uuid);up.set("x",300);up.set("y",0);up.set("z",0);up.set("area",1);
    CHECK(l.say("bob",up).status==200);auto shelf=l.step(post,"put");shelf.set("where","shelf");shelf.set("carrier","9");shelf.set("x",330);shelf.set("y",0);shelf.set("z",0);shelf.set("area",1);
    CHECK(l.say("bob",shelf).status==200&&l.s.find(post)->where=="shelf"&&l.s.find(post)->holder=="bob");   // delivery to a post, carrier 9
    // The MULE drops it where it walks, farther than MuleLandRange from the custodian's porter (live mf2: at its post, 173 m off):
    // on the ground near where the custodian last reported the MULE, only by the custodian.
    Lab m;auto walk=m.make("ann",1,"ground",100);
    auto took=m.step(walk,"put");took.set("where","mule");took.set("carrier",uuid);took.set("x",300);took.set("y",0);took.set("z",0);took.set("area",1);
    CHECK(m.say("bob",took).status==200&&m.s.find(walk)->custodian=="bob");
    auto there=m.step(walk,"put");there.set("where","ground");there.set("x",320);there.set("y",0);there.set("z",0);there.set("area",1);
    m.places["cee"].x=400;CHECK(m.say("cee",there).status==403);   // not the custodian, not within 15 m of the MULE
    CHECK(m.say("bob",there).status==200&&m.s.find(walk)->where=="ground"&&m.s.find(walk)->at.x==320);
}
// A MULE post is a place of the world, not a porter's storage: the MULE's authority lands a stolen case there (where post, no holder,
// the post's construction and slot as carrier), every game near it reads it, and whoever stands at the post takes it.
static void mulePost(){
    const std::string uuid="0123456789abcdef0123456789abcdef";
    Lab l;auto id=l.make("ann",1,"ground",100);l.places["bob"].x=240;
    auto put=[&](const std::string& me,const std::string& where,const std::string& carrier,double x){auto d=l.step(id,"put");d.set("where",where);d.set("carrier",carrier);d.set("x",x);d.set("y",0);d.set("z",0);d.set("area",1);return l.say(me,d);};
    CHECK(put("bob","mule",uuid,200).status==200&&l.s.find(id)->custodian=="bob");
    CHECK(put("bob","post","9",330).status==400&&put("bob","post","post-562",330).status==400&&put("bob","post","post-x-19",330).status==400);
    l.places["bob"].x=1000;   // bob walked on: the landing is checked against where the MULE was (its camp), not against him
    CHECK(put("bob","post","post-562-19",600).status==403&&l.s.find(id)->where=="mule");   // 400 m from the MULE's last place
    l.places["ann"].x=-100;CHECK(put("ann","post","post-562-19",330).status==403&&l.s.find(id)->where=="mule");   // not the custodian, 300 m from the MULE
    l.places["ann"].x=0;
    l.places["cee"].x=120;   // the game that runs the camp after a hand-over: near the MULE, may report its delivery, not a far one
    CHECK(put("cee","post","post-562-19",600).status==403&&put("cee","ground","",200).status==403&&l.s.find(id)->where=="mule");
    l.places["cee"].x=460;CHECK(put("cee","post","post-562-19",455).status==403&&l.s.find(id)->where=="mule");   // at that post, 260 m from the MULE
    l.places["cee"].x=6;
    CHECK(put("bob","post","post-562-19",330).status==200);
    auto c=l.s.find(id);CHECK(c->where=="post"&&c->holder.empty()&&c->carrier=="post-562-19"&&c->at.x==330&&c->custodian=="bob");
    for(auto who:{"ann","cee"})CHECK(has(l.feed(who).get("cases"),id));   // every game near it reads it, whoever reported it
    {   cases::Store loaded;loaded.load(l.s.save());CHECK(loaded.find(id)&&loaded.find(id)->where=="post"&&loaded.find(id)->carrier=="post-562-19");
        auto file=l.s.save();auto records=Value::array();for(auto e:file.get("records").items()){if(e.get("id").string()==id)e.set("carrier","locker");records.push(e);}file.set("records",records);
        bool threw=false;try{cases::Store bad;bad.load(file);}catch(const std::exception&){threw=true;}CHECK(threw);}   // a post holds by its post id only
    CHECK(l.move("cee",id,"take").status==403&&l.s.find(id)->where=="post");   // cee stands 324 m from it
    l.places["cee"].x=320;auto taken=l.move("cee",id,"take");
    CHECK(taken.status==200&&l.s.find(id)->where=="porter"&&l.s.find(id)->holder=="cee"&&l.s.find(id)->carrier.empty()&&l.s.find(id)->custodian.empty());
    CHECK(l.move("ann",id,"take").status==403&&l.s.find(id)->holder=="cee");   // one take: the next one finds it on cee's back
    // Only a MULE fills a post: a porter's own case never goes there, and a landing is within reach of the porter who reports it.
    auto own=l.make("ann",2,"porter");auto d=l.step(own,"put");d.set("where","post");d.set("carrier","post-562-19");d.set("x",0);d.set("y",0);d.set("z",0);d.set("area",1);
    CHECK(l.say("ann",d).status==403&&l.s.find(own)->where=="porter");
    auto lying=l.make("ann",3,"ground",100);auto far=l.step(lying,"put");far.set("where","post");far.set("carrier","post-562-19");far.set("x",330);far.set("y",0);far.set("z",0);far.set("area",1);
    CHECK(l.say("ann",far).status==403&&l.s.find(lying)->where=="ground");   // gathered and delivered between two reads, but 330 m from ann
    far.set("x",140);CHECK(l.say("ann",far).status==200&&l.s.find(lying)->where=="post"&&l.s.find(lying)->custodian=="ann");
    auto back=l.step(lying,"put");back.set("where","mule");back.set("carrier",uuid);back.set("x",140);back.set("y",0);back.set("z",0);back.set("area",1);
    CHECK(l.say("cee",back).status==403&&l.s.find(lying)->where=="post");   // cee is neither its custodian nor near it
    CHECK(l.say("ann",back).status==200&&l.s.find(lying)->where=="mule");    // a MULE takes it out of the post again
    // The camp changed hands: cee's game runs the MULE now, its porter 200 m from it, and reports the delivery ann's MULE never made.
    l.places["cee"].x=340;auto home=l.step(lying,"put");home.set("where","post");home.set("carrier","post-561-19");home.set("x",300);home.set("y",0);home.set("z",0);home.set("area",1);
    CHECK(l.say("cee",home).status==200&&l.s.find(lying)->where=="post"&&l.s.find(lying)->custodian=="cee"&&l.s.find(lying)->carrier=="post-561-19");
}
static std::string hex32(size_t n){char b[40];std::snprintf(b,sizeof b,"%032zx",n);return b;}
// Flood bounds: per-claimer cap, MULE counters, retired ids, and a done set of its own so story units are never pushed out.
static void floodBounds(){
    {   Lab l;l.absent=0;
        for(size_t i=0;i<cases::WorldPerPlayer;++i)CHECK(l.say("ann",generatedBody("g"+std::to_string(i+1)+".0")).status==200);
        CHECK(l.say("ann",generatedBody("g999999.0")).status==429);
        auto m=generatedBody("m"+hex32(5)+".0");CHECK(l.say("ann",m).status==429);   // MULE cases count toward the same cap
        CHECK(l.say("bob",generatedBody("g999999.0")).status==200);                 // another claimer is not held up
        CHECK(l.say("ann",generatedBody("g1.0")).status==200);                       // an id already there is still answered
        auto w=l.s.takeWarnings();CHECK(w.size()==1&&l.s.takeWarnings().empty());   // one line, not one per refused claim
        CHECK(l.move("ann","g1.0","gone").status==200);CHECK(l.say("ann",generatedBody("g999998.0")).status==200);   // an ended case frees room
    }
    {   Lab seed;seed.make();auto file=seed.s.save();auto mules=Value::array();
        for(size_t i=0;i<cases::MulesMax;++i){auto e=Value::object();e.set("uuid",hex32(i+1));e.set("round",1);e.set("restock",0);e.set("stamp",1);mules.push(e);}
        file.set("mules",mules);cases::Store full;full.load(file);
        CHECK(full.say("ann",generatedBody("m"+hex32(cases::MulesMax+1)+".0"),1000).status==429&&!full.find("m"+hex32(cases::MulesMax+1)+".0"));   // no counter for a new MULE
        CHECK(full.say("ann",generatedBody("m"+hex32(7)+".1"),1000).status==200);                                           // a known MULE's next round
        CHECK(full.takeWarnings().size()==1);
    }
    {   Lab seed;seed.make();auto file=seed.s.save(),retired=Value::array();auto proto=json::parse("{\"hash\":123,\"item\":456,\"life\":[1,2],\"x\":0,\"y\":0,\"z\":0,\"area\":1,\"where\":\"gone\",\"owner\":\"ann\",\"changed\":5}");
        const size_t n=cases::RetiredMax+5;
        for(size_t i=0;i<n;++i){auto e=proto;e.set("id","w"+hex32(i+1));e.set("stamp",uint64_t(i+2));retired.push(e);}
        file.set("retired",retired);file.set("version",uint64_t(n+5));cases::Store full;full.load(file);
        CHECK(full.retiredSize()==cases::RetiredMax);   // the oldest five are gone
        auto again=[&](size_t i){auto d=generatedBody("w"+hex32(i));return full.say("ann",d,1000).body.get("existing").boolean();};
        CHECK(!again(1)&&again(n)&&again(6));
    }
    {   Lab seed;seed.make();auto file=seed.s.save(),records=Value::array();auto proto=file.get("records").items()[0];
        const size_t n=cases::WorldDoneMax+10;
        auto unit=proto;unit.set("id","u1.0");unit.set("unit",0);unit.set("mission",1);unit.set("where","delivered");unit.set("holder","");unit.set("made",0);unit.set("changed",0);unit.set("stamp",uint64_t(1));records.push(unit);   // the oldest done case of all
        for(size_t i=0;i<n;++i){auto e=proto;e.set("id","g"+std::to_string(i+1)+".0");e.set("where","gone");e.set("holder","");e.set("made",int64_t(i+1));e.set("changed",int64_t(i+1));e.set("stamp",uint64_t(i+2));records.push(e);}
        file.set("records",records);file.set("refs",Value::array());file.set("counter",uint64_t(0));file.set("version",uint64_t(n+5));file.set("floor",uint64_t(0));file.set("removed",Value::array());
        cases::Store full;full.load(file);auto feed=full.read("ann",0,1,0,0,3000,1000);(void)feed;
        CHECK(full.find("u1.0")&&full.find("u1.0")->where=="delivered");   // flooded ended g cases never push a delivered story unit out
        CHECK(full.size()==cases::WorldDoneMax+1&&!full.find("g1.0")&&full.find("g"+std::to_string(n)+".0"));
    }
    {   Lab l;const std::string a=hex32(1),b=hex32(2);auto d=generatedBody("m"+a+".0");CHECK(l.say("ann",d).status==200);
        auto first=l.feed("bob");CHECK(first.get("mules").items().size()==1);auto cursor=uint64_t(first.get("version").integer());
        d=generatedBody("m"+b+".0");CHECK(l.say("ann",d).status==200);
        auto delta=l.feed("bob",cursor);CHECK(delta.get("mules").items().size()==1&&delta.get("mules").items()[0].get("uuid").string()==b);   // only the MULE that changed
        CHECK(l.feed("bob",uint64_t(delta.get("version").integer())).get("mules").items().empty());
        CHECK(l.feed("bob").get("mules").items().size()==2);                                                                                     // a full read has them all
        cases::Store loaded;loaded.load(l.s.save());CHECK(loaded.read("bob",0,1,0,0,3000,l.now).get("mules").items().size()==2);
    }
}
// A MULE's theft from the ground is reported by a game whose porter may stand well off the camp (live mcs1: 155 m, refused by the old
// 150 m rule): within MuleGatherRange it is taken, beyond it refused and nothing changes.
static void muleGround(){
    const std::string uuid="0123456789abcdef0123456789abcdef";
    for(double distance:{150.,155.,450.,600.}){
        Lab l;auto id=l.make("ann",1,"ground",100);l.places["bob"].x=100+distance;
        auto put=l.step(id,"put");put.set("where","mule");put.set("carrier",uuid);
        put.set("x",700);put.set("y",0);put.set("z",0);put.set("area",1);
        const auto before=l.s.save().dump();auto answer=l.say("bob",put);
        if(distance<cases::MuleGatherRange){
            CHECK(answer.status==200&&l.s.find(id)->where=="mule"&&l.s.find(id)->holder==uuid&&l.s.find(id)->custodian=="bob");
            CHECK(l.s.find(id)->carrier.empty()&&l.s.find(id)->at.x==700);
        }else CHECK(answer.status==403&&l.s.save().dump()==before);
    }
}
// A job's crates belong to a run: they are there for as long as anybody is in it, and go with the last one out, off a back too.
static void jobCrates(){
    auto body=[](int ref,int64_t run,const std::string& where="ground",double x=0){auto d=makeBody(ref,where,x);d.set("job",run);return d;};
    auto id=[](const cases::Answer& a){CHECK(a.status==200);return a.body.get("case").get("id").string();};
    {   Lab l;const auto own=l.make("ann",50);l.s.playing("bob",7,0,l.now);
        auto a=l.say("ann",body(1,7));CHECK(a.body.get("case").get("job").integer()==7&&!l.s.find(own)->job);
        const auto one=id(a),far=id(l.say("ann",body(2,7,"ground",900))),other=id(l.say("cee",body(3,8)));
        CHECK(l.move("bob",one,"take").status==200);
        l.s.playing("ann",0,0,l.now);                                  // who made them is out of it first (a race, say): they stay
        CHECK(l.s.find(one)->where=="porter"&&l.s.find(far)->where=="ground");
        l.s.playing("bob",7,0,l.now);CHECK(l.s.find(far)->where=="ground");
        l.s.playing("bob",0,0,l.now);                                  // and the last one
        CHECK(l.s.find(one)->where=="gone"&&l.s.find(one)->holder.empty()&&l.s.find(far)->where=="gone");
        CHECK(l.s.find(own)->where=="ground"&&l.s.find(other)->where=="ground");   // no other run's, and nothing that is no job's
        CHECK(has(l.feed("bob").get("cases"),one));}
    // Another start is another run and ends the crates of the last: only by whoever began it, or by another once they are out of it.
    {   Lab l;l.s.playing("bob",7,500,l.now);l.s.playing("cee",7,0,l.now);const auto one=id(l.say("ann",body(1,7)));
        l.s.playing("cee",7,900,l.now);l.s.playing("bob",7,500,l.now);CHECK(l.s.find(one)->where=="ground");
        l.s.playing("bob",7,900,l.now);CHECK(l.s.find(one)->where=="gone");const auto two=id(l.say("ann",body(2,7)));
        l.s.playing("bob",0,0,l.now);CHECK(l.s.find(two)->where=="ground");l.s.playing("cee",7,1200,l.now);CHECK(l.s.find(two)->where=="gone");}
    // He who leaves with one on his back leaves it where he stood, for those who go on; so does one whose game is gone.
    {   Lab l;l.s.playing("bob",7,0,l.now);l.s.playing("cee",7,0,l.now);const auto one=id(l.say("ann",body(1,7))),two=id(l.say("ann",body(2,7)));
        CHECK(l.move("bob",one,"take").status==200&&l.move("cee",two,"take").status==200);
        l.places["bob"].x=40;l.s.maintain(l.now,l.absent,l.lookup());l.s.playing("bob",9,0,l.now);
        CHECK(l.s.find(one)->where=="ground"&&l.s.find(one)->holder.empty()&&l.s.find(one)->at.x==40&&l.s.find(two)->where=="porter");
        const auto pass=[&](int64_t seconds,bool ann){l.now+=seconds;for(auto& w:l.places)w.second.seen=l.now;if(ann)l.s.playing("ann",7,0,l.now);l.s.maintain(l.now,l.absent,l.lookup());};
        const auto has2=[&](const char* where,const char* who){return l.s.find(two)->where==where&&l.s.find(two)->holder==who;};
        pass(cases::JobIdleSeconds-1,true);CHECK(has2("porter","cee"));pass(1,true);CHECK(has2("ground","")&&l.s.find(two)->at.x==6&&l.s.find(one)->where=="ground");
        // He was only out of reach: his again when nobody took it meanwhile; else it is theirs, on their back or where they set it down.
        l.s.playing("cee",7,0,l.now);CHECK(has2("porter","cee")&&!l.s.find(two)->dropped);
        pass(cases::JobIdleSeconds,true);CHECK(has2("ground",""));CHECK(l.move("ann",two,"reserve").status==200);l.s.playing("cee",7,0,l.now);CHECK(has2("ground",""));CHECK(l.move("ann",two,"take").status==200);
        pass(cases::JobIdleSeconds,true);l.s.playing("cee",7,0,l.now);CHECK(has2("porter","ann"));
        auto put=l.step(two,"put");put.set("where","ground");put.set("x",2);put.set("y",0);put.set("z",0);put.set("area",1);CHECK(l.say("ann",put).status==200);
        pass(cases::JobIdleSeconds,true);l.s.playing("cee",7,0,l.now);CHECK(has2("ground",""));
        // All of them out of reach (the server's own connection, say): the run is not over by that for a good while.
        CHECK(l.move("ann",two,"take").status==200);const auto where=[&](const std::string& c){const auto* is=l.s.find(c);return is?is->where:std::string("nowhere");};
        pass(cases::JobOverSeconds-1,false);CHECK(where(one)=="ground"&&where(two)!="gone"&&where(two)!="nowhere");
        pass(1,false);CHECK(where(one)=="gone"&&where(two)=="gone");}
    // One a MULE took, which only his game runs: he leaves the run or is not heard of, and it lies where the MULE was; not anybody's again by that.
    for(bool idle:{false,true}){Lab l;l.s.playing("ann",7,0,l.now);l.s.playing("bob",7,0,l.now);const auto one=id(l.say("ann",body(1,7)));
        auto put=l.step(one,"put");put.set("where","mule");put.set("carrier","0123456789abcdef0123456789abcdef");put.set("x",30);put.set("y",0);put.set("z",0);put.set("area",1);CHECK(l.say("bob",put).status==200&&l.s.find(one)->custodian=="bob");
        l.s.playing("ann",0,0,l.now);l.s.playing("ann",7,0,l.now);CHECK(l.s.find(one)->where=="mule");   // not his MULE
        if(idle){l.now+=cases::JobIdleSeconds;l.s.playing("ann",7,0,l.now);l.s.maintain(l.now,l.absent,l.lookup());}else l.s.playing("bob",0,0,l.now);
        CHECK(l.s.find(one)->where=="ground"&&l.s.find(one)->holder.empty()&&l.s.find(one)->custodian.empty()&&l.s.find(one)->at.x==30);
        l.s.playing("bob",7,0,l.now);CHECK(l.s.find(one)->where=="ground");}
    // One who never comes back is out of it in the end, and the last one with him.
    {   Lab l;l.s.playing("bob",7,0,l.now);const auto one=id(l.say("ann",body(1,7)));l.now+=300;l.s.playing("bob",7,0,l.now);l.now+=300;l.s.maintain(l.now,l.absent,l.lookup());
        CHECK(l.s.find(one)->where=="ground");l.s.playing("bob",0,0,l.now);CHECK(l.s.find(one)->where=="gone");}
    // A load: what he carries of his run is matched as ever. One who is in no run (his game started again), or in another, has none of its
    // crates: what his save has on his back may be his own, and is never taken for one.
    {   Lab l;l.s.playing("bob",7,0,l.now);const auto one=id(l.say("ann",body(1,7,"porter")));cases::Store kept;kept.load(l.s.save());
        const auto hello=[&](cases::Store& s,int64_t run,const std::string& tag=""){auto d=parse("{\"op\":\"hello\",\"held\":[{\"hash\":123,\"life\":[1,2]}]}");
            if(!tag.empty()){auto e=d.get("held").items()[0];e.set("tag",tag);auto held=Value::array();held.push(e);d.set("held",held);}
            if(run>=0)d.set("job",run);
            const auto a=s.say("ann",d,l.now,l.lookup(),l.absent);return a.status==200?a.body.get("answers").items()[0].get("do").string():std::to_string(a.status);};
        CHECK(hello(l.s,7)=="keep"&&hello(l.s,-1)=="keep"&&hello(l.s,7,one)=="keep"&&l.s.find(one)->holder=="ann");
        CHECK(hello(l.s,0)=="adopt"&&l.s.find(one)->where=="ground"&&hello(l.s,0,one)=="remove"&&hello(l.s,8)=="adopt"&&l.s.find(one)->where=="ground");
        cases::Store again;again.load(kept.save());CHECK(hello(kept,7)=="keep"&&hello(again,-1)=="adopt"&&again.find(one)->where=="porter"&&hello(again,-1,one)=="remove");
        CHECK(hello(again,0x100000000ll)=="400");}
    // Saved with its run. A server that starts again waits for the games to name it, as one that never heard of anybody in it does.
    {   Lab l;const auto one=id(l.say("ann",body(1,7))),two=id(l.say("cee",body(2,8)));l.now+=5000;
        cases::Store back;back.load(l.s.save());CHECK(back.find(one)->job==7&&back.find(one)->where=="ground");
        back.maintain(l.now,l.absent,l.lookup());CHECK(back.find(one)->where=="ground");
        back.playing("bob",7,0,l.now+30);back.maintain(l.now+30,l.absent,l.lookup());const int64_t over=l.now+cases::JobOverSeconds;
        back.maintain(over-1,l.absent,l.lookup());CHECK(back.find(two)->where=="ground");back.maintain(over,l.absent,l.lookup());CHECK(back.find(one)->where=="ground"&&back.find(two)->where=="gone");
        back.maintain(over+29,l.absent,l.lookup());CHECK(back.find(one)->where=="ground");back.maintain(over+30,l.absent,l.lookup());CHECK(back.find(one)->where=="gone");}
    // The one who started it names the run again after the server's restart: they are still that run's. Coming back into it he takes nothing from it (he says
    // no start then); another start of his is another run, over a restart too.
    {   Lab l;const auto start=[&](cases::Store& s,int64_t at,int64_t now){s.playing("ann",7,at,now);};auto d=body(1,7);d.set("start",100);
        l.s.playing("bob",7,0,l.now);const auto one=id(l.say("ann",d));cases::Store back;back.load(l.s.save());start(back,100,l.now+5);CHECK(back.find(one)->where=="ground");
        back.playing("bob",7,0,l.now+6);back.playing("ann",0,0,l.now+7);start(back,0,l.now+8);CHECK(back.find(one)->where=="ground");
        cases::Store more;more.load(back.save());more.playing("bob",7,0,l.now+9);start(more,200,l.now+10);CHECK(more.find(one)->where=="gone");}
    // The same player starts the same job again: the same number, and the last run's crates are not this one's (a friend's game that never said it was out).
    // His first crate may be said before his first read.
    {   Lab l;const auto made=[&](int ref,int64_t at){auto d=body(ref,7);d.set("start",at);return id(l.say("ann",d));};
        l.s.playing("bob",7,0,l.now);const auto one=made(1,100),two=made(2,200),three=made(3,200);l.s.playing("ann",7,200,l.now);
        CHECK(l.s.find(one)->where=="gone"&&l.s.find(two)->where=="ground"&&l.s.find(three)->where=="ground");
        // Not heard of for a while and back in the same run: nothing is taken from it.
        for(int i=0;i<3;++i){l.now+=30;l.s.playing("bob",7,0,l.now);l.s.maintain(l.now,l.absent,l.lookup());}
        l.s.playing("ann",7,200,l.now);CHECK(l.s.find(two)->where=="ground"&&l.s.find(three)->where=="ground");}
    // Each crate of the job once in a run, made by whoever is near its place first: the next one has that one's.
    {   Lab l;const auto crate=[&](int ref,int k,const char* where="ground"){auto d=body(ref,7,where);d.set("crate",k);return d;};
        const auto refused=[](const cases::Answer& a){return a.status==409&&a.body.get("code").string()=="crate-gone";};
        l.s.playing("bob",7,0,l.now);const auto one=id(l.say("ann",crate(1,1)));auto again=l.say("bob",crate(1,1));
        CHECK(id(again)==one&&again.body.get("existing").boolean()&&again.body.get("case").get("crate").integer()==1&&l.s.find(one)->creator=="ann");
        const auto two=id(l.say("bob",crate(2,2)));CHECK(two!=one&&l.s.find(two)->creator=="bob");
        CHECK(l.move("ann",two,"take").status==200);CHECK(id(l.say("bob",crate(3,2)))==two&&l.s.find(two)->holder=="ann");   // on her back by now: it is that one all the same
        // One that is gone is not made again; the server's restart and the end of its record change nothing.
        CHECK(l.move("ann",two,"gone").status==200&&refused(l.say("bob",crate(4,2)))&&refused(l.say("ann",crate(5,2))));
        for(int i=0;i<12;++i){l.now+=59;for(auto& w:l.places)w.second.seen=l.now;l.s.playing("ann",7,0,l.now);l.s.playing("bob",7,0,l.now);l.s.maintain(l.now,l.absent,l.lookup());}
        CHECK(!l.s.find(two)&&refused(l.say("bob",crate(6,2))));cases::Store back;back.load(l.s.save());CHECK(refused(back.say("bob",crate(7,2),l.now,l.lookup())));
        // Which have been made is told, the lost one too; a run nobody has heard of has none.
        const auto made=[&](cases::Store& s,uint32_t run){std::string t;const auto v=s.madeOf(run);for(auto& n:v.items())t+=std::to_string(n.integer())+" ";return t;};CHECK(made(l.s,7)=="1 2 "&&made(back,7)=="1 2 "&&made(l.s,8).empty());
        // Those who are in the run see its crates however far away they lie; nobody else does, and he does not any more once he is out of it.
        const auto sees=[&](const char* who,double x){const auto v=l.s.read(who,0,l.s.find(one)->at.area,x,l.s.find(one)->at.z,300,l.now,l.lookup());for(auto& c:v.get("cases").items())if(c.get("id").string()==one)return true;return false;};
        CHECK(sees("bob",9000)&&!sees("cat",9000)&&sees("cat",l.s.find(one)->at.x));l.s.playing("bob",0,0,l.now);CHECK(!sees("bob",9000));l.s.playing("bob",7,0,l.now);
        // The next run has them all anew.
        l.s.playing("ann",0,0,l.now);l.s.playing("bob",0,0,l.now);CHECK(l.s.find(one)->where=="gone");
        for(int k=1;k<4;++k){const auto n=id(l.say("ann",crate(8+k,k)));CHECK(n!=one&&n!=two&&l.s.find(n)->where=="ground");}
        CHECK(id(l.say("ann",crate(20,1000)))!="");for(int64_t k:{0,1001,-1})CHECK(l.say("ann",crate(21,int(k))).status==400);
        auto none=makeBody(22);none.set("crate",1);CHECK(l.say("ann",none).status==400);none=body(23,7);none.set("start",-1);CHECK(l.say("ann",none).status==400);}
    {Lab l;for(int64_t run:{int64_t(0),int64_t(-1),int64_t(0x100000000ll)})CHECK(l.say("ann",body(1,run)).status==400);auto d=makeBody(1);d.set("job","7");CHECK(l.say("ann",d).status==400);}
}
int main(){ownThings();lyingCopies();carriedInSave();jobCrates();firstHello();joinerRule();joinerAside();joinerAsk();muleFix();mapCargo();muleRounds();muleGround();muleCustody();muleNoLongRange();mulePost();floodBounds();storagePlaces();giveByRelay();moves();units();unitsFar();refusals();leases();release();absence();feedAndSave();placedAgain();amounts();groundLife();caps();generated();http();if(failures){std::fprintf(stderr,"%u cases oracle failures\n",failures);return 1;}std::puts("cases tests passed");return 0;}
