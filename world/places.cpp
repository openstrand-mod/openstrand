#include "places.h"
#include "ready_world.h"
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
bool placeCall(const std::string& c){return c=="places"||c=="place"||c=="place-put"||c=="place-remove"||c=="place-crew";}
// The hub that comes with the server (ready_world.h): there while the rule is on, nobody has made one and nothing stands in its way. Another version of the
// server brings its own; one the owner changed is theirs, and one they took down stays down.
void Places::ready(const Policy& p,int64_t now){
    const std::string rules=p.readyWorld+"|"+p.openPlay+"|"+(p.homes?"1":"0");if(rules==readyFor_)return;
    readyFor_=rules;const auto had=std::find_if(all_.begin(),all_.end(),[](const auto& x){return x.second.hub;});if(had!=all_.end()&&had->second.account!=ReadyAccount)return;
    if(p.readyWorld!="on"||p.openPlay!="on"||!p.homes||hubGone_){if(had!=all_.end()){all_.erase(had);++serial_;dirty_=true;}return;}
    const auto made=mod::places::read(ReadyHub,metres(true));if(!made)return;
    const auto& at=made->job.start.at;for(const auto& [id,o]:all_)if(!o.hub&&(!o.region||o.region==int64_t(made->job.start.region))&&!mod::places::free(at.x,at.z,metres(true),o.at[0],o.at[2],metres(false)))return;
    Place x;x.id="hub";x.account=ReadyAccount;x.by=ReadyName;x.hub=true;x.document=mod::jobs::canonical(made->job);x.name=made->job.name;x.at={at.x,at.y,at.z};x.region=int64_t(made->job.start.region);x.when=now/1000;
    if(had!=all_.end()){if(had->second.document==x.document)return;x.version=had->second.version+1;}
    all_[x.id]=x;++serial_;dirty_=true;}
