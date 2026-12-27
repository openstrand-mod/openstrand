#pragma once
// Authoritative shared cases. World calls this game-free store under its lock; every time is server seconds.
#include "../common/json.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
namespace world::cases {
constexpr size_t OwnMax=1000;   // the things of a player's own a start from somebody else's save may name, and how many cases made of them may live
constexpr size_t PerPlayer=200,MaxCases=20000,PageMax=256,GoneMax=40000;
constexpr int64_t LeaseSeconds=10,LifeSeconds=5,EndedSeconds=600;
// A game that is in a run of a job names it with each read of the feed, seconds apart, up to a minute when reads fail. Not heard of for
// JobIdleSeconds: the others in it get what he carried of its crates. For JobOverSeconds: he is out of it, and a run without anybody is over.
constexpr int64_t JobIdleSeconds=60,JobOverSeconds=600;
constexpr int64_t CratesMax=1000;      // the highest number a job's crate can have (its things: jobs.h ObjectsMax)
// A MULE's theft is reported by the game whose MULE took the case: his game shows a ground case within 400 m of its porter (the mod's
// caseledger Config::createRange) and keeps the cases it made, and the camp's MULEs run around him. The porter withdraws from a camp
// that fights him: live, the lab stood 146-155 m from the thief and a 150 m rule refused about half the thefts. 100 m more for the
// server's place of him lagging.
constexpr double MuleGatherRange=500;
// Where a case leaving a MULE (or landing in a post from the ground) may land: within this of the reporting custodian's porter, never
// at a place he only names, so a put to mule never becomes a remote take. On the ground it may also land within this of where the
// custodian last reported the MULE (the MULE drops it where it walks: live mf2, at its post 173 m from the porter, was refused);
// a MULE is reported only within MuleGatherRange of the reporting porter.
constexpr double MuleLandRange=150;
constexpr double PostTakeRange=30;     // a porter takes from a MULE post standing at it (the server's place for him may lag a little)
constexpr double PlaceAgain=5;         // whoever set a case down says its place again within this of the first (the cargo menu let go of it)
constexpr double PostReach=250;        // a MULE delivers to its camp's post: within this of where its custodian last reported the MULE
constexpr size_t FirstsMax=20000;      // first-hello markers kept (account + host-save generation); beyond this nothing is ever put aside
constexpr size_t StashMax=100000,StashBatchesMax=64;   // items and batches kept in all stashes / in one account's; beyond them nothing is put aside
constexpr int64_t ReplayWindow=3600;     // seconds an unconfirmed put-aside is replayed to a repeated hello
constexpr size_t UnitsDoneMax=20000;   // delivered story units kept (final for the group); the oldest go beyond this
// Flood bounds (a server protecting itself from one client's flood; far above what any real group makes).
constexpr size_t WorldPerPlayer=5000;  // live generated, map and MULE cases one claimer may make
constexpr size_t WorldDoneMax=20000;   // ended generated and MULE cases kept, apart from the story units; the oldest go beyond this
constexpr size_t MulesMax=20000,RetiredMax=20000;   // MULE round counters (new MULEs are refused beyond this) and retired map ids (the oldest go)
struct Place { double x=0,y=0,z=0,yaw=0;int64_t area=0,seen=0;bool known=false; };
using Lookup=std::function<Place(const std::string&,const std::string&,const std::string&)>;
struct Case {
    std::string id,creator,ref,owner,where,holder,carrier,lease,custodian;
    uint32_t hash=0,item=0;std::array<double,2> life{};double amount=0;Place at;
    int64_t mission=0,until=0,made=0,changed=0,lastLife=-1,delivered=0;uint64_t stamp=0;
    int unit=-1;uint8_t flags=0,type=0;   // a story unit (id u<mission>.<unit>): its tag, as the order's own case is made again
    std::string by;                      // who delivered it
    std::string placedBy;                // who set it down where it lies (not saved): he may say its place again (PlaceAgain)
    std::set<std::string> destroyed;
    bool dropped=false;   // set on the ground by its holder's absence: his again when he says hello before anyone takes it
    uint32_t job=0;       // a job's own crate: the number of the run it belongs to (its maker's game says so). It goes when nobody is in that run any more, whoever has it
    uint32_t crate=0;     // which of the job's crates it is, from 1 (0: not said). Each is made once in a run, by whichever game is near its place first
};
struct Answer {int status=200;json::Value body;};
class Store {
public:
    // Which world's ledger this is, told with every hello: a game keeps, for the copies that lie in its save, the case each one is, and a case number
    // means nothing in another world. Set by the server from its own id.
    // Asked when a player plays on from a save of before he ended a case himself: false when he has had it back since (World: from his journal).
    std::function<bool(const std::string& me,const std::string& id)> returned;
    std::string book;
    const Case* find(const std::string& id) const {auto i=cases_.find(id);return i==cases_.end()?nullptr:&i->second;}
    size_t size() const {return cases_.size();}
    size_t retiredSize() const {return retired_.size();}
    size_t liveWorld() const {size_t n=0;for(auto& kv:cases_)if(world(kv.second)&&!ended(kv.second))++n;return n;}
    size_t unretire(int64_t area){size_t n=0;for(auto i=retired_.begin();i!=retired_.end();)if(i->second.at.area==area){i=retired_.erase(i);++n;}else ++i;
        for(auto i=cases_.begin();i!=cases_.end();)if(i->first[0]=='w'&&ended(i->second)&&i->second.at.area==area){i=cases_.erase(i);}else ++i;
        if(n){++version_;floor_=version_;}return n;}
    static bool mapId(const std::string& id){return id.size()==33&&id[0]=='w'&&id.substr(1)!=std::string(32,'0')&&std::all_of(id.begin()+1,id.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});}
    uint64_t version() const {return version_;}
    // The cases `owner` has lying in the world for the others to take (where ground): lost cargo of the same item at the same place is
    // this case already, and is not handed a second time (world.h missionCall).
    template<class F> void eachUnit(F each) const {for(auto& kv:cases_)if(kv.second.unit>=0&&kv.second.mission>0)each(kv.second);}   // the story units
    template<class F> void eachLying(const std::string& owner,F each) const {for(auto& kv:cases_)
#ifndef MUTANT_LOST_LYING_ANY
        if(kv.second.where=="ground"&&kv.second.owner==owner)
#else
        if(!ended(kv.second)&&kv.second.owner==owner)
#endif
            each(kv.second);}
    static bool ended(const Case& c){return c.where=="gone"||c.where=="delivered";}
    static bool over(const Case& c){return ended(c)||c.where=="lost";}
    // World cargo (docs/design/world-cargo.md): `w<GUID>` or `g<generator>.<round>`, one case for the whole group made by the first game
    // whose porter took the item. It is not a porter's own bringing-in, so it does not count toward the caps.
    static bool world(const Case& c){return !c.id.empty()&&(c.id[0]=='g'||c.id[0]=='w'||c.id[0]=='m');}
    // Made again for a player who went on from somebody else's save: theirs already, so not a bringing-in either; OwnMax bounds them.
    static bool ownThing(const Case& c){return c.ref.compare(0,5,"\"own:")==0;}
    static bool counted(const Case& c){   // the cases that count toward a porter's 200 and the 20000
#ifdef MUTANT_CASES_WORLD_COUNTED
        return !ended(c);
#else
        return !ended(c)&&!world(c)&&!ownThing(c);
#endif
    }
    static json::Value entry(const Case& c){
        auto v=json::Value::object();v.set("id",c.id);v.set("hash",c.hash);v.set("item",c.item);
        auto life=json::Value::array();for(auto n:c.life)life.push(n);v.set("life",life);v.set("amount",c.amount);
        v.set("owner",c.owner);v.set("where",c.where);v.set("holder",c.holder);v.set("carrier",c.carrier);
        v.set("x",c.at.x);v.set("y",c.at.y);v.set("z",c.at.z);v.set("yaw",c.at.yaw);v.set("area",c.at.area);
        v.set("mission",c.mission);v.set("unit",c.unit);v.set("flags",int(c.flags));v.set("type",int(c.type));v.set("by",c.by);v.set("custodian",c.custodian);v.set("delivered",c.delivered);v.set("dropped",c.dropped);v.set("lease",c.lease);v.set("until",c.until);if(c.job)v.set("job",int64_t(c.job));if(c.crate)v.set("crate",int64_t(c.crate));v.set("made",c.made);v.set("changed",c.changed);v.set("stamp",c.stamp);return v;
    }
    // A delivered story unit is final for the group, so it outlives the feed's 10 minutes (the unit may be made again by a
    // game that still has the order). Bounded: the oldest beyond UnitsDoneMax go.
    // A generated item that ended (delivered, used up) stays as well: its round is over for good, and a game that still has its
    // untouched copy must be told to remove it however late it hears (the generator makes the next round under a new id).
    static bool unitDone(const Case& c){
#ifdef MUTANT_CASES_UNIT_PRUNED
        (void)c;return false;
#else
#ifdef MUTANT_CASES_WORLD_PRUNED
        return c.unit>=0&&c.where=="delivered";
#else
        return (c.unit>=0&&c.where=="delivered")||((c.id[0]=='g'||c.id[0]=='m')&&ended(c));
#endif
#endif
    }
    static bool storyDone(const Case& c){return c.unit>=0&&c.where=="delivered";}
    static bool worldDone(const Case& c){return !c.id.empty()&&(c.id[0]=='g'||c.id[0]=='m')&&ended(c);}
    // The first time a cap is hit, a line for the server's log (World drains it); never one per refused request.
    std::vector<std::string> takeWarnings(){auto w=std::move(warnings_);warnings_.clear();return w;}
    void maintain(int64_t now,int64_t absent,const Lookup& lookup){
        size_t storyN=0,worldN=0;
        // The runs of jobs under way, and who is in them.
        if(!since_)since_=now;
        std::set<uint32_t> runs;
        for(auto i=in_.begin();i!=in_.end();){auto& x=i->second;
            if(now-x.at>=JobOverSeconds){const auto who=i->first;const auto was=x.run;i=in_.erase(i);left(who,was,now);continue;}
            if(!x.idle&&now-x.at>=JobIdleSeconds){x.idle=true;if(othersIn(x.run,i->first))lay(i->first,x.run,true,now);}
            runs.insert(x.run);++i;}
        if(now-since_>=JobOverSeconds)for(auto i=runs_.begin();i!=runs_.end();){if(runs.count(i->first))++i;else i=runs_.erase(i);}
        for(auto it=cases_.begin();it!=cases_.end();){
            Case& c=it->second;
            if(ended(c)&&now-c.changed>=EndedSeconds&&!unitDone(c)){
                removed_.push_back({c.id,++version_});it=cases_.erase(it);
                if(removed_.size()>GoneMax){floor_=removed_.front().second;removed_.pop_front();}continue;}
            if(storyDone(c))++storyN;else if(worldDone(c))++worldN;
            // A stolen case whose custodian (the game that reported the MULE) has been absent as long as a porter's cases are:
            // nobody is its custodian, so the next game that reports the MULE's position takes it over (say, op put to mule).
            if((c.where=="mule"||c.where=="post")&&!c.custodian.empty()){
                Place p=lookup?lookup(c.custodian,"porter",""):Place{};
                if(p.known&&p.seen>seen_[c.custodian]){seen_[c.custodian]=p.seen;++version_;}
#ifndef MUTANT_CASES_MULE_CUSTODY_KEPT
                if(absent>0&&now-std::max({c.made,c.changed,seen_[c.custodian]})>=absent){c.custodian.clear();++version_;}
#endif
            }
            if(!c.lease.empty()&&now>=c.until){c.lease.clear();c.until=0;touch(c,now);}
#ifndef MUTANT_CASES_JOB_KEPT
            if(c.job&&!ended(c)&&!runs.count(c.job)&&now-std::max(c.made,since_)>=JobOverSeconds)end(c,now);   // left over from before this server started
#endif
            if(c.where=="porter"||storage(c.where)){
                Place p=lookup&&(c.where=="porter"||(c.where=="vehicle"&&!localCarrier(c.carrier)))?lookup(c.holder,c.where,c.carrier):Place{};
                if(p.known){
                    if(c.where=="porter"&&p.seen>seen_[c.holder]){seen_[c.holder]=p.seen;++version_;}
                    if(c.at.x!=p.x||c.at.y!=p.y||c.at.z!=p.z||c.at.area!=p.area||c.at.yaw!=p.yaw){c.at=p;touch(c,now);}}
                const int64_t last=std::max(c.made,seen_[c.holder]);
#ifndef MUTANT_CASES_ABSENCE_NEVER
#ifdef MUTANT_CASES_ABSENCE_DROPS_VEHICLE
                if((c.where=="porter"||c.where=="vehicle")&&absent>0&&now-last>=absent)
#else
                if(c.where=="porter"&&absent>0&&now-last>=absent)
#endif
                {tell("dropped","",c.holder,c);c.where="ground";c.holder.clear();c.carrier.clear();c.dropped=true;clearLease(c);touch(c,now);}
#else
                (void)last;(void)absent;
#endif
            }
            ++it;
        }
#ifndef MUTANT_CASES_DONE_SHARED
        pruneDone(storyN,UnitsDoneMax,storyDone);pruneDone(worldN,WorldDoneMax,worldDone);
#else
        pruneDone(storyN+worldN,UnitsDoneMax,unitDone);
#endif
    }
    // The run of a job `me` is in, as his game says it with each read (0: none). start: when he began it, said by the one who started it (0: somebody
    // else did, or he came back into it). The same player and the same job always give the same number: another start is another run, with crates of its own.
    void playing(const std::string& me,uint32_t run,int64_t start,int64_t now){
        const auto i=in_.find(me);const In was=i==in_.end()?In{}:i->second;
        if(run)in_[me]={run,now,false};else if(i!=in_.end())in_.erase(i);
        if(was.run==run){
#ifndef MUTANT_CASES_JOB_IDLE_LOST
            // Heard of again before anybody took up what he had: it is still his.
            if(was.idle)for(auto& kv:cases_){Case& c=kv.second;if(c.job!=run||c.where!="ground"||!c.dropped||c.placedBy!=me||!(c.lease.empty()||c.lease==me))continue;
                c.where="porter";c.holder=me;c.dropped=false;c.placedBy.clear();clearLease(c);touch(c,now);}
#endif
        }else if(was.run)left(me,was.run,now);
        if(!run||!start)return;
        auto& r=runs_[run];
#ifndef MUTANT_CASES_JOB_ANYONES
        // Whoever began it is the only one who says so while he is in it: nobody else ends it with a start of his own.
        if(const auto b=in_.find(r.by);r.start&&r.by!=me&&b!=in_.end()&&b->second.run==run)return;
#endif
        r.by=me;
#ifndef MUTANT_CASES_JOB_LAST_RUNS
        if(r.start&&r.start!=start){r.crates.clear();for(auto& kv:cases_)if(kv.second.job==run&&!ended(kv.second))end(kv.second,now);}
#endif
        r.start=start;
    }
    Answer say(const std::string& me,const json::Value& d,int64_t now,const Lookup& lookup={},int64_t absent=600,int64_t muleRestockMinutes=120){
        maintain(now,absent,lookup);
        if(!d.isObject())return error(400,"case");
        const auto op=d.get("op").string();
        if(op=="make")return make(me,d,now,muleRestockMinutes);
        if(op=="fix")return fixMule(me,d,now);
        if(op=="hello")return hello(me,d,now,lookup);
        if(op=="life")return life(me,d,now);
        if(op=="restore")return restore(me,now,lookup,d);
        if(op=="aside")return aside(me,d,now);
        if(op=="confirm")return confirm(me,d);
        if(op=="release"){   // drops the caller's own lease; never another's, never an error when he holds none
            auto r=cases_.find(d.get("id").string());if(r==cases_.end())return error(404,"missing");
            if(r->second.lease==me){clearLease(r->second);touch(r->second,now);}return done(r->second);}
        if(op!="reserve"&&op!="take"&&op!="put"&&op!="give"&&op!="deliver"&&op!="lose"&&op!="gone")return error(400,"op");
        auto it=cases_.find(d.get("id").string());if(it==cases_.end())return error(404,"missing");
        Case& c=it->second;
#ifndef MUTANT_CASES_UNIT_DELIVERED_MOVES
        if((c.unit>=0||world(c))&&ended(c))return error(409,"delivered",&c);   // final: nothing moves it again, whatever `from` says
#endif
#ifndef MUTANT_CASES_FROM_UNCHECKED
        if(!d.get("from").isObject()||d.get("from").get("where").string()!=c.where||!d.get("from").get("holder").isString()||d.get("from").get("holder").string()!=c.holder)return error(409,"moved",&c);
#endif
        const bool held=c.where=="porter"&&c.holder==me;
        Place here=lookup?lookup(me,"porter",""):Place{};
        if(op=="reserve"){
            if(c.where!="ground"&&c.where!="vehicle"&&c.where!="cart")return error(403,"not-free",&c);
            if(!near(here,c.at,10))return error(403,"far",&c);
            if(!c.lease.empty()&&c.lease!=me)return error(403,"leased",&c);
            c.lease=me;c.until=now+LeaseSeconds;touch(c,now);return done(c);
        }
        if(op=="take"){
#ifndef MUTANT_CASES_SHELF_TAKE_OTHER
            if(c.where!="ground"&&c.where!="post"&&!(storage(c.where)&&c.holder==me))return error(403,"not-yours",&c);
#else
            if(c.where!="ground"&&c.where!="post"&&c.where!="shelf"&&!(storage(c.where)&&c.holder==me))return error(403,"not-yours",&c);
#endif
            // A MULE post is nobody's: whoever stands at it takes what the MULEs left there (the game has already moved it onto
            // his back when this arrives).
#ifndef MUTANT_CASES_POST_TAKE_ANYWHERE
            if(c.where=="post"&&!near(here,c.at,PostTakeRange))return error(403,"far",&c);
#endif
            // Only the ground is taken by distance. A case in the porter's own storage is his: the game has already moved it onto
            // his back when this arrives (a post's terminal menu is not at the shelf's place, and the position the server holds can
            // lag), so a refusal could only leave the game and the ledger disagreeing. It lands where he is.
#ifndef MUTANT_CASES_STORAGE_TAKE_FAR
            if(c.where=="ground"&&!near(here,c.at,10))return error(403,"far",&c);
#else
            if(!((c.where=="vehicle"||c.where=="cart")&&localCarrier(c.carrier))&&!near(here,c.at,10))return error(403,"far",&c);
#endif
#ifndef MUTANT_CASES_TAKE_IGNORES_LEASE
            if(!c.lease.empty()&&c.lease!=me)return error(403,"leased",&c);
#endif
            if(c.owner!=me&&c.unit<0)tell("taken",me,c.owner,c);
            c.where="porter";c.holder=me;c.carrier.clear();c.custodian.clear();c.placedBy.clear();c.at=here;seen_[me]=now;clearLease(c);touch(c,now);return done(c);
        }
        if(op=="gone"&&c.where=="ground"){
            if(!near(here,c.at,10))return error(403,"far",&c);
            c.destroyed.insert(me);if(me!=c.owner&&c.destroyed.size()<2){touch(c,now);return done(c);}
        }else if(op=="gone"&&c.where=="shelf"&&c.holder==me){   // out of his locker for good: recycled at the terminal
        }else if(!held&&!(op=="put"&&((storage(c.where)&&c.holder==me)
            // Set down through the cargo menu it is said at the porter's place; the game writes the true one when the menu lets go of it.
            ||placedAgain(c,me,d)
            ||(c.where=="ground"&&(d.get("where").string()=="mule"||d.get("where").string()=="post")
#ifndef MUTANT_CASES_MULE_GROUND_ANYWHERE
                &&near(here,c.at,MuleGatherRange)
#endif
            )
            // A MULE that takes back from its post (or another post's delivery): its custodian or a game near it reports it.
            ||(c.where=="post"&&(c.custodian==me||near(here,c.at,15)))
            // A MULE's delivery to its post: also the game that runs the camp after a hand-over, whose porter is around the MULE's camp.
#ifndef MUTANT_CASES_POST_HOME_FAR
            ||(c.where=="mule"&&d.get("where").string()=="post"&&near(here,c.at,PostReach))
#else
            ||(c.where=="mule"&&d.get("where").string()=="post")
#endif
#ifndef MUTANT_CASES_MULE_RELEASE_ANYWHERE
            ||(c.where=="mule"&&(c.custodian==me||
#ifndef MUTANT_CASES_MULE_EMPTY_NEEDS_NEAR
                (c.custodian.empty()&&d.get("where").string()=="mule")||   // nobody has it: the next game to report the MULE takes it over
#endif
                near(here,c.at,15)))
#else
            ||c.where=="mule"
#endif
        )))return error(403,"not-yours",&c);
        if(op=="put"||op=="lose"){
            Place p;if(!place(d,p))return error(400,"place");
            if(op=="lose"&&d.has("mission")&&(!d.get("mission").isInt()||d.get("mission").integer()<0))return error(400,"mission");
            const auto dest=op=="lose"?std::string("lost"):d.get("where").string();
            if(dest!="ground"&&dest!="mule"&&dest!="post"&&!storage(dest)&&!(op=="lose"&&dest=="lost"))return error(400,"destination");
            const auto carrier=d.get("carrier").string();
            if(dest=="mule"&&!muleUuid(carrier))return error(400,"carrier");
#ifndef MUTANT_CASES_MULE_AT_ANYWHERE
            if(dest=="mule"&&!near(here,p,MuleGatherRange))return error(403,"far",&c);   // a MULE runs around its reporter's porter
#endif
            if(dest=="post"&&!postCarrier(carrier))return error(400,"carrier");
            // Only a MULE puts into its post: a case comes there from a MULE (or from the ground it gathered between two reads, or another post).
            if(dest=="post"&&c.where!="mule"&&c.where!="ground"&&c.where!="post")return error(403,"not-yours",&c);
#ifndef MUTANT_CASES_POST_LANDING_ANYWHERE
            if(dest=="post"&&c.where!="mule"&&!near(here,p,c.custodian==me||c.where=="ground"?MuleLandRange:15))return error(403,"far",&c);
#endif
            // A case leaving a MULE lands within reach of the porter who reports it (MuleLandRange), never at a place he only names:
            // a put to mule must not become a take.
#ifndef MUTANT_CASES_MULE_EXIT_ANYWHERE
            // A MULE walks home to its post while its custodian's porter goes on with his trip: the landing is checked against where the
            // custodian last reported the MULE (its camp), not against a porter who may have walked off.
#ifndef MUTANT_CASES_POST_HOME_PORTER
            const bool home=dest=="post"&&near(c.at,p,PostReach)&&(c.custodian==me||near(here,c.at,PostReach));
#else
            const bool home=false;
#endif
#ifndef MUTANT_CASES_MULE_LAND_PORTER_ONLY
            const bool dropped=dest=="ground"&&c.custodian==me&&near(c.at,p,MuleLandRange);   // where the MULE walks
#else
            const bool dropped=false;
#endif
            if(c.where=="mule"&&dest!="mule"&&!home&&!dropped&&!near(here,p,c.custodian==me?MuleLandRange:15))return error(403,"far",&c);
#endif
            if(storage(dest)&&!carrierOk(carrier))return error(400,"carrier");
            if(storage(dest)){
                auto target=dest=="shelf"||localCarrier(carrier)?p:lookup?lookup(me,dest,carrier):Place{};
                // Native MULE delivery can land at a post while its authority's porter is far away.
#ifndef MUTANT_CASES_MULE_SHELF_PORTER_NEAR
                if(c.where!="mule"&&!near(here,target,dest=="vehicle"?15:10))return error(403,"far",&c);
                if(c.where=="mule"&&!near(here,target,c.custodian==me?MuleLandRange:15))return error(403,"far",&c);
#else
                if(!near(here,target,dest=="vehicle"?15:10))return error(403,"far",&c);
#endif
                p=target;}
            if(op=="lose"||(dest=="mule"&&c.where!="mule"&&c.where!="post"))tell(op=="lose"?"lost":"stolen",op=="lose"?me:std::string(),c.owner,c);
            c.custodian=dest=="mule"||dest=="post"?me:std::string();
            c.where=dest;c.holder=dest=="mule"?carrier:storage(dest)?me:std::string();c.carrier=storage(dest)||dest=="post"?carrier:std::string();c.at=p;
            if(op=="lose"&&d.has("mission")&&c.unit<0)c.mission=d.get("mission").integer();
        }else if(op=="give"){
            const auto to=d.get("to").string(),dest=d.get("dest").string(),carrier=d.get("carrier").string();
            if(to.empty()||to==me||(dest!="porter"&&dest!="vehicle"&&dest!="cart")||((dest=="vehicle"||dest=="cart")&&!carrierOk(carrier)))return error(400,"destination");
            Place target=lookup?lookup(to,dest,carrier):Place{};
#ifndef MUTANT_CASES_GIVE_ANY_DISTANCE
            if(!near(here,target,dest=="vehicle"?15:10))return error(403,"far",&c);
#endif
            tell("given",me,to,c);
            c.custodian.clear();
            c.where=dest;c.holder=to;c.owner=to;c.carrier=dest=="porter"?std::string():carrier;c.at=target;seen_[to]=now;
            giving_[me]=giving_[to]=now+LeaseSeconds;
        }else{
            // An order's case is the group's: everybody hears who handed it in. Any other is its owner's.
            if(op=="gone"||c.unit>=0||c.owner!=me)tell(op=="deliver"?"delivered":"gone",me,op=="deliver"&&c.unit>=0?"*":c.owner,c);
            c.where=op=="deliver"?"delivered":"gone";c.holder.clear();c.carrier.clear();c.custodian.clear();
            if(op=="deliver"){c.by=me;c.delivered=now;}}
        c.placedBy=op=="put"&&c.where=="ground"?me:std::string();
        clearLease(c);c.destroyed.clear();c.dropped=false;touch(c,now);
#ifndef MUTANT_CASES_MAP_RETIRE
        if(c.id[0]=='w'&&ended(c)){retired_[c.id]=c;trimRetired();}
#endif
        return done(c);
    }
    // Which crates of a run have been made, the lost ones too: nobody makes one of those again.
    json::Value madeOf(uint32_t run) const {auto v=json::Value::array();const auto i=runs_.find(run);if(i!=runs_.end())for(auto& [n,id]:i->second.crates)v.push(int64_t(n));return v;}
    json::Value read(const std::string& me,uint64_t since,int64_t area,double x,double z,double radius,int64_t now,const Lookup& lookup={},int64_t absent=600){
        maintain(now,absent,lookup);radius=std::clamp(radius,0.0,3000.0);const auto mine=in_.find(me);const uint32_t run=mine==in_.end()?0:mine->second.run;
        const bool full=since==0||since<floor_||since>version_;uint64_t after=full?0:since;
        std::vector<const Case*> candidates;bool live=giving_[me]>now;
        for(auto& kv:cases_){const Case& c=kv.second;live=live||(c.lease==me&&c.until>now);if(c.stamp>after)candidates.push_back(&c);}
        for(auto& kv:retired_)if(!cases_.count(kv.first)&&kv.second.stamp>after)candidates.push_back(&kv.second);
        std::sort(candidates.begin(),candidates.end(),[](auto a,auto b){return a->stamp<b->stamp;});
        auto list=json::Value::array(),removed=json::Value::array(),retired=json::Value::array(),worldSet=json::Value::array();bool more=false;uint64_t cursor=version_;size_t rows=0;
        for(const auto* cp:candidates){const Case& c=*cp;
            bool visible=(c.at.area==area&&(c.at.x-x)*(c.at.x-x)+(c.at.z-z)*(c.at.z-z)<=radius*radius)||((c.where=="porter"||storage(c.where))&&c.holder==me);
#ifndef MUTANT_CASES_CRATE_FAR
            visible=visible||(run&&c.job==run);   // the crates of the run he is in, however far away they are
#endif
#ifndef MUTANT_CASES_UNIT_FAR
            // An order's cases too: who has them is on everybody's screen, and a friend a long way off had "still to pick up" for what was on
            // another's back (live gs31). There is one of each in the world, and a game shows only those of the orders it has under way.
            visible=visible||(c.unit>=0&&c.mission>0);
#endif
#ifdef MUTANT_CASES_FEED_LEAKS_FAR
            visible=true;
#endif
            // Every world id travels even outside the case radius, through the same bounded pages and cursor.
            if((visible||world(c))&&rows>=PageMax){more=true;cursor=c.stamp-1;break;}
            if(visible||world(c))++rows;
            if(world(c))worldSet.push(c.id);
            if(visible&&cases_.count(c.id))list.push(entry(c));else if(!full)removed.push(c.id);
#ifndef MUTANT_CASES_MAP_FEED
            if(visible&&retired_.count(c.id))retired.push(entry(retired_.at(c.id)));
#endif
        }
        if(!full)for(auto& r:removed_)if(r.second>after&&r.second<=cursor)removed.push(r.first);
        auto out=json::Value::object();out.set("retired",retired);out.set("world_set",worldSet);out.set("format",1);out.set("on",true);out.set("me",me);out.set("version",cursor);out.set("full",full);out.set("more",more);out.set("wait_ms",live?500:3000);out.set("cases",list);out.set("removed",removed);
        // Only the MULEs changed since the client's cursor (all of them on a full read), up to this page's cursor like `removed`: a
        // client keeps each MULE's last row, so the wire format is the old one.
        auto mules=json::Value::array();for(auto& [uuid,r]:mules_){
#ifndef MUTANT_CASES_MULES_ALL
            if(r.stamp<=after||r.stamp>cursor)continue;
#endif
            auto e=muleEntry(uuid,r,now);
#ifdef MUTANT_CASES_MULE_FIX_FEED
            e.erase("item");e.erase("amount");
#endif
            mules.push(e);}out.set("mules",mules);return out;
    }
    json::Value save() const {
        auto v=json::Value::object(),list=json::Value::array(),refs=json::Value::array(),seen=json::Value::object();v.set("counter",counter_);v.set("version",version_);
        for(auto& kv:cases_){const Case& c=kv.second;auto e=entry(c);e.erase("lease");e.erase("until");e.set("creator",c.creator);e.set("custodian",c.custodian);e.set("ref",json::parse(c.ref));e.set("last_life",c.lastLife);e.set("dropped",c.dropped);
#ifdef MUTANT_CASES_AMOUNT_NOT_SAVED
            e.erase("amount");
#endif
            auto reports=json::Value::array();for(auto& a:c.destroyed)reports.push(a);e.set("destroyed",reports);list.push(e);}
        for(auto& kv:refs_){auto e=json::Value::object();e.set("caller",kv.first.first);e.set("ref",json::parse(kv.first.second));e.set("case",kv.second);refs.push(e);}
        for(auto& kv:seen_)seen.set(kv.first,kv.second);
        auto removed=json::Value::array();for(auto& r:removed_){auto e=json::Value::object();e.set("id",r.first);e.set("stamp",r.second);removed.push(e);}
        auto retired=json::Value::array();
#ifndef MUTANT_CASES_MAP_SAVE
        for(auto& kv:retired_)retired.push(entry(kv.second));
#endif
        auto mules=json::Value::array();for(auto& [uuid,r]:mules_){auto e=muleEntry(uuid,r,0);e.erase("restock_in");e.set("restock",r.restock);e.set("stamp",r.stamp);
#ifdef MUTANT_CASES_MULE_FIX_SAVE
            e.erase("item");e.erase("amount");
#endif
            mules.push(e);}v.set("mules",mules);
        auto firsts=json::Value::array();for(auto& [k,f]:firsts_){auto e=json::Value::object();e.set("account",k.first);e.set("generation",k.second);e.set("at",f.at);e.set("state",f.state);e.set("how",f.how);e.set("batch",f.batch);firsts.push(e);}
        v.set("firsts",firsts);
        auto runs=json::Value::array();for(auto& [n,r]:runs_){auto e=json::Value::object(),made=json::Value::object();e.set("job",int64_t(n));e.set("start",r.start);for(auto& [k,id]:r.crates)made.set(std::to_string(k),id);e.set("crates",made);runs.push(e);}
#ifndef MUTANT_CASES_CRATES_NOT_SAVED
        v.set("runs",runs);
#endif
        auto stash=json::Value::array();
        for(auto& [account,batches]:stash_)for(auto& b:batches){auto e=json::Value::object();e.set("account",account);e.set("id",b.id);e.set("generation",b.generation);e.set("how",b.how);e.set("made",b.made);e.set("confirmed",b.confirmed);
            auto items=json::Value::array();for(auto& x:b.items){auto i=json::Value::object();i.set("hash",x.hash);auto life=json::Value::array();for(auto n:x.life)life.push(n);i.set("life",life);i.set("amount",x.amount);i.set("where",x.where);i.set("carrier",x.carrier);if(x.slot)i.set("slot",x.slot);i.set("restored",x.restored);items.push(i);}
            e.set("items",items);stash.push(e);}
#ifdef MUTANT_CASES_STASH_NOT_SAVED
        stash=json::Value::array();
#endif
        v.set("stash",stash);v.set("stash_counter",stashCounter_);
        v.set("retired",retired);v.set("records",list);v.set("refs",refs);v.set("seen",seen);v.set("removed",removed);v.set("floor",floor_);return v;
    }
    void load(const json::Value& v){
        Store s;if(v.isNull()){*this=std::move(s);return;}
        if(!v.isObject()||!v.get("counter").isInt()||v.get("counter").integer()<0||!v.get("version").isInt()||v.get("version").integer()<0||!v.get("records").isArray()||!v.get("refs").isArray())bad();
        s.counter_=uint64_t(v.get("counter").integer());s.version_=uint64_t(v.get("version").integer());s.floor_=uint64_t(v.get("floor").integer());
        if(s.floor_>s.version_)bad();
        for(auto& e:v.get("removed").items()){auto stamp=e.get("stamp").integer();if(e.get("id").string().empty()||stamp<=0||uint64_t(stamp)>s.version_||(!s.removed_.empty()&&uint64_t(stamp)<=s.removed_.back().second))bad();s.removed_.push_back({e.get("id").string(),uint64_t(stamp)});}if(s.removed_.size()>GoneMax)bad();
        for(auto& e:v.get("mules").items()){const auto uuid=e.get("uuid").string();auto n=e.get("round").integer(-1),t=e.get("restock").integer(-1);
            MuleRound r;if(!muleUuid(uuid)||n<0||n>0xffffffffll||t<0)bad();r.next=uint32_t(n);r.restock=t;r.stamp=e.has("stamp")?uint64_t(e.get("stamp").integer(0)):s.version_;
            if(e.has("item")){if(!e.get("item").isInt()||e.get("item").integer()<1||e.get("item").integer()>0xffffffffll||!quantity(e.get("amount")))bad();r.item=uint32_t(e.get("item").integer());r.amount=e.get("amount").real();}
            else if(e.has("amount")||n==0)bad();
            if(!s.mules_.emplace(uuid,r).second||s.mules_.size()>MulesMax)bad();}
        std::set<uint64_t> stamps;
        for(auto& e:v.get("records").items()){
            Case c;c.id=e.get("id").string();c.creator=e.get("creator").string();c.ref=e.get("ref").dump();c.owner=e.get("owner").string();c.where=e.get("where").string();c.holder=e.get("holder").string();c.carrier=e.get("carrier").string();c.custodian=e.get("custodian").string();
            if(!hashes(e,c)||!condition(e.get("life"),c.life)||!place(e,c.at)||!validWhere(c.where)||c.id.empty()||(c.id[0]!='c'&&c.id[0]!='u'&&c.id[0]!='g'&&c.id[0]!='w'&&c.id[0]!='m')||c.creator.empty()||c.owner.empty()||!refOk(e.get("ref"))||!e.get("mission").isInt()||e.get("mission").integer()<0)bad();
            c.unit=int(e.get("unit").integer(-1));
            if(c.unit<-1||c.unit>63||e.get("flags").integer()<0||e.get("flags").integer()>255||e.get("type").integer()<0||e.get("type").integer()>255||e.get("delivered").integer()<0)bad();
            c.flags=uint8_t(e.get("flags").integer());c.type=uint8_t(e.get("type").integer());c.by=e.get("by").string();c.delivered=e.get("delivered").integer();
            if(e.has("amount")){if(!quantity(e.get("amount")))bad();c.amount=e.get("amount").real();}
            if(c.id[0]=='u'){int64_t m=0;int u=0;if(!storyId(c.id,m,u)||e.get("mission").integer()!=m||c.unit!=u)bad();}
            else if(c.id[0]=='m'){std::string uuid;uint32_t round=0;if(c.unit!=-1||!muleId(c.id,uuid,round))bad();}
            else if(c.id[0]=='g'||c.id[0]=='w'){if(c.unit!=-1||!(generatedId(c.id)||mapId(c.id)))bad();}
            else{if(c.unit!=-1)bad();
                uint64_t n=0;for(size_t i=1;i<c.id.size();++i){char ch=c.id[i];int digit=ch>='0'&&ch<='9'?ch-'0':ch>='a'&&ch<='z'?ch-'a'+10:-1;if(digit<0||n>(uint64_t(INT64_MAX)-unsigned(digit))/36)bad();n=n*36+unsigned(digit);}if(!n||n>s.counter_)bad();}
            const bool held=c.where=="porter"||c.where=="mule"||storage(c.where);
            if(c.where=="mule"&&!muleUuid(c.holder))bad();
            if(held==c.holder.empty()||((storage(c.where)||c.where=="locker")&&!carrierOk(c.carrier))||(c.where=="post"&&!postCarrier(c.carrier))||((!storage(c.where)&&c.where!="locker"&&c.where!="post")&&!c.carrier.empty()))bad();
            c.mission=e.get("mission").integer();c.dropped=e.get("dropped").boolean();c.job=uint32_t(e.get("job").integer());c.crate=uint32_t(e.get("crate").integer());c.made=e.get("made").integer(-1);c.changed=e.get("changed").integer(-1);c.lastLife=e.get("last_life").integer(-1);c.stamp=uint64_t(e.get("stamp").integer());
            if(c.made<0||c.changed<c.made||!c.stamp||c.stamp>s.version_||!stamps.insert(c.stamp).second||!s.cases_.emplace(c.id,c).second)bad();
            for(auto& a:e.get("destroyed").items()){if(!a.isString()||a.string().empty())bad();s.cases_.at(c.id).destroyed.insert(a.string());}
        }
        for(auto& e:v.get("retired").items()){Case c;c.id=e.get("id").string();c.where=e.get("where").string();c.owner=e.get("owner").string();
            c.hash=uint32_t(e.get("hash").integer());c.item=uint32_t(e.get("item").integer());c.stamp=uint64_t(e.get("stamp").integer());c.changed=e.get("changed").integer();
            if(!mapId(c.id)||!ended(c)||!condition(e.get("life"),c.life)||!place(e,c.at)||!c.stamp||c.stamp>s.version_||!s.retired_.emplace(c.id,c).second)bad();}
        for(auto& e:v.get("refs").items()){const auto caller=e.get("caller").string(),id=e.get("case").string();if(caller.empty()||id.empty()||!refOk(e.get("ref"))||!s.refs_.emplace(std::make_pair(caller,e.get("ref").dump()),id).second)bad();}
        for(auto& kv:v.get("seen").members()){if(!kv.second.isInt()||kv.second.integer()<0)bad();s.seen_[kv.first]=kv.second.integer();}
        for(auto& e:v.get("runs").items()){const auto n=e.get("job").integer(0);JobRun r;r.start=e.get("start").integer(0);if(n<1||n>0xffffffffll||r.start<0)bad();
            for(auto& kv:e.get("crates").members()){const auto k=json::parse(kv.first).integer(0);if(k<1||k>CratesMax)bad();r.crates[uint32_t(k)]=kv.second.string();}
            if(!s.runs_.emplace(uint32_t(n),std::move(r)).second)bad();}
        for(auto& e:v.get("firsts").items()){First f;f.at=e.get("at").integer(-1);f.state=e.get("state").string();f.how=e.get("how").string();f.batch=e.get("batch").string();const auto account=e.get("account").string(),gen=e.get("generation").string();
            if(account.empty()||!generationOk(gen)||f.at<0||f.state.empty()||!s.firsts_.emplace(std::make_pair(account,gen),f).second||s.firsts_.size()>FirstsMax)bad();}
        s.stashCounter_=uint64_t(v.get("stash_counter").integer(0));size_t stashed=0;
        for(auto& e:v.get("stash").items()){
            Stash b;const auto account=e.get("account").string();b.id=e.get("id").string();b.generation=e.get("generation").string();b.how=e.get("how").string();b.made=e.get("made").integer(-1);b.confirmed=e.get("confirmed").boolean();
            if(account.empty()||b.id.empty()||!generationOk(b.generation)||b.made<0||!e.get("items").isArray()||e.get("items").items().empty())bad();
            for(auto& i:e.get("items").items()){StashItem x;if(!i.get("hash").isInt()||i.get("hash").integer()<1||i.get("hash").integer()>0xffffffffll||!condition(i.get("life"),x.life)||!quantity(i.get("amount")))bad();
                x.hash=uint32_t(i.get("hash").integer());x.amount=i.get("amount").real();x.where=i.get("where").string();x.carrier=i.get("carrier").string();x.restored=i.get("restored").boolean();const auto slot=i.get("slot").integer(0);if(slot<0||slot>255)bad();x.slot=int(slot);
                if((x.where!="porter"&&!storage(x.where))||(storage(x.where)&&!carrierOk(x.carrier)))bad();
                b.items.push_back(x);if(++stashed>StashMax)bad();}
            auto& v2=s.stash_[account];if(v2.size()>=StashBatchesMax)bad();v2.push_back(std::move(b));}
        s.trimRetired();s.warnings_.clear();s.warned_=0;
        size_t live=0;std::map<std::string,size_t> counts;for(auto& kv:s.cases_)if(counted(kv.second)){++live;if(++counts[kv.second.creator]>PerPlayer)bad();}if(live>MaxCases)bad();
        *this=std::move(s);
    }
    // Joiner cargo (docs/design/joiner-cargo.md). The rules (World sets them from the server's policy before each call).
    struct Joiner {std::string mode="host",fallback="host",gear="keep";int64_t timeout=120;};
    void joiner(const Joiner& j){joiner_=j;}
    struct StashItem {uint32_t hash=0;std::array<double,2> life{};double amount=0;std::string where,carrier;bool restored=false;int slot=0;};   // slot: the place on his body it was worn or carried at, 0 when not known
    struct Stash {std::string id,generation,how;int64_t made=0;bool confirmed=false;std::vector<StashItem> items;};
    // What happened to somebody's cargo, for the journal (journal.h): World takes it after each call. whom: the account it is about, "*" everybody.
    struct Happened {std::string kind,by,whom,id;StashItem thing;int64_t mission=0,kept=0,made=0,waiting=0;};
    std::vector<Happened> takeHappened(){auto h=std::move(happened_);happened_.clear();return h;}
    // Changes whenever what waits for him does.
    uint64_t stashStamp(const std::string& me) const {uint64_t n=0;if(auto* v=stashOf(me))for(auto& b:*v){n=n*31+std::hash<std::string>{}(b.id)+b.confirmed;for(auto& x:b.items)n=n*3+x.restored;}return n%1000000007;}
    // Things that wait for him from now on, as if they had been put aside: "" when there is no room. from: what they come from, for the batch's name.
    std::string wait(const std::string& me,std::vector<StashItem> items,const std::string& from,const char* how,int64_t now){
        size_t total=0;for(auto& kv:stash_)for(auto& b:kv.second)total+=b.items.size();
        if(items.empty()||total+items.size()>StashMax||stash_[me].size()>=StashBatchesMax){if(stash_[me].empty())stash_.erase(me);return {};}
        for(auto& x:items){x.restored=false;if(x.where!="porter"&&!(x.where=="shelf"&&lockerCarrier(x.carrier))){x.where="porter";x.carrier.clear();x.slot=0;}}
        Stash b;b.id="s"+std::to_string(++stashCounter_);b.generation=from;b.how=how;b.made=now;b.confirmed=true;b.items=std::move(items);const auto id=b.id;stash_[me].push_back(std::move(b));++version_;return id;}
    // A lost case that is given back to its owner is over. false: it is not lost (any more).
    bool foundAgain(const std::string& id,int64_t now){auto i=cases_.find(id);if(i==cases_.end()||i->second.where!="lost")return false;end(i->second,now);return true;}
    const std::vector<Stash>* stashOf(const std::string& account) const {auto i=stash_.find(account);return i==stash_.end()?nullptr:&i->second;}
    size_t stashedItems(const std::string& account) const {size_t n=0;if(auto* v=stashOf(account))for(auto& b:*v)for(auto& x:b.items)n+=!x.restored;return n;}
    // Joiner cargo: markers of first hellos. Saved with the ledger.
    size_t firstsSize() const {return firsts_.size();}
    bool firstSeen(const std::string& account,const std::string& generation) const {return firsts_.count({account,generation})!=0;}
private:
    struct First {int64_t at=0;std::string state,how,batch;};   // state: seen (nothing to do), pending (the player is asked), done (how: host, order, merge, timeout; batch: the stash batch it made)
    Joiner joiner_;std::map<std::string,std::vector<Stash>> stash_;uint64_t stashCounter_=0;
    std::map<std::pair<std::string,std::string>,First> firsts_;   // (account, generation) -> state
    static bool lifeEq(const std::array<double,2>& a,const std::array<double,2>& b){return std::fabs(a[0]-b[0])<=1e-3&&std::fabs(a[1]-b[1])<=1e-3;}
    Stash* batchOf(const std::string& me,const std::string& id){auto i=stash_.find(me);if(i==stash_.end())return nullptr;for(auto& b:i->second)if(b.id==id)return &b;return nullptr;}
    // The hello of a game started from the host's save: what a first hello does with the host's cargo copy (the untagged items it
    // names), by the server's rule and the player's answer. Items put aside are written to the account's stash here, before the answer
    // is sent, and the game deletes them only when it reads that answer. The same stash batch is offered again to a repeated hello until
    // the game confirms (or no longer holds the items), so a lost answer deletes nothing and loses nothing.
    void joinerHello(const std::string& me,const json::Value& d,int64_t now,const std::vector<json::Value>& held,bool first,const std::string& gen,First& st,std::vector<std::string>& action,json::Value& extra){
        std::vector<size_t> cand,mergeSet;size_t copy=0;
        auto untagged=[&](size_t i){return !held[i].has("id")&&!held[i].has("tag");};
        auto lifeOf=[&](size_t i){std::array<double,2> l{};condition(held[i].get("life"),l);return l;};
        for(size_t i=0;i<held.size();++i)if(action[i]=="adopt"&&untagged(i)){++copy;
#ifndef MUTANT_CASES_ASIDE_GEAR
            if(held[i].get("gear").boolean()&&joiner_.gear!="aside")continue;
#endif
            cand.push_back(i);}
        {std::set<std::string> used;
         for(size_t i:cand){for(auto& kv:cases_){const Case& c=kv.second;
             if(ended(c)||used.count(c.id)||c.holder.empty()||c.holder==me||(c.where!="porter"&&!storage(c.where))||c.hash!=uint32_t(held[i].get("hash").integer())||!lifeEq(c.life,lifeOf(i)))continue;
             used.insert(c.id);mergeSet.push_back(i);break;}}}
#ifdef MUTANT_CASES_MERGE_ALL
        mergeSet=cand;   // the mutant: merge puts aside everything
#endif
        auto act=[&](const std::string& how,const std::string& label){
            st.state="done";st.how=label;
            const auto& set=how=="order"?cand:how=="merge"?mergeSet:std::vector<size_t>{};
            if(set.empty())return;
            size_t total=0;for(auto& kv:stash_)for(auto& b:kv.second)total+=b.items.size();
            if(total+set.size()>StashMax||stash_[me].size()>=StashBatchesMax){warnings_.push_back("joiner cargo: the stash is full, nothing is put aside for "+me);st.how=label+"-refused";return;}
            Stash b;b.id="s"+std::to_string(++stashCounter_);b.generation=gen;b.how=how;b.made=now;
            for(size_t i:set){StashItem x;x.hash=uint32_t(held[i].get("hash").integer());x.life=lifeOf(i);x.amount=held[i].has("amount")?held[i].get("amount").real():0;x.where=held[i].has("where")?held[i].get("where").string():"porter";x.carrier=held[i].get("carrier").string();b.items.push_back(x);action[i]="aside";}
            st.batch=b.id;extra.set("batch",b.id);extra.set("aside",uint64_t(set.size()));stash_[me].push_back(std::move(b));};
        const std::string answer=d.get("answer").string(),before=st.batch;
        if(first){
            std::string mode=joiner_.mode;
            if(mode=="ask"){const std::string pref=d.get("prefer").string();mode=pref=="host"||pref=="order"||pref=="merge"?pref:"ask";}
#ifndef MUTANT_CASES_ASK_AUTO
#ifndef MUTANT_CASES_ASK_EMPTY
            if(mode=="ask"&&cand.empty())act("host","host");   // nothing could be put aside: there is nothing to ask
            else if(mode=="ask")st.state="pending";else act(mode,mode);
#else
            if(mode=="ask")st.state="pending";else act(mode,mode);
#endif
#else
            if(mode=="ask")act("order","order");else act(mode,mode);   // the mutant: the question is answered for the player
#endif
        }else if(st.state=="pending"){
            if(answer=="host"||answer=="order"||answer=="merge")act(answer,answer);
#ifndef MUTANT_CASES_TIMEOUT_NONE
            else if(answer=="timeout"||now-st.at>=joiner_.timeout)act(joiner_.fallback=="order"?"order":"host","timeout");
#else
            else if(answer=="timeout")act(joiner_.fallback=="order"?"order":"host","timeout");
#endif
        }else if(st.state=="done"){
            if(!answer.empty())extra.set("decided",st.how);
        }
        if(st.state=="pending"){
            auto q=json::Value::object();q.set("have",uint64_t(copy));q.set("order",uint64_t(cand.size()));q.set("merge",uint64_t(mergeSet.size()));
            q.set("seconds",std::max<int64_t>(1,joiner_.timeout-(now-st.at)));extra.set("question",q);}
        if(!first&&!before.empty()&&st.batch==before)asideAgain(me,now,held,st,action,extra);
    }
    // A put-aside the game has not confirmed: offered again, never stashed again.
    void asideAgain(const std::string& me,int64_t now,const std::vector<json::Value>& held,First& st,std::vector<std::string>& action,json::Value& extra){
        Stash* b=batchOf(me,st.batch);if(!b||b->confirmed)return;
        size_t matched=0;std::set<size_t> taken;
        for(auto& x:b->items){if(x.restored)continue;
            for(size_t i=0;i<held.size();++i)if(!taken.count(i)&&action[i]=="adopt"&&!held[i].has("id")&&!held[i].has("tag")&&uint32_t(held[i].get("hash").integer())==x.hash&&lifeEq(x.life,lifeOf(held[i]))&&
                whereOf(held[i])==x.where&&held[i].get("carrier").string()==x.carrier){taken.insert(i);action[i]="aside";++matched;break;}}
        if(!matched){b->confirmed=true;return;}   // none of them is in the game any more: it deleted them
        extra.set("batch",b->id);extra.set("aside",uint64_t(matched));
        if(now-b->made>ReplayWindow){for(auto i:taken)action[i]="adopt";dropBatch(me,b->id);st.batch.clear();extra=json::Value::object();}
    }
    // ---- The player's own things after they went on from somebody else's save (docs/design/group-story-save.md, "Keeping your own things") ----
    // `own` of a hello: {undo:[batch..], take:{batch,choice,fresh,apart,items:[{hash,life,amount,where,carrier,slot}]}}. The items are what the player had,
    // carried and stored, in the save that was replaced; `held` is what the save he goes on from has instead. Each batch is carried out once per
    // account, whole, before the answer is sent; a hello that names it again makes and stashes nothing more. While the save is still as it was
    // taken (fresh: the answer was lost, or the game ended before it saved), what is the other player's in it is the same as before, and goes again. choice: own (the copy's things are put aside),
    // both (nothing is put aside), save (his own are put away, to be fetched). fresh: this game loaded that save as it was taken; a save that
    // was played on holds things of his own as well, so nothing of it is ever put aside.
    struct OwnItem {uint32_t hash=0;std::array<double,2> life{};double amount=0;std::string where,carrier,id;int slot=0;};   // id: the case of this ledger it was, when it was one
    static std::array<double,2> lifeOf(const json::Value& e){std::array<double,2> l{};condition(e.get("life"),l);return l;}
    static std::string whereOf(const json::Value& e){return e.has("where")?e.get("where").string():"porter";}
    static std::string ownKey(const std::string& batch){return "own-"+batch;}
    static bool ownBatchOk(const std::string& b){return b.size()<=48&&generationOk(b);}
    static constexpr size_t OwnUndoMax=16;
    // A locker every game of the group has by the same name: the facility's construction id and the kind of its slot.
    static bool lockerCarrier(const std::string& c){
        if(c.size()<8||c.size()>32||c.compare(0,5,"term-")!=0)return false;
        const auto dash=c.find('-',5);if(dash==std::string::npos||dash==5||dash+1>=c.size())return false;
        for(size_t i=5;i<c.size();++i)if(i!=dash&&(c[i]<'0'||c[i]>'9'))return false;
        return true;}
    // A place whose things are one player's: on him, his vehicles, his private locker and room. The other shelves of a facility are its own.
    static bool personal(const std::string& where,const std::string& carrier){
#ifndef MUTANT_CASES_OWN_SHELVES
        return where!="shelf"||carrier=="private-room"||(lockerCarrier(carrier)&&carrier.compare(carrier.size()-3,3,"-19")==0);
#else
        (void)where;(void)carrier;return true;
#endif
    }
    static const char* ownRead(const json::Value& own,std::vector<std::string>& undo,std::vector<OwnItem>& items){
        if(!own.isObject())return "own";
        for(auto& u:own.get("undo").items()){if(!u.isString()||!ownBatchOk(u.string())||undo.size()>=OwnUndoMax)return "own";undo.push_back(u.string());}
        const auto& t=own.get("take");if(t.isNull())return nullptr;
        const auto choice=t.get("choice").string();
        if(!t.isObject()||!ownBatchOk(t.get("batch").string())||(choice!="own"&&choice!="both"&&choice!="save")||!t.get("items").isArray()||t.get("items").items().size()>OwnMax)return "own";
        for(auto& e:t.get("items").items()){
            OwnItem x;if(!e.isObject()||!e.get("hash").isInt()||e.get("hash").integer()<1||e.get("hash").integer()>0xffffffffll||!condition(e.get("life"),x.life)||(e.has("amount")&&!quantity(e.get("amount"))))return "own";
            x.hash=uint32_t(e.get("hash").integer());x.amount=e.has("amount")?e.get("amount").real():0;x.where=whereOf(e);x.carrier=e.get("carrier").string();
            if((x.where!="porter"&&!storage(x.where))||storage(x.where)!=!x.carrier.empty()||(storage(x.where)&&!carrierOk(x.carrier)))return "own";
            if(e.has("slot")){if(!e.get("slot").isInt()||e.get("slot").integer()<0||e.get("slot").integer()>255)return "own";x.slot=int(e.get("slot").integer());}
            if(e.has("id")){if(!e.get("id").isString()||!generationOk(e.get("id").string()))return "own";x.id=e.get("id").string();}
            items.push_back(x);}
        return nullptr;}
    bool backAgain(const std::string& me,const std::string& id) const {return !returned||returned(me,id);}
    // Whether this ledger ever gave a case that name (the names of world cargo and of order units are the same on every server: never his own to make).
    bool issued(const std::string& id) const {
        if(id.size()<2||id[0]!='c'||cases_.count(id)||retired_.count(id))return true;
        uint64_t n=0;for(size_t i=1;i<id.size();++i){const char c=id[i];const int d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='z'?c-'a'+10:-1;if(d<0||n>(UINT64_MAX-35)/36)return false;n=n*36+uint64_t(d);}
        return n<=counter_;}
    static std::string ownRef(const std::string& batch,size_t n){return json::Value("own:"+batch+"."+std::to_string(n)).dump();}
    // The save he had before is back, with those things in it: what this batch made for him and still is his ends, and nothing of it waits any more.
    void ownUndo(const std::string& me,const std::string& batch,int64_t now){
        const std::string prefix=json::Value("own:"+batch+".").dump();
        for(auto& kv:cases_){Case& c=kv.second;
#ifndef MUTANT_CASES_OWN_UNDO_ANYONES
            if(c.creator!=me||c.ref.compare(0,prefix.size()-1,prefix,0,prefix.size()-1)!=0||ended(c))continue;
            if(c.holder!=me&&!(c.where=="ground"&&c.owner==me))continue;   // given to a friend: theirs
#else
            if(c.creator!=me||c.ref.compare(0,prefix.size()-1,prefix,0,prefix.size()-1)!=0||ended(c))continue;
#endif
            end(c,now);}
#ifndef MUTANT_CASES_OWN_UNDO_STASH
        if(auto i=stash_.find(me);i!=stash_.end()){std::vector<std::string> ids;for(auto& b:i->second)if(b.generation==ownKey(batch))ids.push_back(b.id);for(auto& id:ids)dropBatch(me,id);}
#endif
        const auto key=std::make_pair(me,ownKey(batch));auto f=firsts_.find(key);
        if(f!=firsts_.end()){f->second.state="undone";f->second.batch.clear();}
        else if(firsts_.size()<FirstsMax)firsts_.emplace(key,First{now,"undone","",""});   // never carried out: and it never will be
    }
    // What the undone batches made and is over: the game may have read those cases a moment before, and the things in the save that is back are not them.
    json::Value ownEnded(const std::string& me,const std::vector<std::string>& undo) const {
        auto out=json::Value::array();
#ifndef MUTANT_CASES_OWN_ENDED_UNSAID
        for(auto& batch:undo){const std::string prefix=json::Value("own:"+batch+".").dump();
            for(auto& kv:cases_)if(kv.second.creator==me&&ended(kv.second)&&kv.second.ref.compare(0,prefix.size()-1,prefix,0,prefix.size()-1)==0&&out.items().size()<OwnMax)out.push(kv.first);}
#else
        (void)me;(void)undo;
#endif
        return out;}
    // false: this batch cannot be carried out here (the server keeps no more markers): the hello is answered as one without it.
    bool ownTake(const std::string& me,const json::Value& take,const std::vector<OwnItem>& items,int64_t now,const Place& here,const std::vector<json::Value>& held,
                 std::vector<std::string>& action,std::map<size_t,OwnItem>& become,json::Value& extra){
        const std::string batch=take.get("batch").string(),choice=take.get("choice").string();const auto key=std::make_pair(me,ownKey(batch));
        auto report=json::Value::object();report.set("batch",batch);
        auto seen=firsts_.find(key);
#ifndef MUTANT_CASES_OWN_TWICE
        const bool known=seen!=firsts_.end();
#else
        const bool known=false;
#endif
        if(known&&(seen->second.state!="own"||!(seen->second.how=="own"&&take.get("fresh").boolean()))){
            if(seen->second.state=="own"&&!seen->second.batch.empty())asideAgain(me,now,held,seen->second,action,extra);
            report.set("state","known");extra.set("own",report);return true;}
        if(!known&&seen==firsts_.end()){if(firsts_.size()>=FirstsMax)return false;seen=firsts_.emplace(key,First{now,"own",choice,""}).first;}
        const auto asked=[&](size_t i){return action[i]=="adopt"&&!held[i].has("id")&&!held[i].has("tag");};
        const auto same=[&](const OwnItem& x,size_t i){return x.hash==uint32_t(held[i].get("hash").integer())&&x.where==whereOf(held[i])&&x.carrier==held[i].get("carrier").string();};
        const auto amountOf=[&](size_t i){return held[i].has("amount")?held[i].get("amount").real():0.0;};
#ifndef MUTANT_CASES_OWN_FRESH
        const bool aside=choice=="own"&&take.get("fresh").boolean();
#else
        const bool aside=choice=="own";
#endif
        // The same thing in the same place in both saves stays: exactly the same first, then one that only differs in wear or amount, which becomes his.
        std::set<size_t> used;std::vector<char> there(items.size(),0);
        // What was a case of this ledger already is one still: the ledger says who has it now and the game makes it again from there. Said here is
        // only where on his body it was, which the ledger does not keep.
        auto places=json::Value::array();size_t onHim=0,shelved=0;
        const auto place=[&](const std::string& id,int slot){if(slot){auto p=json::Value::object();p.set("id",id);p.set("slot",slot);places.push(p);}};
#ifndef MUTANT_CASES_OWN_LEDGER_TWICE
        for(size_t n=0;n<items.size();++n){if(items[n].id.empty()||!issued(items[n].id))continue;
            there[n]=1;const auto c=cases_.find(items[n].id);if(c==cases_.end()||ended(c->second)||c->second.holder!=me)continue;
            if(c->second.where=="porter"){++onHim;place(c->first,items[n].slot);}else if(c->second.where=="shelf")++shelved;}
#endif
        for(int pass=0;pass<2;++pass)for(size_t n=0;n<items.size();++n){if(there[n])continue;
            for(size_t i=0;i<held.size();++i){if(used.count(i)||!asked(i)||!same(items[n],i))continue;
                const bool exact=lifeEq(items[n].life,lifeOf(held[i]))&&std::fabs(items[n].amount-amountOf(i))<=1e-3;
                if(!pass&&!exact)continue;
                used.insert(i);there[n]=1;
#ifndef MUTANT_CASES_OWN_WEAR
                if(!exact&&aside)become[i]=items[n];
#endif
                break;}}
        // A record of a save written without a server cannot tell his own things from the group's cases he had: those are here already, and stay one.
#ifndef MUTANT_CASES_OWN_SOLO
        if(take.has("apart")&&!take.get("apart").boolean())
            for(auto& kv:cases_){const Case& c=kv.second;if(ended(c)||c.holder!=me)continue;
                for(size_t n=0;n<items.size();++n)if(!there[n]&&items[n].hash==c.hash&&items[n].where==c.where&&items[n].carrier==c.carrier){there[n]=1;break;}}
#endif
        std::vector<size_t> foreign;if(aside)for(size_t i=0;i<held.size();++i)if(asked(i)&&!used.count(i)&&personal(whereOf(held[i]),held[i].get("carrier").string()))foreign.push_back(i);
        if(known){   // the same save once more: the stash and his cases are made, only the game's copy goes again
            for(size_t i:foreign)action[i]="aside";
            if(!foreign.empty()){if(!seen->second.batch.empty())extra.set("batch",seen->second.batch);extra.set("aside",uint64_t(foreign.size()));}
#ifndef MUTANT_CASES_OWN_PLACE_FORGOTTEN
            // What he wore or carried goes back to its place on his body this time too: the ledger keeps no such place, his record does.
            for(size_t n=0;n<items.size();++n){if(!items[n].slot)continue;const auto r=refs_.find({me,ownRef(batch,n)});if(r==refs_.end())continue;
                const auto c=cases_.find(r->second);if(c==cases_.end()||ended(c->second)||c->second.where!="porter"||c->second.holder!=me)continue;
                place(c->first,items[n].slot);}
#endif
            report.set("places",places);
            report.set("state","known");extra.set("own",report);return true;}
        size_t stashed=0;for(auto& kv:stash_)for(auto& b:kv.second)stashed+=b.items.size();
        const auto room=[&](size_t n){return n&&stashed+n<=StashMax&&stash_[me].size()<StashBatchesMax;};
        const auto put=[&](const char* how,bool confirmed,std::vector<StashItem> list){
            Stash b;b.id="s"+std::to_string(++stashCounter_);b.generation=ownKey(batch);b.how=how;b.made=now;b.confirmed=confirmed;stashed+=list.size();b.items=std::move(list);
            const auto id=b.id;stash_[me].push_back(std::move(b));return id;};
        // What the other save had instead of his: put aside, kept for him to fetch. The game deletes it only when it reads this answer.
        if(room(foreign.size())){std::vector<StashItem> list;
            for(size_t i:foreign){StashItem x;x.hash=uint32_t(held[i].get("hash").integer());x.life=lifeOf(held[i]);x.amount=amountOf(i);x.where=whereOf(held[i]);x.carrier=held[i].get("carrier").string();list.push_back(x);action[i]="aside";}
            const auto id=put("own",false,std::move(list));seen->second.batch=id;extra.set("batch",id);extra.set("aside",uint64_t(foreign.size()));
        }else if(!foreign.empty()){seen->second.how="own-kept";warnings_.push_back("own things: the stash is full, nothing is put aside for "+me);}
        // His own that the save does not have: made again where they were, on him or in the same locker. What was on a vehicle or in a room of
        // the other save has no place in this one and waits for him, as does everything when he plays with what the save has.
        size_t mine=0,made=0;for(auto& kv:cases_)if(!ended(kv.second)&&ownThing(kv.second))mine+=kv.second.creator==me;
        std::vector<StashItem> waits;auto given=json::Value::array();
        for(size_t n=0;n<items.size();++n){if(there[n])continue;const OwnItem& x=items[n];
            const bool placed=x.where=="porter"||(x.where=="shelf"&&lockerCarrier(x.carrier));
            if(choice=="save"||!placed||mine>=OwnMax||counter_==uint64_t(INT64_MAX)){StashItem w;w.hash=x.hash;w.life=x.life;w.amount=x.amount;w.where=x.where;w.carrier=x.carrier;w.slot=x.slot;waits.push_back(w);continue;}
            Case c;c.creator=c.owner=c.holder=me;c.where=x.where;c.carrier=x.carrier;c.hash=x.hash;c.item=0;c.life=x.life;c.amount=x.amount;c.at=here;c.ref=ownRef(batch,n);
            c.id=nextId();c.made=now;touch(c,now);cases_.emplace(c.id,c);refs_[{me,c.ref}]=c.id;++mine;++made;
            auto g=json::Value::object();g.set("case",entry(c));if(x.slot)g.set("slot",x.slot);given.push(g);}
        const size_t waiting=waits.size();if(room(waiting))put("own-waits",true,std::move(waits));
        else if(waiting)warnings_.push_back("own things: the stash is full, "+std::to_string(waiting)+" things of "+me+" could not be kept");
        report.set("state","done");for(size_t i:used)++(whereOf(held[i])=="shelf"?shelved:onHim);
        report.set("kept",uint64_t(onHim));report.set("stored",uint64_t(shelved));report.set("places",places);report.set("given",uint64_t(made));report.set("waiting",uint64_t(waiting));report.set("cases",given);extra.set("own",report);
        {Happened h;h.kind="gear";h.whom=me;h.kept=int64_t(onHim+shelved);h.made=int64_t(made);h.waiting=int64_t(waiting+foreign.size());happened_.push_back(std::move(h));}
        return true;}
    std::string nextId(){uint64_t n=++counter_;std::string id;do{id="0123456789abcdefghijklmnopqrstuvwxyz"[n%36]+id;n/=36;}while(n);return "c"+id;}
    void dropBatch(const std::string& me,const std::string& id){auto i=stash_.find(me);if(i==stash_.end())return;auto& v=i->second;v.erase(std::remove_if(v.begin(),v.end(),[&](const Stash& b){return b.id==id;}),v.end());if(v.empty())stash_.erase(i);}
    // The game says it deleted the items of a batch: they may now be given back.
    Answer confirm(const std::string& me,const json::Value& d){
        Stash* b=batchOf(me,d.get("batch").string());if(!b)return error(404,"batch");
        if(!b->confirmed){b->confirmed=true;++version_;}
        Answer a;a.body=json::Value::object();a.body.set("format",1);a.body.set("confirmed",true);return a;}
    // Gives the account's stashed items back: each becomes a case on their porter (the game makes the item the way it makes any case
    // the ledger gives it), with the condition and amount it had; what lay in a locker goes back into that locker, and what he wore or carried is
    // named with its place on his body. Only batches the game confirmed deleting; never more than were stashed.
    // d may name one batch and which of its things (from 1): only those.
    Answer restore(const std::string& me,int64_t now,const Lookup& lookup,const json::Value& d={}){
        const auto only=d.get("batch").string();std::set<int64_t> chosen;
        if(d.has("items")){if(only.empty()||!d.get("items").isArray()||d.get("items").items().empty()||d.get("items").items().size()>OwnMax)return error(400,"items");
            for(auto& n:d.get("items").items()){if(!n.isInt()||n.integer()<1)return error(400,"items");chosen.insert(n.integer());}}
        if(!only.empty()&&!batchOf(me,only))return error(404,"batch");
        size_t made=0,stored=0,left=0,waiting=0,mine=0,live=0,owned=0;for(auto& kv:cases_){const Case& c=kv.second;if(counted(c)){++live;mine+=c.creator==me;}else if(!ended(c)&&ownThing(c))owned+=c.creator==me;}
        const Place here=lookup?lookup(me,"porter",""):Place{};
        auto list=json::Value::array(),places=json::Value::array();auto it=stash_.find(me);
        if(it!=stash_.end()){
            for(auto b=it->second.begin();b!=it->second.end();){
                if(!only.empty()&&b->id!=only){++b;continue;}
#ifndef MUTANT_CASES_RESTORE_UNCONFIRMED
                if(!b->confirmed){for(auto& x:b->items)waiting+=!x.restored;++b;continue;}
#endif
                size_t idx=0;
                for(auto& x:b->items){++idx;if(x.restored)continue;
#ifndef MUTANT_CASES_RESTORE_CHOSEN
                    if(!chosen.empty()&&!chosen.count(int64_t(idx)))continue;
#endif
                    // What a catch-up put aside or kept waiting stays a thing of that catch-up: undone, it ends with it (live gs21: nine things twice).
#ifndef MUTANT_CASES_RESTORE_OUTLIVES_UNDO
                    const bool own=(b->how=="own"||b->how=="own-waits")&&b->generation.compare(0,4,"own-")==0;
#else
                    const bool own=false;
#endif
                    if((own?owned>=OwnMax:mine>=PerPlayer||live>=MaxCases)||counter_==uint64_t(INT64_MAX)){++left;continue;}
                    Case c;c.creator=c.owner=me;c.where="porter";c.holder=me;c.hash=x.hash;c.item=0;c.life=x.life;c.amount=x.amount;c.at=here;
#ifndef MUTANT_CASES_RESTORE_LOCKER
                    if(x.where=="shelf"&&lockerCarrier(x.carrier)){c.where="shelf";c.carrier=x.carrier;++stored;}
#endif
                    c.ref=json::Value((own?"own:"+b->generation.substr(4)+".":"restore:")+b->id+"."+std::to_string(idx)).dump();
                    c.id=nextId();c.made=now;seen_[me]=now;touch(c,now);cases_.emplace(c.id,c);refs_[{me,c.ref}]=c.id;
#ifndef MUTANT_CASES_RESTORE_TWICE
                    x.restored=true;
#endif
                    tell("fetched",me,me,c);
                    ++made;if(own)++owned;else{++mine;++live;}list.push(entry(c));if(x.slot&&c.where=="porter"){auto p=json::Value::object();p.set("id",c.id);p.set("slot",x.slot);places.push(p);}}
                bool all=std::all_of(b->items.begin(),b->items.end(),[](const StashItem& x){return x.restored;});
                if(all)b=it->second.erase(b);else ++b;}
            if(it->second.empty())stash_.erase(it);}
        if(made){for(auto& kv:firsts_)if(kv.first.first==me&&!kv.second.batch.empty()&&!batchOf(me,kv.second.batch))kv.second.batch.clear();++version_;}
        Answer a;a.body=json::Value::object();a.body.set("format",1);a.body.set("restored",uint64_t(made));a.body.set("stored",uint64_t(stored));a.body.set("remaining",uint64_t(left));a.body.set("waiting",uint64_t(waiting));a.body.set("cases",list);a.body.set("places",places);return a;}
    static bool cameBack(const std::string& ref){return ref.compare(0,8,"restore:")==0||(ref.compare(0,4,"own:")==0&&std::count(ref.begin(),ref.end(),'.')>=2);}
    // Things he fetched by mistake wait again. Only what came from there, and only while it is his and with him or in his locker.
    Answer aside(const std::string& me,const json::Value& d,int64_t now){
        const auto& ids=d.get("ids");if(!ids.isArray()||ids.items().empty()||ids.items().size()>PerPlayer)return error(400,"ids");
        std::map<std::string,std::vector<StashItem>> back;std::vector<Case*> over;std::set<std::string> named;
        for(auto& v:ids.items()){auto i=cases_.find(v.string());if(i==cases_.end())return error(404,"missing");
            Case& c=i->second;if(!named.insert(c.id).second)return error(400,"ids");
            const auto ref=json::parse(c.ref).string();const bool restored=cameBack(ref)&&ref[0]=='r',own=cameBack(ref)&&!restored;
#ifndef MUTANT_CASES_ASIDE_ANYONES
            if(c.creator!=me||c.holder!=me||!(c.where=="porter"||c.where=="shelf"))return error(403,"not-yours",&c);
#endif
#ifndef MUTANT_CASES_ASIDE_ANYTHING
            if(!restored&&!own)return error(403,"not-fetched",&c);
#endif
            // What belongs to a catch-up goes back to it: undone, it ends with it.
            back[own?ownKey(ref.substr(4,ref.find('.')-4)):"back"].push_back(thingOf(c));over.push_back(&c);}
        size_t total=0;for(auto& kv:stash_)for(auto& b:kv.second)total+=b.items.size();
        if(total+over.size()>StashMax||stash_[me].size()+back.size()>StashBatchesMax)return error(429,"caps");
        for(auto* c:over){tell("aside",me,me,*c);end(*c,now);}
        for(auto& [from,items]:back)wait(me,std::move(items),from,from=="back"?"back":"own-waits",now);
        Answer a;a.body=json::Value::object();a.body.set("format",1);a.body.set("aside",uint64_t(over.size()));return a;}
public:
    // What waits for him, thing by thing, as restore names them.
    // His things that are not with him: somebody has them, they lie somewhere, or a MULE took them. And the cases of orders, whoever carries them: his game
    // knows which of those orders are his too. The latest first.
    std::vector<const Case*> elsewhere(const std::string& me) const {std::vector<const Case*> out;
        for(auto& [id,c]:cases_){(void)id;if(ended(c)||c.where=="lost"||c.job||(c.holder==me&&c.where!="mule"&&c.where!="post"))continue;
#ifndef MUTANT_CASES_ELSEWHERE_ANYONES
            if(c.owner!=me&&c.unit<0)continue;
#endif
            out.push_back(&c);}
        std::stable_sort(out.begin(),out.end(),[](auto* a,auto* b){return a->changed>b->changed;});if(out.size()>200)out.resize(200);
        return out;}
    // What he fetched and still has: the cases that may be put aside again.
    json::Value fetched(const std::string& me) const {auto out=json::Value::array();
        for(auto& [id,c]:cases_)if(c.creator==me&&c.holder==me&&(c.where=="porter"||c.where=="shelf")
#ifndef MUTANT_CASES_FETCHED_ANYTHING
            &&!c.ref.empty()&&cameBack(json::parse(c.ref).string())
#endif
            )out.push(id);
        return out;}
    json::Value waiting(const std::string& me,int64_t now) const {
        auto out=json::Value::array();const auto* v=stashOf(me);if(!v)return out;
        for(auto& b:*v){auto e=json::Value::object(),items=json::Value::array();size_t n=0;
            for(auto& x:b.items){++n;if(x.restored)continue;
                auto i=json::Value::object();i.set("n",uint64_t(n));i.set("hash",x.hash);auto life=json::Value::array();for(auto l:x.life)life.push(l);i.set("life",life);i.set("amount",x.amount);i.set("where",x.where);if(!x.carrier.empty())i.set("carrier",x.carrier);if(x.slot)i.set("slot",x.slot);items.push(i);}
            if(items.items().empty())continue;
            e.set("batch",b.id);e.set("how",b.how);e.set("ago",std::max<int64_t>(0,now-b.made));e.set("ready",b.confirmed);e.set("items",items);out.push(e);}
        return out;}
private:
    static bool generationOk(const std::string& g){return !g.empty()&&g.size()<=64&&std::all_of(g.begin(),g.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='.'||c=='_'||c==':'||c=='-';});}
    struct MuleRound {uint32_t next=0;int64_t restock=0;uint64_t stamp=0;uint32_t item=0;double amount=0;};   // stamp: the version of its last change, for the feed
    static json::Value muleEntry(const std::string& uuid,const MuleRound& r,int64_t now){
        auto e=json::Value::object();e.set("uuid",uuid);e.set("round",r.next);e.set("restock_in",std::max<int64_t>(0,r.restock-now));
        if(r.item){e.set("item",r.item);e.set("amount",r.amount);}
        return e;}
    static Answer muleAnswer(int status,const char* code,const std::string& uuid,const MuleRound& r,int64_t now){
        auto a=error(status,code);a.body.set("mule",muleEntry(uuid,r,now));return a;}
    std::map<std::string,MuleRound> mules_;
    std::map<std::string,Case> cases_,retired_;
    std::map<std::pair<std::string,std::string>,std::string> refs_;
    std::map<std::string,int64_t> seen_,giving_;
    struct In { uint32_t run=0;int64_t at=0;bool idle=false; };   // at: when he named it last; idle: not for JobIdleSeconds
    // A run of a job: when it was started (its starter's game says so), and which of its crates have been made: the case of each.
    struct JobRun { int64_t start=0;std::string by;std::map<uint32_t,std::string> crates; };
    std::map<uint32_t,JobRun> runs_;
    std::map<std::string,In> in_;int64_t since_=0;   // who is in which run of a job; since_: this server's first upkeep (neither is saved: after a restart everyone has JobOverSeconds to name his again)
    std::deque<std::pair<std::string,uint64_t>> removed_;
    uint64_t counter_=0,version_=0,floor_=0;
    std::vector<std::string> warnings_;uint8_t warned_=0;
    std::vector<Happened> happened_;
    static StashItem thingOf(const Case& c){StashItem x;x.hash=c.hash;x.life=c.life;x.amount=c.amount;x.where=storage(c.where)?c.where:"porter";x.carrier=storage(c.where)?c.carrier:std::string();return x;}
    // A job's own crates are the run's business, not somebody's cargo. Called while the case still is what it was.
    void tell(const char* kind,const std::string& by,const std::string& whom,const Case& c){
        if(c.job||whom.empty())return;
        Happened h;h.kind=kind;h.by=by;h.whom=whom;h.id=c.id;h.mission=c.mission;h.thing=thingOf(c);happened_.push_back(std::move(h));}
    void warn(uint8_t bit,const char* text){if(!(warned_&bit)){warned_|=bit;warnings_.push_back(text);}}
    template<class F> void pruneDone(size_t count,size_t most,F pred){
        if(count<=most)return;
        std::vector<std::pair<int64_t,std::string>> done;for(auto& kv:cases_)if(pred(kv.second))done.push_back({kv.second.changed,kv.first});
        std::sort(done.begin(),done.end());
        for(size_t i=0;i+most<done.size();++i){removed_.push_back({done[i].second,++version_});cases_.erase(done[i].second);
            if(removed_.size()>GoneMax){floor_=removed_.front().second;removed_.pop_front();}}
        warn(8,"world cargo: more ended cases than the done set keeps; the oldest are forgotten");
    }
    void trimRetired(){
#ifndef MUTANT_CASES_RETIRED_UNBOUNDED
        if(retired_.size()<=RetiredMax)return;
        std::vector<std::pair<uint64_t,std::string>> byAge;for(auto& kv:retired_)byAge.push_back({kv.second.stamp,kv.first});
        std::sort(byAge.begin(),byAge.end());
        for(size_t i=0;i+RetiredMax<byAge.size();++i)retired_.erase(byAge[i].second);
        warn(4,"world cargo: more retired map ids than the server keeps; the oldest are forgotten");
#endif
    }
    size_t worldMade(const std::string& me) const {size_t n=0;for(auto& kv:cases_)if(world(kv.second)&&!ended(kv.second)&&kv.second.creator==me)++n;return n;}
    [[noreturn]] static void bad(){throw std::runtime_error("world file: bad cases");}
    static bool storage(const std::string& w){return w=="vehicle"||w=="cart"||w=="shelf";}
    static bool carrierOk(const std::string& c){return !c.empty()&&c.size()<=64&&std::all_of(c.begin(),c.end(),[](unsigned char ch){return ch>=32&&ch<127;});}
    static bool localCarrier(const std::string& c){
        if(c.empty()||c.size()>7)return false;
        uint32_t n=0;for(char ch:c){if(ch<'0'||ch>'9')return false;n=n*10+unsigned(ch-'0');}return n<0x1fffff;}
    static bool validWhere(const std::string& w){return w=="mule"||w=="post"||w=="ground"||w=="porter"||w=="vehicle"||w=="cart"||w=="shelf"||w=="locker"||w=="delivered"||w=="lost"||w=="gone";}
    // A MULE post's carrier text (the mod's worldpost naming): post-<construction id>-<slot kind>, both decimal.
    static bool postCarrier(const std::string& c){
        if(c.size()<8||c.size()>32||c.compare(0,5,"post-")!=0)return false;
        const auto dash=c.find('-',5);if(dash==std::string::npos||dash==5||dash+1>=c.size())return false;
        for(size_t i=5;i<c.size();++i)if(i!=dash&&(c[i]<'0'||c[i]>'9'))return false;
        return true;}
    static bool numeric(const json::Value& v){return (v.isInt()||v.kind()==json::Value::Real)&&std::isfinite(v.real())&&std::fabs(v.real())<=1e7;}
    static bool quantity(const json::Value& v){return numeric(v)&&v.real()>=0&&v.real()<=1e6;}
    static bool place(const json::Value& d,Place& p){
        if(!numeric(d.get("x"))||!numeric(d.get("y"))||!numeric(d.get("z"))||!d.get("area").isInt()||d.get("area").integer()<0||d.get("area").integer()>65535||(d.has("yaw")&&!numeric(d.get("yaw"))))return false;
        p.x=d.get("x").real();p.y=d.get("y").real();p.z=d.get("z").real();p.yaw=d.get("yaw").real();p.area=d.get("area").integer();p.known=true;return true;}
    static bool near(const Place& a,const Place& b,double r){return a.known&&b.known&&a.area==b.area&&(a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+(a.z-b.z)*(a.z-b.z)<=r*r;}
    static bool condition(const json::Value& v,std::array<double,2>& life){if(!v.isArray()||v.items().size()!=2||!numeric(v.items()[0])||!numeric(v.items()[1]))return false;life={v.items()[0].real(),v.items()[1].real()};return true;}
    static bool hashes(const json::Value& v,Case& c){for(auto k:{"hash","item"})if(!v.get(k).isInt()||v.get(k).integer()<(std::string(k)=="hash"?1:0)||v.get(k).integer()>0xffffffffll)return false;c.hash=uint32_t(v.get("hash").integer());c.item=uint32_t(v.get("item").integer());return true;}
    static bool refOk(const json::Value& v){return (v.isInt()&&v.integer()>=0)||(v.isString()&&!v.string().empty()&&v.string().size()<=64);}
    void touch(Case& c,int64_t now){c.changed=now;c.stamp=++version_;}
    static void clearLease(Case& c){c.lease.clear();c.until=0;}
    void end(Case& c,int64_t now){c.where="gone";c.holder.clear();c.carrier.clear();c.custodian.clear();c.placedBy.clear();c.destroyed.clear();c.dropped=false;clearLease(c);touch(c,now);}
    bool othersIn(uint32_t run,const std::string& but) const {for(auto& i:in_)if(i.second.run==run&&i.first!=but)return true;return false;}
    // What `me` has of that run's crates lies where he was last. away: he may be back (JobIdleSeconds), and then it is his again.
    void lay(const std::string& me,uint32_t run,bool away,int64_t now){
        for(auto& kv:cases_){Case& c=kv.second;if(c.job!=run)continue;
#ifndef MUTANT_CASES_JOB_MULE_KEEPS
            // On a MULE that ran in his game: nobody else's game has it, so it lies where he last said the MULE was.
            if(c.where=="mule"&&c.custodian==me){c.where="ground";c.holder.clear();c.custodian.clear();c.placedBy.clear();c.dropped=false;clearLease(c);touch(c,now);continue;}
#endif
            if(c.holder!=me||!(c.where=="porter"||storage(c.where)))continue;
            c.where="ground";c.holder.clear();c.carrier.clear();c.placedBy=away?me:std::string();c.dropped=away;clearLease(c);touch(c,now);}}
    // `me` is out of run `was`: with the last one out its crates go; the others in it get what he carried.
    void left(const std::string& me,uint32_t was,int64_t now){
        bool others=othersIn(was,me);
#ifdef MUTANT_CASES_JOB_FIRST_OUT
        others=false;   // the mutant: the first one out takes the crates of all with him
#endif
        if(!others){runs_.erase(was);for(auto& kv:cases_)if(kv.second.job==was&&!ended(kv.second))end(kv.second,now);return;}
#ifndef MUTANT_CASES_JOB_TAKEN_ALONG
        lay(me,was,false,now);
#endif
        }
    static Answer error(int status,const char* code,const Case* c=nullptr){Answer a;a.status=status;a.body=json::Value::object();a.body.set("format",1);a.body.set("code",code);if(c)a.body.set("case",entry(*c));return a;}
    // existing: a make that answered a case already there (idempotent by ref or by a unit's id), so the caller knows it is not his own new case.
    static Answer done(const Case& c,bool existing=false){Answer a;a.body=json::Value::object();a.body.set("format",1);a.body.set("case",entry(c));if(existing)a.body.set("existing",true);return a;}
    // A story unit's id: u<mission>.<unit>, the mission's static id in decimal (1..2^32-1) and the unit 0..63, no leading zeros.
    static bool storyId(const std::string& id,int64_t& mission,int& unit){
        if(id.size()<4||id.size()>16||id[0]!='u')return false;
        const auto dot=id.find('.');if(dot==std::string::npos||dot<2||dot>11||id.size()-dot-1<1||id.size()-dot-1>2)return false;
        const auto m=id.substr(1,dot-1),u=id.substr(dot+1);
        if(m[0]=='0'||(u.size()>1&&u[0]=='0')){return false;}
        int64_t mv=0;for(char ch:m){if(ch<'0'||ch>'9')return false;mv=mv*10+(ch-'0');}
        int uv=0;for(char ch:u){if(ch<'0'||ch>'9')return false;uv=uv*10+(ch-'0');}
        if(mv<1||mv>0xffffffffll||uv>63){return false;}
        mission=mv;unit=uv;return true;}
    Answer makeUnit(const std::string& me,const json::Value& d,int64_t now){
        const auto id=d.get("id").string();int64_t mission=0;int unit=0;
        if(me.empty()||!storyId(id,mission,unit))return error(400,"id");
#ifndef MUTANT_CASES_UNIT_MISSION_UNCHECKED
        if(!d.get("mission").isInt()||d.get("mission").integer()!=mission||(d.has("unit")&&(!d.get("unit").isInt()||d.get("unit").integer()!=unit)))return error(400,"mission");
#endif
#ifndef MUTANT_CASES_UNIT_MAKE_NOT_IDEMPOTENT
        if(auto old=find(id))return done(*old,true);   // the first game to report a unit makes it; everyone else is told what it is
#endif
        Case c;c.id=id;c.creator=c.owner=me;c.ref=json::Value(id).dump();c.where=d.get("where").string();c.mission=mission;c.unit=unit;
        if(!hashes(d,c)||!condition(d.get("life"),c.life)||!place(d,c.at)||(c.where!="ground"&&c.where!="porter"))return error(400,"case");
        for(auto k:{"flags","type"})if(d.has(k)&&(!d.get(k).isInt()||d.get(k).integer()<0||d.get(k).integer()>255))return error(400,k);
        c.flags=uint8_t(d.get("flags").integer());c.type=uint8_t(d.get("type").integer());
        if(d.has("amount")){if(!quantity(d.get("amount")))return error(400,"amount");c.amount=d.get("amount").real();}
        size_t mine=0,live=0;for(auto& kv:cases_)if(counted(kv.second)){++live;mine+=kv.second.creator==me;}
        if(mine>=PerPlayer||live>=MaxCases)return error(429,"caps");
        if(c.where=="porter"){c.holder=me;seen_[me]=now;}c.made=now;touch(c,now);cases_[id]=c;return done(c);
    }
    // Generated lost cargo's id: g<generator>.<round>, both decimal without leading zeros, the generator's UniqueId 1..2^32-1 and the
    // round (the generator's seed when the item was made) 0..2^32-1.
    static bool generatedId(const std::string& id){
        if(id.size()<4||id.size()>24||id[0]!='g')return false;
        const auto dot=id.find('.');if(dot==std::string::npos||dot<2||dot>11)return false;
        const auto a=id.substr(1,dot-1),b=id.substr(dot+1);
        if(b.empty()||b.size()>10||(a[0]=='0')||(b.size()>1&&b[0]=='0'))return false;
        int64_t av=0,bv=0;for(char ch:a){if(ch<'0'||ch>'9')return false;av=av*10+(ch-'0');}for(char ch:b){if(ch<'0'||ch>'9')return false;bv=bv*10+(ch-'0');}
        return av>=1&&av<=0xffffffffll&&bv<=0xffffffffll;}
    // The first game whose porter takes (or sets down) the generated item makes its case; every other game is told what it is. Never
    // refused for a count: a claim must always be answered, or two porters would each keep the item.
    Answer makeGenerated(const std::string& me,const json::Value& d,int64_t now){
        const auto id=d.get("id").string();
        if(me.empty()||!(generatedId(id)||mapId(id)))return error(400,"id");
        if(auto old=retired_.find(id);old!=retired_.end())return done(old->second,true);
#ifndef MUTANT_CASES_WORLD_MAKE_NOT_IDEMPOTENT
        if(auto old=find(id))return done(*old,true);
#endif
        Case c;c.id=id;c.creator=c.owner=me;c.ref=json::Value(id).dump();c.where=d.get("where").string();
        if(!hashes(d,c)||!condition(d.get("life"),c.life)||!place(d,c.at)||(c.where!="ground"&&c.where!="porter"))return error(400,"case");
        if(d.has("amount")){if(!quantity(d.get("amount")))return error(400,"amount");c.amount=d.get("amount").real();}
#ifndef MUTANT_CASES_WORLD_PER_PLAYER_UNCAPPED
        if(worldMade(me)>=WorldPerPlayer){warn(1,"world cargo: one player claimed the most generated, map and MULE cases a server keeps for one; their further claims are refused");return error(429,"caps");}
#endif
        if(c.where=="porter"){c.holder=me;seen_[me]=now;}c.made=now;touch(c,now);cases_[id]=c;return done(c);
    }
    static bool muleUuid(const std::string& s){return s.size()==32&&s.find_first_not_of("0123456789abcdef")==std::string::npos&&s.find_first_not_of('0')!=std::string::npos;}
    static bool muleId(const std::string& id,std::string& uuid,uint32_t& round){
        if(id.size()<35||id.size()>44||id[0]!='m'||id[33]!='.')return false;
        uuid=id.substr(1,32);auto k=id.substr(34);if(!muleUuid(uuid)||k.empty()||k.size()>10||(k.size()>1&&k[0]=='0'))return false;
        uint64_t n=0;for(char c:k){if(c<'0'||c>'9')return false;n=n*10+unsigned(c-'0');}if(n>=0xffffffffull)return false;round=uint32_t(n);return true;}
    // fix names an untouched MULE round, not a case. item is its catalogue name hash (a make's hash).
    Answer fixMule(const std::string& me,const json::Value& d,int64_t now){
        std::string uuid;uint32_t round=0;if(me.empty()||!muleId(d.get("id").string(),uuid,round))return error(400,"id");
        if(!d.get("item").isInt()||d.get("item").integer()<1||d.get("item").integer()>0xffffffffll||!quantity(d.get("amount")))return error(400,"item");
        auto it=mules_.find(uuid);MuleRound r=it==mules_.end()?MuleRound{}:it->second;
#ifndef MUTANT_CASES_MULE_FIX_ROUND
        if(round!=r.next||now<r.restock||find(d.get("id").string()))return muleAnswer(409,"mule-round",uuid,r,now);
#endif
#ifndef MUTANT_CASES_MULE_FIX_OVERWRITE
        if(r.item)return muleAnswer(r.item==uint32_t(d.get("item").integer())&&r.amount==d.get("amount").real()?200:409,"mule-fixed",uuid,r,now);
#endif
        if(it==mules_.end()&&mules_.size()>=MulesMax){warn(2,"world cargo: the server keeps no more MULE round counters; claims for a new MULE are refused");return error(429,"caps");}
        r.item=uint32_t(d.get("item").integer());r.amount=d.get("amount").real();r.stamp=++version_;mules_[uuid]=r;
        return muleAnswer(200,"mule-fixed",uuid,r,now);
    }
    Answer makeMule(const std::string& me,const json::Value& d,int64_t now,int64_t minutes){
        std::string uuid;uint32_t round=0;const auto id=d.get("id").string();
        if(me.empty()||!muleId(id,uuid,round))return error(400,"id");
        if(auto old=find(id))return done(*old,true);
        const auto it=mules_.find(uuid);const MuleRound current=it==mules_.end()?MuleRound{}:it->second;(void)current;(void)minutes;
#ifndef MUTANT_CASES_MULE_ROUND
        if(round!=current.next||now<current.restock)return error(409,"mule-round");
#endif
        Case c;c.id=id;c.creator=c.owner=me;c.ref=json::Value(id).dump();c.where=d.get("where").string();
        if(!hashes(d,c)||!condition(d.get("life"),c.life)||!place(d,c.at)||c.where!="porter")return error(400,"case");
        if(d.has("amount")){if(!quantity(d.get("amount")))return error(400,"amount");c.amount=d.get("amount").real();}
#ifndef MUTANT_CASES_WORLD_PER_PLAYER_UNCAPPED
        if(worldMade(me)>=WorldPerPlayer){warn(1,"world cargo: one player claimed the most generated, map and MULE cases a server keeps for one; their further claims are refused");return error(429,"caps");}
#endif
#ifndef MUTANT_CASES_MULES_UNBOUNDED
        if(it==mules_.end()&&mules_.size()>=MulesMax){warn(2,"world cargo: the server keeps no more MULE round counters; claims for a new MULE are refused");return error(429,"caps");}
#endif
        c.holder=me;seen_[me]=now;c.made=now;touch(c,now);cases_[id]=c;
#ifndef MUTANT_CASES_MULE_NO_ADVANCE
#ifdef MUTANT_CASES_MULE_FIX_RESTOCK
        mules_[uuid]={round+1,now+minutes*60,c.stamp,current.item,current.amount};
#else
        mules_[uuid]={round+1,now+minutes*60,c.stamp};
#endif
#endif
        return done(c);
    }
    // Whoever set a case down may say its place again while it lies there, within PlaceAgain of the first and not leased by another.
    static bool placedAgain(const Case& c,const std::string& me,const json::Value& d){
        Place p;if(c.where!="ground"||d.get("where").string()!="ground"||!place(d,p)||!(c.lease.empty()||c.lease==me))return false;
#ifndef MUTANT_CASES_PLACE_AGAIN_ANYONE
        if(c.placedBy!=me)return false;
#endif
#ifndef MUTANT_CASES_PLACE_AGAIN_FAR
        if(!near(c.at,p,PlaceAgain))return false;
#endif
        return true;}
    Answer make(const std::string& me,const json::Value& d,int64_t now,int64_t muleRestockMinutes){
        if(d.has("id")&&d.get("id").string().substr(0,1)=="m")return makeMule(me,d,now,muleRestockMinutes);
        if(d.has("id"))return (d.get("id").string().substr(0,1)=="g"||d.get("id").string().substr(0,1)=="w")?makeGenerated(me,d,now):makeUnit(me,d,now);
        if(!refOk(d.get("ref")))return error(400,"ref");
        const auto key=std::make_pair(me,d.get("ref").dump());
#ifndef MUTANT_CASES_MAKE_NOT_IDEMPOTENT
        auto old=refs_.find(key);if(old!=refs_.end()){auto c=find(old->second);if(c)return done(*c,true);return error(404,"pruned");}
#endif
        Case c;c.creator=c.owner=me;c.ref=d.get("ref").dump();c.where=d.get("where").string();
        if(!runOf(d,c))return error(400,"job");
        if(c.job){playing(me,c.job,d.get("start").integer(0),now);
            // Each crate of a job once in a run: whoever comes second has the first one's, and one that is gone is not made again.
#ifndef MUTANT_CASES_CRATE_TWICE
            if(c.crate){auto& made=runs_[c.job].crates;const auto i=made.find(c.crate);
                if(i!=made.end()){const Case* o=find(i->second);return o&&!ended(*o)?done(*o,true):error(409,"crate-gone");}}
#endif
        }
        if(me.empty()||!hashes(d,c)||!condition(d.get("life"),c.life)||!place(d,c.at)||(c.where!="ground"&&c.where!="porter")||(d.has("mission")&&(!d.get("mission").isInt()||d.get("mission").integer()<0)))return error(400,"case");
        if(d.has("amount")){if(!quantity(d.get("amount")))return error(400,"amount");c.amount=d.get("amount").real();}
        c.mission=d.get("mission").integer();size_t mine=0,live=0;for(auto& kv:cases_)if(counted(kv.second)){++live;mine+=kv.second.creator==me;}
        if(mine>=PerPlayer||live>=MaxCases||counter_==uint64_t(INT64_MAX))return error(429,"caps");
        uint64_t n=++counter_;std::string id;do{id="0123456789abcdefghijklmnopqrstuvwxyz"[n%36]+id;n/=36;}while(n);c.id="c"+id;
        if(c.where=="porter"){c.holder=me;seen_[me]=now;}else c.placedBy=me;c.made=now;touch(c,now);cases_.emplace(c.id,c);refs_[key]=c.id;if(c.crate)runs_[c.job].crates[c.crate]=c.id;return done(c);
    }
    // The run of a job a new case is of, and which of its crates: both or neither, or a run alone (false: not to be read).
    static bool runOf(const json::Value& d,Case& c){
        if(!d.has("job"))return !d.has("crate")&&!d.has("start");
        const auto& n=d.get("job");if(!n.isInt()||n.integer()<1||n.integer()>0xffffffffll||(d.has("start")&&(!d.get("start").isInt()||d.get("start").integer()<0)))return false;c.job=uint32_t(n.integer());
        if(d.has("crate")){const auto& k=d.get("crate");if(!k.isInt()||k.integer()<1||k.integer()>CratesMax)return false;c.crate=uint32_t(k.integer());}
        return true;}
    // Condition. The holder reports his porter cases (condition and amount). A case on the ground may be worn down by any
    // signed-in player near it: neither value (its container, what is in it) may go up; an entry that is not lower is
    // skipped (the answer carries the stored case), so it never fails the holder's entries. A porter case that is not
    // the sender's, a missing case or a malformed entry fails the whole batch before anything changes.
    Answer life(const std::string& me,const json::Value& d,int64_t now){
        if(!d.get("cases").isArray()||d.get("cases").items().size()>PerPlayer)return error(400,"life");
        // Validate the whole batch before making any change.
        for(auto& e:d.get("cases").items()){auto c=find(e.get("id").string());std::array<double,2> a{};if(!c)return error(404,"missing");if(!(c->where=="ground"||(c->where=="porter"&&c->holder==me)))return error(403,"not-yours",c);if(!condition(e.get("life"),a))return error(400,"life");if(e.has("amount")&&!quantity(e.get("amount")))return error(400,"amount");}
        auto list=json::Value::array();for(auto& e:d.get("cases").items()){Case& c=cases_.at(e.get("id").string());std::array<double,2> a{};condition(e.get("life"),a);
            const bool ground=c.where=="ground";
#ifndef MUTANT_CASES_GROUND_LIFE_RAISED
            if(ground&&(a[0]>c.life[0]||a[1]>c.life[1]||a==c.life)){list.push(entry(c));continue;}
#endif
            const double amount=ground||!e.has("amount")?c.amount:e.get("amount").real();
            if((c.lastLife<0||now-c.lastLife>=LifeSeconds)&&(a!=c.life||amount!=c.amount)){c.life=a;c.amount=amount;c.lastLife=now;touch(c,now);}list.push(entry(c));}
        Answer a;a.body=json::Value::object();a.body.set("format",1);a.body.set("cases",list);return a;
    }
    // The copies that lie in the caller's world as his save has it, each named as the case it was when he played last (docs/design/case-ledger.md,
    // "Copies in a save"). `keep`: it lies there still (its case comes with the answer: it may lie elsewhere now), or it is none of this ledger's.
    // `remove`: somebody has it, or it is over; the copy would be a second one.
    json::Value lying(const std::string& me,const json::Value& list,int64_t now){
        auto out=json::Value::array();
        for(size_t i=0;i<list.items().size();++i){const auto& e=list.items()[i];const auto id=e.get("id").string();const uint32_t hash=uint32_t(e.get("hash").integer());
            auto a=json::Value::object();a.set("i",uint64_t(i));const char* what="keep";
#ifndef MUTANT_CASES_LYING_ANY_BOOK
            const bool ours=!book.empty()&&e.get("book").string()==book;
#else
            const bool ours=true;
#endif
            const auto found=ours?cases_.find(id):cases_.end();
            if(ours&&(found==cases_.end()||over(found->second))&&e.get("ended").boolean()){if(!backAgain(me,id))what="remove";}
            else if(ours&&found==cases_.end()){
                // Forgotten: a case is kept some minutes after its end, its number is never given again.
#ifndef MUTANT_CASES_LYING_FORGOTTEN_KEPT
                if(id.size()>1&&id[0]=='c'&&issued(id))what="remove";
#endif
            }else if(found!=cases_.end()&&found->second.hash==hash){Case& c=found->second;
#ifndef MUTANT_CASES_LYING_CARRIED_REMOVED
                // He had picked it up since that save: in the world he plays on from it lies where the save has it.
                if(c.where=="porter"&&c.holder==me&&c.unit<0){Place p;if(place(e,p)){c.where="ground";c.holder.clear();c.carrier.clear();c.dropped=false;c.at=p;clearLease(c);touch(c,now);}}
#endif
#ifndef MUTANT_CASES_LYING_TAKEN_KEPT
                if(c.where!="ground")what="remove";
#endif
                a.set("case",entry(c));}
            a.set("do",what);out.push(a);}
        return out;}
    Answer hello(const std::string& me,const json::Value& d,int64_t now,const Lookup& lookup){
        if(!d.get("held").isArray()||d.get("held").items().size()>(d.has("own")?OwnMax:PerPlayer))return error(400,"held");
        const auto& held=d.get("held").items();
        for(auto& e:held){std::array<double,2> values{};if(!e.isObject()||!e.get("hash").isInt()||e.get("hash").integer()<=0||e.get("hash").integer()>0xffffffffll||!condition(e.get("life"),values))return error(400,"held");
            if(e.has("where")&&(e.get("where").string()!="porter"&&!storage(e.get("where").string())))return error(400,"held");
            if(storage(e.get("where").string())&&!carrierOk(e.get("carrier").string()))return error(400,"carrier");
            if(e.has("amount")&&!quantity(e.get("amount")))return error(400,"amount");
            if(e.has("was")&&(!e.get("was").isString()||!e.get("book").isString()))return error(400,"held");}
        if(d.has("lying")){if(!d.get("lying").isArray()||d.get("lying").items().size()>PerPlayer)return error(400,"lying");
            for(auto& e:d.get("lying").items()){Place p;if(!e.isObject()||!e.get("id").isString()||!e.get("book").isString()||!e.get("hash").isInt()||e.get("hash").integer()<=0||e.get("hash").integer()>0xffffffffll||!place(e,p))return error(400,"lying");}}
        std::vector<std::string> undo;std::vector<OwnItem> own;
        if(d.has("own"))if(const char* why=ownRead(d.get("own"),undo,own))return error(400,why);
        // The run he is in, named here too: a hello after a load comes before his next read, and a game that starts again is in none.
        if(d.has("job")){const auto& n=d.get("job");if(!n.isInt()||n.integer()<0||n.integer()>0xffffffffll)return error(400,"job");
            if(d.has("start")&&(!d.get("start").isInt()||d.get("start").integer()<0))return error(400,"job");
            playing(me,uint32_t(n.integer()),d.get("start").integer(0),now);}
        for(auto& batch:undo)ownUndo(me,batch,now);   // before the items are looked at: they are the old save's again
        const auto lies=lying(me,d.get("lying"),now);   // and before them, too: a case of his that lies in this save is not the one on his back
        // The first-hello marker (docs/design/joiner-cargo.md): only an explicit `host-save` origin with a generation id, not seen
        // before for this account and generation, is a first hello. A hello without origin, or a repeat, is never one.
        bool first=false,marked=false;std::string gen;First* st=nullptr;
        {const std::string origin=d.get("origin").string();gen=d.get("generation").string();
#ifndef MUTANT_CASES_ASIDE_WITHOUT_ORIGIN
         marked=origin=="host-save"&&generationOk(gen);
#else
         marked=generationOk(gen);   // the mutant: any hello that names a generation counts, whatever its origin
#endif
         if(marked){
             const auto key=std::make_pair(me,gen);auto seen=firsts_.find(key);
#ifndef MUTANT_CASES_ASIDE_AGAIN
             if(seen==firsts_.end()&&firsts_.size()<FirstsMax){seen=firsts_.emplace(key,First{now,"seen","",""}).first;first=true;}
#else
             if(seen==firsts_.end()&&firsts_.size()<FirstsMax){seen=firsts_.emplace(key,First{now,"seen","",""}).first;first=true;}else if(seen!=firsts_.end())first=true;   // the mutant: a repeat counts again
#endif
             if(seen!=firsts_.end())st=&seen->second;
         }}
        // What each item is: by its id (or tag) first; an item without one is the caller's carried case of the same
        // item not claimed by another item (a load changes the game's handles, so the mod often cannot name it).
        std::vector<std::string> action(held.size(),"adopt"),which(held.size());std::set<std::string> claimed;
        const auto in=in_.find(me);const uint32_t run=in==in_.end()?0:in->second.run;
        auto mine=[&](const Case& c,uint32_t hash){
#ifndef MUTANT_CASES_JOB_HELLO
            if(c.job&&c.job!=run)return false;   // of a run he is not in: what his save has on his back may as well be his own
#endif
            return c.hash==hash&&(((c.where=="porter"||storage(c.where))&&c.holder==me)
            ||(c.where=="ground"&&c.dropped&&c.owner==me&&(c.lease.empty()||c.lease==me)));};
        for(size_t i=0;i<held.size();++i){auto& e=held[i];
            const auto id=e.has("id")?e.get("id").string():e.get("tag").string();if(id.empty())continue;
            const uint32_t hash=uint32_t(e.get("hash").integer());
            if(const Case* c=find(id)){which[i]=id;
                action[i]=mine(*c,hash)&&!claimed.count(id)?"keep":"remove";
#ifdef MUTANT_CASES_HELLO_KEEPS_TAKEN
                action[i]="keep";
#endif
                if(action[i]=="keep")claimed.insert(id);}
            else if(retired_.count(id)){which[i]=id;action[i]="remove";}
            else for(const auto& ref:refs_)if(ref.second==id){action[i]="remove";break;}}   // a pruned tag stays retired
        std::set<size_t> named;
#ifndef MUTANT_CASES_WAS_UNREAD
        // The case an item was when this save was written, as its game noted it then. The save may be older than what has happened since: what
        // somebody else has by now, or has used up, is no longer his; what he used up himself is in his save again, as after any load.
        for(size_t i=0;i<held.size();++i){auto& e=held[i];const auto& id=e.get("was").string();if(e.has("id")||e.has("tag")||id.empty()
#ifndef MUTANT_CASES_WAS_ANY_BOOK
                ||book.empty()||e.get("book").string()!=book
#endif
                )continue;
            const auto found=cases_.find(id);const uint32_t hash=uint32_t(e.get("hash").integer());if(found!=cases_.end()&&found->second.hash!=hash)continue;   // another thing by now
            if(found!=cases_.end()&&mine(found->second,hash)&&!claimed.count(id)){which[i]=id;action[i]="keep";claimed.insert(id);continue;}
            if((found==cases_.end()||over(found->second))
#ifndef MUTANT_CASES_WAS_ENDED_REMOVED
                &&e.get("ended").boolean()
#else
                &&false
#endif
                ){named.insert(i);if(!backAgain(me,id))action[i]="remove";continue;}
            if(found!=cases_.end()){which[i]=id;action[i]="remove";}
            else if(id.size()>1&&id[0]=='c'&&issued(id))action[i]="remove";}
#endif
#ifndef MUTANT_CASES_HELLO_NO_ITEM_MATCH
        for(size_t i=0;i<held.size();++i){auto& e=held[i];if(e.has("id")||e.has("tag")||action[i]!="adopt"||named.count(i))continue;
            const uint32_t hash=uint32_t(e.get("hash").integer());
            const Case* best=nullptr;for(auto& kv:cases_)if(!claimed.count(kv.first)&&mine(kv.second,hash)&&(!storage(e.get("where").string())? !storage(kv.second.where) : (kv.second.where==e.get("where").string()&&(kv.second.carrier==e.get("carrier").string()||(kv.second.carrier=="locker"&&lockerCarrier(e.get("carrier").string())))))&&(!best||(kv.second.where=="porter")>(best->where=="porter")))best=&kv.second;
            if(best){which[i]=best->id;action[i]="keep";claimed.insert(best->id);}}
#endif
#ifndef MUTANT_CASES_OWN_UNDO_MOVED
        // His save of before is back: a case he has since moved lies where that save has it, and is not made a second time where it was taken to.
        if(!undo.empty())for(size_t i=0;i<held.size();++i){auto& e=held[i];if(e.has("id")||e.has("tag")||!which[i].empty())continue;
            for(auto& kv:cases_){Case& c=kv.second;if(claimed.count(kv.first)||c.unit>=0||!mine(c,uint32_t(e.get("hash").integer())))continue;
                which[i]=kv.first;action[i]="keep";claimed.insert(kv.first);c.where=whereOf(e);c.holder=me;c.carrier=e.get("carrier").string();c.dropped=false;clearLease(c);touch(c,now);break;}}
#endif
        json::Value extra=json::Value::object();std::map<size_t,OwnItem> become;
        const bool ownThings=d.get("own").get("take").isObject()&&ownTake(me,d.get("own").get("take"),own,now,lookup?lookup(me,"porter",""):Place{},held,action,become,extra);
        if(d.has("own")&&!extra.has("own")){auto r=json::Value::object();r.set("state",d.get("own").get("take").isObject()?"full":"undone");extra.set("own",r);}
        if(!undo.empty()){auto r=extra.get("own");r.set("ended",ownEnded(me,undo));extra.set("own",r);}
        if(ownThings&&st&&st->state!="done"){st->state="done";st->how="own";}   // answered for this save: never asked
        else if(st&&!ownThings)joinerHello(me,d,now,held,first,gen,*st,action,extra);
#ifndef MUTANT_CASES_OWN_KEPT_WORN
        // The other player's save has the same item where a case of his belongs: it stands for his, and becomes as worn as his was.
        if(ownThings&&d.get("own").get("take").get("fresh").boolean())for(size_t i=0;i<held.size();++i)
            if(action[i]=="keep"&&!held[i].has("id")&&!held[i].has("tag"))if(const Case* c=find(which[i]);c&&(!lifeEq(c->life,lifeOf(held[i]))||std::fabs(c->amount-held[i].get("amount").real())>1e-3)){
                OwnItem x;x.life=c->life;x.amount=c->amount;become[i]=x;}
#endif
        auto answers=json::Value::array();
        for(size_t i=0;i<held.size();++i){
            if(action[i]=="keep"){Case& c=cases_.at(which[i]);   // storage stays put; only an absence drop goes back onto his porter
                if(c.where=="ground"){c.where="porter";c.holder=me;c.carrier.clear();c.dropped=false;clearLease(c);touch(c,now);}}
            auto answer=json::Value::object();answer.set("i",uint64_t(i));answer.set("do",action[i]);
            if(!which[i].empty())if(const Case* c=find(which[i]))answer.set("case",entry(*c));
            if(const auto b=become.find(i);b!=become.end()){auto life=json::Value::array();for(auto n:b->second.life)life.push(n);answer.set("life",life);if(b->second.amount>0)answer.set("amount",b->second.amount);}
            answers.push(answer);}
        seen_[me]=now;++version_;Answer a;a.body=json::Value::object();a.body.set("format",1);a.body.set("answers",answers);a.body.set("first",first);if(!book.empty())a.body.set("book",book);if(d.has("lying"))a.body.set("lying",lies);for(auto& kv:extra.members())a.body.set(kv.first,kv.second);return a;
    }
};
}
