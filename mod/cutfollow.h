#pragma once
// Story cutscenes followed together (docs/reference/features/cutscene-follow.md). When one player's game starts a story
// cutscene, the others' games can start the same one: the leader says a plan through the server (event kind `cutplan`: the
// cutscene's row in the story tables, how it started, the leader's area and place), and a follower starts the same sequence
// network, sets the same play fact, or is moved to the scene first so the network streams in. Most story cutscenes start by a
// mission setting a play fact (a Global BooleanFact its network waits for) with no network Start, so each game polls the play
// facts of the catalogued networks four times a second.
// The addresses, the polling rule, the plan's binding to the cutscene that begins and the follow gate come from Stranded
// Together (TrollTaylor/stranded-together@937adbe, native/mod/cut_follow.cpp, story_jump.cpp, scene_rules.hpp "cut follow"),
// checked against this build and re-made for N players (CREDITS.md). Their frame catch-up is not ported: the seek-all
// 0x1424AE820 is no frame seek.
//
// Four parts. The catalogue helpers say which rows may be followed and name a row on the wire. Watch and Planner are the
// leader's side (pure). Follower is the follower's side (pure: it says what to do, the glue does it and says how it went).
// The Reader and the native Api are the game's side: reads are always safe, the writes (a play fact, a network Start, the
// notify call) run only when every pinned function has this build's bytes (verify).
#include "gamelayout.h"
#include "codepins.h"
#include "cutstate.h"
#include "cutwatch.h"
#include "discovery.h"
#include "groupevents.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::cutfollow {
using Guid=cutstate::Guid;

// ---- The story tables ------------------------------------------------------------------------------------------------
// "" when demo row `row` may be planned and followed, else why not: only a story cutscene of a mission, reviewed (a boss fight's cutscene is followed, the
// private room's is not), with a play fact or a self-starting network, and not a chained one (its previous
// cutscene's network starts it). Radio calls, BB flashbacks, deaths and in-field dialogue are not demo rows of the story
// class, so they never get here; the root classes veto the rest (Planner).
std::string refusal(int row);
inline bool plannable(int row){return refusal(row).empty();}
// The order (mission) of the row, 0 unknown; and whether the row's cutscene runs on into the next one of the same order (the next
// row is `chain`). Such a scene behind an order's hand-in carries the story to its next piece (order 10: cs00_s00300 to Sam's
// death): a game whose own order is still open has no next piece and is left without its controls (live 2026-12-20), so it is
// not started there; the player has these scenes at his own hand-in.
int missionOf(int row);
bool runsOn(int row);
// The row on the wire: a 52-bit hash of its play fact GUID (its network GUID when it has none), never 0. rowOfKey: -1 unknown.
int64_t keyOfRow(int row);
int rowOfKey(int64_t key);
bool hasPlayFact(int row);
const char* rowName(int row);
// The plannable rows whose network has this resource GUID (a network may hold the play facts of several rows).
const std::vector<int>& rowsOfNet(const Guid&);

// ---- The exact local completion fact of one followed scene -----------------------------------------------------------
// cs02_s03300 (catalogue row 60, the Order 16 Port KC arrival) ends into its catcher boss fight while this game's
// cutscene state still says Cutscene+BossBattle (live 2026-12-12, two copies), so the quiet cutscene
// end never arrives and the wide lock after a followed cutscene never opens. Its own persistent demo-finished fact is
// the end evidence: data/story/demo-scenes.txt (row 60) names it; its resource UUID below is the static
// tools/dskit/kit/objectives.py FACTS row built offline from ldf_00130.core (`def01188-...`), read only from the
// game's FactDatabase at run time. Every other row keeps the quiet cutscene path.
constexpr int CompletionRow=60;
constexpr const char* CompletionName="ldfp_00130_demo_finished_Cs02s03300";
constexpr const char* CompletionGuidText="def01188-4317-4648-aef4-4b0d10d6bc07";
// True only for the exact row, and only while the catalogue row there still names cs02_s03300 (else false, so a changed
// catalogue is reported instead of guessed). GUID receives the fact's 16 bytes as the fact maps key them
// (bytes.fromhex of CompletionGuidText). Nothing is read here.
bool completionFact(int row,Guid& guid);
const char* completionFactName(int row);      // CompletionName for the exact row, "" otherwise
const char* completionFactGuidText(int row);  // CompletionGuidText for the exact row, "" otherwise

