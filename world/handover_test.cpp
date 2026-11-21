// Cargo handed from one player to another (handover.h; world.h handoverSay, handoverRead) through the HTTP surface: the
// notice token only; one hand-over decided step by step by the server, the first accept winning; an offer to a named
// player taken by nobody else; the taker near the offer; a withdrawal after an accept refused; a release after the
// hand-over went void refused (the giver keeps his item); timeouts; every step said twice answers the same; the world
// file keeps a hand-over under way; the rule `cargo` decides new ones.
#include "front.h"
#include "api.h"
#include <cstdio>
using namespace world;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"handover oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static unsigned counter=0;
constexpr int64_t Now=1800000000;
static const std::string AnnRelay="0000000000000001",BobRelay="0000000000000002",CeeRelay="0000000000000003";
struct Server {
    World w;Front f;int64_t now=Now;
    explicit Server(std::vector<const char*> settings={}):w([]{return "tok"+std::to_string(++counter);}),f(w,"s3cret"){
        Policy p=presetPolicy("friends");p.identity="none";for(auto s:settings)setPolicy(p,s);w.setPolicy(p);w.setName("North");}
    Reply raw(const char* method,const std::string& target,const std::string& body="",std::map<std::string,std::string> headers={}){
        Request r;r.method=method;r.target=target;r.body=body;r.headers=std::move(headers);r.headers["host"]="10.0.0.2:8089";return f.handle(r,now);}
    std::string token(const std::string& key,const std::string& name){
        w.signIn(key,name,"g");
        auto r=raw("POST","/s3cret/coop/notice-token","{\"player\":\""+key+"\"}");CHECK(r.status==200);
        return r.status==200?json::parse(r.body).get("token").string():std::string();}
    Reply say(const std::string& t,const std::string& body){return raw("POST","/s3cret/coop/handover",body,{{"x-coop-token",t}});}
    json::Value read(const std::string& t,const std::string& relay){
        auto r=raw("GET","/s3cret/coop/handover?relay="+relay,"",{{"x-coop-token",t}});CHECK(r.status==200);return r.status==200?json::parse(r.body):json::Value();}
};
static std::string offerBody(const std::string& ref,const std::string& to,double x=10,double y=20,double z=30,int area=1,int hash=0x782598d){
    return "{\"op\":\"offer\",\"ref\":\""+ref+"\",\"to\":\""+to+"\",\"me\":\""+AnnRelay+"\",\"hash\":"+std::to_string(hash)+",\"x\":"+std::to_string(x)+",\"y\":"+std::to_string(y)+
           ",\"z\":"+std::to_string(z)+",\"area\":"+std::to_string(area)+"}";}
static std::string acceptBody(const std::string& id,const std::string& me,double x=12,double y=20,double z=30,int area=1){
    return "{\"op\":\"accept\",\"id\":\""+id+"\",\"me\":\""+me+"\",\"x\":"+std::to_string(x)+",\"y\":"+std::to_string(y)+",\"z\":"+std::to_string(z)+",\"area\":"+std::to_string(area)+"}";}
