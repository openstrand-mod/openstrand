#pragma once
// The group's story save (docs/design/group-story-save.md): what a save is described with, and which of two is further on.
// Shared by the server, the launcher and the mod. The save itself stays opaque bytes, as in storysave_format.h.
#include "storysave_format.h"
#include <vector>
namespace world::groupstory {
constexpr size_t MaxOrders=96,StoreBytes=16,NameBytes=64;   // the game has 48 main orders
constexpr int64_t MaxOrderId=99999;
using Orders=std::vector<int64_t>;      // the completed MAIN orders, ascending, each once
// The story's 48 main orders: the game's id and the number the player reads ("Order No. 19"). Only these count. The game's own table has further
// entries of the main category (0x3d30d9 is a second number 14) that are no step of the story.
struct Main { int64_t id;int number; };
inline constexpr Main Mains[]={
    {10,1},{20,2},{30,3},{50,4},{60,5},{70,7},{75,8},{80,9},{120,14},{130,16},{140,18},{142,19},{144,20},{146,21},{150,22},{160,23},
    {170,24},{180,27},{185,28},{210,30},{220,32},{230,33},{240,34},{270,38},{320,39},{340,41},{360,43},{370,44},{400,52},{410,51},{430,46},{460,49},
    {470,50},{480,53},{500,54},{510,55},{530,58},{540,59},{550,60},{560,61},{590,62},{600,63},{610,64},{615,65},{630,67},{640,68},{650,69},{660,70}};
inline int number(int64_t id){for(auto& m:Mains)if(m.id==id)return m.number;return 0;}   // 0: not a main order of the story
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

// ---- which orders a save on this PC has (mod/groupbook.h writes it, the launcher reads it) ----
// A save says nothing about its orders by itself, so the mod notes them beside the save's SHA-256 each time the game wrote one. Bound to the
// bytes and to nothing else: an undone, restored or moved save keeps its line, and a save the mod never saw has none.
constexpr size_t BookLines=128,BookBytes=128u<<10;
struct Line {std::string hash;Orders done;};      // done may be empty here: a story that has only begun
using Book=std::vector<Line>;                     // newest last
inline Orders known(const json::Value& v){return v.isArray()&&v.items().empty()?Orders{}:orders(v);}
inline json::Value document(const Book& b){auto v=json::Value::object(),a=json::Value::array();v.set("format",1);
    for(auto& l:b){auto x=json::Value::object();x.set("sha256",l.hash);x.set("orders",document(l.done));a.push(x);}
    v.set("saves",a);return v;}
// Throws when it is no such file; whoever reads it then has an empty book, which only means that nothing is compared.
inline Book book(const json::Value& v){
    if(!v.isObject()||v.get("format").integer()!=1||!v.get("saves").isArray()||v.get("saves").items().size()>BookLines)throw std::runtime_error("not the list of the saves' orders");
    Book b;const auto saves=v.get("saves");
    for(auto& x:saves.items()){Line l{x.get("sha256").string(),known(x.get("orders"))};if(!storysave::hashText(l.hash))throw std::runtime_error("not a save's fingerprint");b.push_back(l);}
    return b;}
inline const Line* find(const Book& b,const std::string& hash){for(auto it=b.rbegin();it!=b.rend();++it)if(it->hash==hash)return &*it;return nullptr;}
inline void note(Book& b,const std::string& hash,const Orders& done){
    b.erase(std::remove_if(b.begin(),b.end(),[&](const Line& l){return l.hash==hash;}),b.end());b.push_back({hash,done});
    if(b.size()>BookLines)b.erase(b.begin(),b.begin()+std::ptrdiff_t(b.size()-BookLines));}
}