// ---- The script start of a followed scene ----------------------------------------------------------------------------
// Some story scenes are started by their scene's own script when the leader walks into a trigger, and that script does more
// than set the play fact (the MsgTriggerEntered handlers of cs02_s03300 0x2469aa, cs02_s03600 0x245ce6, cs04_s00200 0x18c226,
// cs04_s00800 0x18657a, cs04_s01300/01550 0x18413a/0x18348e, cs05_s00800 0x17faae, cs08_s00300 0x172e0e, read in build
// 13300582): it raises the scene's trigger-once fact, sets an IntegerFact saying how Sam came (bike, truck, floater, zipline,
// on foot, speedcar: 5 on foot), calls DSMissionLogicMiscCommand PreparationBeforeCutscene (the mission system's flag bit 2
// at +0x8170c), sets the play fact and calls DSNotifyStartInGameSequence (the in-game queue, +0xb0), not DSNotifyStartSequence
// (+0x70). The scene's network branches on the integer as it begins (sqn_sqcs02s03300: six SequenceNetworkConditions, the
// last one's False is None), so with 0 no branch matches and the network stops: the game stays Cutscene+BossBattle after the
// scene (live 2026-12-14, order 16, both followers, with only the play fact set). A follower of such a row does what the
// script does, in its order, with the leader's integer; the rows are bound by name, so a changed catalogue binds nothing.
struct ScriptStart {
    const char* transitionName="";Guid transition{};     // the IntegerFact (bytes.fromhex of its UUID text)
    const char* onceName="";Guid once{};bool hasOnce=false;   // the trigger-once BooleanFact, when the scene has one
};
bool scriptStart(int row,ScriptStart&);                 // false: the row starts as before (the play fact and DSNotifyStartSequence)
int scriptStartRows();                                   // how many plannable rows the catalogue binds (tests)
constexpr int TransitionMax=1000000;                     // a said value above this is refused

// ---- The plan on the wire --------------------------------------------------------------------------------------------
enum class Kind:uint8_t {Idle=1,Fact=2};     // how it started: an idle network's Start, or a play fact
struct Plan {
    int row=-1;Kind kind=Kind::Fact;bool ended=false;     // ended: the leader's cutscene is over (nobody joins it any more)
    int area=-1;std::array<double,3> pos{};               // the leader's area and place (game axes, Z up) when it began
    bool guarded=false;                                   // his private-room guard held when he said it: nobody is moved to it (cutwatch.h)
    int transition=0;                                     // the leader's transition integer of the row (scriptStart), 0 none or not read
    bool handedIn=false;                                  // the leader's game has completed the order this row belongs to, or could not read it (runsOn)
};
// Event kind `cutplan`: key keyOfRow, value 1 idle plan, 2 play fact plan, 3 ended, 4 and 5 as 1 and 2 with the row's order handed in by the leader; data: area, x, y, z. The server sets the party.
// A guarded plan says its area plus cutwatch::GuardAreaOffset (no new field: older games and servers take it as before).
// A plan with a transition integer says it as a fifth number (only when it is above 0, so a plan without one is as before).
groupevents::Event toEvent(const Plan&);
struct Heard {bool ok=false;int64_t party=0;std::string name;Plan plan;double ageMs=0;};
Heard fromEvent(const groupevents::Event&);

