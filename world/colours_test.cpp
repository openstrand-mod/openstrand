#include "front.h"
#include "colours.h"
#include "identity.h"
#include <cctype>
#include <cstdio>
#include "../common/test_support.h"
using namespace world;
int main(){
    unsigned serial=0;World w([&]{return "pass"+std::to_string(++serial);});Front f(w,"secret");
    auto post=[&](const std::string& key,const std::string& colour,const std::string& relay){Request r;r.method="POST";r.target="/secret/coop/notice-token";r.body="{\"player\":\""+key+"\",\"colour\":\""+colour+"\",\"relay_id\":\""+relay+"\"}";auto reply=f.handle(r,100);if(reply.status==200){Spot spot;spot.at=100;w.noteSpot(std::stoull(relay),spot);}return reply;};
    auto get=[&](const std::string& token){Request r;r.method="GET";r.target="/secret/coop/colours";r.headers["x-coop-token"]=token;return f.handle(r,100);};
    auto a=post("z-first","auto","18446744073709551615");CHECK(a.status==200);auto token=json::parse(a.body).get("token").string();
    CHECK(post("a-second","auto","2").status==200);
    auto roster=[&](World& world){auto r=world.playerColours(token,100);CHECK(r.status==200);return json::parse(r.body);};
    auto colour=[&](World& world,const std::string& id){auto d=roster(world);for(auto& p:d.get("players").items())if(p.get("id").string()==id)return int(p.get("colour").integer());return -1;};
    CHECK(colour(w,"18446744073709551615")==0&&colour(w,"2")==1);
    CHECK(get("").status==403&&get("wrong").status==403&&get(token).status==200);
    CHECK(post("a-second","purple","2").status==200);CHECK(colour(w,"2")==2);
    CHECK(post("a-second","auto","2").status==200&&colour(w,"2")==2);
    CHECK(post("bad","ultraviolet","3").status==400&&post("bad","blue","18446744073709551616").status==400);
    for(unsigned i=0;i<10;++i)CHECK(post("p"+std::to_string(i),"auto",std::to_string(i+10)).status==200);
    CHECK(colour(w,"10")==2&&colour(w,"18")==2); // palette repeats after eight joins
    World back([&]{return "pass"+std::to_string(++serial);});back.restore(w.snapshot());
    for(uint64_t relay:{UINT64_MAX,uint64_t(2)}){Spot spot;spot.at=100;back.noteSpot(relay,spot);}
    CHECK(colour(back,"2")==2&&colour(back,"18446744073709551615")==0);
    CHECK(back.apiNoticeToken("z-first",100,"pink",UINT64_MAX).has("token"));
    auto saved=back.snapshot();World twice;twice.restore(saved);
    auto players=saved.get("players").items();bool pink=false;for(auto& p:players)if(p.get("key").string()=="z-first")pink=p.get("colour").integer()==4;CHECK(pink);
    // Old worlds migrate in stored order and are saved with explicit indices.
    auto old=w.snapshot();auto oldPlayers=json::Value::array();unsigned ordinal=0;
    for(auto player:old.get("players").items()){player.erase("colour");player.erase("relay_id");oldPlayers.push(player);}old.set("players",oldPlayers);
    World migrated;migrated.restore(old);auto migration=migrated.snapshot();
    for(const auto& player:migration.get("players").items())CHECK(player.get("colour").integer()==int64_t((ordinal++)%colours::Palette.size()));
    // Corrupt persisted colours refuse.
    auto broken=json::parse(w.snapshot().dump()); // Value::get is const, rebuild one player array.
    auto array=json::Value::array();for(auto p:broken.get("players").items()){p.set("colour",99);array.push(p);}broken.set("players",array);
    bool refused=false;try{World bad;bad.restore(broken);}catch(const std::exception&){refused=true;}CHECK(refused);
    // Chat carries the sender's colour rather than resolving a non-unique name later.
    CHECK(w.chatSay(token,"{\"text\":\"hello\"}",100).status==200);
    auto chat=json::parse(w.chatRead(token,"1",100).body);CHECK(chat.get("lines").items().size()==1&&chat.get("lines").items()[0].get("colour").integer()==0);
    // ... and whose line it is, the number the travel answer and the relay give him too: by it others can silence him.
    CHECK(!chat.get("lines").items()[0].get("from").string().empty()&&std::strtoull(chat.get("lines").items()[0].get("from").string().c_str(),nullptr,10)!=0);
    CHECK(json::parse(w.playerColours(token,106).body).get("players").items().empty());
    CHECK(w.playerColours(token,106+NoticeTokenIdleSeconds+1).status==403);
    // A player first seen through the launcher's choices or friends gets the next colour, as at a sign-in, and the launcher's name.
    {World w2([&]{return "pass"+std::to_string(++serial);});w2.signIn("host","Host","g");w2.apiChoices("guest","yes","no");w2.apiNoticeToken("guest",100,"auto",7,{},"Laptop");
     int64_t host=-1,guest=-1;std::string name;auto seen=w2.snapshot();for(auto& p:seen.get("players").items()){if(p.get("key").string()=="host")host=p.get("colour").integer();if(p.get("key").string()=="guest"){guest=p.get("colour").integer();name=p.get("name").string();}}
     CHECK(host==0&&guest==1&&name=="Laptop");
     w2.apiNoticeToken("guest",100,"auto",7,{},"bad\nname");w2.apiNoticeToken("guest",100,"auto",7);
     seen=w2.snapshot();for(auto& p:seen.get("players").items())if(p.get("key").string()=="guest")name=p.get("name").string();
     CHECK(name=="Laptop");}
    // One relay id, one entry: a second account claiming an id takes it (the mod refuses a roster that repeats an id).
    {World one([&]{return "pass"+std::to_string(++serial);});auto t=one.apiNoticeToken("old-install",100,"blue",5).get("token").string();
     one.apiNoticeToken("new-install",100,"teal",5);Spot spot;spot.at=100;one.noteSpot(5,spot);
     auto list=json::parse(one.playerColours(t,100).body).get("players").items();
     CHECK(list.size()==1);if(list.size()==1)CHECK(list[0].get("id").string()=="5"&&list[0].get("colour").integer()==7);
     auto saved=one.snapshot();auto players=json::Value::array();for(auto p:saved.get("players").items()){p.set("relay_id","5");players.push(p);}saved.set("players",players);
     World restored;restored.restore(saved);auto tok=restored.apiNoticeToken("other",100).get("token").string();restored.noteSpot(5,spot);
     CHECK(json::parse(restored.playerColours(tok,100).body).get("players").items().size()==1);}
    // Signed identity: supplied relay ids cannot change who owns a colour.
    {namespace id=world::identity;auto keys=id::makeKeys();World keyed([&]{return "pass"+std::to_string(++serial);});keyed.setPolicy(presetPolicy("public"));Front front(keyed,"secret");
     Request request;request.method="POST";request.target="/secret/coop/notice-token";const auto account=id::account(keys.pub);
     request.body="{\"player\":\""+account+"\",\"colour\":\"teal\",\"relay_id\":\"7\"}";
     CHECK(front.handle(request,100).status!=200);
     for(auto header:id::signRequest(keys,"POST",request.target,keyed.serverId(),request.body,100,id::newNonce())){for(char& c:header.first)c=char(std::tolower(static_cast<unsigned char>(c)));request.headers[header.first]=header.second;}
     auto reply=front.handle(request,100);CHECK(reply.status==200);auto t=json::parse(reply.body).get("token").string();Spot spot;spot.at=100;keyed.noteSpot(id::relayId(keys.pub),spot);
     auto roster=json::parse(keyed.playerColours(t,100).body);CHECK(roster.get("players").items().size()==1);if(roster.get("players").items().size()==1)CHECK(roster.get("players").items()[0].get("id").string()==std::to_string(id::relayId(keys.pub))&&roster.get("players").items()[0].get("colour").integer()==7);
    }
    if(!failures)std::puts("player colour assignment, choice, persistence, authenticated roster and chat passed");
    return failures?1:0;
}
