#pragma once
// A round of another player's that was turned onto this one's body when it was fired (shotaim.h, Shot::target): did it hit, and what does it cost
// (docs/design/shootout.md)? The game of the one who is hit decides, and never by what the shooter says of it: the way of the round has to come near a
// place where he really stood within the last moments. Moments, because the shooter saw him a little late: whoever aimed well at what they saw has hit.
// What the world has between them is asked of the caller. Pure.
#include "hostiledmg.h"
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
namespace mod::shothit {
using Vec3=std::array<double,3>;                       // the game's axes, z up
constexpr double NearMetres=.7;                        // this near to his axis a round has hit: his width, and what the two pictures of him are apart
constexpr double KeptMs=800;                           // his places so far back count
constexpr double ReachMetres=160;                      // farther off nobody is hit (shotaim::MaxM and what he moved)
constexpr double LowMetres=.1,HighMetres=1.75,CrouchedMetres=1.1;   // his axis: from his feet to his head
constexpr double MuzzleMetres=4;                       // a round begins this near to where the shooter stands
constexpr uint64_t ShelterMs=2000;                     // back in the match he is let alone for so long
struct Been { double ms=0;Vec3 at{};bool crouched=false; };
// Where he was, a moment long.
class Trail {
public:
    void put(double ms,const Vec3& at,bool crouched);
    struct Pass { double metres=0,along=0,ago=0;Vec3 at{}; };                   // how near the round passes his axis, how far from its start, how long ago he was there, and where on him
    std::optional<Pass> pass(double now,const Vec3& from,const Vec3& way) const;    // the nearest; nothing: he was nowhere
    void clear(){been_.clear();}
private:
    std::deque<Been> been_;
};
// The blood one round of this weapon takes (the game's id): 0, nothing that shoots people. A shotgun's is for each of its pellets.
float blood(uint8_t weapon);
enum class Why : uint8_t { Hit,Off,Safe,Mate,Harmless,NotThere,Beside,Wall,Spent };
const char* name(Why);
struct Facts {
    bool on=false;                                     // the run is under way, players may shoot each other in it, and he is in the world and on his feet
    bool safe=false;                                   // he is in a base, or came back only now
    bool foe=false,shooterSafe=false;                  // of the shooter: plays the same run on another side; is in a base himself
    float hitCap=hostiledmg::AmountCap,budget=hostiledmg::BudgetPerWindow,each=0;   // each: what every round takes, whatever the weapon (the server's hostile_round_blood); 0: what the weapon does
};
struct Round { Vec3 from{},way{};uint8_t weapon=0;std::optional<Vec3> shooter; };   // way: a unit vector; shooter: where he stands here
struct Verdict { Why why=Why::Off;float blood=0;double metres=0,along=0; };
// clear: nothing of the world between two places (the caller's ray). Nothing is taken from the budget but by a hit.
Verdict judge(const Round&,const Trail&,const Facts&,hostiledmg::Budget&,double now,const std::function<bool(const Vec3&,const Vec3&)>& clear);
}
