#include "places.h"
#include "api.h"
#include "jobs.h"
#include "../mod/places.h"
#include <cmath>
namespace world {
using json::Value;
namespace {
constexpr size_t BodyValues=262144;
[[noreturn]] void fail(int status,const std::string& why){throw Refused(status,why);}
Reply ok(const Value& v){return {200,v.dump()};}
Reply error(int status,const std::string& why){auto v=Value::object();v.set("status",std::to_string(status));v.set("code",status);v.set("message",why);return {status,v.dump()};}
std::string asked(const std::string& q,const std::string& key){   // the value of one, as it is: ids and numbers only
    for(size_t i=0;i<q.size();){const size_t e=std::min(q.find('&',i),q.size());if(q.compare(i,key.size()+1,key+"=")==0)return q.substr(i+key.size()+1,e-i-key.size()-1);i=e+1;}
    return {};}
double metres(bool hub){return hub?mod::places::HubMetres:mod::places::HomeMetres;}
Value pointOf(const std::array<double,3>& at){auto v=Value::array();for(double x:at)v.push(x);return v;}
std::string text(const Value& in,const char* key,size_t most){const auto& v=in.get(key);if(!v.isString()||v.string().empty()||v.string().size()>most)fail(400,std::string(key)+" is missing or too long");return v.string();}
}
bool placeCall(const std::string& c){return c=="places"||c=="place"||c=="place-put"||c=="place-remove";}
Reply Places::api(World& w,const std::string& method,const std::string& call,const std::string& query,const std::string& body,const std::string& signer,const std::string& token,int64_t now,const AccountSource& remote){
    AccountSource source=remote;source.now=now/1000;
    try{
        const bool read=call=="places"||call=="place";if(!placeCall(call)||method!=(read?"GET":"POST"))return error(404,"not found");
        const auto p=w.policy();if(!p.homes)fail(404,"this server keeps no places");
        Value in=Value::object();if(!read){if(body.size()>1024*1024)fail(400,"place body too large");in=json::parseBody(body,BodyValues);}
        std::string account=signer;if(account.empty()&&!token.empty())account=w.jobAccount(token,call=="place-put",now/1000);
        if(account.empty()&&!read)fail(403,"a job token or signed call is required");
        if(!account.empty()&&w.banned(account))fail(403,"player is banned");
        const bool owner=!account.empty()&&account==w.owner();
        std::lock_guard<std::mutex> g(lock_);
        const auto view=[&](const Place& x){auto v=Value::object();v.set("id",x.id);v.set("name",x.name);v.set("by",x.by);v.set("hub",x.hub);v.set("mine",!account.empty()&&x.account==account);v.set("version",x.version);v.set("region",x.region);v.set("at",pointOf(x.at));v.set("metres",int64_t(metres(x.hub)));return v;};
        if(call=="places"){
            // since: the number of the last answer: nothing changed, and the answer is short.
            auto out=Value::object();out.set("serial",serial_);out.set("homes",p.homes);if(owner)out.set("owner",true);
            if(asked(query,"since")==std::to_string(serial_)){out.set("same",true);return ok(out);}
            auto list=Value::array();for(const auto& [id,x]:all_)list.push(view(x));out.set("places",list);return ok(out);}
        if(call=="place"){
            const auto i=all_.find(asked(query,"id"));if(i==all_.end())fail(404,"no such place");
            auto out=view(i->second);out.set("job",json::parse(i->second.document));return ok(out);}
        if(call=="place-remove"){
            const auto i=all_.find(text(in,"id",16));if(i==all_.end())fail(404,"no such place");
#ifndef MUTANT_PLACE_ANYONES
            if(i->second.account!=account&&!owner)fail(403,"only who made it takes it down");
#endif
            all_.erase(i);++serial_;dirty_=true;auto out=Value::object();out.set("removed",true);return ok(out);}
        // place-put: a new one, or with `id` that one as it is now.
        bool hub=in.get("hub").kind()==Value::Bool&&in.get("hub").boolean();if(hub&&!owner)fail(403,"only the server's owner makes its hub");
#ifndef MUTANT_PLACE_HUB_SAID
        if(in.has("id"))if(const auto i=all_.find(text(in,"id",16));i!=all_.end())hub=i->second.hub;   // what it is, it stays: the room and what may stand in it go by that
#endif
        const auto& given=in.get("job");std::string why;const auto made=mod::places::read(given.isString()?given.string():given.dump(),metres(hub),&why);if(!made)fail(400,why.empty()?"invalid place":why);
        Place x;if(in.has("id")){const auto i=all_.find(text(in,"id",16));if(i==all_.end())fail(404,"no such place");
#ifndef MUTANT_PLACE_ANYONES
            if(i->second.account!=account)fail(403,"only who made it changes it");
#endif
            x=i->second;++x.version;}
        else{int64_t mine=0;for(const auto& [id,o]:all_)mine+=o.account==account&&!o.hub;
#ifndef MUTANT_PLACE_MANY
            if(!hub&&mine>=p.homes)fail(403,p.homes==1?"You have a home already: change it, or take it down first":"You have "+std::to_string(mine)+" homes already, the most here");
#endif
            if(hub)for(const auto& [id,o]:all_)if(o.hub)fail(403,"this server has a hub already: change that one");
            if(all_.size()>=PlacesMax)fail(403,"this server has no room for another place");
            x.account=account;x.hub=hub;}
        const auto& at=made->job.start.at;
#ifndef MUTANT_PLACE_ON_ANOTHER
        for(const auto& [id,o]:all_)if(id!=x.id&&(!o.region||!made->job.start.region||o.region==int64_t(made->job.start.region))&&!mod::places::free(at.x,at.z,metres(x.hub),o.at[0],o.at[2],metres(o.hub)))fail(403,"Too close to "+o.name+": there have to be "+std::to_string(int(metres(x.hub)+metres(o.hub)+mod::places::GapMetres))+" m between them");
#endif
        x.document=mod::jobs::canonical(made->job);if(x.document.size()>PlaceBytes)fail(400,"that is too much for one place");
        size_t old=0;if(const auto i=all_.find(x.id);i!=all_.end())old=i->second.document.size();
        if(bytes()-old+x.document.size()>PlaceBytesMax)fail(403,"this server has no room for another place");
        if(auto& last=put_[account];now-last<PlaceEveryMs&&last)fail(429,"one moment: a place was sent just now");else last=now;
        x.name=made->job.name;x.at={at.x,at.y,at.z};x.region=int64_t(made->job.start.region);x.when=now/1000;x.by=w.jobPlayerName(account,source);if(x.id.empty())x.id="p"+std::to_string(next_++);
        auto& kept=all_[x.id]=x;++serial_;dirty_=true;auto out=view(kept);out.set("left",int64_t(made->left));return ok(out);
    }catch(const Refused& e){return error(e.status,e.what());}catch(const std::exception& e){return error(400,e.what());}
}
Value Places::snapshot(uint64_t* generation) const {
    std::lock_guard<std::mutex> g(lock_);if(generation)*generation=dirty_.generation();
    auto out=Value::object(),list=Value::array();out.set("next",int64_t(next_));
    for(const auto& [id,x]:all_){auto v=Value::object();v.set("id",x.id);v.set("account",x.account);v.set("by",x.by);v.set("hub",x.hub);v.set("version",x.version);v.set("when",x.when);v.set("job",x.document);list.push(v);}
    out.set("list",list);return out;}
size_t Places::restore(const Value& in){
    std::lock_guard<std::mutex> g(lock_);all_.clear();next_=1;size_t bad=0;if(!in.isObject())return 0;
    for(const auto& v:in.get("list").items()){
        try{Place x;x.id=v.get("id").string();x.account=v.get("account").string();x.by=v.get("by").string();x.hub=v.get("hub").boolean();x.version=v.get("version").integer();x.when=v.get("when").integer();
            const auto made=mod::places::read(v.get("job").string(),metres(x.hub));if(!made||x.id.empty()||all_.count(x.id)||all_.size()>=PlacesMax){++bad;continue;}
            x.document=mod::jobs::canonical(made->job);x.name=made->job.name;const auto& at=made->job.start.at;x.at={at.x,at.y,at.z};x.region=int64_t(made->job.start.region);
            if(x.id[0]=='p')next_=std::max(next_,uint64_t(std::strtoull(x.id.c_str()+1,nullptr,10))+1);
            all_[x.id]=x;}catch(const std::exception&){++bad;}}
    if(in.get("next").isInt())next_=std::max(next_,uint64_t(std::max<int64_t>(1,in.get("next").integer())));
    ++serial_;dirty_=false;return bad;}
}
