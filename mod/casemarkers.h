#pragma once
// Where the cases of this game's shared story orders are, for the HUD and the map (config `case_markers`; docs/reference/
// features/story-case-markers.md). Game-free: the ledger's story units (caseledger.h Case), the porter's place, the order
// numbers and the other players' names go in; the labels and a stable pin set come out. The runtime converts the ledger's
// wire positions to the game's axes (swapAxes in mod_runtime_cases.cpp) before calling this.
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace mod::casemarkers {
// A ground case within this many metres of the porter is marked on the HUD.
constexpr double GroundRange=300;
constexpr size_t MaxMarkers=64;
// One case of the ledger, in game axes (z up).
struct Case {
    std::string id, where, holder, holderName, owner;
    bool mine=false;                             // this player carries it
    std::array<double,3> at{};
    uint64_t mission=0; int unit=-1; int64_t area=0;   // area: the map it lies in (0: not known, shown on any)
};
// An existing marker of another player on the HUD (a far player): key is the marker's own id. Cases this player holds
// add their text to his marker; no marker is made for a player.
struct Friend {uint64_t key=0; std::string id; std::u16string name;};
struct Input {
    std::vector<Case> cases;
    std::set<uint64_t> orders;                   // the story orders under way in this game
    std::map<uint64_t,uint64_t> numbers;         // mission -> its number in the story document (0/absent: not known)
    std::map<std::string,std::u16string> names;  // account -> the name to show (owner of a case on the ground)
    std::vector<Friend> friends;
    std::array<double,3> porter{}; bool porterKnown=true;
};
// A ground case on the HUD: where it lies and its label ("Case 2 . dropped by Ann", "Case 2" without a name).
struct Marker {uint64_t key=0; std::array<double,3> at{}; std::u16string label;};
// The text a friend's existing marker gains: "carries case 2, 3".
struct FriendTag {uint64_t key=0; std::u16string text;};
// One known ground case on the map: "Order 7 case 2 (ground)" (the mission's short form when its number is not known).
struct Pin {uint64_t key=0; std::array<double,3> at{}; std::u16string label; uint64_t mission=0; int unit=-1; uint32_t area=0;};
struct Result {
    std::vector<Marker> ground;      // nearest first, at most MaxMarkers
    std::vector<FriendTag> friends;
    std::vector<Pin> pins;           // sorted by key: a stable set
    std::vector<uint64_t> added, removed;   // pins added/removed since the previous update
};
// The stable ids of a case's marker and pin: the case id's hash under a tag of the mod's (markId: 0x434d, the HUD's own
// ids; pinId: 0x4d43, the map's label hook takes ids whose top byte is 0x4d).
uint64_t markId(const std::string& caseId);
uint64_t pinId(const std::string& caseId);
// "Case K", K = unit + 1.
std::u16string caseTag(int unit);
// "Case K . dropped by NAME" (just "Case K" when name is empty).
std::u16string groundLabel(int unit,const std::u16string& name);
// "carries case K" / "carries case K, L": the units sorted, each as its case number.
std::u16string friendLabel(const std::vector<int>& units);
// "Order N case K (ground)"; the number when known, else the mission id's short form (its low 16 bits, hexadecimal).
std::u16string pinLabel(uint64_t mission,int unit,const std::map<uint64_t,uint64_t>& numbers);
// The log lines of a change, for the mod log (a live check and a tester's report read them): "CASEMARK pin added KEY \"label\"
// at x,y,z" and "CASEMARK pin removed KEY" for the pins added/removed by this update, and "CASEMARK marks N: \"label\" at x,y,z; ..."
// when the HUD marks or their labels changed (places to the metre; `last` keeps the previous marks' text, start it empty).
std::vector<std::string> changeLines(const Result& r,std::string& last);
// Keeps the pin set of the last update so a tick with the same cases reports no change (pins are added and removed, not
// rebuilt each tick).
class Tracker {
public:
    Result update(const Input&);
    const std::vector<Pin>& pins() const {return last_;}
private:
    std::vector<Pin> last_;
};
}
