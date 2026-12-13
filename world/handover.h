#pragma once
// Cargo handed from one player to another (README "Cargo handed over"; the mod's side is ../mod/handover.h). Each
// player's cargo is a record in his own save, so a hand-over is two changes in two games. The server holds every
// hand-over and decides each step of it, one at a time, so that the item leaves the giver's game once and enters the
// taker's once, whoever drops out or acts at the same moment:
//
//   offer     the giver's game says what it offers (item, place, to whom: a relay id or anyone near). Open.
//   accept    the taker's game, near the offer's place: the first accept wins. Accepted.
//   withdraw  the giver's game before anyone accepted: gone. After an accept: refused (409, the taker was first).
//   released  the giver's game has taken the item out of its porter's load. Released.
//   cannot    the giver's game no longer has the item (delivered, set down, lost): the hand-over is void.
//   received  the taker's game has the item in its porter's load. Done.
//
// Timeouts: an offer nobody accepts expires; an accepted offer the giver does not release in time is void (his game
// keeps the item; a late `released` is refused, so it gives the item back to its porter); a released offer waits for
// its taker's `received` a week (his game makes the item at its next start). Every step said twice answers the same, so
// a game that lost an answer asks again. Game-free: the World calls it under its lock with the player it identified.
//
// A load (`dest` "vehicle" or "cart", README "Loading cargo onto another player's vehicle"): the same steps, for a case
// put onto the truck, bike or floating carrier of the player named in `to` (a load always names him). Only his game
// accepts it, saying it is a load of that kind, where that vehicle is (within LoadReachMetres of the offer) and which of
// his carriers it goes onto (`carrier`, kept as `onto`, 0: none known); an accept said again names the same carrier.
#include "../common/json.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
namespace world::handover {
constexpr int64_t OpenSeconds=60,AcceptedSeconds=120,ReleasedSeconds=7*24*3600,EndedSeconds=600;
constexpr double ReachMetres=10;            // the taker's place within this of the offer's (same area)
constexpr double LoadReachMetres=15;        // a load: the owner's vehicle within this of the offer's place (a truck is 7 m long)
constexpr size_t PerGiver=4,MaxOffers=2000,ListMax=32,RefMax=32;
constexpr int64_t WaitLiveMs=500,WaitIdleMs=2000;   // how often a game reads: quickly while a hand-over of his is under way
enum class State:uint8_t{Open,Accepted,Released,Done,Withdrawn,Expired,Void,Lost};
inline const char* name(State s){
    switch(s){case State::Open:return "open";case State::Accepted:return "accepted";case State::Released:return "released";case State::Done:return "done";
              case State::Withdrawn:return "withdrawn";case State::Expired:return "expired";case State::Void:return "void";case State::Lost:return "lost";}
    return "?";}
inline bool stateOf(const std::string& t,State& out){
    for(uint8_t i=0;i<=uint8_t(State::Lost);++i)if(t==name(State(i))){out=State(i);return true;}
    return false;}
inline bool ended(State s){return s!=State::Open&&s!=State::Accepted&&s!=State::Released;}
// A relay id as the games know it: 16 hex digits ("" or 0: anyone).
inline std::string hex(uint64_t v){static const char* d="0123456789abcdef";std::string s(16,'0');for(int i=15;i>=0;--i){s[size_t(i)]=d[v&15];v>>=4;}return s;}
inline bool unhex(const std::string& t,uint64_t& out){
    if(t.empty()||t.size()>16)return false;
    uint64_t v=0;for(char c:t){int n=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;if(n<0)return false;v=v<<4|uint64_t(n);}
    out=v;return true;}
struct Who { std::string id,name;uint64_t relay=0; };   // the caller: his player id, name, relay id (0: unknown)
inline bool destOk(const std::string& d){return d.empty()||d=="vehicle"||d=="cart";}   // "": handed to a player
struct Offer {
    std::string id,giver,giverName,ref,taker,takerName,dest;uint64_t to=0,takerRelay=0;uint32_t hash=0,onto=0;
    std::array<double,3> at{};int64_t area=0;State state=State::Open;int64_t made=0,changed=0;
};
struct Answer { int status=200;std::string code,message;json::Value body; };
class Store {
public:
    // One step said by a game (the body of POST …/coop/handover). makeId: a new id for an offer.
    Answer say(const Who& me,const json::Value& d,int64_t now,const std::function<std::string()>& makeId){
        prune(now);
        const std::string op=d.get("op").string();
        if(op=="offer")return offer(me,d,now,makeId);
        auto found=offers_.find(d.get("id").string());
        if(op!="accept"&&op!="withdraw"&&op!="released"&&op!="cannot"&&op!="received")
            return refused(400,"handover","op is offer, accept, withdraw, released, cannot or received");
        if(found==offers_.end())return refused(409,"handover-gone","no such hand-over: it ended or never was");
        Offer& o=found->second;
        if(op=="accept")return accept(me,o,d,now);
        if(op=="received"){
            if(o.taker!=me.id)return refused(403,"handover-not-yours","only its taker says they have it");
            if(o.state==State::Released){o.state=State::Done;o.changed=now;++changes_;}
            if(o.state!=State::Done)return refused(409,"handover-state","it is "+std::string(name(o.state)));
            return done(o);}
        if(o.giver!=me.id)return refused(403,"handover-not-yours","only its giver says that");
        if(op=="withdraw"){
            if(o.state==State::Open){o.state=State::Withdrawn;o.changed=now;++changes_;}
#ifdef MUTANT_HANDOVER_WITHDRAW_LATE
            else if(o.state==State::Accepted){o.state=State::Withdrawn;o.changed=now;++changes_;}
#endif
            if(o.state==State::Withdrawn||o.state==State::Expired)return done(o);
            return refused(409,"handover-accepted","it is "+std::string(name(o.state)),o);}
        if(op=="released"){
            if(o.state==State::Accepted){o.state=State::Released;o.changed=now;++changes_;}
#ifdef MUTANT_HANDOVER_VOID_RELEASE
            else if(o.state==State::Void){o.state=State::Released;o.changed=now;++changes_;}
#endif
            if(o.state==State::Released||o.state==State::Done)return done(o);
            return refused(409,"handover-state","it is "+std::string(name(o.state)),o);}
        // cannot: the giver no longer has the item. Before an accept it is a withdrawal; after, void.
        if(o.state==State::Open){o.state=State::Withdrawn;o.changed=now;++changes_;}
        else if(o.state==State::Accepted){o.state=State::Void;o.changed=now;++changes_;}
        if(o.state==State::Withdrawn||o.state==State::Void)return done(o);
        return refused(409,"handover-state","it is "+std::string(name(o.state)),o);
    }
    // What one game reads: its own offers in every state (`mine`), and the offers it may take or has taken (`forme`).
    json::Value read(const Who& me,int64_t now,bool on,int64_t waitLiveMs=WaitLiveMs,int64_t waitIdleMs=WaitIdleMs){
        prune(now);
        json::Value mine=json::Value::array(),forme=json::Value::array();bool live=false;
        for(auto& k:offers_){
            const Offer& o=k.second;
            if(o.giver==me.id){mine.push(entry(o,now));live=live||!ended(o.state);continue;}
            const bool taker=o.taker==me.id;
#ifndef MUTANT_HANDOVER_NOT_YOURS
            const bool mayTake=o.state==State::Open&&(!o.to||o.to==me.relay);
#else
            const bool mayTake=o.state==State::Open;
#endif
            if(!taker&&!(on&&mayTake))continue;
            if(forme.items().size()>=ListMax)continue;
            forme.push(entry(o,now));live=live||(taker&&!ended(o.state))||(o.to&&o.to==me.relay);}
        json::Value out=json::Value::object();out.set("format",1);out.set("on",on);out.set("wait_ms",live?waitLiveMs:waitIdleMs);
        out.set("mine",mine);out.set("forme",forme);return out;
    }
    // Timeouts (see the top); ended ones are forgotten after EndedSeconds.
    void prune(int64_t now){
        for(auto it=offers_.begin();it!=offers_.end();){
            Offer& o=it->second;const int64_t age=now-o.changed;
            if(o.state==State::Open&&age>OpenSeconds){o.state=State::Expired;o.changed=now;++changes_;}
#ifndef MUTANT_HANDOVER_FOREVER
            else if(o.state==State::Accepted&&age>AcceptedSeconds){o.state=State::Void;o.changed=now;++changes_;}
#endif
            else if(o.state==State::Released&&age>ReleasedSeconds){o.state=State::Lost;o.changed=now;++changes_;}
            else if(ended(o.state)&&age>EndedSeconds){it=offers_.erase(it);++changes_;continue;}
            ++it;}
    }
    size_t size() const {return offers_.size();}
    const Offer* find(const std::string& id) const {auto f=offers_.find(id);return f==offers_.end()?nullptr:&f->second;}
    uint64_t changes() const {return changes_;}
    // The world file keeps every hand-over (one under way must outlive a restart of the server).
    json::Value save() const {
        json::Value list=json::Value::array();
        for(auto& k:offers_){const Offer& o=k.second;json::Value v=json::Value::object();
            v.set("id",o.id);v.set("giver",o.giver);v.set("giver_name",o.giverName);v.set("ref",o.ref);v.set("taker",o.taker);v.set("taker_name",o.takerName);
            v.set("to",hex(o.to));v.set("taker_relay",hex(o.takerRelay));v.set("hash",int64_t(o.hash));v.set("x",o.at[0]);v.set("y",o.at[1]);v.set("z",o.at[2]);
            v.set("area",o.area);v.set("state",name(o.state));v.set("made",o.made);v.set("changed",o.changed);
            if(!o.dest.empty()){v.set("dest",o.dest);v.set("onto",int64_t(o.onto));}
            list.push(v);}
        return list;
    }
    void load(const json::Value& list){
        offers_.clear();
        for(auto& v:list.items()){Offer o;o.id=v.get("id").string();o.giver=v.get("giver").string();o.giverName=v.get("giver_name").string();o.ref=v.get("ref").string();
            o.taker=v.get("taker").string();o.takerName=v.get("taker_name").string();o.hash=uint32_t(v.get("hash").integer());
            o.at={v.get("x").real(),v.get("y").real(),v.get("z").real()};o.area=v.get("area").integer();o.made=v.get("made").integer();o.changed=v.get("changed").integer();
            o.dest=v.get("dest").string();o.onto=uint32_t(v.get("onto").integer());
            if(o.id.empty()||o.giver.empty()||!o.hash||!stateOf(v.get("state").string(),o.state)||!unhex(v.get("to").string(),o.to)||!unhex(v.get("taker_relay").string(),o.takerRelay)
               ||(o.state!=State::Open&&o.state!=State::Withdrawn&&o.state!=State::Expired&&o.taker.empty())||!destOk(o.dest)||(!o.dest.empty()&&!o.to)
               ||!offers_.emplace(o.id,o).second)
                throw std::runtime_error("world file: bad hand-over");}
    }
private:
    std::map<std::string,Offer> offers_;uint64_t changes_=0;
    static Answer refused(int status,const char* code,const std::string& message,const Offer* o=nullptr){
        Answer a;a.status=status;a.code=code;a.message=message;a.body=json::Value::object();a.body.set("format",1);
        if(o){a.body.set("id",o->id);a.body.set("state",name(o->state));}
        return a;}
    static Answer refused(int status,const char* code,const std::string& message,const Offer& o){return refused(status,code,message,&o);}
    static Answer done(const Offer& o){
        Answer a;a.body=json::Value::object();a.body.set("format",1);a.body.set("id",o.id);a.body.set("state",name(o.state));a.body.set("hash",int64_t(o.hash));
        a.body.set("from",o.giverName);if(!o.takerName.empty())a.body.set("taker",o.takerName);
        if(!o.dest.empty()){a.body.set("dest",o.dest);a.body.set("onto",int64_t(o.onto));}
        return a;}
    static json::Value entry(const Offer& o,int64_t now){
        json::Value v=json::Value::object();v.set("id",o.id);v.set("state",name(o.state));v.set("hash",int64_t(o.hash));v.set("ref",o.ref);
        v.set("from",o.giverName);v.set("to",o.to?hex(o.to):std::string());v.set("taker",o.takerName);
        v.set("x",o.at[0]);v.set("y",o.at[1]);v.set("z",o.at[2]);v.set("area",o.area);v.set("age",std::max<int64_t>(0,now-o.made));
        if(!o.dest.empty()){v.set("dest",o.dest);v.set("onto",int64_t(o.onto));}
        return v;}
    static bool place(const json::Value& d,std::array<double,3>& at){
        const char* k[3]={"x","y","z"};
        for(int i=0;i<3;++i){const json::Value& v=d.get(k[i]);if(!v.isInt()&&v.kind()!=json::Value::Real)return false;at[size_t(i)]=v.real();
            if(!std::isfinite(at[size_t(i)])||std::fabs(at[size_t(i)])>1e7)return false;}
        return true;}
    Answer offer(const Who& me,const json::Value& d,int64_t now,const std::function<std::string()>& makeId){
        const std::string ref=d.get("ref").string();
        bool refText=!ref.empty()&&ref.size()<=RefMax;for(char c:ref)refText=refText&&std::isalnum(static_cast<unsigned char>(c));
        Offer o;o.giver=me.id;o.giverName=me.name;o.ref=ref;o.made=o.changed=now;o.area=std::clamp<int64_t>(d.get("area").integer(),0,65535);
        const json::Value& h=d.get("hash");const std::string to=d.get("to").string();
        if(!refText||!h.isInt()||h.integer()<=0||h.integer()>0xffffffffll||!place(d,o.at)||(!to.empty()&&!unhex(to,o.to)))
            return refused(400,"handover","an offer needs a ref (letters and digits, at most 32), the item's hash, a place (x, y, z) and maybe a relay id `to`");
        o.hash=uint32_t(h.integer());
        if(o.to&&o.to==me.relay)return refused(400,"handover","not to yourself");
        o.dest=d.get("dest").string();
        if(!destOk(o.dest))return refused(400,"handover","dest is vehicle or cart (a load), or none (handed to a player)");
#ifndef MUTANT_LOAD_ANYONE
        if(!o.dest.empty()&&!o.to)return refused(400,"handover","a load names the vehicle's owner (to)");
#endif
#ifndef MUTANT_HANDOVER_REF
        // Said again (its answer was lost): the same hand-over.
        for(auto& k:offers_)if(k.second.giver==me.id&&k.second.ref==ref)return done(k.second);
#endif
        size_t open=0,live=0;for(auto& k:offers_)if(k.second.giver==me.id){open+=k.second.state==State::Open;live+=!ended(k.second.state);}
        if(open)return refused(409,"handover-busy","you are already offering something: withdraw it first");
        if(live>=PerGiver||offers_.size()>=MaxOffers)return refused(429,"handover-limit","too many hand-overs under way");
        do o.id=makeId();while(offers_.count(o.id));
        offers_[o.id]=o;++changes_;return done(o);
    }
    Answer accept(const Who& me,Offer& o,const json::Value& d,int64_t now){
        const json::Value& c=d.get("carrier");const int64_t carrier=c.isInt()?c.integer():0;
        if(o.taker==me.id){   // said again (its answer was lost); a load goes onto one carrier
#ifndef MUTANT_LOAD_TWICE
            if(!o.dest.empty()&&carrier!=int64_t(o.onto))return refused(409,"handover-loaded","it is loaded onto another of your carriers",o);
#else
            if(!o.dest.empty()){o.onto=uint32_t(carrier);o.changed=now;++changes_;}
#endif
            return done(o);}
#ifndef MUTANT_HANDOVER_OWN
        if(o.giver==me.id)return refused(403,"handover-own","you cannot take your own offer");
#endif
#ifndef MUTANT_HANDOVER_TWICE
        if(o.state!=State::Open)return refused(409,"handover-taken",o.state==State::Accepted||o.state==State::Released||o.state==State::Done?"someone took it first":"it was withdrawn or expired");
#endif
#ifndef MUTANT_HANDOVER_NOT_YOURS
        if(o.to&&o.to!=me.relay)return refused(403,"handover-not-yours","it is offered to another player");
#endif
        if(d.get("dest").string()!=o.dest)
            return refused(409,"handover-dest",o.dest.empty()?"it is handed to a player, not loaded":"it is a load onto a "+o.dest);
        if(!o.dest.empty()&&(carrier<0||carrier>0xffffffffll))return refused(400,"handover","a load's carrier is a number");
        std::array<double,3> at{};
        if(!place(d,at))return refused(400,"handover","an accept needs where the taker stands, or a load's vehicle (x, y, z)");
#ifndef MUTANT_HANDOVER_FAR
        const double dx=at[0]-o.at[0],dy=at[1]-o.at[1],dz=at[2]-o.at[2];
        const bool area=std::clamp<int64_t>(d.get("area").integer(),0,65535)==o.area;const double apart=std::sqrt(dx*dx+dy*dy+dz*dz);
        if(o.dest.empty()&&(!area||apart>ReachMetres))return refused(403,"handover-far","the giver is not near you");
#ifndef MUTANT_LOAD_FAR
        if(!o.dest.empty()&&(!area||apart>LoadReachMetres))return refused(403,"handover-far","your "+o.dest+" is not where the cargo is");
#endif
#endif
        o.state=State::Accepted;o.taker=me.id;o.takerName=me.name;o.takerRelay=me.relay;o.changed=now;++changes_;
        if(!o.dest.empty())o.onto=uint32_t(carrier);
        return done(o);
    }
};
}
