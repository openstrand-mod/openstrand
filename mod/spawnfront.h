#pragma once
// The spawn registry's front door across a hot reload (docs/design/hot-reload.md, step 5): the resident mod keeps its
// Registry (spawnreg.h) with the families' spawners, and lends the registry itself (the groups, the loads, the code that
// places, watches, times and releases them) to the reloadable feature module while one is loaded. Pure: no game.
//
//   - Front (resident): every place, release, step, preload, hold and census the resident's glue asks goes to the
//     module while it holds the registry, and to the resident's own Registry otherwise. After each call to the module
//     the resident's Registry is restored from the state the module answers with, so the resident's readers (jobs, trap
//     steering, mstate, the boss option tick) read the same groups either way.
//   - Around a change of module (hotload_host.h beforeChange/afterChange): the resident parks its registry's state in
//     the hand-over (kind "spawnreg", spawnwire.h Schema) when it holds it; the next module claims it in its attach; a
//     state nobody claimed (no module now, a module that refused to attach or knows another schema) is taken back by the
//     resident, which then runs the registry itself. The live groups (their keys and members, the actors the spawners
//     own) never move: only the code that decides about them is replaced.
//   - Held (module): the registry the module holds, its spawners the resident's (modfeat_services spawner), and the
//     spawnreg.* services the Front calls (serve).
//   - serveSpawner (resident): the resident's side of the module's spawner calls: the local Registry's backends.
#include "spawnreg.h"
#include "spawnwire.h"
#include "trapwants.h"
#include <functional>
#include <optional>
#include <string>
namespace mod::spawnfront {
namespace sr=mod::spawnreg;
// A service of the module: 1 done, 0 no module or not its service, -1 failed (out may still hold a reply).
using Call=std::function<int(const std::string& service,const std::string& in,std::string& out)>;
class Front {
public:
    explicit Front(sr::Registry& local):local_(local){}
    bool lent()const{return lent_;}
    // Before a change of module: park the local registry's state when the resident holds it (park: true kept).
    void beforeChange(const std::function<bool(const std::string& state)>& park);
    // After it: `left` is the state still parked (nobody claimed it), `running` a module is loaded now, `call` its services.
    // Returns a line for the log ("" nothing to say).
    std::string afterChange(const std::optional<std::string>& left,bool running,Call call);
    uint32_t place(const sr::Placement&,std::string& why);
    bool release(uint32_t key,std::string& why);
    size_t releaseOwner(const std::string& owner);
    size_t releaseAll();
    void step(const sr::Look&,uint64_t now);   // throws what the registry's step threw (a spawner's failure)
    bool preload(const std::string& kind,uint64_t now);
    bool hold(const std::string& kind);
    void releaseHolds();
    void holdPool(uint32_t);
    std::string census();
    // The boss options' policy (trapwants.h): the module's while it holds the registry.
    mod::trapwants::Wants wants();
    // The lab's spawn line (spawnreg::parse): the module's parser while it holds the registry (its trap options).
    std::optional<sr::Command> parse(const std::string& line,const std::string& stamp);
    std::function<void(const std::string&)> note;   // "SPAWNREG the feature module ..." when a call to it fails
    // The module's Director state that came with an answer (its registry's step placed or released bosses on it).
    std::function<void(const std::string&)> companion;
private:
    sr::Registry& local_;bool lent_=false,parked_=false;Call call_;std::string told_;   // told_: the last failure logged
    // The module's answer: its error ("" none) and results in `in`, then the state the local registry takes. false: no
    // answer (the module did not take the call); the local registry is left as it was.
    bool remote(const std::string& service,const std::string& args,std::string& reply,std::string& error);
};
uint32_t spawnerHas(const sr::Registry& local,uint32_t family);   // modfeat_services spawner_has
int serveSpawner(const sr::Registry& local,uint32_t family,uint32_t op,const std::string& in,std::string& out);
// The registry the module holds.
class Held {
public:
    struct Host {
        std::function<uint32_t(uint32_t family)> has;
        std::function<int(uint32_t family,uint32_t op,const std::string& in,std::string& out)> spawner;
        std::function<int64_t()> weaponSlots;
        std::function<bool(std::string&)> slotsText;   // false: none
        std::function<void(const std::string&)> note;
        // A family's backend the module has itself (the boss family on its own Director, bossplace.h): used instead of
        // the resident's spawner, so a module call never makes another. nullopt: the resident's.
        std::function<std::optional<sr::Backend>(uint32_t family)> local;
        std::function<std::string()> companion;   // the module's Director state, sent with every answer that changes
    };
    // The state the resident or the last module parked; false (why): not taken, nothing held.
    bool take(const std::string& state,Host,std::string& why);
    bool holds()const{return holds_;}
    std::string give()const{return registry_.save();}   // for the hand-over when the module goes
    void drop(){holds_=false;registry_=sr::Registry{};}
    // A spawnreg.* service: 1 done, 0 not one of them (or nothing held), -1 failed (the reply says why).
    int serve(const std::string& service,const std::string& in,std::string& out);
    sr::Registry& registry(){return registry_;}
private:
    sr::Registry registry_;Host host_;bool holds_=false;
};
}