static std::string step(const char* op,const std::string& id){return std::string("{\"op\":\"")+op+"\",\"id\":\""+id+"\"}";}
static json::Value doc(const Reply& r){try{return json::parse(r.body);}catch(const std::exception&){return json::Value();}}
static const json::Value* find(const json::Value& list,const std::string& id){for(auto& v:list.items())if(v.get("id").string()==id)return &v;return nullptr;}
static std::string stateIn(const json::Value& d,const char* field,const std::string& id){auto* v=find(d.get(field),id);return v?v->get("state").string():std::string();}
// Ann gives Bob a crate, step by step; Cee, near too, has no part in it.
static void named(){
    Server s;auto ta=s.token("ann","Ann"),tb=s.token("bob","Bob"),tc=s.token("cee","Cee");
    CHECK(s.raw("GET","/s3cret/coop/handover").status==403&&s.say("nope",offerBody("r1",BobRelay)).status==403);
    CHECK(s.raw("GET","/coop/handover","",{{"x-coop-token",ta}}).status==404);
    CHECK(s.say(ta,"{\"op\":\"offer\",\"ref\":\"r 1\",\"hash\":5,\"x\":1,\"y\":2,\"z\":3}").status==400);   // a ref of letters and digits
    CHECK(s.say(ta,"{\"op\":\"offer\",\"ref\":\"r1\",\"x\":1,\"y\":2,\"z\":3}").status==400);                  // no item
    CHECK(s.say(ta,offerBody("r0",AnnRelay)).status==400);                                                   // not to himself
    auto first=s.say(ta,offerBody("r1",BobRelay));CHECK(first.status==200&&doc(first).get("state").string()=="open");
    const std::string id=doc(first).get("id").string();CHECK(id.size()==13&&id[0]=='h');
    // Said again (the answer was lost): the same hand-over. Another offer while it is open: refused.
    auto again=s.say(ta,offerBody("r1",BobRelay));CHECK(again.status==200&&doc(again).get("id").string()==id);
    CHECK(s.say(ta,offerBody("r2",BobRelay)).status==409);
    // Bob reads it as his to take, quickly; Cee does not see it; Ann reads it as hers.
    auto rb=s.read(tb,BobRelay);CHECK(stateIn(rb,"forme",id)=="open"&&rb.get("wait_ms").integer()==handover::WaitLiveMs&&rb.get("on").boolean());
    CHECK(find(rb.get("forme"),id)&&find(rb.get("forme"),id)->get("from").string()=="Ann"&&find(rb.get("forme"),id)->get("hash").integer()==0x782598d);
    auto rc=s.read(tc,CeeRelay);CHECK(!find(rc.get("forme"),id)&&rc.get("wait_ms").integer()==handover::WaitIdleMs);
    CHECK(stateIn(s.read(ta,AnnRelay),"mine",id)=="open");
    // Cee may not take it; Bob not from afar or another area; Ann not her own.
    CHECK(s.say(tc,acceptBody(id,CeeRelay)).status==403);
    CHECK(s.say(tb,acceptBody(id,BobRelay,200,20,30)).status==403&&s.say(tb,acceptBody(id,BobRelay,12,20,30,2)).status==403);
    CHECK(s.say(ta,acceptBody(id,BobRelay)).status==403);
    // Bob takes it (twice: the same answer). Ann can no longer withdraw it: the taker was first.
    auto took=s.say(tb,acceptBody(id,BobRelay));CHECK(took.status==200&&doc(took).get("state").string()=="accepted");
    CHECK(s.say(tb,acceptBody(id,BobRelay)).status==200);
    auto late=s.say(ta,step("withdraw",id));CHECK(late.status==409&&doc(late).get("state").string()=="accepted");
    CHECK(stateIn(s.read(ta,AnnRelay),"mine",id)=="accepted"&&stateIn(s.read(tb,BobRelay),"forme",id)=="accepted");
    // Only the giver releases, only the taker receives, each once in effect.
    CHECK(s.say(tb,step("released",id)).status==403&&s.say(tb,step("received",id)).status==409);
    CHECK(s.say(ta,step("released",id)).status==200&&s.say(ta,step("released",id)).status==200);
    CHECK(stateIn(s.read(tb,BobRelay),"forme",id)=="released");
    CHECK(s.say(ta,step("received",id)).status==403);
    auto got=s.say(tb,step("received",id));CHECK(got.status==200&&doc(got).get("state").string()=="done");
    CHECK(s.say(tb,step("received",id)).status==200&&stateIn(s.read(ta,AnnRelay),"mine",id)=="done");
    // Ann may offer again now; an unknown op or id is refused.
    CHECK(s.say(ta,offerBody("r3",BobRelay)).status==200);
    CHECK(s.say(ta,step("give",id)).status==400&&s.say(tb,step("accept","h000000000000")).status==409);
    // Ended hand-overs are forgotten after a while.
    s.now+=handover::EndedSeconds+1;s.read(ta,AnnRelay);
    CHECK(!find(s.read(ta,AnnRelay).get("mine"),id));
}
// To anyone near: the first accept wins; then the timeouts.
static void race(){
    Server s;auto ta=s.token("ann","Ann"),tb=s.token("bob","Bob"),tc=s.token("cee","Cee");
    const std::string id=doc(s.say(ta,offerBody("a1",""))).get("id").string();
    CHECK(stateIn(s.read(tb,BobRelay),"forme",id)=="open"&&stateIn(s.read(tc,CeeRelay),"forme",id)=="open");
    CHECK(s.say(tc,acceptBody(id,CeeRelay,10,22,30)).status==200);
    auto second=s.say(tb,acceptBody(id,BobRelay));CHECK(second.status==409);
    CHECK(!find(s.read(tb,BobRelay).get("forme"),id));   // no longer Bob's to take
    // Ann never releases (her game dropped out): void after the wait; a late release is refused, so she keeps the item.
    s.now+=handover::AcceptedSeconds+1;
    CHECK(stateIn(s.read(ta,AnnRelay),"mine",id)=="void"&&stateIn(s.read(tc,CeeRelay),"forme",id)=="void");
    auto late=s.say(ta,step("released",id));CHECK(late.status==409&&doc(late).get("state").string()=="void");
    CHECK(s.say(tc,step("received",id)).status==409);
    // An offer nobody takes expires; one withdrawn is gone; a giver who no longer has it after an accept: void.
    const std::string e=doc(s.say(ta,offerBody("a2",""))).get("id").string();
    s.now+=handover::OpenSeconds+1;
    CHECK(stateIn(s.read(ta,AnnRelay),"mine",e)=="expired"&&s.say(tb,acceptBody(e,BobRelay)).status==409);
    const std::string w=doc(s.say(ta,offerBody("a3",""))).get("id").string();
    CHECK(s.say(ta,step("withdraw",w)).status==200&&s.say(ta,step("withdraw",w)).status==200&&s.say(tb,acceptBody(w,BobRelay)).status==409);
    const std::string c=doc(s.say(ta,offerBody("a4",""))).get("id").string();
    CHECK(s.say(tb,acceptBody(c,BobRelay)).status==200&&s.say(ta,step("cannot",c)).status==200);
    CHECK(stateIn(s.read(tb,BobRelay),"forme",c)=="void"&&s.say(tb,step("received",c)).status==409&&s.say(ta,step("released",c)).status==409);
    // At most PerGiver under way: accepted ones the giver has not released count.
    for(int i=0;i<int(handover::PerGiver);++i){const std::string k=doc(s.say(ta,offerBody("b"+std::to_string(i),""))).get("id").string();CHECK(s.say(tb,acceptBody(k,BobRelay)).status==200);}
    CHECK(s.say(ta,offerBody("b9","")).status==429);
}
// A hand-over under way outlives a restart of the server; the rule decides new ones.
static void kept(){
    Server s;auto ta=s.token("ann","Ann"),tb=s.token("bob","Bob");
    const std::string id=doc(s.say(ta,offerBody("k1",BobRelay))).get("id").string();
    CHECK(s.say(tb,acceptBody(id,BobRelay)).status==200&&s.say(ta,step("released",id)).status==200);
    auto file=s.w.snapshot();CHECK(file.get("handovers").items().size()==1);
    Server again;again.w.restore(file);again.now=s.now+3600;
    auto tb2=again.token("bob","Bob");
    CHECK(stateIn(again.read(tb2,BobRelay),"forme",id)=="released");
    CHECK(again.say(tb2,step("received",id)).status==200);
    // cargo=off: no new offer or accept; nothing open listed.
    Server off({"cargo=off"});auto oa=off.token("ann","Ann"),ob=off.token("bob","Bob");
    CHECK(off.say(oa,offerBody("o1","")).status==403);
    auto r=off.read(ob,BobRelay);CHECK(!r.get("on").boolean(true)&&r.get("forme").items().empty());
}
// A load onto another player's vehicle (dest): only the named owner's game takes it, saying it is a load of that kind,
// with his vehicle near the offer and the carrier it goes onto (said again: the same carrier); the steps after are the
// hand-over's; the world file keeps where it goes; the rule decides new loads too.
static std::string loadBody(const std::string& ref,const std::string& to,const char* dest,double x=10){
    std::string b=offerBody(ref,to,x);b.pop_back();return b+",\"dest\":\""+dest+"\"}";}
