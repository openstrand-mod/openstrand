// Deliveries made together (together.h; README "Deliveries made together") through the HTTP surface: a porter's game
// says a delivery with the players its mod saw near; the server credits only those its relay's own places put near the
// terminal or the porter in the last minute, never the porter himself, once per delivery, while the rule `together` is
// on and with a good notice token; each credited helper gets the likes in his like history (type "together") and reads
// his credits; credits are kept a week and saved with the world.
#include "front.h"
#include "api.h"
#include "identity.h"
#include <cctype>
#include <cstdio>
using namespace world;
namespace id=world::identity;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"together oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static unsigned counter=0;
struct Server {
    World w;Front f;int64_t now=1800000000;
    explicit Server(const char* preset="friends",std::vector<const char*> settings={}):w([]{return "tok"+std::to_string(++counter);}),f(w,"s3cret"){
        Policy p=presetPolicy(preset);if(std::string(preset)!="public")p.identity="none";for(auto s:settings)setPolicy(p,s);w.setPolicy(p);}
    Reply raw(const char* method,const std::string& target,const std::string& body="",std::map<std::string,std::string> headers={}){
        Request r;r.method=method;r.target=target;r.body=body;r.headers=std::move(headers);r.headers["host"]="10.0.0.2:8089";return f.handle(r,now);}
    // A player who signed in (his game's session for the gateway) and his mod's notice token.
    struct Who { std::string session,token; };
    Who player(const std::string& key,const std::string& name){
        auto in=json::parse(w.signIn(key,name,"g").body);auto r=raw("POST","/s3cret/coop/notice-token","{\"player\":\""+key+"\"}");CHECK(r.status==200);
        return {in.get("session").get("token").string(),r.status==200?json::parse(r.body).get("token").string():""};}
    // The relay hears where a game is (game axes: x, y on the ground, z up) at this second.
    void at(uint64_t relay,double x,double y,const char* name){Spot s;s.x=x;s.y=y;s.z=10;s.at=now;s.name=name;w.noteSpot(relay,s);}
    Reply say(const std::string& token,int64_t order,std::vector<uint64_t> helpers,double x=0,double y=0,uint64_t me=1,int64_t cases=3,bool premium=false){
        json::Value v=json::Value::object();v.set("order",order);v.set("number",414);v.set("cases",cases);v.set("premium",premium);v.set("x",x);v.set("y",y);v.set("z",10.0);
        json::Value h=json::Value::array();for(auto id:helpers)h.push(int64_t(id));v.set("helpers",h);if(me)v.set("me",int64_t(me));
        return raw("POST","/s3cret/coop/together",v.dump(),{{"x-coop-token",token}});}
    json::Value read(const std::string& token,uint64_t me,const std::string& since=""){
        std::string q="?me="+std::to_string(me)+(since.empty()?std::string():"&since="+since);
        auto r=raw("GET","/s3cret/coop/together"+q,"",{{"x-coop-token",token}});CHECK(r.status==200);return r.status==200?json::parse(r.body):json::Value();}
    json::Value history(const std::string& session){return json::parse(w.call(session,"getLikeHistory","{\"since\":0}",now).body).get("like_histories");}
};
static std::vector<int64_t> ids(const json::Value& list,const char* key="id"){std::vector<int64_t> out;for(auto& v:list.items())out.push_back(v.get(key).integer());return out;}
static std::vector<std::string> whys(const json::Value& list){std::vector<std::string> out;for(auto& v:list.items())out.push_back(v.get("why").string());return out;}
int main(){
    {   // Ann (relay 1) hands in at the terminal (0, 0). Bob stood 5 m away, Cee 25 m, Dee 500 m; Eve rode beside Ann
        // and stopped 45 m out; Fay was at the terminal 70 s ago only.
        Server s;auto ann=s.player("ann","Ann"),bob=s.player("bob","Bob"),cee=s.player("cee","Cee"),dee=s.player("dee","Dee");
        CHECK(s.read(bob.token,2).get("credits").items().empty());   // Bob's game says its relay id before the delivery
        s.at(6,0,0,"Fay");s.now+=10;
        for(int t=0;t<50;++t){s.at(1,200-3.0*t,0,"Ann");s.at(5,201-3.0*t,1,"Eve");s.at(2,5,0,"Bob");s.at(3,0,25,"Cee");s.at(4,500,0,"Dee");s.at(6,900,0,"Fay");s.now+=1;}
        s.at(1,0,0,"Ann");s.at(5,45,0,"Eve");s.at(2,5,0,"Bob");s.now+=1;
        auto r=s.say(ann.token,0x36330,{2,3,4,1,2,5,6,77});CHECK(r.status==200);auto d=json::parse(r.body);
        CHECK(ids(d.get("credited"))==std::vector<int64_t>({2,3,5}));
        CHECK(ids(d.get("refused"))==std::vector<int64_t>({4,1,6,77})&&whys(d.get("refused"))==std::vector<std::string>({"not near","self","not near","not near"}));
        CHECK(d.get("credited").items()[0].get("name").string()=="Bob"&&d.get("credited").items()[0].get("likes").integer()==3);
        // Said again (a retry, or a second game claiming the same delivery): nobody twice.
        auto again=json::parse(s.say(ann.token,0x36330,{2,3}).body);CHECK(again.get("credited").items().empty()&&whys(again.get("refused"))==std::vector<std::string>({"already credited","already credited"}));
        // Bob reads his credit: who, which order, how many cases, the likes, who else was there.
        auto b=s.read(bob.token,2);auto& list=b.get("credits").items();
        CHECK(list.size()==1&&list[0].get("from").string()=="Ann"&&list[0].get("order").integer()==0x36330&&list[0].get("number").integer()==414&&list[0].get("cases").integer()==3);
        CHECK(list.size()==1&&list[0].get("likes").integer()==3&&!list[0].get("premium").boolean()&&list[0].get("with").items().size()==2&&list[0].get("with").items()[0].string()=="Cee");
        CHECK(s.read(bob.token,2,b.get("version").string()).get("credits").items().empty());   // nothing new since
        CHECK(s.read(dee.token,4).get("credits").items().empty());                          // the far player has none
        // The likes: in Bob's like history at once (his game had said its relay id), from Ann, type together.
        auto h=s.history(bob.session);
        CHECK(h.items().size()==1&&h.items()[0].get("lt").string()=="together"&&h.items()[0].get("lp").integer()==3&&h.items()[0].get("uid").string()==playerId("ann"));
        // Cee's game had not said who it is: her likes come with her first read, once.
        CHECK(s.history(cee.session).items().empty());
        CHECK(s.read(cee.token,3).get("credits").items().size()==1);CHECK(s.history(cee.session).items().size()==1);
        s.read(cee.token,3);CHECK(s.history(cee.session).items().size()==1);
        CHECK(s.history(ann.session).items().empty()&&s.history(dee.session).items().empty());
        // A premium order of 12 cases: the likes have their cap.
        s.at(1,0,0,"Ann");s.at(2,5,0,"Bob");
        auto p=json::parse(s.say(ann.token,0x40000,{2},0,0,1,12,true).body);CHECK(p.get("credited").items().size()==1&&p.get("credited").items()[0].get("likes").integer()==together::LikesMax);
        // Saved with the world, and read back.
        World copy;copy.restore(s.w.snapshot());Front cf(copy,"s3cret");
        Request q;q.method="GET";q.target="/s3cret/coop/together?me=2";q.headers={{"x-coop-token",bob.token},{"host","h"}};
        auto back=json::parse(cf.handle(q,s.now).body);CHECK(back.get("credits").items().size()==2);
        // Kept a week.
        s.now+=together::KeepSeconds+10;auto later=s.player("bob","Bob");CHECK(s.read(later.token,2).get("credits").items().empty());}
    {   // The porter must have been there: a place far from where the relay had him is refused.
        Server s;auto ann=s.player("ann","Ann");s.player("bob","Bob");
        for(int t=0;t<5;++t){s.at(1,300,0,"Ann");s.at(2,0,0,"Bob");s.now+=1;}
        auto r=s.say(ann.token,7,{2});CHECK(r.status==409&&r.body.find("together-away")!=std::string::npos);
        // And without any place of his: the same.
        auto n=s.say(ann.token,7,{2},0,0,9);CHECK(n.status==409);
        // Without a relay id of his game (identity none): refused.
        CHECK(s.say(ann.token,7,{2},0,0,0).status==409);}
    {   // Only with a good token; only while the rule says on; solo has it off.
        Server s;auto ann=s.player("ann","Ann");for(int t=0;t<3;++t){s.at(1,0,0,"Ann");s.at(2,1,0,"Bob");s.now+=1;}
        CHECK(s.say("nope",9,{2}).status==403&&s.say("",9,{2}).status==403);
        CHECK(s.raw("GET","/s3cret/coop/together?me=1","",{{"x-coop-token","nope"}}).status==403&&s.raw("DELETE","/s3cret/coop/together","",{{"x-coop-token",ann.token}}).status==404);
        CHECK(s.raw("POST","/s3cret/coop/together","nonsense",{{"x-coop-token",ann.token}}).status==400);
        CHECK(presetPolicy("friends").together=="on"&&presetPolicy("public").together=="on"&&presetPolicy("solo").together=="off");
        Server off("friends",{"together=off"});auto t=off.player("ann","Ann");auto bob=off.player("bob","Bob");
        for(int i=0;i<3;++i){off.at(1,0,0,"Ann");off.at(2,1,0,"Bob");off.now+=1;}
        auto r=off.say(t.token,9,{2});CHECK(r.status==403&&r.body.find("together-off")!=std::string::npos);
        auto rb=off.read(bob.token,2);CHECK(!rb.get("on").boolean(true)&&rb.get("credits").items().empty()&&off.history(bob.session).items().empty());
        bool listed=false;for(auto& i:policyItems(presetPolicy("friends")))listed=listed||(i.first=="together"&&i.second=="on");CHECK(listed);}
    {   // At most SaysPerHour deliveries said by one porter in an hour.
        Server s;auto ann=s.player("ann","Ann");s.at(1,0,0,"Ann");
        for(int64_t i=0;i<together::SaysPerHour;++i)CHECK(s.say(ann.token,100+i,{}).status==200);
        CHECK(s.say(ann.token,999,{}).status==429);s.now+=3600;s.at(1,0,0,"Ann");auto again=s.player("ann","Ann");CHECK(s.say(again.token,999,{}).status==200);}
    {   // Identity keys: the porter's relay id is his key's, whatever his game says; a helper's likes reach his account.
        Server s("public");auto ka=id::makeKeys(),kb=id::makeKeys();
        auto token=[&](const id::Keys& k){const std::string body="{\"player\":\""+id::account(k.pub)+"\"}",target="/s3cret/coop/notice-token";
            std::map<std::string,std::string> h;for(auto& x:id::signRequest(k,"POST",target,s.w.serverId(),body,s.now,id::newNonce())){std::string n=x.first;for(auto& c:n)c=char(std::tolower(static_cast<unsigned char>(c)));h[n]=x.second;}
            auto r=s.raw("POST",target,body,h);CHECK(r.status==200);return r.status==200?json::parse(r.body).get("token").string():"";};
        auto ta=token(ka),tb=token(kb);const uint64_t ra=id::relayId(ka.pub),rb=id::relayId(kb.pub);
        for(int t=0;t<3;++t){s.at(ra,0,0,"Ann");s.at(rb,2,0,"Bob");s.now+=1;}
        auto r=json::parse(s.say(ta,5,{rb,ra},0,0,rb).body);   // Ann's game claims to be Bob: the server knows better
        CHECK(ids(r.get("credited"))==std::vector<int64_t>({int64_t(rb)})&&whys(r.get("refused"))==std::vector<std::string>({"self"}));
        CHECK(s.read(tb,1).get("credits").items().size()==1&&s.read(ta,rb).get("credits").items().empty());}
    if(failures){std::fprintf(stderr,"together: %u failures\n",failures);return 1;}
    std::puts("together: credited near only (the terminal, the porter in the last minute), never himself, once; likes in the history; rule, token, porter there, limit, keys, kept a week, saved");
}
