// Account limits through the HTTP surface without sockets, with a caller-controlled clock and peer address.
#include "front.h"
#include "api.h"
#include "collection.h"
#include <atomic>
#include <cctype>
#include <cstdio>
#include <thread>
using namespace world;
namespace id=world::identity;
static unsigned failures=0,counter=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"rate limits oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
constexpr uint32_t A=0x0a000001,B=0x0a000002,Loop=0x7f000002;
constexpr int64_t Now=1800000000;
struct Server {
    World w;Front f;uint32_t ip=A;int64_t now=Now;uint64_t ms=1000;bool limitLoopback=false;
    Server():w([]{return "token"+std::to_string(++counter);}),f(w,"secret"){}
    void policy(std::initializer_list<const char*> settings,const char* preset="friends"){
        auto p=presetPolicy(preset);for(auto s:settings)setPolicy(p,s);w.setPolicy(p);}
    Reply raw(const std::string& path,const std::string& body="",std::map<std::string,std::string> headers={},const char* method="GET"){
        Request r;r.method=method;r.target="/secret"+path;r.body=body;r.headers=std::move(headers);
        r.headers["host"]="server:8089";r.source={ip,limitLoopback,now};r.receivedMs=ms;return f.handle(r,now);}
    Reply api(const id::Keys& k,const std::string& call,const std::string& extra=""){
        const auto text="{\"player\":\""+id::account(k.pub)+"\""+extra+"}";const auto path="/coop/"+call;
        std::map<std::string,std::string> h;
        for(auto x:id::signRequest(k,"POST","/secret"+path,w.serverId(),text,now,id::newNonce())){
            for(auto& c:x.first)c=char(std::tolower(static_cast<unsigned char>(c)));
            h[x.first]=x.second;}
        return raw(path,text,h,"POST");}
    Reply signin(const std::string& key){return raw("/k/"+key+"/auth/ds");}
    size_t players(){return w.snapshot().get("players").items().size();}
};
static std::string field(const Reply& r,const char* key){CHECK(r.status==200);return r.status==200?json::parse(r.body).get(key).string():"";}
static int refused(const std::function<void()>& f){try{f();return 200;}catch(const Refused& e){return e.status;}catch(const std::exception&){return 403;}}
static void stores(){
    PlayerLimits g(2);
    for(int i=0;i<3;++i)CHECK(g.request("a",1000,2,3));
    CHECK(!g.request("a",1000,2,3));CHECK(!g.request("a",1499,2,3));CHECK(g.request("a",1500,2,3));
    CHECK(g.request("b",1500,2,3));CHECK(!g.request("c",1500,2,3)); // busy entries cannot be evicted
    CHECK(!g.request("a",100,2,3));CHECK(g.request("c",3000,2,3));
    for(int i=0;i<100;++i)CHECK(g.request("a",3000,0,1));
    PlayerLimits h;for(int i=0;i<3;++i)CHECK(h.request("a",1000,2,3));
    CHECK(!h.request("a",1000,2,10));CHECK(h.request("a",2000,2,1));CHECK(!h.request("a",2000,2,1));
    AccountLimits accounts(2);AccountSource a{A,false,0},b{B,false,0},c{B+1,false,0};
    CHECK(accounts.admit(a,2,10));CHECK(accounts.admit(a,2,10));CHECK(!accounts.admit(a,2,10));
    CHECK(accounts.admit(b,2,10));CHECK(!accounts.admit(c,2,10));CHECK(!accounts.admit(a,2,10));
    a.now=9;CHECK(!accounts.admit(a,2,10));a.now=10;CHECK(accounts.admit(a,2,10));
    CHECK(accounts.admit(a,2,10));CHECK(!accounts.admit(a,2,10));c.now=10;CHECK(accounts.admit(c,2,10));
    CHECK(accounts.admit(a,3,10));CHECK(!accounts.admit(a,3,10));
    CHECK(accounts.admit(a,1,5));CHECK(!accounts.admit(a,1,5));
    for(int i=0;i<10;++i)CHECK(accounts.admit(a,0,10));
}
static void playerHttp(){
    Server s;s.policy({"player_rate=2","player_burst=2"});
    CHECK(s.signin("a").status==200);s.ip=B;CHECK(s.signin("a").status==200);
    s.ip=B+1;CHECK(s.signin("a").status==429);CHECK(s.signin("b").status==200);
    s.ms=1499;CHECK(s.signin("a").status==429);s.ms=1500;CHECK(s.signin("a").status==200);
    Server t;t.policy({"player_rate=1","player_burst=3"});auto r=t.signin("a");
    auto session=json::parse(r.body).get("session").get("token").string();
    auto notice=t.w.apiNoticeToken("a",Now).get("token").string();
    t.ip=B;CHECK(t.raw("/gate/e/getVersion","",{{"authorization","Bearer "+session}}).status==200);
    CHECK(t.raw("/coop/notices","",{{"x-coop-token",notice}}).status==200);
    t.ip=B+1;CHECK(t.raw("/coop/notices","",{{"x-coop-token",notice}}).status==429);
    CHECK(t.raw("/gate/e/getVersion","",{{"authorization","Bearer "+session}}).status==429);
    CHECK(t.raw("/coop/me?player=a").status==429);t.ms+=1000;CHECK(t.raw("/coop/me?player=a").status==200);
}
static void signedHttp(){
    Server s;s.policy({"player_rate=1","player_burst=2"},"public");auto a=id::makeKeys(),b=id::makeKeys();
    auto ticket=field(s.api(a,"ticket"),"ticket");s.ip=B;
    CHECK(s.raw("/t/"+ticket+"/auth/ds").status==200);CHECK(s.api(a,"ticket").status==429);CHECK(s.api(b,"ticket").status==200);
    auto nt=s.w.apiNoticeToken(id::account(a.pub),Now).get("token").string();
    CHECK(s.raw("/coop/notices","",{{"x-coop-token",nt}}).status==429);
    auto jt=s.w.apiJobToken(id::account(a.pub),false,Now).get("token").string();
    s.f.jobs=[](const Request&,const std::string&,const std::string&,const std::string&,int64_t){return Reply{200,"{}"};};
    CHECK(s.raw("/coop/jobs","",{{"x-coop-job-token",jt}}).status==429);
    s.w.setOwner(id::account(a.pub));auto dt=field(s.w.dashboardToken(id::account(a.pub),Now),"token");
    CHECK(s.raw("/coop/dashboard","",{{"x-coop-token",dt}}).status==429);
    Server t;t.policy({"player_rate=1","player_burst=1"},"public");std::map<std::string,std::string> bad;
    for(auto x:id::signRequest(a,"POST","/secret/coop/ticket",t.w.serverId(),"{}",Now,id::newNonce())){
        for(auto& c:x.first)c=char(std::tolower(static_cast<unsigned char>(c)));
        bad[x.first]=x.second;}
    CHECK(t.raw("/coop/ticket","{\"tampered\":true}",bad,"POST").status==401);CHECK(t.api(a,"ticket").status==200);
    // An expired credential cannot spend its owner's current allowance.
    Server u;u.policy({"player_rate=1","player_burst=1"},"public");
    auto expired=u.w.apiNoticeToken(id::account(a.pub),Now).get("token").string();
    u.now+=NoticeTokenUnusedSeconds+1;
    CHECK(u.raw("/coop/notices","",{{"x-coop-token",expired}}).status==403);
    CHECK(u.api(a,"ticket").status==200);
}
static void creation(){
    Server s;s.policy({"new_accounts=2","account_window=10","player_rate=0"});
    CHECK(s.signin("a").status==200);CHECK(s.signin("a").status==200);CHECK(s.signin("b").status==200);
    CHECK(s.signin("c").status==429&&s.players()==2);CHECK(s.signin("a").status==200);
    CHECK(s.raw("/k/c/auth/ds","",{{"x-forwarded-for","192.0.2.1"}}).status==429);
    CHECK(s.raw("/coop/choices","{\"player\":\"c\",\"offer_old\":\"yes\"}",{},"POST").status==429);
    CHECK(s.raw("/coop/friends","{\"player\":\"c\",\"show_others\":\"everyone\"}",{},"POST").status==429);
    CHECK(s.raw("/coop/notice-token","{\"player\":\"c\"}",{},"POST").status==429);
    collection::Collection camp;camp.area=226;camp.items.push_back(collection::Item{});std::string why;
    auto import=json::Value::object();import.set("player","importer");import.set("place","original");import.set("collection",collection::write(camp,why));
    CHECK(s.raw("/coop/import",import.dump(),{},"POST").status==429);
    CHECK(refused([&]{s.w.apiJobToken("c",false,Now,{A,false,Now});})==429);
    CHECK(refused([&]{s.w.jobPlayerName("c",{A,false,Now});})==429);
    s.ip=B;CHECK(s.signin("c").status==200);s.ip=A;s.now+=9;
    CHECK(s.signin("d").status==429);++s.now;CHECK(s.signin("d").status==200);
    Server t;t.policy({"new_accounts=1","player_rate=0"},"public");auto a=id::makeKeys(),b=id::makeKeys();
    CHECK(t.api(a,"ticket").status==200);CHECK(t.api(a,"ticket").status==200);
    for(const auto call:{"ticket","relay-token","notice-token"})CHECK(t.api(b,call).status==429);
    CHECK(t.api(b,"choices",",\"offer_old\":\"yes\"").status==429);
    CHECK(t.api(b,"friends",",\"show_others\":\"everyone\"").status==429);
    CHECK(t.players()==1);
    Server u;u.policy({"new_accounts=1","player_rate=0"});
    CHECK(u.raw("/coop/choices","{\"player\":\"bad\",\"offer_old\":\"invalid\"}",{},"POST").status==403);
    CHECK(u.signin("good").status==200);
    Server v;v.policy({"new_accounts=3","player_rate=0"});std::atomic<int> admitted{0};std::vector<std::thread> threads;
    for(int i=0;i<12;++i)threads.emplace_back([&,i]{if(v.w.signIn("a"+std::to_string(i),"","",{A,false,Now}).status==200)++admitted;});
    for(auto& t:threads)t.join();
    CHECK(admitted==3&&v.players()==3);
}
static void loopback(){
    Server s;s.policy({"new_accounts=1","player_rate=1","player_burst=1"});s.ip=Loop;
    for(int i=0;i<4;++i){CHECK(s.signin("a").status==200);CHECK(s.signin("b"+std::to_string(i)).status==200);}
    s.limitLoopback=true;CHECK(s.signin("a").status==200);CHECK(s.signin("a").status==429);
    CHECK(s.signin("new").status==200);CHECK(s.signin("another").status==429);
}
static void policy(){
    for(const auto preset:{"friends","solo","public"}){auto p=presetPolicy(preset);
        CHECK(p.playerRate==20&&p.playerBurst==200&&p.newAccounts==10&&p.accountWindow==86400);}
    Server s;s.policy({"player_rate=7","player_burst=13","new_accounts=3","account_window=17"});
    World restored;restored.restore(s.w.snapshot());CHECK(policyItems(restored.policy())==policyItems(s.w.policy()));
    for(const auto bad:{"player_rate=-1","player_rate=10001","player_rate=1.5","player_burst=0","player_burst=100001","new_accounts=-1","new_accounts=65537","account_window=0","account_window=604801","account_window=day"}){
        auto p=s.w.policy();const auto before=policyItems(p);bool rejected=false;try{setPolicy(p,bad);}catch(const std::exception&){rejected=true;}
        CHECK(rejected&&policyItems(p)==before);}
    for(const auto& item:policyItems(s.w.policy()))CHECK(settingText(item.first,item.second,0).size()>20);
    auto old=s.w.snapshot();json::Value minimal=json::Value::object();minimal.set("preset","friends");old.set("policy",minimal);restored.restore(old);
    CHECK(restored.policy().newAccounts==10&&restored.policy().playerRate==20);
}
int main(){
    stores();playerHttp();signedHttp();creation();loopback();policy();
    if(failures)return 1;
    std::puts("rate limits: ok");return 0;
}
