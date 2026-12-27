#pragma once
// The group's story save (docs/design/group-story-save.md): what a save is described with, and which of two is further on.
// Shared by the server, the launcher and the mod. The save itself stays opaque bytes, as in storysave_format.h.
#include "storysave_format.h"
#include <cmath>
#include <chrono>
#include <optional>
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
struct Meta { int64_t generation=0,size=0,created=0,age=0;std::string hash,title,by,name,store;Orders done;json::Value cases=json::Value::array(); };   // by: the uploader's account; store: steam, epic or xbox
inline std::string cut(const std::string& s,size_t most){auto t=storysave::title(s);while(t.size()>most){t.pop_back();while(!t.empty()&&(static_cast<unsigned char>(t.back())&192)==128)t.pop_back();if(!t.empty()&&static_cast<unsigned char>(t.back())>=192)t.pop_back();}return t;}
// The ledger's cases a save holds (mod/caseledger.h Saved): whoever goes on from the group's save has them in his world, and his game has to know what
// they were, or a thing that somebody has long taken lies there a second time. Only what is known of them is passed on. Throws when it is no such list.
constexpr size_t CasesMost=400;
inline json::Value cases(const json::Value& v){
    auto out=json::Value::array();if(v.isNull())return out;
    const auto bad=[]{throw std::runtime_error("invalid list of cases");};if(!v.isArray()||v.items().size()>CasesMost)bad();
    for(auto& x:v.items()){
        const auto text=[&](const char* k,size_t most){const auto& s=x.get(k);if(!s.isString()||s.string().empty()||s.string().size()>most||s.string()!=storysave::title(s.string()))bad();return s.string();};
        if(!x.isObject()||!x.get("hash").isInt()||x.get("hash").integer()<1||x.get("hash").integer()>0xffffffffll||!x.get("area").isInt())bad();
        auto o=json::Value::object();o.set("book",text("book",24));o.set("id",text("id",24));o.set("slot",text("slot",20));o.set("hash",x.get("hash").integer());o.set("area",x.get("area").integer());
        for(const char* k:{"x","y","z"}){const auto n=x.get(k).real();if(!(std::fabs(n)<=1e7))bad();o.set(k,n);}
        out.push(o);}
    return out;}
inline json::Value document(const Meta& m,int64_t now,bool whole=true){auto v=json::Value::object();v.set("generation",m.generation);v.set("size",m.size);v.set("sha256",m.hash);v.set("title",m.title);
    v.set("created",m.created);v.set("age",std::max<int64_t>(0,now-m.created));v.set("by",m.by);v.set("name",m.name);v.set("store",m.store);v.set("orders",document(m.done));if(whole&&!m.cases.items().empty())v.set("cases",m.cases);return v;}   // whole: with the cases, which only whoever may take it needs
