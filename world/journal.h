#pragma once
// What happened to a player's cargo and to the group's story, kept for whoever was not there (docs/design/group-menu.md). The ledger (cases.h) knows
// where a case is now and forgets a delivered one after ten minutes; the journal keeps the line about it: who, what, whose, and enough of the thing
// itself to give it back when somebody used it up by mistake. World calls this under its lock; every time is server seconds.
#include "cases.h"
#include <deque>
#include <optional>
namespace world::journal {
constexpr size_t LinesMax=4000,PlayerMax=300,ThingsMax=40,OrdersMax=64;
constexpr int64_t SameSeconds=600;             // lines of one kind by one player about one item within this are one line with a count
constexpr int64_t UndoSeconds=7*24*3600;
constexpr const char* Everybody="*";
using Thing=cases::Store::StashItem;
struct Line {
    uint64_t id=0;int64_t at=0;
    std::string kind,by,byName,whom;             // by: the account that did it, "" nobody's (a MULE, the time); whom: the account it is about, or Everybody
    uint32_t hash=0;int64_t count=1,mission=0;
    int64_t kept=0,made=0,waiting=0;              // gear: what became of the player's things
    std::vector<int64_t> orders;                  // story: the orders that were finished
    std::vector<Thing> things;std::vector<std::string> cases;   // what can be given back, and the case each was
    bool undone=false;
};
inline bool known(const std::string& k){for(const char* x:{"taken","delivered","given","stolen","dropped","lost","gone","gear","fetched","aside","story","split","moved"})if(k==x)return true;return false;}
class Book {
public:
    void note(Line l,int64_t now){
        l.at=now;
#ifndef MUTANT_JOURNAL_EVERY_LINE
        // The same again: one line that grows. Not one its reader has seen: a count that changes behind his back would be news nobody shows.
        for(auto i=lines_.rbegin();i!=lines_.rend()&&now-i->at<SameSeconds;++i){
            if(l.kind=="gear"||l.kind=="story"||l.kind=="split"||l.kind=="moved")break;
            if(i->kind!=l.kind||i->by!=l.by||i->whom!=l.whom||i->hash!=l.hash||i->mission!=l.mission||i->undone||i->id<=seen(l.whom))continue;
            l.count+=i->count;auto things=std::move(i->things);auto was=std::move(i->cases);
            for(size_t n=0;n<l.things.size()&&things.size()<ThingsMax;++n){things.push_back(l.things[n]);was.push_back(l.cases[n]);}
            l.things=std::move(things);l.cases=std::move(was);
            lines_.erase(std::next(i).base());break;}
#endif
        l.id=++counter_;lines_.push_back(std::move(l));trim(lines_.back().whom);}
    // What this player may read, the newest first: about him, by him, and what is everybody's.
    std::vector<const Line*> of(const std::string& me) const {std::vector<const Line*> out;
        for(auto i=lines_.rbegin();i!=lines_.rend()&&out.size()<PlayerMax;++i)
#ifndef MUTANT_JOURNAL_OTHERS
            if(i->whom==me||i->by==me||i->whom==Everybody)
#endif
                out.push_back(&*i);
        return out;}
    uint64_t last() const {return counter_;}
    // Up to which line he has read. Somebody who was never here has nothing to catch up on.
    uint64_t seen(const std::string& me) const {const auto i=seen_.find(me);return i==seen_.end()?0:i->second;}
    bool meet(const std::string& me){return seen_.size()<SeenMax&&seen_.emplace(me,counter_).second;}
    bool read(const std::string& me,uint64_t id){auto& s=seen_[me];id=std::min(id,counter_);
#ifndef MUTANT_JOURNAL_SEEN_BACK
        if(id<=s)return false;
#endif
        s=id;return true;}
    static bool canUndo(const Line& l,const std::string& me,int64_t now){
        return (l.kind=="gone"||l.kind=="lost")&&!l.things.empty()
#ifndef MUTANT_JOURNAL_UNDO_ANYONES
            &&l.by==me
#endif
#ifndef MUTANT_JOURNAL_UNDO_TWICE
            &&!l.undone
#endif
#ifndef MUTANT_JOURNAL_UNDO_FOREVER
            &&now-l.at<=UndoSeconds
#endif
            ;}
    // He plays on from a save of before he ended this case (used it up, broke or lost it): it is in that save, so his line gives it back no more.
    // False when he has had it back already.
    bool again(const std::string& me,const std::string& id){
        for(auto& l:lines_)if(l.by==me)for(size_t n=0;n<l.cases.size();++n)if(l.cases[n]==id){
#ifndef MUTANT_JOURNAL_AGAIN_TWICE
            if(l.undone)return false;
#endif
            l.things.erase(l.things.begin()+std::ptrdiff_t(n));l.cases.erase(l.cases.begin()+std::ptrdiff_t(n));++version_;return true;}
        return true;}
    Line* find(uint64_t id){for(auto& l:lines_)if(l.id==id)return &l;return nullptr;}
    void changed(Line& l){l.undone=true;++version_;}
    uint64_t version() const {return counter_+version_;}
    size_t size() const {return lines_.size();}
    bool empty() const {return lines_.empty()&&seen_.empty();}
    json::Value save() const {
        auto v=json::Value::object(),list=json::Value::array(),seen=json::Value::object();v.set("counter",counter_);v.set("version",version_);
        for(auto& l:lines_){auto e=json::Value::object();e.set("id",l.id);e.set("at",l.at);e.set("kind",l.kind);e.set("by",l.by);e.set("name",l.byName);e.set("whom",l.whom);e.set("hash",l.hash);e.set("count",l.count);e.set("mission",l.mission);
            if(l.kept||l.made||l.waiting){e.set("kept",l.kept);e.set("made",l.made);e.set("waiting",l.waiting);}
            if(!l.orders.empty()){auto o=json::Value::array();for(auto n:l.orders)o.push(n);e.set("orders",o);}
            if(l.undone)e.set("undone",true);
            if(!l.things.empty()){auto t=json::Value::array();for(size_t n=0;n<l.things.size();++n){auto x=thing(l.things[n]);x.set("case",l.cases[n]);t.push(x);}e.set("things",t);}
            list.push(e);}
        for(auto& [who,id]:seen_)seen.set(who,id);
        v.set("lines",list);v.set("seen",seen);return v;}
    void load(const json::Value& v){
        Book b;if(v.isNull()){*this=std::move(b);return;}
        const auto bad=[]{throw std::runtime_error("world file: bad journal");};
        if(!v.isObject()||v.get("counter").integer(-1)<0||v.get("version").integer(-1)<0)bad();
        b.counter_=uint64_t(v.get("counter").integer());b.version_=uint64_t(v.get("version").integer());uint64_t before=0;
        for(auto& e:v.get("lines").items()){Line l;l.id=uint64_t(e.get("id").integer(0));l.at=e.get("at").integer(-1);l.kind=e.get("kind").string();l.by=e.get("by").string();l.byName=e.get("name").string();l.whom=e.get("whom").string();
            const auto hash=e.get("hash").integer(0);l.count=e.get("count").integer(0);l.mission=e.get("mission").integer(0);l.kept=e.get("kept").integer(0);l.made=e.get("made").integer(0);l.waiting=e.get("waiting").integer(0);l.undone=e.get("undone").boolean();
            if(l.id<=before||l.id>b.counter_||l.at<0||!known(l.kind)||l.whom.empty()||hash<0||hash>0xffffffffll||l.count<1||l.mission<0||l.kept<0||l.made<0||l.waiting<0||b.lines_.size()>=LinesMax)bad();
            before=l.id;l.hash=uint32_t(hash);
            for(auto& o:e.get("orders").items()){if(!o.isInt()||l.orders.size()>=OrdersMax)bad();l.orders.push_back(o.integer());}
            for(auto& t:e.get("things").items()){Thing x;if(!read(t,x)||l.things.size()>=ThingsMax)bad();l.things.push_back(x);l.cases.push_back(t.get("case").string());}
            b.lines_.push_back(std::move(l));}
        for(auto& kv:v.get("seen").members()){if(kv.second.integer(-1)<0||uint64_t(kv.second.integer())>b.counter_||b.seen_.size()>=SeenMax)bad();b.seen_[kv.first]=uint64_t(kv.second.integer());}
        *this=std::move(b);}
    static json::Value thing(const Thing& x){auto t=json::Value::object();t.set("hash",x.hash);auto life=json::Value::array();for(auto n:x.life)life.push(n);t.set("life",life);t.set("amount",x.amount);t.set("where",x.where);if(!x.carrier.empty())t.set("carrier",x.carrier);if(x.slot)t.set("slot",x.slot);return t;}
private:
    static constexpr size_t SeenMax=100000;
    static bool read(const json::Value& t,Thing& x){
        const auto h=t.get("hash").integer(0),slot=t.get("slot").integer(0);const auto& life=t.get("life");
        if(h<1||h>0xffffffffll||slot<0||slot>255||!life.isArray()||life.items().size()!=2)return false;
        x.hash=uint32_t(h);x.life={life.items()[0].real(),life.items()[1].real()};x.amount=t.get("amount").real();x.where=t.get("where").string();x.carrier=t.get("carrier").string();x.slot=int(slot);
        return std::isfinite(x.life[0])&&std::isfinite(x.life[1])&&std::isfinite(x.amount)&&x.amount>=0;}
    void trim(const std::string whom){
#ifndef MUTANT_JOURNAL_PLAYER_CAP
        size_t his=0;for(auto& l:lines_)his+=l.whom==whom;
        for(auto i=lines_.begin();his>PlayerMax&&i!=lines_.end();)if(i->whom==whom){i=lines_.erase(i);--his;}else ++i;
#endif
#ifndef MUTANT_JOURNAL_CAP
        while(lines_.size()>LinesMax)lines_.pop_front();
#endif
        }
    std::deque<Line> lines_;std::map<std::string,uint64_t> seen_;uint64_t counter_=0,version_=0;   // version_: undos, which change a line without a new number
};
}
