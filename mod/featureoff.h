#pragma once
// A feature whose game functions do not match the running build is switched off, said once, and the mod keeps running
// (docs/design/feature-off.md). Every build: Steam, Epic, Xbox, and a game update the mod has not seen.
//
// The start-up builds each feature's native calls in a part of its own (Runtime::startPart). A part whose code pins refuse
// (codepins.h: "has no place in this game build", "differs from the pinned build", a signature that differs) is off:
// its calls stay empty, its tick rows are skipped, the features it serves and every feature declared under them
// (modstatus.h registry, parents) are reported unavailable with the reason, and the log says `FEATURE <name> off: <why>`
// once per name. Only the core refuses the whole mod (Core below): without it nothing of the mod can work.
// Portable: no game, no clock.
#include "modstatus.h"
#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace mod::featureoff {
// A part of the start-up: its native calls (`what`, for the player's sentence), the feature keys it serves (status
// screen keys; their children follow through the registry) and the tick rows that use only it (skipped while it is off).
struct Part {const char* name;const char* what;std::vector<const char*> keys;std::vector<const char*> rows;};
inline const std::vector<Part>& parts(){
    static const std::vector<Part> p{
        {"puppet","actor calls (resource, create, place, remove)",{"others_bodies"},{}},
        {"double","resident double calls (sleep, visible, place, animation network)",{"others_bodies"},{"cullQuiet","tickBodies","tickCarry","tickHeld"}},
        {"cargo_create","cargo creation call",{"case_ledger","group_handover"},{}},
        {"cargo_give","cargo give call",{"case_ledger","group_handover"},{}},
        {"cargo_delete","cargo delete call",{"case_ledger","group_handover"},{}},
        {"construct","structure calls (lab)",{},{}},
        {"part_toggle","body part toggle (lab)",{},{}},
        {"unconstruct","structure removal call",{},{}},
        {"game_event","game event read",{},{}},
        {"continue","continue-last-save call",{"auto_continue"},{"auto continue"}},
        {"body","own body probe calls (lab)",{},{"tickBody"}},
        {"gear","gear copy calls",{"others_gear"},{}},
    };
    return p;}
inline const Part* part(const std::string& name){
    for(auto& p:parts())if(name==p.name)return &p;
    return nullptr;}

// The core: refused at start-up, because without it no feature can work. discovery: the executable's code hash and the
// start-up signatures (the porter's pose, the game's frame); dispatch: the game-thread callback every game call runs on;
// presence: the pose reader and the presence log every other player's view of this porter comes from.
inline constexpr const char* Core[]={"discovery","dispatch","presence"};
inline bool isCore(const std::string& name){
#ifdef MUTANT_FEATUREOFF_NO_CORE
    (void)name;return false;
#else
    for(auto* c:Core)if(name==c)return true;
    return false;
#endif
}

// A refusal of a game function this build does not have as pinned (codepins.h, signature checks), as opposed to any
// other error (a bug, a failed read).
inline bool isMismatch(const std::string& why){
    for(const char* m:{"has no place in this game build","differs from the pinned build","differs from this build's own bytes","signature differs","function differs",
                       "does not reach","is not in the game's code","as in the pinned build"})
        if(why.find(m)!=std::string::npos)return true;
    return false;}

// Every feature declared under `keys` in the status registry (children, their children...), without `keys` themselves,
// in registry order.
inline std::vector<std::string> dependents(const std::vector<std::string>& keys){
    std::set<std::string> off(keys.begin(),keys.end());std::vector<std::string> out;
    bool grew=true;
    while(grew){grew=false;
        for(auto& f:modstatus::registry()){
            if(!f.parent[0]||off.count(f.key))continue;
#ifndef MUTANT_FEATUREOFF_NO_DEPENDENTS
            if(off.count(f.parent)){off.insert(f.key);out.push_back(f.key);grew=true;}
#endif
        }}
    return out;}

inline std::string line(const std::string& name,const std::string& why){return "FEATURE "+name+" off: "+why;}

// What is off and why, each name once (the first reason stays).
class Ledger {
public:
    struct Entry {std::string name,why,needs;};   // needs: the part or feature it follows ("" for a part of its own)
    // true the first time `name` goes off: the caller logs line(name, why) then, never again.
    bool off(const std::string& name,const std::string& why,const std::string& needs=""){
#ifndef MUTANT_FEATUREOFF_REPEATS
        for(auto& e:entries_)if(e.name==name)return false;
#endif
        entries_.push_back({name,why,needs});return true;}
    bool isOff(const std::string& name) const {
        return std::any_of(entries_.begin(),entries_.end(),[&](const Entry& e){return e.name==name;});}
    const std::vector<Entry>& entries() const {return entries_;}
    std::string json() const {
        auto esc=[](const std::string& s){std::string t;for(char c:s){if(c=='"'||c=='\\')t+='\\';if(uint8_t(c)>=0x20)t+=c;}return t;};
        std::string o="[";
        for(size_t i=0;i<entries_.size();++i)o+=std::string(i?",":"")+"{\"name\":\""+esc(entries_[i].name)+"\",\"why\":\""+esc(entries_[i].why)+"\",\"needs\":\""+esc(entries_[i].needs)+"\"}";
        return o+"]";}
private:
    std::vector<Entry> entries_;
};

// What the player reads on the status screen for a feature that a part's mismatch turned off, and for one that follows it.
inline std::string reasonFor(const Part& p,const std::string& why){
    return "off: the game's "+std::string(p.what)+" differ in this game build ("+why+"); the rest of OpenStrand keeps running";}
inline std::string reasonNeeds(const std::string& parentTitle){
    return "off: needs "+parentTitle+", which is off in this game build";}
}
