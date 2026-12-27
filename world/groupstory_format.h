#pragma once
// The group's story save (docs/design/group-story-save.md): what a save is described with, and which of two is further on.
// Shared by the server, the launcher and the mod. The save itself stays opaque bytes, as in storysave_format.h.
#include "storysave_format.h"
#include <vector>
namespace world::groupstory {
constexpr size_t MaxOrders=96,StoreBytes=16,NameBytes=64;   // the game has 48 main orders
constexpr int64_t MaxOrderId=99999;
using Orders=std::vector<int64_t>;      // the completed MAIN orders, ascending, each once
enum class Relation {Same,Ahead,Behind,Split};   // how the second set stands to the first
inline const char* word(Relation r){return r==Relation::Same?"same":r==Relation::Ahead?"ahead":r==Relation::Behind?"behind":"split";}
inline Relation relation(const Orders& group,const Orders& mine){
    const bool holdsGroup=std::includes(mine.begin(),mine.end(),group.begin(),group.end()),holdsMine=std::includes(group.begin(),group.end(),mine.begin(),mine.end());
#ifdef MUTANT_GROUPSTORY_COUNTS
    return mine.size()==group.size()?Relation::Same:mine.size()>group.size()?Relation::Ahead:Relation::Behind;   // more orders is not further on
#endif
    return holdsGroup&&holdsMine?Relation::Same:holdsGroup?Relation::Ahead:holdsMine?Relation::Behind:Relation::Split;}
inline json::Value document(const Orders& o){auto v=json::Value::array();for(auto id:o)v.push(id);return v;}
// Throws when it is not a set of order ids: an unknown set is never compared.
inline Orders orders(const json::Value& v){
    if(!v.isArray()||v.items().empty()||v.items().size()>MaxOrders)throw std::runtime_error("the completed orders are missing or too many");
    Orders out;for(auto& x:v.items()){
        if(!x.isInt()||x.integer()<=0||x.integer()>MaxOrderId)throw std::runtime_error("not an order id");
#ifndef MUTANT_GROUPSTORY_ORDER_FORM
        if(!out.empty()&&x.integer()<=out.back())throw std::runtime_error("the completed orders are not in order");
#endif
        out.push_back(x.integer());}
    return out;}
struct Meta { int64_t generation=0,size=0,created=0,age=0;std::string hash,title,by,name,store;Orders done; };   // by: the uploader's account; store: steam, epic or xbox
inline std::string cut(const std::string& s,size_t most){auto t=storysave::title(s);while(t.size()>most){t.pop_back();while(!t.empty()&&(static_cast<unsigned char>(t.back())&192)==128)t.pop_back();if(!t.empty()&&static_cast<unsigned char>(t.back())>=192)t.pop_back();}return t;}
inline json::Value document(const Meta& m,int64_t now){auto v=json::Value::object();v.set("generation",m.generation);v.set("size",m.size);v.set("sha256",m.hash);v.set("title",m.title);
    v.set("created",m.created);v.set("age",std::max<int64_t>(0,now-m.created));v.set("by",m.by);v.set("name",m.name);v.set("store",m.store);v.set("orders",document(m.done));return v;}
inline Meta metadata(const json::Value& v){
    Meta m;if(!v.isObject()||!v.get("generation").isInt()||!v.get("size").isInt())throw std::runtime_error("invalid group story save");
    m.generation=v.get("generation").integer();m.size=v.get("size").integer();m.hash=v.get("sha256").string();m.title=v.get("title").string();m.created=v.get("created").integer();m.age=v.get("age").integer();
    m.by=v.get("by").string();m.name=v.get("name").string();m.store=v.get("store").string();m.done=orders(v.get("orders"));
    if(m.generation<=0||m.size<=0||m.size>int64_t(storysave::MaxBytes)||!storysave::hashText(m.hash)||m.title!=storysave::title(m.title)||m.name!=cut(m.name,NameBytes)||m.store.size()>StoreBytes||m.age<0)throw std::runtime_error("invalid group story save");
    return m;}
}
