#pragma once
// Other players' bodies are solid (config key `others_collision`; game_offsets.md, "Player collision: other players'
// bodies"). A body the mod made for another player is a DSPlayerAKukanEntity clone with no collision component, so the
// local porter walks through it. A body near the porter gets a capsule the way the game gives one to every Humanoid
// (Humanoid::Init 0x373a780): a new CapsuleComponent added to the entity and configured with a copy of the porter's own
// mover resource, then put at the body's transform with no velocity every tick, and taken out of the world (Disable) and
// back (Enable) as the rules below say. The porter's own capsule is then stopped by it like by any other character.
//
//   - type 0 (a character rigid body: what the game gives remote and AI humanoids), collision layer 10 "Humanoid blocker"
//     (it meets only the Player and AI/remote layers and vehicles: no cargo, bullets, camera or static geometry);
//   - group: the game's own value for this class. Humanoid::Init passes the vt+0x98 of the entity's resource; for
//     DSPlayerAKukanEntityResource (vtable 0x3d7dcf0, slot 19) that is the base stub returning 1 (the partner's
//     DSControlledEntity gives 3, the porter 7). It is only the low bits of the mover's filter word
//     ((group | 0xff00) << 15 | layer, 0x1c31930); any value except the porter's 7 should do (not run live);
//   - standing height 4.0 m in the copy of the mover resource, so the game offers the porter no Climb on a body and a jump
//     cannot grab its top (the partner measured 1.65 m climbable, 2.6 m jump-grabbed, 3.2 m a hop only).
//
// The rules (Gate) are game-free: a capsule is in the world only within Near of the porter (out beyond Far), the porter
// standing on foot in the played world (no cutscene, menu, ladder, vehicle), the body shown, not in a vehicle, not fast
// (a vehicle's speed), not just jumped (a snap), not under the porter's feet by SamAbove, never on top of the porter (off
// under Overlap, back on only from Separated, so Havok never has to push two characters apart), and only for the
// nearest MaxCapsules bodies. Capsules is the driver that carries the verdicts out through the game's calls (Api); a body
// that goes has its capsule taken out of the world first, while the entity is still live.
//
// The design, the sequence, the gating numbers and the tall-capsule trick are from Stranded Together
// (TrollTaylor/stranded-together@937adbe, native/mod/partner_collision.cpp and docs/real-partner-body.md sections 11 and
// 11.5); every address was checked in the RE atlas and in the executable.
// Everything here is game-free except nativeApi (Windows).
#include "codepins.h"
#include "discovery.h"
#include "puppet.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::collide {
// ---- Rules ---------------------------------------------------------------------------------------------------------
constexpr double Near=4.0,Far=4.5,NearDz=3.0;                 // in the world within Near (out beyond Far) across the ground, within NearDz vertically
constexpr double Overlap=0.55,OverlapDz=1.8,Separated=0.9,SeparatedDz=2.0;   // off under Overlap, on again only from Separated
constexpr double SamAbove=1.6;                                // off when the porter's feet are this much above the body's origin
constexpr double FastMps=8.0,JumpM=2.0;                       // a vehicle's speed; a snap or teleport in one tick
constexpr uint64_t HoldMs=500;                                // off this long after a jump
constexpr size_t MaxCapsules=4;                               // bodies that have a capsule in the world at once
constexpr unsigned MaxAttachFailures=3;                       // failed attaches in a session before no more are tried
// The capsule's configuration (Capsule::Configure's argument).
constexpr int32_t Type=0,Layer=10,Group=1,Mask=0x1f;
constexpr float StandingHeight=4.0f,MaxSlope=1.0472f;         // 60 degrees, Humanoid::Init's own
// Game layout (build 13300582; mod/game_offsets.md). RVAs.
constexpr uint64_t NewGuid=0x1920cf0,CreateComponent=0x22b4fc0,AddComponentThunk=0x2348210,AddComponent=0x2348220,
    Configure=0x2446340,SetTransform=0x2446980,SetVelocity=0x2446910,Disable=0x243a740,Enable=0x243a9e0,AddRemoveWorld=0x243aa30,
    // Offsets inside Humanoid::Init of its calls (HumanoidInit is the NewGuid call): the RTTI lea, CreateComponent, AddComponent.
    HumanoidRttiLea=0x14,HumanoidCreateCall=0x1b,HumanoidAddCall=0x29,
    HumanoidFilter=0x3744220,ListenerFilterThunk=0x24417b0,HumanoidInit=0x373a7d1,HumanoidConfigureCall=0x373a8e8,
    CapsuleRtti=0x4b39f70,NoneNameGlobal=0x4b386d0,CapsuleVtable=0x3d1bd08,ListenerVtable=0x3d1bd70,
    MoverRigidVtable=0x3bdbd00,MoverResourceVtable=0x3bde620,
    // The type CreateComponent compares its second argument with (RTTI<ENTITY_TYPE_NONE>): the pinned build passes it through the
    // global NoneNameGlobal, the Xbox app's build by its own address.
    RttiNone=0x4b02740;
