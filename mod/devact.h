#pragma once
// Lab dev actions (`devact ...`, the reloadable feature module, lab builds only): the game's own faint, Game Over and boots'
// life, and a ground goto and a place by structure that watch Sam land. They make downed-player, death and stuck-player cases
// testable without playing for them. Addresses, signatures and the landing rules: game_offsets.md, "Stranded Together
// addresses (H8)"; the rules are re-made from Stranded Together (TrollTaylor/stranded-together@937adbe: native/mod/dev_tools.cpp,
// dev_rules.hpp, rescue_rules.hpp), build 13300582. Every function called and every global loaded is pinned by bytes first
// (codepins). The decisions are here without a game (devact_test.cpp); modfeat.cpp reads the game and makes the calls.
//
//   devact state                      one DEVACT state line: the gate, Sam, boots, the flow manager, the last runs
//   devact faint [X Y [Z]]            the game's Faint request: the Faint flow runs (fade, Sam moved to the wake point, fade in);
//                                     the wake point is X Y [Z] or the game's own; once per 30 s; the loading screen's Accept is
//                                     pressed by `areachange accept` (the kit does it)
//   devact gameover [REASON]          the game's GameOver request (reason 1..255, default 13); once per 20 s; the Game Over screen
//                                     takes input about 90 s later
//   devact boots PERCENT              the worn boots' life set to PERCENT (0..100) of their maximum; `devact boots log` prints it
//   devact goto X Y [Z]               Sam placed at X Y (Z 0 or none: the game's ground snap) and watched: settled, placed again
//                                     when he fell through ground that was not streamed in, failed after 25 s, then a 10 s fall
//                                     watch that puts him back at his start
//   devact place ID                   Sam placed beside the structure with that construction point id, outside its collision box
//                                     (the front-access stand point, else a ring), the next point when he lands inside
//   devact stop                       forget a running goto or place (nothing is undone)
#include "areachange.h"
#include "codepins.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace mod::devact {
// Globals (RVAs) and the player's fields.
constexpr uint64_t FlowMgrSlot=0x7c0d6c0,PlayerSystemSlot=game::DSPlayerSystem::Slot,CpMgrSlot=game::DSConstructionPointManager::Slot;
constexpr uint64_t EntityFlags=game::Entity::Flags,Asleep=0x100,PlayerLife=game::DSPlayerEntity::LifeComponent;
// The worn boots in the life component ("status"): the item +0x368, the life +0x33C, the maximum +0x334, the spare +0x330.
constexpr uint64_t BootsComponent=0x320,BootsItem=0x368,BootsLife=0x33c,BootsMax=0x334,BootsSpare=0x330;
// The functions: the flow manager's Faint request (flow, WorldTransform* at, WorldTransform* wake), the player system's wake point
// (system, WorldTransform* out, u8 1) -> found, the script command GameOver (u8 type, u8 reason, mission, u8, u8), the boots'
// body SetShoesLifeByRate (status, float rate, 0).
constexpr uint64_t FaintReq=0x341f3d0,ShoesRateCall=0x27418eb,ShoesSetter=0x2741720,FaintSpot=0x269b150,GameOverCmd=0x33c9a60,GameOverReq=0x341f840,ShoesExport=0x26e7460,ShoesByRate=0x2741860;
// Sam's own faint state calls the wake point and the request: where (RVAs), to prove the globals and callees.
constexpr uint64_t FaintStatePlayer=0x28566b9,FaintStateSpot=0x28566c8,FaintStateFlow=0x285672d,FaintStateReq=0x285673b;
// A construction point (the manager's live list: i32 count, pointers): id +0x30, type +0x34, transform +0x468 (position, then 3x3
// rows right, forward, up), config +0x90: collision box min +0x50, max +0x60, the terminal's front access offset +0x2D0.
constexpr uint64_t CpId=0x30,CpType=0x34,CpXf=0x468,CpConfig=0x90,CfgBoxMin=0x50,CfgBoxMax=0x60,CfgFront=0x2d0;
constexpr uint64_t CpRot=0x18;   // the rotation matrix follows the 24-byte position inside the transform
constexpr uint64_t GameOverFlowLoad=0x2e,GameOverCall=0x35;   // in the GameOver command: the flow manager global load and the request call
constexpr int MaxCps=8192;

