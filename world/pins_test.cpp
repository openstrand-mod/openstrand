// Map markers shared (world.h pinsSay, pinsRead; pins.h) through the HTTP surface: only with a player's notice token;
// nothing said or listed while the policy's `map` is off; a player's set replaces his last and goes when his game falls
// silent; never his own; under identity keys his choice of whom he is shown holds; a banned player's pins go; sets in
// the wrong form, too many pins and a game that says its set too often are refused; a bounded answer, nearest first,
// whole sets only, one map's pins when the game names its map.
#include "front.h"
#include "api.h"
#include "identity.h"
#include <cmath>
#include <cstdio>
using namespace world;namespace id=world::identity;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"pins oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static unsigned counter=0;
struct Server {
    World w;Front f;int64_t now=1800000000;
    explicit Server(const char* preset="friends",std::vector<const char*> settings={}):w([]{return "tok"+std::to_string(++counter);}),f(w,"s3cret"){
        Policy p=presetPolicy(preset);for(auto s:settings)setPolicy(p,s);w.setPolicy(p);}
    Reply raw(const char* method,const std::string& target,const std::string& body="",std::map<std::string,std::string> headers={}){
        Request r;r.method=method;r.target=target;r.body=body;r.headers=std::move(headers);r.headers["host"]="10.0.0.2:8089";return f.handle(r,now);}
    Reply signedPost(const id::Keys& k,const std::string& call,const std::string& body){
        const std::string target="/s3cret/coop/"+call;std::map<std::string,std::string> h;
        for(auto& x:id::signRequest(k,"POST",target,w.serverId(),body,now,id::newNonce())){std::string n=x.first;for(auto& c:n)c=char(std::tolower(static_cast<unsigned char>(c)));h[n]=x.second;}
        return raw("POST",target,body,h);}
    std::string token(const std::string& key,const std::string& name){json::parse(w.signIn(key,name,"g").body);return json::parse(raw("POST","/s3cret/coop/notice-token","{\"player\":\""+key+"\"}").body).get("token").string();}
    std::string keyToken(const id::Keys& k,const std::string& name){json::parse(w.signIn(id::account(k.pub),name,"g").body);auto r=signedPost(k,"notice-token","{\"player\":\""+id::account(k.pub)+"\"}");CHECK(r.status==200);return r.status==200?json::parse(r.body).get("token").string():"";}
    int say(const std::string& t,const std::string& body){return raw("POST","/s3cret/coop/pins",body,{{"x-coop-token",t}}).status;}
    json::Value read(const std::string& t,const std::string& q=""){auto r=raw("GET","/s3cret/coop/pins"+q,"",{{"x-coop-token",t}});CHECK(r.status==200);return json::parse(r.status==200?r.body:"{\"format\":0,\"on\":false,\"players\":[]}");}
    // "Name:count," for each player listed, in order.
    std::string names(const std::string& t,const std::string& q=""){std::string out;const auto d=read(t,q);for(auto& p:d.get("players").items())out+=p.get("name").string()+":"+std::to_string(p.get("pins").items().size())+",";return out;}
};
std::string pin(double x,double y,int group,int point=0,int area=200){
    char b[160];std::snprintf(b,sizeof b,"{\"x\":%.17g,\"y\":%.17g,\"z\":7,\"area\":%d,\"group\":%d,\"point\":%d}",x,y,area,group,point);return b;}
