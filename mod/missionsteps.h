#pragma once
// The mission graph's steps as a story event stream (docs/reference/features/story-steps.md). The game's mission handler
// (0x1433A5B50) runs once for every message a mission graph answers; a watch-only hook on it turns each run into a node
// (mission id, message hash) and each game says them to the server (event kind `step`), which keeps them for a while as a
// record of the story. Nothing replays them and nothing holds a player back for them yet: Stranded Together's hold is racy
// and off, and its finding stands that no handler runs in delivery-order tests, so the stream is not universal.
// The handler's address, the entry-to-mission walk of the graph service and the node idea come from Stranded Together
// (TrollTaylor/stranded-together@937adbe, native/mod/mission_watch.cpp, mission_rules.hpp), checked against this build (CREDITS.md).
//
// Stream and Reader are pure (the reader works over the Sampler's reads); the hook only pushes the entry it was run for into a
// ring, and the game thread resolves and says them (a resolve walks the game's tables: never inside the handler).
#include "gamelayout.h"
#include "codepins.h"
#include "discovery.h"
#include "groupevents.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace mod::missionsteps {
struct Node {uint64_t mission=0;uint32_t msg=0;bool operator<(const Node& o) const {return mission!=o.mission?mission<o.mission:msg<o.msg;}bool operator==(const Node& o) const {return mission==o.mission&&msg==o.msg;}};
constexpr uint64_t MissionMost=(uint64_t(1)<<20)-1;
// The node on the wire: key mission << 32 | message hash (a mission above 20 bits, or 0, has none), value 1.
int64_t keyOf(const Node&);
groupevents::Event toEvent(const Node&);
struct Heard {bool ok=false;int64_t party=0;std::string name;Node node;double ageMs=0;};
Heard fromEvent(const groupevents::Event&);
constexpr double SayAgainMs=240000,SayWindowMs=1000;constexpr size_t PendingMax=256,SaidMax=4096,SaysPerWindow=20;
// What to say: a node once, then again after SayAgainMs (the server keeps it StepKeepSeconds), at most SaysPerWindow a second;
// the rest wait (PendingMax of them, the oldest dropped). A node that is not a mission's (mission 0) is not said.
class Stream {
public:
    void feed(const Node&,double nowMs);
    std::vector<Node> take(double nowMs);
    size_t pending() const {return pending_.size();}
    uint64_t dropped() const {return dropped_;}
    uint64_t seen() const {return seen_;}
    size_t known() const {return said_.size();}
    void clear(){pending_.clear();said_.clear();window_.clear();}
private:
    std::vector<Node> pending_;std::map<Node,double> said_;std::vector<double> window_;uint64_t dropped_=0,seen_=0;
};
// The game's side. Pinned: the handler's entry. read: the mission and message of one handler entry.
const codepins::Table& pins();
std::string verify(const discovery::Sampler&);
constexpr uint64_t Handler=0x33a5b50,MsGlobal=game::DSMissionSystem::Slot,MsGlobal2=0x7c0aff0,MsService=0x38,SvcMap=0x08,SvcBound=0x14,GraphCount=0x20,EntrySize=0x28,MapEntrySize=0x18,HandlerHash=0x20,EntryGraph=0x10;
// The node of a handler entry; mission 0 when no graph holds it (a global handler). ok=false: the tables could not be read.
struct Resolved {bool ok=false;Node node;};
class Reader {
public:
    explicit Reader(const discovery::Sampler& s):s_(&s){}
    Resolved resolve(uint64_t entry);
    uint64_t unresolved() const {return unresolved_;}
    void forget(){cache_.clear();}
private:
    uint64_t missionIn(uint64_t service,uint64_t entry) const;
    const discovery::Sampler* s_;std::map<uint64_t,Node> cache_;uint64_t unresolved_=0;
};
// The hook: watch-only (the handler runs unchanged; its entry goes into a ring). push is the hook's body, taken from any
// thread; drain gives the entries since the last drain (game thread). Not installed unless verify passed; elsewhere install throws.
void push(uint64_t entry);
std::vector<uint64_t> drain();
uint64_t lost();
void install(discovery::Sampler&);
void uninstall();
bool installed();
}
