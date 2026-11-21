#pragma once
// Lost cargo through the server (README "Lost cargo"): cargo a player lost (left in the world, swept away, dropped when
// he died) is sent by his game as missions (`addMissions`), and turns up in the other players' worlds as lost cargo they
// can deliver (`findMissions`, `setMissionProgress`); the owner learns of the delivery (`getOrderedMissions`, a like in
// his like history, and the mod's notice). The message shapes are the game's own (../mod/game_offsets.md, "Lost cargo
// (missions)"). Game-free and pure: the World keeps the missions and applies the policy; this is what one mission is,
// how a body is read, which missions a game is handed, who may change one, and when a mission is a crate already shared
// as cargo set down for the others (`cargo`, world.h cargoSay), so that one crate never arrives twice.
#include "json.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace world::lost {
// The game's names (reflected enums, values in this order): EDSMissionType, EDSOnlineMissionType, and EDSMissionState
// (a bit each: Invalid 0, Available 1, Ready 2, Progress 4, ...).
inline const std::vector<std::string>& missionTypes(){static const std::vector<std::string> v{"Delivery","Collect","LostObject","Supply","Special","Free"};return v;}
inline const std::vector<std::string>& onlineTypes(){static const std::vector<std::string> v{"Unknown_Online_Type","Online_Supply","Private","Dynamic","Static","Shared_Last_Stranding"};return v;}
inline const std::vector<std::string>& states(){static const std::vector<std::string> v{"Invalid","Available","Ready","Progress","Failed","Success","Cancel","NotAvailable","Returned","Used","Missing","Consign","CompleteAutomation"};return v;}
inline bool named(const std::vector<std::string>& names,const std::string& s){return std::find(names.begin(),names.end(),s)!=names.end();}
// One call: at most MaxPerCall missions, each at most MaxBaggages cases; a player keeps at most MaxPerPlayer missions
// (the game itself keeps at most 10 Dynamic, 120 Private, 50 Static, 10 Online_Supply, 15 Shared_Last_Stranding), the
// world MaxMissions. A mission nobody delivered goes after KeepSeconds; one delivered or ended stays EndedSeconds for its
// owner's game to hear of it. One answer of findMissions holds at most MaxFound. Delivering another player's lost cargo
// gives him LikesPerDelivery likes. Baggage places are centimetres (the game multiplies metres by 100); a case matches a
// crate set down for the others within MatchMetres.
constexpr size_t MaxPerCall=64,MaxBaggages=64,MaxAmmo=16,MaxPerPlayer=256,MaxMissions=20000,MaxFound=200,MaxQids=256,MaxTargets=256,MaxTextBytes=64;
constexpr int64_t KeepSeconds=14*24*3600,EndedSeconds=7*24*3600,LikesPerDelivery=10,MaxCoordinate=1000000000;
constexpr double MatchMetres=3;
// One mission as the server keeps it. Ids and times are the server's: `registered` and `expires` in seconds (the game
// reads `rt` and `et` in milliseconds). The optional parts are kept as the game sent them, with only the keys the game
// has (null when absent). `asCargo`: its cases are crates already shared as cargo set down (never handed as lost cargo).
// `stamp`: when its state last changed (the World's counter); `deliveredBy`, `delivered`: who delivered it, when.
struct Mission {
    std::string id,creator,worker,mt,omt,state="Available";
    int64_t mid=0,qid=-1,aid=0,sid=-1,eid=-1,did=-1,registered=0,expires=0,delivered=0;
    json::Value dsi,dei,ddi,an,si,csi,b=json::Value::array();
    bool asCargo=false;uint64_t stamp=0;std::string deliveredBy;
};
inline bool lostKind(const Mission& m){return m.mt=="LostObject";}
namespace detail {
inline bool whole(const json::Value& v,int64_t least,int64_t most){return v.isInt()&&v.integer()>=least&&v.integer()<=most;}
inline bool text(const json::Value& v){return v.isString()&&v.string().size()<=MaxTextBytes;}
// A place the game sends as integers (`x`, `y`, `z`); each must be there.
inline bool place(const json::Value& in,json::Value& out){
    for(const char* k:{"x","y","z"}){if(!whole(in.get(k),-MaxCoordinate,MaxCoordinate))return false;out.set(k,in.get(k));}
    return true;}
// OTGCMissionDynamicLocationInfo: `id`, `x`, `y`, `z`.
inline bool location(const json::Value& in,json::Value& out){
    if(in.isNull()){out=json::Value();return true;}
    if(!in.isObject())return false;
    out=json::Value::object();if(in.has("id")){if(!text(in.get("id")))return false;out.set("id",in.get("id"));}
    return place(in,out);}
// OTGCMissionBaggage: `nm` the item's name hash, `ui` the order's unit, the place, `a` the amount, `am` ammunition, `ret`.
inline bool baggage(const json::Value& in,json::Value& out){
    if(!in.isObject()||!in.get("nm").isInt()||std::llabs(in.get("nm").integer())>0xffffffffll)return false;
    out=json::Value::object();out.set("nm",in.get("nm"));
    if(in.has("ui")){if(!whole(in.get("ui"),-1,65535))return false;out.set("ui",in.get("ui"));}else out.set("ui",0);
    if(!place(in,out))return false;
    const json::Value& a=in.get("a");
    if(a.isInt()||a.kind()==json::Value::Real){if(!std::isfinite(a.real())||std::fabs(a.real())>1e9)return false;out.set("a",a.real());}
    else if(!a.isNull())return false;
    if(in.has("am")){const json::Value& am=in.get("am");if(!am.isArray()||am.items().size()>MaxAmmo)return false;
        json::Value list=json::Value::array();
        for(auto& x:am.items()){if(!x.isObject()||!text(x.get("aid"))||!whole(x.get("cc"),-32768,32767)||!whole(x.get("c"),-32768,32767))return false;
            json::Value one=json::Value::object();one.set("aid",x.get("aid"));one.set("cc",x.get("cc"));one.set("c",x.get("c"));list.push(one);}
        out.set("am",list);}
    const json::Value& ret=in.get("ret");
    if(ret.isInt()){if(!whole(ret,0,1))return false;out.set("ret",ret.integer());}
    else if(ret.kind()==json::Value::Bool)out.set("ret",ret.boolean()?1:0);
    else if(!ret.isNull())return false;
    return true;}
inline bool baggages(const json::Value& in,json::Value& out){
    if(in.isNull()){out=json::Value::array();return true;}
    if(!in.isArray()||in.items().size()>MaxBaggages)return false;
    out=json::Value::array();for(auto& x:in.items()){json::Value one;if(!baggage(x,one))return false;out.push(one);}
    return true;}
// The other parts, with only the keys the game has for them: OTGCMissionAnnihilation `r` and the place; the supply info
// has no keys on the wire (kept as {}); OTGCMissionCatapultShellInfo `lid`, `oid` and the place.
inline bool part(const json::Value& in,const char* kind,json::Value& out){
    if(in.isNull()){out=json::Value();return true;}
    if(!in.isObject())return false;
    out=json::Value::object();const std::string k=kind;
    if(k=="an"){if(!whole(in.get("r"),0,MaxCoordinate))return false;out.set("r",in.get("r"));return place(in,out);}
    if(k=="csi"){if(!whole(in.get("lid"),-2147483648ll,2147483647ll)||(in.has("oid")&&!text(in.get("oid"))))return false;
        out.set("lid",in.get("lid"));if(in.has("oid"))out.set("oid",in.get("oid"));return place(in,out);}
    return true;}   // si
}
// One entry of addMissions (OTGCAddMissionOrderBody: `mid`, `qid`, `mt`, `omt`, `aid`, `sid`, `dsi`, `eid`, `dei`, `b`,
// `an`, `si`, `csi`). Returns "" and fills the mission's own parts (not its id, owner or times), or why it is refused.
inline std::string read(const json::Value& in,Mission& m){
    using detail::whole;
    if(!in.isObject())return "a mission is an object";
    if(!in.get("mt").isString()||!named(missionTypes(),in.get("mt").string()))return "mt is the name of a mission type";
    m.mt=in.get("mt").string();
    // The game sends `omt` only while its online manager says so; none is "".
    if(in.has("omt")&&!(in.get("omt").isString()&&(in.get("omt").string().empty()||named(onlineTypes(),in.get("omt").string()))))return "omt is the name of an online mission type";
    m.omt=in.get("omt").string();
    if(in.has("mid")&&!whole(in.get("mid"),0,INT64_MAX))return "mid is a mission's static id";
    m.mid=in.get("mid").integer();
    for(auto [key,field]:{std::pair<const char*,int64_t*>{"qid",&m.qid},{"sid",&m.sid},{"eid",&m.eid}}){
        if(!in.has(key)){*field=-1;continue;}
        if(!whole(in.get(key),-1,2147483647))return std::string(key)+" is a location id";
        *field=in.get(key).integer();}
    if(in.has("aid")&&!whole(in.get("aid"),0,65535))return "aid is an area";
    m.aid=in.get("aid").integer();
    if(!detail::location(in.get("dsi"),m.dsi)||!detail::location(in.get("dei"),m.dei))return "dsi and dei are places";
    if(!detail::baggages(in.get("b"),m.b))return "b is at most 64 cases, each a name hash and a place";
    if(!detail::part(in.get("an"),"an",m.an)||!detail::part(in.get("si"),"si",m.si)||!detail::part(in.get("csi"),"csi",m.csi))return "an, si and csi are objects of the game's shape";
    return "";
}
// The mission as the game reads it (OTGCMission). Times in milliseconds; the parts it has.
inline json::Value response(const Mission& m){
    json::Value v=json::Value::object();
    v.set("id",m.id);v.set("mid",m.mid);v.set("qid",m.qid);v.set("mt",m.mt);v.set("omt",m.omt);v.set("aid",m.aid);
    v.set("sid",m.sid);
    if(!m.dsi.isNull())v.set("dsi",m.dsi);
    v.set("eid",m.eid);
    if(!m.dei.isNull())v.set("dei",m.dei);
    v.set("rt",m.registered*1000);v.set("et",m.expires*1000);v.set("cr",m.creator);v.set("wkr",m.worker);v.set("pr",m.state);
    v.set("did",m.did);
    if(!m.ddi.isNull())v.set("ddi",m.ddi);
    v.set("b",m.b);
    for(auto [key,part]:{std::pair<const char*,const json::Value*>{"an",&m.an},{"si",&m.si},{"csi",&m.csi}})if(!part->isNull())v.set(key,*part);
    v.set("rels",json::Value::array());
    return v;
}
// What a game asks with findMissions (OTGCFindMissionsBody): its pots (`qids`) or else its area (`areaId`), how many
// (`limit`), the players it prefers (`targetIds`, its strand contracts) and how strongly (`targetRate`, percent), and per
// pot at most `lpb` cases, `mlpp` order missions (Dynamic, Static) and `plpp` others (Private and the rest). 0 is no cap.
// `contracts` is not the game's: the asker's strand contracts as the server keeps them (README "Strand contracts").
struct Ask { std::vector<int64_t> qids;int64_t area=-1,limit=0,targetRate=0,lpb=0,mlpp=0,plpp=0;std::set<std::string> targets,contracts; };
inline std::string readAsk(const json::Value& in,Ask& a){
    using detail::whole;
    if(!in.isObject())return "the body is an object";
    const json::Value& q=in.get("qids");
    if(!q.isNull()){if(!q.isArray()||q.items().size()>MaxQids)return "qids: at most 256 pots";
        for(auto& x:q.items()){if(!whole(x,-1,2147483647))return "a pot is a location id";a.qids.push_back(x.integer());}}
    if(in.has("areaId")){if(!whole(in.get("areaId"),0,4294967295ll))return "areaId is an area";a.area=in.get("areaId").integer();}
    for(auto [key,field]:{std::pair<const char*,int64_t*>{"limit",&a.limit},{"targetRate",&a.targetRate},{"lpb",&a.lpb},{"mlpp",&a.mlpp},{"plpp",&a.plpp}}){
        if(!in.has(key))continue;
        if(!whole(in.get(key),0,4294967295ll))return std::string(key)+" is a count";
        *field=in.get(key).integer();}
    const json::Value& t=in.get("targetIds");
    if(!t.isNull()){if(!t.isArray()||t.items().size()>MaxTargets)return "targetIds: at most 256 players";
        for(auto& x:t.items()){if(!detail::text(x))return "a target is a player id";a.targets.insert(x.string());}}
    return "";
}
inline bool orderMission(const Mission& m){return m.omt=="Dynamic"||m.omt=="Static";}
// Which missions a game is handed: another player's lost cargo (`candidates`: those the policy shares, chosen by the
// World), still there for anyone to take (Available, nobody working on it), not a crate already shared as cargo, in one
// of the asked pots (in the asked area when it names no pot). The server's record of his strand contracts first, then
// the game's own targets when it gives a rate, then the newest; the caps per pot and in all applied in that order. The same answer for the same missions every time.
inline std::vector<const Mission*> pick(const std::string& asker,const Ask& a,const std::vector<const Mission*>& candidates,int64_t now){
    std::vector<const Mission*> fit;
    std::set<int64_t> pots(a.qids.begin(),a.qids.end());
    for(auto* m:candidates){
#ifndef MUTANT_LOST_OWN
        if(m->creator==asker)continue;            // his game has its own lost cargo
#endif
#ifndef MUTANT_LOST_KIND
        if(!lostKind(*m))continue;                // other missions are their owner's
#endif
#ifndef MUTANT_LOST_TAKEN
        if(m->state!="Available"||!m->worker.empty())continue;
#endif
#ifndef MUTANT_LOST_AS_CARGO
        if(m->asCargo)continue;
#endif
#ifndef MUTANT_LOST_EXPIRED
        if(m->expires<=now)continue;
#else
        (void)now;
#endif
#ifndef MUTANT_LOST_POTS
        if(!pots.empty()?!pots.count(m->qid):(a.area<0||m->aid!=a.area))continue;
#endif
        fit.push_back(m);}
    const bool prefer=a.targetRate>0&&!a.targets.empty();
    std::sort(fit.begin(),fit.end(),[&](const Mission* x,const Mission* y){
        const bool cx=a.contracts.count(x->creator)>0,cy=a.contracts.count(y->creator)>0;
        if(cx!=cy)return cx;
        const bool tx=prefer&&a.targets.count(x->creator),ty=prefer&&a.targets.count(y->creator);
        if(tx!=ty)return tx;
#ifndef MUTANT_LOST_ORDER
        if(x->registered!=y->registered)return x->registered>y->registered;
#endif
        return x->id<y->id;});
    const size_t cap=std::min<size_t>(MaxFound,a.limit>0?size_t(a.limit):MaxFound);
    std::map<int64_t,int64_t> orders,others,cases;std::vector<const Mission*> out;
    for(auto* m:fit){
        if(out.size()>=cap)break;
        int64_t& n=orderMission(*m)?orders[m->qid]:others[m->qid];const int64_t perPot=orderMission(*m)?a.mlpp:a.plpp;
        const int64_t bags=int64_t(m->b.items().size());
#ifndef MUTANT_LOST_POT_CAPS
        if(perPot>0&&n>=perPot)continue;
        if(a.lpb>0&&cases[m->qid]+bags>a.lpb)continue;
#endif
        ++n;cases[m->qid]+=bags;out.push_back(m);}
    return out;
}
// A change of state (setMissionProgress `pr`) by `asker`. Its owner may set any state of his own (he found it again,
// delivered it himself, gave it up). Another player only of lost cargo: one that is there for anyone (Available) he
// takes (Progress) or delivers at once (Success), and becomes its porter; its porter sets any state, and Available puts
// it back for anyone. Anyone else is refused: 409 when someone else is its porter (he was first), 403 otherwise.
// Returns 200 and changes `m`, or the status and `why` and leaves it.
inline int progress(Mission& m,const std::string& asker,const std::string& state,std::string& why){
    if(!named(states(),state)||state=="Invalid"){why="pr is the name of a mission state";return 400;}
    if(asker==m.creator){m.state=state;if(state=="Available")m.worker.clear();return 200;}
#ifndef MUTANT_LOST_OTHERS_KIND
    if(!lostKind(m)){why="only its owner changes this mission";return 403;}
#endif
    if(m.worker!=asker){
#ifndef MUTANT_LOST_FIRST
        if(!m.worker.empty()||m.state!="Available"){why="someone else is delivering it, or it is not there any more";return 409;}
#endif
        if(state!="Progress"&&state!="Success"){why="it is there to take (Progress) or deliver (Success)";return 409;}
        m.worker=asker;}
    m.state=state;
    if(state=="Available")m.worker.clear();
    return 200;
}
// A crate set down for the others (world.h cargoSay): its owner, the item hash, where (metres, game axes).
struct Crate { std::string creator;uint64_t hash=0;double x=0,y=0,z=0; };
// Is this mission crates already shared as cargo set down: every case one of its owner's crates, the same item and
// within MatchMetres, each crate once. Such a crate is handed through `cargo` already; as lost cargo it would be there
// twice. (Cargo set down shares an ordinary crate by its item hash, which is the case's `nm` for cargo without an order.)
inline bool sharedAsCargo(const Mission& m,const std::vector<Crate>& crates){
    if(m.b.items().empty())return false;
    std::vector<bool> used(crates.size(),false);
    for(auto& c:m.b.items()){
        const double x=double(c.get("x").integer())/100,y=double(c.get("y").integer())/100,z=double(c.get("z").integer())/100;
        const uint32_t nm=uint32_t(c.get("nm").integer());bool found=false;
        for(size_t i=0;i<crates.size()&&!found;++i){
            const Crate& k=crates[i];
            if(used[i]||k.creator!=m.creator||uint32_t(k.hash)!=nm)continue;
#ifndef MUTANT_LOST_CARGO_ANYWHERE
            const double dx=k.x-x,dy=k.y-y,dz=k.z-z;if(dx*dx+dy*dy+dz*dz>MatchMetres*MatchMetres)continue;
#else
            (void)x;(void)y;(void)z;
#endif
            used[i]=true;found=true;}
        if(!found)return false;}
    return true;
}
}