// The Xbox app's build (docs/design/xbox.md) inlines three of the calls into their callers: Disable is `++[comp+0x58]` then
// AddRemoveWorld(comp, false); Enable `--[comp+0x58]` then, while the owner is in the world (owner +0x88 bit 14),
// AddRemoveWorld(comp, [comp+0x58] <= 0); SetVelocity the mover's (comp +0x60) vtable +0x128 (the same slot of the same
// PhysicsCharacterMoverRigidBody vtable). AddComponent has no thunk, and Humanoid::Init passes RttiNone by its address. The mod does
// the same there. The game's own inlined copies are pinned at these places of the pinned build's calls (the map places them):
// Disable by Humanoid's own (0x373e920), Enable by the mounter's (0x2458ed0), SetVelocity by HumanoidMover's vfunc_24.
constexpr uint64_t DisableInlineAt=0x373e99c,EnableInlineAt=0x2458f01,SetVelocityInlineAt=0x36096ad;
constexpr uint64_t MoverSetVelocitySlot=0x128;
// The calls Disable and Enable make inline (the Xbox app's build): `add`(comp, inWorld) is AddRemoveWorld; the counter and the owner's
// flags are read and written through the given functions (the game thread's own memory in the game).
struct Inline {
    std::function<int32_t(uint64_t)> get;std::function<void(uint64_t,int32_t)> set;std::function<uint64_t(uint64_t)> q;
    std::function<void(uint64_t comp,bool inWorld)> add;
};
// The game's own memory and AddRemoveWorld of the image at `base` (the running game: no checks, verify first).
Inline gameInline(ImageBase base);
void disableInline(uint64_t comp,const Inline&);
// anyOwner: the capsule of a character's body (charbody.h). That body's collision is switched off for good (its own model pushed the
// porter), which clears the very flag Enable asks for, so the game's Enable only counts there: the call is made without asking.
void enableInline(uint64_t comp,const Inline&,bool anyOwner=false);
// What Configure leaves out for such an owner (it makes the mover and adds it only for an owner with the flag): put it in now.
void addInline(uint64_t comp,const Inline&);
// The checked calls and sites of the collision for a build ("xbox"; any other name the pinned build's). verify: "" when every pin and
// every call Humanoid::Init makes leads where nativeApi takes it, else why not.
const codepins::Table& pins(const std::string& build);
std::string verify(const discovery::Sampler&);
// CapsuleComponent: owner +0x48, disable counter +0x58, in the world +0x5c, mover +0x60, mover resource +0x68, contact filter
// +0x70 (the listener at +0x50 jumps to it), type +0x78, layer +0x7c, group +0x80. The porter's weak reference to its
// capsule: +0x5a0 (the capsule + 0x20). PhysicsCharacterMoverResource (0x68): refcount +0x18, standing height +0x30,
// radius +0x3c, material reference +0x60.
constexpr uint64_t CapOwner=0x48,CapDisable=0x58,CapInWorld=0x5c,CapMover=0x60,CapResource=0x68,CapFilter=0x70,CapListener=0x50,
    CapType=0x78,CapLayer=0x7c,CapGroup=0x80,SamCapsuleRef=0x5a0,WeakBias=0x20;
constexpr uint64_t ResRefcount=0x18,ResStanding=0x30,ResRadius=0x3c,ResMaterial=0x60,ResSize=0x68;
constexpr uint32_t RefcountMask=0x3fffff,OurRefcount=0x200000;   // the low 22 bits count; ours never reaches zero
constexpr uint64_t FlagVisible=0x2,FlagInWorld=0x4000,FlagInitialized=0x10000000;
constexpr unsigned MaxResourceCopies=16;

