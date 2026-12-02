#pragma once
// Authoritative shared cases. World calls this game-free store under its lock; every time is server seconds.
#include "json.h"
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
constexpr size_t PerPlayer=200,MaxCases=20000,PageMax=256,GoneMax=40000;
constexpr int64_t LeaseSeconds=10,LifeSeconds=5,EndedSeconds=600;
struct Place { double x=0,y=0,z=0,yaw=0;int64_t area=0,seen=0;bool known=false; };
using Lookup=std::function<Place(const std::string&,const std::string&,const std::string&)>;
struct Case {
    std::string id,creator,ref,owner,where,holder,carrier,lease;
    uint32_t hash=0,item=0;std::array<double,2> life{};double amount=0;Place at;
    int64_t mission=0,until=0,made=0,changed=0,lastLife=-1;uint64_t stamp=0;
    std::set<std::string> destroyed;
    bool dropped=false;   // set on the ground by its holder's absence: his again when he says hello before anyone takes it
};
struct Answer {int status=200;json::Value body;};
class Store {
public:
    const Case* find(const std::string& id) const {auto i=cases_.find(id);return i==cases_.end()?nullptr:&i->second;}
    size_t size() const {return cases_.size();}
    uint64_t version() const {return version_;}
    static bool ended(const Case& c){return c.where=="gone"||c.where=="delivered";}
    static json::Value entry(const Case& c){
        auto v=json::Value::object();v.set("id",c.id);v.set("hash",c.hash);v.set("item",c.item);
        auto life=json::Value::array();for(auto n:c.life)life.push(n);v.set("life",life);v.set("amount",c.amount);
        v.set("owner",c.owner);v.set("where",c.where);v.set("holder",c.holder);v.set("carrier",c.carrier);
        v.set("x",c.at.x);v.set("y",c.at.y);v.set("z",c.at.z);v.set("yaw",c.at.yaw);v.set("area",c.at.area);
        v.set("mission",c.mission);v.set("dropped",c.dropped);v.set("lease",c.lease);v.set("until",c.until);v.set("made",c.made);v.set("changed",c.changed);v.set("stamp",c.stamp);return v;
    }
    void maintain(int64_t now,int64_t absent,const Lookup& lookup){
        for(auto it=cases_.begin();it!=cases_.end();){
            Case& c=it->second;
            if(ended(c)&&now-c.changed>=EndedSeconds){
                removed_.push_back({c.id,++version_});it=cases_.erase(it);
                if(removed_.size()>GoneMax){floor_=removed_.front().second;removed_.pop_front();}continue;}
            if(!c.lease.empty()&&now>=c.until){c.lease.clear();c.until=0;touch(c,now);}
            if(c.where=="porter"||c.where=="vehicle"||c.where=="cart"){
                Place p=lookup?lookup(c.holder,c.where,c.carrier):Place{};
                if(p.known){
                    if(c.where=="porter"&&p.seen>seen_[c.holder]){seen_[c.holder]=p.seen;++version_;}
                    if(c.at.x!=p.x||c.at.y!=p.y||c.at.z!=p.z||c.at.area!=p.area||c.at.yaw!=p.yaw){c.at=p;touch(c,now);}}
                const int64_t last=std::max(c.made,seen_[c.holder]);
#ifndef MUTANT_CASES_ABSENCE_NEVER
                if(c.where=="porter"&&absent>0&&now-last>=absent){c.where="ground";c.holder.clear();c.carrier.clear();c.dropped=true;clearLease(c);touch(c,now);}
#else
                (void)last;(void)absent;
#endif
            }
            ++it;
        }
    }
    Answer say(const std::string& me,const json::Value& d,int64_t now,const Lookup& lookup={},int64_t absent=600){
        maintain(now,absent,lookup);
        if(!d.isObject())return error(400,"case");
        const auto op=d.get("op").string();
        if(op=="make")return make(me,d,now);
        if(op=="hello")return hello(me,d,now);
        if(op=="life")return life(me,d,now);
        if(op=="release"){   // drops the caller's own lease; never another's, never an error when he holds none
            auto r=cases_.find(d.get("id").string());if(r==cases_.end())return error(404,"missing");
            if(r->second.lease==me){clearLease(r->second);touch(r->second,now);}return done(r->second);}
        if(op!="reserve"&&op!="take"&&op!="put"&&op!="give"&&op!="deliver"&&op!="lose"&&op!="gone")return error(400,"op");
        auto it=cases_.find(d.get("id").string());if(it==cases_.end())return error(404,"missing");
        Case& c=it->second;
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
            if(c.where!="ground"&&!((c.where=="vehicle"||c.where=="cart")&&c.holder==me))return error(403,"not-yours",&c);
            if(!near(here,c.at,10))return error(403,"far",&c);
#ifndef MUTANT_CASES_TAKE_IGNORES_LEASE
            if(!c.lease.empty()&&c.lease!=me)return error(403,"leased",&c);
#endif
            c.where="porter";c.holder=me;c.carrier.clear();c.at=here;seen_[me]=now;clearLease(c);touch(c,now);return done(c);
        }
        if(op=="gone"&&c.where=="ground"){
            if(!near(here,c.at,10))return error(403,"far",&c);
            c.destroyed.insert(me);if(me!=c.owner&&c.destroyed.size()<2){touch(c,now);return done(c);}
        }else if(!held)return error(403,"not-yours",&c);
        if(op=="put"||op=="lose"){
            Place p;if(!place(d,p))return error(400,"place");
            if(op=="lose"&&d.has("mission")&&(!d.get("mission").isInt()||d.get("mission").integer()<0))return error(400,"mission");
            const auto dest=op=="lose"?std::string("lost"):d.get("where").string();
            if(dest!="ground"&&dest!="vehicle"&&dest!="cart"&&!(op=="lose"&&dest=="lost"))return error(400,"destination");
            const auto carrier=d.get("carrier").string();
            if((dest=="vehicle"||dest=="cart")&&carrier.empty())return error(400,"carrier");
            if(dest=="vehicle"||dest=="cart"){
                auto target=lookup?lookup(me,dest,carrier):Place{};
                if(!near(here,target,dest=="vehicle"?15:10))return error(403,"far",&c);
                p=target;}
            c.where=dest;c.holder=dest=="vehicle"||dest=="cart"?me:std::string();c.carrier=c.holder.empty()?std::string():carrier;c.at=p;
            if(op=="lose"&&d.has("mission"))c.mission=d.get("mission").integer();
        }else if(op=="give"){
            const auto to=d.get("to").string(),dest=d.get("dest").string(),carrier=d.get("carrier").string();
            if(to.empty()||to==me||(dest!="porter"&&dest!="vehicle"&&dest!="cart")||((dest=="vehicle"||dest=="cart")&&carrier.empty()))return error(400,"destination");
            Place target=lookup?lookup(to,dest,carrier):Place{};
#ifndef MUTANT_CASES_GIVE_ANY_DISTANCE
            if(!near(here,target,dest=="vehicle"?15:10))return error(403,"far",&c);
#endif
            c.where=dest;c.holder=to;c.owner=to;c.carrier=dest=="porter"?std::string():carrier;c.at=target;seen_[to]=now;
            giving_[me]=giving_[to]=now+LeaseSeconds;
        }else{c.where=op=="deliver"?"delivered":"gone";c.holder.clear();c.carrier.clear();}
        clearLease(c);c.destroyed.clear();c.dropped=false;touch(c,now);return done(c);
    }
    json::Value read(const std::string& me,uint64_t since,int64_t area,double x,double z,double radius,int64_t now,const Lookup& lookup={},int64_t absent=600){
        maintain(now,absent,lookup);radius=std::clamp(radius,0.0,3000.0);
        const bool full=since==0||since<floor_||since>version_;uint64_t after=full?0:since;
        std::vector<const Case*> candidates;bool live=giving_[me]>now;
        for(auto& kv:cases_){const Case& c=kv.second;live=live||(c.lease==me&&c.until>now);
            if(c.stamp<=after)continue;
            candidates.push_back(&c);}
        std::sort(candidates.begin(),candidates.end(),[](auto a,auto b){return a->stamp<b->stamp;});
        auto list=json::Value::array(),removed=json::Value::array();bool more=false;uint64_t cursor=version_;
        for(const auto* cp:candidates){const Case& c=*cp;
            bool visible=(c.at.area==area&&(c.at.x-x)*(c.at.x-x)+(c.at.z-z)*(c.at.z-z)<=radius*radius)||((c.where=="porter"||c.where=="vehicle")&&c.holder==me);
#ifdef MUTANT_CASES_FEED_LEAKS_FAR
            visible=true;
#endif
            if(visible&&list.items().size()>=PageMax){more=true;cursor=c.stamp-1;break;}
            if(visible)list.push(entry(c));else if(!full)removed.push(c.id);
        }
        if(!full)for(auto& r:removed_)if(r.second>after&&r.second<=cursor)removed.push(r.first);
        auto out=json::Value::object();out.set("format",1);out.set("on",true);out.set("me",me);out.set("version",cursor);out.set("full",full);out.set("more",more);out.set("wait_ms",live?500:3000);out.set("cases",list);out.set("removed",removed);return out;
    }
    json::Value save() const {
        auto v=json::Value::object(),list=json::Value::array(),refs=json::Value::array(),seen=json::Value::object();v.set("counter",counter_);v.set("version",version_);
        for(auto& kv:cases_){const Case& c=kv.second;auto e=entry(c);e.erase("lease");e.erase("until");e.set("creator",c.creator);e.set("ref",json::parse(c.ref));e.set("last_life",c.lastLife);e.set("dropped",c.dropped);
#ifdef MUTANT_CASES_AMOUNT_NOT_SAVED
            e.erase("amount");
#endif
            auto reports=json::Value::array();for(auto& a:c.destroyed)reports.push(a);e.set("destroyed",reports);list.push(e);}
        for(auto& kv:refs_){auto e=json::Value::object();e.set("caller",kv.first.first);e.set("ref",json::parse(kv.first.second));e.set("case",kv.second);refs.push(e);}
        for(auto& kv:seen_)seen.set(kv.first,kv.second);
        auto removed=json::Value::array();for(auto& r:removed_){auto e=json::Value::object();e.set("id",r.first);e.set("stamp",r.second);removed.push(e);}
        v.set("records",list);v.set("refs",refs);v.set("seen",seen);v.set("removed",removed);v.set("floor",floor_);return v;
    }
    void load(const json::Value& v){
        Store s;if(v.isNull()){*this=std::move(s);return;}
        if(!v.isObject()||!v.get("counter").isInt()||v.get("counter").integer()<0||!v.get("version").isInt()||v.get("version").integer()<0||!v.get("records").isArray()||!v.get("refs").isArray())bad();
        s.counter_=uint64_t(v.get("counter").integer());s.version_=uint64_t(v.get("version").integer());s.floor_=uint64_t(v.get("floor").integer());
        if(s.floor_>s.version_)bad();
        for(auto& e:v.get("removed").items()){auto stamp=e.get("stamp").integer();if(e.get("id").string().empty()||stamp<=0||uint64_t(stamp)>s.version_||(!s.removed_.empty()&&uint64_t(stamp)<=s.removed_.back().second))bad();s.removed_.push_back({e.get("id").string(),uint64_t(stamp)});}if(s.removed_.size()>GoneMax)bad();
        std::set<uint64_t> stamps;
        for(auto& e:v.get("records").items()){
            Case c;c.id=e.get("id").string();c.creator=e.get("creator").string();c.ref=e.get("ref").dump();c.owner=e.get("owner").string();c.where=e.get("where").string();c.holder=e.get("holder").string();c.carrier=e.get("carrier").string();
            if(!hashes(e,c)||!condition(e.get("life"),c.life)||!place(e,c.at)||!validWhere(c.where)||c.id.empty()||c.id[0]!='c'||c.creator.empty()||c.owner.empty()||!refOk(e.get("ref"))||!e.get("mission").isInt()||e.get("mission").integer()<0)bad();
            if(e.has("amount")){if(!quantity(e.get("amount")))bad();c.amount=e.get("amount").real();}
            uint64_t n=0;for(size_t i=1;i<c.id.size();++i){char ch=c.id[i];int digit=ch>='0'&&ch<='9'?ch-'0':ch>='a'&&ch<='z'?ch-'a'+10:-1;if(digit<0||n>(uint64_t(INT64_MAX)-unsigned(digit))/36)bad();n=n*36+unsigned(digit);}if(!n||n>s.counter_)bad();
            const bool held=c.where=="porter"||c.where=="vehicle"||c.where=="cart";
            if(held==c.holder.empty()||((c.where=="vehicle"||c.where=="cart"||c.where=="locker")&&c.carrier.empty())||((c.where!="vehicle"&&c.where!="cart"&&c.where!="locker")&&!c.carrier.empty()))bad();
            c.mission=e.get("mission").integer();c.dropped=e.get("dropped").boolean();c.made=e.get("made").integer(-1);c.changed=e.get("changed").integer(-1);c.lastLife=e.get("last_life").integer(-1);c.stamp=uint64_t(e.get("stamp").integer());
            if(c.made<0||c.changed<c.made||!c.stamp||c.stamp>s.version_||!stamps.insert(c.stamp).second||!s.cases_.emplace(c.id,c).second)bad();
            for(auto& a:e.get("destroyed").items()){if(!a.isString()||a.string().empty())bad();s.cases_.at(c.id).destroyed.insert(a.string());}
        }
        for(auto& e:v.get("refs").items()){const auto caller=e.get("caller").string(),id=e.get("case").string();if(caller.empty()||id.empty()||!refOk(e.get("ref"))||!s.refs_.emplace(std::make_pair(caller,e.get("ref").dump()),id).second)bad();}
        for(auto& kv:v.get("seen").members()){if(!kv.second.isInt()||kv.second.integer()<0)bad();s.seen_[kv.first]=kv.second.integer();}
        size_t live=0;std::map<std::string,size_t> counts;for(auto& kv:s.cases_)if(!ended(kv.second)){++live;if(++counts[kv.second.creator]>PerPlayer)bad();}if(live>MaxCases)bad();
        *this=std::move(s);
    }
