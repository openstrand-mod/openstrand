// The paths people walk on (passers.h): sent by whoever walked them, kept without a name, one where many go, told to whoever is near.
#include "passers.h"
#include "api.h"
#include "front.h"
#include "identity.h"
#include "jobs.h"
#include "../common/test_support.h"
#include <cstdio>
using namespace world;
using json::Value;
static unsigned counter=0;
struct Server {
    World w;Jobs jobs;Passers passers;Front front;int64_t now=1800000000000;
    Server():w([]{return "pass"+std::to_string(++counter);}),front(w,"secret"){
        w.setPolicy(presetPolicy("friends"));const auto tok=[](const Request& r){const auto t=r.headers.find("x-coop-job-token");return t==r.headers.end()?std::string():t->second;};
        front.jobs=[this,tok](const Request& r,const std::string& call,const std::string& q,const std::string& signer,int64_t){return jobs.api(w,r.method,call,q,r.body,signer,tok(r),"",now);};
        front.places=[this,tok](const Request& r,const std::string& call,const std::string& q,const std::string& signer,int64_t){return passers.api(w,r.method,call,q,r.body,signer,tok(r),now);};}
    void policy(const char* s){auto p=w.policy();setPolicy(p,s);w.setPolicy(p);}
    Reply call(const char* method,const std::string& name,const std::string& body="",const std::string& token=""){
        Request r;r.method=method;r.target="/secret/coop/"+name;r.body=body;r.headers["host"]="localhost";if(!token.empty())r.headers["x-coop-job-token"]=token;return front.handle(r,now/1000);}
    std::string token(const std::string& who){auto r=call("POST","job-token","{\"player\":\""+who+"\",\"publish\":true}");CHECK(r.status==200);return json::parse(r.body).get("token").string();}
    Value near(double x,double z,int region=1){auto r=call("GET","walks?x="+std::to_string(x)+"&z="+std::to_string(z)+"&region="+std::to_string(region));CHECK(r.status==200);return json::parse(r.body);}
};
static std::string path(double x,double z,double up=1,int n=17,int region=1){
    std::string s="{\"region\":"+std::to_string(region)+",\"points\":[";char b[96];for(int i=0;i<n;++i){std::snprintf(b,sizeof b,"%s[%.1f,%.1f,%.1f]",i?",":"",x+i*12,10+i*up,z);s+=b;}return s+"]}";}
int main(){
    Server s;const auto ann=s.token("Ann"),bob=s.token("Bob");
    // Whoever is known sends one; whoever is near reads it, and nothing in it or in the world's file says who it was.
    CHECK(s.call("POST","walk-put",path(0,0)).status==403);auto r=s.call("POST","walk-put",path(0,0),ann);CHECK(r.status==200&&json::parse(r.body).get("kept").boolean());
    auto a=s.near(50,30);CHECK(a.get("walks").items().size()==1&&a.get("now").integer()==s.now&&a.get("passers").integer()==4&&a.get("walks").items()[0].get("points").items().size()==17);
    CHECK(a.dump().find("Ann")==std::string::npos&&s.passers.snapshot().dump().find("Ann")==std::string::npos);
    CHECK(s.near(5000,0).get("walks").items().empty()&&s.near(50,30,2).get("walks").items().empty());
    // One at a time from each; where somebody walks already it stays one, until it is old.
    CHECK(s.call("POST","walk-put",path(0,400),ann).status==429);r=s.call("POST","walk-put",path(5,20),bob);CHECK(r.status==200&&!json::parse(r.body).get("kept").boolean());CHECK(s.near(0,0).get("walks").items().size()==1);
    s.now+=61000;CHECK(json::parse(s.call("POST","walk-put",path(0,400),ann).body).get("kept").boolean());CHECK(s.near(0,0).get("walks").items().size()==2);
    s.now+=1000;CHECK(json::parse(s.call("POST","walk-put",path(0,0,1,17,2),s.token("Cid")).body).get("kept").boolean());CHECK(s.near(0,0,2).get("walks").items().size()==1);   // another map of the game has its own
    s.now+=WalkRenewsS*1000;{const auto dan=s.token("Dan");CHECK(json::parse(s.call("POST","walk-put",path(5,20),dan).body).get("kept").boolean());a=s.near(0,0);CHECK(a.get("walks").items().size()==2&&a.get("walks").items()[0].get("id").string()=="w1");}
    // What nobody can walk is refused.
    s.now+=61000;const auto eve=s.token("Eve");for(const auto& bad:{path(0,900,20),path(0,900,1,3),std::string("{}"),std::string("{\"points\":[[1,2],[3,4]]}"),std::string("{\"points\":7}"),std::string("no")})CHECK(s.call("POST","walk-put",bad,eve).status==400);
    // Something taken along for somebody on one of them: one delivery more, once a minute or as long as the way takes, to somebody who can have waited there.
    {const auto fay=s.token("Fay");const auto who=s.w.jobAccount(fay,false,s.now/1000);s.w.signIn(who,"Fay","g");const auto favour=[&](const char* walk,double x,double z,const std::string& tok){return s.call("POST","favour","{\"walk\":\""+std::string(walk)+"\",\"to\":["+std::to_string(x)+","+std::to_string(z)+"]}",tok);};
     const auto done=[&]{int64_t n=-1;for(auto& [k,f]:s.w.porterFacts(s.now/1000))if(k==who)n=f.deeds[porterlevel::Deliveries];return n;};
     CHECK(favour("w1",900,0,"").status==403&&favour("w99",900,0,fay).status==404&&favour("w1",5,20,fay).status==400&&favour("w1",9000,0,fay).status==400);CHECK(s.call("POST","favour","{\"walk\":\"w1\"}",fay).status==400);
     const auto r1=favour("w1",900,0,fay);CHECK(r1.status==200&&json::parse(r1.body).get("counted").boolean()&&done()==1);
     s.now+=59000;CHECK(favour("w1",900,0,fay).status==429&&done()==1);s.now+=2000;CHECK(favour("w1",900,0,fay).status==200&&done()==2);
     for(int i=0;i<30;++i){s.now+=70000;CHECK(favour("w1",900,0,fay).status==200);}CHECK(done()<=2*FavoursADay&&done()>=FavoursADay);}   // so many a day, and it may be another day by now
    // Kept in the world's file; a damaged one is left out.
    auto saved=s.passers.snapshot();Passers again;CHECK(again.restore(saved)==0&&again.snapshot().dump()==saved.dump());
    {auto bad=json::parse(saved.dump());auto list=Value::array();for(auto& v:bad.get("list").items())list.push(v);auto x=Value::object();x.set("id",int64_t(9));x.set("points",7);list.push(x);bad.set("list",list);Passers b;CHECK(b.restore(bad)==1&&b.snapshot().get("list").items().size()==3);}
    // The rule: nobody on the way, nothing kept and nothing told.
    s.policy("passers=0");CHECK(s.call("GET","walks?x=0&z=0").status==404&&s.call("POST","walk-put",path(0,900),bob).status==404);s.policy("passers=12");CHECK(s.near(0,0).get("passers").integer()==12);
    bool refused=false;try{s.policy("passers=13");}catch(const std::exception&){refused=true;}CHECK(refused);
    if(!failures)std::puts("PASS: paths without names, one where many go, for whoever is near");
    return failures?1:0;}
