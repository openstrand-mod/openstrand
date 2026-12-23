#pragma once
// What players told the host about others and their jobs (POST .../coop/report): one entry for each player or job and reason, with who said it, so that ten
// players about one thing are one thing to look at. The words a player wrote last in the chat are kept with it, since the chat itself is forgotten.
// Only the host reads them (GET .../coop/owner/reports) and says when one is dealt with; what nobody deals with goes after KeptSeconds. Saved with the
// world. Pure: the World calls it under its lock with the player it identified.
#include "../common/json.h"
#include <algorithm>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>
namespace world::reports {
constexpr size_t Most=300,ByMost=50,SaidMost=10,PerWindow=10;
constexpr int64_t WindowSeconds=3600,KeptSeconds=90*24*3600;
// words: a name, a chat, the texts of a job; play: how somebody plays; broken: a job that cannot be done.
inline bool whyOk(const std::string& w,bool job){return w=="words"||(job?w=="broken":w=="play");}
struct Entry { std::string id,about,name,author,why;bool job=false;int64_t first=0,last=0;std::map<std::string,std::string> by;std::vector<std::string> said; };
class Store {
public:
    enum class Told : uint8_t { New,Again,TooMany };   // Again: he had said that already
    Told tell(const std::string& who,const std::string& whoName,Entry e,int64_t now){
        auto& t=times_[who];while(!t.empty()&&now-t.front()>=WindowSeconds)t.pop_front();
        auto i=std::find_if(all_.begin(),all_.end(),[&](const Entry& x){return x.job==e.job&&x.about==e.about&&x.why==e.why;});
        if(i!=all_.end()&&i->by.count(who))return Told::Again;
        if(t.size()>=PerWindow)return Told::TooMany;
        t.push_back(now);
        if(i==all_.end()){e.id="r"+std::to_string(next_++);e.first=now;e.by.clear();all_.push_back(std::move(e));i=all_.end()-1;}
        else{   // the first words stay: they are what the first reporter saw; what came later is added
            i->name=e.name;for(auto& s:e.said)if(std::find(i->said.begin(),i->said.end(),s)==i->said.end()){if(i->said.size()>=2*SaidMost)i->said.erase(i->said.begin()+long(SaidMost));i->said.push_back(std::move(s));}}
        i->last=now;if(i->by.size()<ByMost)i->by[who]=whoName;
        // Full: what the fewest said goes, the oldest of those first, never what was told just now. Many small reports cannot push out one that ten players made.
        if(all_.size()>Most){auto least=all_.end();for(auto x=all_.begin();x!=all_.end();++x)if(x!=i&&(least==all_.end()||x->by.size()<least->by.size()))least=x;if(least!=all_.end())all_.erase(least);}
        ++changes_;return Told::New;}
    bool done(const std::string& id){
        auto i=std::find_if(all_.begin(),all_.end(),[&](const Entry& x){return x.id==id;});if(i==all_.end())return false;
        all_.erase(i);++changes_;return true;}
    void prune(int64_t now){
        const auto n=all_.size();all_.erase(std::remove_if(all_.begin(),all_.end(),[&](const Entry& x){return now-x.last>=KeptSeconds;}),all_.end());if(n!=all_.size())++changes_;
        for(auto i=times_.begin();i!=times_.end();)i=i->second.empty()||now-i->second.back()>=WindowSeconds?times_.erase(i):std::next(i);}
    // Most reporters first, then the newest. The host's view leaves out the ids of who reported.
    json::Value list(bool save) const {
        auto v=all_;if(!save)std::stable_sort(v.begin(),v.end(),[](const Entry& a,const Entry& b){return a.by.size()!=b.by.size()?a.by.size()>b.by.size():a.last>b.last;});
        auto out=json::Value::array();
        for(auto& e:v){
            auto o=json::Value::object(),by=json::Value::array(),said=json::Value::array();o.set("id",e.id);o.set(e.job?"job":"player",e.about);o.set("name",e.name);if(e.job)o.set("author",e.author);o.set("why",e.why);
            o.set("first",e.first);o.set("last",e.last);
            for(auto& [id,name]:e.by){if(!save){by.push(name);continue;}auto p=json::Value::object();p.set("id",id);p.set("name",name);by.push(p);}
            for(auto& s:e.said)said.push(s);
            o.set("by",by);if(e.said.size())o.set("said",said);out.push(o);}
        return out;}
    void load(const json::Value& v){
        all_.clear();if(!v.isArray())return;
        for(auto& o:v.items()){
            Entry e;e.id=o.get("id").string();e.job=o.has("job");e.about=o.get(e.job?"job":"player").string();e.name=o.get("name").string();e.author=o.get("author").string();e.why=o.get("why").string();
            e.first=o.get("first").integer();e.last=o.get("last").integer();
            for(auto& p:o.get("by").items())if(e.by.size()<ByMost)e.by[p.get("id").string()]=p.get("name").string();
            for(auto& s:o.get("said").items())if(e.said.size()<2*SaidMost)e.said.push_back(s.string());
            if(e.id.size()<2||e.id[0]!='r'||e.about.empty()||!whyOk(e.why,e.job)||all_.size()>=Most)continue;
            uint64_t n=0;for(size_t i=1;i<e.id.size()&&e.id[i]>='0'&&e.id[i]<='9'&&i<18;++i)n=n*10+uint64_t(e.id[i]-'0');
            next_=std::max(next_,n+1);all_.push_back(std::move(e));}}
    size_t size() const {return all_.size();}
    uint64_t changes() const {return changes_;}
private:
    std::vector<Entry> all_;std::map<std::string,std::deque<int64_t>> times_;uint64_t next_=1,changes_=0;
};
}
