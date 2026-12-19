#pragma once
#include "codepins.h"
// Bounded, experimental promotion of a vehicle actor requested by this mod. No persistence writes or cleanup.
#include "parked.h"
#include "discovery.h"
namespace mod::vehiclebody {
using Log=std::function<void(const std::string&)>;
constexpr uint64_t DurationMs=20000,PeriodMs=1000;
// UNVERIFIED live; recovered statically for build 13300582. Evidence: game_offsets.md, vehicle body promotion.
constexpr uint64_t Promote=0x22f6e90,Create=0x2f68b70,Resolve=0x1dde990;
struct Gate { bool enabled=false,probe=false,thread=false,world=false,safe=false; };
std::string gate(const Gate&);
struct Calls {
    std::function<uint64_t(uint64_t)> resolve;
    std::function<uint16_t(uint64_t)> scene;
    std::function<void(uint64_t)> create;
    std::function<void(uint64_t)> promote;
};
// A checked span of the pinned build and the Xbox app's build's own bytes at the map's place of it (-1: any byte).
struct Fingerprint {uint64_t rva;std::vector<uint8_t> bytes;std::vector<int16_t> xbox;};
const std::vector<Fingerprint>& fingerprints();
const codepins::Table& fingerprintPins();   // the same as pins (the Xbox app's build's own bytes where its compile differs)
// The Xbox app's build inlines the LOD promotion (Promote: live byte +0x20, actor vt+0x100, then LOD +0x24 = 2; its copy in
// the vehicle unit update passes 0 as the second argument): there the mod does those steps itself (promoteLod).
bool promoteByHand(const std::string& build);
constexpr uint64_t ActorLive=0x20,ActorLod=0x24,ActorCreateBody=0x100;
template<class Create> void promoteLod(uint64_t actor,Create createBody){
#ifndef MUTANT_VBODY_PROMOTE_LIVE
    if(!*reinterpret_cast<const volatile uint8_t*>(actor+ActorLive))return;
#endif
    if(createBody(actor))*reinterpret_cast<volatile uint32_t*>(actor+ActorLod)=2;
}
// Empty on a checked call; otherwise a refusal. The injected calls let the same guards run against fake memory.
std::string promote(const discovery::Sampler&,const parked::Vehicle&,const parked::UnitActor&,const Calls&,const Log&);
Calls nativeCalls(mod::ImageBase base);
// One request, one promotion attempt, readbacks through t=20 s even if the body appears earlier. A lost execution
// gate cancels mutation permanently; observation continues. Every candidate must match id AND new actor AND place.
class Probe {
    parked::Vehicle vehicle_;std::set<uint64_t> before_;
    uint64_t since_=0,next_=0,actor_=0;bool attempted_=false,done_=false;
public:
    Probe(parked::Vehicle v,std::set<uint64_t> before,uint64_t now):vehicle_(std::move(v)),before_(std::move(before)),since_(now),next_(now){}
    bool done() const{return done_;}
    void step(uint64_t now,const Gate&,const parked::Api&,const Log&);
};
}
