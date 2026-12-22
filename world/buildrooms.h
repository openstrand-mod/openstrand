#pragma once
// Jobs that several players build at the same time (`job-build`, docs/reference/server-api.md; the game's side is mod/buildmerge.h): one draft and its
// revision, and who builds it, where he looks from and what he has chosen. A change is taken only on top of the newest revision: whoever is behind gets
// that one, puts his own on it and sends again, so nothing is lost and the server decides nothing. In memory only: a room is gone when nobody has
// asked for it for RoomSeconds. Times in ms. Not a published job: no runs, boards or likes, and it may have no goal yet.
#include "../mod/jobs.h"
#include "json.h"
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace world {
class BuildRooms {
public:
    static constexpr size_t RoomsMax=64,ChosenMax=16;static constexpr int64_t RoomSeconds=600,AwaySeconds=12;
    static constexpr double PlaceMax=200000;
    struct Refused { int status=400;std::string why; };
    // One call of a player: {"id"?: the room, none opens one with "job","rev": the revision he has,"job"?: his draft on top of it,"at"?: [x,y,z,heading],
    // "chosen"?: ids,"leave"?: true}. The answer: {"id","rev","tail","by","job"?: the newest draft when he is behind,"who":[{"name","at","chosen"}]}.
    json::Value step(const std::string& account,const std::string& name,const json::Value& in,int64_t now,uint64_t serial){
        prune(now);std::string id=in.get("id").string();const bool opens=id.empty();bool took=opens;
        if(opens){if(rooms_.size()>=RoomsMax)throw Refused{403,"too many jobs are built here now"};
            Room r;r.by=name;r.account=account;r.text=draft(in.get("job"),r.title);r.rev=1;r.opened=now;id="b"+std::to_string(serial);rooms_[id]=r;}
        const auto found=rooms_.find(id);if(found==rooms_.end())throw Refused{404,"this job is no longer built here"};
        Room& r=found->second;
        if(in.get("leave").boolean()){r.members.erase(account);if(r.members.empty())rooms_.erase(found);auto o=json::Value::object();o.set("id",id);o.set("left",true);return o;}
        auto& m=r.members[account];if(m.tail.empty()&&account!=r.account)m.tail=letters(++r.joined);
        m.name=name;m.seen=r.seen=now;
        if(const auto& a=in.get("at");a.isArray()&&a.items().size()==4)for(size_t i=0;i<4;++i){const double v=a.items()[i].real();m.at[i]=v>-PlaceMax&&v<PlaceMax?v:0;}
        if(in.has("chosen")){m.chosen.clear();for(auto& c:in.get("chosen").items())if(c.isString()&&!c.string().empty()&&c.string().size()<=24&&m.chosen.size()<ChosenMax)m.chosen.push_back(c.string());}
        const int64_t rev=in.has("rev")?in.get("rev").integer():0;
        if(!opens&&in.has("job")&&rev==r.rev){std::string title;auto text=draft(in.get("job"),title);if(text!=r.text){r.text=std::move(text);r.title=title;++r.rev;}took=true;}
        auto o=json::Value::object();o.set("id",id);o.set("rev",r.rev);o.set("tail",m.tail);o.set("by",r.by);o.set("mine",account==r.account);
        // Behind, or his change came after another one: the newest draft, for him to put his on.
        if(!took&&rev!=r.rev)o.set("job",r.text);
        auto who=json::Value::array();
        for(auto& [k,x]:r.members){if(k==account||now-x.seen>AwaySeconds*1000)continue;
            auto v=json::Value::object();v.set("name",x.name);auto at=json::Value::array();for(double d:x.at)at.push(d);v.set("at",at);auto c=json::Value::array();for(auto& s:x.chosen)c.push(s);v.set("chosen",c);who.push(v);}
        o.set("who",who);return o;}
    // What is built here now, for whoever may want to build along.
    json::Value listing(int64_t now) const {
        auto l=json::Value::array();
        for(auto& [id,r]:rooms_){if(now-r.seen>RoomSeconds*1000)continue;unsigned n=0;for(auto& m:r.members)n+=now-m.second.seen<=AwaySeconds*1000;
            if(!n)continue;
            auto v=json::Value::object();v.set("id",id);v.set("name",r.title);v.set("by",r.by);v.set("building",n);l.push(v);}
        return l;}
    size_t size() const {return rooms_.size();}
private:
    struct Member { std::string name,tail;std::array<double,4> at{};std::vector<std::string> chosen;int64_t seen=0; };
    struct Room { std::string by,account,text,title;int64_t rev=0,opened=0,seen=0;unsigned joined=0;std::map<std::string,Member> members; };
    std::map<std::string,Room> rooms_;
    // b, c, ... z, bb, ...: the end of the ids he makes, so that two never make the same one.
    static std::string letters(unsigned n){std::string s;for(++n;n;n=(n-1)/26)s.insert(s.begin(),char('a'+(n-1)%26));return s;}
    std::string draft(const json::Value& v,std::string& title){
        if(!v.isString()||v.string().size()>mod::jobs::BytesMax)throw Refused{400,"job is a draft's text, 64 KB at most"};
        std::string why;const auto j=mod::jobs::parse(v.string(),&why,true);if(!j)throw Refused{400,"the draft cannot be read: "+why};
        title=j->name;return mod::jobs::canonical(*j);}
    void prune(int64_t now){for(auto i=rooms_.begin();i!=rooms_.end();)i=now-i->second.seen>RoomSeconds*1000&&i->second.seen?rooms_.erase(i):std::next(i);}
};
}
