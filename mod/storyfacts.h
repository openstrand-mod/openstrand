#pragma once
// The story fact mirror (docs/reference/features/story-facts.md): the game's own story facts kept in step across the players,
// through the server's story fact set (world/storyfacts.h). A game reads the facts of the allow-list it can reach (the bool and
// integer facts a story scene's conditions read, the order and mission state, the done flags of earlier cutscenes, the story
// progression integer: data/story/mirror-facts.txt), says the ones that changed in its own world, and applies the differences
// the server holds with the game's own setters. The list, the four classes and the rules for a set come from Stranded Together
// (TrollTaylor/stranded-together@937adbe, native/mod/cut_mirror_rules.hpp "stage 4" and cut_mirror.cpp, tools/testenv/mirror-facts.txt),
// re-made for many players with the server holding the set (CREDITS.md). It complements the group's save checkpoint
// (docs/design/group-story-state.md, story.h): the checkpoint brings a joining game to the group's story, these facts keep the
// running games in step; nothing here loads or writes a save.
//
// Classes (the list's): C a scene condition (both ways), P order or mission state, F an earlier demo's done flag, G an integer
// gate. P, F and G only rise. Play facts (the facts a cutscene's play starts from) are not on the list and are never mirrored:
// cutfollow.h starts the same cutscene, and its own facts follow.
//
// Three parts. The list and the wire (pure). The rules (pure): `decide` says what to do with one fact whose local and server
// values differ, `Mirror` is the per-game state of all of them: it finds the changes this game made (and not the ones it applied
// itself), says them, and says what to set. The game side (Windows, after verify): the fact calls and the resolver that finds
// the fact objects of the allow-list in the loaded sequence networks.
#include "codepins.h"
#include "cutfollow.h"
#include "discovery.h"
#include "groupevents.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace mod::storyfacts {

// ---- The list ---------------------------------------------------------------------------------------------------------
enum Cls:int {C=0,P=1,F=2,G=3};
struct Info {
    int idx=-1;const char* name="";bool isInt=false;int cls=C;bool rising=false;int64_t id=0;
    bool success=false;int mission=-1;     // an order's "success" fact (_success, _cleared, mission_success, porter_rescued) and the mission its name carries
    std::array<uint8_t,16> guid{};
};
int count();
const Info& info(int idx);                 // idx 0..count()-1
int indexOfId(int64_t id);                 // the wire id (world/storyfacts.h): -1 not on the list
int indexOfGuid(const uint8_t* guid16);    // -1 not on the list
bool successName(const char* name);        // C15 of the partner: a mission's success-class fact
int missionOfName(const char* name);       // ldfp_00130_success -> 130; ldf_ / ldfn_ / ldfp_ then five digits and `_`; -1 none

// ---- The wire ---------------------------------------------------------------------------------------------------------
// Event kind `fact`: key the wire id, value 0/1 (an integer fact: 0..1000000). The server keeps one entry per fact for the group.
groupevents::Event toEvent(int idx,int value);
struct Heard {bool ok=false;int idx=-1;int value=0;bool own=false,leader=false;std::string name;double ageMs=0;};
Heard fromEvent(const groupevents::Event&);

// ---- The rules --------------------------------------------------------------------------------------------------------
constexpr double ResayMs=10000;            // a value said and not yet heard back is said again after this
constexpr double ApplySettleMs=3000;       // a change this soon after this game's own set is the game putting it back: not said
constexpr double RetryMs=3000;             // a set that did not read back is made again after this
constexpr int RetryMax=3;                  // ... at most this many times per value
constexpr int SetsPerTick=8;               // at most this many sets in one step
constexpr int FarBehind=24;                // more rising sets than this at once: this game is far behind the group's story (a fresh save): none is made
struct DecideIn {
    int cls=C;bool rising=false;bool isInt=false;
    int srv=0,loc=0;                        // both known
    bool success=false;int missionHere=-1;  // success: its mission in progress here: 1 yes, 0 no, -1 not known
    bool ownerFollowed=false;               // a row whose own fact (played, finished, force) it is is followed here now, or ended less than a tail ago
    bool readerFollowed=false;              // a followed row's scene reads it here (scene conditions are applied only for those)
    bool ownerRunning=false;                // F rising: its row's network runs here
    bool readerBusy=false;                  // falling: a scene here that reads it is busy
};
enum class Act:uint8_t {None,Set,Refuse,Defer};
struct DecideOut {Act act=Act::None;const char* why="";};
DecideOut decide(const DecideIn&);

