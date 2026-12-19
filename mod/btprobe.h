#pragma once
// A lab instrument for the BTs (gazers, catchers, the hunters' crowd) beside the MULE tools: what one copy can read of
// them, and a few writes to find out who fights them (research/bt-multi-sam.md; nothing here is a feature and nothing
// is called unless a lab command asks). Build 13300582; every address an RVA. Each claim is tagged [dis] (read in the
// executable), [rec] (an existing record) or [inf]; `unknown` is written where nothing is known.
//
// Lab (puppet_probe and the lab's command files, stamped; refused in a release build). ID is a row number of the last
// `list`, or a 0x address of an actor or entity of a BT near the porter; every write re-reads the chain first.
//   btprobe list STAMP               every BT within NearM of the porter, one `BTPROBE row=bt ...` line each (kind, actor,
//                                    id, locator uuid, entity, the actor's and the entity's place, the fields below,
//                                    components, animation manager, AI and its sleep byte, skeleton, pose handlers).
//   btprobe watch ID SECONDS STAMP   a `BTPROBE row=watch` line per 100 ms: place, heading, phase, suspicion, AI sleep
//                                    byte, target fields, the joint pose hash and the porter's distance.
//   btprobe sleep ID STAMP / wake ID STAMP   what MsgSleepAIIndividual's handler calls on the BT's AI (0x2551cb0 / 0x2560d90),
//                                    only for a DSAIIndividualComponent whose two AI pointers agree and whose AI is a DSAIIndividual.
//   btprobe pause ID on|off [actor] STAMP   (gazers only) the strongest suppression read statically, see "Pause".
//   btprobe place ID X Y Z [YAW_DEG] STAMP   the entity (0x22dff80) and the actor (0x22f8aa0) placed once; undone by off.
//   btprobe hold ID STAMP            placed again every frame where it was: the line says who moved it between two frames.
//   btprobe pose ID on|off [bend J] STAMP   posehook attached on the BT's entity; the callback counts calls and, with
//                                    `bend J`, turns joint J by BendDeg about its local x: does the pose write reach the model?
//   btprobe copy SRC DST STAMP       DST paused and asleep, placed every frame at SRC's place + CopyOffsetM east with SRC's
//                                    basis, SRC's joints (all but the root) written onto DST's pose each frame (the MULE
//                                    animcopy's analogue); the pose difference and the place drift once a second.
//   btprobe off STAMP                every write undone (the places put back, the sleeps woken, the pause lifted, the pose
//                                    hooks detached); the same happens when the world changes (the objects are then only forgotten).
//
// What `list` reads, and from what:
//   Gazer actor (vtable 0x3da5768) [dis 0x2995210, 0x29956a8..]: +0x20 live byte (the unit's), +0x24 LOD (0 realized body,
//   2 hunting is a historical name), +0x28 place (3 doubles), +0x40 basis (9 floats), +0x68 the entity's weak link (the
//   entity is the pointer less 0x20), +0x88 bit 1 the base class's "suspended" test (GameActor virtual 12, 0x22f7d40, the
//   first thing the actor update does: set, it returns), +0xe8 the live state block, +0x180 life, +0x1a8 the detection
//   feedback phase byte with its timer +0x1ac, +0x1b0 the id of the NPC detected, +0x1b4 flags (bit 20 dynamic), +0x204 the
//   distance to THIS game's Sam, +0x208 state+0x120 (the accumulator copy) and +0x214 state+0x12c (a phase byte).
//   The actor update copies the entity's place into the actor every frame (0x2995210: actor virtual 2 called with
//   entity+0xc8): a place written to the actor alone is overwritten by the entity's; place both.
//   The knowledge component K = the entity's DSGazerNoPerceptionKnowledgeComponent (vtable 0x3da6648, update slot 5 =
//   0x29a84c0; OnMsgUpdateAIFact 0x29e7cb0 reads K as `this`): +0x2c the detection rate (suspicion, 0 to 1),
//   +0x34 the byte set when the Sam is the source, +0x40 the state pointer (actor+0xe8: checked, `kstate=actor` says
//   it), +0x48 the owner entity (the component base's), +0x50 the detection parameter, +0x68 the touch history.
//   Catcher (manager image+0x7bee060, record +0 weak entity, +0x20 id, +0x28 type): the base component (vtable 0x3daf340)
//   +0x138 full life, +0x13c life, +0x140 shown life, +0x200 the target position it last cached (3 doubles: whose Sam).
//   Hands: the crowd entity (hunter manager image+0x7becbd0, +0x140 its weak link): the crowd component's +0x108 state byte
//   and +0x90 centre (3 doubles). They have no actor here.
//   Anything else a line prints is a raw word with no meaning claimed.
//
// Pause. A paused gazer is held by two independent levers, each pinned by bytes and slots and each undone by `off`:
//   knowledge: the update of its K (slot 5 of the vtable 0x3da6648, 0x29a84c0, void f(K, float dt, ptr)) is skipped for the
//   K of a paused gazer by a wrap of that slot; every other K runs the original. Skipping a whole call of a function that
//   returns nothing leaves K as it was: the accumulator K+0x2c neither grows nor decays, no last-known fact is published
//   and no PlayerNoise or Breath notice is taken; the AI and the action handler (0x29c49d0) are not touched.
//   actor (`pause ID on actor`): bit 1 of actor+0x88 set with one atomic or. The gazer actor update 0x2995210 calls
//   virtual 12 first and returns when it is true (0x22f7d40: eax = [rcx+0x88] >> 1 & 1). Skipped with it: the life and LOD
//   updates, the entity-to-actor place copy, the distance and the detection phase of the actor. Unknown: whatever else
//   reads this bit (the same function is virtual 12 of 748 classes' tables); that is why it is a separate, named lever.
// Neither is justified for a catcher or the hands (no statically read early-out): refused.
//
// Pure: parse, enumerate, read, the pins, the Probe state machine on injected calls, the pose table. Windows only: native.
#include "bossapi.h"
#include "codepins.h"
#include "bt_layout.h"
#include "discovery.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <utility>
#include <string>
#include <vector>
namespace mod::btprobe {
using Vec3=std::array<double,3>;
constexpr double NearM=80,CopyOffsetM=6,BendDeg=60,MoveEpsM=0.05,PlaceMaxM=100000;
constexpr uint32_t WatchEveryMs=100,StatusEveryMs=1000,AttachEveryMs=500,WatchMaxS=600;
// The BT classes, vtables and slots (image offsets).
constexpr uint64_t KnowledgeVtable=0x3da6648;
constexpr uint64_t SlotActorPlace=0x10,SlotActorSuspended=0x60,SlotActorUpdate=0xe0,SlotKnowledgeUpdate=0x28;
constexpr uint64_t FnActorPlace=0x22f8aa0,FnSuspended=0x22f7d40,FnActorUpdate=game::DSGazerGameActor::UpdateRva,FnKnowledgeUpdate=0x29a84c0,FnEntityPlace=0x22dff80;
// Offsets.
constexpr uint64_t ActorBasis=0x40,ActorSuspend=0x88,ActorState=0xe8,ActorLife=0x180,
    ActorPhase=0x1a8,ActorPhaseTimer=0x1ac,ActorNpc=0x1b0,ActorFlags=0x1b4,ActorDistance=0x204,ActorState120=0x208,ActorState12c=0x214;
constexpr uint32_t SuspendBit=2;
constexpr uint64_t KRate=0x2c,KSource=0x34,KState=0x40,KOwner=0x48,KParam=0x50,KHistory=0x68,KRawBytes=0x70;
constexpr uint64_t CrowdState=0x108,CrowdCentre=0x90;
constexpr uint32_t MaxRecords=4096,MaxJoints=512;

enum class Kind:uint8_t {Gazer,Catcher,Hands};
const char* kindName(Kind);
struct Ref {
    Kind kind=Kind::Gazer;uint64_t actor=0,entity=0;uint32_t id=0;uint8_t type=0xff;std::array<uint8_t,16> uuid{};bool hasUuid=false;
};
// The catcher actor of a fight id and type (0: unknown); the caller's, since the actor units live elsewhere.
using CatcherActor=std::function<uint64_t(uint32_t id,uint8_t type)>;
// Every BT the game has now (gazers with a locator, the running fight's catchers, the attached hunter crowd).
std::vector<Ref> enumerate(const discovery::Sampler&,mod::ImageBase base,const CatcherActor&);
// The place of the BT (the actor's, else the entity's); nullopt when neither reads.
std::optional<Vec3> placeOf(const discovery::Sampler&,const Ref&);

// ---- One BT, read ----
struct Comp {uint64_t address=0,vtable=0;std::string name;};
struct Anim {
    uint64_t manager=0;std::string name;uint32_t records=0,bools=0,floats=0,zeros=0,other=0,layout=0;std::vector<std::string> first;   // kinds are guessed from the raw values
};
struct Ai {
    std::optional<uint64_t> component,ai,aiAgain;std::optional<uint8_t> sleep;bool classOk=false,agree=false,owner=false;std::string why;   // why: what stops a sleep
    std::optional<int32_t> alert,wanted;std::optional<uint64_t> target;
};
struct Skeleton {uint32_t joints=0;uint64_t at=0;};
struct Bt {
    Ref ref;
    std::optional<double> distance;std::optional<Vec3> actorPlace,entityPlace;std::optional<double> yaw;
    std::optional<uint8_t> live,phase,state12c,suspended,crowdState;std::optional<uint32_t> lod,flags,npc;
    std::optional<float> life,timer,dist,state120,rate,full,shown;std::optional<uint8_t> source;
    std::optional<uint64_t> k,kState,kParam,kHistory;bool kValid=false,kStateIsActor=false;std::vector<uint8_t> kRaw;
    std::optional<Vec3> target,centre;
    std::optional<uint64_t> baseComponent;
    std::optional<std::vector<Comp>> components;
    std::optional<Anim> anim;Ai ai;std::optional<Skeleton> skeleton;std::optional<uint32_t> poseHash;
    std::optional<uint32_t> handlers;std::vector<std::string> handlerClasses;
};
Bt read(const discovery::Sampler&,mod::ImageBase base,const Ref&,const Vec3& porter,bool porterKnown);
// The yaw of a row-major 3x3 basis: atan2(m[3],m[0]) in degrees. A rotation about the up axis by YAW is basisOf(yaw).
double yawOf(const float* m);
std::array<float,9> basisOf(double yawDeg);
// The model's skeleton: entity+0xb8 -> model, record k = model+0x250 (0 or 1), skeleton model+0x190+0x70k (count +0x20),
// the local joints model+0x1a0+0x70k (0x30 bytes each, a quaternion first) [rec: game_offsets.md "final pose destination"].
std::optional<Skeleton> skeletonOf(const discovery::Sampler&,uint64_t entity);
// A hash of the rotations rounded to 1/128: equal while a pose does not move.
uint32_t poseHash(const std::vector<float>& joints12);
// The mean and the largest angle (degrees) between two entities' joint rotations; nullopt when either does not read or the
// counts differ (the same read as Runtime::poseDiff).
std::optional<std::pair<double,double>> poseDiff(const discovery::Sampler&,uint64_t e1,uint64_t e2);
std::string listLine(unsigned row,const Bt&,mod::ImageBase base);
std::string watchLine(const Bt&,mod::ImageBase base,uint32_t ms,const std::optional<uint32_t>& hash);

// ---- The pins ----
// "" when the pause levers read as the pinned build: the knowledge slot and its prologue, the actor update slot and prologue,
// the suspended-test slot and its bytes.
const codepins::Table& pauseTable();   // the knowledge update, actor update and suspended test, with the Xbox build's own bytes
const codepins::Table& placeTable();   // the actor and entity transform setters, likewise
std::string pauseCheck(const discovery::Sampler&,mod::ImageBase base);
// "" when both placement calls read as pinned (0x22dff80's head, the shared actor setter's bytes and the actor's slot 2).
std::string placeCheck(const discovery::Sampler&,mod::ImageBase base,uint64_t actor);
// The DSAIIndividualComponent's AI of a BT entity, read as `btprobe sleep` reads it: `why` is empty when the sleep and wake
// calls (mule_goal.h nativeAware) may be made on it, and `sleep` is its state byte (0 running).
Ai aiOfEntity(const discovery::Sampler&,mod::ImageBase base,uint64_t entity);

// ---- Lines ----
enum class Verb:uint8_t {List,Watch,Sleep,Wake,Pause,Place,Hold,Pose,Copy,Off};
struct Command {
    Verb verb=Verb::List;std::string id,id2;uint32_t seconds=0;Vec3 at{};std::optional<double> yaw;bool on=false,actor=false;int bend=-1;
};
std::optional<Command> parse(const std::string& line,const std::string& stamp);
struct Gate {bool lab=false,release=false;};
const char* refusal(const Gate&);   // "" or why not

// ---- The pose table (the animation workers read it without locks; one writer, the game thread) ----
constexpr size_t PoseSlots=4;
struct PoseSpec {uint64_t entity=0;int bend=-1;float deg=float(BendDeg);bool copy=false;};
struct PoseCounts {uint64_t calls=0,bent=0,copied=0,skipped=0;};
void poseWatch(const std::vector<PoseSpec>&);                       // replaces the table
void poseCopyPublish(uint64_t entity,const uint8_t* joints,uint32_t count);   // the joints to write (0x30 bytes each)
PoseCounts poseCounts(uint64_t entity);
// What the last bend wrote to its joint (xyzw), for the read-back.
std::optional<std::array<float,4>> poseLastBend(uint64_t entity);
// The wrap's callback (posehook::Callback shape): on the animation workers.
void applyPose(uint64_t entity,void* joints,uint32_t room);
// q turned by `deg` about its own x axis: q * (sin(deg/2),0,0,cos(deg/2)).
std::array<float,4> bend(const std::array<float,4>& q,double deg);

// ---- The wraps of a paused gazer (Windows; the sets are read by the game's workers) ----
class SkipSet {
public:
    static constexpr size_t Size=16;
    void set(const std::vector<uint64_t>&);   // the game thread
    bool has(uint64_t) const;                 // any thread
    size_t used() const;
private:
    std::array<std::atomic<uint64_t>,Size> a_{};
};
SkipSet& knowledgeSkips();
uint64_t knowledgeSkipped();
std::string installPause(mod::ImageBase base);   // "" or why (pins first); idempotent
std::string uninstallPause(mod::ImageBase base); // the slot back to the game's function (game thread; the caller then waits for wrapguard::drained); "" or why

// ---- What the probe calls (the game's own functions on Windows; fakes in the test) ----
struct Native {
    std::function<void(uint64_t entity,const bossapi::Transform*)> setEntity;
    std::function<void(uint64_t actor,const bossapi::Transform*)> setActor;
    std::function<void(uint64_t ai)> sleep,wake;
    std::function<size_t(uint64_t entity,std::string& why)> poseAttach;
    std::function<void(uint64_t entity,bool alive)> poseDetach;
    std::function<std::string()> pauseInstall;
    std::function<void(const std::vector<uint64_t>& knowledge)> pauseSet;
    std::function<bool(uint64_t at,uint32_t mask,bool on)> bit;   // one atomic or / and-not on a u32
    CatcherActor catcherActor;
    std::string unavailable;                                       // why the sleep and wake calls are missing
};
Native native(discovery::Sampler&);   // throws off Windows

struct Frame {const discovery::Sampler* s=nullptr;mod::ImageBase base={};uint64_t world=0,nowMs=0;Vec3 porter{};bool porterKnown=false;bool inWorld=true;};
class Probe {
public:
    void bind(Native n){n_=std::move(n);}
    // One lab line; the answer lines. The gate is checked first.
    std::vector<std::string> run(const Command&,const Gate&,const Frame&);
    // Each game frame on the game thread: the watch, the holds, the copy, the status lines; a changed world undoes everything.
    std::vector<std::string> frame(const Frame&);
    std::vector<std::string> off(const Frame&,const char* why,bool alive=true);
    bool active() const;
private:
    struct Placed {Ref ref;bossapi::Transform actorT{},entityT{};bool actorOk=false,entityOk=false;};
    struct Slept {Ref ref;uint64_t ai=0;uint8_t before=0;};
    struct Paused {Ref ref;uint64_t k=0;bool actorBit=false;};
    struct Held {Ref ref;bossapi::Transform want{};uint64_t moves=0,frames=0,actorMoves=0,entityMoves=0;double maxDev=0;};
    struct PoseOn {Ref ref;int bend=-1;uint64_t lastAttach=0;size_t wrapped=0;std::string why;};
    struct Copy {bool on=false;Ref src,dst;uint32_t joints=0;uint64_t frames=0,fails=0;double maxDrift=0;Vec3 last{};std::vector<uint8_t> buf;};
    struct Watch {bool on=false;Ref ref;uint64_t start=0,until=0,next=0;};
    Native n_;std::vector<Ref> list_;uint64_t world_=0;
    std::vector<Placed> placed_;std::vector<Slept> slept_;std::vector<Paused> paused_;std::vector<Held> held_;std::vector<PoseOn> pose_;Copy copy_;Watch watch_;
    std::map<uint64_t,uint32_t> hash_;uint64_t statusAt_=0;
    std::optional<Ref> resolve(const std::string& id,const Frame&,std::string& why);
    std::string validate(const Ref&,const Frame&,bool needActor);
    std::string sleepOf(const Ref&,const Frame&,uint64_t& ai,uint8_t& state);
    std::string doPause(const Ref&,bool on,bool actor,const Frame&);
    std::string doPlace(const Ref&,const bossapi::Transform&,const Frame&,bool remember);
    void publishPauses();
    void undoPause(const Paused&,bool alive);
    std::string startPose(const Ref&,int bend,const Frame&);
    void stopPose(const Ref&,bool alive);
};
// The entity's animation manager (a component whose class names AnimationManager, owned by the entity): its address and
// record count. Used outside the lab too (enemyattack.h).
std::optional<std::pair<uint64_t,uint32_t>> animationManagerOf(const discovery::Sampler&,mod::ImageBase base,uint64_t entity);
}
