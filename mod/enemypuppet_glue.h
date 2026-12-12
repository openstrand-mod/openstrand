#pragma once
// The runtime's side of the frozen enemy puppets: the members this game does not hold, each with its authority's place, handed to the Fleet
// (enemypuppet.h) with the native calls of a MULE's actor made on demand. Windows only in effect (the natives throw elsewhere: the glue then does
// nothing and says why, once). A test gives the factory itself. Static only: nothing here has run in OpenStrand.
#include "enemypuppet.h"
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace mod::enemypuppet {
struct GlueMember {
    uint64_t key=0,actor=0,entity=0;   // entity 0: not realized here (parked at its authority's place, never frozen)
    bool heard=false;                  // the authority's place is known and fresh
    Vec3 at{};float yaw=0;
    double distM=-1;                   // this game's porter to the copy
    bool mine=false;                   // this game holds the member
    bool noPlace=false;                // the pose stream places it
};
struct GlueSettings {unsigned cap=SlotsDefault;bool hideWhenOwnerHidden=false;};
class Glue {
public:
    using Factory=std::function<Ops(uint64_t key,uint64_t actor,uint64_t entity)>;   // throws when the build or the actor differs
    Glue(Factory,GlueSettings,std::function<void(const std::string&)> log);
    // The real one: the native calls over this sampler.
    Glue(discovery::Sampler&,GlueSettings,std::function<void(const std::string&)> log);
    // One look. cutscene: a cutscene plays; off: give everything back (the world, the link or the switch).
    void tick(const std::vector<GlueMember>&,uint64_t now,bool cutscene,bool off);
    void releaseAll(uint64_t now,const char* why);
    unsigned frozen() const {return fleet_.frozen();}
    bool frozen(uint64_t key) const {return fleet_.frozen(key);}   // whether this member's copy is held by our Occupied message
    unsigned followed() const {return fleet_.followed();}
    const Counters& counters() const {return fleet_.counters();}
    bool broken() const {return broken_;}
    std::string text() const;
private:
    struct Slot {uint64_t actor=0,entity=0;bool failed=false;std::optional<Ops> ops;};
    Factory factory_;GlueSettings settings_;std::function<void(const std::string&)> log_;
    std::map<uint64_t,Slot> slots_;Fleet fleet_;bool broken_=false;
};
}