private:
    std::map<std::string,Case> cases_;
    std::map<std::pair<std::string,std::string>,std::string> refs_;
    std::map<std::string,int64_t> seen_,giving_;
    std::deque<std::pair<std::string,uint64_t>> removed_;
    uint64_t counter_=0,version_=0,floor_=0;
    [[noreturn]] static void bad(){throw std::runtime_error("world file: bad cases");}
    static bool validWhere(const std::string& w){return w=="ground"||w=="porter"||w=="vehicle"||w=="cart"||w=="locker"||w=="delivered"||w=="lost"||w=="gone";}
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
    static Answer error(int status,const char* code,const Case* c=nullptr){Answer a;a.status=status;a.body=json::Value::object();a.body.set("format",1);a.body.set("code",code);if(c)a.body.set("case",entry(*c));return a;}
    static Answer done(const Case& c){Answer a;a.body=json::Value::object();a.body.set("format",1);a.body.set("case",entry(c));return a;}
    Answer make(const std::string& me,const json::Value& d,int64_t now){
        if(!refOk(d.get("ref")))return error(400,"ref");
        const auto key=std::make_pair(me,d.get("ref").dump());
#ifndef MUTANT_CASES_MAKE_NOT_IDEMPOTENT
        auto old=refs_.find(key);if(old!=refs_.end()){auto c=find(old->second);if(c)return done(*c);return error(404,"pruned");}
#endif
        Case c;c.creator=c.owner=me;c.ref=d.get("ref").dump();c.where=d.get("where").string();
        if(me.empty()||!hashes(d,c)||!condition(d.get("life"),c.life)||!place(d,c.at)||(c.where!="ground"&&c.where!="porter")||(d.has("mission")&&(!d.get("mission").isInt()||d.get("mission").integer()<0)))return error(400,"case");
        if(d.has("amount")){if(!quantity(d.get("amount")))return error(400,"amount");c.amount=d.get("amount").real();}
        c.mission=d.get("mission").integer();size_t mine=0,live=0;for(auto& kv:cases_)if(!ended(kv.second)){++live;mine+=kv.second.creator==me;}
        if(mine>=PerPlayer||live>=MaxCases||counter_==uint64_t(INT64_MAX))return error(429,"caps");
        uint64_t n=++counter_;std::string id;do{id="0123456789abcdefghijklmnopqrstuvwxyz"[n%36]+id;n/=36;}while(n);c.id="c"+id;
        if(c.where=="porter"){c.holder=me;seen_[me]=now;}c.made=now;touch(c,now);cases_.emplace(c.id,c);refs_[key]=c.id;return done(c);
    }
    Answer life(const std::string& me,const json::Value& d,int64_t now){
        if(!d.get("cases").isArray()||d.get("cases").items().size()>PerPlayer)return error(400,"life");
        // Validate the whole batch before making any change.
        for(auto& e:d.get("cases").items()){auto c=find(e.get("id").string());std::array<double,2> a{};if(!c)return error(404,"missing");if(c->where!="porter"||c->holder!=me)return error(403,"not-yours",c);if(!condition(e.get("life"),a))return error(400,"life");if(e.has("amount")&&!quantity(e.get("amount")))return error(400,"amount");}
        auto list=json::Value::array();for(auto& e:d.get("cases").items()){Case& c=cases_.at(e.get("id").string());std::array<double,2> a{};condition(e.get("life"),a);
            const double amount=e.has("amount")?e.get("amount").real():c.amount;
            if((c.lastLife<0||now-c.lastLife>=LifeSeconds)&&(a!=c.life||amount!=c.amount)){c.life=a;c.amount=amount;c.lastLife=now;touch(c,now);}list.push(entry(c));}
        Answer a;a.body=json::Value::object();a.body.set("format",1);a.body.set("cases",list);return a;
    }
    Answer hello(const std::string& me,const json::Value& d,int64_t now){
        if(!d.get("held").isArray()||d.get("held").items().size()>PerPlayer)return error(400,"held");
        const auto& held=d.get("held").items();
        for(auto& e:held){std::array<double,2> values{};if(!e.isObject()||!e.get("hash").isInt()||e.get("hash").integer()<=0||e.get("hash").integer()>0xffffffffll||!condition(e.get("life"),values))return error(400,"held");}
        // What each item is: by its id (or tag) first; an item without one is the caller's carried case of the same
        // item not claimed by another item (a load changes the game's handles, so the mod often cannot name it).
        std::vector<std::string> action(held.size(),"adopt"),which(held.size());std::set<std::string> claimed;
        auto mine=[&](const Case& c,uint32_t hash){return c.hash==hash&&((c.where=="porter"&&c.holder==me)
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
            else for(const auto& ref:refs_)if(ref.second==id){action[i]="remove";break;}}   // a pruned tag stays retired
#ifndef MUTANT_CASES_HELLO_NO_ITEM_MATCH
        for(size_t i=0;i<held.size();++i){auto& e=held[i];if(e.has("id")||e.has("tag"))continue;
            const uint32_t hash=uint32_t(e.get("hash").integer());
            const Case* best=nullptr;for(auto& kv:cases_)if(!claimed.count(kv.first)&&mine(kv.second,hash)&&(!best||(kv.second.where=="porter")>(best->where=="porter")))best=&kv.second;
            if(best){which[i]=best->id;action[i]="keep";claimed.insert(best->id);}}
#endif
        auto answers=json::Value::array();
        for(size_t i=0;i<held.size();++i){
            if(action[i]=="keep"){Case& c=cases_.at(which[i]);   // back on his porter: he still carries it
                if(c.where!="porter"){c.where="porter";c.holder=me;c.carrier.clear();c.dropped=false;clearLease(c);touch(c,now);}}
            auto answer=json::Value::object();answer.set("i",uint64_t(i));answer.set("do",action[i]);
            if(!which[i].empty())if(const Case* c=find(which[i]))answer.set("case",entry(*c));
            answers.push(answer);}
        seen_[me]=now;++version_;Answer a;a.body=json::Value::object();a.body.set("format",1);a.body.set("answers",answers);return a;
    }
};
}