Reply Places::api(World& w,const std::string& method,const std::string& call,const std::string& query,const std::string& body,const std::string& signer,const std::string& token,int64_t now,const AccountSource& remote,const std::function<uint64_t(const std::string&)>& crewOf){
    AccountSource source=remote;source.now=now/1000;
    try{
        const bool read=call=="places"||call=="place";if(!placeCall(call)||method!=(read?"GET":"POST"))return error(404,"not found");
        const auto p=w.policy();if(!p.homes)fail(404,"this server keeps no places");
        Value in=Value::object();if(!read){if(body.size()>1024*1024)fail(400,"place body too large");in=json::parseBody(body,BodyValues);}
        std::string account=signer;if(account.empty()&&!token.empty())account=w.jobAccount(token,call=="place-put",now/1000);
        if(account.empty()&&!read)fail(403,"a job token or signed call is required");
        if(!account.empty()&&(w.banned(account)||account==ReadyAccount))fail(403,"player is banned");
        const bool owner=w.isHost(account);   // the owner, or the host's game on a server without keys
        const auto crew=[&](const std::string& who)->uint64_t{return who.empty()||!crewOf?0:crewOf(who);};const uint64_t his=crew(account);
        std::lock_guard<std::mutex> g(lock_);ready(p,now);
        // Who may change it: its maker (of the hub that comes with the server its owner), and the crew it was opened to while its maker is still in it.
        const auto may=[&](const Place& x){if(!account.empty()&&(x.account==account||(owner&&x.account==ReadyAccount)))return true;
#ifndef MUTANT_PLACE_CREW_LEFT
            if(x.crew&&crew(x.account)!=x.crew)return false;
#endif
#ifdef MUTANT_PLACE_ANY_CREW
            return x.crew&&his;};
#else
            return x.crew&&his==x.crew;};
#endif
        const auto view=[&](const Place& x){auto v=Value::object();if(x.crew)v.set("crew",true);if(may(x))v.set("may",true);if(!x.last.empty())v.set("last",x.last);v.set("id",x.id);v.set("name",x.name);v.set("by",x.by);v.set("hub",x.hub);v.set("mine",!account.empty()&&x.account==account);v.set("version",x.version);v.set("region",x.region);v.set("at",pointOf(x.at));v.set("metres",int64_t(metres(x.hub)));return v;};
        if(call=="places"){
            // since: the number of the last answer: nothing changed, and the answer is short.
            const int64_t serial=int64_t(his%1000000)*1000000000+serial_;   // in another crew he may change others: the list is told again
            auto out=Value::object();out.set("serial",serial);out.set("homes",p.homes);if(owner)out.set("owner",true);
            if(asked(query,"since")==std::to_string(serial)){out.set("same",true);return ok(out);}
            auto list=Value::array();for(const auto& [id,x]:all_)list.push(view(x));out.set("places",list);return ok(out);}
        if(call=="place"){
            const auto i=all_.find(asked(query,"id"));if(i==all_.end())fail(404,"no such place");
            auto out=view(i->second);out.set("job",json::parse(i->second.document));return ok(out);}
        if(call=="place-remove"){
            const auto i=all_.find(text(in,"id",16));if(i==all_.end())fail(404,"no such place");
#ifndef MUTANT_PLACE_ANYONES
            if(i->second.account!=account&&!owner)fail(403,"only who made it takes it down");
#endif
            if(i->second.account==ReadyAccount)hubGone_=true;
            all_.erase(i);++serial_;dirty_=true;auto out=Value::object();out.set("removed",true);return ok(out);}
        if(call=="place-crew"){   // crew: whether his crew may change it; back: as its maker had it, before one of them did
            const auto i=all_.find(text(in,"id",16));if(i==all_.end()||i->second.hub)fail(404,"no such place");auto& x=i->second;
#ifndef MUTANT_PLACE_ANYONES
            if(x.account!=account)fail(403,"only who made it says who changes it");
#endif
            if(in.get("crew").kind()==Value::Bool){if(in.get("crew").boolean()&&!his)fail(403,"You belong to no crew");x.crew=in.get("crew").boolean()?his:0;}
            if(in.get("back").boolean(false)){if(x.own.empty())fail(404,"Nobody else changed it");const auto was=mod::places::read(x.own,metres(false));if(!was)fail(400,"what was there cannot be read any more");
                const auto& at=was->job.start.at;for(const auto& [id,o]:all_)if(id!=x.id&&(!o.region||!was->job.start.region||o.region==int64_t(was->job.start.region))&&!mod::places::free(at.x,at.z,metres(false),o.at[0],o.at[2],metres(o.hub)))fail(403,"Too close to "+o.name+" now");
                x.document=mod::jobs::canonical(was->job);x.name=was->job.name;x.at={at.x,at.y,at.z};x.region=int64_t(was->job.start.region);x.when=now/1000;++x.version;x.own.clear();x.last.clear();}
            ++serial_;dirty_=true;return ok(view(x));}
        // place-put: a new one, or with `id` that one as it is now.
        bool hub=in.get("hub").kind()==Value::Bool&&in.get("hub").boolean();if(hub&&!owner)fail(403,"only the server's owner makes its hub");
#ifndef MUTANT_PLACE_HUB_SAID
        if(in.has("id"))if(const auto i=all_.find(text(in,"id",16));i!=all_.end())hub=i->second.hub;   // what it is, it stays: the room and what may stand in it go by that
#endif
        const auto& given=in.get("job");std::string why;const auto made=mod::places::read(given.isString()?given.string():given.dump(),metres(hub),&why);if(!made)fail(400,why.empty()?"invalid place":why);
        std::string instead;                             // the hub that came with the server, which makes room for one of the owner's own
        Place x;if(in.has("id")){const auto i=all_.find(text(in,"id",16));if(i==all_.end())fail(404,"no such place");
#ifndef MUTANT_PLACE_ANYONES
            if(!may(i->second))fail(403,"only who made it changes it");
#endif
#ifndef MUTANT_PLACE_MEANWHILE
            if(in.get("version").isInt()&&in.get("version").integer()!=i->second.version)fail(409,(i->second.last.empty()?i->second.by:i->second.last)+" changed it while you did. Open it again: yours is kept as a draft if you save it");
#endif
            x=i->second;++x.version;if(owner&&x.account==ReadyAccount)x.account=account;}   // changed by the owner it is theirs from now on
        else{int64_t mine=0;for(const auto& [id,o]:all_)mine+=o.account==account&&!o.hub;
#ifndef MUTANT_PLACE_MANY
            if(!hub&&mine>=p.homes)fail(403,p.homes==1?"You have a home already: change it, or take it down first":"You have "+std::to_string(mine)+" homes already, the most here");
#endif
            if(hub)for(const auto& [id,o]:all_){if(o.hub&&o.account!=ReadyAccount)fail(403,"this server has a hub already: change that one");if(o.hub)instead=id;}
            if(all_.size()>=PlacesMax)fail(403,"this server has no room for another place");
            x.account=account;x.hub=hub;}
        const auto& at=made->job.start.at;
#ifndef MUTANT_PLACE_ON_ANOTHER
        for(const auto& [id,o]:all_)if(id!=x.id&&id!=instead&&(!o.region||!made->job.start.region||o.region==int64_t(made->job.start.region))&&!mod::places::free(at.x,at.z,metres(x.hub),o.at[0],o.at[2],metres(o.hub)))fail(403,"Too close to "+o.name+": there have to be "+std::to_string(int(metres(x.hub)+metres(o.hub)+mod::places::GapMetres))+" m between them");
#endif
        const bool others=!x.id.empty()&&x.account!=account;   // one of his crew: what its maker put there is kept for them, and the place stays where it is
#ifndef MUTANT_PLACE_CREW_MOVES
        if(others&&std::hypot(at.x-x.at[0],at.z-x.at[2])>metres(false))fail(403,"Only who made it moves it that far");
#endif
        if(!others){x.own.clear();x.last.clear();}
#ifndef MUTANT_PLACE_OWN_LOST
        else if(x.own.empty())x.own=x.document;
#endif
        x.document=mod::jobs::canonical(made->job);if(x.document.size()>PlaceBytes)fail(400,"that is too much for one place");
        size_t old=0;if(const auto i=all_.find(x.id);i!=all_.end())old=i->second.document.size()+i->second.own.size();
        if(bytes()-old+x.document.size()+x.own.size()>PlaceBytesMax)fail(403,"this server has no room for another place");
        if(auto& last=put_[account];now-last<PlaceEveryMs&&last)fail(429,"one moment: a place was sent just now");else last=now;
        x.name=made->job.name;x.at={at.x,at.y,at.z};x.region=int64_t(made->job.start.region);x.when=now/1000;(others?x.last:x.by)=w.jobPlayerName(account,source);if(x.id.empty())x.id="p"+std::to_string(next_++);
        if(!instead.empty()){all_.erase(instead);hubGone_=true;}
        auto& kept=all_[x.id]=x;++serial_;dirty_=true;auto out=view(kept);out.set("left",int64_t(made->left));return ok(out);
    }catch(const Refused& e){return error(e.status,e.what());}catch(const std::exception& e){return error(400,e.what());}
}
Value Places::snapshot(uint64_t* generation) const {
    std::lock_guard<std::mutex> g(lock_);if(generation)*generation=dirty_.generation();
    auto out=Value::object(),list=Value::array();out.set("next",int64_t(next_));
    for(const auto& [id,x]:all_){auto v=Value::object();v.set("id",x.id);v.set("account",x.account);v.set("by",x.by);v.set("hub",x.hub);v.set("version",x.version);v.set("when",x.when);v.set("job",x.document);if(x.crew)v.set("crew",int64_t(x.crew));if(!x.own.empty()){v.set("last",x.last);v.set("own",x.own);}list.push(v);}
    out.set("list",list);if(hubGone_)out.set("hub_gone",true);return out;}
