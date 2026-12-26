#include "passers.h"
#include "api.h"
#include <algorithm>
#include <cmath>
namespace world {
using json::Value;
namespace {
[[noreturn]] void fail(int status,const std::string& why){throw Refused(status,why);}
Reply ok(const Value& v){return {200,v.dump()};}
Reply error(int status,const std::string& why){auto v=Value::object();v.set("status",std::to_string(status));v.set("code",status);v.set("message",why);return {status,v.dump()};}
double number(const std::string& q,const std::string& key){
    for(size_t i=0;i<q.size();){const size_t e=std::min(q.find('&',i),q.size());if(q.compare(i,key.size()+1,key+"=")==0){const double v=std::strtod(q.substr(i+key.size()+1,e-i-key.size()-1).c_str(),nullptr);return std::isfinite(v)?v:0;}i=e+1;}
    return 0;}
Value pointsOf(const mod::passers::Way& w){auto all=Value::array();for(const auto& p:w.points){auto v=Value::array();for(double x:{p.x,p.y,p.z})v.push(std::round(x*10)/10);all.push(v);}return all;}
std::optional<mod::passers::Way> wayOf(const Value& in,std::string* why=nullptr){
    mod::passers::Way w;w.region=unsigned(std::clamp<int64_t>(in.get("region").integer(),0,1000));const auto& l=in.get("points");
    if(l.kind()!=Value::Array||l.items().size()>mod::passers::PointsMost){if(why)*why="points is a list of 2 to 48 points";return std::nullopt;}
    for(const auto& p:l.items()){if(p.kind()!=Value::Array||p.items().size()!=3){if(why)*why="a point is three numbers";return std::nullopt;}w.points.push_back({p.items()[0].real(),p.items()[1].real(),p.items()[2].real()});}
    if(!mod::passers::usable(w.points,why))return std::nullopt;
    return w;}
}
bool passerCall(const std::string& c){return c=="walks"||c=="walk-put"||c=="favour";}
Reply Passers::api(World& w,const std::string& method,const std::string& call,const std::string& query,const std::string& body,const std::string& signer,const std::string& token,int64_t now){
    try{
        const bool read=call=="walks";if(!passerCall(call)||method!=(read?"GET":"POST"))return error(404,"not found");
        const auto p=w.policy();if(!p.passers)fail(404,"nobody is on the way on this server");
        std::string account=signer;if(account.empty()&&!token.empty())account=w.jobAccount(token,false,now/1000);
        if(!account.empty()&&w.banned(account))fail(403,"player is banned");
        if(read){
            const double x=number(query,"x"),z=number(query,"z");const auto region=unsigned(std::clamp(number(query,"region"),0.,1000.));
            std::lock_guard<std::mutex> g(lock_);std::vector<std::pair<double,const Walk*>> v;
            for(const auto& [id,k]:all_)if(!k.way.region||!region||k.way.region==region)if(const double d=mod::passers::apart(k.way.points,x,z);d<=WalksToldM)v.push_back({d,&k});
            std::sort(v.begin(),v.end(),[](auto& a,auto& b){return a.first!=b.first?a.first<b.first:a.second->way.id<b.second->way.id;});if(v.size()>WalksToldMost)v.resize(WalksToldMost);
            auto out=Value::object(),list=Value::array();out.set("now",now);out.set("passers",p.passers);
            for(const auto& [d,k]:v){auto o=Value::object();o.set("id",k->way.id);o.set("region",int64_t(k->way.region));o.set("points",pointsOf(k->way));list.push(o);}
            out.set("walks",list);return ok(out);}
        if(account.empty())fail(403,"a job token or signed call is required");
        if(body.size()>16384)fail(400,"that is too much for one path");
        if(call=="favour"){
            // Something taken along for somebody on a path (../mod/favours.h): one delivery more for whoever did it. His game says so, and it has to be possible:
            // a path of this server, whoever waited far enough from it, and time enough to get there since the last one.
            const auto in=json::parseBody(body,16);const auto walk=in.get("walk").string();const auto& to=in.get("to");
            if(to.kind()!=Value::Array||to.items().size()!=2)fail(400,"to is two numbers");
            const double x=to.items()[0].real(),z=to.items()[1].real();if(!std::isfinite(x)||!std::isfinite(z))fail(400,"to is nowhere");
            std::lock_guard<std::mutex> g(lock_);double far=-1;for(const auto& [id,k]:all_)if(k.way.id==walk)far=mod::passers::apart(k.way.points,x,z);
            if(far<0)fail(404,"nobody walks there");
            if(far<FavourLeastM||far>FavourMostM)fail(400,"nobody waits there");
            if(helped_.size()>10000)helped_.clear();
            auto& h=helped_[account];const int64_t day=now/86400000;if(h.day!=day){h.day=day;h.count=0;}
#ifndef MUTANT_PASSERS_FAVOUR_FAST
            if(h.at&&now-h.at<std::max<int64_t>(FavourEveryMs,int64_t(far/FavourQuickest*1000)))fail(429,"that was quick: nobody gets there so soon");
#endif
            h.at=now;auto out=Value::object();const bool counted=h.count<FavoursADay&&w.delivered(account);if(counted)++h.count;out.set("counted",counted);return ok(out);}
        std::string why;auto way=wayOf(json::parseBody(body,512),&why);if(!way)fail(400,why);
        std::lock_guard<std::mutex> g(lock_);auto out=Value::object();
        if(auto& last=sent_[account];last&&now-last<WalkEveryMs)fail(429,"one moment: a path was sent just now");else last=now;
        if(sent_.size()>10000)sent_.clear();
        // Where somebody walks already it stays as it is, until it is old.
        for(auto& [id,k]:all_){if(k.way.region&&way->region&&k.way.region!=way->region)continue;
#ifndef MUTANT_PASSERS_TWICE
            if(!mod::passers::beside(way->points,k.way.points)&&!mod::passers::beside(k.way.points,way->points))continue;
            if(now/1000-k.when>=WalkRenewsS){way->id=k.way.id;k={*way,now/1000};dirty_=true;out.set("kept",true);return ok(out);}
            out.set("kept",false);return ok(out);
#endif
        }
        if(all_.size()>=WalksMax){auto old=all_.begin();for(auto i=all_.begin();i!=all_.end();++i)if(i->second.when<old->second.when)old=i;all_.erase(old);}
        way->id="w"+std::to_string(next_);all_[next_++]={*way,now/1000};dirty_=true;out.set("kept",true);return ok(out);
    }catch(const Refused& e){return error(e.status,e.what());}catch(const std::exception& e){return error(400,e.what());}
}
Value Passers::snapshot(uint64_t* generation) const {
    std::lock_guard<std::mutex> g(lock_);if(generation)*generation=dirty_.generation();
    auto out=Value::object(),list=Value::array();out.set("next",int64_t(next_));
    for(const auto& [id,k]:all_){auto v=Value::object();v.set("id",int64_t(id));v.set("region",int64_t(k.way.region));v.set("when",k.when);v.set("points",pointsOf(k.way));list.push(v);}
    out.set("list",list);return out;}
size_t Passers::restore(const Value& in){
    std::lock_guard<std::mutex> g(lock_);all_.clear();next_=1;size_t bad=0;if(!in.isObject())return 0;
    for(const auto& v:in.get("list").items())try{
        const auto id=v.get("id").integer();auto way=wayOf(v);if(id<1||!way||all_.count(uint64_t(id))||all_.size()>=WalksMax){++bad;continue;}
        way->id="w"+std::to_string(id);all_[uint64_t(id)]={*way,v.get("when").integer()};next_=std::max(next_,uint64_t(id)+1);}catch(const std::exception&){++bad;}
    if(in.get("next").isInt())next_=std::max(next_,uint64_t(std::max<int64_t>(1,in.get("next").integer())));
    dirty_=false;return bad;}
}
