#pragma once
// Map markers shared (README, "Map markers shared"; ../mod/groupmarkers.h): the pins each player has on his game's map,
// as his game last said them, for the others' maps. Header only, so the server's builds need no new source. A set is
// held in memory only (the player's own save keeps his pins), the newest replaces the last, and it goes when its game
// stops saying it for FreshSeconds. No game object is made from it anywhere: the others' games draw it as map icons.
#include "../common/json.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace world::pins {
// PerPlayer: the game's own pool of user markers (five groups of ten points). AnswerMax: what one read lists, every
// player's pins together (the map's icon list for them holds as many). FreshSeconds: a game says its set again at
// least every 20 s; one silent this long is gone. PostsPerMinute: a game says a changed set at most once a second and
// the same set every 20 s, so 30 a minute is twice what an honest game needs.
constexpr size_t PerPlayer=50,AnswerMax=128;
constexpr int64_t FreshSeconds=60,WaitMs=3000,PostsPerMinute=30;
constexpr double Range=100000;   // metres from the world's origin on every axis (the map's own bound for icons)
constexpr unsigned Groups=5,Points=10;
struct Pin { double x=0,y=0,z=0;uint32_t area=0;unsigned group=0,point=0; };
// A game's set: {"pins":[{"x","y","z","area","group","point"},...]}. False with `why` for any other form: not an
// object, a field that is not known, a place not finite or beyond Range, a group or point beyond the game's, the same
// group and point twice, more than PerPlayer. `area` may be left out (0: not known).
inline bool parse(const std::string& text,std::vector<Pin>& out,std::string& why){
    out.clear();json::Value d;
    try{if(text.size()>16384){why="too long";return false;}d=json::parseBody(text);}catch(const std::exception&){why="not JSON";return false;}
    if(!d.isObject()){why="not an object";return false;}
    for(auto& m:d.members())if(m.first!="pins"){why="unknown field "+m.first;return false;}
    const json::Value& list=d.get("pins");
    if(!list.isArray()){why="pins is a list";return false;}
    // At most PerPlayer: early, before the pins are read (one per group and point allows no more anyway).
    if(list.items().size()>PerPlayer){why="at most 50 pins";return false;}
    for(auto& p:list.items()){
        if(!p.isObject()){why="a pin is an object";return false;}
        for(auto& m:p.members())if(m.first!="x"&&m.first!="y"&&m.first!="z"&&m.first!="area"&&m.first!="group"&&m.first!="point"){why="unknown field "+m.first;return false;}
        Pin n;bool fine=true;
        for(auto k:{"x","y","z"}){const json::Value& v=p.get(k);if(!v.isInt()&&v.kind()!=json::Value::Real){fine=false;break;}}
        if(!fine){why="x, y and z are numbers";return false;}
        n.x=p.get("x").real();n.y=p.get("y").real();n.z=p.get("z").real();
#ifndef MUTANT_PINS_PLACE
        if(!std::isfinite(n.x)||!std::isfinite(n.y)||!std::isfinite(n.z)||std::fabs(n.x)>Range||std::fabs(n.y)>Range||std::fabs(n.z)>Range){why="a place inside the world";return false;}
#endif
        const json::Value& a=p.get("area");
        if(!a.isNull()&&(!a.isInt()||a.integer()<0||a.integer()>65535)){why="area is 0..65535";return false;}
        n.area=uint32_t(a.integer());
        if(!p.get("group").isInt()||!p.get("point").isInt()||p.get("group").integer()<0||p.get("group").integer()>=Groups||p.get("point").integer()<0||p.get("point").integer()>=Points){why="group 0..4 and point 0..9";return false;}
        n.group=unsigned(p.get("group").integer());n.point=unsigned(p.get("point").integer());
        for(auto& o:out)if(o.group==n.group&&o.point==n.point){why="one pin per group and point";return false;}
        out.push_back(n);}
    return true;
}
// Who asks, and what he wants: his player id (his own set is never his to be handed), where his game is and which
// map it shows (placed: the nearest players' sets first; area: only pins of that map, a pin of area 0 on every map),
// and whose pins he is shown (shown: false for a player he chose not to see).
struct Ask { std::string me;bool placed=false;double x=0,y=0;uint32_t area=0;std::function<bool(const std::string& owner)> shown; };
class Store {
public:
    // A player's set, replacing his last. False: he said it more often than PostsPerMinute (nothing changed).
    bool say(const std::string& owner,const std::string& name,std::vector<Pin> pins,int64_t now){
        auto& s=sets_[owner];
        while(!s.posts.empty()&&s.posts.front()+60<=now)s.posts.pop_front();
#ifndef MUTANT_PINS_RATE
        if(int64_t(s.posts.size())>=PostsPerMinute)return false;
#endif
        s.posts.push_back(now);s.name=name;s.pins=std::move(pins);s.at=now;return true;
    }
    // Every set still fresh that the asker may see, as the read lists them: "players": [{"id","name","pins":[...]}],
    // nearest first (by each player's nearest pin), whole sets only, at most AnswerMax pins in all.
    json::Value read(const Ask& ask,int64_t now){
        prune(now);
        struct Found { double d=0;const std::string* id=nullptr;const Set* set=nullptr;std::vector<const Pin*> pins; };
        std::vector<Found> found;
        for(auto& e:sets_){
            const Set& s=e.second;
#ifndef MUTANT_PINS_STALE
            if(s.at+FreshSeconds<now)continue;
#endif
#ifndef MUTANT_PINS_OWN
            if(e.first==ask.me)continue;
#endif
#ifndef MUTANT_PINS_CHOICE
            if(ask.shown&&!ask.shown(e.first))continue;
#endif
            Found f;f.id=&e.first;f.set=&s;f.d=HUGE_VAL;
            for(auto& p:s.pins){
#ifndef MUTANT_PINS_AREA
                if(ask.area&&p.area&&p.area!=ask.area)continue;
#endif
                f.pins.push_back(&p);if(ask.placed)f.d=std::min(f.d,(p.x-ask.x)*(p.x-ask.x)+(p.y-ask.y)*(p.y-ask.y));}
            if(!f.pins.empty())found.push_back(std::move(f));}
#ifndef MUTANT_PINS_NEAREST
        if(ask.placed)std::stable_sort(found.begin(),found.end(),[](const Found& a,const Found& b){return a.d<b.d;});
#endif
        json::Value list=json::Value::array();size_t given=0;
        for(auto& f:found){
            if(given+f.pins.size()>AnswerMax)continue;   // a set is listed whole or not at all: a route keeps its points
            given+=f.pins.size();
            json::Value v=json::Value::object(),pins=json::Value::array();v.set("id",*f.id);v.set("name",f.set->name);
            for(auto* p:f.pins){json::Value q=json::Value::object();q.set("x",p->x);q.set("y",p->y);q.set("z",p->z);if(p->area)q.set("area",int64_t(p->area));
                q.set("group",int64_t(p->group));q.set("point",int64_t(p->point));pins.push(q);}
            v.set("pins",pins);list.push(v);}
        return list;
    }
    void forget(const std::string& owner){sets_.erase(owner);}   // a player kicked or banned
    size_t sets() const {return sets_.size();}
private:
    struct Set { std::string name;std::vector<Pin> pins;int64_t at=0;std::deque<int64_t> posts; };
    std::map<std::string,Set> sets_;
    // Memory only: a set silent for twice FreshSeconds is dropped (the read leaves out one silent for FreshSeconds; its
    // rate window of a minute is over by then).
    void prune(int64_t now){for(auto it=sets_.begin();it!=sets_.end();){if(it->second.at+2*FreshSeconds<now)it=sets_.erase(it);else ++it;}}
};
}
