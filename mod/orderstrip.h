#pragma once
// Removing a duplicate case of an order must not cancel the order. The case ledger deletes a game's copy of order cargo that another
// player holds (or that the ledger made twice); the game can take a running order out of progress when the cargo it started with is
// deleted. The guard notes the order's state before a delete of one of its units, reads it again CheckMs later, and when it went from
// running to not running and nobody finished or failed it, the delete broke the order: that is logged, said in the mod status, and
// no more units of that order are deleted in this world (the duplicate stays, which is a nuisance and not a loss).
// The idea (the order's state before and 3 s after, "locked" for the rest of the session) is Stranded Together's
// (TrollTaylor/stranded-together@781ee2a, native/mod/cargo_rules.hpp StripBroke, cargo_strip.cpp), re-made for the case ledger
// of many players (CREDITS.md). Pure: the glue reads the order table and does the delete.
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace mod::orderstrip {
constexpr uint16_t Progress=4,Failed=8,Success=16;   // the game's order state (+0x2c): 1 available, 4 in progress, 8 failed, 16 success, 64 not available
constexpr uint8_t Completed=4;                        // the game's order result (+0x2a)
constexpr double CheckMs=3000,ForgetMs=60000;
// One look at an order: read is false when the order was not in the table.
struct Seen {bool read=false;uint16_t state=0;uint8_t result=0;};
inline bool running(const Seen& s){return s.read&&s.state==Progress;}
// Finished or failed by the game's own play: a completion or a failure is not a break.
inline bool ended(const Seen& s){return s.read&&(s.state==Failed||s.state==Success||s.result==Completed);}
bool broke(const Seen& before,const Seen& after);
class Guard {
public:
    // A delete of a unit of `mission` is about to be made. `before` is the order as it is now; a second delete of the same order
    // within a check keeps the first look.
    void deleted(uint64_t mission,const Seen& before,double nowMs);
    // Deletes of this order's units are held back (a delete of one broke it in this world).
    bool blocked(uint64_t mission) const {return blocked_.count(mission)>0;}
    struct Result {uint64_t mission=0;Seen before,after;bool broke=false;std::string line;};
    // Every check that is due: `read` gives the order as it is now.
    template<class Read> std::vector<Result> check(double nowMs,Read read){
        std::vector<Result> out;
        for(auto it=pending_.begin();it!=pending_.end();){
            if(nowMs<it->second.at){++it;continue;}
            out.push_back(settle(it->first,it->second.before,read(it->first),nowMs));
            it=pending_.erase(it);}
        return out;}
    void newWorld(){pending_.clear();blocked_.clear();}
    size_t pending() const {return pending_.size();}
    size_t blockedCount() const {return blocked_.size();}
    unsigned checked() const {return checked_;}
    unsigned broken() const {return broken_;}
    unsigned skipped() const {return skipped_;}
    void skippedOne(){++skipped_;}
private:
    struct P {Seen before;double at=0;};
    Result settle(uint64_t mission,const Seen& before,const Seen& after,double nowMs);
    std::map<uint64_t,P> pending_;std::set<uint64_t> blocked_;unsigned checked_=0,broken_=0,skipped_=0;
};
std::string describe(const Seen&);
}
