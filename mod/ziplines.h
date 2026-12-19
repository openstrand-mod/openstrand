#pragma once
// A zipline network across players (opt-in `group_ziplines`; README.md, "Zipline networks across players";
// game_offsets.md, "Ziplines: how the game links them"). A link between two ziplines is not data: no server message
// carries one. Each game links a zipline, when it is made, to every zipline of the same world within the game's reach
// (PassableRadiusLv2), whoever built either, and a zipline taken down leaves every list. So a network spans players as
// soon as every game holds the same ziplines (build_received and livebuild.h put the others' there) at the same level
// (a zipline's reach follows its level). What this module adds:
// - a reader of every zipline and its links (read only);
// - the check against the game's own rule: a pair that stands within reach of both and is not linked (one end made
//   while the other's record was not in the table yet), and a link to a zipline that does not stand (one the server's
//   world keeps out of play in state 0 is still linked by the game's range query, which looks at no state);
// - the repair, with the game's own pieces of its link routine (weak handle, append, release, move), a few at a time
//   and only for what was found at two checks running;
// - the levels of this player's own ziplines said to the server as world events `level` (the others' games raise
//   their copies with the game's own routine, groupevents.h), so a zipline reaches as far in every game.
// Game-free here but nativeApi.
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace mod::ziplines {
// Build 13300582 (static; game_offsets.md).
constexpr uint64_t ObjectClass=0x3ddcc38;   // DSZiplineConstructionPoint's table at object +0
constexpr uint64_t RecordClass=0x3ddcde8;   // its table at object +0x18: the construction record's first pointer
constexpr uint64_t Links=0x528;             // object +0x528 count (i32), +0x52c capacity (i32), +0x530 entries
constexpr uint64_t LinkBytes=24;            // an entry: a weak handle {the other zipline's record, prev, next}
constexpr uint64_t WorldWord=0x38;          // object +0x38 (u16): only ziplines of one world are linked
constexpr uint64_t ConfigPointer=0x90,Reach=0x4ac;   // the zipline's config, its PassableRadiusLv2 (f32)
constexpr uint8_t FirstType=21,LastType=23; // Stage, Player and Net zipline (EDSConstructionPointType)
constexpr unsigned MaxLinks=128;            // a list longer than this is not read (no zipline has so many in reach)
constexpr float MinReach=1,MaxReach=5000;   // a reach outside this is not believed (the zipline is left out of the check)
// The game's pieces of link (0x2ce5520) and unlink (0x2ce57f0), and the calls in them (linkCalls).
constexpr uint64_t WeakTake=0x191c790,WeakDrop=0x191c810,ListAppend=0x1b54bd0,ListMove=0x1b3e9d0;
constexpr uint64_t LinkTakeCall=0x2ce55fa,LinkAppendCall=0x2ce560b,LinkDropCall=0x2ce5615,UnlinkDropCall=0x2ce58c6,UnlinkMoveCall=0x2ce58ec;
constexpr uint64_t StepMs=5000;             // one check every 5 s
constexpr unsigned Looks=2;                 // a pair is repaired once it was found at this many checks running
constexpr unsigned RepairsPerStep=8,TriesPerPair=3;
struct Zip {
    uint64_t record=0,object=0;             // record = object + 0x18 (what a link names)
    uint32_t id=0,level=0,creator=0;uint8_t type=0,state=0,owner=0;bool removing=false;
    uint16_t world=0;float reach=0;std::array<double,3> at{};std::string online;
    std::vector<uint64_t> links;bool linksRead=false;   // the records its list names (a null handle left out)
};
// Built, realized or being realized, not marked for removal (record states: 0 inactive, 3 being removed).
bool standing(const Zip&);
// Every zipline of the construction table whose two class pointers are the zipline's, with its links.
std::vector<Zip> read(const discovery::Sampler&,mod::ImageBase base,uint64_t imageSize);
// `from`'s list lacks (missing) or holds (ghost) the zipline whose record is `to`.
struct Pair { uint64_t from=0,to=0; bool operator<(const Pair& o) const {return from!=o.from?from<o.from:to<o.to;} bool operator==(const Pair& o) const {return from==o.from&&to==o.to;} };
struct Check {
    size_t ziplines=0,own=0,others=0,links=0,across=0;   // links: pairs linked either way; across: of different players
    std::vector<Pair> missing,ghosts;
};
// The game's rule, read back: two standing ziplines of one world closer than the reach of both are linked both ways;
// none links to a zipline that does not stand. Between the two reaches either is the game's choice.
Check check(const std::vector<Zip>&);
std::string line(const Check&);
// One line per zipline (lab `puppet.zipline links`): id, online id, owner, level, state, world, place, reach and the
// ziplines its list names (by online id, else by construction id; "?" for one this table does not hold).
std::vector<std::string> dump(const std::vector<Zip>&);
// Repairs found at Looks checks running, at most RepairsPerStep, a pair at most TriesPerPair times; and the levels of
// this player's own ziplines (owner 1, on the server, level 2 and up) not said at that level yet.
struct Level { std::string online; uint32_t level=0; };
struct Step { std::vector<Pair> link,unlink; std::vector<Level> say; std::vector<Pair> givenUp; };
class Keeper {
public:
    Step step(const std::vector<Zip>&,const Check&);
private:
    std::map<Pair,unsigned> missing_,ghosts_,tries_;std::set<Pair> givenUp_;std::map<std::string,uint32_t> said_;
    void plan(std::map<Pair,unsigned>& seen,const std::vector<Pair>& now,std::vector<Pair>& out,Step& s,size_t& budget);
};
// The calls of the game's link (0x2ce5520) and unlink (0x2ce57f0) that prove the routines below are the zipline's own:
// {call site, callee} as pinned-build RVAs. The Xbox app's build (another compile) has the link's take (0x191c790) and
// the unlink's move (0x1b3e9d0) inlined: there the unlink's inlined move calls the take at the pinned move call's place.
const std::vector<std::array<uint64_t,2>>& linkCalls(const std::string& build);
// The game's own pieces of its link routine (0x2ce5520) and unlink loop (0x2ce57f0), each checked before use; on the
// game thread only. Both take records (a Pair): link puts `to` into `from`'s list (false when it is there already or
// either is not a zipline); unlink takes that entry out of `from`'s list. Throws when this build differs.
struct Api { std::function<bool(uint64_t from,uint64_t to)> link,unlink; };
Api nativeApi(const discovery::Sampler&);
}
