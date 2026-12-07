#pragma once
// The runtime's census of one tick (census.h): the actor manager's units, the MULEs, camps and gazers in the forms the
// features read them, and the floating carts, each read at most once per tick and shared by every feature of that tick.
// Before it, each feature walked the unit list itself (about eight full walks in one tick with every group feature on).
//
// Rules: tick(id) at the start of every tick (a new id forgets the last tick's reads); invalidate() right after the mod
// itself changes a state the census holds (it puts a MULE down, alerts a camp, destroys a gazer; invalidateCarts() when
// it makes, moves, links or removes a cart), so a reader later in the same tick sees that state as the game has it, as
// when every feature read for itself. The places of the actors the mod moves itself (its puppets, a step each tick or
// frame) are not invalidated for: a reader sees them as they were at the census, one step behind, until the next tick.
// Not thread-safe: the runtime uses it under its tick lock only.
#include "census.h"
#include "bts.h"
#include "carts.h"
#include "enemies.h"
#include "groupscan.h"
#include <optional>
#include <vector>
namespace mod::census {
class TickCensus {
public:
    struct Stats { uint64_t builds=0,reuses=0,invalidations=0; };
    void tick(uint64_t id){
#ifndef MUTANT_TICKCENSUS_STALE
        if(id!=tick_){tick_=id;drop();}
#else
        tick_=id;
#endif
    }
    void invalidate(){++stats_.invalidations;drop();}
    void invalidateCarts(){++stats_.invalidations;carts_.reset();cartsFrom_=nullptr;}   // only the carts changed
    const Census& units(const discovery::Sampler& s){
#ifndef MUTANT_TICKCENSUS_EVERY
        if(census_&&census_->sampler()==&s){++stats_.reuses;return *census_;}
#endif
        census_.reset();mules_.reset();camps_.reset();gazers_.reset();allGazers_.reset();scanGazers_.reset();
        census_.emplace(Census::take(s,s.base,&uuids_));++stats_.builds;return *census_;
    }
    const std::vector<enemies::Mule>& mules(const discovery::Sampler& s){
        const auto& c=units(s);if(!mules_)mules_=enemies::readMules(c);return *mules_;}
    const std::vector<enemies::Camp>& camps(const discovery::Sampler& s){
        const auto& c=units(s);if(!camps_)camps_=enemies::readCamps(c);return *camps_;}
    // bts::readGazers; dynamicToo adds the gazers without an identity.
    const std::vector<bts::Gazer>& gazers(const discovery::Sampler& s,bool dynamicToo=false){
        const auto& c=units(s);auto& v=dynamicToo?allGazers_:gazers_;if(!v)v=bts::readGazers(c,dynamicToo);return *v;}
    const std::vector<groupscan::Gazer>& scanGazers(const discovery::Sampler& s){
        const auto& c=units(s);if(!scanGazers_)scanGazers_=groupscan::readGazers(c);return *scanGazers_;}
    // The floating carts (carts.h; the baggage manager's carriers, not the actor manager).
    const std::vector<carts::Cart>& carts(const discovery::Sampler& s){
#ifndef MUTANT_TICKCENSUS_EVERY
        if(carts_&&cartsFrom_==&s){++stats_.reuses;return *carts_;}
#endif
        carts_=carts::read(s,s.base);cartsFrom_=&s;++stats_.builds;return *carts_;}
    const Stats& stats() const {return stats_;}
    uint64_t tickId() const {return tick_;}
private:
    void drop(){census_.reset();mules_.reset();camps_.reset();gazers_.reset();allGazers_.reset();scanGazers_.reset();carts_.reset();cartsFrom_=nullptr;}
    uint64_t tick_=~uint64_t(0);
    LocatorUuids uuids_;
    std::optional<Census> census_;
    std::optional<std::vector<enemies::Mule>> mules_;
    std::optional<std::vector<enemies::Camp>> camps_;
    std::optional<std::vector<bts::Gazer>> gazers_,allGazers_;
    std::optional<std::vector<groupscan::Gazer>> scanGazers_;
    std::optional<std::vector<carts::Cart>> carts_;const discovery::Sampler* cartsFrom_=nullptr;
    Stats stats_;
};
}
