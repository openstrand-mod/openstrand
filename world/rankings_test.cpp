// The game's leaderboards through the server (rankings.h, README "Rankings"): the game's six ranking calls through
// World::call with the game's own bodies, the ranks they answer, the best score kept, the policy, the world file, the
// boards with names through the Front (/coop/rankings), the limits. Every check has a mutant (MUTANT_RANKING_*).
#include "front.h"
#include "api.h"
#include <cstdio>
using namespace world;using json::Value;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"rankings oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
static unsigned sequence=0;
struct Server {
    World w;Front f;int64_t now=1800000000;std::map<std::string,std::string> session,notice;
    Server():w([]{return "token"+std::to_string(++sequence);}),f(w,"secret"){
        set("rankings=on");   // off by default in every preset since 2026-11-22; these tests are about rankings on
        for(auto who:{"ann","bob","cee"}){
            auto auth=json::parse(w.signIn(who,who,"g").body);session[who]=auth.get("session").get("token").string();
            notice[who]=w.apiNoticeToken(who,now).get("token").string();}}
    // A gateway call with the body as the game sends it: {"data":"<json, quotes not escaped>"}.
    Value call(const std::string& who,const std::string& name,const std::string& body,int* status=nullptr){
        auto r=w.call(session[who],name,"{\"data\":\""+body+"\"}",now);if(status)*status=r.status;return json::parse(r.body);}
    Value put(const std::string& who,int64_t mid,int64_t score,int d=0,const char* name="putRankingRecords"){
        return call(who,name,"{\"recs\":[{\"mid\":"+std::to_string(mid)+",\"sid\":1,\"s\":"+std::to_string(score)+",\"tc\":3,\"cc\":1,\"f\":512,\"c\":8,\"r\":12,\"d\":"+std::to_string(d)+",\"dr\":0}]}");}
    Value latest(const std::string& who,int64_t mid){return call(who,"getLatestRank","{\"mid\":"+std::to_string(mid)+"}");}
    Value boards(const std::string& who,bool all=false){Request r;r.method="GET";r.target=all?"/secret/coop/rankings?all=1":"/secret/coop/rankings";r.headers["x-coop-token"]=notice[who];
        auto reply=f.handle(r,now);return reply.status==200?json::parse(reply.body):Value();}
    void set(const char* kv){auto p=w.policy();setPolicy(p,kv);w.setPolicy(p);}
};
int main(){
    // The tiers: the best is always top 1 %, the last of two 51 % (top 60 %).
    CHECK(Rankings::rank(1,1)==std::make_pair(0,1)&&Rankings::rank(2,2)==std::make_pair(4,51)&&Rankings::rank(10,10)==std::make_pair(8,91)&&Rankings::rank(100,100)==std::make_pair(9,100));
    CHECK(Rankings::rank(0,5).first==RankUnranked&&Rankings::rank(6,5).first==RankUnranked);
    {Server s;
        // The seasons: four, the current (the second) always open; the season before ends where it starts.
        auto sch=s.call("ann","getRankingSchedules","{\"rn\":4,\"ct\":1800000000}");auto& rs=sch.get("rs").items();
        CHECK(rs.size()==4&&rs[1].get("bi").integer()==RankingSeason&&rs[1].get("s").integer()<=s.now&&rs[1].get("e").integer()>s.now);
        CHECK(rs.size()==4&&rs[0].get("e").integer()<=rs[1].get("s").integer()&&rs[2].get("bi").integer()==RankingSeason+1&&sch.get("ut").integer()==s.now);
        // Ann alone: the best, top 1 %; her record comes back with the server's rank, her score and counts kept.
        auto a=s.put("ann",1001,500);auto& r=a.get("rs").items();
        CHECK(r.size()==1&&r[0].get("mid").integer()==1001&&r[0].get("s").integer()==500&&r[0].get("r").integer()==0&&r[0].get("dr").integer()==1&&r[0].get("c").integer()==8&&r[0].get("tc").integer()==3);
        CHECK(a.get("rw").get("ms").isArray()&&a.get("ut").integer()==s.now);
        // Every records answer carries its ten medals: the game reads ten without a length check (an empty list crashed it).
        auto tenMedals=[](const json::Value& v){auto& ms=v.get("rw").get("ms").items();if(ms.size()!=Rankings::RankingMedals)return false;
            for(auto& m:ms){if(!m.isInt())return false;}
            return true;};
        CHECK(tenMedals(a)&&tenMedals(s.latest("ann",1001))&&tenMedals(s.call("ann","getPlayerRankingRecords","{}")));
        // Bob beats her: he is first, she is second of two (51 %, the 60 % tier).
        s.now+=10;auto b=s.put("bob",1001,700);CHECK(b.get("rs").items().size()==1&&b.get("rs").items()[0].get("dr").integer()==1&&b.get("rs").items()[0].get("r").integer()==0);
        auto l=s.latest("ann",1001);CHECK(l.get("rs").items().size()==1&&l.get("rs").items()[0].get("dr").integer()==51&&l.get("rs").items()[0].get("r").integer()==4&&l.get("rs").items()[0].get("s").integer()==500);
        // A worse run keeps her best; a better one counts (updateRankingRecords as putRankingRecords).
        s.now+=10;auto worse=s.put("ann",1001,300);CHECK(worse.get("rs").items().size()==1&&worse.get("rs").items()[0].get("s").integer()==500);
        CHECK(s.call("ann","getPlayerRankingRecords","{}").get("rs").items().size()==1&&s.call("ann","getPlayerRankingRecords","{}").get("rs").items()[0].get("s").integer()==500);
        s.now+=10;auto better=s.put("ann",1001,900,0,"updateRankingRecords");CHECK(better.get("rs").items().size()==1&&better.get("rs").items()[0].get("dr").integer()==1);CHECK(tenMedals(better));
        CHECK(s.latest("bob",1001).get("rs").items()[0].get("dr").integer()==51);
        // Another difficulty is another board; Cee has no score: nothing on hers, and never someone else's.
        s.put("cee",1001,10,1);CHECK(s.latest("cee",1001).get("rs").items().size()==1&&s.latest("cee",1001).get("rs").items()[0].get("d").integer()==1&&s.latest("cee",1001).get("rs").items()[0].get("dr").integer()==1);
        CHECK(s.latest("cee",2002).get("rs").items().empty()&&s.latest("bob",2002).get("rs").items().empty());
        // Bodies the game never sends are refused whole.
        int st=0;s.call("ann","putRankingRecords","{\"recs\":{}}",&st);CHECK(st==400);
        s.call("ann","putRankingRecords","{\"recs\":[{\"mid\":5,\"s\":-1}]}",&st);CHECK(st==400);
        s.call("ann","putRankingRecords","{\"recs\":[{\"mid\":5,\"s\":1,\"r\":300}]}",&st);CHECK(st==400);
        s.call("ann","getLatestRank","{}",&st);CHECK(st==400);
        CHECK(s.call("ann","getPlayerRankingRecords","{}").get("rs").items().size()==1);
        // The boards with names (/coop/rankings): under stats=everyone both lines; under stats=own only his own.
        auto bd=s.boards("bob");CHECK(bd.get("on").boolean()&&bd.get("boards").items().size()==1);
        {auto& lines=bd.get("boards").items()[0].get("lines").items();CHECK(lines.size()==2&&lines[0].get("name").string()=="ann"&&lines[0].get("place").integer()==1&&!lines[0].get("own").boolean()&&lines[1].get("own").boolean());}
        CHECK(s.boards("bob",true).get("boards").items().size()==2&&s.boards("ann").get("boards").items().size()==1);
        s.set("stats=own");bd=s.boards("bob");
        CHECK(bd.get("boards").items().size()==1&&bd.get("boards").items()[0].get("lines").items().size()==1&&bd.get("boards").items()[0].get("lines").items()[0].get("own").boolean()&&bd.get("boards").items()[0].get("lines").items()[0].get("place").integer()==2);
        s.set("stats=everyone");
        {Request r;r.method="GET";r.target="/secret/coop/rankings";r.headers["x-coop-token"]="wrong";CHECK(s.f.handle(r,s.now).status==403);}
        // Kept in the world file, and a file with a record of nobody here refused.
        auto doc=s.w.snapshot();World back;back.restore(doc);
        CHECK(json::parse(back.snapshot().dump()).get("rankings").items().size()==3);
        {auto bad=doc;auto list=Value::array();auto one=doc.get("rankings").items()[0];one.set("player","zygo_nobody");list.push(one);bad.set("rankings",list);
         bool refused=false;try{World x;x.restore(bad);}catch(const std::exception&){refused=true;}CHECK(refused);}
        // His own records of one season go when his game asks; the others' stay.
        auto gone=s.call("ann","deletePlayerRankingRecords","{\"sid\":1}",&st);CHECK(st==200&&s.call("ann","getPlayerRankingRecords","{}").get("rs").items().empty());
        CHECK(s.latest("bob",1001).get("rs").items()[0].get("dr").integer()==1);
        // rankings=off: no season open, nothing kept, nothing answered.
        s.set("rankings=off");CHECK(s.call("ann","getRankingSchedules","{\"rn\":4}").get("rs").items().empty());
        CHECK(s.put("ann",3003,10).get("rw").get("ms").items().size()==Rankings::RankingMedals&&s.call("ann","getPlayerRankingRecords","{}").get("rw").get("ms").items().size()==Rankings::RankingMedals);
        CHECK(s.put("ann",3003,10).get("rs").items().empty()&&s.latest("bob",1001).get("rs").items().empty()&&s.boards("bob").get("boards").items().empty()&&!s.boards("bob").get("on").boolean());
        s.set("rankings=on");CHECK(s.latest("ann",3003).get("rs").items().empty()&&s.latest("bob",1001).get("rs").items().size()==1);
        // A removed player's scores go with him.
        s.w.removePlayer(playerId("cee"));CHECK(s.latest("cee",1001).get("rs").items().empty()||s.call("cee","getPlayerRankingRecords","{}").get("rs").items().empty());
        CHECK(json::parse(s.w.snapshot().dump()).get("rankings").items().size()==1);
    }
    {Server s;   // A banned player does not count on the boards.
        s.put("ann",7,100);s.put("bob",7,200);CHECK(s.latest("ann",7).get("rs").items()[0].get("dr").integer()==51);
        s.w.ban(playerId("bob"),true);CHECK(s.latest("ann",7).get("rs").items()[0].get("dr").integer()==1);}
    {Server s;   // The limits: one player's boards; a record beyond is answered unranked and not kept.
        for(int call=0;call<16;++call){std::string recs;for(int i=0;i<64;++i){if(!recs.empty())recs+=",";recs+="{\"mid\":"+std::to_string(call*64+i)+",\"s\":5}";}
            s.call("ann","putRankingRecords","{\"recs\":["+recs+"]}");}
        CHECK(s.call("ann","getPlayerRankingRecords","{}").get("rs").items().size()==RankingsPerPlayer);
        auto over=s.put("ann",99999,5);CHECK(over.get("rs").items().size()==1&&over.get("rs").items()[0].get("r").integer()==RankUnranked&&s.latest("ann",99999).get("rs").items().empty());
        std::string many;for(int i=0;i<65;++i){if(!many.empty())many+=",";many+="{\"mid\":1,\"s\":1}";}
        int st=0;s.call("bob","putRankingRecords","{\"recs\":["+many+"]}",&st);CHECK(st==400);}
    if(failures){std::fprintf(stderr,"%u rankings checks failed\n",failures);return 1;}
    std::puts("rankings: schedules, ranks, best kept, boards with names, policy, world file, limits");
    return 0;
}
