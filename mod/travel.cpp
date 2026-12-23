#include "travel.h"
#include "image.h"
#include "serverinfo.h"
#include "structures.h"
#include "../world/json.h"
#include <algorithm>
#include <cstring>
#include <set>
namespace mod::travel {
namespace {
bool idText(const std::string& s){if(s.empty()||s.size()>20||s=="0")return false;uint64_t n=0;for(char c:s){if(c<'0'||c>'9'||n>(UINT64_MAX-uint64_t(c-'0'))/10)return false;n=n*10+uint64_t(c-'0');}return n!=0;}
}
Answer parse(const std::string& body){
    Answer a;try{if(body.size()>65536)return a;auto d=json::parse(body);if(!d.get("format").isInt()||d.get("format").integer()!=1||d.get("on").kind()!=json::Value::Bool||!d.get("players").isArray()||!d.get("news").isArray())return a;
        std::set<std::string> ids;
        a.on=d.get("on").boolean();for(auto& p:d.get("players").items()){auto id=p.get("id").string();if(!idText(id)||!p.get("name").isString()||p.get("name").string().size()>256||!ids.insert(id).second||a.players.size()>=128)return Answer{};a.players.push_back({id,p.get("name").string()});}
        for(auto& n:d.get("news").items()){if(!n.isString()||a.news.size()>=4)return Answer{};a.news.push_back(serverinfo::wide(n.string()));}
        for(auto& p:d.get("here").items()){Here h;const auto id=p.get("id").string();if(!idText(id)||!p.get("name").isString()||p.get("name").string().size()>256||a.here.size()>=128)continue;   // an older server says none
            h.id=std::stoull(id);h.name=p.get("name").string();h.metres=p.get("metres").isInt()?int(std::clamp<int64_t>(p.get("metres").integer(),-1,1000000)):-1;h.why=p.get("why").string();const auto number=[&](const char* k){return p.get(k).isInt()?std::max<int64_t>(-1,p.get(k).integer()):int64_t(-1);};h.likes=number("likes");h.walked=number("walked");h.pieces=number("pieces");a.here.push_back(std::move(h));}
        a.read=true;
    }catch(const std::exception&){return Answer{};}return a;
}
std::optional<Grant> grant(const std::string& body){
    try{if(body.size()>4096)return {};auto d=json::parse(body);Grant g;g.target=d.get("target").string();if(!d.get("format").isInt()||d.get("format").integer()!=1||!idText(g.target)||!d.get("cases").isInt()||!d.get("area").isInt())return {};
        for(unsigned i=0;i<3;++i){auto& v=d.get(i==0?"x":i==1?"y":"z");if(v.kind()!=json::Value::Int&&v.kind()!=json::Value::Real)return {};g.game[i]=v.real();if(!std::isfinite(g.game[i]))return {};}
        auto n=d.get("cases").integer(-1),area=d.get("area").integer();if(n<0||n>1000||area<=0||area>65535)return {};g.cases=unsigned(n);g.area=uint32_t(area);return g;
    }catch(const std::exception&){return {};}
}
std::string body(const State& s,const std::string& target){json::Value d=json::Value::object();d.set("play",s.play);d.set("open",s.open);d.set("vehicle",s.vehicle.value_or(true));d.set("cases",s.cases?int64_t(*s.cases):int64_t(-1));if(!target.empty())d.set("target",target);return d.dump();}
std::optional<std::vector<std::array<double,3>>> structures(const std::vector<uint8_t>& table,mod::ImageBase base,uint64_t size){
    if(table.size()!=size_t(mod::structures::MaxRecords)*mod::structures::Stride||!base||!size||size>UINT64_MAX-base)return {};
    std::vector<std::array<double,3>> out;
    for(size_t at=0;at<table.size();at+=mod::structures::Stride){
        uint64_t a=0,b=0;uint32_t id=0;
        std::memcpy(&a,table.data()+at,8);std::memcpy(&b,table.data()+at+16,8);std::memcpy(&id,table.data()+at+0x18,4);
        if(!mod::structures::classPair(base,size,a,b)||!id)continue;
        std::array<double,3> p{};std::memcpy(p.data(),table.data()+at+0x28,24);
#ifndef MUTANT_TRAVEL_TABLE
        for(double v:p)if(!std::isfinite(v))return {};
#else
        if(!std::isfinite(p[0]))continue;
#endif
        out.push_back(p);
    }
    return out;
}
std::optional<join::Plan> landing(const Grant& g,const std::vector<std::array<double,3>>& structures,bool known,std::string* why){
    auto p=g.game;auto no=[&](const char* text)->std::optional<join::Plan>{if(why)*why=text;return {};};
#ifndef MUTANT_TRAVEL_BOUNDS
    if(!known||!std::isfinite(p[0])||!std::isfinite(p[1])||!std::isfinite(p[2])||std::abs(p[0])>15990||std::abs(p[1])>15990||p[2]<-499||p[2]>2999)return no(known?"that place is outside the map":"the structures near there could not be read");
#else
    (void)known;
#endif
    // Three metres beside the target, with the same one-metre lift the riders use when set down.
    p[0]+=3;p[2]+=1;
#ifndef MUTANT_TRAVEL_STRUCTURE
    for(auto& s:structures){for(double v:s)if(!std::isfinite(v))return no("the structures near there could not be read");if(std::hypot(s[0]-p[0],s[1]-p[1])<60&&std::abs(s[2]-p[2])<30)return no("that player is too close to a structure");}
#else
    (void)structures;
#endif
    join::Plan plan;plan.position={p[0],p[2],p[1]};return plan;
}
std::optional<join::Plan> Decision::take(const Grant& g,const State& s,uint32_t area,uint64_t now,const std::vector<std::array<double,3>>& structures,bool known){
    if(!granted(g,s,area,now))return {};
    return landing(g,structures,known,&why_);
}
std::optional<std::array<double,3>> Decision::visit(const Grant& g,const State& s,uint32_t area,uint64_t now){
    if(!granted(g,s,area,now))return {};
    auto p=g.game;if(std::abs(p[0])>15990||std::abs(p[1])>15990||p[2]<-499||p[2]>2999){why_="that place is outside the map";return {};}
    p[0]+=1.2;return p;}
bool Decision::granted(const Grant& g,const State& s,uint32_t area,uint64_t now){
    auto target=std::move(target_);target_.clear();why_.clear();
#ifndef MUTANT_TRAVEL_GRANT
    if(target.empty()||target!=g.target||now<at_||now-at_>FreshMs){why_="the server's answer came too late";return false;}
    if(area!=g.area){why_="that player is in another region";return false;}
#else
    (void)target;(void)area;(void)now;
#endif
    if(!ready(s,g.cases)){why_="you must be in play, on foot and within the cargo rule";return false;}
    return true;
}
bool Menu::show(){dialog::Request r;if(players_.empty()){r.body=u"No player is available for travel. Both must be in play, on foot, within the cargo rule and in the same region.";r.rows={u"Close"};}
    else{r.body=u"Travel to "+serverinfo::wide(players_[page_].name)+u"?";r.rows={u"Next player",u"Go",u"Close"};}return api_.open(r);}
bool Menu::start(std::vector<Player> p,uint64_t now){if(active_||!api_.free())return false;players_=std::move(p);page_=0;seen_=false;turn_=false;until_=now+3000;active_=show();return active_;}
std::optional<std::string> Menu::tick(bool allowed,uint64_t now){
    if(!active_)return {};
    if(turn_){if(!allowed||now>=until_){active_=false;return {};}if(api_.free()){active_=show();turn_=false;seen_=false;}return {};}
    unsigned row=api_.take();if(row==dialog::NoAnswer){if(api_.showing())seen_=true;else if(seen_)active_=false;return {};}
#ifndef MUTANT_TRAVEL_MENU_EVENT
    if(!allowed||players_.empty()){active_=false;return {};}
#else
    if(players_.empty()){active_=false;return {};}
#endif
    if(row==0){page_=(page_+1)%players_.size();turn_=true;until_=now+3000;return {};}
    active_=false;if(row==1)return players_[page_].id;return {};
}
}
