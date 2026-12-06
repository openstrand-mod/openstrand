// The world server's core (world.h): sign-in, sessions, objects shared between players but never echoed to their
// builder, owner-only changes, caps, and the saved document.
#include "world.h"
#include <cstdio>
using namespace world;
unsigned failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"world oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
static std::string tokenOf(const Reply& r){return json::parse(r.body).get("session").get("token").string();}
int main(){
    // JSON: 64-bit integers survive, order is kept, bad input throws.
    auto v=json::parse("{\"lgd\":63808112823144242,\"a\":[1,-2,3.5,true,null],\"s\":\"x\\\"y\\u0041\"}");
    CHECK(v.get("lgd").integer()==63808112823144242ll);CHECK(v.get("a").items().size()==5);CHECK(v.get("s").string()=="x\"yA");
    CHECK(v.dump()=="{\"lgd\":63808112823144242,\"a\":[1,-2,3.5,true,null],\"s\":\"x\\\"yA\"}");
    for(const char* bad:{"{","[1,]","{\"a\":1}x","\"\\q\"","{\"a\" 1}","nul",""}){bool threw=false;try{json::parse(bad);}catch(const std::exception&){threw=true;}CHECK(threw);}
    {std::string deep(100,'[');bool threw=false;try{json::parse(deep);}catch(const std::exception&){threw=true;}CHECK(threw);}
    // The game's request envelope.
    CHECK(unwrap("{\"data\":\"{\"rn\":4, \"ct\":17}\"}")=="{\"rn\":4, \"ct\":17}");CHECK(unwrap("{\"q\":1}")=="{\"q\":1}");CHECK(unwrap("")=="");
    unsigned n=0;World w([&n]{return "token"+std::to_string(++n);});
    CHECK(playerId("a").size()==32&&playerId("a").compare(0,5,"zygo_")==0&&playerId("a")==playerId("a")&&playerId("a")!=playerId("b"));
    auto a=w.signIn("steam-a","Ann","http://127.0.0.1:1/g");CHECK(a.status==200);
    auto ja=json::parse(a.body);CHECK(ja.get("user").get("id").string()==playerId("steam-a"));CHECK(ja.get("session").get("gateway").string()=="http://127.0.0.1:1/g");
    auto ta=tokenOf(a),tb=tokenOf(w.signIn("steam-b","Bob","g"));CHECK(ta!=tb);
    CHECK(w.signIn("","x","g").status==400);CHECK(w.signIn(std::string(MaxKeyBytes+1,'k'),"x","g").status==400);
    // A call needs a session.
    CHECK(w.call("nobody","getVersion","",1).status==401);
    CHECK(w.call("nobody","createObject","{\"t\":\"l\",\"q\":5}",1).status==401);CHECK(w.objects()==0);
    auto ver=json::parse(w.call(ta,"getVersion","",1).body);CHECK(ver.get("major").integer()==0&&ver.get("minor").integer()==12);
    // Ann builds; Bob finds it in that area, Ann does not get her own back, another area is empty.
    auto made=w.call(ta,"createObject","{\"data\":\"{\"x\":1,\"y\":2,\"m\":3,\"t\":\"l\",\"px\":10,\"py\":20,\"pz\":30,\"rx\":0,\"ry\":90,\"rz\":0,\"q\":226,\"lp\":0}\"}",100);
    CHECK(made.status==200);auto obj=json::parse(made.body);auto id=obj.get("id").string();
    CHECK(id.size()==13&&id[0]=='l');   // the game reads the kind from the id's first letter
    CHECK(w.call(ta,"createObject","{\"t\":\"ladder\",\"q\":226}",100).status==400);CHECK(w.call(ta,"createObject","{\"t\":\"L\",\"q\":226}",100).status==400);
    {auto other=json::parse(w.call(ta,"createObject","{\"t\":\"e\",\"q\":7}",100).body).get("id").string();CHECK(other.size()==13&&other[0]=='e'&&other.substr(1)!=id.substr(1));
     CHECK(w.call(ta,"deleteObject","{\"id\":\""+other+"\"}",100).status==200);}
    CHECK(!id.empty()&&obj.get("c").string()==playerId("steam-a")&&obj.get("l").items().size()==3&&obj.get("l").items()[1].integer()==20&&obj.get("ut").integer()==100);
    auto find=[&](const std::string& token,const char* body){return json::parse(w.call(token,"findQpidObjects",body,200).body).get("n").get("oa").items().size();};
    CHECK(find(tb,"{\"q\":226,\"o\":{\"ct\":{\"l\":5}}}")==1);
    CHECK(find(ta,"{\"q\":226,\"o\":{\"ct\":{\"l\":5}}}")==0);
    CHECK(find(tb,"{\"q\":227,\"o\":{\"ct\":{\"l\":5}}}")==0);
    CHECK(find(tb,"{\"q\":226,\"o\":{\"ct\":{\"l\":0}}}")==0);    // no more than asked
    CHECK(find(tb,"{\"q\":226,\"o\":{\"ct\":{\"b\":5}}}")==0);    // not a type that was asked for
    // Only the builder changes or removes it.
    CHECK(w.call(tb,"deleteObject","{\"id\":\""+id+"\"}",300).status==403);CHECK(w.objects()==1);
    CHECK(w.call(tb,"updateObject","{\"id\":\""+id+"\",\"ci\":{\"cp\":1,\"col\":2}}",300).status==403);
    CHECK(w.call(tb,"sendLike","{\"oid\":\""+id+"\",\"lp\":3,\"lp2\":0}",300).status==200);
    CHECK(w.call(tb,"sendLike","{\"oid\":\""+id+"\",\"lp\":-5}",300).status==400);
    {auto got=json::parse(w.call(tb,"getQpidObjects","{\"ids\":[\""+id+"\"]}",300).body).get("n").get("oa");CHECK(got.items().size()==1&&got.items()[0].get("lp").integer()==3);}
    // Likes: Bob's like reaches Ann's history once (not Bob's, not again after `since`, not for a like of her own).
    auto history=[&](const std::string& token,const char* body){return json::parse(w.call(token,"getLikeHistory",body,900).body).get("like_histories");};
    {auto h=history(ta,"{\"uid\":\"\",\"since\":0}");CHECK(h.items().size()==1);
     if(h.items().size()==1){auto& e=h.items()[0];CHECK(e.get("oid").string()==id&&e.get("uid").string()==playerId("steam-b")&&e.get("lp").integer()==3&&e.get("t").integer()==300&&e.get("sc").integer()==1);}}
    CHECK(history(tb,"{\"uid\":\"\",\"since\":0}").items().empty());
    CHECK(history(ta,"{\"uid\":\"\",\"since\":300}").items().empty());
    CHECK(w.call(ta,"sendLike","{\"oid\":\""+id+"\",\"lp\":1}",350).status==200);CHECK(history(ta,"{\"since\":0}").items().size()==1);
    // A new sign-in ends the old session of that player; the player stays the same.
    auto ta2=tokenOf(w.signIn("steam-a","Ann","g"));CHECK(w.call(ta,"getVersion","",1).status==401);CHECK(w.playerOf(ta2)==playerId("steam-a"));
    // The saved document restores everything, sessions included.
    auto saved=w.snapshot();World r([]{return std::string("fresh");});r.restore(json::parse(saved.dump()));
    CHECK(r.objects()==1&&r.playerOf(ta2)==playerId("steam-a")&&r.snapshot().dump()==saved.dump());
    CHECK(json::parse(r.call(tb,"findQpidObjects","{\"q\":226,\"o\":{\"ct\":{\"l\":5}}}",200).body).get("n").get("oa").items().size()==1);   // found in its area after a restart
    {bool threw=false;try{r.restore(json::parse("{\"format\":3}"));}catch(const std::exception&){threw=true;}CHECK(threw);}
    CHECK(w.call(ta2,"deleteObject","{\"id\":\""+id+"\"}",400).status==200);CHECK(w.objects()==0);
    CHECK(w.call(ta2,"createObject","not json",1).status==400);
    // A structure the game already has an id for, sent again with it (README "An object's own id"): the id is kept when
    // it has the game's shape and is free, the same object again is no second one, another player's id is refused.
    {unsigned k=0;World o([&k]{return "o"+std::to_string(++k);});auto ann=tokenOf(o.signIn("steam-a","Ann","g")),bob=tokenOf(o.signIn("steam-b","Bob","g"));
     const std::string old="bK3v9QmZ0aB1c",bobId=playerId("steam-b");
     auto body=[&](const std::string& id){return "{\"t\":\"b\",\"q\":226,\"px\":1,\"py\":2,\"pz\":3,\"st\":\"30\",\"id\":\""+id+"\",\"tags\":[\"ps4\"],"
         "\"mt\":[{\"c\":\"\",\"t\":0,\"mat\":[0,0,1000,0,0,0]},{\"c\":\"acct-original\",\"t\":0,\"mat\":[5]},{\"c\":\""+bobId+"\",\"t\":0,\"mat\":[7]}],"
         "\"rmt\":[{\"c\":\"acct-other\",\"rmat\":[1]}]}";};
     auto r=o.call(ann,"createObject",body(old),10);CHECK(r.status==200&&json::parse(r.body).get("id").string()==old&&o.objects()==1);
     r=o.call(ann,"createObject",body(old),20);CHECK(r.status==200&&json::parse(r.body).get("id").string()==old&&json::parse(r.body).get("ut").integer()==10&&o.objects()==1);
     CHECK(o.call(bob,"createObject",body(old),30).status==403&&o.objects()==1);
     for(const char* bad:{"lK3v9QmZ0aB1c","BK3v9QmZ0aB1c","bK3v9QmZ0aB1","bK3v9QmZ0aB1cc","bK3v9QmZ-aB1c",""})CHECK(o.call(ann,"createObject",body(bad),40).status==400);
     CHECK(o.objects()==1&&json::parse(o.call(ann,"createObject","{\"t\":\"b\",\"q\":226}",40).body).get("id").string()!=old&&o.objects()==2);
     // Bob is handed it under that id, with the original service's accounts taken out of its materials (amounts and
     // tags kept; the builder's own entry and a player of this world stay as they were).
     auto got=json::parse(o.call(bob,"findQpidObjects","{\"q\":226,\"o\":{\"ct\":{\"b\":5}}}",50).body).get("n").get("oa");
     const json::Value* x=nullptr;for(auto& g:got.items())if(g.get("id").string()==old)x=&g;CHECK(x!=nullptr);
     if(x){auto& mt=x->get("mt").items();auto& rmt=x->get("rmt").items();
         CHECK(mt.size()==3&&mt[0].get("c").string()==""&&mt[1].get("c").string()==""&&mt[1].get("mat").items()[0].integer()==5&&mt[2].get("c").string()==bobId);
         CHECK(rmt.size()==1&&rmt[0].get("c").string()==""&&x->get("tags").items().size()==1&&x->get("tags").items()[0].string()=="ps4");}
     // Stored so too: the world file has neither account, nor the id field in the body.
     auto saved=o.snapshot().dump();CHECK(saved.find("acct-original")==std::string::npos&&saved.find("acct-other")==std::string::npos&&saved.find("\"st\":\"30\",\"id\"")==std::string::npos);
     // An object stored before this (an older world file) is handed without them as well.
     const std::string kept="{\"c\":\"\",\"rmat\":[1]}";auto at=saved.find(kept);CHECK(at!=std::string::npos);
     if(at!=std::string::npos){saved.replace(at,kept.size(),"{\"c\":\"acct-older\",\"rmat\":[1]}");World back([]{return std::string("b");});back.restore(json::parse(saved));
         auto again=json::parse(back.call(bob,"getQpidObjects","{\"ids\":[\""+old+"\"]}",60).body).get("n").get("oa");
         CHECK(again.items().size()==1&&again.items()[0].get("rmt").items()[0].get("c").string()==""&&back.snapshot().dump().find("acct-older")!=std::string::npos);}}
    // What one stranger's client may send (a public server): a body of many small values, a big body, a big object, a
    // long or repeated id list. None of them gets an answer that costs the server many times its size.
    {unsigned k=0;World o([&k]{return "x"+std::to_string(++k);});auto ann=tokenOf(o.signIn("steam-a","Ann","g")),bob=tokenOf(o.signIn("steam-b","Bob","g"));
     auto values=[](size_t count){std::string t="[";for(size_t i=0;i<count;++i)t+=i?",0":"0";return t+"]";};
     {bool threw=false;try{json::parseBody(values(json::Parser::MaxBodyValues));}catch(const std::exception&){threw=true;}CHECK(threw);}   // the array counts too
     {bool threw=false;try{json::parseBody(values(json::Parser::MaxBodyValues-1));}catch(const std::exception&){threw=true;}CHECK(!threw);}
     CHECK(json::parse(values(json::Parser::MaxBodyValues)).items().size()==json::Parser::MaxBodyValues);   // our own files and answers: no value cap
     CHECK(o.call(ann,"getQpidObjects","{\"ids\":"+values(json::Parser::MaxBodyValues)+"}",1).status==400);
     CHECK(o.call(ann,"findQpidObjects","{\"q\":1,\"pad\":\""+std::string(MaxGatewayBodyBytes,'a')+"\"}",1).status==413);
     CHECK(o.call("nobody","findQpidObjects",std::string(MaxGatewayBodyBytes+1,' '),1).status==401);   // no session comes first still
     // An object: at most MaxObjectPostBytes of data, made or changed.
     const std::string pad(MaxObjectPostBytes,'p');
     CHECK(o.call(ann,"createObject","{\"t\":\"l\",\"q\":226,\"pad\":\""+pad+"\"}",1).status==413&&o.objects()==0);
     auto made=o.call(ann,"createObject","{\"t\":\"l\",\"q\":226,\"si\":{\"a\":1}}",1);CHECK(made.status==200);const auto id=json::parse(made.body).get("id").string();
     CHECK(o.call(ann,"updateObject","{\"id\":\""+id+"\",\"ci\":{\"pad\":\""+pad+"\"}}",2).status==413);
     CHECK(o.snapshot().dump().find(pad)==std::string::npos);
     CHECK(o.call(ann,"updateObject","{\"id\":\""+id+"\",\"ci\":{\"cp\":1}}",2).status==200);
     // Ids: each once, at most MaxRefreshIds (getQpidObjects), MaxLookupIds (lookup), MaxReverseLookupIds (reverseLookup).
     auto repeated=[](const std::string& v,size_t count){std::string t="[";for(size_t i=0;i<count;++i)t+=(i?",\"":"\"")+v+"\"";return t+"]";};
     CHECK(json::parse(o.call(bob,"getQpidObjects","{\"ids\":"+repeated(id,1000)+"}",3).body).get("n").get("oa").items().size()==1);
     CHECK(json::parse(o.call(bob,"lookup","{\"ids\":"+repeated(playerId("steam-a"),1000)+"}",3).body).get("users").items().size()==1);
     CHECK(json::parse(o.call(bob,"reverseLookup","{\"bs\":"+repeated("steam-a",1000)+"}",3).body).get("users").items().size()==1);
     std::string many="[";for(size_t i=0;i<MaxRefreshIds;++i)many+="\"lNOSUCHOBJ"+std::to_string(100+i)+"\",";many+="\""+id+"\"]";
     CHECK(json::parse(o.call(bob,"getQpidObjects","{\"ids\":"+many+"}",3).body).get("n").get("oa").items().empty());
     std::string friends="[";for(size_t i=0;i<MaxReverseLookupIds;++i)friends+="\"f"+std::to_string(i)+"\",";friends+="\"steam-a\"]";
     CHECK(json::parse(o.call(bob,"reverseLookup","{\"bs\":"+friends+"}",3).body).get("users").items().empty());
     // A world whose file came to FullWorldFileBytes takes no new object until it is smaller again; changes still go.
     o.noteFileBytes(FullWorldFileBytes);CHECK(o.full()&&o.call(ann,"createObject","{\"t\":\"l\",\"q\":226}",4).status==403&&o.objects()==1);
     CHECK(o.call(ann,"updateObject","{\"id\":\""+id+"\",\"ci\":{\"cp\":2}}",4).status==200);
     o.noteFileBytes(FullWorldFileBytes-1);CHECK(!o.full()&&o.call(ann,"createObject","{\"t\":\"l\",\"q\":226}",5).status==200);
     // A real beyond 64 bits (1e300) is the largest integer, not undefined behaviour.
     CHECK(json::parse("1e300").integer()==INT64_MAX&&json::parse("-1e300").integer()==INT64_MIN&&json::parse("2.9").integer()==2);}
    // A world restored over another with as many players: its players are found by id (lookup), the old ones not.
    {unsigned k=0;World one([&k]{return "r"+std::to_string(++k);}),two([&k]{return "s"+std::to_string(++k);});
     auto t=tokenOf(one.signIn("steam-a","Ann","g"));one.signIn("steam-b","Bob","g");two.signIn("steam-c","Cid","g");two.signIn("steam-d","Dee","g");
     auto names=[&](World& w,const std::string& token,const std::string& key){auto u=json::parse(w.call(token,"lookup","{\"ids\":[\""+playerId(key)+"\"]}",1).body).get("users").items();return u.size()==1?u[0].get("displayName").string():std::string();};
     CHECK(names(one,t,"steam-a")=="Ann");
     auto doc=json::parse(two.snapshot().dump());
     one.restore(doc);auto t2=tokenOf(one.signIn("steam-c","Cid","g"));
     CHECK(names(one,t2,"steam-c")=="Cid"&&names(one,t2,"steam-d")=="Dee"&&names(one,t2,"steam-a").empty());}
    // Caps: players and objects per player.
    World full([&n]{return "t"+std::to_string(++n);});
    // The cap is the policy's `players`, at most MaxAccounts (too many to fill here, 65536 sign-ins); the setting refuses more.
    {Policy p=presetPolicy("friends");CHECK(p.players==int64_t(MaxAccounts));bool refused=false;try{setPolicy(p,"players="+std::to_string(MaxAccounts+1));}catch(const std::exception&){refused=true;}
     CHECK(refused&&p.players==int64_t(MaxAccounts));setPolicy(p,"players=3");full.setPolicy(p);}
    for(size_t i=0;i<3;++i)CHECK(full.signIn("k"+std::to_string(i),"p","g").status==200);
    CHECK(full.signIn("one-more","p","g").status==403);CHECK(full.signIn("k0","p","g").status==200);
    World big([&n]{return "u"+std::to_string(++n);});auto tk=tokenOf(big.signIn("k","p","g"));
    for(size_t i=0;i<MaxObjectsPerPlayer;++i)big.call(tk,"createObject","{\"t\":\"l\",\"q\":1}",1);
    CHECK(big.objects()==MaxObjectsPerPlayer);CHECK(big.call(tk,"createObject","{\"t\":\"l\",\"q\":1}",1).status==403);
    if(failures)return 1;
    std::puts("world tests passed");return 0;
}
