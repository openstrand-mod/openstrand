#pragma once
// Delivery board: transient summaries, one authenticated owner per row. No game state is changed.
#include "../common/json.h"
#include <map>
#include <set>
#include <stdexcept>
#include <string>
namespace world::board {
constexpr size_t OrdersMax=64,PlayersMax=1024;
constexpr int64_t WaitMs=10000,StaleSeconds=60;
inline void fields(const json::Value& v,const std::set<std::string>& allowed){
    if(!v.isObject())throw std::runtime_error("board object expected");
    for(auto& k:v.members())if(!allowed.count(k.first))throw std::runtime_error("unknown board field");
}
// IDs and destinations stay strings: a mission id need not fit a JSON number; unresolved metadata says unknown.
inline json::Value summary(const json::Value& in){
    fields(in,{"orders"});auto& orders=in.get("orders");
    if(!orders.isArray()||orders.items().size()>OrdersMax)throw std::runtime_error("board order limit");
    std::set<std::string> ids;
    for(auto& o:orders.items()){
        fields(o,{"id","number","destination","cargo","weight","premium","grade"});
        auto id=o.get("id").string();
        if(id.empty()||id.size()>16||id.find_first_not_of("0123456789abcdef")!=std::string::npos||!ids.insert(id).second)throw std::runtime_error("board order id");
        for(auto key:{"destination","weight","grade"}){
            auto& s=o.get(key);if(!s.isString()||s.string().empty()||s.string().size()>128)throw std::runtime_error("board text");
            for(unsigned char c:s.string())if(c<32||c==127)throw std::runtime_error("board control character");}
        for(auto key:{"number","cargo"})if(!o.get(key).isInt()||o.get(key).integer()<-1||o.get(key).integer()>1000000)throw std::runtime_error("board count");
        if(o.get("premium").kind()!=json::Value::Bool&&!o.get("premium").isNull())throw std::runtime_error("board premium");
    }
    return in;
}
class Store {
    struct Entry {std::string name;json::Value orders;int64_t seen=0,posted=0;};
    std::map<std::string,Entry> entries_;
public:
    void prune(int64_t now){
#ifndef MUTANT_BOARD_FOREVER
        for(auto i=entries_.begin();i!=entries_.end();)if(now>i->second.seen+StaleSeconds)i=entries_.erase(i);else ++i;
#else
        (void)now;
#endif
    }
    // A GET is the liveness signal, so an unchanged order need never be reposted.
    void touch(const std::string& id,int64_t now){auto i=entries_.find(id);if(i!=entries_.end())i->second.seen=now;}
    bool put(const std::string& id,const std::string& name,const json::Value& in,int64_t now,int64_t putCooldownSeconds=WaitMs/1000){
        auto v=summary(in);prune(now);auto old=entries_.find(id);
        if(old!=entries_.end()&&old->second.orders.dump()==v.get("orders").dump()){old->second.seen=now;return true;}
        if(old!=entries_.end()&&now<old->second.posted+putCooldownSeconds)return false;
        if(old==entries_.end()&&entries_.size()>=PlayersMax)throw std::runtime_error("board player limit");
#ifdef MUTANT_BOARD_OTHERS
        for(auto& e:entries_)e.second.orders=v.get("orders");
#endif
        entries_[id]=Entry{name,v.get("orders"),now,now};return true;
    }
    void erase(const std::string& id){entries_.erase(id);}
    json::Value read(int64_t now){prune(now);auto out=json::Value::array();
        for(auto& [id,e]:entries_){auto row=json::Value::object();row.set("id",id);row.set("name",e.name);row.set("orders",e.orders);out.push(row);}return out;}
};
}
