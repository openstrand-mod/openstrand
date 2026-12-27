#pragma once
// The body of a player drawn as another character (docs/design/character-choice.md 3.4, stage 3): one body per shown
// player, made from the character table's path and GUID by the game's own spawner (entityspawn.h), checked, put at the
// player's place, and taken away again. It is shown unposed (its own bind pose); posing is stage 4. The Sam body of that
// player stays made and is only hidden while this one is shown (Want::goal in others.h is cleared by the caller: the
// answer is samHidden()), so going back is instant, and any body that fails to load, to validate or to hold still is
// removed and the player is drawn as Sam again. Nothing here ever leaves a player without a body: samHidden() is true
// only while a validated character body is there.
//
// The life of one body:
//   begin   the game is not stopped (pause, load, cutscene, event), has been quiet for QuietMs, the id is not refused
//           (characterrules::Ladder for this world, a refusal until the next world for a body that loaded but cannot be used), and one
//           body is begun per tick and every SpawnGapMs; made SpawnBelowMetres under the player so a half-made body is never
//           seen;
//   poll    until the load is done, at most LoadMs of time the game was running (a pause or load is not counted); the
//           entity is realized when the load is done;
//   check   inspect() the entity: judge() refuses it unless it is a controlled entity with the table's GUID and resource
//           type, no AI or controller, not a Humanoid or player entity, a SkinnedModel with a 77-joint skeleton whose names
//           match Sam's in order; then its collision is turned off and read back (no collision flag, no physics instance);
//   show    placed at the player's place every tick (never posed), visible; hidden when the player is, removed after HideMs;
//   remove  when the player leaves, picks another character or Sam, or the budget drops the body; `end` runs once per body
//           and does what entityspawn::teardownPlan says for its state (a body the game still holds is leaked, never freed);
//   world   a new world forgets every body without a native call.
//
// The load, the realize, the checks and the teardown follow Stranded Together (TrollTaylor/stranded-together@781ee2a,
// native/mod/real_body.cpp BeginByPathGuid, ResolveSpawn, Validate, Teardown, CollisionOff; docs/real-partner-body.md 2.1,
// 3.4), with our spawner. Pure: the Api is the game (a fake in the test), the clock is the caller's. Native code: Windows only.
#include "../common/characters.h"
#include "character_rules.h"
#include "entityspawn.h"
#include "puppet.h"
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace mod::charbody {
// The design's default values (section 3.9), in one place.
constexpr uint64_t LoadMs=20000;            // character_load_ms
constexpr uint64_t HideMs=30000;            // character_hide_s * 1000
constexpr uint64_t QuietMs=5000;            // after an event a body waits (others.h Bodies::QuietTicks)
constexpr uint64_t SpawnGapMs=300;          // one new body at a time (others.h MakeEveryMs)
constexpr double SpawnBelowMetres=60;       // where a body is made, under its player, until it is checked
constexpr unsigned BeginsPerTick=1;
constexpr unsigned JointCount=77;           // the human layout every offered body shares
// Where the checks read (layout of the entity and its SkinnedModel: game_offsets.md "final pose destination").
constexpr uint64_t EntityFlags=game::Entity::Flags,EntityCollisionFlag=0x4000;   // flag bit 14 of +0x88
constexpr uint64_t SkinnedModelVtable=0x3d0adb8,ModelEntity=game::EntityComponent::Owner,ModelPoseIndex=0x250,
    ModelPoseBase=0x190,ModelPoseStride=0x70,ModelParts=0x58,ModelPartArray=0x60,PartStride=0x100,PartPhysics=0xd0;
constexpr uint64_t SkeletonCount=0x20,SkeletonJoints=0x28,JointStride=0x10;   // the joint array: name pointer at +0
constexpr uint64_t SetCollisionEnabled=0x234a530,SetCollisionSlot=0xf0,SetWorldTransform=0x2361ea0,SetVisibleCall=0x2361e90;
constexpr unsigned MaxName=64,MaxParts=512,MaxChildren=32;
// ---- what the game says about a body
struct Facts {
    bool read=false;              // the entity could be read at all
    bool guidMatches=false;       // its resource reference holds the requested GUID
    bool controlledResource=false;// that resource is a DSControlledEntityResource
    bool humanoid=false;          // its class is a Humanoid or player entity
    bool controller=false;        // it carries an AI, body or controller component
    bool skinnedModel=false;      // +0xB8 is a SkinnedModel that points back at the entity
    int joints=0;                 // its skeleton's joint count
    bool namesMatch=false;        // every joint name is Sam's, in order
    uint32_t layout=0;            // hash of the joint names (enemyanim::layoutHash)
    int physics=-1;               // physics instances of its model's parts, -1 unknown
    bool collisionFlag=false;     // the entity's collision flag
    int handlers=-1;              // MsgModifyAnimatedPose handlers on it (posehook.h), -1 unknown
};
struct Collision {bool off=false;int physics=-1;bool flag=false;};   // after the switch was thrown: read back
enum class Refusal:uint8_t {Ok,Unreadable,Guid,NotControlled,Humanoid,Controller,NoModel,Joints,Names,Collision};
const char* refusalText(Refusal);
Refusal judge(const Facts&);                       // Ok only for a body that may be shown
Refusal judge(const Facts&,const Collision&);      // ... and whose collision is off with no physics instance
// ---- the game's side (all on the game thread)
struct Api {
    std::function<uint64_t(const characters::Body&,const puppet::Transform& at)> begin;   // 0: refused, nothing was started
    std::function<entityspawn::Poll(uint64_t token,uint64_t& entity)> poll;
    std::function<Facts(uint64_t entity,const characters::Body&)> inspect;
    std::function<Collision(uint64_t entity)> collisionOff;
    std::function<void(uint64_t entity,const puppet::Transform&)> place;
    std::function<void(uint64_t entity,bool shown)> visible;
    std::function<bool(uint64_t entity)> alive;                       // still the entity we made
    std::function<void(uint64_t token,uint64_t entity)> end;          // the teardown (entityspawn.h); once per body
    std::function<void(uint64_t entity)> detach;                      // optional: just before `end` for a body that was made (its pose registration must go first)
    std::function<void()> forgetWorld;                                // discard identities without native calls
    std::function<double()> privateMb;                                // optional: the process's private memory, MB (0: unknown)
};
// ---- what the caller wants
struct Want {
    uint64_t player=0;
    uint8_t id=characters::SamId;   // the character this player is drawn as; Sam (or an unknown id): no body
    bool shown=true;                // false: the player is hidden (stale, a private room, a cutscene): the body is hidden too
    bool waits=false;               // hidden behind this game's own menu or scene: not counted as hidden (HideMs)
    puppet::Transform at;           // where the player stands
    // Why a player who picked a character is wanted as Sam here (charplan.h's budget): too far (beyond character_metres,
    // `metres` away, `edge` the limit) or past character_bodies / character_kinds. None: the player's own choice.
    enum class Limit:uint8_t {None,Distance,Budget};
    Limit limit=Limit::None;
    double metres=0,edge=0;
};
struct Context {
    uint64_t now=0;
    uint64_t world=0;               // a token of the loaded world (the porter entity); a change forgets everything
    bool stopped=false;             // pause menu, load, cutscene or event: nothing is begun or placed, the load clock stands
    bool event=false;               // an event is on: nothing is begun, and the quiet time starts again when it ends
};
enum class State:uint8_t {None,Loading,Live};
class Bodies {
public:
    Bodies(Api api,characterrules::Settings settings,std::function<void(const std::string&)> log):api_(std::move(api)),settings_(std::move(settings)),log_(std::move(log)) {}
    // One game-thread tick over every wanted player (players not listed lose their body).
    void tick(const Context&,const std::vector<Want>&);
    // The body of that player is shown or only hidden for now: their Sam body is kept hidden (and nothing else) meanwhile.
    bool samHidden(uint64_t player) const;
    State state(uint64_t player) const;
    uint8_t id(uint64_t player) const {auto it=slots_.find(player);return it==slots_.end()?0:it->second.id;}   // the character of that player's body (0: none)
    uint64_t entity(uint64_t player) const;
    // The body's entity while it is shown (live and visible: what is posed), else 0.
    uint64_t shownEntity(uint64_t player) const;
    // Between two ticks: a shown body moved to `at`, nothing else decided. False: that player has no shown body, or the game took it.
    bool follow(uint64_t player,const puppet::Transform& at);
    size_t size() const {return slots_.size();}
    size_t live() const;
    // Every body removed now (the setting went off).
    void clear();
    bool mayTry(uint8_t id,uint64_t now) const {
#ifdef MUTANT_CHARACTERS_RETRY_NEVER
        return !refused_.count(id)&&ladder_.failures(id)==0;   // the mutant: a failed id is never tried again
#else
        return !refused_.count(id)&&ladder_.mayTry(id,now);
#endif
    }
    const characterrules::Ladder& ladder() const {return ladder_;}
    bool refused(uint8_t id) const {return refused_.count(id)!=0;}
    struct Counters {unsigned begun=0,shown=0,removed=0,failed=0,timeouts=0,refusedBodies=0,lost=0,forgotten=0;};
    const Counters& counters() const {return n_;}
private:
    struct Slot {
        uint8_t id=0;uint64_t token=0,entity=0,startedAt=0,playedMs=0,hiddenSince=0;State state=State::Loading;bool visible=false;double mbBefore=0;
        std::string key;
    };
    void say(const std::string& s){if(log_)log_(s);}
    void remove(uint64_t player,Slot&,const char* why);
    void fail(uint64_t player,Slot&,const char* why,bool session);
    Api api_;characterrules::Settings settings_;std::function<void(const std::string&)> log_;
    std::map<uint64_t,Slot> slots_;characterrules::Ladder ladder_;std::set<uint8_t> refused_;
    std::set<uint64_t> failedPlayers_;
    uint64_t world_=0,lastNow_=0,quietUntil_=0,nextBeginAt_=0;bool ticked_=false;Counters n_;
};
// Windows only: the pinned calls (refused when the bytes differ). porter gives this game's porter entity now (0: none),
// whose skeleton the names are compared with.
Api nativeApi(discovery::Sampler&,std::function<uint64_t()> porter,std::function<void(const std::string&)> log,std::function<double()> privateMb={});
}
