#pragma once
// Shared lockers (README "Shared lockers"): what a player leaves in the shared locker of a facility is a mission of the
// game's online layer (../mod/game_offsets.md, "Shared lockers through the server"). addMissions holds it,
// findMissions hands it to the other players whose games ask for that facility, setMissionProgress takes it (the first
// taker wins), getOrderedMissions tells its depositor's game what became of it, deleteMissions removes it and sendLike
// gives its depositor likes. The store is game-free and has no lock of its own: the World calls it under its lock.
// Times here are the server's seconds; the game's mission times are milliseconds.
//
// Which missions are a locker's: a supply (mt "Supply": counted items left for others) or a mission that starts at a
// place (`sid` a facility's construction id, the same in every game, or `dsi` a player structure's place): cases left in
// a facility's shared locker, or in a postbox. Lost cargo lying in the open (no start place) is not handled here.
#include "../common/json.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
namespace world {
// At most LockerBatch missions in one call; LockersMax in a world (the oldest goes) and LockersPerPlayer of one depositor
// (more are answered and not shared); LockerListMax in one answer; a body of at most LockerBodyBytes with at most
// LockerItems cases. A deposit nobody took stays LockerKeepSeconds; one taken or ended stays LockerDoneSeconds after
// that, for its depositor's game to read. A sendLike gives at most LockerMaxLike.
constexpr size_t LockerBatch=64,LockersMax=4000,LockersPerPlayer=200,LockerListMax=200,LockerBodyBytes=8192,LockerItems=16;
constexpr int64_t LockerKeepSeconds=30*24*3600,LockerDoneSeconds=7*24*3600,LockerMaxLike=100000;
class Lockers {
public:
    using Value=json::Value;
    // Are this depositor's deposits handed to the other players now (the server's rule `lockers`, not banned).
    using Shares=std::function<bool(const std::string& creator)>;
    struct Mission { std::string id,creator,worker,state;Value body;int64_t registered=0,changed=0;std::map<std::string,int64_t> liked; };
    // A call's outcome: the game's answer, or a refusal (status, code, reason). `changed`: the world must be saved.
    struct Answer { int status=200;std::string code,why;Value body;bool changed=false; };
    // The game's names of a mission's state (EDSMissionState).
    static bool stateName(const std::string& s){
        for(const char* n:{"Available","Ready","Progress","Failed","Success","Cancel","NotAvailable","Returned","Used","Missing","Consign","CompleteAutomation"})if(s==n)return true;
        return false;}
    static bool open(const std::string& state){return state=="Available"||state=="Ready";}
    // An addMissions item that is a locker's (above).
    static bool locker(const Value& item){
        if(item.get("mt").string()=="Supply")return true;
        return (item.get("sid").isInt()&&item.get("sid").integer()>=0)||item.get("dsi").isObject();}
    // addMissions {"ms":[...]}: one answer per item, in order, as {"ms":[OTGCMission]} (the game matches them to its
    // queue in order). A locker's item is kept when `share` (else answered and not kept: his game holds it anyway); any
    // other item is answered with an id and not kept here (lost cargo in the open is not built).
    // The form add() accepts: 200, or the refusal (a mixed call is checked before either store keeps anything).
    static Answer check(const Value& in){
        const Value& list=in.get("ms");
        if(!list.isArray()||list.items().size()>LockerBatch)return refuse(400,"bad-missions","ms: a list of at most 64 missions");
        for(auto& item:list.items())if(!item.isObject()||item.dump().size()>LockerBodyBytes||!item.get("mt").isString()||!item.get("omt").isString()
                                        ||item.get("b").items().size()>LockerItems||(item.has("b")&&!item.get("b").isArray()))
            return refuse(400,"bad-missions","a mission is an object with mt and omt, at most 16 cases");
        return Answer{};}
    Answer add(const std::string& me,const Value& in,bool share,int64_t now){
        Answer a;const Value& list=in.get("ms");
        if(Answer bad=check(in);bad.status!=200)return bad;
        size_t mine=0;for(auto& m:missions_)if(m.second.creator==me)++mine;
        Value out=Value::array();
        for(auto& item:list.items()){
            Mission m;m.id=freshId(me);m.creator=me;m.state="Available";m.registered=now;m.body=kept(item);
            if(locker(item)&&share&&mine<LockersPerPlayer){
                while(missions_.size()>=LockersMax)dropOldest();
                missions_[m.id]=m;++mine;a.changed=true;}
            out.push(answer(m));}
        a.body=Value::object();a.body.set("ms",out);return a;}
    // findMissions: the other players' open locker missions at the places the game asks for (`qids`), those whose
    // depositor shares now; at most `limit`, per place at most `mlpp` (a case of his own cargo, omt "Private": `plpp`);
    // the depositors in `contracts` first (the asker's strand contracts, README "Strand contracts"), then a player named
    // in `targetIds` (the game's own preference), then the newest. {"missions":[OTGCMission]}.
    Answer find(const std::string& me,const Value& in,const Shares& shares,int64_t now,const std::set<std::string>& contracts={}) const {
        const Value& qids=in.get("qids");
        if((in.has("qids")&&!qids.isArray())||qids.items().size()>LockerBatch)return refuse(400,"bad-find","qids: a list of at most 64 places");
        std::set<int64_t> places;for(auto& q:qids.items()){if(!q.isInt())return refuse(400,"bad-find","a place is a number");places.insert(q.integer());}
        std::set<std::string> first;for(auto& t:in.get("targetIds").items())if(t.isString())first.insert(t.string());
        auto cap=[&](const char* k,size_t most){const int64_t n=in.get(k).integer(0);return n>0?std::min<size_t>(size_t(n),most):most;};
        const size_t limit=cap("limit",LockerListMax),perPlace=cap("mlpp",LockerListMax),perPlaceOwn=cap("plpp",LockerListMax);
        std::vector<const Mission*> here;
        for(auto& e:missions_){const Mission& m=e.second;
#ifndef MUTANT_LOCKERS_OWN
            if(m.creator==me)continue;
#endif
#ifndef MUTANT_LOCKERS_TAKEN
            if(!m.worker.empty()||!open(m.state))continue;
#endif
            if(expired(m,now)||!shares(m.creator))continue;
#ifndef MUTANT_LOCKERS_PLACE
            if(!places.count(m.body.get("qid").integer(-1)))continue;
#endif
            here.push_back(&m);}
        std::sort(here.begin(),here.end(),[&](const Mission* x,const Mission* y){
            const bool cx=contracts.count(x->creator)>0,cy=contracts.count(y->creator)>0;
            if(cx!=cy)return cx;
            const bool fx=first.count(x->creator)>0,fy=first.count(y->creator)>0;
            if(fx!=fy)return fx;
            return x->registered!=y->registered?x->registered>y->registered:x->id<y->id;});
        std::map<std::pair<int64_t,bool>,size_t> used;Value out=Value::array();
        for(auto* m:here){
            if(out.items().size()>=limit)break;
            const bool own=m->body.get("omt").string()=="Private";
            size_t& n=used[{m->body.get("qid").integer(-1),own}];
#ifndef MUTANT_LOCKERS_PER_PLACE
            if(n>=(own?perPlaceOwn:perPlace))continue;
#endif
            ++n;out.push(answer(*m));}
        Answer a;a.body=Value::object();a.body.set("missions",out);return a;}
    // setMissionProgress {"cr","id","pr",...} for a mission kept here (`handled` false for any other: not this store's).
    // Its depositor may set its state at any time. Another player takes it with any state but Available or Ready; the
    // first one wins and every later taker is refused (409) while it is his; he may put it back (Available or Ready).
    // `likeTo`: the depositor, when this call is a player's first take of it (the server's like for a take).
    Answer progress(const std::string& me,const Value& in,const Shares& shares,int64_t now,bool& handled,std::string& likeTo){
        handled=false;likeTo.clear();
        auto found=missions_.find(in.get("id").string());
        if(found==missions_.end())return Answer{};
        Mission& m=found->second;
        if(in.has("cr")&&!in.get("cr").string().empty()&&in.get("cr").string()!=m.creator)return Answer{};
        handled=true;const std::string pr=in.get("pr").string();
        if(!stateName(pr))return refuse(400,"bad-progress","pr: a mission state of the game");
        Answer a;
        if(m.creator!=me){
            if(!shares(m.creator))return refuse(403,"lockers-off","this locker's cargo is not shared now");
#ifndef MUTANT_LOCKERS_SECOND_TAKE
            if(!m.worker.empty()&&m.worker!=me)return refuse(409,"taken","another player took it first");
#endif
            if(m.worker.empty()&&!open(m.state))return refuse(409,"taken","it is no longer in the locker");
            if(m.worker.empty()){
                if(open(pr)){a.body=answer(m);return a;}   // nothing taken
                m.worker=me;likeTo=m.creator;
#ifndef MUTANT_LOCKERS_LIKE_TWICE
                if(m.liked[me]<1)m.liked[me]=1;else likeTo.clear();
#endif
            }else if(open(pr))m.worker.clear();             // he put it back
        }
        m.state=pr;m.changed=now;
        for(const char* k:{"did","ddi"})if(in.has(k))m.body.set(k,in.get(k));
        a.changed=true;a.body=answer(m);return a;}
    // getOrderedMissions: what became of this player's own deposits that changed (taken, ended), newest first.
    Answer ordered(const std::string& me,int64_t now) const {
        std::vector<const Mission*> mine;
        for(auto& e:missions_)if(e.second.creator==me&&(!e.second.worker.empty()||!open(e.second.state))&&!expired(e.second,now))mine.push_back(&e.second);
        std::sort(mine.begin(),mine.end(),[](const Mission* x,const Mission* y){return x->changed!=y->changed?x->changed>y->changed:x->id<y->id;});
        Value out=Value::array();for(auto* m:mine){if(out.items().size()>=LockerListMax)break;out.push(answer(*m));}
        Answer a;a.body=Value::object();a.body.set("missions",out);return a;}
    // getMissionsInProgress: what this player took and has under way.
    Answer inProgress(const std::string& me) const {
        Value out=Value::array();
        for(auto& e:missions_)if(e.second.worker==me&&e.second.state=="Progress"&&out.items().size()<LockerListMax)out.push(answer(e.second));
        Answer a;a.body=Value::object();a.body.set("missions",out);return a;}
    // deleteMissions {"missions":[{"cr","id"}]}: its depositor's own only; any other entry is left as it is. `removed`:
    // the ids that went (their likes go with them).
    Answer remove(const std::string& me,const Value& in,std::vector<std::string>& removed){
        const Value& list=in.get("missions");removed.clear();
        if(!list.isArray()||list.items().size()>LockerBatch)return refuse(400,"bad-missions","missions: a list of at most 64");
        Answer a;
        for(auto& e:list.items()){
            auto found=missions_.find(e.get("id").string());
            if(found==missions_.end())continue;
#ifndef MUTANT_LOCKERS_DELETE_ANY
            if(found->second.creator!=me)continue;
#endif
            removed.push_back(found->first);missions_.erase(found);a.changed=true;}
        a.body=Value::object();return a;}
    // sendLike for a mission kept here (`handled` false for any other id). A player gives its depositor at most what he
    // says in all (`points`, his game's likes) and never less than the like the server gave for his take: the likes
    // that reach the depositor now (0: none; never to himself).
    int64_t like(const std::string& me,const std::string& id,int64_t points,std::string& to,bool& handled){
        auto found=missions_.find(id);handled=found!=missions_.end();to.clear();
        if(!handled||points<=0||points>LockerMaxLike)return 0;
        Mission& m=found->second;
#ifndef MUTANT_LOCKERS_LIKE_SELF
        if(m.creator==me)return 0;
#endif
        int64_t& given=m.liked[me];
#ifndef MUTANT_LOCKERS_LIKE_TWICE
        if(points<=given)return 0;
        const int64_t extra=points-given;
#else
        const int64_t extra=points;
#endif
        given+=extra;to=m.creator;return extra;}
    // Deposits nobody took for LockerKeepSeconds, and those taken or ended LockerDoneSeconds ago, go. Returns how many.
    size_t prune(int64_t now){
        size_t n=0;
        for(auto it=missions_.begin();it!=missions_.end();)if(expired(it->second,now)){it=missions_.erase(it);++n;}else ++it;
        return n;}
    // The owner removes a player: his deposits go (the ids, for their likes), and he is no longer named as a taker or a
    // giver of likes (what he took stays taken). `touched`: anything changed (the world must be saved).
    std::vector<std::string> dropPlayer(const std::string& player,bool& touched){
        std::vector<std::string> gone;touched=false;
        for(auto it=missions_.begin();it!=missions_.end();){
            if(it->second.creator==player){gone.push_back(it->first);it=missions_.erase(it);touched=true;continue;}
            if(it->second.worker==player){it->second.worker.clear();touched=true;}
            if(it->second.liked.erase(player))touched=true;
            ++it;}
        return gone;}
    bool empty() const {return missions_.empty();}
    size_t size() const {return missions_.size();}
    const Mission* get(const std::string& id) const {auto f=missions_.find(id);return f==missions_.end()?nullptr:&f->second;}
    // The world file's form: {"next":N,"missions":[...]}; `load` throws std::runtime_error and then changed nothing.
    Value save() const {
        Value list=Value::array();
        for(auto& e:missions_){const Mission& m=e.second;Value v=Value::object();
            v.set("id",m.id);v.set("creator",m.creator);v.set("state",m.state);v.set("body",m.body);v.set("registered",m.registered);
            if(!m.worker.empty())v.set("worker",m.worker);
            if(m.changed)v.set("changed",m.changed);
            if(!m.liked.empty()){Value l=Value::object();for(auto& k:m.liked)l.set(k.first,k.second);v.set("liked",l);}
            list.push(v);}
        Value out=Value::object();out.set("next",int64_t(next_));out.set("missions",list);return out;}
    void load(const Value& v,const std::function<bool(const std::string& player)>& known){
        std::map<std::string,Mission> loaded;
        if(!v.isNull()){
            if(!v.isObject()||!v.get("missions").isArray()||v.get("missions").items().size()>LockersMax||!v.get("next").isInt()||v.get("next").integer()<1)
                throw std::runtime_error("world file: bad lockers");
            for(auto& e:v.get("missions").items()){Mission m;
                m.id=e.get("id").string();m.creator=e.get("creator").string();m.worker=e.get("worker").string();m.state=e.get("state").string();
                m.body=e.get("body");m.registered=e.get("registered").integer();m.changed=e.get("changed").integer();
                for(auto& l:e.get("liked").members()){if(!l.second.isInt()||l.second.integer()<1||!known(l.first))throw std::runtime_error("world file: bad lockers");m.liked[l.first]=l.second.integer();}
                if(!idText(m.id)||!known(m.creator)||(!m.worker.empty()&&!known(m.worker))||!stateName(m.state)||!m.body.isObject()
                   ||(e.has("liked")&&!e.get("liked").isObject())||!loaded.emplace(m.id,m).second)throw std::runtime_error("world file: bad lockers");}}
        missions_=std::move(loaded);next_=v.isNull()?1:uint64_t(v.get("next").integer());}
    // A mission id here: 'm' and 12 letters or digits.
    static bool idText(const std::string& id){
        if(id.size()!=13||id[0]!='m')return false;
        for(char c:id)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')))return false;
        return true;}
private:
    std::map<std::string,Mission> missions_;uint64_t next_=1;
    static Answer refuse(int status,const char* code,const char* why){Answer a;a.status=status;a.code=code;a.why=why;return a;}
    static bool expired(const Mission& m,int64_t now){
#ifndef MUTANT_LOCKERS_FOREVER
        if(m.changed&&(!m.worker.empty()||!open(m.state)))return now-m.changed>LockerDoneSeconds;
        return now-m.registered>LockerKeepSeconds;
#else
        (void)m;(void)now;return false;
#endif
    }
    void dropOldest(){
        auto oldest=missions_.begin();
        for(auto it=missions_.begin();it!=missions_.end();++it)if(it->second.registered<oldest->second.registered)oldest=it;
        missions_.erase(oldest);}
    std::string freshId(const std::string& creator){
        static const char* digits="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
        std::string id;
        do{uint64_t h=1469598103934665603ull^(next_++*0x9e3779b97f4a7c15ull);for(unsigned char c:creator){h^=c;h*=1099511628211ull;}
           id="m";for(int i=0;i<12;++i){id+=digits[h%62];h/=62;if(i==5){h^=next_*0xbf58476d1ce4e5b9ull;h*=1099511628211ull;}}}
        while(missions_.count(id));
        return id;}
    // What is kept of a deposit: the game's own members of an added mission (OTGCAddMissionOrderBody), nothing else.
    static Value kept(const Value& item){
        Value out=Value::object();
        for(const char* k:{"mid","qid","mt","omt","aid","sid","dsi","eid","dei","b","an","si","dmi","csi"})if(item.has(k))out.set(k,item.get(k));
        return out;}
    // A mission as the game reads it (OTGCMission): its body with id, depositor, taker, state and times (ms).
    static Value answer(const Mission& m){
        Value v=m.body;
        v.set("id",m.id);v.set("cr",m.creator);v.set("wkr",m.worker);v.set("pr",m.state);
        v.set("rt",m.registered*1000);v.set("et",(m.registered+LockerKeepSeconds)*1000);
        if(!v.has("did"))v.set("did",-1);
        if(!v.has("rels"))v.set("rels",Value::array());
        return v;}
};
}