// ---- The leader ------------------------------------------------------------------------------------------------------
// One catalogued network instance as one poll saw it: its row, the play fact's value (-1 not read; hasFact false for a
// self-starting network) and whether it runs (started and no longer idle: in its wait loop, or playing).
struct Sight {uint64_t inst=0;int row=-1;bool hasFact=false;int value=-1;bool running=false;};
struct Start {int row=-1;Kind kind=Kind::Fact;double at=0;};
// A start is a play fact that rose from 0 to 1 while its network runs, or a self-starting network that began to run. The first
// sight of an instance is only recorded (a fact already true has played); an instance gone from the registry is forgotten.
class Watch {
public:
    std::vector<Start> feed(const std::vector<Sight>&,double nowMs);
    size_t size() const {return m_.size();}
    void clear(){m_.clear();}
private:
    struct Mem {int value=-1;bool running=false,seen=false;};
    std::map<std::pair<uint64_t,int>,Mem> m_;
};
constexpr double PlanLateMs=2000,CandidateKeepMs=10000,IdleMatchMs=2000,HeartbeatMs=5000;
constexpr size_t CandidatesMax=16,PlansMax=8;
// This game's own cutscene as the cutscene state reader (cutstate.h) holds it, and where Sam stands.
struct Cut {bool on=false;cutstate::Kind kind=cutstate::Kind::None;uint32_t no=0;double since=0;bool rootKnown=false;Guid root{};};
struct Where {bool known=false;int area=-1;std::array<double,3> pos{};bool guarded=false;};   // guarded: this leader is in a private room or just left one (cutwatch.h)
// Which start names the cutscene that began at `beginMs`: the latest play fact start within CandidateKeepMs before it (or
// PlanLateMs after); else the latest idle start within IdleMatchMs before it, when every such start is of the same row (two:
// it cannot be told which). index -1: none, `why` says why.
struct Pick {int index=-1;const char* why="";};
Pick pick(const std::vector<Start>&,double beginMs);
// The leader's plans for the cutscene he is in: one per row per cutscene, decided PlanLateMs after the cutscene began (a start
// that comes later opens one more decision), said at once and every HeartbeatMs while the cutscene lasts, and said ended when it
// is over. A cutscene whose root is another player's own (a death, the private room, BB, Knot Space, a movie) has no plan.
class Planner {
public:
    struct Out {std::vector<Plan> say;std::vector<std::string> log;};
    void note(const Start&);
    Out step(const Cut&,const Where&,double nowMs);
    size_t planned() const {return sent_.size();}
private:
    struct Sent {Plan plan;double said=0;};
    std::vector<Start> cands_;std::vector<Sent> sent_;uint32_t no_=0;bool decided_=false;double decidedAt_=0;
    void decide(double begin,const Cut&,const Where&,double now,Out&);
    void end(Out&);
};

