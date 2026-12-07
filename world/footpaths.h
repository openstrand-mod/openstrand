#pragma once
// Footpaths walked together (README "Footpaths walked together"). The game records the path its porter walks between
// two of the game's own locations (delivery terminals and other places of the game, construction records whose owner
// byte is 0), uploads it as a "road" (createRoad: the two locations, their areas, the length, the largest height
// difference, the areas passed and the path itself as base64 ending in a 16-byte keyed digest the server cannot make),
// asks for other porters' roads near where it is (findQpidObjects with `ro`) and fetches each one it takes
// (getRoadData). Static research: ../mod/game_offsets.md, "Footpaths: the roads porters walk".
//
// Pure logic for the server: the shape of an upload and of an ask, which stored roads an ask is answered with (the most
// walked routes first, each player's walk fading with age), the bounds of the store, and a road's stored form. The
// World (footpaths_world.h) holds them under its lock, applies the policy (`footpaths`, `footpath_days`) and answers.
#include "../common/json.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
namespace world::footpaths {
// Bounds. A road's data: the game's paths are a few kilobytes; at most this many base64 characters. At most MaxVia areas
// passed. A player keeps at most MaxPerRoute walks of one route (the newest) and MaxPerPlayer roads; the world MaxTotal
// (the oldest go first). An answer holds at most MaxAnswer roads (the game asks for at most 10), at most PerRouteServed
// of one route (two walks of a busy route, not ten).
constexpr size_t MaxDataChars=256*1024,MinDataChars=24,MaxVia=64,MaxPerRoute=3,MaxPerPlayer=500,MaxTotal=20000,MaxAnswer=10,PerRouteServed=2;
constexpr int64_t DaySeconds=86400,MaxDays=365,DefaultHalfLifeDays=15,IdChars=23;
struct Road {
    std::string id,creator,data;   // data: as the game sent it (base64), handed back unchanged
    int64_t sid=0,eid=0,aid=0,ver=0,len=0,hdif=0,sq=0,eq=0;
    std::vector<int64_t> vq;
    int64_t made=0,likes=0;        // when it was walked (uploaded), server seconds
    uint64_t stamp=0;              // the World's change stamp (what the mod's read compares; not saved)
};
// A route is the unordered pair of its two locations: a walk from A to B and one from B to A are the same route.
inline std::pair<int64_t,int64_t> route(const Road& r){return {std::min(r.sid,r.eid),std::max(r.sid,r.eid)};}
inline bool base64Text(const std::string& s){
    if(s.size()<MinDataChars||s.size()>MaxDataChars||s.size()%4)return false;
    size_t pad=0;
    for(size_t i=0;i<s.size();++i){
        const char c=s[i];
        if(c=='='){if(i+2<s.size())return false;++pad;continue;}
        if(pad||!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='+'||c=='/'))return false;}
    return pad<=2;
}
inline bool int32Value(const json::Value& v){return v.isInt()&&v.integer()>=INT32_MIN&&v.integer()<=INT32_MAX;}
inline bool uint32Value(const json::Value& v){return v.isInt()&&v.integer()>=0&&v.integer()<=int64_t(UINT32_MAX);}
// An upload (createRoad's body, OTGCCreateRoadBody). Returns "" and fills `out` (not its id, creator or times), or why
// it is refused. Both locations are the game's own construction records: positive ids.
inline std::string parse(const json::Value& in,Road& out){
    Road r;
    if(!int32Value(in.get("sid"))||!int32Value(in.get("eid"))||in.get("sid").integer()<1||in.get("eid").integer()<1)return "sid and eid are the two locations (positive ids)";
    for(const char* k:{"aid","ver","len","hdif"})if(in.has(k)&&!uint32Value(in.get(k)))return std::string(k)+" is a number 0..2^32-1";
    for(const char* k:{"sq","eq"})if(in.has(k)&&!int32Value(in.get(k)))return std::string(k)+" is an area number";
    const json::Value& via=in.get("vq");
    if(in.has("vq")&&(via.kind()!=json::Value::Array||via.items().size()>MaxVia))return "vq is a list of at most 64 areas";
    for(auto& q:via.items())if(!int32Value(q))return "vq is a list of area numbers";
#ifndef MUTANT_FOOTPATH_DATA
    if(!in.get("data").isString()||!base64Text(in.get("data").string()))return "data is the path in base64 (24 to 262144 characters)";
#else
    if(!in.get("data").isString())return "data missing";
#endif
    r.sid=in.get("sid").integer();r.eid=in.get("eid").integer();r.aid=in.get("aid").integer();r.ver=in.get("ver").integer();
    r.len=in.get("len").integer();r.hdif=in.get("hdif").integer();r.sq=in.get("sq").integer();r.eq=in.get("eq").integer();
    for(auto& q:via.items())r.vq.push_back(q.integer());
    r.data=in.get("data").string();
    out=std::move(r);return "";
}
// What a findQpidObjects body asks of roads (`ro`, OTGCFindQpidObjectsRoad): the porter's area `q`, the location the
// roads must end at (`rlid`, -1: none), one to put first (`plid`), the data version (`ver`), how many (`ct`) and the
// areas at the far ends (`qe`). Returns false when the body asks for no roads.
struct Ask { int64_t q=-1,rlid=-1,plid=-1,ver=0,ct=0; std::vector<int64_t> qe; };
inline bool parseAsk(const json::Value& body,Ask& out){
    const json::Value& ro=body.get("ro");
    if(ro.kind()!=json::Value::Object)return false;
    Ask a;a.q=body.get("q").integer(-1);a.rlid=ro.get("rlid").integer(-1);a.plid=ro.get("plid").integer(-1);a.ver=ro.get("ver").integer();
    a.ct=std::clamp<int64_t>(ro.get("ct").integer(int64_t(MaxAnswer)),0,int64_t(MaxAnswer));
    for(auto& q:ro.get("qe").items()){if(a.qe.size()>=MaxVia)break;if(q.isInt())a.qe.push_back(q.integer());}
    out=std::move(a);return true;
}
// Does this road answer the ask: one of its ends is the asked location, or it starts or ends in the asked area or one of
// the far-end areas. (The game then checks for itself that both ends are its own locations and its areas take roads.)
inline bool touches(const Road& r,const Ask& a){
    if(a.ver>0&&r.ver!=a.ver)return false;
    if(a.rlid>0&&(r.sid==a.rlid||r.eid==a.rlid))return true;
    auto inArea=[&](int64_t q){if(q<0)return false;if(q==a.q)return true;for(auto e:a.qe)if(e==q)return true;return false;};
    return inArea(r.sq)||inArea(r.eq);
}
// A walk fades: past `days` days (0: never) it is no longer handed out and is dropped.
inline bool fresh(const Road& r,int64_t now,int64_t days){
#ifndef MUTANT_FOOTPATH_FADE
    return days<=0||now-r.made<=days*DaySeconds;
#else
    (void)r;(void)now;(void)days;return true;
#endif
}
// How much one walk counts now: halved every half of its life (a fixed half-life when walks never fade).
inline double weight(const Road& r,int64_t now,int64_t days){
    const double half=double(days>0?days:DefaultHalfLifeDays*2)*DaySeconds/2;
    return std::exp2(-double(std::max<int64_t>(0,now-r.made))/half);
}
// Which of the candidates (roads the asker may be handed, not his own, fresh, touching the ask) he is handed, best
// first: a road ending at the prioritized location first; then the most walked routes (by how many different porters
// walked them, each walk weighted by its age); then the newer walk. At most PerRouteServed of one route and at most `ct`
// (MaxAnswer) in all.
inline std::vector<const Road*> choose(const std::vector<const Road*>& candidates,const Ask& a,int64_t now,int64_t days){
    std::map<std::pair<int64_t,int64_t>,std::map<std::string,double>> walkers;   // route -> porter -> his best walk's weight
    for(auto* r:candidates){double& w=walkers[route(*r)][r->creator];w=std::max(w,weight(*r,now,days));}
    auto score=[&](const Road* r){double s=0;for(auto& p:walkers[route(*r)])s+=p.second;return s;};
    struct Ranked { const Road* road;bool first;double score; };
    std::vector<Ranked> ranked;
    for(auto* r:candidates)ranked.push_back({r,a.plid>0&&(r->sid==a.plid||r->eid==a.plid),score(r)});
    std::sort(ranked.begin(),ranked.end(),[&](const Ranked& x,const Ranked& y){
        if(x.first!=y.first)return x.first;
#ifndef MUTANT_FOOTPATH_RANK
        if(x.score!=y.score)return x.score>y.score;
#endif
        if(x.road->made!=y.road->made)return x.road->made>y.road->made;
        return x.road->id<y.road->id;});
    std::vector<const Road*> out;std::map<std::pair<int64_t,int64_t>,size_t> perRoute;
#ifndef MUTANT_FOOTPATH_COUNT
    const size_t most=size_t(std::min<int64_t>(a.ct,int64_t(MaxAnswer)));
#else
    const size_t most=candidates.size();
#endif
    for(auto& k:ranked){
        if(out.size()>=most)break;
        if(++perRoute[route(*k.road)]>PerRouteServed)continue;
        out.push_back(k.road);}
    return out;
}
// The game's OTGCRoadResponse for a road (the answer to createRoad, and each road of a findQpidObjects answer's `ro`).
// `url` stays empty: the game then fetches the data with getRoadData. `uid`, the upload id, is the road's id.
inline json::Value response(const Road& r){
    json::Value v=json::Value::object();
    v.set("id",r.id);v.set("sid",r.sid);v.set("eid",r.eid);v.set("aid",r.aid);v.set("ver",r.ver);v.set("uid",r.id);v.set("url","");
    v.set("cr",r.creator);v.set("lp",r.likes);v.set("sq",r.sq);v.set("eq",r.eq);
    return v;
}
// Which stored roads go when `adding` is stored: the builder's oldest walks of the same route past MaxPerRoute, his
// oldest roads past MaxPerPlayer, and the world's oldest past MaxTotal.
inline std::vector<std::string> overflow(const std::map<std::string,Road>& roads,const Road& adding){
    std::vector<const Road*> sameRoute,his,all;
    for(auto& k:roads){
        const Road& r=k.second;all.push_back(&r);
        if(r.creator!=adding.creator)continue;
        his.push_back(&r);if(route(r)==route(adding)&&r.ver==adding.ver)sameRoute.push_back(&r);}
    auto oldest=[](std::vector<const Road*>& v){std::sort(v.begin(),v.end(),[](const Road* x,const Road* y){return x->made!=y->made?x->made<y->made:x->id<y->id;});};
    std::set<std::string> gone;
    auto trim=[&](std::vector<const Road*> v,size_t keep){
        oldest(v);size_t left=0;for(auto* r:v)if(!gone.count(r->id))++left;
        for(auto* r:v){if(left<=keep)break;if(gone.insert(r->id).second)--left;}};
#ifndef MUTANT_FOOTPATH_ROUTE_CAP
    trim(sameRoute,MaxPerRoute-1);
#endif
    trim(his,MaxPerPlayer-1);
    trim(all,MaxTotal-1);
    return {gone.begin(),gone.end()};
}
// The world file's form of a road, and back (false: not a road).
inline json::Value save(const Road& r){
    json::Value v=response(r);v.erase("uid");v.erase("url");v.erase("cr");v.erase("lp");
    v.set("creator",r.creator);v.set("likes",r.likes);v.set("len",r.len);v.set("hdif",r.hdif);v.set("made",r.made);
    json::Value via=json::Value::array();for(auto q:r.vq)via.push(q);v.set("vq",via);v.set("data",r.data);
    return v;
}
inline bool idText(const std::string& id){
    if(id.size()!=size_t(IdChars)||id[0]!='o')return false;
    for(char c:id)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')))return false;
    return true;
}
inline bool load(const json::Value& v,Road& out){
    Road r;
    if(!parse(v,r).empty()||!v.get("id").isString()||!idText(v.get("id").string())||!v.get("creator").isString()||v.get("creator").string().empty()
       ||!v.get("made").isInt()||!v.get("likes").isInt()||v.get("likes").integer()<0)return false;
    r.id=v.get("id").string();r.creator=v.get("creator").string();r.made=v.get("made").integer();r.likes=v.get("likes").integer();
    out=std::move(r);return true;
}
}
