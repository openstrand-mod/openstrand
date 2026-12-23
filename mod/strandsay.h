#pragma once
// What this player has built, said to the group's server by the mod (config `game_service`; docs/design/online-coop.md, "Structures").
//
// In ordinary group play the game itself uploads what its player builds, to the group's server. Signed in to the game's own online service it uploads there,
// once, and the group's server hears nothing. So the mod reads the player's own structures from the game (own_strand.h, read only) and says each one that the
// service has taken, under the id it got there. The others' games then make copies as they do in ordinary group play (livebuild.h). A copy carries that same id:
// when the service itself hands the other player this structure too, the game's own stays and the copy goes, and a like given to it is a like for the builder.
//
// A structure the service has not taken yet (no id) is not said. One that is gone is said to be gone only while the player stands near its place and the game
// shows it missing several looks in a row: the game's table also loses structures by a load or a change of region.
#include "own_strand.h"
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::strandsay {
constexpr uint64_t LookMs=3000,FailMs=10000,FailMaxMs=60000;   // between two looks; after a failed call, twice as long each time
constexpr size_t PerCall=48;                                    // objects, and gone ones, in one call (the server takes 64)
constexpr double NearMetres=120;                                // a missing structure counts as gone only from this near
constexpr unsigned MissingLooks=3;
constexpr double SamePlaceMetres=0.5;
// An id as the service gives them: the kind's letter and 12 letters or digits.
bool idText(const std::string& id,char letter);
// The object as the server's createObject reads it; "" when it cannot be said (no id, no kind the others' games make, a rope or bridge whose line or angle is not read).
std::string object(const own_strand::Structure&);
struct Known { std::array<double,3> at{}; unsigned missing=0; bool refused=false; };
class Say {
public:
    // A look at the player's own structures (every record of the game; the rest is left out here). The body of a call to make now, or nothing.
    // One call at a time: nothing more until answered().
    std::optional<std::string> look(const std::vector<own_strand::Structure>&,const std::array<double,3>& porter,bool porterKnown,uint64_t now);
    // Its answer (status 0: no answer). True when it was taken.
    bool answered(int status,const std::string& body,uint64_t now);
    size_t said() const {return known_.size();}
    unsigned added=0,removed=0,refused=0;   // counted for the log
private:
    std::map<std::string,Known> known_;             // what the server has of this player by this way
    std::vector<std::pair<std::string,std::array<double,3>>> sent_;std::vector<std::string> gone_;
    bool listed_=false,waiting_=false;uint64_t next_=0;unsigned failures_=0;
};
}
