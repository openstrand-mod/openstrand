// The Players pages (playerstats.h) without a game: bounds, cleaning, units, the own line, the private layout, and how
// the server page (serverinfo.h) appends them. Mutants: PLAYERSTATS_BOUND, OWN, UNITS, EMPTY (mod/Makefile).
#include "playerstats.h"
#include "serverinfo.h"
#include "../world/json.h"
#include <cstdio>
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"player stats oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
using json::Value;
static bool has(const std::u16string& page,const std::u16string& part){return page.find(part)!=std::u16string::npos;}
static Value board(const std::string& stat,const std::string& label,std::vector<std::pair<std::string,int64_t>> leaders,int64_t me,int64_t rank,const std::string& own=""){
    auto b=Value::object();b.set("stat",stat);b.set("label",label);auto rows=Value::array();
    for(auto& l:leaders){auto r=Value::object();r.set("name",l.first);r.set("value",l.second);r.set("own",l.first==own);rows.push(r);}
    b.set("leaders",rows);auto m=Value::object();m.set("value",me);m.set("rank",rank);b.set("me",m);return b;
}
static Value answer(bool others,std::vector<Value> boards){
    auto doc=Value::object();doc.set("format",1);doc.set("others",others);doc.set("top",5);auto a=Value::array();for(auto& b:boards)a.push(b);doc.set("boards",a);return doc;
}
int main(){
    using mod::playerstats::pages;using mod::playerstats::value;
    // Units: centimetres as metres or kilometres, milliseconds as minutes or hours; counts as they are.
    CHECK(value("walked_cm",0)==u"0 m"&&value("walked_cm",99999)==u"999 m"&&value("walked_cm",100000)==u"1.0 km"&&value("driven_cm",1234567)==u"12.3 km");
    CHECK(value("played_ms",59999)==u"0 min"&&value("played_ms",3540000)==u"59 min"&&value("played_ms",3720000)==u"1 h 02 min"&&value("played_ms",36000000)==u"10 h 00 min");
    CHECK(value("likes_received",27)==u"27"&&value("likes_received",-3)==u"0");
    // Bounds and cleaning: at most MaxBoards statistics, MaxLeaders lines, names cut and their control characters gone.
    {std::vector<Value> many;
        for(int i=0;i<20;++i){std::vector<std::pair<std::string,int64_t>> rows;for(int j=0;j<8;++j)rows.push_back({std::string(100,'X')+"\n",8-j});many.push_back(board("likes_received","Likes\nreceived",rows,12,8));}
        auto p=pages(answer(true,many).dump());CHECK(p.size()==mod::playerstats::MaxBoards);
        if(!p.empty()){CHECK(has(p[0],u"Players 1 of 16\nLikesreceived"));CHECK(has(p[0],u"You: 12 (rank 8)"));CHECK(has(p[0],u"5. "));CHECK(!has(p[0],u"6. "));
            CHECK(!has(p[0],std::u16string(25,'X'))&&has(p[0],std::u16string(24,'X')+u": 8"));}}
    // Everyone's: the leaders in the server's order, this player marked, his own line with units, and a statistic
    // nobody counted takes no page.
    {auto doc=answer(true,{board("walked_cm","Distance walked",{{"Ann",250000},{"Bob",4200}},4200,2,"Bob"),
                           board("mules_downed","MULEs downed",{{"Ann",0},{"Bob",0}},0,2),
                           board("played_ms","Time played",{{"Bob",7200000}},7200000,1,"Bob")});
        auto p=pages(doc.dump());CHECK(p.size()==2);
        if(p.size()==2){CHECK(has(p[0],u"Players 1 of 2\nDistance walked\n1. Ann: 2.5 km\n2. Bob (you): 42 m\nYou: 42 m (rank 2)"));
            CHECK(has(p[1],u"Players 2 of 2\nTime played\n1. Bob (you): 2 h 00 min\nYou: 2 h 00 min (rank 1)"));}
        auto none=pages(answer(true,{board("mules_downed","MULEs downed",{{"Ann",0}},0,1)}).dump());CHECK(none.size()==1&&!none.empty()&&has(none[0],u"Nothing counted"));}
    // Only his own (stats=own): his totals, a few to a page, nobody else's name even if the answer carried one.
    {std::vector<Value> own;for(int i=0;i<10;++i)own.push_back(board("deliveries","Deliveries "+std::to_string(i),{{"Eve",99}},i,0));
        auto p=pages(answer(false,own).dump());CHECK(p.size()==2);
        if(p.size()==2){CHECK(has(p[0],u"Your statistics 1 of 2\nOther players' statistics are private here.\nDeliveries 0: 0"));CHECK(has(p[1],u"Deliveries 9: 9")&&!has(p[1],u"Deliveries 7"));
            CHECK(!has(p[0],u"Eve")&&!has(p[1],u"Eve")&&!has(p[0],u"rank"));}}
    // The server page: the Players pages come after the server's own pages, read from the policy answer's leaderboard.
    {auto doc=answer(true,{board("likes_received","Likes received",{{"Bob",27}},12,8)});
        auto policy=Value::object();policy.set("format",1);policy.set("leaderboard",doc);
        auto v=mod::serverinfo::parse(policy.dump());mod::serverinfo::Facts f;f.server=true;auto all=mod::serverinfo::pages(f,v);
        CHECK(all.size()==2&&!all.empty()&&has(all.back(),u"1. Bob: 27\nYou: 12 (rank 8)"));
        policy.set("leaderboard","garbage");CHECK(mod::serverinfo::pages(f,mod::serverinfo::parse(policy.dump())).size()==1);}
    // The merge the mod makes of its two reads: the stats answer under "leaderboard"; the policy alone on anything odd.
    {auto doc=answer(true,{board("likes_received","Likes received",{{"Bob",27}},12,8)}).dump();
        auto merged=mod::playerstats::withLeaderboard(R"({"format":1,"name":"B"})",doc);mod::serverinfo::Facts f;f.server=true;
        CHECK(mod::serverinfo::pages(f,mod::serverinfo::parse(merged)).size()==2);
        CHECK(mod::playerstats::withLeaderboard(R"({"format":1})","garbage")==R"({"format":1})"&&mod::playerstats::withLeaderboard("nope",doc)=="nope");
        CHECK(mod::playerstats::withLeaderboard(R"({"format":1})",std::string(mod::playerstats::MaxBody+1,' '))==R"({"format":1})");}
    for(auto bad:{"","[]","{\"format\":2,\"boards\":[]}","garbage","{\"format\":1,\"boards\":{}}"})CHECK(pages(bad).empty());
    CHECK(pages(std::string(mod::playerstats::MaxBody+1,' ')).empty());
    static_assert(2*mod::playerstats::ReadMs<=mod::serverinfo::WaitMs,"both reads fit the page's wait");
    if(failures)return 1;
    std::puts("player stats tests passed");return 0;
}