inline Meta metadata(const json::Value& v){
    Meta m;if(!v.isObject()||!v.get("generation").isInt()||!v.get("size").isInt())throw std::runtime_error("invalid group story save");
    m.generation=v.get("generation").integer();m.size=v.get("size").integer();m.hash=v.get("sha256").string();m.title=v.get("title").string();m.created=v.get("created").integer();m.age=v.get("age").integer();
    m.by=v.get("by").string();m.name=v.get("name").string();m.store=v.get("store").string();m.done=orders(v.get("orders"));m.cases=cases(v.get("cases"));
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

// ---- the player's own things (docs/design/group-story-save.md, "Keeping your own things") ----
// Which things of his own the player had, carried and stored, in each of his newest saves: the mod notes them beside the save's SHA-256, the
// launcher hands them over when a friend's save takes that save's place. An item is what the server's `own` takes (cases.h) and is not looked
// into here. of: the playthrough it was made in, so that a long evening in one story does not push out the others' records. apart: the ledger's shared cases were told apart and are not among them; false for a save written without a server.
constexpr size_t GearSaves=32,GearPerStory=4,GearItems=1000,GearBytes=6u<<20;
// Of the shared cases, every save the game keeps has its note (it may be loaded weeks later): one for each file, and never more than the file holds.
constexpr size_t CasesSaves=96,CasesPerStory=48,CasesAll=16000;
inline constexpr const char* GearFile="story-group-gear.json";       // the mod's: the newest saves with their things
inline constexpr const char* GearNowFile="story-group-gear-now.json"; // the mod's: what went into the save the game is just writing, for a game that ends before it could look at the file
inline constexpr const char* CasesFile="story-group-cases.json";     // the same list for the ledger's cases each of the newest saves holds (mod/caseledger.h Saved): written by the mod, and by the launcher for a save it put in place
inline constexpr const char* CasesNowFile="story-group-cases-now.json";
inline constexpr const char* OwnFile="story-group-own.json";         // the launcher's: what this start has to settle
inline constexpr const char* OwnDoneFile="story-group-own-done.json"; // the mod's: what the server has settled
// Whether what was noted at `began` is what went into the save written at `wrote` (for a game that ended before it could look at its save again).
constexpr int64_t NowSeconds=60;
template<class Time> bool noteOf(Time began,Time wrote){return wrote+std::chrono::seconds(1)>=began&&wrote<=began+std::chrono::seconds(NowSeconds);}
struct Gear {std::string hash;json::Value items=json::Value::array();bool apart=true;std::string of;json::Value cases=json::Value::array();std::string file;};   // cases: kept in a list of their own (CasesFile), noted at the same moment; file: the save's folder there
inline Gear casesOf(const Gear& g){return {g.hash,g.cases,g.apart,g.of,json::Value::array(),g.file};}
using Gears=std::vector<Gear>;            // newest last
inline json::Value things(const json::Value& v){
    if(!v.isArray()||v.items().size()>GearItems)throw std::runtime_error("not a list of things");
    for(auto& x:v.items())if(!x.isObject()||!x.get("hash").isInt()||x.get("hash").integer()<1||x.get("hash").integer()>0xffffffffll)throw std::runtime_error("not a thing");
    return v;}
inline json::Value document(const Gear& g){auto x=json::Value::object();x.set("sha256",g.hash);x.set("of",g.of);if(!g.file.empty())x.set("file",g.file);x.set("apart",g.apart);x.set("items",g.items);return x;}
inline json::Value document(const Gears& all){auto v=json::Value::object(),a=json::Value::array();v.set("format",1);for(auto& g:all)a.push(document(g));v.set("saves",a);return v;}
// Throws when it is no such file: whoever reads it then has no record.
inline Gears gears(const json::Value& v,size_t most=GearSaves){
    if(!v.isObject()||v.get("format").integer()!=1||!v.get("saves").isArray()||v.get("saves").items().size()>most)throw std::runtime_error("not the list of the saves' things");
    Gears out;const auto saves=v.get("saves");
    for(auto& x:saves.items()){Gear g{x.get("sha256").string(),things(x.get("items")),x.get("apart").boolean(),x.get("of").string(),json::Value::array(),x.get("file").string()};if(!storysave::hashText(g.hash))throw std::runtime_error("not a save's fingerprint");out.push_back(std::move(g));}
    return out;}
inline const Gear* find(const Gears& all,const std::string& hash){for(auto it=all.rbegin();it!=all.rend();++it)if(it->hash==hash)return &*it;return nullptr;}
inline void note(Gears& all,Gear g){
    all.erase(std::remove_if(all.begin(),all.end(),[&](const Gear& x){return x.hash==g.hash;}),all.end());all.push_back(std::move(g));
#ifndef MUTANT_GROUPBOOK_GEAR_PUSHED_OUT
    const std::string of=all.back().of;size_t here=0;for(auto& x:all)here+=x.of==of;
    for(auto it=all.begin();here>GearPerStory&&it!=all.end();)if(it->of==of){it=all.erase(it);--here;}else ++it;
#endif
    if(all.size()>GearSaves)all.erase(all.begin(),all.begin()+std::ptrdiff_t(all.size()-GearSaves));}
inline Gears casesList(const json::Value& v){return gears(v,CasesSaves);}
inline void noteCases(Gears& all,Gear g){
    all.erase(std::remove_if(all.begin(),all.end(),[&](const Gear& x){return x.hash==g.hash
#ifndef MUTANT_GROUPBOOK_CASES_WRITTEN_OVER
        ||(!g.file.empty()&&x.file==g.file&&x.of==g.of)   // that file is another save now
#endif
        ;}),all.end());all.push_back(std::move(g));
    const std::string of=all.back().of;size_t here=0,items=0;for(auto& x:all){here+=x.of==of;items+=x.items.items().size();}
    for(auto it=all.begin();here>CasesPerStory&&it!=all.end();)if(it->of==of){items-=it->items.items().size();it=all.erase(it);--here;}else ++it;
#ifndef MUTANT_GROUPBOOK_CASES_UNBOUNDED
    while(all.size()>1&&(all.size()>CasesSaves||items>CasesAll)){items-=all.front().items.items().size();all.erase(all.begin());}
#endif
}
inline json::Value gearNow(const Gear& g){auto x=json::Value::object();x.set("format",1);x.set("of",g.of);x.set("apart",g.apart);x.set("items",g.items);return x;}
inline Gear gearNow(const json::Value& v){if(!v.isObject()||v.get("format").integer()!=1)throw std::runtime_error("not a record of things");return {{},things(v.get("items")),v.get("apart").boolean(),v.get("of").string(),json::Value::array(),{}};}
// What the launcher tells the game at every start: which playthrough it plays (of), and what there is to settle with the server: the takes the player went back on, and the take he plays from. `taken`: the SHA-256 of the save as
// it was put in place; while the newest save is still that one, it holds nothing of his own.
struct Own {std::string of;std::vector<std::string> undo;std::string batch,choice,taken;json::Value items=json::Value::array();bool apart=true;bool any() const {return !undo.empty()||!batch.empty();}};
inline bool batchName(const std::string& b){return !b.empty()&&b.size()<=48&&b.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyz-")==std::string::npos;}
inline bool gearChoice(const std::string& c){return c=="own"||c=="both"||c=="save";}
inline json::Value texts(const std::vector<std::string>& all){auto v=json::Value::array();for(auto& x:all)v.push(x);return v;}
inline std::vector<std::string> batches(const json::Value& v){std::vector<std::string> out;for(auto& x:v.items()){if(!x.isString()||!batchName(x.string())||out.size()>=16)throw std::runtime_error("not a take");out.push_back(x.string());}return out;}
inline json::Value document(const Own& o){auto v=json::Value::object();v.set("format",1);v.set("of",o.of);v.set("undo",texts(o.undo));
    if(!o.batch.empty()){auto t=json::Value::object();t.set("batch",o.batch);t.set("choice",o.choice);t.set("taken",o.taken);t.set("apart",o.apart);t.set("items",o.items);v.set("take",t);}
    return v;}
inline Own own(const json::Value& v){
    if(!v.isObject()||v.get("format").integer()!=1)throw std::runtime_error("not a take's things");
    Own o;o.of=v.get("of").string();const auto undo=v.get("undo");o.undo=batches(undo);const auto t=v.get("take");if(t.isNull())return o;
    o.batch=t.get("batch").string();o.choice=t.get("choice").string();o.taken=t.get("taken").string();o.items=things(t.get("items"));o.apart=t.get("apart").boolean();
    if(!batchName(o.batch)||!gearChoice(o.choice)||!storysave::hashText(o.taken))throw std::runtime_error("not a take's things");
    return o;}
struct OwnDone {std::vector<std::string> undo;std::string batch;};   // batch: "" while the server could not carry the take out
inline json::Value document(const OwnDone& d){auto v=json::Value::object();v.set("format",1);v.set("undo",texts(d.undo));v.set("batch",d.batch);return v;}
inline OwnDone ownDone(const json::Value& v){
    if(!v.isObject()||v.get("format").integer()!=1)throw std::runtime_error("not an answer about a take");
    OwnDone d;const auto undo=v.get("undo");d.undo=batches(undo);d.batch=v.get("batch").string();if(!d.batch.empty()&&!batchName(d.batch))throw std::runtime_error("not an answer about a take");return d;}

// ---- the next start (mod/groupmenu.h, launcher/groupflow.h) ----
// Another save is only put in place between two starts, by the launcher. What it would ask the player then it tells the game while that runs, with the save
// of his that can come back; the game's menu shows it and writes down what he wants. The next start does that, but only while it is still about the same
// save of the group: if the group has got further, he is asked again.
inline constexpr const char* TurnFile="story-group-turn.json";       // the launcher's
inline constexpr const char* WishFile="story-group-wish.json";       // the game's
constexpr size_t TurnBytes=64u<<10;
struct Turn {
    std::string of,kind,name,title,gear;                              // of: the playthrough; kind: "ahead", "moved", "own" (he stayed with his own), "split", "" nothing; name, title: of the group's save; gear: what becomes of his own things ("own", "both", "save"; "" this server shares no cargo)
    int64_t epoch=0,generation=0;Orders gained,lost;bool sure=true;   // as launcher/groupflow.h Decision
    struct Back { std::string of,by,title;int64_t at=0;Orders again; };std::optional<Back> back;   // his own save from before he took one. of: the fingerprint of the one he took; by: whose that was; at: when; again: what is to do again then
};
struct Wish { std::string of,say,back;int64_t epoch=0,generation=0; };   // say: "yes", "no" about the group's save; "undo" with `back`, Turn::Back::of
inline bool turnKind(const std::string& k){return k.empty()||k=="ahead"||k=="moved"||k=="own"||k=="split";}
inline json::Value document(const Turn& t){auto v=json::Value::object();v.set("format",1);v.set("of",t.of);v.set("kind",t.kind);
    if(!t.kind.empty()){v.set("name",t.name);v.set("title",t.title);v.set("gear",t.gear);v.set("epoch",t.epoch);v.set("generation",t.generation);v.set("gained",document(t.gained));v.set("lost",document(t.lost));v.set("sure",t.sure);}
    if(t.back){auto b=json::Value::object();b.set("of",t.back->of);b.set("by",t.back->by);b.set("title",t.back->title);b.set("at",t.back->at);b.set("again",document(t.back->again));v.set("back",b);}
    return v;}
inline Turn turn(const json::Value& v){
    const auto bad=[]{throw std::runtime_error("not what the next start is about");};if(!v.isObject()||v.get("format").integer()!=1)bad();
    Turn t;t.of=v.get("of").string();t.kind=v.get("kind").string();if(!turnKind(t.kind))bad();
    if(!t.kind.empty()){t.name=cut(v.get("name").string(),NameBytes);t.title=storysave::title(v.get("title").string());t.gear=v.get("gear").string();t.epoch=v.get("epoch").integer();t.generation=v.get("generation").integer();
        t.gained=known(v.get("gained"));t.lost=known(v.get("lost"));t.sure=v.get("sure").boolean();if(t.epoch<=0||t.generation<=0||(!t.gear.empty()&&!gearChoice(t.gear)))bad();}
    if(v.has("back")){const auto b=v.get("back");Turn::Back x{b.get("of").string(),cut(b.get("by").string(),NameBytes),storysave::title(b.get("title").string()),b.get("at").integer(),known(b.get("again"))};if(x.of.empty()||x.of.size()>64)bad();t.back=std::move(x);}
    return t;}
inline json::Value document(const Wish& w){auto v=json::Value::object();v.set("format",1);v.set("of",w.of);v.set("say",w.say);if(w.say=="undo")v.set("back",w.back);else{v.set("epoch",w.epoch);v.set("generation",w.generation);}return v;}
inline Wish wish(const json::Value& v){
    Wish w;if(v.isObject()&&v.get("format").integer()==1){w.of=v.get("of").string();w.say=v.get("say").string();w.back=v.get("back").string();w.epoch=v.get("epoch").integer(0);w.generation=v.get("generation").integer(0);}
    if(w.of.empty()||(w.say!="yes"&&w.say!="no"&&w.say!="undo")||(w.say=="undo"&&w.back.empty()))throw std::runtime_error("not a wish for the next start");
    return w;}
// Whether a wish is still about what there is: the same story, and the very save he was shown.
inline bool about(const Wish& w,const std::string& of,int64_t epoch,int64_t generation){return w.of==of&&w.say!="undo"
#ifndef MUTANT_GROUPBOOK_WISH_ANY
    &&w.epoch==epoch&&w.generation==generation
#endif
    ;}
}
