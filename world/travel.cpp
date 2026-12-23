// Travel uses the authenticated mod's state and the relay's own position; a request never supplies a destination.
#include "world.h"
#include <cmath>
namespace world {
constexpr int64_t HereSeconds=10;   // the relay heard of him in the last ten seconds
Reply World::travelCall(const std::string& token,const std::string& method,const std::string& body,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto fail=[](int status,const char* message){json::Value v=json::Value::object();v.set("message",message);return Reply{status,v.dump()};};
    const Player* who=chatPlayer(token,now);
#ifndef MUTANT_TRAVEL_TOKEN
    if(!who)return fail(403,"Travel token refused.");
#else
    if(!who&&!players_.empty())who=&players_.begin()->second;
#endif
    if(!who)return fail(403,"No player.");
    // Without player keys the server answers "off" to the mod's once-a-second report, and refuses a request.
    auto off=[]{json::Value out=json::Value::object();out.set("format",1);out.set("on",false);out.set("players",json::Value::array());out.set("here",json::Value::array());out.set("news",json::Value::array());return Reply{200,out.dump()};};
#ifndef MUTANT_TRAVEL_KEYS_OFF
    if(policy_.identity!="keys"){
        if(method=="GET")return off();
        try{auto d=json::parseBody(body);if(d.isObject()&&!d.has("target"))return off();}catch(const std::exception&){}
        return fail(403,"Travel requires player keys.");
    }
#else
    (void)off;if(policy_.identity!="keys")return fail(403,"Travel requires player keys.");
#endif
    const uint64_t me=relayIdOf(who->key);
    if(!me)return fail(403,"No relay identity.");
    auto enabled=[&]{
#ifndef MUTANT_TRAVEL_POLICY
        return policy_.travel!="nobody";
#else
        return true;
#endif
    };
    // Whether he may go now (going), or be gone to: a place he has just said he is at, out in the world.
    auto ready=[&](uint64_t id,bool going){
        auto st=travelStates_.find(id);auto pos=spots_.find(id);
        if(st==travelStates_.end()||pos==spots_.end())return false;
#ifndef MUTANT_TRAVEL_FRESH
        if(st->second.at>now||now-st->second.at>3||pos->second.at>now||now-pos->second.at>3)return false;
#endif
#ifndef MUTANT_TRAVEL_STATE
        if(going?!st->second.play||st->second.vehicle||st->second.cases<0||st->second.cases>policy_.travelCases:!st->second.open)return false;
#endif
        auto& p=pos->second;return p.area&&std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);
    };
    std::map<uint64_t,Viewer> viewers;auto viewer=[&](uint64_t id)->const Viewer&{auto i=viewers.find(id);if(i==viewers.end())i=viewers.emplace(id,viewerOf(id)).first;return i->second;};
    // Whether the two see each other at all (their own choice), and whether the rule lets one go to the other.
    auto visible=[&](uint64_t id){
#ifndef MUTANT_TRAVEL_FRIENDS
        const auto& a=viewer(me);const auto& b=viewer(id);
        if(a.show=="nobody"||b.show=="nobody"||(a.show=="friends"&&!a.friends.count(id))||(b.show=="friends"&&!b.friends.count(me)))return false;
#else
        (void)id;
#endif
        return true;
    };
    auto friendly=[&](uint64_t id){
#ifndef MUTANT_TRAVEL_FRIENDS
        if(policy_.travel=="friends"&&!(viewer(me).friends.count(id)&&viewer(id).friends.count(me)))return false;
#else
        (void)id;
#endif
        return true;
    };
    auto permitted=[&](uint64_t id){
        if(id==me||!enabled()||!ready(me,true)||!ready(id,false))return false;
#ifndef MUTANT_TRAVEL_AREA
        if(spots_.at(id).area!=spots_.at(me).area)return false;
#endif
        return visible(id)&&friendly(id);
    };
    if(method=="POST"){
        try{
            auto d=json::parseBody(body);
            if(!d.isObject())return fail(400,"Invalid travel request.");
            auto& play=d.get("play");auto& vehicle=d.get("vehicle");auto& cases=d.get("cases");
            if(play.kind()!=json::Value::Bool||vehicle.kind()!=json::Value::Bool||!cases.isInt())return fail(400,"Travel state is required.");
            double n=cases.real();if(!std::isfinite(n)||n!=std::floor(n)||n< -1||n>1000)return fail(400,"Invalid carried count.");
            auto& open=d.get("open");if(!open.isNull()&&open.kind()!=json::Value::Bool)return fail(400,"Invalid travel state.");
            travelStates_[me]={now,play.boolean(),vehicle.boolean(),int64_t(n),open.isNull()?play.boolean()&&!vehicle.boolean():open.boolean()};
            if(d.has("target")){
                auto text=d.get("target").string();uint64_t target=0;
                if(text.empty()||text.size()>20)return fail(400,"Invalid target.");
                for(char c:text){if(c<'0'||c>'9'||target>(UINT64_MAX-uint64_t(c-'0'))/10)return fail(400,"Invalid target.");target=target*10+uint64_t(c-'0');}
                if(!permitted(target))return fail(403,"Travel refused: rule, player state or destination changed.");
#ifndef MUTANT_TRAVEL_COOLDOWN
                auto next=travelNext_.find(me);if(next!=travelNext_.end()&&now<next->second)return fail(429,"Travel is cooling down.");
#endif
                travelNext_[me]=now+(fastTimers_?std::min(policy_.travelCooldown,timers().travelCooldownCapSeconds):policy_.travelCooldown);
                auto& meSpot=spots_.at(me);
                const std::string whoName=!who->name.empty()?who->name:!meSpot.name.empty()?meSpot.name:std::string("Porter");
                auto& news=travelNews_[target];if(news.size()==4)news.pop_front();news.push_back(whoName+" is travelling to you.");
                auto& p=spots_.at(target);json::Value out=json::Value::object();out.set("format",1);out.set("target",text);out.set("x",p.x);out.set("y",p.y);out.set("z",p.z);out.set("area",int64_t(p.area));out.set("cases",policy_.travelCases);return Reply{200,out.dump()};
            }
        }catch(const std::exception&){return fail(400,"Invalid travel request.");}
    }
    json::Value out=json::Value::object(),players=json::Value::array(),news=json::Value::array();
    for(auto& e:spots_)if(permitted(e.first)){json::Value v=json::Value::object();v.set("id",std::to_string(e.first));v.set("name",e.second.name.empty()?"Porter":e.second.name);players.push(v);if(players.items().size()==128)break;}
    // Everyone who is here and sees this player, for the job finder's shelf: how far away, to ten metres, and why he cannot be gone to now.
    json::Value here=json::Value::array();const auto mine=spots_.find(me);
    for(auto& e:spots_){
        const auto& at=e.second;if(e.first==me||at.at>now||now-at.at>HereSeconds||!visible(e.first))continue;
        const bool same=mine!=spots_.end()&&mine->second.area&&mine->second.area==at.area;
        json::Value v=json::Value::object();v.set("id",std::to_string(e.first));v.set("name",at.name.empty()?"Porter":at.name);
        // How far: only where the rules let players find each other anyway, on the map or by going there.
        if(const double far=same&&(enabled()||policy_.map=="on")?std::hypot(at.x-mine->second.x,at.y-mine->second.y):-1;far>=0&&std::isfinite(far))v.set("metres",int64_t(std::lround(far/10)*10));
        v.set("why",!enabled()?"rule":!friendly(e.first)?"friends":!same?"region":!ready(me,true)?"you":!ready(e.first,false)?"busy":"");
        if(const auto* p=statsPlayer(e.first);p&&!p->profile.isNull()){   // what his own game says of him (profiles.h)
            constexpr int64_t Lots=1000000000000;v.set("likes",std::min(Lots,p->profile.get("rlo").integer())+std::min(Lots,p->profile.get("rln").integer()));v.set("walked",p->profile.get("md").integer());v.set("pieces",p->profile.get("db").integer());}
        here.push(v);if(here.items().size()==128)break;}
    out.set("here",here);
    for(auto& text:travelNews_[me])news.push(text);
    travelNews_.erase(me);
    out.set("format",1);out.set("on",enabled());out.set("players",players);out.set("news",news);return Reply{200,out.dump()};
}
}
