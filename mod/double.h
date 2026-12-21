#pragma once
#include "mulecargo.h"
// The game keeps a second Sam, DSPlayerAKukanEntity, parked asleep and hidden at the world origin as a child
// of the local player's CameraEntity (game_offsets.md, "The resident Sam double"). This backend borrows that
// entity as the partner's body instead of creating one. It never creates or removes anything. On the game
// thread it calls the game's own SetSleeping, SetVisible and SetWorldTransform, and writes one data field: the
// target transform of the double's FixedPositionMover, which otherwise puts the double back where it rests every
// frame (game_offsets.md). Everything it changes is restored on release.
#include "puppet.h"
#include "retry.h"
#include "gamelayout.h"
#include <array>
#include <functional>
#include <cmath>
#include <optional>
#include <string>
#include <vector>
namespace ds {struct Animation;}
namespace mod::puppet {
constexpr uint64_t FlagVisible=1ull<<1,FlagSleeping=1ull<<8;
// Entity tree links, read by the engine's own transform propagation (0x235bf60).
constexpr uint64_t ParentOffset=game::Entity::Parent,FirstChildOffset=game::Entity::FirstChild,NextSiblingOffset=game::Entity::NextSibling,FlagsOffset=game::Entity::Flags;
struct DoubleApi {
    std::function<Anchor()> local;
    std::function<uint64_t(uint64_t player)> find;   // 0 when absent or ambiguous
    std::function<uint64_t(uint64_t)> flags;
    std::function<Pose(uint64_t)> read;
    std::function<void(uint64_t,bool)> sleep;        // SetSleeping(entity, sleep, 0)
    std::function<void(uint64_t,bool)> visible;      // SetVisible(entity, visible)
    std::function<void(uint64_t,const Transform&)> place;
    std::function<void(uint64_t,const Transform&)> anchor;   // the FixedPositionMover's stored transform
    std::function<void(uint64_t,double,uint32_t)> animate;   // speed (m/s) and packed actions into the double's animation network
    // Optional: give the double an instance of the porter's animation network (the double's own network has no
    // walking clips). upgrade returns the double's original network instance (0 = not done); downgrade puts it back.
    std::function<uint64_t(uint64_t,uint64_t)> upgrade;
    std::function<void(uint64_t,uint64_t)> downgrade;
    // Private-room floor effects (DSPlayerAKukanEffFloorEntity children): hide(false) records which were visible and
    // hides them; show(true) restores exactly those.
    std::function<void(uint64_t,bool)> effects;
    std::function<void(uint64_t,float)> steer;   // optional: the rider's Turn_Heading (degrees) while the partner rides
    // Optional: the partner's own animation controls (controls.h) into the body's network, after animate; fresh: a new
    // sample (its pulses are due). nullptr: every control the mirror set goes back to zero and animate owns them again.
    std::function<void(uint64_t,const ds::Animation*,bool)> mirror;
    // Optional, for a body the mod made: its own parts (OwnParts, below). false: hidden and asleep, called on every
    // tick the body is parked or hidden; true: put back when the body is shown.
    std::function<void(uint64_t,bool)> parts;
    // Optional, for the resident double: the entity that is awake for us (0: none any more). Said before it wakes, so its
    // first update is already covered, and taken back a tick after it sleeps, or at once when the game has it (repguard.h).
    std::function<void(uint64_t)> guard;
};
// A made body's own child entities (the Odradek arm with its pieces, the harmonica). Hiding the body leaves them shown
// and awake where it was made (live 2026-11-18: they float there until the body is first driven), so they are hidden
// with it. The list is taken once, as soon as the arm exists: gear copied onto the body later is a child too, and has
// its own rule (gear.h).
struct BodyPart {uint64_t entity=0,vtable=0,parent=0;};
struct OwnPartsApi {
    std::function<std::vector<BodyPart>(uint64_t body)> list;   // empty until the body's parts exist
    std::function<bool(const BodyPart&)> same;                  // still that entity, under that parent
    std::function<uint64_t(uint64_t)> flags;
    std::function<void(uint64_t,bool)> visible,sleep;
};
class OwnParts {
public:
    explicit OwnParts(OwnPartsApi api):api_(std::move(api)) {}
    void hide(uint64_t body);   // what is shown or awake is hidden and put to sleep, and remembered
    void show(uint64_t body);   // exactly what hide changed goes back
    size_t known() const {return held_.size();}
private:
    struct Held {BodyPart part;bool hid=false,slept=false;};
    OwnPartsApi api_;uint64_t body_=0;std::vector<Held> held_;
};
// The body's children and their children, without the private-room floor effects (Double's `effects` has those). Empty
// unless a direct child is the Odradek arm, or when a link does not read back.
std::vector<BodyPart> readOwnParts(const discovery::Sampler&,uint64_t body,uint64_t armVtable,uint64_t floorVtable);
constexpr double MovingSpeed=.3;   // m/s; below this the double plays its standing animation
// The trigger uses the same running-network check as the float/bool setters; host tests inject the export.
using AnimationTrigger=std::function<void(uint64_t,int,float)>;
AnimationTrigger animationTrigger(const discovery::Sampler&,AnimationTrigger);
constexpr uint64_t MoverOffset=game::Entity::Mover,MoverOwnerOffset=game::EntityComponent::Owner,MoverTransformOffset=0x58;
// Exactly one DSPlayerAKukanEntity among the children of the player's CameraEntity children,
// every link checked back through the child's parent slot. Bounded walk; 0 otherwise.
uint64_t findDouble(const discovery::Sampler&,uint64_t player,uint64_t cameraVtable,uint64_t doubleVtable);
uint64_t readFlags(const discovery::Sampler&,uint64_t entity);
// The porter's own animation variables say what he is doing; Sprint and Is_Crouch become ds::Sprint / ds::Crouch.
// Read-only. The variable indices are looked up by name once per manager and variable count.
// Packed actions: the low 16 bits are ds::Flag bits (Sprint, Crouch); bits 16..20 carry the wire `action` field.
constexpr uint32_t FlagSprintBit=1,FlagCrouchBit=2;   // ds::Sprint, ds::Crouch (core/core.h)
constexpr uint32_t JumpBit=1u<<16,ActionMoveBit=1u<<17,ActionsBit=1u<<18,FallBit=1u<<19,LandedBit=1u<<20;
// Bits 24..26: the vehicle the partner rides (ds::VehicleKind, 0 on foot): the body takes the game's riding pose.
constexpr uint32_t VehicleShift=24,VehicleMask=7u<<VehicleShift;
// Bits 21, 22: a pose the game's own player states play (research-pose: the death state writes Is_Dead and, once the
// fall is over, Temporary_Bool0; the BT state writes Is_Drag with Temporary_Float0 a heading), behind the Is_Actions
// gate. The body has no player state machine, so these are written for it.
constexpr uint32_t DeadPoseBit=1u<<21,DragPoseBit=1u<<22,RestPoseBit=1u<<23;   // 23: sitting down to rest (the rest state's writes)
constexpr uint32_t DeadCollapseBit=1u<<28;   // with DeadPoseBit (others_death_pose): Temporary_Bool0 = 0 for the collapse clip before lying
constexpr uint32_t ReplayedActions=FlagSprintBit|FlagCrouchBit|JumpBit|ActionMoveBit|ActionsBit|FallBit|LandedBit|VehicleMask|DeadPoseBit|DeadCollapseBit|DragPoseBit|RestPoseBit;

// Vehicle_Type for a wire kind (static, game_offsets.md "Riding"): motorbike 0, truck 1 (doors), speed car 3; -1 = none.
float vehicleAnimationType(uint32_t kind);
// The porter's bool variable for each bit, in this order.
constexpr const char* ActionNames[]={"Sprint","Is_Crouch","Is_Jump","Action_Move","Is_Actions","Is_Fall","Is_Landed"};
constexpr uint32_t ActionBits[]={FlagSprintBit,FlagCrouchBit,JumpBit,ActionMoveBit,ActionsBit,FallBit,LandedBit};
struct ActionCache {uint64_t manager=0,entity=0;uint32_t count=0;int index[7]={-1,-1,-1,-1,-1,-1,-1};};
uint32_t readActions(const discovery::Sampler&,uint64_t entity,uint64_t animatorVtable,ActionCache&);
// Whether the animation control `handle` (a slot index) has its entry in the manager's running network (set only then).
bool liveAnimationControl(const discovery::Sampler&,uint64_t manager,int handle);
// One float animation control of an entity by name (the manager's slot table, as readActions); nothing when absent.
struct FloatVariable {uint64_t manager=0,entity=0;uint32_t count=0;int index=-1;};
// Whether the animation control `handle` (a slot index) has its entry in the manager's running network (set only then).
bool liveAnimationControl(const discovery::Sampler&,uint64_t manager,int handle);
std::optional<float> readFloatVariable(const discovery::Sampler&,uint64_t entity,uint64_t animatorVtable,const char* name,FloatVariable&);
// Adapter state (Y up) to a game transform (Z up), facing yaw; inverse of stateFromPose.
Transform fromState(const std::array<double,3>& position,double yaw);
DoubleApi nativeDoubleApi(discovery::Sampler&,bool ownBody=false);   // ownBody: for a body the mod made (sets `parts`)
// Shared-cargo experiment: "create <type id> <run stamp>" (one command per file write). Returns the id, or nothing for a
// malformed or foreign command. The id is the DSBaggage2 record id (+20, e.g. 519 for resins).
std::optional<uint32_t> parseCargoCommand(const std::string& text,const std::string& stamp,const char* verb="create");
// DSBaggage2Manager_sExportedCreateBaggage (2cd6b20): queues cargo of that type at the transform; asynchronous.
std::function<void(uint32_t,const Transform&)> nativeCargoCreate(discovery::Sampler&);
// The list-item table lookup (3439df0 on the table at 7c0dd98): true when an item has this id, the ids CreateBaggage and
// CreateAndAddBaggageToPlayer can make (cargo.h knownItem). Read only; true while the table is not there yet.
std::function<bool(uint32_t)> nativeKnownItem(discovery::Sampler&);
// DSGameState_sExportedIsStoppingGameEvent (2dd3760): true while a game event or cutscene holds gameplay. Game thread.
std::function<bool()> nativeGameEvent(discovery::Sampler&);
// Application_sExportedContinueLastSave (2642a00): asks the game to load the last save; refused by the game when not allowed.
std::function<void()> nativeContinueLastSave(discovery::Sampler&);
// DSBaggage2Manager_sExportedCreateAndAddBaggageToPlayer (2cd6a60): queues cargo of that id into the porter's load.
std::function<void(uint32_t)> nativeCargoGive(discovery::Sampler&);
// DSBaggage2Manager_sExportedDeleteBaggage (2cd6d40): queues a kind-2 request whose +8 is the argument; the create
// request keeps 0x1fffff there, so the argument is probably a 21-bit cargo id (record +20 & 0x1fffff). Unverified live.
std::function<void(uint32_t)> nativeCargoDelete(discovery::Sampler&);
// MULE item replacement on the game thread (mulecargo::replace over the game's lookup 33c8ce0, delete 2ca00d0 and MULE fill 2c47290).
// Binds on first use; a signature mismatch is logged once and the local record is kept. Takes the cargo manager's slot and vtable.
// Each game-thread tick after a MULE replacement: finds the new record by its handle (a few ticks at most) and writes the ledger's amount at +0x100.
void nativeMuleAmountTick(discovery::Sampler&,uint64_t managerSlot,uint64_t managerVtable,const std::function<void(const char*)>& note);
bool nativeMuleCargoReplace(discovery::Sampler&,uint64_t managerSlot,uint64_t managerVtable,const mulecargo::Replacement&,const std::function<void(const char*)>& note);
// DSBaggage2 record (+0x38 place, +0x50 rotation) moved and its entity told (MsgDSBaggage2SetWorldTransform): 2cb2e00(record, transform, 1).
std::function<void(uint64_t,const Transform&)> nativeCargoPlace(discovery::Sampler&);
// DSConstructionPointManager_sExportedCreateConstruction (2cd1870 -> 2cd6c00): (EDSConstructionPointType as u8, 60-byte
// world transform, bool) queues a creation request on the construction manager (global 7bf4960 + 56a278, under its
// lock); asynchronous. Types: Stage/Player/Net variants, e.g. 24..26 Ladder, 27..29 FieldRope, 30..32 Bridge30m
// (game_offsets.md, "Structures"). The bool is stored at request +640; its meaning is unknown.
std::function<void(uint8_t,const Transform&,bool)> nativeConstruct(discovery::Sampler&);
// Research: the same request CreateConstruction (2cd6c00) queues, built here so that chosen flag bytes of the request
// can be set (offsets into the 0x6c8-byte request, 0x600..0x67f; game_offsets.md "Why it stays pending"). Returns the
// new construction id. Game thread only.
std::function<uint32_t(uint8_t,const Transform&,const std::vector<uint16_t>&)> nativeConstructRequest(discovery::Sampler&);
// The same request for a structure another player built (livebuild.h, and the partner's copies in structures.h): the Net
// type, the server's online id on the record with the area check counted as done (none for an empty id), and the
// per-kind data (structures.h KindData: a climbing rope's line, which must not stay zero; a bridge's, chiral bridge's or
// jump stand's angle) at request +0x578.
std::function<uint32_t(uint8_t,const Transform&,const std::string&,const std::array<float,4>*)> nativeConstructServed(discovery::Sampler&);
// ArtPartsData (component vtable 3cf2b18, entity+180) get-or-create accessors for the cover (22b2010, cached at +60),
// cover+animation (22b1f80, +68) and facial-rig (22b20a0, +70) model components. Game thread. False when the body's
// ArtPartsData is missing or not its own, or a component did not appear.
// Research: switch art part `index` of the body's porter-derived ArtPartsData (the one with 52 parts) on or off with the
// toggle worker 22b8fe0. False when there is no such component or index.
std::function<bool(uint64_t body,unsigned index,bool on)> nativePartToggle(discovery::Sampler&);
// The start of the toggle worker 22b8fe0, which the Xbox build has only inline in its part setter and the mod replays
// there: the part's +0x2c bit 0 (`flags`) takes `on`; switching on under a parent that is off, or whose own parents are
// not all on (`ancestorsOn`, asked only then), stops there (false); otherwise the child worker is to run (true).
bool partToggleReplay(uint8_t& flags,bool on,bool hasParent,bool parentOn,const std::function<bool()>& ancestorsOn);
// Mask bits (one or two hex digits after `own`): without 8 or 0x30: 1 cover, 2 cover+anim, 4 facial (empty components).
// 8: ApplyArtPartsVariation with the resident double's art-parts resource; with 8, 2 also switches the leftover one-part
// ArtPartsData's part off and 1 removes it (hangs). Research bits (game_offsets.md, "Dressing the own body: the engine's
// model swap"): 0x10 the engine's model swap (235e010) with the resident double's ModelResource, only when that resource
// builds exactly the double's art-parts resource; 0x20 the same swap without that condition, then the variation apply
// only when the body is still not dressed like the double; 0x40 a read-only report of both bodies; 0x80 the game's own
// in-place art-parts replacement (235d320) with the double's art-parts resource, the call that dresses the resident double
// (game_offsets.md, "Who dresses the resident double"); 0x80 runs alone (only 0x40 still applies). note receives rows.
std::function<bool(uint64_t)> nativeDress(discovery::Sampler&,std::function<unsigned()> mask,std::function<void(const std::string&)> note={});
constexpr unsigned DressModelExact=0x10,DressModelThenApply=0x20,DressReport=0x40;
// Layout used by the model swap (game_offsets.md): entity+b8 Model component, entity+180 the primary ArtPartsData,
// entity+90/+98 the component count and list; every component keeps its owner at +48 and its resource at +30; a
// ModelResource keeps its ArtPartsDataResource at +30.
constexpr uint64_t EntityModelOffset=game::Entity::Model,EntityArtPartsOffset=0x180,ComponentOwnerOffset=game::EntityComponent::Owner,ComponentResourceOffset=game::EntityComponent::Resource,ModelArtPartsOffset=0x30;
struct ModelSwapPlan {
    uint64_t model=0;      // the resident double's ModelResource to give the body; 0 = refused
    uint64_t builds=0;     // the art-parts resource that model builds (ModelResource+30)
    uint64_t wanted=0;     // the resident double's own art-parts resource (its entity+180 component's resource)
    std::string refusal;   // why model is 0
};
// Reads only. exact: refuse unless the model builds exactly the double's art-parts resource.
ModelSwapPlan planModelSwap(const discovery::Sampler&,uint64_t body,uint64_t resident,uint64_t artPartsVtable,bool exact);
// Reads only: the body has exactly one ArtPartsData of its own, it is the primary one (entity+180) and built from wanted.
bool dressedLike(const discovery::Sampler&,uint64_t body,uint64_t artPartsVtable,uint64_t wanted);
// Reads only: one row per component (vtable as image offset, resource), the primary ArtPartsData, and for every
// ArtPartsData its resource, part count and part `part`'s state byte (+2c) and name hash (CRC32C, from the resource's
// name map at +e0: 12-byte entries {used, hash, index}, capacity at +ec).
std::string describeBody(const discovery::Sampler&,const char* label,uint64_t entity,uint64_t artPartsVtable,unsigned part=20);
// The game calls behind mask 0x10 / 0x20 (game thread): SetModel 235e010(entity, ModelResource, 0) and
// ApplyArtPartsVariation 22bc100(entity, art-parts resource).
struct ModelSwapCalls {
    std::function<void(uint64_t body,uint64_t model)> setModel;
    std::function<void(uint64_t body,uint64_t artParts)> apply;
};
// Mask 0x10 / 0x20 on a made body: plan, swap, then (0x20 only) apply when the body is still not dressed like the
// double. True when the body ends dressed like the double (dressedLike). Rows go to note.
bool dressByModel(const discovery::Sampler&,uint64_t body,uint64_t resident,uint64_t artPartsVtable,unsigned mask,
                  const ModelSwapCalls&,const std::function<void(const std::string&)>& note);
// Mask 0x80. The porter's DSPlayerStreamingControlComponent (update 27caae0) dresses the resident double with
// 235d320(entity, ArtPartsDataResource, force): it announces MsgArtPartsWillChange, takes the old primary ArtPartsData's
// parts off the model (22b4310), removes it, builds one from the resource, caches it at entity+180 and announces
// MsgModelPartsChanged and MsgArtPartsChanged. The mod replays that call once on a made body.
constexpr unsigned DressArtPartsInPlace=0x80;
struct ArtPartsSwapPlan {
    uint64_t wears=0;      // the body's primary art-parts resource now
    uint64_t wanted=0;     // the resident double's (its primary ArtPartsData's resource); 0 = refused
    std::string refusal;
};
// Reads only. Refused unless the body has exactly one ArtPartsData of its own and it is the primary one, the double
// wears art parts of its own, and the body does not wear those already.
ArtPartsSwapPlan planArtPartsSwap(const discovery::Sampler&,uint64_t body,uint64_t resident,uint64_t artPartsVtable);
// The porter's boots on a made body (game_offsets.md, "Boots on a made body"). The game keeps the feet out of the body's
// art parts: the porter's inventory makes a boots entity (gear::bootsEntity), hangs it on the porter without a helper
// (235e990 with true) and sets it up (art-parts shader variable 0x42a726aa = 1.0, render-node flags, BootsRenderBits).
// The entity's DSPlayerBootsComponent (vtable 3d831f0) poses the boots from its PARENT's model by bone name
// (MsgModifyAnimatedPose, 27c4880), glues the entity to the parent (update 27d2270) and enables the boots parts from its
// state bytes +68 (kind), +69 and +6a (each foot), which the porter's equipment writes. A copy made from the entity's
// resource has them zero and shows no part (live 2026-11-30: copy 00 00 00, all 32 parts off; porter 03 04 04, two on).
// Parts added to the body's own model instead skin to the wrong skeleton (the boots set has a Skeleton of its own) and
// were not drawn either. So each made body gets a copy of the porter's boots entity, hung on the body the inventory's
// way, whose state bytes are kept equal to the porter's, shown and hidden with the body, and re-dressed (235d320) when
// the porter's boots set changes. Removed with the body.
constexpr uint64_t BootsStatesOffset=0x68;constexpr unsigned BootsStateBytes=3;
using BootsStates=std::array<uint8_t,BootsStateBytes>;
struct BootsApi {
    std::function<uint64_t(uint64_t porter)> source;                       // the porter's boots entity, 0 when none
    std::function<uint64_t(uint64_t source,uint64_t body)> make;           // a copy hung on the body and set up; 0 refused
    std::function<bool(uint64_t copy)> alive;                              // still the copy we made
    std::function<void(uint64_t copy)> remove;                             // the game's queued removal
    std::function<void(uint64_t copy,bool on)> visible;
    std::function<std::optional<bool>(uint64_t body)> shown;               // is the body visible; nothing: unreadable
    std::function<std::optional<BootsStates>(uint64_t entity)> states;     // the boots component's +68..+6a
    std::function<bool(uint64_t copy,const BootsStates&)> setStates;
    std::function<uint64_t(uint64_t entity)> wears;                        // the entity's primary art-parts resource, 0 none
    std::function<void(uint64_t copy,uint64_t resource)> dress;            // 235d320(copy, resource, true)
};
// One made body's boots. tick: true when the body has its copy and the copy's states are the porter's.
class Boots {
public:
    static constexpr unsigned MaxDresses=6;   // per copy: a porter changing boots that often is not followed further
    Boots(BootsApi api,std::function<void(const std::string&)> log):api_(std::move(api)),log_(std::move(log)){}
    bool tick(uint64_t body,uint64_t porter);
    void drop();   // the copy removed now (the body is about to be removed)
    uint64_t copy() const {return copy_;}
private:
    BootsApi api_;std::function<void(const std::string&)> log_;
    uint64_t copy_=0,body_=0;bool shown_=false;unsigned dresses_=0;std::optional<BootsStates> told_;
};
// The native BootsApi (signature-checked calls; throws when one differs). `note` gets the rows.
BootsApi nativeBootsApi(discovery::Sampler&);
// Reads only: the entity the streaming control dresses as the double, 269c560(*global): the reference at +30 minus 0x20
// (global = image + 7be79b0). 0 when unreadable or empty. The 0x40 report compares it with the double the mod found.
// An art part (game_offsets.md): its shown flags (bit 0) and its parent part; the game's toggle, the toggle of a child (the
// Xbox app's build inlines the first into its callers) and the walk up the parents.
constexpr uint64_t PartShown=0x2c,PartParent=0x18,PartToggle=0x22b8fe0,PartToggleChild=0x22b8f10,PartParentsShown=0x22b94d0;
constexpr uint64_t StreamingDoubleGlobal=0x7be79b0,StreamingDoubleRef=0x30;
uint64_t readStreamingDouble(const discovery::Sampler&,uint64_t global);
// Plan, one call of setArtParts(body, wanted), then dressedLike. True when the body ends dressed like the double.
// Parts in the entity's primary ArtPartsData (component vtable artPartsVtable at entity+180), 0 if unreadable.
unsigned wornParts(const discovery::Sampler&,uint64_t entity,uint64_t artPartsVtable);
bool dressInPlace(const discovery::Sampler&,uint64_t body,uint64_t resident,uint64_t artPartsVtable,
                  const std::function<void(uint64_t body,uint64_t resource)>& setArtParts,const std::function<void(const std::string&)>& note,uint64_t porter=0);
// DSConstructionPointManager_sExportedRemoveConstructionsInArea (2cd1bf0 -> 2cd9760), read statically: (const float4*
// box min, const float4* box max, const world transform*, bool, bool, bool). It collects the structures in the box and
// marks for removal those whose owner byte (+b2) is 1 (first bool), 0 (second) or 2 (third). Unverified live.
std::function<void(const std::array<float,4>&,const std::array<float,4>&,const Transform&,bool,bool,bool)> nativeRemoveConstructions(discovery::Sampler&);
// The partner's own body: a second Sam the mod creates from the resident double's resource with the script export
// EntityResource_ExportedCreateEntity (game_offsets.md, "The partner's own body, live"), so the game's own double is
// never borrowed. The body is created visible and awake; it is parked (hidden, asleep) so a Double backend can take it.
// The porter's body variant when a body is dressed. A body copies the double's outfit as it is at that moment and keeps it
// for the rest of the world, and the double wears the porter's variant (his streaming control dresses it). The streaming
// control (DSPlayerEntity +0x54f8, vtable 3d815d8, owner +0x48; update 0x27caae0, selfview.h): +0x70 its state (0 idle,
// 1 streaming, 2 apply, 3 waiting for the paint effect), +0x74 the variant worn, +0x75 the one wanted. The variants, from
// Stranded Together's notes (TrollTaylor/stranded-together@89858fc, room_outfit_rules.hpp; facts only): 0 suit, 1 private
// room clothes, 2 MULE suit, 3 CDT suit, 4 naked, 5 casual clothes, 6 beach suit, 7 skeleton only. A body dressed while the
// porter is naked, in his private or casual clothes, has only his skeleton, or is between two variants would show the
// other players' Sams that way (a tester saw a naked Sam, 2026-12-15). So a made body waits for a suit before its dress
// (OwnBody::VariantWaitTicks of play at most, then it is dressed anyway and the log warns), and a body dressed in
// something else is dressed again, with the same in-place swap, once the porter has settled back into a suit.
constexpr uint64_t StreamingVtable=0x3d815d8,StreamingOwner=0x48,StreamingState=0x70,StreamingWorn=0x74,StreamingWanted=0x75;
constexpr uint8_t BodyVariants=8;
struct BodyVariant {int32_t state=0;uint8_t worn=0,wanted=0;};
const char* bodyVariantName(uint8_t);                 // "suit" .. "skeleton only"; "unknown" past the table
bool bodyVariantSuspect(const BodyVariant&);         // not a suit (0, 2, 3, 6), or a switch under way (state, wanted)
std::string bodyVariantRow(const std::optional<BodyVariant>&);   // the BODY line said when a body is dressed
// The porter's streaming control read when every link checks (vtable, owner); nothing otherwise. Reads only.
std::optional<BodyVariant> readBodyVariant(const discovery::Sampler&,uint64_t porter);
struct OwnBodyApi {
    std::function<uint64_t(uint64_t porter)> resource;                   // the resident double's resource, 0 if none
    // Optional, reads only: the porter's body variant (readBodyVariant), said when a body is dressed and when it changes
    // afterwards (the body keeps what it was dressed in).
    std::function<std::optional<BodyVariant>(uint64_t porter)> variant;
    std::function<uint64_t(uint64_t resource,const Transform&)> create;  // 0 when the game refused
    std::function<bool(uint64_t body)> alive;                            // still the body class with the same resource
    std::function<void(uint64_t body)> park;                             // hide and put to sleep
    // Build the visible model: a made body lacks the cover, cover+animation and facial-rig components the game gives
    // its double; the body's ArtPartsData component (entity+180) creates them on request. Optional; true when done.
    std::function<bool(uint64_t body)> dress;
    std::function<void(uint64_t body)> remove;                           // the game's queued removal
    // Optional: the game has dressed the porter (his ArtPartsData holds the full set). Right after a load it has not
    // (live 2026-11-08), and a body made then cannot be dressed; creation waits, at most ReadyWaitTicks.
    std::function<bool(uint64_t porter)> ready;
    // Optional: something to dress a body from (the porter or the resident double wears more than one part). When the
    // wait for `ready` runs out and this is false, no body is made: it could not be dressed and would be removed at once.
    std::function<bool(uint64_t porter)> dressable;
    // Optional: give the body the porter's boots and keep them like his (Boots below). True while the body wears them as
    // he does; false while it cannot yet or was refused. Called after a body is made, then every BootsEveryTicks until
    // the first true (at most MaxBootsTries times), then every tick for the body's life. dropBoots: the body is about to
    // be removed by the mod.
    std::function<bool(uint64_t body,uint64_t porter)> boots;
    std::function<void(uint64_t body)> dropBoots;
};
class OwnBody {
public:
    static constexpr unsigned MaxFailures=3;
    static constexpr unsigned ReadyWaitTicks=600;   // about 30 s at the 20 Hz game-thread tick
    static constexpr unsigned RemakeSettleTicks=100;   // about 5 s between removing an undressed body and making the next
    // After a game event or cutscene: about 3 s of play before a body is made (the game dresses its double back first).
    static constexpr unsigned EventSettleTicks=60;
    static constexpr unsigned VariantEveryTicks=20;   // the porter's body variant is looked at about once a second while a body lives
    // A made body is not dressed while the porter wears no suit or is between two variants (bodyVariantSuspect), for at most
    // about 30 s of such ticks; then it is dressed anyway. A body dressed so is dressed again (OwnBodyApi::dress, a heavy
    // call on a tick with the budget) when the porter has settled into a suit, at most MaxRedresses times per world; a
    // body that cannot be dressed again is removed and made anew (the undressed path).
    static constexpr unsigned VariantWaitTicks=600,MaxRedresses=4;
    static constexpr unsigned BootsEveryTicks=20,MaxBootsTries=90;   // about 1 s apart, for about 90 s
    explicit OwnBody(OwnBodyApi api,std::function<void(const std::string&)> record):api_(std::move(api)),record_(std::move(record)) {}
    // One call per game-thread tick while own-body mode is wanted. Returns the body to drive (0: none yet, or given
    // up after MaxFailures refusals: the caller falls back to the resident double). A new porter entity means a new
    // world: the old body went with it and a new one is made. event: a game event or cutscene is on (the double is the
    // game's): no body is made then, nor until EventSettleTicks of play after it. The double wears the event's own
    // clothes during one (the private room after the first mission); a body dressed from them was first shown when the
    // event ended, after the game had freed those meshes, and the game crashed building its face (2026-11-30).
    // Making a body is spread over ticks, one heavy game call in each (live 2026-12-07: creation, the 52-part dress and
    // the animation network's creation in one tick held the game thread about 120 ms): the creation (parked at once, so
    // never seen undressed), the dress on a later tick, the boots' first try a tick after the body is returned (the tick
    // between is left to the caller's acquire). The body is returned only once it is dressed. budget: false when another
    // heavy call already ran this tick: no step is taken (mayMake only paces creations).
    uint64_t tick(const Anchor& porter,bool event=false,bool mayMake=true,bool budget=true);
    void forget(){body_=0;sincePlay_=0;dressing_=false;redress_=false;}   // the world is gone: no native removal, including boots
    // Refused creations: after MaxFailures in a row the body is not asked for again for a while (retry.h: 5 s, 30 s, 60 s, 120 s,
    // then every 300 s of play; the ticks of a pause, a load or a game event do not count), and at once in a new world or after
    // retryNow() (the world was reloaded under the same porter). The first success after a refusal is said once.
    void retryNow(){retry_.now();}
    void forceRefuse(unsigned n){forced_=n;}   // lab: the next n creations are refused without asking the game
    unsigned refusals() const {return refusals_;}   // creations refused, ever
    unsigned takeRefusals(){auto n=refusals_-told_;told_=refusals_;return n;}   // since the last call
    void remove();   // leaving own-body mode: the game removes the body
    bool exhausted() const {return failures_>=MaxFailures;}
    uint64_t body() const {return dressing_?0:body_;}
    bool undressed() const {return undressed_;}   // the body could not be dressed and was removed: waiting for the porter to be dressed
    bool heavy() const {return heavy_;}           // the last tick made a heavy game call (creation, dress, boots try)
    uint64_t made() const {return made_;}         // entities the game made (counted at the creation)
private:
    OwnBodyApi api_;std::function<void(const std::string&)> record_;uint64_t porter_=0,body_=0,made_=0;unsigned failures_=0,refusals_=0,told_=0,forced_=0;Retry retry_;bool refused_=false;unsigned waited_=0,sinceRemoved_=0,sincePlay_=EventSettleTicks;bool undressed_=false,stalled_=false,anyway_=false,eventWait_=false;
    bool booted_=false,bootsOn_=false;unsigned bootsTries_=0,bootsWait_=0;
    bool dressing_=false,heavy_=false;   // dressing_: made and parked, the dress still to come
    std::optional<BodyVariant> dressedIn_;uint8_t toldWorn_=0xff;unsigned variantTicks_=0;   // the porter's variant at the dress; the last change said
    unsigned variantWait_=0,redresses_=0;bool redress_=false;   // ticks waited for a suit before this body's dress; dresses again this world; one due
    void watchVariant(uint64_t porter);
    bool waitForSuit(uint64_t porter);   // true: the dress waits (the porter wears no suit, and the wait has not run out)
    void redress(uint64_t porter);       // the due dress again, on a tick with the budget
    bool dress(uint64_t porter);         // the dress step; false when the body was removed (could not be dressed)
    void wearBoots(uint64_t porter,bool budget);   // the porter's boots on body_ (OwnBodyApi::boots), paced and bounded
};
class Double {
public:
    enum class Stage {Off,Parked,Driving,Hidden,Yielded,Failed};
    Double(DoubleApi api,std::function<void(const std::string&)> record):api_(std::move(api)),record_(std::move(record)) {}
    void enable(){if(stage_==Stage::Off)stage_=Stage::Parked;}
    void walk(bool on){walk_=on;}   // use upgrade/downgrade on the next acquire
    void steering(double degrees){steer_=std::isfinite(degrees)?degrees:0;}   // the partner's Turn_Heading while he rides
    // Resume grace (photo_mode.h): while true, drive() does not false-yield on !atTarget while the game's movers unpause.
    void resumeGrace(bool on){grace_=on;}
    // The partner's own animation controls for this tick's drive (the caller keeps the sample alive until tick returns);
    // nullptr: none, and what the mirror set is cleared before animate runs.
    void mirror(const ds::Animation* sample,bool fresh){mirror_=sample;fresh_=fresh;}
    bool mirroring() const {return mirrored_;}
    // True when the game itself is using this porter's double (it does so for the private room): the double has been
    // yielded to the game, or it is awake or shown while we are not driving it. Reads only; game thread.
    bool gameUsesDouble(uint64_t porter);
    // target==nullptr releases the double to the game's parked state. Calls happen only when permitted.
    // speed is the partner's horizontal speed in m/s; it drives the double's walk/run animation.
    // hold: the partner is only missing for now (late packets, private room, loading): the double is hidden and put
    // to sleep where it stands but stays borrowed, so it comes back without a new acquire. Each acquire with walk
    // builds an animation-network instance the game never frees, so a flickering partner must not re-acquire.
    void tick(bool permitted,const Transform* target,double speed=0,uint32_t actions=0,bool hold=false);
    // Between two ticks (each game frame): a driven double's mover target goes on to target. Nothing else is called; false, and
    // nothing done, unless it is driving and the game's flags still say it is ours (the next tick decides the rest).
    bool follow(const Transform& target);
    Stage stage() const {return stage_;}
    const char* name() const;
    uint64_t entity() const {return double_;}
    // A failed placement (Stage::Failed) is tried again with growing waits (retry.h: 5 s, 30 s, 60 s, 120 s, then every 300 s of
    // played ticks: a tick that does not reach the porter, in a pause or a load, is not counted), at once in a new world and after
    // retryNow() (the world was reloaded under the same porter). The retry only goes back to Parked, and only when the double reads
    // back parked: a double the game has taken is Yielded, never touched. say: a human line for the log, once per failure and once
    // per recovery (the DOUBLE rows go to `record` only).
    void say(std::function<void(const std::string&)> f){say_=std::move(f);}
    void retryNow(){retry_.now();}
    void forceFail(unsigned n){forceFail_=n;}   // lab: the next n placements of a wanted body fail as if unconfirmed
    unsigned failures() const {return failed_;}   // placements that failed, ever
    unsigned takeFailures(){auto n=failed_-told_;told_=failed_;return n;}   // since the last call
    bool failing() const {return stage_==Stage::Failed;}
private:
    std::function<void(const std::string&)> say_;Retry retry_;unsigned failed_=0,told_=0,forceFail_=0;uint64_t failedIn_=0,lastPorter_=0;bool failNoted_=false,wasFailed_=false;std::string failWhy_;
    void enterFailed(uint64_t porter);
    void recover(const Anchor& source);
    DoubleApi api_;std::function<void(const std::string&)> record_;
    Stage stage_=Stage::Off;uint64_t player_=0,double_=0,parkedFlags_=0;
    Transform parked_{},placed_{},followedFrom_{};bool followed_=false;   // followedFrom_: the target before the last follow (the game may draw one frame behind)
    double speed_=0,steer_=0;uint32_t flags_=0;bool walk_=false,hidEffects_=false,grace_=false;uint64_t original_=0;
    const ds::Animation* mirror_=nullptr;bool fresh_=false,mirrored_=false;
    void animateAll();
    void clearMirror();
    void restoreNetwork();
    void acquire(const Anchor&,const Transform&);
    void drive(const Anchor&,const Transform&);
    void release(const Anchor&,bool force);
    void hide(const Anchor&);
    void hideParked(const Anchor&);
    void reveal(const Anchor&,const Transform&);
    bool stillOurs(const Anchor&);
    void forget(const char* why);
    void checkLocal(const Anchor& before);
    void note(const char* event,uint64_t flags,const Pose& readback);
    void guardOff();
};
}
