#pragma once
// Optional completion coverage. Checkpoints stay opaque to the server; only the authorised publisher supplies it.
#include "json.h"
#include <algorithm>
#include <set>
namespace world::storyfinish {
constexpr size_t MaxOrders=32,MaxCoverage=1024;
inline bool token(const std::string& s){return !s.empty()&&s.size()<=64&&s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")==std::string::npos;}
struct Coverage {
    std::string instance,playthrough,server,timeline;int64_t sequence=0;std::vector<uint64_t> orders;
};
struct Session {std::string instance,playthrough,server;bool shared=false,publisher=false;std::string name="";};
inline json::Value document(const Session& s){auto v=json::Value::object();v.set("format",1);v.set("instance",s.instance);v.set("playthrough",s.playthrough);v.set("server",s.server);v.set("shared",s.shared);v.set("publisher",s.publisher);v.set("name",s.name);return v;}
inline Session session(const json::Value& v){Session s;s.instance=v.get("instance").string();s.playthrough=v.get("playthrough").string();s.server=v.get("server").string();s.shared=v.get("shared").boolean();s.publisher=v.get("publisher").boolean();s.name=v.get("name").string().substr(0,160);
    if(v.get("format").integer()!=1||!token(s.instance)||!token(s.playthrough)||!token(s.server))throw std::runtime_error("invalid story session");
    return s;}
inline json::Value document(const Coverage& c){auto v=json::Value::object(),a=json::Value::array();v.set("format",1);v.set("instance",c.instance);v.set("playthrough",c.playthrough);v.set("server",c.server);v.set("timeline",c.timeline);v.set("sequence",c.sequence);for(auto n:c.orders)a.push(n);v.set("orders",a);return v;}
inline Coverage coverage(const json::Value& v){Coverage c;
    // Local manifests add file and offer fields; the transport separately bounds the opaque coverage object.
    if(!v.isObject()||v.dump().size()>4096||v.get("format").integer()!=1)throw std::runtime_error("invalid completion coverage");
    c.instance=v.get("instance").string();c.playthrough=v.get("playthrough").string();c.server=v.get("server").string();c.timeline=v.get("timeline").string();c.sequence=v.get("sequence").integer();
    if(!token(c.instance)||!token(c.playthrough)||!token(c.server)||!token(c.timeline)||!v.get("sequence").isInt()||c.sequence<=0||!v.get("orders").isArray()||v.get("orders").items().empty()||v.get("orders").items().size()>MaxOrders)throw std::runtime_error("invalid completion coverage");
    std::set<uint64_t> seen;for(auto& n:v.get("orders").items()){auto id=n.integer();if(!n.isInt()||id<=0||id>UINT32_MAX||!seen.insert(uint64_t(id)).second)throw std::runtime_error("invalid completed order");c.orders.push_back(uint64_t(id));}return c;
}
}