// ---- The follower ----------------------------------------------------------------------------------------------------
// What the follower's game has of a row's network: Absent (not in the registry: its scene is not streamed in here), Waiting (in
// its wait loop with the play fact unset: the fact may be set), Ready (a self-starting network, idle: it may be started),
// Played (the play fact is already set), Running (the network runs and is not waiting), Unknown (the registry could not be read).
enum class Here:uint8_t {Absent,Waiting,Ready,Played,Running,Unknown};
struct Probe {Here here=Here::Unknown;uint64_t inst=0,fact=0;int value=-1;};
enum class Verdict:uint8_t {Wait,Start,Pull,Hold};
struct GateIn {
    bool enabled=true,watched=false,chained=false,inWorld=false,areaChanging=false,localCut=false,otherActive=false,pullAllowed=true,pulled=false;
    // This game's own story boss fight is on or was just won (the game state's BossBattle or AfterBeatBoss): its own story
    // starts the boss's cutscenes (each game ends its own boss: storyboss.h), so a follow would start one twice and leave a
    // sequence open (live 2026-12-15: two followers kept the Cutscene state after the catcher's ending cutscene).
    bool ownBoss=false;
    int played=-1;            // this game has played the row (its play fact is set): 1, no 0, not read -1
    int leaderArea=-1,area=-1;
    double dist=-1;           // Sam to the leader's place (-1 unknown)
    Probe probe;
    // The scene runs on into the next ones (runsOn) and the leader has handed its order in: whether this game has completed that
    // order (1, 0 no, -1 not read). 1 too when the rule does not apply.
    int orderDone=1;
    // How the others' cutscenes are watched (cutwatch.h): the mode, the distance of `near` (0 no limit), whether the row is shorter than
    // the least that moves anyone, and the guard's reason (nullptr none) for a move.
    cutwatch::Mode mode=cutwatch::Mode::Anywhere;double nearM=0;bool shortCut=false;const char* guard=nullptr;
};
// far: the cutscene is held because it is beyond the distance (or in another area) in `near` mode: the player is told.
struct GateOut {Verdict verdict=Verdict::Wait;const char* why="";bool notNear=false;};
constexpr double NearM=40;    // farther from the leader's place than this: moved there first
GateOut gate(const GateIn&);
constexpr double StartWindowMs=3000,StreamWindowMs=15000,PlanMaxMs=30000,FreshMs=15000,RetainMs=60000,RunMaxMs=600000,QuietMs=1500,RestoreMs=1000,RestoreMaxMs=6000;
constexpr double PullGapMs=20000;constexpr unsigned PullsPerMinute=2,PullsPerPlan=2;
// Spacing for pulls: one pull at a time, a gap between pulls, and a spot of the player's own on a ring round the leader's place,
// so the players moved to one cutscene do not stand in one point.
class Pulls {
public:
    bool allow(double nowMs) const;
    void made(double nowMs);
    static std::array<double,3> spot(const std::array<double,3>& at,int64_t party);
    static int slotOf(int64_t party){return int(((party%8)+8)%8);}
private:
    std::vector<double> at_;
};
struct Env {
    bool enabled=true,inWorld=false,areaChanging=false,localCut=false,poseKnown=false,ownBoss=false;   // ownBoss: GateIn::ownBoss
    int area=-1;std::array<double,3> pos{};int64_t me=0;uint64_t worldIdentity=0;
    cutwatch::Settings watch{cutwatch::Mode::Anywhere,0,0};   // the mode, the distance and the shortest cutscene (cutwatch.h)
    cutwatch::GuardIn guard;                                   // this game's own room and passage state; the leader's comes with the plan
    std::function<Probe(int row)> probe;      // what this game has of the row's network (read only)
    std::function<int(int row)> played;       // 1 played here, 0 not, -1 not read
    std::function<int(int mission)> orderDone;   // this game has completed the story order: 1, 0 no, -1 the orders are not read
    // The exact completion fact of the row (completionFact): 1 true, 0 false, -1 not read or no such fact. Read only.
    std::function<int(int row)> finished;
};
struct Act {
    enum Kind {StartFact,StartIdle,Pull,Restore,Note,Tell,Back} kind=Note;   // Tell: text is a line for the player (a friend's cutscene he is not brought to); Back: the follow let go of a cutscene that never began after Sam was moved for it (text: the line for him)
    int row=-1;Probe probe;std::array<double,3> to{},exact{};bool value=false;int transition=0;   // StartFact/StartIdle: the leader's transition integer, set first (0 none)   // Pull: to the spot beside the leader, exact the leader's own point (cutmove.h retries there)
    std::string text;uint64_t worldIdentity=0;
};
// The plans the others said, as records of this game: one per row (several leaders of one row make one record), each with its
// own windows, so a game that cannot take a plan lets it go by itself and no other player's plan waits for it.
class Follower {
public:
    enum State:uint8_t {Waiting,Asked,Running,Done,Held};
    struct Rec {
        int row=-1;State state=Waiting;std::string why;Plan plan;std::set<int64_t> leaders,ended;std::map<int64_t,double> heard;
        double first=0,pulledAt=0,askedAt=0,beganAt=0,quietAt=0,doneAt=0;unsigned pulls=0;
        bool backAsked=false;double lengthS=-2;std::string leaderName;   // the row's length (-2 not looked up, -1 unknown) and the name the leader gave
        bool restore=false;uint64_t fact=0,restoreWorld=0;bool was=false;double restoreAt=0;bool restoreDue=false;
        // The exact completion fact sampled (0, "false") before this game started the follow, and the area the sample
        // was taken in. The true is used only while the same area is active; already true at the start (a saved fact)
        // is completionStale and never ends this follow.
        bool completionStale=false;int completionArea=-1;uint64_t completionWorld=0;
    };
    void hear(const Heard&,double nowMs);
    std::vector<Act> step(const Env&,double nowMs);
    // What the glue made of an act: a start that was refused or faulted lets the record go (`why`); a pull that moved Sam is counted.
    void result(const Act&,bool ok,const std::string& why,double nowMs);
    void watched(int row){seen_.insert(row);}
    void newWorld(){seen_.clear();recs_.clear();}
    const std::map<int,Rec>& records() const {return recs_;}
    size_t watchedCount() const {return seen_.size();}
    bool busy() const;
private:
    std::map<int,Rec> recs_;std::set<int> seen_;Pulls pulls_;
};

