#pragma once
// The game's own leaderboards through this server (README "Rankings": the Director's Cut's ranking orders, races and
// the firing range among them). The game's calls and their shapes are read from the executable (../mod/game_offsets.md,
// "Rankings"): getRankingSchedules (the seasons), putRankingRecords and updateRankingRecords (a player's records),
// getPlayerRankingRecords (all his records), getLatestRank (his rank on one order's board) and
// deletePlayerRankingRecords (his records of one season). The game shows a player his own place only: a rank and a
// detail, never the others' names. Here every board is always open: one season that started in 2020 and ends in 2100.
//
// A record is the game's OTGCRankingRecord: `mid` the order, `d` the difficulty, `c` its category, `s` the score (the
// game keeps a record only when its score is higher: higher is better), `tc` and `cc` tries and clears, `f` flags,
// `sid` the season, `r` and `dr` the rank and its detail. One board per order and difficulty; each player's best score
// on it is kept. The rank the server answers: the player's place among this server's players on that board, as a
// percentage (the players before him per hundred, plus one: 1 for the best, 51 for the second of two) in `dr`, and in
// `r` the tier the game's rewards are given for (top 1, 10, 30, 50, 60, 70, 80, 90, 95, 100 %: 0..9; RankUnranked 12
// when he has no score there). That the game reads `r` and `dr`
// this way is not confirmed (README, "Rankings", Unknown).
//
// The store is game-free and has no lock of its own: the World calls it under its lock. Times are the server's seconds.
#include "../common/json.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>
namespace world {
// The seasons the game is told: four (the game asks for four, `rn`), the current one second (the game's current season
// is the second schedule's `bi`, ../mod/game_offsets.md "Rankings").
constexpr int64_t RankingSeason=1,RankingSeasonStart=1577836800,RankingSeasonEnd=4102444800,RankingSeasonLength=28*24*3600;
// At most RankingBatch records in one call; RankingBoardsMax boards in a world; RankingsPerPlayer boards one player has a
// score on (a record beyond either is answered and not kept); a score at most RankingScoreMax.
constexpr size_t RankingBatch=64,RankingBoardsMax=4000,RankingsPerPlayer=1000;
constexpr int64_t RankingScoreMax=int64_t(1)<<53,RankingCountMax=0xffffffffll;
constexpr int RankUnranked=12;
constexpr int RankTiers[]={1,10,30,50,60,70,80,90,95,100};
class Rankings {
public:
    // A records answer's medals (`rw.ms`): the game copies exactly RankingMedals numbers from it without checking its
    // length (../mod/game_offsets.md "Rankings": 0x3459890 reads the array's data at +0x10), so an empty list crashes
    // the game. Every records answer carries them, zeros while this server gives none.
    static constexpr size_t RankingMedals=10;
    static json::Value medals(){
        json::Value ms=json::Value::array();
#ifndef MUTANT_RANKING_MEDALS_EMPTY
        for(size_t i=0;i<RankingMedals;++i)ms.push(json::Value(int64_t(0)));
#endif
        return ms;}
    using Value=json::Value;
    struct Record { std::string player;int64_t mission=0,score=0,tries=0,clears=0,flags=0,season=RankingSeason,at=0;int difficulty=0,category=0; };
    // A call's outcome: the game's answer, or a refusal (status, code, reason). `changed`: the world must be saved.
    struct Answer { int status=200;std::string code,why;Value body;bool changed=false; };
    // Who is on the boards: players this server still has and has not banned.
    using Counts=std::function<bool(const std::string& player)>;
    // The tier and percentage of place `place` (1 the best) among `of` players.
    static std::pair<int,int> rank(size_t place,size_t of){
        if(!place||!of||place>of)return {RankUnranked,0};
        const int percent=int((place-1)*100/of)+1;   // the best is always 1, the last of ten 91
        int tier=0;while(tier<9&&percent>RankTiers[tier])++tier;
        return {tier,percent};}
    // getRankingSchedules: four seasons, the current always open. Their dates are milliseconds: the game holds them against its clock times 1000 (0x345e3a0). In
    // seconds the season was long over for it, and it asked for the schedule and the player's records again, several times a second (seen live 2026-12-23).
    static Value schedules(int64_t now){
        Value rs=Value::array();
        auto one=[&](int64_t bi,int64_t s,int64_t e){Value v=Value::object();v.set("bi",bi);
#ifndef MUTANT_RANKING_SECONDS
            v.set("s",s*1000);v.set("e",e*1000);
#else
            v.set("s",s);v.set("e",e);
#endif
            rs.push(v);};
#ifndef MUTANT_RANKING_SEASON
        one(RankingSeason-1,RankingSeasonStart-RankingSeasonLength,RankingSeasonStart);
        one(RankingSeason,RankingSeasonStart,RankingSeasonEnd);
#else
        one(RankingSeason,RankingSeasonStart,RankingSeasonEnd);
        one(RankingSeason-1,RankingSeasonStart-RankingSeasonLength,RankingSeasonStart);
#endif
        one(RankingSeason+1,RankingSeasonEnd,RankingSeasonEnd+RankingSeasonLength);
        one(RankingSeason+2,RankingSeasonEnd+RankingSeasonLength,RankingSeasonEnd+2*RankingSeasonLength);
        Value out=Value::object();out.set("rs",rs);out.set("ut",now);return out;}
    // putRankingRecords and updateRankingRecords {"recs":[...]}: each record checked first (a bad one refuses the call),
    // then kept when it is the player's best on its board; answered with his record on each board named, ranked.
    Answer put(const std::string& me,const Value& in,const Counts& counts,int64_t now){
        const Value& list=in.get("recs");
        if(!list.isArray()||list.items().size()>RankingBatch)return refuse(400,"bad-records","recs: a list of at most 64 records");
        std::vector<Record> given;
        for(auto& item:list.items()){Record r;if(!read(item,r))return refuse(400,"bad-records","a record has mid, s, tc, cc, f, c, r, d, dr in range");r.player=me;r.at=now;given.push_back(r);}
        Answer a;Value rs=Value::array();
        for(auto& r:given){
            const Key k{r.mission,r.difficulty};auto board=boards_.find(k);
            const bool fresh=board==boards_.end()||!board->second.count(me);
            if(fresh&&((board==boards_.end()&&boards_.size()>=RankingBoardsMax)||boardsOf(me)>=RankingsPerPlayer)){rs.push(answer(r,{RankUnranked,0}));continue;}
            auto& mine=boards_[k][me];
            if(fresh){mine=r;a.changed=true;}
            else{
#ifndef MUTANT_RANKING_BEST
                if(r.score>mine.score){mine.score=r.score;mine.flags=r.flags;mine.at=now;a.changed=true;}
#else
                mine.score=r.score;mine.flags=r.flags;mine.at=now;a.changed=true;
#endif
                if(r.tries>mine.tries||r.clears>mine.clears){mine.tries=std::max(mine.tries,r.tries);mine.clears=std::max(mine.clears,r.clears);a.changed=true;}
                mine.category=r.category;mine.season=r.season;}
            rs.push(answer(mine,placeOf(k,me,counts)));}
        a.body=records(rs,now);return a;}
    // getPlayerRankingRecords: every record of his, ranked.
    Answer player(const std::string& me,const Counts& counts,int64_t now) const {
        Value rs=Value::array();
        for(auto& b:boards_){auto m=b.second.find(me);if(m!=b.second.end())rs.push(answer(m->second,placeOf(b.first,me,counts)));}
        Answer a;a.body=records(rs,now);return a;}
    // getLatestRank {"mid":N}: his records of that order (one per difficulty), ranked; none when he has no score there.
    Answer latest(const std::string& me,const Value& in,const Counts& counts,int64_t now) const {
        if(!in.get("mid").isInt()||in.get("mid").integer()<0)return refuse(400,"bad-rank","mid: an order's id");
        const int64_t mid=in.get("mid").integer();Value rs=Value::array();
        for(auto& b:boards_){
#ifndef MUTANT_RANKING_OWN
            if(std::get<0>(b.first)!=mid)continue;
            auto m=b.second.find(me);
            if(m==b.second.end())continue;
#else
            if(std::get<0>(b.first)!=mid||b.second.empty())continue;
            auto m=b.second.begin();
#endif
            rs.push(answer(m->second,placeOf(b.first,me,counts)));}
        Answer a;a.body=records(rs,now);return a;}
    // deletePlayerRankingRecords {"sid":N}: his records of that season go.
    Answer remove(const std::string& me,const Value& in,size_t& gone){
        gone=0;if(!in.get("sid").isInt())return refuse(400,"bad-season","sid: a season");
        const int64_t sid=in.get("sid").integer();
        for(auto it=boards_.begin();it!=boards_.end();){
            auto m=it->second.find(me);if(m!=it->second.end()&&m->second.season==sid){it->second.erase(m);++gone;}
            if(it->second.empty())it=boards_.erase(it);else ++it;}
        Answer a;a.body=Value::object();a.changed=gone>0;return a;}
    // A player removed by the owner takes his scores with him.
    size_t dropPlayer(const std::string& id){
        size_t n=0;
        for(auto it=boards_.begin();it!=boards_.end();){n+=it->second.erase(id);if(it->second.empty())it=boards_.erase(it);else ++it;}
        return n;}
    // The boards with names, for the mod and the launcher (/coop/rankings): each board this player has a score on, or
    // every board with `all`; per board the first `top` players (only his own line unless `names`) and his own line.
    Value boards(const std::string& me,bool names,bool all,size_t top,const Counts& counts,const std::function<std::string(const std::string&)>& nameOf) const {
        Value list=Value::array();
        for(auto& b:boards_){
            if(!all&&!b.second.count(me))continue;
            auto order=ranked(b.first,counts);if(order.empty())continue;
            Value v=Value::object();v.set("mission",std::get<0>(b.first));v.set("difficulty",std::get<1>(b.first));
            v.set("category",b.second.begin()->second.category);v.set("players",int64_t(order.size()));
            Value lines=Value::array();
            for(size_t i=0;i<order.size();++i){const Record& r=*order[i];
                const bool own=r.player==me;
#ifndef MUTANT_RANKING_NAMES
                if(!names&&!own)continue;
#endif
                if(i>=top&&!own)continue;
                Value l=Value::object();l.set("place",int64_t(i+1));l.set("name",nameOf(r.player));l.set("score",r.score);l.set("own",own);
                const auto t=rank(i+1,order.size());l.set("percent",t.second);lines.push(l);}
            v.set("lines",lines);list.push(v);}
        return list;}
    size_t size() const {size_t n=0;for(auto& b:boards_)n+=b.second.size();return n;}
    bool empty() const {return boards_.empty();}
    // The world file's form: a list of records; `load` throws std::runtime_error and then changed nothing.
    Value save() const {
        Value list=Value::array();
        for(auto& b:boards_)for(auto& m:b.second){const Record& r=m.second;Value v=Value::object();
            v.set("player",r.player);v.set("mid",r.mission);v.set("d",r.difficulty);v.set("c",r.category);v.set("s",r.score);
            v.set("tc",r.tries);v.set("cc",r.clears);v.set("f",r.flags);v.set("sid",r.season);v.set("at",r.at);list.push(v);}
        return list;}
    void load(const Value& v,const std::function<bool(const std::string& player)>& known){
        std::map<Key,std::map<std::string,Record>> loaded;
        if(!v.isNull()){
            if(!v.isArray()||v.items().size()>RankingBoardsMax*64)throw std::runtime_error("world file: bad rankings");
            for(auto& e:v.items()){Record r;
                if(!read(e,r)||!known(e.get("player").string())||!e.get("at").isInt())throw std::runtime_error("world file: bad rankings");
                r.player=e.get("player").string();r.at=e.get("at").integer();
                if(!loaded[Key{r.mission,r.difficulty}].emplace(r.player,r).second)throw std::runtime_error("world file: bad rankings");}
            if(loaded.size()>RankingBoardsMax)throw std::runtime_error("world file: bad rankings");}
        boards_=std::move(loaded);}
private:
    using Key=std::tuple<int64_t,int>;   // order, difficulty
    std::map<Key,std::map<std::string,Record>> boards_;
    static Answer refuse(int status,const char* code,const char* why){Answer a;a.status=status;a.code=code;a.why=why;return a;}
    static bool byte(const Value& v){return v.isInt()&&v.integer()>=0&&v.integer()<=255;}
    static bool count(const Value& v){return v.isInt()&&v.integer()>=0&&v.integer()<=RankingCountMax;}
    // An OTGCRankingRecord as the game sends it (`r` and `dr` are the server's to say: checked, not kept).
    static bool read(const Value& item,Record& r){
        if(!item.isObject()||!item.get("mid").isInt()||item.get("mid").integer()<0||!item.get("s").isInt()||item.get("s").integer()<0||item.get("s").integer()>RankingScoreMax)return false;
        for(const char* k:{"tc","cc","f"})if(item.has(k)&&!count(item.get(k)))return false;
        for(const char* k:{"c","r","d","dr"})if(item.has(k)&&!byte(item.get(k)))return false;
        if(item.has("sid")&&!item.get("sid").isInt())return false;
        r.mission=item.get("mid").integer();r.score=item.get("s").integer();r.tries=item.get("tc").integer();r.clears=item.get("cc").integer();
        r.flags=item.get("f").integer();r.category=int(item.get("c").integer());r.difficulty=int(item.get("d").integer());
        r.season=item.has("sid")?item.get("sid").integer():RankingSeason;
        return true;}
    size_t boardsOf(const std::string& me) const {size_t n=0;for(auto& b:boards_)n+=b.second.count(me);return n;}
    // The board's players who count, best first: the higher score, then who reached it first.
    std::vector<const Record*> ranked(const Key& k,const Counts& counts) const {
        std::vector<const Record*> out;auto b=boards_.find(k);if(b==boards_.end())return out;
        for(auto& m:b->second)if(counts(m.first))out.push_back(&m.second);
        std::sort(out.begin(),out.end(),[](const Record* x,const Record* y){
#ifndef MUTANT_RANKING_ORDER
            if(x->score!=y->score)return x->score>y->score;
#else
            if(x->score!=y->score)return x->score<y->score;
#endif
            if(x->at!=y->at)return x->at<y->at;
            return x->player<y->player;});
        return out;}
    std::pair<int,int> placeOf(const Key& k,const std::string& me,const Counts& counts) const {
        auto order=ranked(k,counts);
        for(size_t i=0;i<order.size();++i)if(order[i]->player==me)return rank(i+1,order.size());
        return {RankUnranked,0};}
    static Value answer(const Record& r,std::pair<int,int> place){
        Value v=Value::object();v.set("mid",r.mission);v.set("sid",RankingSeason);v.set("s",r.score);v.set("tc",r.tries);v.set("cc",r.clears);
        v.set("f",r.flags);v.set("c",r.category);v.set("r",place.first);v.set("d",r.difficulty);v.set("dr",place.second);return v;}
    static Value records(const Value& rs,int64_t now){
        Value rw=Value::object();rw.set("ms",medals());
        Value out=Value::object();out.set("rs",rs);out.set("rw",rw);out.set("ut",now);return out;}
};
}
