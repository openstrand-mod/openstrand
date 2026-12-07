#pragma once
// Strand contracts (README, "Strand contracts"): the players each player has a strand contract with, as his game makes
// and cancels them with the gateway call `setStrand` ({"add":[ids],"del":[ids]}, OTGCSetStrandBody) and reads them
// back with `getRelationships` ({"strand":[{"uid","t"}],"history":[...]}, OTGCGetRelationshipsResponse); static
// research in ../mod/game_offsets.md, "Strand contracts". Header only, so the server's builds need no new source.
// A contract is one player's choice and says nothing to the other: it puts that builder's objects, locker cases and
// lost cargo first in what the server hands the contracting player's game (world.cpp, `curate` and findMissions).
#include "../common/json.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
namespace world::contracts {
// PerPlayer: the game's own most (its strand manager clamps the count from its config to 30). Batch: ids in one call,
// add and del together. History: the players listed as met (likes given or received), newest first.
constexpr size_t PerPlayer=30,Batch=64,History=50,MaxIdBytes=96;
struct Entry { std::string id;int64_t since=0; };
// A setStrand body: {"add":[ids],"del":[ids]}, either may be missing. False with `why` for any other form: not an
// object, a field that is not known, a list that is not a list of ids, more than Batch ids in all.
inline bool read(const json::Value& in,std::vector<std::string>& add,std::vector<std::string>& del,std::string& why){
    add.clear();del.clear();
    if(!in.isObject()){why="the body is an object";return false;}
    for(auto& m:in.members())if(m.first!="add"&&m.first!="del"){why="unknown field "+m.first;return false;}
    for(auto [key,out]:{std::pair<const char*,std::vector<std::string>*>{"add",&add},{"del",&del}}){
        const json::Value& list=in.get(key);
        if(list.isNull())continue;
        if(!list.isArray()){why=std::string(key)+" is a list of player ids";return false;}
        for(auto& x:list.items()){
            if(!x.isString()||x.string().empty()||x.string().size()>MaxIdBytes){why=std::string(key)+" is a list of player ids";return false;}
            out->push_back(x.string());}}
    if(add.size()+del.size()>Batch){why="at most 64 ids in one call";return false;}
    return true;
}
class Store {
public:
    struct Change { size_t added=0,removed=0,refused=0; };
    // One setStrand of `me`: what it cancels goes first, then what it adds, in the order sent. An id is added when
    // `known` says it is a player of this world, it is not his own, he has no contract with it yet and has fewer than
    // PerPlayer; any other is counted as refused and changes nothing. A cancelled id he has no contract with is nothing.
    Change set(const std::string& me,const std::vector<std::string>& add,const std::vector<std::string>& del,int64_t now,
               const std::function<bool(const std::string&)>& known){
        Change c;auto& mine=by_[me];
        for(auto& d:del){
#ifndef MUTANT_CONTRACTS_DEL
            auto it=std::find_if(mine.begin(),mine.end(),[&](const Entry& e){return e.id==d;});
            if(it!=mine.end()){mine.erase(it);++c.removed;}
#else
            (void)d;
#endif
        }
        for(auto& a:add){
            const bool there=std::any_of(mine.begin(),mine.end(),[&](const Entry& e){return e.id==a;});
            if(there)continue;
#ifndef MUTANT_CONTRACTS_SELF
            if(a==me){++c.refused;continue;}
#endif
#ifndef MUTANT_CONTRACTS_UNKNOWN
            if(!known(a)){++c.refused;continue;}
#endif
#ifndef MUTANT_CONTRACTS_CAP
            if(mine.size()>=PerPlayer){++c.refused;continue;}
#endif
            mine.push_back(Entry{a,now});++c.added;}
        if(mine.empty())by_.erase(me);
        return c;}
    // His contracts, the oldest first.
    std::vector<Entry> of(const std::string& me) const {auto f=by_.find(me);return f==by_.end()?std::vector<Entry>{}:f->second;}
    std::set<std::string> ids(const std::string& me) const {std::set<std::string> out;for(auto& e:of(me))out.insert(e.id);return out;}
    // The owner removes a player: his contracts, and every contract with him. Returns how many went.
    size_t drop(const std::string& player){
        size_t n=0;
#ifndef MUTANT_CONTRACTS_REMOVE
        if(auto f=by_.find(player);f!=by_.end()){n+=f->second.size();by_.erase(f);}
        for(auto it=by_.begin();it!=by_.end();){
            auto& l=it->second;const size_t before=l.size();
            l.erase(std::remove_if(l.begin(),l.end(),[&](const Entry& e){return e.id==player;}),l.end());
            n+=before-l.size();
            if(l.empty())it=by_.erase(it);else ++it;}
#else
        (void)player;
#endif
        return n;}
    bool empty() const {return by_.empty();}
    // Saved with the world as [{"player","with":[{"id","since"}]}]. A list with a player who is not `known`, an id that
    // is not, his own id, the same id twice, or more than PerPlayer is refused (it throws) and changes nothing.
    json::Value save() const {
        json::Value out=json::Value::array();
#ifndef MUTANT_CONTRACTS_SAVE_LOST
        for(auto& p:by_){
            json::Value v=json::Value::object(),with=json::Value::array();v.set("player",p.first);
            for(auto& e:p.second){json::Value w=json::Value::object();w.set("id",e.id);w.set("since",e.since);with.push(w);}
            v.set("with",with);out.push(v);}
#endif
        return out;}
    void load(const json::Value& v,const std::function<bool(const std::string&)>& known){
        std::map<std::string,std::vector<Entry>> next;
        if(!v.isNull()&&!v.isArray())throw std::runtime_error("world file: bad contracts");
        for(auto& p:v.items()){
            const std::string player=p.get("player").string();const json::Value& with=p.get("with");
            if(!known(player)||next.count(player)||!with.isArray()||with.items().empty()||with.items().size()>PerPlayer)throw std::runtime_error("world file: bad contracts");
            auto& mine=next[player];
            for(auto& w:with.items()){
                const std::string id=w.get("id").string();
                if(!known(id)||id==player||!w.get("since").isInt()||std::any_of(mine.begin(),mine.end(),[&](const Entry& e){return e.id==id;}))
                    throw std::runtime_error("world file: bad contracts");
                mine.push_back(Entry{id,w.get("since").integer()});}}
        by_=std::move(next);}
private:
    std::map<std::string,std::vector<Entry>> by_;   // player id -> his contracts, oldest first
};
}
