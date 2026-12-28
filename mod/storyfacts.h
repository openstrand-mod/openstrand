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
#include "orders.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::storyfacts {

// ---- The list ---------------------------------------------------------------------------------------------------------
enum Cls:int {C=0,P=1,F=2,G=3};
struct Info {
    int idx=-1;const char* name="";bool isInt=false;int cls=C;bool rising=false;bool persistent=false;int64_t id=0;   // persistent: the game keeps it in the save
    bool success=false;int mission=-1;     // an order's "success" fact (_success, _sucsses, _cleared, mission_success, porter_rescued) and the mission folder number its name carries (NOT an order display number)
    bool multiMission=false;               // true when the name lists more than one mission (e.g. ldfp_00590_530_540_560_cleared): refused for single-order classification
    uint64_t orderId=0;                    // verified exact native DSMissionInfo order-record id (+0x38), or 0 when unverified
    int catalogueOrder=0;                  // unique non-zero display order number from st::storycat for `mission`, or 0 when absent/conflicting
    std::array<uint8_t,16> guid{};
};
int count();
const Info& info(int idx);                 // idx 0..count()-1
int indexOfId(int64_t id);                 // the wire id (world/storyfacts.h): -1 not on the list
int indexOfGuid(const uint8_t* guid16);    // -1 not on the list
// ---- The lab's exact fact setter (acceptance instrumentation, lab builds only) ----------------------------------------
// `puppet.storyview "set NAME VALUE"` sets one fact of the allow-list through the game's own boolean setter and reads
// it back (mod/mod_runtime_storystate.cpp). It refuses a name that is not on the list (a play fact is not, so it can
// never be set this way), a value outside the fact's range, and a fact the resolver cannot set (Resolver::set). The mirror then sees the local change and says it like any other.
struct LabSet {int idx=-1;int value=0;};
bool parseLabSet(const char* args,LabSet& out,std::string& why);
bool successName(const char* name);        // C15 of the partner: a mission's success-class fact (including the game's _sucsses spelling)
int missionOfName(const char* name);       // ldfp_00130_success -> 130 (mission folder number, NOT display order number); ldf_ / ldfn_ / ldfp_ then five digits and `_`; -1 none
bool multiMissionName(const char* name);   // true when extra numeric mission tokens follow the 5-digit folder number (e.g. ldfp_00590_530_540_560_cleared)
int catalogueOrderForMission(int mission); // unique non-zero DisplayNo from st::storycat::kDemos (or exact-name kCuts), 0 when none or conflicting