static std::string loadAccept(const std::string& id,const std::string& me,const char* dest,int64_t carrier,double x=14){
    std::string b=acceptBody(id,me,x);b.pop_back();return b+",\"dest\":\""+dest+"\",\"carrier\":"+std::to_string(carrier)+"}";}
static json::Value entryOf(const json::Value& list,const std::string& id){auto* v=find(list,id);return v?*v:json::Value();}
static void loads(){
    Server s;auto ta=s.token("ann","Ann"),tb=s.token("bob","Bob"),tc=s.token("cee","Cee");
    CHECK(s.say(ta,loadBody("v0","","vehicle")).status==400);          // a load names the owner
    CHECK(s.say(ta,loadBody("v0",BobRelay,"boat")).status==400);       // a vehicle or a cart
    auto first=s.say(ta,loadBody("v1",BobRelay,"vehicle"));CHECK(first.status==200&&doc(first).get("dest").string()=="vehicle");
    const std::string id=doc(first).get("id").string();
    auto rb=s.read(tb,BobRelay);CHECK(stateIn(rb,"forme",id)=="open"&&entryOf(rb.get("forme"),id).get("dest").string()=="vehicle");
    CHECK(!find(s.read(tc,CeeRelay).get("forme"),id));
    // Not Cee's vehicle; not as a hand-over or onto Bob's cart; not with Bob's truck 30 m away; at 12 m it is (a
    // hand-over would be refused there).
    CHECK(s.say(tc,loadAccept(id,CeeRelay,"vehicle",7)).status==403);
    CHECK(s.say(tb,acceptBody(id,BobRelay)).status==409&&s.say(tb,loadAccept(id,BobRelay,"cart",7)).status==409);
    CHECK(s.say(tb,loadAccept(id,BobRelay,"vehicle",7,40)).status==403);
    auto took=s.say(tb,loadAccept(id,BobRelay,"vehicle",7,22));CHECK(took.status==200&&doc(took).get("onto").integer()==7);
    CHECK(stateIn(s.read(ta,AnnRelay),"mine",id)=="accepted");
    auto mine=s.read(ta,AnnRelay);CHECK(entryOf(mine.get("mine"),id).get("onto").integer()==7&&entryOf(mine.get("mine"),id).get("taker").string()=="Bob");
    // Said again: the same carrier answers the same; another carrier is refused (one case, one vehicle).
    CHECK(s.say(tb,loadAccept(id,BobRelay,"vehicle",7)).status==200);
    auto twice=s.say(tb,loadAccept(id,BobRelay,"vehicle",9));CHECK(twice.status==409&&doc(twice).get("state").string()=="accepted");
    CHECK(entryOf(s.read(tb,BobRelay).get("forme"),id).get("onto").integer()==7);
    CHECK(s.say(ta,step("released",id)).status==200&&stateIn(s.read(tb,BobRelay),"forme",id)=="released");
    // The world file keeps it, where it goes too; Bob's game started again finds it and says it has it.
    auto file=s.w.snapshot();
    Server again;try{again.w.restore(file);}catch(const std::exception&){CHECK(!"the world file with a load refused");}
    again.now=s.now+60;auto tb2=again.token("bob","Bob");
    auto rb2=again.read(tb2,BobRelay);CHECK(stateIn(rb2,"forme",id)=="released"&&entryOf(rb2.get("forme"),id).get("onto").integer()==7&&entryOf(rb2.get("forme"),id).get("dest").string()=="vehicle");
    CHECK(again.say(tb2,step("received",id)).status==200&&stateIn(again.read(tb2,BobRelay),"forme",id)=="done");
    // A hand-over is not a load: a load's accept on one is refused.
    const std::string h=doc(s.say(tc,offerBody("c1",BobRelay))).get("id").string();
    CHECK(s.say(tb,loadAccept(h,BobRelay,"cart",3)).status==409&&s.say(tb,acceptBody(h,BobRelay)).status==200);
    // A cart: the same; cargo=off: no load offered or accepted.
    const std::string k=doc(s.say(ta,loadBody("v2",BobRelay,"cart"))).get("id").string();
    CHECK(!k.empty()&&s.say(tb,loadAccept(k,BobRelay,"cart",0)).status==200);
    Server off({"cargo=off"});auto oa=off.token("ann","Ann");off.token("bob","Bob");
    CHECK(off.say(oa,loadBody("o1",BobRelay,"vehicle")).status==403&&off.say(oa,loadBody("o2",BobRelay,"cart")).status==403);
}
int main(){
    named();race();kept();loads();
    if(failures){std::fprintf(stderr,"%u handover oracle failures\n",failures);return 1;}
    std::puts("handover tests passed");return 0;
}
