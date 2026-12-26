#include "crews.h"
#include "../common/utf8.h"
#include <algorithm>
#include <vector>
namespace world {
using json::Value;
const Crews::Crew* Crews::of(const std::string& who) const {const auto i=in_.find(who);return i==in_.end()?nullptr:&crews_.at(i->second);}
Crews::Crew* Crews::mine(const std::string& who){const auto i=in_.find(who);return i==in_.end()?nullptr:&crews_.at(i->second);}
// The mark: the first letters of its words ("Ghost Riders" is GR), of a single word its first and the two that sound after it ("Wolves" is WLV: three letters
// with a vowel among them would spell a word of their own, now and then one nobody wants on their name); when another crew has that one, a number behind it.
std::string Crews::markFor(const std::string& name) const {
    const auto up=[](std::string s){for(auto& c:s)if(c>='a'&&c<='z')c=char(c-32);return s;};
    std::vector<std::string> words(1);for(size_t i=0;i<name.size();){const auto c=unicode::next(name,i);
        const bool letter=c>=128?c!=0x3000:(c>='0'&&c<='9')||(c>='a'&&c<='z')||(c>='A'&&c<='Z');
        if(letter)unicode::append(words.back(),c);else if(!words.back().empty()&&c!='\'')words.emplace_back();}
    if(words.back().empty()&&words.size()>1)words.pop_back();
    const auto sounds=[&](const std::string& w){const auto u=up(w);std::string s=unicode::first(u,1);size_t n=1;
        for(size_t i=s.size();i<u.size()&&n<3;){const size_t from=i;const auto c=unicode::next(u,i);if(c<128&&std::string("AEIOU").find(char(c))!=std::string::npos)continue;s+=u.substr(from,i-from);++n;}
        return n<2?unicode::first(u,3):s;};
    std::string m;if(words.size()>1)for(size_t i=0;i<words.size()&&i<4;++i)m+=up(unicode::first(words[i],1));else m=sounds(words[0]);
    const auto bad=[](const std::string& s){for(const char* no:{"KKK","SS","FAG","ASS","CUM","KYS","NIG","TIT","WTF"})if(s==no)return true;return false;};
    if(bad(m))m=sounds(words[0]);
    if(bad(m))m=up(unicode::first(words[0],1));                                      // "Assassins" says it twice
    if(m.empty())m="C";
    const auto taken=[&](const std::string& t){return std::any_of(crews_.begin(),crews_.end(),[&](const auto& c){return c.second.mark==t;});};
    if(!taken(m))return m;
    for(int n=2;;++n)if(const auto t=m+std::to_string(n);!taken(t))return t;}
std::string Crews::make(const std::string& who,uint64_t relay,const std::string& name,const std::string& crew,int64_t now){
    if(mine(who))return "You are in a crew already. Leave it first.";
    const auto n=unicode::playerTextOf(crew,CrewNameMost);
    if(unicode::characters(n)<CrewNameLeast||!unicode::playerText(n,CrewNameMost))return "The name of a crew has 3 to 24 characters.";
#ifndef MUTANT_CREW_SAME_NAME
    for(auto& [id,c]:crews_)if(unicode::small(c.name)==unicode::small(n))return "There is a crew of that name already.";
#endif
    if(crews_.size()>=CrewsMost)return "This server has no room for another crew.";
    Crew c;c.id=next_++;c.name=n;c.mark=markFor(n);c.leader=who;c.made=now;c.members[who]={name,now,relay};in_[who]=c.id;crews_[c.id]=std::move(c);
    for(auto& [id,o]:crews_)o.asks.erase(who);
    return {};}
std::string Crews::join(const std::string& who,uint64_t relay,const std::string& name,uint64_t crew,int64_t now){
    if(mine(who))return "You are in a crew already. Leave it first.";
    const auto i=crews_.find(crew);if(i==crews_.end())return "That crew is no more.";
    auto& c=i->second;const bool invited=relay&&c.invites.count(relay);
#ifndef MUTANT_CREW_WALK_IN
    if(!c.open&&!invited){if(!c.asks.count(who)&&c.asks.size()>=CrewAsksMost)return "Too many are waiting for their answer already.";c.asks[who]={name,now,relay};return {};}
#endif
    c.members[who]={name,now,relay};in_[who]=c.id;if(relay)for(auto& [id,o]:crews_)o.invites.erase(relay);
    for(auto& [id,o]:crews_)o.asks.erase(who);
    return {};}
void Crews::drop(uint64_t id){const auto i=crews_.find(id);if(i==crews_.end())return;for(auto& [who,m]:i->second.members)in_.erase(who);crews_.erase(i);}
std::string Crews::leave(const std::string& who){
    auto* c=mine(who);if(!c)return "You are in no crew.";
    c->members.erase(who);in_.erase(who);
    if(c->members.empty()){drop(c->id);return {};}
#ifndef MUTANT_CREW_NO_LEADER
    if(c->leader==who)c->leader=std::min_element(c->members.begin(),c->members.end(),[](auto& a,auto& b){return a.second.since<b.second.since;})->first;
#endif
    return {};}
std::string Crews::invite(const std::string& who,uint64_t relay){
    auto* c=mine(who);if(!c)return "You are in no crew.";
    if(!relay)return "They are not here any more.";
    for(auto& [m,x]:c->members)if(x.relay==relay)return "They are in your crew already.";
    if(!c->invites.count(relay)&&c->invites.size()>=CrewInvitesMost)c->invites.erase(c->invites.begin());
    c->invites[relay]=c->members[who].name;return {};}
std::string Crews::decline(uint64_t relay,uint64_t crew){const auto i=crews_.find(crew);if(!relay||i==crews_.end()||!i->second.invites.erase(relay))return "They do not ask any more.";return {};}
std::string Crews::answer(const std::string& who,uint64_t relay,bool yes,int64_t now){
    auto* c=mine(who);if(!c)return "You are in no crew.";
#ifndef MUTANT_CREW_ANY_LEADS
    if(c->leader!=who)return "Only who leads the crew can do that.";
#endif
    for(auto& [a,n]:c->asks)if(relay&&n.relay==relay){const auto account=a;const auto name=n.name;c->asks.erase(account);if(yes){if(mine(account))return "They are in another crew now.";c->members[account]={name,now,relay};in_[account]=c->id;for(auto& [id,o]:crews_)o.asks.erase(account);}return {};}
    return "They do not ask any more.";}
std::string Crews::out(const std::string& who,uint64_t relay){
    auto* c=mine(who);if(!c)return "You are in no crew.";
    if(c->leader!=who)return "Only who leads the crew can do that.";
    for(auto& [a,m]:c->members)if(relay&&a!=who&&m.relay==relay){const auto account=a;c->members.erase(account);in_.erase(account);c->invites.erase(relay);return {};}
    return "They are not in your crew.";}
std::string Crews::open(const std::string& who,bool yes){
    auto* c=mine(who);if(!c)return "You are in no crew.";
    if(c->leader!=who)return "Only who leads the crew can do that.";
    c->open=yes;return {};}
std::string Crews::away(uint64_t crew){if(!crews_.count(crew))return "no such crew";drop(crew);return {};}
void Crews::renamed(const std::string& who,const std::string& name){if(auto* c=mine(who);c&&!name.empty())c->members[who].name=name;}
Value Crews::save() const {
    auto out=Value::object(),all=Value::array();out.set("next",int64_t(next_));
    for(auto& [id,c]:crews_){auto v=Value::object(),ms=Value::array(),as=Value::array(),is=Value::array();v.set("id",int64_t(id));v.set("name",c.name);v.set("mark",c.mark);v.set("leader",c.leader);v.set("open",c.open);v.set("made",c.made);
        for(auto& [who,m]:c.members){auto x=Value::object();x.set("account",who);x.set("name",m.name);x.set("since",m.since);x.set("id",std::to_string(m.relay));ms.push(x);}
        for(auto& [who,m]:c.asks){auto x=Value::object();x.set("account",who);x.set("name",m.name);x.set("since",m.since);x.set("id",std::to_string(m.relay));as.push(x);}
        for(auto& [r,n]:c.invites){auto x=Value::object();x.set("id",std::to_string(r));x.set("by",n);is.push(x);}
        v.set("members",ms);v.set("asks",as);v.set("invites",is);all.push(v);}
    out.set("all",all);return out;}
size_t Crews::load(const Value& in){
    *this={};size_t bad=0;const Value all=in.get("all");
    for(const auto& v:all.items()){Crew c;c.id=uint64_t(std::max<int64_t>(0,v.get("id").integer()));c.name=v.get("name").string();c.mark=v.get("mark").string();c.leader=v.get("leader").string();c.open=v.get("open").boolean(true);c.made=v.get("made").integer();
        const Value ms=v.get("members"),as=v.get("asks"),is=v.get("invites");
        const auto number=[](const Value& x){return uint64_t(std::strtoull(x.get("id").string().c_str(),nullptr,10));};const auto good=[](const std::string& who){return !who.empty()&&who.size()<=200;};
        const auto member=[&](const Value& x){return Member{unicode::first(x.get("name").string(),64),x.get("since").integer(),number(x)};};
        for(const auto& x:ms.items())if(const auto who=x.get("account").string();good(who)&&!in_.count(who))c.members[who]=member(x);
        for(const auto& x:as.items())if(const auto who=x.get("account").string();good(who)&&c.asks.size()<CrewAsksMost)c.asks[who]=member(x);
        for(const auto& x:is.items())if(const auto r=number(x);r&&c.invites.size()<CrewInvitesMost)c.invites[r]=unicode::first(x.get("by").string(),64);
        if(!c.id||crews_.count(c.id)||c.members.empty()||c.mark.empty()||!unicode::playerText(c.name,CrewNameMost)){++bad;continue;}
        if(!c.members.count(c.leader))c.leader=c.members.begin()->first;
        for(auto& [who,m]:c.members)in_[who]=c.id;
        next_=std::max(next_,c.id+1);crews_[c.id]=std::move(c);}
    next_=std::max(next_,uint64_t(std::max<int64_t>(1,in.get("next").integer())));return bad;}
}
