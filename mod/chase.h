#pragma once
// Catching each other (jobs: a points match with `catch`; docs/design/party.md): somebody catches, and whoever they touch does next (tag), or catches too (spread) until nobody is free any more. The
// game of whoever catches says whom he touched, and all of them go by that. Header-only and pure: the runner of a job (jobs.h) holds one.
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
namespace mod::chase {
using Vec3=std::array<double,3>;                                      // a job's axes: x, y up, z
enum class Kind : uint8_t { None, Tag, Spread };
struct Way { const char* id;Kind kind;const char* title;const char* what; };
inline constexpr Way Ways[]={{"tag",Kind::Tag,"One at a time","Whoever is caught catches next, and the other one is free again."},{"spread",Kind::Spread,"It spreads","Whoever is caught catches too. The last one who is free wins."}};
inline const Way* find(const std::string& id){for(auto& w:Ways)if(id==w.id)return &w;return nullptr;}
constexpr double TouchM=2,TouchHighM=2.6;constexpr uint64_t RestMs=3000,BackMs=7000;   // so near is touched; whoever was caught catches nobody for so long, and not the one who had them for longer
constexpr unsigned LeadMax=120,LeadDefault=10,HideDefault=30,SecondsLeast=30;   // the others' head start; the shortest match, seconds
class Chase {
public:
    void begin(Kind k,uint64_t self){*this=Chase();kind_=k;self_=self;}
    bool on() const {return kind_!=Kind::None;}
    Kind kind() const {return kind_;}
    const std::set<uint64_t>& it() const {return it_;}
    bool catches(uint64_t id) const {return it_.count(id)>0;}
    // Who plays now. Nobody catches at the beginning, or whoever did has left: the one who began it does, else the first of them by number, the same in every game. early: it is only beginning, and
    // not everybody has said that they are in it. true: somebody else catches from now on than a moment ago.
    bool there(const std::set<uint64_t>& all,const std::optional<uint64_t>& first,uint64_t now,bool early=false){
        if(!on()||all.empty())return false;
        const auto was=it_;if(early&&!began_)it_.clear();
        for(auto i=it_.begin();i!=it_.end();)if(all.count(*i))++i;else i=it_.erase(i);
        if(it_.empty())put(first&&all.count(*first)?*first:*all.begin(),now);
        return it_!=was;}
    bool knows() const {return !it_.empty();}
    // Whom this player touches now, if he is one of those who catch.
    std::optional<uint64_t> touch(const Vec3& me,const std::map<uint64_t,Vec3>& others,const std::set<uint64_t>& all,uint64_t now) const {
        if(!on()||!catches(self_))return std::nullopt;
        const auto s=since_.find(self_);const uint64_t since=s==since_.end()?0:s->second;if(began_&&now<since+RestMs)return std::nullopt;
        std::optional<uint64_t> best;double least=TouchM;
        for(auto& [id,p]:others){if(id==self_||!all.count(id)||catches(id)||(id==by_&&now<since+BackMs)||std::fabs(p[1]-me[1])>TouchHighM)continue;const double d=std::hypot(p[0]-me[0],p[2]-me[2]);if(d<least){least=d;best=id;}}
        return best;}
    // Somebody was caught, whoever says so; by themselves: they are one of those who catch (told to whoever comes later).
    void caught(uint64_t by,uint64_t whom,uint64_t now){
        if(!on())return;
        if(kind_==Kind::Tag){if(it_.size()==1&&catches(whom))return;it_.clear();}else if(catches(whom))return;
        put(whom,now);began_=true;if(whom==self_)by_=by==whom?0:by;}
    size_t free(const std::set<uint64_t>& all) const {size_t n=0;for(auto id:all)n+=!catches(id);return n;}
    bool over(const std::set<uint64_t>& all) const {return kind_==Kind::Spread&&all.size()>1&&!free(all);}   // nobody is left to catch
private:
    void put(uint64_t id,uint64_t now){it_.insert(id);since_[id]=now;}
    Kind kind_=Kind::None;uint64_t self_=0,by_=0;bool began_=false;std::set<uint64_t> it_;std::map<uint64_t,uint64_t> since_;   // began_: somebody was caught already: the first one needs no rest beside the head start
};
}
