#include "link_events.h"
#include "link.h"
#include "world.h"
#include <algorithm>
#include <cmath>
namespace world {
namespace {
using json::Value;
[[noreturn]] void bad(const char* why){throw std::runtime_error(why);}
bool known(const std::string& k){return k=="mule"||k=="camp"||k=="gazer"||k=="rain"||k=="replay"||k=="bosslife"||k=="level"||k=="order"||k=="unit";}
bool orders(const std::string& k){return k=="order"||k=="unit";}
bool allowed(const Policy& p,const std::string& k){return orders(k)?p.cargo=="on":k=="level"||p.enemies=="on";}
void fields(const Value& v,std::initializer_list<const char*> names){
    if(!v.isObject())bad("expected an object");
    for(auto& m:v.members()){bool yes=false;for(auto n:names)yes=yes||m.first==n;if(!yes)bad("unknown field");}}
bool text(const Value& v,size_t most){return v.isString()&&!v.string().empty()&&v.string().size()<=most;}
void numbers(const Value& v,size_t count,double bound,bool exactCount){
    if(v.isNull())return;
    if(!v.isArray()||v.items().size()>count||(exactCount&&v.items().size()!=count))bad("bad event numbers");
    for(auto& n:v.items())if((!n.isInt()&&n.kind()!=Value::Real)||!std::isfinite(n.real())||std::fabs(n.real())>bound)bad("bad event number");}
LinkEvent readEvent(const Value& v,EventKey& key){
    fields(v,{"kind","key","party","value","by","revision","age","place","data","object","object_server"});
    const auto kind=v.get("kind").string();
    if(!known(kind)||!v.get("key").isInt()||!v.get("value").isInt()||v.get("value").integer()<0||v.get("value").integer()>1000||
       !text(v.get("by"),128)||!text(v.get("revision"),96)||!v.get("age").isInt()||v.get("age").integer()<0||v.get("age").integer()>linkedEventKeep(kind))bad("bad event");
    int64_t party=0;
    if(orders(kind)){
        if(!v.get("party").isInt()||(party=v.get("party").integer())<1||party>MaxParty||
           (kind=="order"&&(v.get("value").integer()<1||v.get("value").integer()>3))||(kind=="unit"&&v.get("value").integer()!=1))bad("bad event party");
        numbers(v.get("place"),3,1e7,true);numbers(v.get("data"),EventDataMax,1e10,false);
    }else if(v.has("party")||v.has("place")||v.has("data"))bad("non-order has order fields");
    if(kind=="level"){
        if(!serverIdText(v.get("object_server").string())||!objectIdText(v.get("object").string())||linkedLevelKey(v.get("object").string())!=v.get("key").integer())bad("bad level object");
    }else if(v.has("object")||v.has("object_server"))bad("non-level has an object");
    key={kind,v.get("key").integer(),party};
    LinkEvent e;e.by=v.get("by").string();e.revision=v.get("revision").string();e.object=v.get("object").string();e.objectServer=v.get("object_server").string();
    e.value=v.get("value").integer();e.age=v.get("age").integer();e.place=v.get("place");e.data=v.get("data");return e;
}
}
EventFilter parseEventFilter(const std::string& s){
    if(s=="none")return {};
    if(s=="all")return {"mule","camp","gazer","rain","replay","bosslife","level","order","unit"};
    EventFilter out;size_t at=0;
    do{auto end=s.find(',',at);auto k=s.substr(at,end==std::string::npos?end:end-at);
        if(!known(k)||!out.insert(k).second)bad("event filter: all, none, or distinct known kinds separated by commas");
        if(end==std::string::npos)break;
        at=end+1;
    }while(at<=s.size());
    return out;
}
int64_t linkedEventKeep(const std::string& k){return k=="level"?LevelKeepSeconds:k=="rain"?RainKeepSeconds:k=="replay"||k=="bosslife"?ReplayKeepSeconds:orders(k)?OrderKeepSeconds:EventKeepSeconds;}
int64_t linkedLevelKey(const std::string& id){uint64_t h=1469598103934665603ull;for(unsigned char c:id){h^=c;h*=1099511628211ull;}return int64_t(h&((uint64_t(1)<<52)-1));}

Reply World::linkEvents(const EventFilter& filter,const Filter& objects,const std::string& body,int64_t now) const {
    std::lock_guard<std::mutex> g(lock_);
    Value ask;
    try{
        if(body.size()>MaxLinkRequestBytes)bad("request too large");
        ask=json::parseBody(body);fields(ask,{"format","server","after"});
        if(!ask.get("format").isInt()||ask.get("format").integer()!=1||!serverIdText(ask.get("server").string())||ask.get("server").string()==serverId_||
           !ask.get("after").isInt()||ask.get("after").integer()<0||ask.get("after").integer()>int64_t(LinkEventMax))bad("bad request");
    }catch(const std::exception&){return {400,"{}"};}
    Value list=Value::array();size_t scanned=0,bytes=0;const size_t after=size_t(ask.get("after").integer());
    // The cursor counts the source map, including filtered/expired entries: expiry between pages cannot shift it.
    for(auto& item:events_){
        if(scanned<after){++scanned;continue;}
        if(list.items().size()>=LinkEventPage||bytes>=LinkEventBytes/2)break;
        ++scanned;const auto& kind=std::get<0>(item.first);const auto& e=item.second;
#ifndef MUTANT_LINK_EVENTS_EXPORT
        if(!filter.count(kind))continue;
#else
        (void)filter;
#endif
#ifndef MUTANT_LINK_EVENTS_POLICY_OUT
        if(!allowed(policy_,kind))continue;
#endif
        if(now-e.at>linkedEventKeep(kind))continue;
        Value v=Value::object();v.set("kind",kind);v.set("key",std::get<1>(item.first));v.set("value",e.value);v.set("by",e.by);
        v.set("revision",epoch_+"-"+std::to_string(e.stamp));v.set("age",std::max<int64_t>(0,now-e.at));
        if(orders(kind)){
            v.set("party",std::get<2>(item.first));
            auto array=[&](const char* name,const std::vector<double>& ns){if(ns.empty())return;Value a=Value::array();for(double n:ns)a.push(std::floor(n)==n&&std::fabs(n)<9e15?Value(int64_t(n)):Value(n));v.set(name,a);};
            array("place",e.place);array("data",e.data);}
        if(kind=="level"){
            // A level only travels with a shared, exported structure, under its real online id. Never guess a hash.
            const Object* object=nullptr;
            for(auto& o:objects_)if((o.second.originServer.empty()||o.second.originServer==ask.get("server").string())&&linkedLevelKey(o.first)==std::get<1>(item.first)){object=&o.second;break;}
            if(!object||!object->share.empty())continue;
            Shared s;s.server=serverId_;s.id=object->id;s.creator=object->creator;s.name=object->originServer.empty()?object->name:object->originName;s.post=object->post;s.updated=object->updated;
#ifndef MUTANT_LINK_EVENTS_OBJECT_OUT
            if(!passes(objects,s,false,now))continue;
#else
            (void)objects;
#endif
            const auto id=object->originServer.empty()?object->id:object->originId;
            v.set("object",id);v.set("object_server",object->originServer.empty()?serverId_:object->originServer);v.set("key",linkedLevelKey(id));}
        bytes+=v.dump().size();list.push(v);
    }
    Value out=Value::object();out.set("format",1);out.set("kind","coop-world-events");out.set("server",serverId_);
    out.set("version",versionLocked()+"-"+std::to_string(stamps_));out.set("events",list);out.set("next",int64_t(scanned));out.set("more",scanned<events_.size());return {200,out.dump()};
}

EventPuller::EventPuller(World& w,const LinkConfig& c,Fetch fetch):world_(w),name_(c.name),filter_(c.eventImport),lease_(std::max(15,c.everySeconds*3)),fetch_(std::move(fetch)),config_(std::make_shared<LinkConfig>(c)){}
bool EventPuller::poll(int64_t now){
    try{
        std::map<EventKey,LinkEvent> all;std::string server,version;int64_t after=0;
        for(size_t page=0;;++page){
            if(page>LinkEventMax/LinkEventPage+1)bad("too many event pages");
            Value ask=Value::object();ask.set("format",1);ask.set("server",world_.serverId());ask.set("after",after);
            std::string response;if(!fetch_(ask.dump(),response))bad("no event answer");
            if(response.size()>LinkEventBytes)bad("event page too large");
            Value in=json::parse(response);fields(in,{"format","kind","server","version","events","next","more"});
            if(!in.get("format").isInt()||in.get("format").integer()!=1||in.get("kind").string()!="coop-world-events"||!serverIdText(in.get("server").string())||
               in.get("server").string()==world_.serverId()||!text(in.get("version"),128)||!in.get("events").isArray()||in.get("events").items().size()>LinkEventPage||
               !in.get("next").isInt()||in.get("next").integer()<after||in.get("next").integer()>int64_t(LinkEventMax)||in.get("more").kind()!=Value::Bool)bad("bad event page");
            if(!page){server=in.get("server").string();version=in.get("version").string();
#ifndef MUTANT_LINK_EVENTS_PEER
                if(!peer_.empty()&&server!=peer_)bad("link changed server identity");
#endif
            }
#ifndef MUTANT_LINK_EVENTS_ATOMIC
            else if(server!=in.get("server").string()||version!=in.get("version").string())bad("events changed between pages");
#endif
            for(auto& v:in.get("events").items()){
                EventKey key;auto e=readEvent(v,key);
                if(!e.objectServer.empty()&&e.objectServer!=server&&e.objectServer!=world_.serverId())bad("level names a third server");
                if(!all.emplace(key,e).second)bad("duplicate event");}
            if(all.size()>LinkEventMax)bad("too many events");
            if(!in.get("more").boolean())break;
            if(in.get("next").integer()<=after)bad("event cursor did not advance");
            after=in.get("next").integer();
        }
        for(auto it=all.begin();it!=all.end();){
#ifndef MUTANT_LINK_EVENTS_IMPORT
            if(!filter_.count(std::get<0>(it->first)))it=all.erase(it);else
#endif
            ++it;}
        world_.importEvents(name_,server,all,lease_,now,config_->importFilter,config_->exportFilter);peer_=server;why_.clear();return true;
    }catch(const std::exception& e){why_=e.what();return false;}
}

void World::importEvents(const std::string& link,const std::string& server,const std::map<EventKey,LinkEvent>& entries,int64_t lease,int64_t now,const Filter& objectImport,const Filter& objectExport){
    std::lock_guard<std::mutex> g(lock_);
    if(!serverIdText(server)||server==serverId_||entries.size()>LinkEventMax)bad("bad event source");
    auto old=linkedEvents_.find(link);
    if(old==linkedEvents_.end()&&linkedEvents_.size()>=LinkEventPeers)bad("too many event links");
    size_t count=entries.size();for(auto& p:linkedEvents_)if(p.first!=link)count+=p.second.entries.size();
    if(count>LinkEventMax)bad("too many linked events");
    LinkedEvents next;next.server=server;next.heard=now;next.lease=lease;next.objectImport=objectImport;next.objectExport=objectExport;
    for(auto& item:entries){
        auto e=item.second;e.at=now-e.age;
        if(old!=linkedEvents_.end()){
            auto prior=old->second.entries.find(item.first);
            if(prior!=old->second.entries.end()&&prior->second.revision==e.revision){
                // A repeated snapshot cannot renew an event or change the contents of one revision.
                next.entries.emplace(item.first,prior->second);continue;}}
        e.stamp=++stamps_;next.entries.emplace(item.first,std::move(e));}
    linkedEvents_[link]=std::move(next);
}

bool World::linkedParty(const EventKey& key,int64_t now) const {
    for(auto& peer:linkedEvents_)if(now-peer.second.heard<=peer.second.lease){
        auto found=peer.second.entries.find(key);
        if(found!=peer.second.entries.end()&&now-found->second.at<=linkedEventKeep("order"))return true;}
    return false;
}
void World::appendLinkedEvents(Value& list,const std::string& player,uint64_t after,bool full,int64_t now) const {
    std::map<EventKey,std::pair<const LinkEvent*,std::string>> picked;
    for(auto& peer:linkedEvents_){
#ifndef MUTANT_LINK_EVENTS_TIMEOUT
        if(now-peer.second.heard>peer.second.lease)continue;
#endif
        for(auto& item:peer.second.entries){
            const auto& kind=std::get<0>(item.first);const auto& e=item.second;
#ifndef MUTANT_LINK_EVENTS_POLICY_IN
            if(!allowed(policy_,kind))continue;
#endif
            if(now-e.at>linkedEventKeep(kind))continue;
            EventKey key=item.first;
            if(kind=="level"){
                const Object* object=nullptr;
                if(e.objectServer==serverId_){auto o=objects_.find(e.object);if(o!=objects_.end()&&o->second.originServer.empty())object=&o->second;}
                else {auto origin=byOrigin_.find({peer.second.server,e.object});if(origin!=byOrigin_.end()){
                    auto o=objects_.find(origin->second);if(o!=objects_.end()&&o->second.via==peer.second.server)object=&o->second;}}
                if(!object)continue;
                Shared s;s.server=e.objectServer;s.id=e.object;s.creator=object->creator;s.name=object->originServer.empty()?object->name:object->originName;s.post=object->post;s.updated=object->updated;
#ifndef MUTANT_LINK_EVENTS_OBJECT_IN
                if(!servedTo(*object,player)||!passes(e.objectServer==serverId_?peer.second.objectExport:peer.second.objectImport,s,false,now))continue;
#else
                (void)player;
#endif
                std::get<1>(key)=linkedLevelKey(object->id);}
            // A link never overrides a local record or its party leader. Success and higher levels can come from
            // another player's contribution; a remote start/failure cannot take over a locally led party.
            auto local=events_.find(key);
#ifndef MUTANT_LINK_EVENTS_AUTHORITY
            if(local!=events_.end()&&now-local->second.at<=linkedEventKeep(kind)&&!(kind=="order"&&local->second.value==1&&e.value==2)&&!(kind=="level"&&e.value>local->second.value))continue;
#else
            (void)local;
#endif
            auto previous=picked.find(key);
            if(previous==picked.end()||previous->second.first->at<e.at)picked[key]={&e,peer.second.server};
        }
    }
    for(auto& item:picked){
        const auto& e=*item.second.first;if(!full&&e.stamp<=after)continue;
        if(list.items().size()>=BuiltFullMax)break;
        const auto& kind=std::get<0>(item.first);Value v=Value::object();v.set("kind",kind);v.set("key",std::get<1>(item.first));v.set("value",e.value);
        if(orders(kind)){v.set("party",std::get<2>(item.first));v.set("age",std::max<int64_t>(0,now-e.at));if(!e.place.isNull())v.set("place",e.place);if(!e.data.isNull())v.set("data",e.data);}
        list.push(v);
    }
}
}