// ---- Read-only mission context for success-fact classification --------------------------------------------------------
// Known static-order states (+0x2c) and results (+0x2a) from live evidence (mod/game_offsets.md "Orders: the mission system").
constexpr uint16_t OrderStateAvailable=1,OrderStateProgress=4,OrderStateFailed=8,OrderStateSuccess=16,OrderStateNotAvailable=64;
constexpr uint8_t OrderResultNotStarted=1,OrderResultRunningOrFailed=2,OrderResultCompleted=4;
enum class MissionVerdict:uint8_t {
    Unavailable,    // not in world, or the static order table was unreadable/empty
    MultiMission,   // fact covers multiple missions: cannot be classified from one order record
    Unverified,     // exact native order-record id is not verified from checked-in evidence
    Missing,        // verified order-record id is absent from the static order table
    Duplicate,      // more than one record in the static order table carries the order-record id
    Ambiguous,      // non-story detail, dynamic key, resource/display mismatch, or contradictory state/result/instance
    UnknownState,   // state (+0x2c) or result (+0x2a) is outside the known live values
    InProgress,     // verified story order is in progress (state 4, result 2, instance present)
    NotInProgress,  // verified story order is cleanly not in progress (available/not-available/success/failed, matching result, no instance)
};
const char* missionVerdictName(MissionVerdict);
// Only a verified NotInProgress returns 0 for the write gate; InProgress returns 1; every refusal returns -1.
inline int missionHereValue(MissionVerdict v){
    return v==MissionVerdict::NotInProgress?0:(v==MissionVerdict::InProgress?1:-1);
}
// One static order record's read-only metadata (pure data: testable without a game and populated from orders::Table).
struct OrderMeta {
    uint64_t id=0;                 // record +0x38 (native order-record id)
    uint64_t resourceId=0;         // resource +0x38 (must equal id when resourceKnown)
    uint32_t displayNo=0;          // resource +0x40 (DisplayNo shown to the player)
    uint16_t state=0;              // record +0x2c
    uint8_t result=0;              // record +0x2a
    uint8_t detail=0xff;           // resource +0x46 (0 main, 1 sub, 2/3 standard, 8 race, 9 firing range, 0xff unreadable)
    bool hasInstance=false;        // record +0x08 != 0
    bool resourceKnown=false;      // canonical resource pointer with +0x38, +0x40 and +0x46 readable
    int progressFactIdx=-1;        // evidence-only: allow-list index if resource+0x130 is a valid allow-list BooleanFact, else -1
};
struct MissionCheck {
    MissionVerdict verdict=MissionVerdict::Unavailable;
    int matches=0;                 // records in the table with record+0x38 == target orderId
    uint64_t orderId=0;            // verified native order-record id checked (0 when unverified/multi-mission)
    OrderMeta record{};            // set when matches == 1
    std::string detail;
};
struct MissionContext {
    bool tableReadable=false;      // inWorld && orders::Table::ok && count > 0
    int totalRecords=0;            // non-zero-id records in the static order table
    int storyRecords=0;            // story records (detail 0/1) counted when scanned
    int duplicateIds=0;            // distinct non-zero ids appearing more than once in the static order table
    int verifiedFacts=0;           // success facts with a verified exact native order-record id
    int classifiedFacts=0;         // verified success facts classified as InProgress or NotInProgress
    int refusedFacts=0;            // success facts refused (unavailable/multi-mission/unverified/missing/duplicate/ambiguous/unknown-state)
    std::map<int,MissionCheck> byFact;   // allow-list fact idx -> MissionCheck for every success fact
    MissionCheck check(int factIdx) const;
    int missionHere(int factIdx) const {return missionHereValue(check(factIdx).verdict);}
    bool available() const {return tableReadable&&verifiedFacts>0;}
    std::string summary() const;
};
MissionCheck classifyFact(int factIdx,bool tableReadable,const std::vector<OrderMeta>& records);
MissionContext buildMissionContext(bool tableReadable,const std::vector<OrderMeta>& records);
// Fast, bounded, read-only mission context over an existing orders::Table snapshot (reads resource metadata only for verified order IDs).
MissionContext readMissionContext(const discovery::Sampler&,const orders::Table&,bool inWorld);
// Documented read-only evidence capture for puppet.storyview facts 1: scans the bounded static order table and reports
// per-success-fact verdicts, candidate records (by id, catalogue DisplayNo, or validated ProgressFact), and story orders.
// Never writes to memory or the FactDatabase.
std::vector<std::string> captureMissionEvidence(const discovery::Sampler&,const orders::Table&,bool inWorld);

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
// How far this game's own story is, from its order table. A rising fact says that a piece of the story is over. Set in a game that
// still has that piece to play, it makes the game skip it: the cutscenes between two orders, and with them the start of the
// next order (live 2026-12-19: a player who handed in order 10 after a friend had got no cutscenes and no order 20). So a
// rising fact is set only once this game's story is past its order: a later main order is under way or completed here. The
// number in a fact's name is the order's record id, and the main orders' ids rise in story order (live order tables).
// The Director's Cut orders (1010 on) stand apart from that row: their own completion counts.
struct Reach {bool known=false;int furthest=0;std::set<int> completed;};   // furthest: the highest main order under way or completed
Reach reachOf(const std::vector<orders::Order>&);
int storyOf(const char* name);              // the order a fact's name carries (ldfp_00020_progress, ldfp_scn_00600_..., scn_00010_...), -1 none
bool passed(const Reach&,int story);        // false too when the table is unknown or the fact names no order
struct DecideIn {
    int cls=C;bool rising=false;bool isInt=false;
    bool ahead=false;                       // a rising fact of a story piece this game has not passed yet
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
    std::function<bool(int idx)> ahead;      // this game's own story is not past the fact's order (Reach); absent: not asked
    // Preferred read-only mission context callback keyed by allow-list fact index; carries the exact verdict and refusal class.
    std::function<MissionVerdict(int idx)> missionCheck;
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
// A BooleanFact of the mod's own (StandIn), for a fact whose resource no loaded network holds. The setter (0x1afd260) reads the
// fact's GUID, persistent flag and default, and its notify (vtable +0x98, 0x1af96b0) hands the object to the listeners; the
// layout is the constructor's (0x1af89c0, pinned). The game counts references in the low 22 bits of +0x18 and
// destroys the object at 0 (0x19f5e50), so the count starts in the middle of that range: no release can free it.
constexpr uint64_t BoolFactCtor=0x1af89c0,EmptyString=0x4562cb0;
constexpr size_t StandInBytes=0x38,StandInRefsAt=0x18,StandInNameAt=0x20,StandInPersistentAt=0x28;constexpr uint32_t StandInRefMask=0x3fffff,StandInRefs=0x200000;
using StandIn=std::array<uint8_t,StandInBytes>;
StandIn standIn(mod::ImageBase imageBase,const Info&);
// An IntegerFact of the mod's own, for an integer fact no loaded network hands us (cutfollow.h's transition integers). Same
// layout as the BooleanFact one (the constructor 0x1af7c80, pinned, differs only in its vtable and a 4-byte DefaultValue at
// +0x30); the int setter 0x1afce50 reads its GUID, Persistent and DefaultValue and notifies through its vtable +0x98 (0x1af5a00).
// guidStandIn is either kind by its GUID alone (integer: the IntegerFact layout, else the BooleanFact one).
constexpr uint64_t IntFactCtor=0x1af7c80,IntFactVtable=0x3bb97e0;
StandIn intStandIn(mod::ImageBase imageBase,const uint8_t guid16[16],bool persistent);
StandIn guidStandIn(mod::ImageBase imageBase,const uint8_t guid16[16],bool persistent,bool integer);
const codepins::Table& pins();
std::string verify(const discovery::Sampler&);
struct Api {
    std::function<int(uint64_t fact)> getBool;                 // 0/1, -1 failed
    std::function<bool(uint64_t fact,bool v)> setBool;
    std::function<int64_t(uint64_t fact)> getInt;              // INT64_MIN failed
    std::function<bool(uint64_t fact,int32_t v)> setInt;
    std::function<bool(uint64_t contextAt,uint64_t fact,int32_t v)> setIntIn;   // the same in another context
    std::function<uint64_t(const Info&)> standIn;              // the address of this fact's StandIn, kept for the life of the game; 0 none
    std::function<uint64_t(const uint8_t* guid16,bool persistent,bool integer)> guidStandIn;   // a StandIn of either kind for this GUID, kept; 0 none (full)
};
Api nativeApi(const discovery::Sampler&);   // throws when verify fails or off Windows
// Read one BooleanFact's value by its 16-byte resource GUID from the FactDatabase Global context's bool value map: the
// same bounded, read-only lookup the mirror uses, for a fact that is not on the allow-list and need not be held by a
// loaded network (cs02_s03300's demo-finished fact). 1 or 0; a key the readable map does not hold reads `absent`, the
// fact resource's exact DefaultValue from the checked static table, as the game itself does; -1 when the database,
// context or map is unreadable (never a guessed default then).
int readBoolFact(const discovery::Sampler&,const uint8_t guid16[16],int absent);
// The same read for an IntegerFact, from the Global context's integer map: its value, `absent` for a key the map does not
// hold (the game reads the resource's DefaultValue then), nothing when the database, context or map is unreadable.
// `contextAt`: where the image holds the context's GUID; the residents' values (facilitynet.h) are in one of their own.
std::optional<int64_t> readIntFact(const discovery::Sampler&,const uint8_t guid16[16],int64_t absent,uint64_t contextAt=cutfollow::FactContext);
// Finds the fact objects of the allow-list in the loaded sequence networks (the BooleanFact nodes of their resources, cutfollow.h's
// registry), checks each before every use (its class vtable and GUID), and reads and sets through the Api. It also reads the
// Global context's FactDatabase value maps directly (read-only): those maps are the runtime's fact lists, and they hold the
// order and other story facts that no loaded sequence network references. Integer facts come from the integer map. The map holds
// only facts that were ever set: a boolean that only rises and is not in a readable map has not risen here, so it reads 0.
// Any other absent fact stays "not resolved here": its resource default is not known.
class Resolver {
public:
    Resolver(cutfollow::Reader& reader,Api api,const discovery::Sampler& s):reader_(&reader),api_(std::move(api)),s_(&s){}
    void refresh();                         // the registry and the maps, at most once a second by the caller
    Look read(int idx);
    bool set(int idx,int value);            // through the network's own BooleanFact, else a StandIn (only to raise a rising boolean)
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
        std::string missionSummary;
        std::string detail;
    };
    Diagnosis diagnose(bool missionContext) const;
    Diagnosis diagnose(const MissionContext& mission) const;
private:
    struct MapSource {
        bool database=false,context=false,readable=false,bools=false;   // bools: the boolean map itself was read
        int boolEntries=0,intEntries=0;
        std::map<int,int> values;            // allow-list index -> value read from the global context's maps
    };
    MapSource readMaps() const;              // one bounded, validated, read-only pass over the two maps
    void refreshMaps();
    bool valid(int idx,uint64_t fact) const;
    cutfollow::Reader* reader_;Api api_;const discovery::Sampler* s_;
    std::map<int,uint64_t> fact_;
    MapSource map_;
};
}
