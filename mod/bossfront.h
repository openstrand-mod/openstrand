#pragma once
// The catcher bosses' Director (bossapi.h) across a hot reload (docs/design/hot-reload.md, step 6): the same front door
// as the spawn registry's (spawnfront.h). The resident keeps its Director and the Exec of its tick (the arena loads, the
// keyed far fights, their ends and drops, the whale fix and hold: all native and guarded); it lends the Director itself
// (its bosses, loads and holds, the code that queues, paces, watches and releases them) to the feature module while one
// is loaded. After every call the resident's Director is restored from the module's state, so its readers (the clamps,
// the boss option tick, the traces, mstate) read the same bosses either way. The clamps stay resident.
//
// A module that holds both the registry and the Director places the registry's boss groups on its own Director
// (bossplace.h), never through the resident: a module call never makes another module call.
#include "bossapi.h"
#include "spawnwire.h"
#include <functional>
#include <optional>
#include <string>
namespace mod::bossfront {
namespace ba=mod::bossapi;
constexpr uint32_t Schema=1;
constexpr const char* Kind="bossapi";
using Call=std::function<int(const std::string& service,const std::string& in,std::string& out)>;
// One call of the resident's Exec (modfeat_services boss): the request and its reply.
struct Request {uint8_t kind=0;uint32_t pool=0,key=0;ba::Vec3 at{};uint8_t behaviour=1,on=0;std::string why;};
struct Reply {ba::Result result=ba::Result::Ok;uint64_t value=0;std::string text;};
std::string encode(const Request&);
bool decode(const std::string&,Request&);
std::string encode(const Reply&);
bool decode(const std::string&,Reply&);
uint32_t execHas(const ba::Exec&);   // bits 1u<<MODFEAT_BOSS_* of the functions the Exec has
// The resident's side of a module's Exec call (the Exec of the step in progress; none: 0).
int serveExec(const ba::Exec*,uint32_t op,const std::string& in,std::string& out);
class Front {
public:
    explicit Front(ba::Director& local):local_(local){}
    bool lent()const{return lent_;}
    void beforeChange(const std::function<bool(const std::string& state)>& park);
    std::string afterChange(const std::optional<std::string>& left,bool running,Call call);
    std::vector<uint32_t> place(const ba::Placement&,std::string& why);
    bool release(uint32_t key,std::string& why);
    size_t releaseAll();
    void step(const ba::Look&,const ba::Exec&,uint64_t now);   // throws what the Director's step threw
    std::string census();
    void preload(ba::Kind,uint64_t now);
    void hold(ba::Kind);
    void releaseHolds();
    void poolHeadroom(uint32_t);
    const ba::Exec* exec()const{return exec_;}   // the Exec of the step in progress (the module's calls into it)
    // A state of the module's Director that came with another front's answer (the registry's step placed bosses).
    void restored(const std::string& state);
    std::function<void(const std::string&)> note;
private:
    ba::Director& local_;bool lent_=false,parked_=false;Call call_;const ba::Exec* exec_=nullptr;std::string told_;
    bool remote(const std::string& service,const std::string& args,std::string& results,std::string& error);
};
// The Director the module holds.
class Held {
public:
    struct Host {
        std::function<int(uint32_t op,const std::string& in,std::string& out)> exec;   // 1 answered, 0 refused, -1 failed
        std::function<void(const std::string&)> log;
    };
    bool take(const std::string& state,Host,std::string& why);
    bool holds()const{return holds_;}
    std::string give()const{return director_.save();}
    void drop(){holds_=false;director_=ba::Director{};}
    int serve(const std::string& service,const std::string& in,std::string& out);   // bossapi.*: 1, 0, -1
    ba::Director& director(){return director_;}
private:
    ba::Director director_;Host host_;bool holds_=false;
};
}