size_t Places::restore(const Value& in){
    std::lock_guard<std::mutex> g(lock_);all_.clear();next_=1;readyFor_.clear();hubGone_=in.get("hub_gone").kind()==Value::Bool&&in.get("hub_gone").boolean();size_t bad=0;if(!in.isObject())return 0;
    for(const auto& v:in.get("list").items()){
        try{Place x;x.id=v.get("id").string();x.account=v.get("account").string();x.by=v.get("by").string();x.hub=v.get("hub").boolean();x.version=v.get("version").integer();x.when=v.get("when").integer();
            const auto made=mod::places::read(v.get("job").string(),metres(x.hub));if(!made||x.id.empty()||all_.count(x.id)||all_.size()>=PlacesMax){++bad;continue;}
            x.document=mod::jobs::canonical(made->job);x.name=made->job.name;const auto& at=made->job.start.at;x.at={at.x,at.y,at.z};x.region=int64_t(made->job.start.region);
            if(v.get("crew").isInt())x.crew=uint64_t(std::max<int64_t>(0,v.get("crew").integer()));
            if(v.get("own").isString()){x.own=v.get("own").string();if(v.get("last").isString())x.last=v.get("last").string();}
            if(x.id[0]=='p')next_=std::max(next_,uint64_t(std::strtoull(x.id.c_str()+1,nullptr,10))+1);
            all_[x.id]=x;}catch(const std::exception&){++bad;}}
    if(in.get("next").isInt())next_=std::max(next_,uint64_t(std::max<int64_t>(1,in.get("next").integer())));
    ++serial_;dirty_=false;return bad;}
}