// Timings (ms) and limits.
constexpr uint64_t FaintGapMs=30000,GameOverGapMs=20000;
constexpr double GotoNearM=25.0,GotoHighM=5.0,GotoFallM=5.0,GotoStillM=0.3,GotoSnapSlackM=30.0;
constexpr double GotoStillMs=1500,GotoRetryMs=1000,GotoTimeoutMs=25000;
constexpr int GotoMaxPlacements=4;
constexpr double FallSpeedMps=6.0,FallGapMs=250.0,FallJumpM=50.0,WatchMs=10000,WatchFallMs=1000,WatchDropM=8.0;
constexpr double StandMinM=0.8,StandMaxM=12.0,StandDzM=4.0,ClearM=1.2,BodyUpM=0.9,BoxShrinkM=0.1;
constexpr int MaxLandings=7;

struct Xf { double pos[3]={};float rot[9]={};float pad=0; };   // a WorldTransform as the game copies it (0x3c bytes, padded)

struct Command {
    enum Kind{State,Faint,GameOver,Boots,BootsLog,Goto,Place,Stop} kind=State;
    double v[3]={};int n=0;       // the numbers given
    int id=-1;                    // place
};
// `devact state|faint [X Y [Z]]|gameover [REASON]|boots PERCENT|boots log|goto X Y [Z]|place ID|stop`.
std::optional<Command> parse(const std::string& line);

// ---- pure rules ---------------------------------------------------------------------------------------------------------
// The boots' rate from a percent: 0..100 -> 0..1; nothing for anything else (NaN included).
std::optional<float> bootsRate(double percent);
// The game's reason: 1..255 as given, else 13.
int gameOverReason(const Command&);
// A goto target: finite, inside the map, z 0 meaning the ground.
bool gotoTargetOk(double x,double y,double z);

struct GotoTrack {
    double x=0,y=0,z=0,t0=0,stillSince=-1,ref[3]={},lastPlace=0;int placements=1;bool snap=false;
};
enum class GotoStep:uint8_t{Wait,Settled,PlaceAgain,Timeout};
bool gotoFell(const GotoTrack&,const double (&pos)[3]);
GotoStep gotoAdvance(GotoTrack&,bool playable,const double (&pos)[3],double nowMs);
// A fall from z samples: how long it has lasted (ms; 0 not falling). A step of more than FallJumpM is a teleport and restarts it.
struct FallTrack { bool have=false;double z=0,ms=0,since=-1,z0=0,lastDesc=-1; };
double fallStep(FallTrack&,double z,double nowMs);
double fallDrop(const FallTrack&);
enum class Watch:uint8_t{Watching,Falling,Done};
Watch watchStep(double settledMs,double fallMs,double dropM,double nowMs);

// The landing plan around a structure: the stand point (when ok) then four ring points (+forward, -forward, +right, -right at
// `radius`) at the structure's height, then +forward at twice the radius on the topmost ground (snap).
struct Landing { double pos[3]={};const char* rule="";bool snap=false; };
struct LandPlan { int n=0;Landing c[MaxLandings]; };
void frontAccess(const double (&p)[3],const float (&r)[9],const float (&o)[3],double (&out)[3]);
bool standPointOk(const double (&place)[3],const double (&s)[3]);
bool boxUsable(const float (&mn)[3],const float (&mx)[3]);
double ringRadius(int type,bool boxOk,const float (&mn)[3],const float (&mx)[3]);
LandPlan planLanding(const double (&centre)[3],const float (&r)[9],bool standOk,const double (&stand)[3],double radius);
bool insideBox(const double (&sam)[3],const double (&p)[3],const float (&r)[9],const float (&mn)[3],const float (&mx)[3],double (&local)[3]);
enum class LandStep:uint8_t{Stay,Next,GiveUp};
LandStep landAfterSettle(bool inside,int next,int n);
LandStep landAfterFall(int placements,bool timedOut,int next,int n);