// ---- The game ---------------------------------------------------------------------------------------------------------
// Pinned functions (bytes proven against the build): the notify call, the network's Start, the fact database's bool get and set.
const codepins::Table& pins();
std::string verify(const discovery::Sampler&);
constexpr uint64_t NetRegistry=0x7bd3050,FactDatabase=game::FactDatabase::Slot,FactContext=0x48887b0,AreaManager=0x7ae90e8;
// GameModule identity through a cutscene. Title, loading and Game Over yield zero. Unreadable state yields no sample.
std::optional<uint64_t> nativeWorld(const discovery::Sampler&);
constexpr uint64_t NotifyStart=0x33ca200,NetStart=0x24e8520,BoolGet=0x1afcc10,BoolSet=0x1afd260;
constexpr uint64_t PrepareCutscene=0x33c9e10,NotifyStartInGame=0x33ca1b0;   // scriptStart's two calls
constexpr uint64_t BoolNodeVtable=0x3d3fac0,BoolFactVtable=0x3bbaf58;
constexpr uint64_t NetRes=0x50,NetBusyA=0x68,NetBusyB=0xd8,NetBusyC=0xe0,NetStarted=0x1f1,ResGuid=8,ResNodesN=0x28,ResNodes=0x30,NodeFact=0x20,FactGuid=8;
constexpr uint64_t MgrArea=0x48;
constexpr int NetsMax=4096,NodesMax=4096;
struct Api {
    std::function<int(uint64_t fact)> get;             // a BooleanFact's value: 0, 1, -1 when the call failed
    std::function<bool(uint64_t fact,bool value)> set; // the Global bool set
    std::function<bool()> notify;                      // DSNotifyStartSequence(null, 0)
    std::function<bool()> prepare;                     // DSMissionLogicMiscCommand PreparationBeforeCutscene()
    std::function<bool()> notifyInGame;                // DSNotifyStartInGameSequence(null, 0)
    std::function<bool(uint64_t inst)> start;          // the network's Start (idle networks only)
};
// The real calls (Windows, after verify); throws elsewhere or when verify fails.
Api nativeApi(const discovery::Sampler&);
// Reads the registry of sequence networks. read(): a Sight for each instance of a plannable row; probe(): what this game has of
// one row. get is the fact read (Api::get). An unreadable registry gives ok=false, never empty-looking data.
class Reader {
public:
    explicit Reader(const discovery::Sampler& s):s_(&s){}
    struct Sights {bool ok=false;std::vector<Sight> sights;};
    Sights read(const std::function<int(uint64_t)>& get);
    Probe probe(int row,const std::function<int(uint64_t)>& get);
    // Re-resolve a delayed restore in the current world; a gone or replaced fact is never written.
    bool restore(const Act&,const Api&,uint64_t worldIdentity);
    int area() const;                                   // the area manager's area (-1 not read)
    // Every BooleanFact a loaded network's resource holds in a boolean-fact node, by the fact's GUID (read only; the nodes of a
    // resource are read once while it stays loaded). The story fact mirror (storyfacts.h) finds its facts here.
    std::map<Guid,uint64_t> boolFacts();
    // One read-only pass over the loaded resources' boolean-fact nodes for the story fact resolver's diagnosis: the wanted
    // GUIDs (the callback returns its list index, -1 when not wanted), split by whether the node's fact has the BooleanFact
    // vtable, with the counts that say why a pass found nothing. `registry` is false when the network registry (the manager)
    // is unreadable; `networks` is 0 when it is readable and empty. No game call and no write; never cached.
    struct Scan {
        bool registry=false;int networks=0,resources=0,nodes=0,facts=0;
        int first=-1;bool firstBoolean=false;               // the first wanted GUID seen, and whether its fact is a BooleanFact
        std::map<int,uint64_t> booleanFacts;                // list index -> BooleanFact object
        std::map<int,uint64_t> otherFacts;                  // list index -> fact object of another type
    };
    Scan scanFacts(const std::function<int(const uint8_t*)>& wanted) const;
private:
    struct Net {uint64_t inst=0,res=0;Guid guid{};bool running=false,idle=true;};
    bool nets(std::vector<Net>&) const;
    uint64_t factOf(const Net&,int row) const;          // the BooleanFact node of the row's play fact in the net's resource (0 none)
    const discovery::Sampler* s_;
    mutable std::map<std::pair<uint64_t,int>,uint64_t> facts_;
    std::map<uint64_t,std::vector<std::pair<Guid,uint64_t>>> resFacts_;
};
}
