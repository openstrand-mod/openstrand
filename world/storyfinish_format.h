#pragma once
// Optional completion coverage. Checkpoints stay opaque to the server; only the authorised publisher supplies it.
#include "../common/json.h"
#include <algorithm>
#include <optional>
#include <set>
namespace world::storyfinish {
constexpr size_t MaxOrders=32,MaxCoverage=1024;
inline bool token(const std::string& s){return !s.empty()&&s.size()<=64&&s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")==std::string::npos;}
struct Coverage {
    std::string instance,playthrough,server,timeline;int64_t sequence=0;std::vector<uint64_t> orders;
};
inline json::Value document(const Coverage& c){auto v=json::Value::object(),a=json::Value::array();v.set("format",1);v.set("instance",c.instance);v.set("playthrough",c.playthrough);v.set("server",c.server);v.set("timeline",c.timeline);v.set("sequence",c.sequence);for(auto n:c.orders)a.push(n);v.set("orders",a);return v;}
inline Coverage coverage(const json::Value& v){Coverage c;
    // Local manifests add file and offer fields; the transport separately bounds the opaque coverage object.
    if(!v.isObject()||v.dump().size()>4096||v.get("format").integer()!=1)throw std::runtime_error("invalid completion coverage");
    c.instance=v.get("instance").string();c.playthrough=v.get("playthrough").string();c.server=v.get("server").string();c.timeline=v.get("timeline").string();c.sequence=v.get("sequence").integer();
    if(!token(c.instance)||!token(c.playthrough)||!token(c.server)||!token(c.timeline)||!v.get("sequence").isInt()||c.sequence<=0||!v.get("orders").isArray()||v.get("orders").items().empty()||v.get("orders").items().size()>MaxOrders)throw std::runtime_error("invalid completion coverage");
    std::set<uint64_t> seen;for(auto& n:v.get("orders").items()){auto id=n.integer();if(!n.isInt()||id<=0||id>UINT32_MAX||!seen.insert(uint64_t(id)).second)throw std::runtime_error("invalid completed order");c.orders.push_back(uint64_t(id));}return c;
}
// What a launcher tells its game about the story it plays. `covered` is what the host's earlier launches already published
// for this playthrough (the mod checks the orders are still completed before it trusts it); `why` is one line saying why the
// feature stays idle, for the mod's log.
struct Session {std::string instance,playthrough,server;bool shared=false,publisher=false;std::string name="";Coverage covered;std::string why="";};
inline json::Value document(const Session& s){auto v=json::Value::object();v.set("format",1);v.set("instance",s.instance);v.set("playthrough",s.playthrough);v.set("server",s.server);v.set("shared",s.shared);v.set("publisher",s.publisher);v.set("name",s.name);
    if(!s.covered.orders.empty()){v.set("covered",document(s.covered));}
    if(!s.why.empty()){v.set("why",s.why);}
    return v;}
inline Session session(const json::Value& v){Session s;s.instance=v.get("instance").string();s.playthrough=v.get("playthrough").string();s.server=v.get("server").string();s.shared=v.get("shared").boolean();s.publisher=v.get("publisher").boolean();s.name=v.get("name").string().substr(0,160);s.why=v.get("why").string().substr(0,200);
    if(v.get("format").integer()!=1||!token(s.instance)||!token(s.playthrough)||!token(s.server))throw std::runtime_error("invalid story session");
    if(v.has("covered"))try{s.covered=coverage(v.get("covered"));}catch(const std::exception&){s.covered={};}
    return s;}
// Small files between the launcher and the mod, each bound to the playthrough they are about.
// Pending: completed orders seen by the host mod and not yet captured; they survive a quit before the room was quiet.
inline json::Value pendingDocument(const Session& s,const std::vector<uint64_t>& ids){auto v=json::Value::object(),a=json::Value::array();v.set("format",1);v.set("playthrough",s.playthrough);v.set("server",s.server);for(auto n:ids)a.push(n);v.set("orders",a);return v;}
inline std::vector<uint64_t> pendingFrom(const Session& s,const json::Value& v){std::vector<uint64_t> out;
#ifndef MUTANT_HOSTFINISH_PENDING_PLAYTHROUGH
    if(v.get("playthrough").string()!=s.playthrough||v.get("server").string()!=s.server)return out;
#endif
    if(v.get("format").integer()!=1||!v.get("orders").isArray()||v.get("orders").items().size()>MaxOrders)return out;
    for(auto& n:v.get("orders").items()){auto id=n.integer();if(!n.isInt()||id<=0||id>UINT32_MAX)return {};out.push_back(uint64_t(id));}return out;}
// Published: written by the launcher once the covered save is on the server (sha256 of the file and the coverage's place).
inline json::Value publishedDocument(const Coverage& c,const std::string& sha,int64_t generation){auto v=json::Value::object();v.set("format",1);v.set("sha256",sha);v.set("timeline",c.timeline);v.set("sequence",c.sequence);v.set("generation",generation);return v;}
inline bool publishedMatches(const json::Value& v,const Coverage& c,const std::string& sha){
#ifdef MUTANT_HOSTFINISH_PUBLISHED
    return v.get("format").integer()==1&&v.get("timeline").string()==c.timeline&&v.get("sequence").integer()==c.sequence;
#endif
    return v.get("format").integer()==1&&v.get("sha256").string()==sha&&v.get("timeline").string()==c.timeline&&v.get("sequence").integer()==c.sequence;}
// Announced: the newest publication the guest's mod already told the player about (it is not told again at every start).
inline json::Value announcedDocument(const Session& s,int64_t generation){auto v=json::Value::object();v.set("format",1);v.set("playthrough",s.playthrough);v.set("server",s.server);v.set("generation",generation);return v;}
inline int64_t announcedFrom(const Session& s,const json::Value& v){
#ifdef MUTANT_HOSTFINISH_ANNOUNCED
    return v.get("generation").isInt()?v.get("generation").integer():0;
#endif
    return v.get("format").integer()==1&&v.get("playthrough").string()==s.playthrough&&v.get("server").string()==s.server&&v.get("generation").isInt()?v.get("generation").integer():0;}
}
