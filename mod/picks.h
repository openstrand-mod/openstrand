#pragma once
// What lies about in a job to be picked up (pickkinds.h, docs/design/picks.md): which of it is there now, who took what, and what they still have of it. Every game sees for its own
// player and hears of the others: nobody is asked and nobody waits. What two take in the same moment both have, and it counts once. Pure; places are in metres, their second number
// is the height.
//
// What the others hear is a state, not an event: a player's word says of eleven things at a time, for each, whether he has taken it an odd or an even number of times. So one word
// that is lost is made good by the next, a row of crystals taken at a run needs few of them, and who comes later is told everything with the last word of each eleven.
#include "pickkinds.h"
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>
namespace mod::picks {
using Vec3=std::array<double,3>;
using pickkinds::Id;
constexpr double ReachFoot=1.4,ReachRide=3.4,BodyHigh=1.8,RideHigh=2.6;      // metres round him, and how high he is
constexpr unsigned PerWord=11,Words=32;constexpr uint64_t SayEveryMs=600,SayAgainMs=5000;   // a player's signals are two a second in all: his words are spaced, and each is said once more
static_assert(pickkinds::Most<=PerWord*Words,"every thing has its place in a word");
inline uint16_t word(unsigned block,unsigned mask){return uint16_t((block&31)<<11|(mask&0x7ff));}
inline unsigned blockOf(uint16_t w){return w>>11;}
struct Thing { Vec3 at{};Id kind=Id::Crystal;unsigned back=0;bool own=false;unsigned tint=0; };   // back: seconds, 0 never; own: each player has his own (a race); tint: a crystal's colour
struct Took { unsigned index=0;uint64_t who=0;Id gives=Id::Crystal;uint64_t ms=0; };               // gives: of a surprise, what it was this time
class Picks {
public:
    void begin(std::vector<Thing> things,uint64_t self);
    bool on() const {return !things_.empty();}
    const std::vector<Thing>& things() const {return things_;}
    // This player went from one place to the other: what he takes on the way. slack: metres more, where his way is only known roughly.
    std::vector<Took> step(const Vec3& from,const Vec3& to,bool rides,uint64_t ms,double slack=0);
    std::vector<Took> heard(uint64_t player,uint16_t seq,uint16_t word,uint64_t ms);
    std::optional<uint16_t> say(uint64_t ms);                                 // what the others have to hear now
    bool there(unsigned i,uint64_t ms) const;                                 // for this player
    uint64_t again(unsigned i,uint64_t ms) const;                             // until it is there again; 0: it is there, or it never is
    unsigned times(unsigned i) const {return i<state_.size()?state_[i].times:0;}   // how often it was taken, of those that count for him
    uint64_t takenAt(unsigned i) const {return i<state_.size()?state_[i].at:0;}
    unsigned crystals(int tint=-1) const;                                     // how many there are; tint: only of that colour
    unsigned taken(int tint=-1) const;                                        // how many of them were taken, one that comes back as often as it was
    unsigned found(int tint=-1) const;                                        // how many of them were taken at all
    bool every(int tint=-1) const;                                            // each of them at least once
    bool endless(int tint=-1) const;                                          // some of them come back
    bool done(int tint,unsigned count) const {const unsigned n=crystals(tint);return n&&(count?taken(tint)>=count:every(tint));}   // count 0: all of them
    uint64_t left(uint64_t player,Id,uint64_t ms) const;                      // milliseconds he still has it
    void lose(uint64_t player){has_.erase(player);}                           // he is knocked out: it is over
    std::vector<uint64_t> having(Id,uint64_t ms) const;                       // who has it now
private:
    struct State { unsigned times=0;uint64_t at=0; };
    struct Heard { std::array<uint16_t,Words> mask{},seq{};std::array<bool,Words> known{}; };
    Took take(unsigned i,uint64_t who,uint64_t ms);
    std::vector<Thing> things_;std::vector<State> state_;uint64_t self_=0;
    std::array<uint16_t,Words> mine_{};std::array<bool,Words> dirty_{};std::array<uint64_t,Words> again_{};uint64_t saidAt_=0;unsigned turn_=0;
    std::map<uint64_t,Heard> heard_;std::map<std::pair<uint64_t,unsigned>,unsigned> nth_;std::map<uint64_t,std::array<uint64_t,pickkinds::Ids>> has_;
};
// What a surprise is for this player, this time: every game says the same.
Id surprise(unsigned index,uint64_t who,unsigned nth);
// How near the way from A to B comes to it, for a body `high` metres over its feet.
double nearest(const Vec3& from,const Vec3& to,const Vec3& thing,double high);
}