// ---- the game -----------------------------------------------------------------------------------------------------------
// The module's world: the resident's gate (lab, game thread, settled) and the porter's entity and place.
struct World { bool lab=false,thread=false,settled=false,porterKnown=false;uint64_t porter=0;double at[3]={}; };
struct Boots { bool read=false,worn=false;float life=0,max=0,spare=0; };
struct Snapshot {
    World world;
    bool gsRead=false;uint64_t gs=0;
    bool flowThere=false,systemThere=false;uint64_t flow=0,system=0,status=0;
    bool flagsRead=false;uint64_t flags=0;
    bool xfRead=false;Xf xf;
    Boots boots;
};
Snapshot read(const discovery::Sampler&,const World&);
Boots readBoots(const discovery::Sampler&,uint64_t status);
// "" when a dev action may run now, else why not: the lab gate, a porter, awake, no load, cutscene or movie, a settled world.
std::string refusal(const Snapshot&);
std::string stateLine(const Snapshot&,const std::string& extra);

// The structure's numbers read from the manager's live list.
struct Structure { bool found=false;uint64_t object=0;int id=-1,type=0;double pos[3]={};float rot[9]={};bool cfg=false;float front[3]={},mn[3]={},mx[3]={}; };
Structure findStructure(const discovery::Sampler&,int id);

struct Api {
    std::function<int(uint64_t system,Xf* out)> faintSpot;                    // 1 found, 0 none, -1 failed
    std::function<bool(uint64_t flow,const Xf& at,const Xf& wake)> faintReq;
    std::function<bool(int reason)> gameOver;
    std::function<bool(uint64_t status,float rate)> shoes;
    std::function<bool(const std::string& file,const std::string& line)> post;   // the resident's command files (puppet.ride place/goto)
};
// The functions an action calls, pinned together: boots (the export and the body), game over, faint (the request, its flow record,
// the wake point, Sam's faint state's calls) and structure (the front access, the live list, the collision box).
enum class Group{Boots,GameOver,Faint,Structure};
const char* groupName(Group);
// "" when every function of the group and every global named in the game's code has this build's bytes, else why not.
std::string pins(const discovery::Sampler&,Group);
// The group's pin table (names, RVAs, bytes; -1 is any byte), for the tests to lay a fake code section down.
const codepins::Table& pinTable(Group);

class Driver {
public:
    using Log=std::function<void(const std::string&)>;
    // The answer lines go to `log`. Returns 1 handled, -1 handled and refused or failed.
    int command(const Command&,const discovery::Sampler&,const World&,const Api&,uint64_t nowMs,const Log&);
    // Every game-thread tick: a running goto or place is advanced.
    void tick(const discovery::Sampler&,const World&,const Api&,uint64_t nowMs,const Log&);
    bool running() const {return goto_||place_;}
    unsigned faints=0,gameOvers=0,bootsSet=0,gotos=0,places=0,refusals=0;
private:
    uint32_t pinned_=0,off_=0;   // Group bits proven / switched off for this run (a call faulted)
    bool goto_=false,place_=false,watching_=false;
    uint64_t lastFaint_=0,lastGameOver_=0;bool anyFaint_=false,anyGameOver_=false;
    GotoTrack track_;FallTrack fall_;double settledMs_=0,start_[3]={};
    Structure cp_;LandPlan plan_;int next_=0;     // place: the structure, the plan, the index after the candidate placed now
    bool post(const Api&,double x,double y,double z,double heading,bool exact);
    void startCandidate(const Api&,double x,double y,double z,bool snap,uint64_t nowMs,const Log&);
    void startNext(const Api&,uint64_t nowMs,const Log&);
    void giveUp(const Api&,const std::string& why,const Log&);
    void finish(const std::string& how,const Log&);
    bool pinned(const discovery::Sampler&,Group,const Log&,const char* verb);
    bool gate(const Snapshot&,const Log&,const char* verb);
};
}