struct Cfg {uint64_t resource=0;int32_t type=Type,layer=Layer,group=Group,mask=Mask;float slope=MaxSlope;uint32_t pad=0;};
static_assert(sizeof(Cfg)==0x20,"Capsule::Configure's argument");

// ---- Gate: who should have a capsule in the world now ----------------------------------------------------------------
// The local porter. blocked: why he is not on foot in the played world (nullptr when he is): a game event or menu, a
// vehicle, his own capsule out of the world (a ladder, a zipline), a load.
struct Sam {bool ok=false;std::array<double,3> at{};const char* blocked=nullptr;};
// One other player's body this tick. shown: it is visible and its player's samples are fresh; inVehicle: that player
// rides (the pose's vehicle flag); posOk: `at` was read.
struct Body {uint64_t key=0,entity=0;bool shown=false,inVehicle=false,posOk=false;std::array<double,3> at{};};
struct Verdict {uint64_t key=0;bool on=false;const char* why="";double distance=1e9;};
class Gate {
public:
    explicit Gate(size_t cap=MaxCapsules):cap_(cap){}
    // One verdict for every body, in the order given. Bodies not given are forgotten.
    std::vector<Verdict> step(const Sam&,const std::vector<Body>&,uint64_t now);
    size_t tracked() const {return recs_.size();}
    double speed(uint64_t key) const {auto it=recs_.find(key);return it==recs_.end()?0:it->second.speed;}
private:
    struct Rec {bool close=false,have=false,on=false;std::array<double,3> last{};uint64_t lastMs=0,holdUntil=0;double speed=0;uint64_t entity=0;};
    size_t cap_;std::map<uint64_t,Rec> recs_;
};

// ---- Capsules: the verdicts carried out ------------------------------------------------------------------------------
// The game's side. valid: the body is a live body of ours (Sam's or a character's) and the capsule is still its own component. attach: the
// whole of Humanoid::Init's capsule sequence on the body, left in the world at the body's place (comp 0: nothing was made;
// ok false with a comp: made but not usable, the caller takes it out of the world). place: SetTransform and a zero
// velocity. Each returns false when the game refused.
struct Made {uint64_t comp=0;bool ok=false;float standing=0,radius=0;};   // the copied resource's own values, for the status read
struct Api {
    std::function<bool(uint64_t body,uint64_t comp)> valid;
    std::function<Made(uint64_t body,const puppet::Transform&)> attach;
    std::function<bool(uint64_t comp,const puppet::Transform&)> place;
    std::function<bool(uint64_t comp)> enable,disable;
};
struct Counters {unsigned attaches=0,attachFailures=0,enables=0,disables=0,places=0,placeFailures=0,gone=0;};
class Capsules {
public:
    // Every game-thread tick, before the bodies are driven (a body being removed this tick is still live). `at` gives a
    // body's transform (nothing: unreadable). `log` hears each change of a body's state, once.
    void tick(const Sam&,const std::vector<Body>&,const std::function<std::optional<puppet::Transform>(uint64_t entity)>& at,Api&,uint64_t now,
              const std::function<void(const std::string&)>& log);
    // Every capsule of ours out of the world (the feature is switched off, the mod stops). Bodies are still live.
    void releaseAll(Api&);
    size_t inWorld() const;
    size_t made() const;
    // The mover resource copy our capsules were configured with: its standing height and radius, read back from the
    // resource. 0 until an attach succeeded (a report of what was actually used, not the constant).
    float standing() const {return standing_;}
    float radius() const {return radius_;}
    const Counters& counters() const {return n_;}
    bool failed(uint64_t key) const {auto it=recs_.find(key);return it!=recs_.end()&&it->second.failed;}
    std::string why(uint64_t key) const {auto it=recs_.find(key);return it==recs_.end()?std::string():it->second.why;}
private:
    struct Rec {uint64_t entity=0,comp=0;bool enabled=false,failed=false;std::string why;};
    Gate gate_;std::map<uint64_t,Rec> recs_;Counters n_;float standing_=0,radius_=0;
};
// Windows only: the pinned calls (refused when the bytes differ). `porter` returns this game's porter entity now (0: none).
// `samFree` and `describe` read the porter's own capsule.
Api nativeApi(discovery::Sampler&,std::function<uint64_t()> porter,std::function<void(const std::string&)> log);
// The porter's own capsule is in the world (not on a ladder or zipline). False when it cannot be read.
bool samCapsuleInWorld(const discovery::Sampler&,uint64_t porter);
}
