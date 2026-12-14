#pragma once
// A carried ledger case lost in a voidout (case_ledger; mod_runtime_cases.cpp caseLoseWatch). The game's own signal is the crater
// table (voidout.h): a NEW crater this game's own porter caused is a voidout that just happened. A carried case whose record the game
// frees within WindowMs of such a crater, while its porter's last place is inside the crater's radius plus MarginM, was taken with
// them: the ledger says `lose` (lost cargo), not `gone`. Craters the mod queued for another player (group_voidouts) never count.
// Game-free: the table arrives as plain values; voidoutlost_rules_test.cpp. Flat distance (x, y of the game's axes), as the
// game's own crater test (catcher::sIsInAnnihilationArea) measures it.
//  WindowMs  60 s: a catch's crater is queued when the eat starts, the record is freed when the porter is consumed (seconds later),
//            and the respawn wait follows; one minute covers it and is shorter than a second trip into the same BT area.
//  MarginM   25 m: the crater is centred on the catch and a carried case is on the porter's back, so the porter stood inside it; the
//            margin only absorbs the sample's age (a run is 8 m/s, the place is read every 250 ms) and the crater's own rounding.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <set>
#include <vector>
namespace mod::voidoutlost {
constexpr uint64_t WindowMs=60000;
constexpr double MarginM=25;
struct Crater {uint32_t id=0;std::array<double,3> at{};float radius=0;};
struct Table {bool readable=false;uint32_t counter=0;std::vector<Crater> craters;};
enum class Why {None,Down,Voidout};
class Watch {
public:
    // One look at the game's crater table. `received`: the ids of craters the mod queued itself for another player. The first
    // look (and the first after a load, when the counter went down) only learns the table's history.
    void look(const Table& t,const std::set<uint32_t>& received,uint64_t now){
        if(!t.readable)return;
#ifndef MUTANT_VOIDOUTLOST_LOAD
        if(primed_&&t.counter<counter_){primed_=false;events_.clear();}
#else
        if(primed_&&t.counter<counter_)primed_=false;
#endif
        if(!primed_){primed_=true;counter_=t.counter;
#ifndef MUTANT_VOIDOUTLOST_HISTORY
            return;
#endif
        }
        for(auto& k:t.craters){
#ifndef MUTANT_VOIDOUTLOST_HISTORY
            if(k.id<=counter_)continue;
#endif
#ifndef MUTANT_VOIDOUTLOST_REMOTE_COUNTS
            if(received.count(k.id))continue;
#endif
            events_.push_back({now,k.at,k.radius});}
#ifndef MUTANT_VOIDOUTLOST_TWICE
        counter_=std::max(counter_,t.counter);   // the same crater is not new on the next look (it is listed pending, then active)
#endif
        prune(now);
    }
    // Did a voidout of this game's porter just happen at `place` (the case's last place on their back, game axes)?
    bool voidout(const std::array<double,3>& place,uint64_t now) const {
        for(auto& e:events_){
#ifndef MUTANT_VOIDOUTLOST_WINDOW
            if(now<e.at||now-e.at>WindowMs)continue;
#endif
#ifndef MUTANT_VOIDOUTLOST_FAR
            const double dz=
#ifdef MUTANT_VOIDOUTLOST_3D
                place[2]-e.where[2];
#else
                0;
#endif
            const double reach=double(e.radius)+
#ifndef MUTANT_VOIDOUTLOST_MARGIN
                MarginM;
#else
                0;
#endif
            if(!std::isfinite(place[0])||!std::isfinite(place[1])||std::hypot(std::hypot(place[0]-e.where[0],place[1]-e.where[1]),dz)>reach)continue;
#endif
            return true;}
        return false;
    }
    // Why a carried case left the porter's back as lost cargo: they are down (vitals) or a voidout happened at them. A voidout is the
    // more specific reason; both orders (the crater first or the dead state first) give one answer.
    Why why(bool down,const std::array<double,3>& place,uint64_t now) const {
#ifndef MUTANT_VOIDOUTLOST_WHY_DOWN
        if(voidout(place,now))return Why::Voidout;
#endif
        return down?Why::Down:Why::None;
    }
    // True the first time for a case (its record slot); a case is told to the ledger and the log once.
    bool report(uint64_t slot){
#ifdef MUTANT_VOIDOUTLOST_REPORT_TWICE
        (void)slot;return true;
#else
        return told_.insert(slot).second;
#endif
    }
    void forget(){primed_=false;events_.clear();told_.clear();}
    size_t events() const {return events_.size();}
private:
    void prune(uint64_t now){events_.erase(std::remove_if(events_.begin(),events_.end(),[&](const Event& e){return now>=e.at&&now-e.at>WindowMs;}),events_.end());}
    struct Event {uint64_t at;std::array<double,3> where;float radius;};
    std::vector<Event> events_;std::set<uint64_t> told_;bool primed_=false;uint32_t counter_=0;
};
}