// What this game's world has of one fact when read (known false: it is not resolved here).
struct Look {bool known=false;int value=0;};
struct Env {
    bool enabled=true,inWorld=false,areaChanging=false,loading=false;
    bool apply=true;                        // the writes are allowed (verified, switched on): off, the decisions are only counted and logged
    std::function<Look(int idx)> read;
    std::function<bool(int idx)> ownerFollowed,readerFollowed,ownerRunning,readerBusy;
    std::function<int(int mission)> missionHere;
};
struct Say {int idx=-1;int value=0;};
struct Set {int idx=-1;int value=0;int from=0;std::string why;};
struct Step {std::vector<Say> say;std::vector<Set> set;std::vector<std::string> log;};
struct Status {
    int known=0;            // facts the server has told this game
    int resolved=0;         // facts this game can read
    int dirty=0;            // changes this game made that the server has not confirmed
    int pending=0;          // differences waiting (deferred, or held back)
    uint64_t said=0,applied=0,deferred=0,refused=0;
    bool farBehind=false;
};
// The per-game state of every fact on the list.
class Mirror {
public:
    // The server's value of a fact (every read says all of them; the game's own say comes back too).
    void hear(const Heard&,double nowMs);
    // One look at the game. Says what changed here, and what to set (the glue sets it and tells `applied`).
    Step step(const Env&,double nowMs);
    void applied(int idx,bool ok,double nowMs);
    // A new world (a load, an area change that reset the facts): the values read before are not edges of the new one.
    void newWorld();
    Status status() const;
    // The decision log of one fact, for the lab and the status screen: "idx name: srv N loc M: why".
    std::vector<std::string> describe() const;
private:
    struct Slot {
        bool srvKnown=false;int srv=0;bool leader=false;
        bool locKnown=false;int loc=0;
        bool dirty=false;double saidAt=-1e18;int saidValue=-1;
        double appliedAt=-1e18;int appliedTo=-1;int retries=0;
        Act act=Act::None;const char* why="";bool logged=false;
    };
    std::array<Slot,512> s_{};
    uint64_t said_=0,applied_=0,deferred_=0,refused_=0;bool far_=false,farTold_=false;
};

// ---- The game ---------------------------------------------------------------------------------------------------------
// Pinned functions: the bool and integer getters and setters of the FactDatabase. Verified by their bytes; a build that differs
// switches the native part off, with one line in the log. (The bool pair is cutfollow.h's; the integer pair is from
// Stranded Together story_jump.cpp, read in the RE atlas: get(db, ctx, IntegerFact*) -> i32, set(db, ctx, IntegerFact*, i32).)
constexpr uint64_t IntGet=0x1afc710,IntSet=0x1afce50;
const codepins::Table& pins();
std::string verify(const discovery::Sampler&);
struct Api {
    std::function<int(uint64_t fact)> getBool;                 // 0/1, -1 failed
    std::function<bool(uint64_t fact,bool v)> setBool;
    std::function<int64_t(uint64_t fact)> getInt;              // INT64_MIN failed
    std::function<bool(uint64_t fact,int32_t v)> setInt;
};
Api nativeApi(const discovery::Sampler&);   // throws when verify fails or off Windows
// Finds the fact objects of the allow-list in the loaded sequence networks (the BooleanFact nodes of their resources, cutfollow.h's
// registry), checks each before every use (its class vtable and GUID), and reads and sets through the Api. It also reads the
// Global context's FactDatabase value maps directly (read-only): those maps are the runtime's fact lists, and they hold the
// order and other story facts that no loaded sequence network references. Integer facts come from the integer map. A fact the
// maps do not hold (it still reads its resource default in the game) stays "not resolved here": no default offset is guessed.
class Resolver {
public:
    Resolver(cutfollow::Reader& reader,Api api,const discovery::Sampler& s):reader_(&reader),api_(std::move(api)),s_(&s){}
    void refresh();                         // the registry and the maps, at most once a second by the caller
    Look read(int idx);
    bool set(int idx,int value);            // only a network BooleanFact object: the maps are read-only
    int resolved() const;                   // the network facts and the map facts, the union
    // Why this game resolves what it does, read-only (no set and no game write): the loaded networks, resources, nodes and
    // fact objects, the FactDatabase global context's two value maps, the allow-list matches split by type, and
    // `missionContext` (the order table answers `missionHere`). `category` is the first failure class, or "resolved":
    // missing-manager (the network registry is unreadable), missing-list (readable registry but no loaded node list),
    // no-facts (nothing on the list is loaded: open world and the order facts), type-mismatch (the first matches are not
    // BooleanFacts). `detail` names the first match for the log.
    struct Diagnosis {
        bool manager=false;int networks=0,resources=0,nodes=0,factObjects=0;
        int resolved=0;int matched=0,typeMismatches=0;
        int firstMatch=-1;bool firstMatchBoolean=false;
        bool missionContext=false;
        // The direct FactDatabase source: the Global context's bool and int value maps (the runtime's fact lists).
        bool database=false,context=false;   // the database pointer/table and the Global context record were readable
        int boolEntries=0,intEntries=0;      // value-map entries seen
        int mapResolved=0;                   // allow-list facts the two maps hold
        const char* category="";
        std::string detail;
    };
    Diagnosis diagnose(bool missionContext) const;
private:
    struct MapSource {
        bool database=false,context=false,readable=false;
        int boolEntries=0,intEntries=0;
        std::map<int,int> values;            // allow-list index -> value read from the global context's maps
    };
    MapSource readMaps() const;              // one bounded, validated, read-only pass over the two maps
    bool valid(int idx,uint64_t fact) const;
    cutfollow::Reader* reader_;Api api_;const discovery::Sampler* s_;
    std::map<int,uint64_t> fact_;
    MapSource map_;
};
}