std::string set(std::vector<std::string> pins){std::string s="{\"pins\":[";for(size_t i=0;i<pins.size();++i)s+=(i?",":"")+pins[i];return s+"]}";}
int main(){
    {   // A player's set reaches the others whole, with his name, place, map, group and point; never himself.
        Server s;auto ann=s.token("ann","Ann"),bob=s.token("bob","Bob");
        CHECK(s.say(ann,set({pin(10.5,-20,0),pin(30,40,1,0),pin(31,41,1,1)}))==200);
        auto d=s.read(bob);CHECK(d.get("format").integer()==1&&d.get("on").boolean()&&d.get("wait_ms").integer()==pins::WaitMs);
        auto& l=d.get("players").items();CHECK(l.size()==1);
        if(l.size()==1){CHECK(l[0].get("name").string()=="Ann"&&l[0].get("id").string().size()>0);auto& p=l[0].get("pins").items();CHECK(p.size()==3);
            if(p.size()==3){CHECK(p[0].get("x").real()==10.5&&p[0].get("y").real()==-20&&p[0].get("z").real()==7&&p[0].get("area").integer()==200&&p[0].get("group").integer()==0&&p[0].get("point").integer()==0);
                CHECK(p[2].get("group").integer()==1&&p[2].get("point").integer()==1);}}
        CHECK(s.names(ann).empty());
        // The newest set replaces the last: a pin removed is gone, an empty set clears them all.
        CHECK(s.say(ann,set({pin(30,40,1,0)}))==200&&s.names(bob)=="Ann:1,");
        CHECK(s.say(ann,set({}))==200&&s.names(bob).empty());
        // Silent: gone after FreshSeconds, not before; back when said again.
        CHECK(s.say(ann,set({pin(1,2,0)}))==200);s.now+=pins::FreshSeconds;CHECK(s.names(bob)=="Ann:1,");s.now+=1;CHECK(s.names(bob).empty());
        CHECK(s.say(ann,set({pin(1,2,0)}))==200&&s.names(bob)=="Ann:1,");
        s.now+=3*pins::FreshSeconds;CHECK(s.names(bob).empty());}
    {   // Only a good token, only GET and POST, only under the prefix.
        Server s;auto ann=s.token("ann","Ann");
        CHECK(s.raw("GET","/s3cret/coop/pins").status==403&&s.raw("GET","/s3cret/coop/pins","",{{"x-coop-token","nope"}}).status==403);
        CHECK(s.raw("POST","/s3cret/coop/pins",set({pin(1,2,0)}),{{"x-coop-token","nope"}}).status==403);
        CHECK(s.raw("GET","/coop/pins","",{{"x-coop-token",ann}}).status==404&&s.raw("PUT","/s3cret/coop/pins","",{{"x-coop-token",ann}}).status==404);
        s.now+=NoticeTokenUnusedSeconds+1;CHECK(s.raw("GET","/s3cret/coop/pins","",{{"x-coop-token",ann}}).status==403&&s.say(ann,set({pin(1,2,0)}))==403);}
    {   // Off: nothing said, nothing listed, and the solo and public presets are off; on again, the sets said since show.
        Server s("friends",{"map=off"});auto ann=s.token("ann","Ann"),bob=s.token("bob","Bob");
        CHECK(s.say(ann,set({pin(1,2,0)}))==403);auto d=s.read(bob);CHECK(!d.get("on").boolean()&&d.get("players").items().empty());
        Policy p=s.w.policy();setPolicy(p,"map=on");s.w.setPolicy(p);CHECK(s.say(ann,set({pin(1,2,0)}))==200&&s.names(bob)=="Ann:1,");
        setPolicy(p,"map=off");s.w.setPolicy(p);CHECK(s.read(bob).get("players").items().empty());}
    {   // Sets in the wrong form change nothing.
        Server s;auto ann=s.token("ann","Ann"),bob=s.token("bob","Bob");CHECK(s.say(ann,set({pin(1,2,0)}))==200);
        std::vector<std::string> fifty;for(int g=0;g<5;++g)for(int p=0;p<10;++p)fifty.push_back(pin(g,p,g,p));
        CHECK(s.say(ann,set(fifty))==200&&s.names(bob)=="Ann:50,");
        auto more=fifty;more.push_back(pin(99,99,0,0));
        for(auto bad:{std::string("nope"),std::string("[]"),std::string("{}"),std::string("{\"pins\":3}"),std::string("{\"pins\":[],\"x\":1}"),set(more),
                      set({pin(1,2,5)}),set({pin(1,2,0,10)}),set({pin(1,2,-1)}),set({pin(1,2,0),pin(3,4,0)}),set({pin(1e6,2,0)}),set({pin(1,2,0,0,70000)}),
                      std::string("{\"pins\":[{\"x\":1,\"y\":2,\"z\":\"a\",\"group\":0,\"point\":0}]}"),std::string("{\"pins\":[{\"x\":1,\"y\":2,\"z\":3,\"group\":0,\"point\":0,\"who\":1}]}"),
                      std::string("{\"pins\":[{\"x\":1,\"y\":2,\"z\":3,\"group\":0}]}")})
            CHECK(s.say(ann,bad)==400);
        CHECK(s.names(bob)=="Ann:50,");
        // Area left out: 0, shown on every map.
        CHECK(s.say(ann,"{\"pins\":[{\"x\":1,\"y\":2,\"z\":3,\"group\":0,\"point\":0}]}")==200);const auto ld=s.read(bob,"?area=100");auto& l=ld.get("players").items();
        CHECK(l.size()==1&&l[0].get("pins").items().size()==1&&!l[0].get("pins").items()[0].has("area"));}
    {   // Said too often: refused past PostsPerMinute in a minute, the last set kept; fine again a minute later.
        Server s;auto ann=s.token("ann","Ann"),bob=s.token("bob","Bob");
        for(int i=0;i<pins::PostsPerMinute;++i)CHECK(s.say(ann,set({pin(i,0,0)}))==200);
        CHECK(s.say(ann,set({pin(500,0,0)}))==429);const auto ld=s.read(bob);auto& l=ld.get("players").items();CHECK(l.size()==1&&l[0].get("pins").items()[0].get("x").real()==pins::PostsPerMinute-1);
        s.now+=60;CHECK(s.say(ann,set({pin(500,0,0)}))==200);}
    {   // A crowd: whole sets, nearest players first, within AnswerMax pins; only the map the game names, a pin of no map on every map.
        Server s;auto me=s.token("me","Me");
        for(int i=0;i<20;++i){auto t=s.token("p"+std::to_string(i),"P"+std::to_string(i));std::vector<std::string> v;for(int k=0;k<10;++k)v.push_back(pin(i*100+k,0,0,k));CHECK(s.say(t,set(v))==200);}
        {auto t=s.token("far","Far");CHECK(s.say(t,set({pin(0,0,0,0,100),pin(5,5,1,0,0)}))==200);}
        auto d=s.read(me,"?x=1900&y=0&area=200");auto& l=d.get("players").items();size_t total=0;for(auto& p:l)total+=p.get("pins").items().size();
        CHECK(total<=pins::AnswerMax&&total==121&&l.size()==13);   // twelve whole sets of ten, then the one of Far's pins on this map
        if(l.size()==13)CHECK(l[0].get("name").string()=="P19"&&l[1].get("name").string()=="P18"&&l[11].get("name").string()=="P8"&&l[12].get("name").string()=="Far");
        for(auto& p:l)for(auto& q:p.get("pins").items())CHECK(!q.has("area")||q.get("area").integer()==200);
        const auto fd=s.read(me,"?x=0&y=0&area=100");auto& far=fd.get("players").items();CHECK(far.size()==1&&far[0].get("name").string()=="Far"&&far[0].get("pins").items().size()==2);
        CHECK(s.read(me,"?x=nan&y=0").get("players").items().size()>0);}
    {   // Under keys: his choice of whom he is shown holds; a banned player's pins go.
        Server s("public",{"map=on"});auto a=id::makeKeys(),b=id::makeKeys(),c=id::makeKeys();const std::string A=id::account(a.pub),B=id::account(b.pub);
        auto ta=s.keyToken(a,"Ann"),tb=s.keyToken(b,"Bob"),tc=s.keyToken(c,"Cy");
        CHECK(s.say(tb,set({pin(1,2,0)}))==200&&s.say(tc,set({pin(3,4,0)}))==200);
        auto xs=[&]{std::string out;const auto d=s.read(ta);for(auto& p:d.get("players").items())for(auto& q:p.get("pins").items())out+=std::to_string(int(q.get("x").real()))+",";return out;};
        CHECK(xs()=="1,3,"||xs()=="3,1,");   // under keys a name comes with the launcher's ticket: here both are "Porter"
        CHECK(s.signedPost(a,"friends","{\"player\":\""+A+"\",\"add\":[\""+B+"\"],\"show_others\":\"friends\"}").status==200);CHECK(xs()=="1,");
        CHECK(s.signedPost(a,"friends","{\"player\":\""+A+"\",\"show_others\":\"nobody\"}").status==200);CHECK(s.names(ta).empty()&&s.read(ta).get("on").boolean());}
    {   // A kicked or banned player: his pins go at once (and stay gone if unbanned).
        Server s;auto ann=s.token("ann","Ann"),bob=s.token("bob","Bob");CHECK(s.say(ann,set({pin(1,2,0)}))==200&&s.names(bob)=="Ann:1,");
        s.w.kick(playerId("ann"));CHECK(s.names(bob).empty());
        ann=s.token("ann","Ann");CHECK(s.say(ann,set({pin(1,2,0)}))==200&&s.names(bob)=="Ann:1,");
        s.w.ban(playerId("ann"),true);CHECK(s.names(bob).empty());
        s.w.ban(playerId("ann"),false);CHECK(s.names(bob).empty());}
    if(!failures)std::puts("pins checks passed");
    return failures?1:0;
}
