#pragma once
// Wasted cargo through the server (README "Wasted cargo"): what a player's game reports as wasted cargo at a place
// (`putWastedBaggages`: a qpid, the game's id of a place such as a facility, and the cases left there) turns up in the
// other players' games when they ask for that place (`getWastedBaggages`), never in his own; a game that takes one
// says so (`deleteWastedBaggages`) and it is gone for everyone. The message shapes are the game's own reflected classes
// (../mod/game_offsets.md, "Wasted cargo"): OTGCWastesPutBody, OTGCWastesGetBody, OTGCWastesGetResponse,
// OTGCWastesDeleteBody. Game-free and pure: the World keeps the cases and applies the policy; this is what one case
// is, how a body is read, which cases a game is handed and how an answer looks.
#include "../common/json.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>
namespace world::wasted {
// One put holds at most MaxPerCall cases; one get asks for at most MaxQpids places and is answered with at most
// MaxAnswer cases; one delete names at most MaxDeletes. The server keeps at most MaxPerArea cases at one place,
// MaxPerPlayerArea of one player there, MaxPerPlayer of one player in all and MaxWasted in the world (each the oldest
// first out), each at most KeepSeconds. Places are the game's integers as it sends them (their unit is unknown;
// nothing here compares them).
constexpr size_t MaxPerCall=64,MaxQpids=64,MaxAnswer=200,MaxDeletes=64,MaxPerArea=200,MaxPerPlayerArea=50,MaxPerPlayer=500,MaxWasted=20000,MaxTextBytes=64;
constexpr int64_t KeepSeconds=7*24*3600,MaxCoordinate=2000000000,MaxQpid=2147483647;
// One wasted case as the server keeps it: its id (the game's `bid`), its owner (`uid`), the place (`qid`), the game's
// item hash (`h`), its `b` (the game's Broken field, kept as sent) and position; `put`: when (seconds); `stamp`: the
// World's counter at the put.
struct Bag { std::string id,creator;int64_t qid=0,hash=0,broken=0,x=0,y=0,z=0,put=0;uint64_t stamp=0; };
namespace detail {
inline bool whole(const json::Value& v,int64_t least,int64_t most){return v.isInt()&&v.integer()>=least&&v.integer()<=most;}
inline bool text(const json::Value& v){return v.isString()&&!v.string().empty()&&v.string().size()<=MaxTextBytes;}
}
// OTGCWastedBaggageData: `h` item hash (int32), `b` Broken (int32), `x`, `y`, `z` (int32). Fills the case's own parts.
inline bool readCase(const json::Value& in,Bag& b){
    using detail::whole;
    if(!in.isObject()||!whole(in.get("h"),-2147483648ll,4294967295ll))return false;
    b.hash=in.get("h").integer();
    if(in.has("b")&&!whole(in.get("b"),-2147483648ll,2147483647ll))return false;
    b.broken=in.get("b").integer();
    for(auto [k,field]:{std::pair<const char*,int64_t*>{"x",&b.x},{"y",&b.y},{"z",&b.z}}){
        if(!whole(in.get(k),-MaxCoordinate,MaxCoordinate))return false;
        *field=in.get(k).integer();}
    return true;
}
// OTGCWastesPutBody: `qid` the place, `wbs` the cases. Returns "" and fills `out` (qid and the case parts), or why not.
inline std::string readPut(const json::Value& in,std::vector<Bag>& out){
#ifndef MUTANT_WASTED_PARSE
    if(!in.isObject()||!detail::whole(in.get("qid"),0,MaxQpid))return "qid is a place";
    const json::Value& list=in.get("wbs");
    if(!list.isArray()||list.items().size()>MaxPerCall)return "wbs: at most 64 cases";
#else
    const json::Value& list=in.get("wbs");
#endif
    out.clear();
    for(auto& x:list.items()){Bag b;b.qid=in.get("qid").integer();if(!readCase(x,b)){out.clear();return "a case is an item hash and a place";}out.push_back(b);}
    return "";
}
// OTGCWastesGetBody: `qpids`, each OTGCWastesQpidData `id` (the place) and `lgd` (LastLoginDate). Returns "" and fills
// `asks` (place -> lgd, the smallest when a place is named twice), or why not.
inline std::string readGet(const json::Value& in,std::map<int64_t,int64_t>& asks){
    if(!in.isObject())return "the body is an object";
    const json::Value& q=in.get("qpids");
    if(!q.isArray()||q.items().size()>MaxQpids)return "qpids: at most 64 places";
    for(auto& x:q.items()){
        if(!x.isObject()||!detail::whole(x.get("id"),0,MaxQpid)||(x.has("lgd")&&!detail::whole(x.get("lgd"),INT64_MIN,INT64_MAX)))return "a place is an id and a date";
        const int64_t id=x.get("id").integer(),lgd=x.get("lgd").integer();
        auto it=asks.find(id);if(it==asks.end())asks[id]=lgd;else it->second=std::min(it->second,lgd);}
    return "";
}
// OTGCWastesDeleteBody: `reqs`, each OTGCWastedDeleteRequest `uid` (the owner) and `bid` (the case).
inline std::string readDelete(const json::Value& in,std::vector<std::pair<std::string,std::string>>& out){
    if(!in.isObject())return "the body is an object";
    const json::Value& r=in.get("reqs");
    if(!r.isArray()||r.items().size()>MaxDeletes)return "reqs: at most 64";
    for(auto& x:r.items()){if(!x.isObject()||!detail::text(x.get("uid"))||!detail::text(x.get("bid")))return "a request is an owner and a case";out.emplace_back(x.get("uid").string(),x.get("bid").string());}
    return "";
}
// The game's `lgd` as seconds: 0 or less is never (everything); a value past 1e11 is taken as milliseconds. The server
// answers `ud` in seconds, so a game that sends back the `ud` it was given asks for what came since.
inline int64_t sinceSeconds(int64_t lgd){return lgd<=0?0:lgd>100000000000ll?lgd/1000:lgd;}
// Which cases a game is handed: another player's (`candidates`: those the policy shares, chosen by the World), at one
// of the asked places, put at or after that place's `lgd`, not expired; the newest first, at most MaxAnswer.
inline std::vector<const Bag*> pick(const std::string& asker,const std::map<int64_t,int64_t>& asks,const std::vector<const Bag*>& candidates,int64_t now){
    std::vector<const Bag*> out;
    for(auto* b:candidates){
#ifndef MUTANT_WASTED_OWN
        if(b->creator==asker)continue;                  // his game has its own
#endif
#ifndef MUTANT_WASTED_AREA
        auto it=asks.find(b->qid);if(it==asks.end())continue;
#else
        auto it=asks.find(b->qid);if(it==asks.end())it=asks.begin();if(it==asks.end())continue;
#endif
#ifndef MUTANT_WASTED_SINCE
        if(b->put<sinceSeconds(it->second))continue;   // already handed at an earlier ask
#endif
#ifndef MUTANT_WASTED_FOREVER
        if(now-b->put>KeepSeconds)continue;
#else
        (void)now;
#endif
        out.push_back(b);}
    std::sort(out.begin(),out.end(),[](const Bag* a,const Bag* b){return a->stamp!=b->stamp?a->stamp>b->stamp:a->id<b->id;});
    if(out.size()>MaxAnswer)out.resize(MaxAnswer);
    return out;
}
// One case as the game reads it (OTGCGetWastesBaggage): `qid`, `uid`, `bid` and `wb` (OTGCWastedBaggageData).
inline json::Value response(const Bag& b){
    json::Value wb=json::Value::object();wb.set("h",b.hash);wb.set("b",b.broken);wb.set("x",b.x);wb.set("y",b.y);wb.set("z",b.z);
    json::Value v=json::Value::object();v.set("qid",b.qid);v.set("uid",b.creator);v.set("bid",b.id);v.set("wb",wb);
    return v;
}
// Which cases to drop so that one more of `creator` at `qid` fits the caps (the oldest of the cap that is full first).
inline std::vector<std::string> evict(const std::map<std::string,Bag>& all,const std::string& creator,int64_t qid){
    std::vector<const Bag*> area,mineHere,mine,every;
    for(auto& k:all){const Bag& b=k.second;every.push_back(&b);
        if(b.qid==qid)area.push_back(&b);
        if(b.creator==creator){mine.push_back(&b);if(b.qid==qid)mineHere.push_back(&b);}}
    auto older=[](const Bag* a,const Bag* b){return a->stamp<b->stamp;};
    std::vector<std::string> out;
    auto trim=[&](std::vector<const Bag*>& v,size_t most){
        auto gone=[&](const Bag* b){return std::find(out.begin(),out.end(),b->id)!=out.end();};
        std::sort(v.begin(),v.end(),older);size_t keep=0;for(auto* b:v)if(!gone(b))++keep;
        for(auto* b:v){if(keep<most)break;if(gone(b))continue;out.push_back(b->id);--keep;}};
#ifndef MUTANT_WASTED_UNLIMITED
    trim(mineHere,MaxPerPlayerArea);trim(mine,MaxPerPlayer);trim(area,MaxPerArea);trim(every,MaxWasted);
#else
    (void)trim;
#endif
    return out;
}
}
