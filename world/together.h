#pragma once
// Deliveries made together (README "Deliveries made together"; ../mod/together.h). A porter's game says an order it
// completed with the players its mod saw near him (`…/coop/together`, POST, the notice token); the server credits each
// of them only when its own record of places agrees: the relay's spots of the last WindowSeconds (World::noteSpot, about
// once a second per player) put the helper within NearMetres of the place of the delivery, or of where the porter was
// at about the same time (a rider is next to his driver), and put the porter himself near that place. The client's list
// only names who to look at; it never credits anyone by itself. Each helper is credited once per (porter, order); his
// credit carries likes from the porter, given in his like history (World::likes_, type "together"), and his mod reads
// it (GET) to tell him in his info log. Credits are kept a week and saved with the world; the trails only in memory.
// Header only, pure: no sockets, no clock (World's glue is in api.cpp: World::togetherSay, World::togetherRead).
#include "../common/json.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
namespace world::together {
constexpr double NearMetres=30;                 // within this of the terminal or of the porter
constexpr int64_t WindowSeconds=60;             // ... at some time in the last minute before the delivery was said
constexpr int64_t PairSeconds=3;                // "of the porter": a porter's place and a helper's this close in time
constexpr int64_t TrailSeconds=90;              // how long a player's places are kept
constexpr int64_t KeepSeconds=7*24*3600;        // a credit is kept a week
constexpr int64_t WaitMs=5000;                  // how often a game reads its credits
constexpr int64_t LikesMax=10,CasesMax=99,NumberMax=99999;
constexpr int64_t SaysPerHour=60;               // deliveries one porter may say in an hour
constexpr size_t TrailMax=120,TrailPlayers=1024,HelpersMax=16,CreditsMax=20000,ReadMax=200,NameBytes=64;
// The likes one helper is given for a delivery: one per case, at least one, at most LikesMax; a premium order one more.
inline int64_t likesFor(int64_t cases,bool premium){
    return std::min<int64_t>(LikesMax,std::clamp<int64_t>(cases,1,CasesMax)+(premium?1:0));}
// A place in the game's axes (x, y on the ground, z up), in metres, and when.
struct Fix { double x=0,y=0,z=0; int64_t at=0; };
inline double metres(const Fix& a,const Fix& b){return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+(a.z-b.z)*(a.z-b.z));}
// Where each player's game was, as the relay heard it: at most one place a second, the last TrailSeconds.
class Trails {
public:
    void note(uint64_t id,const Fix& f){
        if(!id||!std::isfinite(f.x)||!std::isfinite(f.y)||!std::isfinite(f.z))return;
        auto found=trails_.find(id);
        if(found==trails_.end()){
            if(trails_.size()>=TrailPlayers){   // the player heard of longest ago goes
                auto oldest=trails_.begin();
                for(auto it=trails_.begin();it!=trails_.end();++it)if(last(it->second)<last(oldest->second))oldest=it;
                trails_.erase(oldest);}
            found=trails_.emplace(id,std::deque<Fix>{}).first;}
        auto& t=found->second;
        if(!t.empty()&&t.back().at==f.at){t.back()=f;return;}
        if(!t.empty()&&f.at<t.back().at)return;
        t.push_back(f);
        while(!t.empty()&&(t.size()>TrailMax||t.front().at<f.at-TrailSeconds))t.pop_front();
    }
    const std::deque<Fix>* of(uint64_t id) const {auto f=trails_.find(id);return f==trails_.end()?nullptr:&f->second;}
    size_t players() const {return trails_.size();}
private:
    static int64_t last(const std::deque<Fix>& t){return t.empty()?0:t.back().at;}
    std::map<uint64_t,std::deque<Fix>> trails_;
};
// Was the porter himself near the place he names, in the last WindowSeconds?
inline bool porterThere(const Trails& trails,uint64_t porter,const Fix& place,int64_t now){
    const auto* t=trails.of(porter);if(!t)return false;
    for(auto& f:*t){
        if(f.at<now-WindowSeconds||f.at>now)continue;
#ifndef MUTANT_TOGETHER_AWAY
        if(metres(f,place)<=NearMetres)
#endif
            return true;}
    return false;
}
// Was the helper near: within NearMetres of the place, or of the porter at about the same time, in the last WindowSeconds?
inline bool wasNear(const Trails& trails,uint64_t porter,uint64_t helper,const Fix& place,int64_t now){
    const auto* h=trails.of(helper);if(!h)return false;
    const auto* p=trails.of(porter);
    for(auto& f:*h){
        if(f.at<now-WindowSeconds||f.at>now)continue;
#ifdef MUTANT_TOGETHER_FAR
        return true;   // the mutant: anyone the relay heard of lately counts, however far
#endif
        if(metres(f,place)<=NearMetres)return true;
        if(p)for(auto& g:*p)if(std::llabs(g.at-f.at)<=PairSeconds&&metres(f,g)<=NearMetres)return true;}
    return false;
}
// One helper's credit for one delivery. `helperPlayer`: his player id when known ("" until his game reads under
// identity none); `liked`: the likes are in his like history.
struct Credit {
    std::string id; uint64_t stamp=0,helper=0,porter=0; std::string helperPlayer,porterPlayer,porterName;
    int64_t order=0,number=0,cases=0,likes=0,at=0; bool premium=false,liked=false; std::vector<std::string> with;
};
// What a porter's game says of one delivery (checked by the World before the Book sees it).
struct Delivery { uint64_t porter=0; std::string porterPlayer,porterName; int64_t order=0,number=0,cases=0; bool premium=false; Fix place; std::vector<uint64_t> helpers; };
struct Outcome { std::vector<const Credit*> credited; std::vector<std::pair<uint64_t,std::string>> refused; };
class Book {
public:
    // A helper's player id and name, as the World knows them now ("" unknown).
    using Lookup=std::function<std::string(uint64_t)>;
    // May this porter say one more delivery now (SaysPerHour)? Counts it when yes.
    bool allow(uint64_t porter,int64_t now){
        auto& d=says_[porter];while(!d.empty()&&d.front()<=now-3600)d.pop_front();
#ifndef MUTANT_TOGETHER_UNLIMITED
        if(int64_t(d.size())>=SaysPerHour)return false;
#endif
        d.push_back(now);return true;}
    // Credits each helper the trails put near; `stamp` makes each credit's stamp (the World's version counter), `idPrefix`
    // keeps its id apart from those of an earlier process (the World's epoch).
    Outcome say(const Trails& trails,const Delivery& d,int64_t now,const Lookup& playerOf,const Lookup& nameOf,const std::function<uint64_t()>& stamp,const std::string& idPrefix={}){
        Outcome out;prune(now);std::set<uint64_t> seen;std::vector<uint64_t> near;
        for(uint64_t h:d.helpers){
            if(!seen.insert(h).second)continue;
#ifndef MUTANT_TOGETHER_SELF
            if(h==d.porter){out.refused.emplace_back(h,"self");continue;}
#endif
            if(!wasNear(trails,d.porter,h,d.place,now)){out.refused.emplace_back(h,"not near");continue;}
#ifndef MUTANT_TOGETHER_TWICE
            if(credited(d.porter,d.order,h)){out.refused.emplace_back(h,"already credited");continue;}
#endif
            near.push_back(h);}
        for(uint64_t h:near){
            if(credits_.size()>=CreditsMax)credits_.pop_front();
            Credit c;c.stamp=stamp();c.id="g"+idPrefix+std::to_string(c.stamp);c.helper=h;c.porter=d.porter;c.helperPlayer=playerOf(h);c.porterPlayer=d.porterPlayer;c.porterName=d.porterName;
            c.order=d.order;c.number=d.number;c.cases=std::clamp<int64_t>(d.cases,0,CasesMax);c.premium=d.premium;c.likes=likesFor(d.cases,d.premium);c.at=now;
            for(uint64_t o:near)if(o!=h){std::string n=nameOf(o);if(!n.empty())c.with.push_back(n);}
            credits_.push_back(c);out.credited.push_back(&credits_.back());}
        return out;
    }
    bool credited(uint64_t porter,int64_t order,uint64_t helper) const {
        for(auto& c:credits_)if(c.porter==porter&&c.order==order&&c.helper==helper)return true;
        return false;}
    // This helper's credits with a stamp after `after`, oldest first, at most ReadMax.
    std::vector<Credit*> read(uint64_t helper,uint64_t after){
        std::vector<Credit*> out;
        for(auto& c:credits_){
#ifndef MUTANT_TOGETHER_OTHERS
            if(c.helper!=helper)continue;
#endif
            if(c.stamp<=after)continue;
            if(out.size()>=ReadMax)break;
            out.push_back(&c);}
        return out;}
    // Credits whose likes are not yet given to a known player (the World gives them and marks them).
    std::vector<Credit*> unliked(){std::vector<Credit*> out;for(auto& c:credits_)if(!c.liked)out.push_back(&c);return out;}
    void prune(int64_t now){
#ifndef MUTANT_TOGETHER_FOREVER
        while(!credits_.empty()&&credits_.front().at<now-KeepSeconds)credits_.pop_front();
#else
        (void)now;
#endif
    }
    size_t size() const {return credits_.size();}
    json::Value save() const {
        json::Value list=json::Value::array();
#ifndef MUTANT_TOGETHER_SAVE_LOST
        for(auto& c:credits_){
            json::Value v=json::Value::object();v.set("id",c.id);v.set("helper",int64_t(c.helper));v.set("porter",int64_t(c.porter));v.set("helper_player",c.helperPlayer);
            v.set("porter_player",c.porterPlayer);v.set("porter_name",c.porterName);v.set("order",c.order);v.set("number",c.number);v.set("cases",c.cases);
            v.set("likes",c.likes);v.set("at",c.at);v.set("premium",c.premium);v.set("liked",c.liked);
            json::Value w=json::Value::array();for(auto& n:c.with)w.push(n);v.set("with",w);list.push(v);}
#endif
        return list;}
    // `stamp` gives each restored credit a fresh stamp (a version of an earlier process reads everything again anyway).
    void load(const json::Value& list,const std::function<uint64_t()>& stamp){
        credits_.clear();
        for(auto& v:list.items()){
            Credit c;c.id=v.get("id").string();c.helper=uint64_t(v.get("helper").integer());c.porter=uint64_t(v.get("porter").integer());
            c.helperPlayer=v.get("helper_player").string();c.porterPlayer=v.get("porter_player").string();c.porterName=v.get("porter_name").string();
            c.order=v.get("order").integer();c.number=v.get("number").integer();c.cases=v.get("cases").integer();c.likes=v.get("likes").integer();c.at=v.get("at").integer();
            c.premium=v.get("premium").boolean();c.liked=v.get("liked").boolean();
            for(auto& n:v.get("with").items())if(n.isString()&&c.with.size()<HelpersMax)c.with.push_back(n.string());
            if(c.id.empty()||!c.helper||!c.porter||c.likes<1||c.likes>LikesMax||c.porterName.size()>NameBytes||credits_.size()>=CreditsMax)
                throw std::runtime_error("world file: bad together credit");
            c.stamp=stamp();credits_.push_back(c);}
    }
private:
    std::deque<Credit> credits_;                    // oldest first
    std::map<uint64_t,std::deque<int64_t>> says_;   // porter -> when he said a delivery (the last hour)
};
}
