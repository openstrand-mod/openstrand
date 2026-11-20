// The native game's history cursor, and live copies' native label metadata, through a running World's API.
#include "world.h"
#include <cstdio>
using namespace world;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"structure social oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static json::Value doc(const Reply& r){CHECK(r.status==200);return json::parse(r.body);}
static std::string session(World& w,const char* key,const char* name){return doc(w.signIn(key,name,"g")).get("session").get("token").string();}
static std::string token(World& w,const char* key){return w.apiNoticeToken(key,100).get("token").string();}
static std::string make(World& w,const std::string& who,const char* kind){return doc(w.call(who,"createObject",std::string("{\"t\":\"")+kind+"\",\"q\":226,\"px\":100,\"py\":200,\"pz\":300}",100)).get("id").string();}
static void run(){
    unsigned n=0;World w([&]{return "token"+std::to_string(++n);});auto policy=presetPolicy("friends");policy.identity="none";w.setPolicy(policy);
    auto ann=session(w,"ann","Ann"),bob=session(w,"bob","Bob");auto ta=token(w,"ann"),tb=token(w,"bob");
    auto id=make(w,ann,"l");auto first=doc(w.built(tb,"",100));
    CHECK(first.get("objects").items().size()==1);
    auto row=first.get("objects").items().at(0);CHECK(row.get("id").string()==id&&row.get("c").string()==playerId("ann")&&row.get("builder_name").string()=="Ann"&&row.get("lp").integer(-1)==0);
    const auto since=first.get("version").string();
    auto like=[&](World& server,const std::string& who,int lp,int lp2){return server.call(who,"sendLike","{\"oid\":\""+id+"\",\"lp\":"+std::to_string(lp)+",\"lp2\":"+std::to_string(lp2)+",\"lt\":\"\"}",101);};
    CHECK(like(w,bob,3,2).status==200);
    auto changed=doc(w.built(tb,since,101));CHECK(changed.get("objects").items().size()==1);
    if(!changed.get("objects").items().empty())CHECK(changed.get("objects").items()[0].get("lp").integer()==5);
    auto history=[&](World& server,const std::string& who,int64_t after){return doc(server.call(who,"getLikeHistory","{\"since\":"+std::to_string(after)+"}",101)).get("like_histories");};
    auto h=history(w,ann,0);CHECK(h.items().size()==1);
    auto entry=h.items().at(0);CHECK(entry.get("lp").integer()==3&&entry.get("lp2").integer()==2&&entry.get("sc").integer()==1&&entry.get("uid").string()==playerId("bob")&&entry.get("oid").string()==id);
    const int64_t cursor=entry.get("t").integer();
    CHECK(history(w,bob,0).items().empty()&&history(w,ann,cursor).items().empty());
    // A like in the very same second after the game consumed the first must not be lost. Restart between them too.
    World resumed;resumed.restore(w.snapshot());CHECK(like(resumed,bob,1,0).status==200);
    auto later=history(resumed,ann,cursor);CHECK(later.items().size()==1&&later.items()[0].get("lp").integer()==1&&later.items()[0].get("t").integer()>cursor);
    CHECK(like(resumed,bob,-1,2).status==400); // each component, not only their sum, must be nonnegative
    CHECK(like(resumed,ann,1,0).status==200);CHECK(history(resumed,ann,0).items().size()==2); // no self award
    CHECK(doc(w.built(ta,"",101)).get("objects").items().empty());
    CHECK(w.built("bad-token","",101).status==403);
}
int main(){run();if(failures)return 1;std::puts("structure social server oracles passed");}
