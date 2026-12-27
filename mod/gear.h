#pragma once
// The partner's gear (opt-in, config key `partner_gear`, off by default; game_offsets.md "Gear on the partner body").
//
// The porter's backpack, pouches, cuffs and other gear are child entities of the porter (entity +78 first child,
// +80 next sibling), each moved by an `AttachToHelperMover` (entity +b0, its helper name at mover +b0, a C string)
// that pins it to a named helper of the parent (`HLP_Backpack`, `HLP_Hcuf`, `HLP_PodPouch_2nd`, ...). Gear the
// porter does not show is a child too, kept invisible (entity flag bit 1 clear). The body the mod makes for the
// partner has none of it.
//
// The mirror copies the visible gear onto the partner body the engine's way: each piece is a new entity made from
// the source piece's own entity resource (EntityResource_ExportedCreateEntity, as the body itself is made), then
// parented to the body at the same helper with Entity_ExportedSetParentAndAttachToHelper. The resource brings the
// piece's own children in their default state (the copied backpack's pouches are the resource's, not the porter's). Only plain gear entities and the backpack are copied; cargo
// (DSBaggage2Entity: its record is real, saved cargo), the Odradek (the body's resource brings its own) and anything
// without a named helper are left out. The copies follow the body's visibility, so a parked or hidden body shows no
// gear. The source is the local porter: both porters share the story state, so their gear matches closely; sending
// the partner's own gear over the wire is not done.
#include "gamelayout.h"
#include "discovery.h"
#include "../common/hash.h"
#include "puppet.h"
#include "codepins.h"
#include "../core/core.h"
#include <optional>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <set>
#include <array>
namespace mod::gear {
constexpr uint64_t FirstChild=0x78,NextSibling=0x80,Flags=0x88,Mover=0xb0,HelperName=0xb0;
constexpr uint64_t FlagVisible=1ull<<1;
// Image offsets of build 13300582 (live 2026-11-08, the porter's children).
constexpr uint64_t EntityVtable=game::Entity::Vtable,BackpackVtable=0x3dcb9e0,HelperMoverVtable=0x3d0b140,BackpackMoverVtable=0x3ded730;
// DSWeaponEntity's vtable (binary: descriptor 0x4bdf5e0, 0xab0 bytes). The weapon system makes a slot's weapon entity
// from its parameter's entity resource (0x291af40) and hangs it on its owner, the porter or a double, at a named helper
// with the entity's own AttachToHelperMover (0x29396b0 re-parents with 0x235e990; 0x2911300 sets the helper with
// 0x23a8bb0): a direct child of the porter like his gear (game_offsets.md, "A weapon on another player's body").
constexpr uint64_t WeaponVtable=0x3d9c860;
constexpr unsigned MaxNodes=128,MaxDepth=3,MaxSiblings=64,MaxPieces=24,MaxHelper=63;
// A Mat44 as the game stores it (AttachToEntityMover's local matrix at mover+0x60, game_offsets.md "The baby floating outside
// the pod"): four rows of four floats, the rows of the 3x3 rotation first (the world axes of the local right, forward and
// up), then the translation row (x, y, z, 1), all in the helper's frame.
using Mat44=std::array<float,16>;
constexpr uint64_t EntityPosition=0xc8,EntityRotation=0xe0;   // world position (3 doubles) and rotation (9 floats, rows right/forward/up)
constexpr uint64_t SetLocalMatrixCall=0x239f500;              // AttachToEntityMover_ExportedSetLocalMatrix(mover, Mat44*)
constexpr double MaxLocalOffset=2.0;                          // metres: a piece placed further from its helper than this is a bad read
struct Node {
    uint64_t entity=0,vtable=0,flags=0,moverVtable=0;
    std::string helper;   // empty: no helper mover, or an unreadable name
    int parent=-1;        // index of the parent node, -1 for a direct child of the porter
    bool posed=false;std::array<double,3> position{};std::array<float,9> rotation{};   // world pose, read for nodes with a helper
};
// Where `piece` stands in the frame of `reference`, a plain-mover entity on the same helper (the pod, which stands exactly
// at the helper), as the local matrix that puts a plain mover there. The porter's baby hangs on the pod's helper by a
// CustomizedAttachToHelperMover (an offset and a springy follow); the copy gets a plain one, so its baby would stand in
// the pod's place. Nothing when either pose is unread, not a rotation, or the piece is further than MaxLocalOffset.
std::optional<Mat44> helperOffset(const Node& reference,const Node& piece);
// The matrix the plain helper mover's setter takes for an offset in the helper's frame. Live-measured (integration live batch): handed the
// offset as helperOffset gives it, a copy sat at the porter's baby offset negated (all three axes, at four yaws), so the setter applies the
// local translation with the opposite sign; the rotation part is given as it is.
Mat44 gameLocal(const Mat44& offset);
// What the plain helper mover of a piece on another player's Sam (a double: Sam's own helpers) is given for such an offset: the
// offset as it is. The game puts a plain mover's piece at local x helper world (the mover's update 0x23a7450 through 0x195df70),
// so no sign is turned; gameLocal's negation put the copy's baby about 32 cm from its place, outside the pod (owner-seen since
// 2026-11-30). Live 2026-12-16: the copy's baby read within 1 mm of the porter's, in the pod's frame.
Mat44 samLocal(const Mat44& offset);
// A piece with its own offset from its helper on a copy hung on a joint by a Place's matrix: the matrix the setter is
// given (the offset as it is, in front of the Place's matrix; not gameLocal's form).
Mat44 jointLocal(const Mat44& offset,const Mat44& joint);
// The porter's boots entity (live 2026-11-28, build 13300582): a plain Entity made by the porter's inventory component
// (DSPlayerInventoryComponent at porter+54c8, vtable 3d81a88) at inv+4d80, a direct child of the porter with NO helper
// mover; the component of the boots (vtable 3d831f0) is at inv+4d88 and its owner (+48) is that entity. The porter's
// own `235d320` dresses it with the body variant's boots. It is not gear (no helper, so the plan leaves it alone): every
// made body gets a copy of it of its own (double.h, Boots), whatever the gear setting.
constexpr uint64_t PorterInventory=0x54c8,InventoryBoots=0x4d80,InventoryBootsComponent=0x4d88,ParentOffset=0x70,ComponentOwner=0x48;
constexpr uint64_t InventoryVtable=game::DSPlayerInventoryComponent::Vtable,BootsComponentVtable=0x3d831f0;
// The boots entity of that porter, 0 unless every link checks: the inventory's vtable, a plain Entity whose parent is
// the porter, and the boots component whose owner is that entity.
uint64_t bootsEntity(const discovery::Sampler&,uint64_t porter);
// The porter's subtree, depth first (a parent before its children), bounded by MaxNodes/MaxDepth/MaxSiblings.
// Unreadable links end a branch; the porter itself is not included.
std::vector<Node> snapshot(const discovery::Sampler&,uint64_t porter);
// Lab diagnostic ("gear 9"): one row per entity in the body's subtree, as the copies stand there: class (entity vtable),
// parent index, helper, helper mover (plain 3d0b140, backpack's 3ded730, other hex) and where it is. Each row after the first
// on the same helper adds its offset from the first on that helper (the baby's from the pod: both hang on HLP_Bbp).
// position gives an entity's world position, or nothing when unreadable.
std::vector<std::string> describeBody(const discovery::Sampler&,uint64_t body,mod::ImageBase image,
    const std::function<std::optional<std::array<double,3>>(uint64_t)>& position);
struct Piece {
    uint64_t source=0;
    int parent=-1;        // index into the plan, -1 for the body
    std::string helper;
    std::optional<Mat44> local;   // where the source stands in its helper's frame (a customized mover): given to the copy's plain mover; not part of the identity
    bool operator==(const Piece& o) const {return source==o.source&&parent==o.parent&&helper==o.helper;}
};
// Where a piece hangs on a body whose model is not Sam's (a character body, chargear.h): the name the attach call is given and,
// for a joint, the matrix the copy's mover takes as it is (it puts the piece where Sam's helper would hold it). Nothing: the
// piece is not made on that body.
// ownHelper: the piece hangs on the body's own helper of that name (no joint matrix): a piece's own offset from its helper (the baby in the
// pod) goes to the copy as it is, not in gameLocal's form (live 2026-12-16 on a body with helpers of its own: the negated offset put the baby 322 mm
// from where this porter's stands, outside the pod). scale: the body's gear fit scales that offset like it scales Sam's helper offsets.
struct Place {std::string at;std::optional<Mat44> local;bool ownHelper=false;float scale=1.f;};
// The offset with its translation scaled (the rotation as it is).
Mat44 scaledOffset(const Mat44& offset,float scale);
using Places=std::function<std::optional<Place>(const std::string& helper)>;
// The pieces worth copying: the porter's direct children that are visible, a plain gear entity or the backpack, and
// attached to a named helper. Nested gear is not copied: a piece made from its resource brings the resource's own
// children (the backpack brings pouches, a rain cover and a cylinder), so copying the porter's nested pieces as well
// would double them. At most MaxPieces. `image` is the module base.
std::vector<Piece> plan(const std::vector<Node>&,mod::ImageBase image);
struct Api {
    std::function<uint64_t(uint64_t entity)> resource;                               // the entity's EntityResource
    std::function<uint64_t(uint64_t resource,const puppet::Transform&)> create;      // 0 when refused
    std::function<void(uint64_t entity,uint64_t parent,const std::string& helper)> attach;
    std::function<void(uint64_t entity,bool)> visible;
    std::function<void(uint64_t entity,const Mat44&)> localMatrix;                   // the entity's plain helper mover gets this local matrix (empty: not placed)
    std::function<void(uint64_t entity,const Mat44&)> rawLocal;                      // the same setter, given the matrix as it is (a Place's joint matrix)
    std::function<void(uint64_t entity)> remove;                                     // the game's queued removal
    std::function<bool(uint64_t entity)> alive;                                      // still the entity we made
    // The planned source is still one of the porter's own gear entities (empty: always). The game replaces the porter's
    // gear entities (the cuff in a terminal, all of them in private rooms and battlefields), so a source kept from an
    // earlier tick may be freed: it is checked right before each copy is made, never read through when it is not.
    std::function<bool(uint64_t source,uint64_t porter)> sourceValid;
    std::function<void(uint64_t porter)> restoreBackpack;                            // game thread, including after gear is turned off
    // The porter's own pieces (not copies): whether one shows and is still his worn gear (nothing: not readable as a gear entity) and showing or
    // hiding it. Only for the self view (chargear.h SourceHider): the pieces that have a copy on the self body are hidden.
    std::function<std::optional<std::pair<bool,bool>>(uint64_t source,uint64_t porter)> sourceState;   // (shown, still his worn gear); nothing: not a gear entity
    std::function<void(uint64_t source,uint64_t porter,bool on)> sourceShow;
};
// DSBackpackEntity's MsgEntityInit runs INSIDE CreateEntity: it parents itself to the local porter and overwrites
// porter+648 (a reference to entity+20). Its prepare-for-removal later unregisters two names on Player 0, by hash.
// Keep the real worn backpack in those slots only while our copies exist and briefly after queued removal. A world
// change forgets the old copies. All native calls and this maintenance run on the game thread.
constexpr uint64_t PorterBackpack=0x648,BackpackWeakTarget=0x20;
constexpr uint32_t BackpackNames[2]={0x0e183ae5,0x04b03cdc};
constexpr uint64_t BackpackChildren[2]={0x370,0x390};
// The native calls the backpack restore makes, checked by their bytes (codepins.h): the porter's weak link (unlink, link),
// the local player's name register (add, remove, find) and the player lookup those enter. Each pinned wrapper's bytes
// reach into the locked implementation it calls (register 23c3640, remove 23c6ef0); the Xbox compile inlines both, and
// the player lookup, into the wrappers (their own bytes, BuildBytes). Indices: BackpackUnlink.. below.
const codepins::Table& backpackCalls();
enum BackpackCallIndex {BackpackUnlink,BackpackLink,BackpackAdd,BackpackErase,BackpackLookup,BackpackFind};
bool backpackSignatures(const discovery::Sampler&);
// porter+648 made a link to the backpack (its entity+20; none for 0) the way the game's own setter does it (pinned build
// 373fa50, inlined into DSBackpackEntity's MsgEntityInit by the Xbox compile): only when it changes, the old link
// undone, the value stored, then the new link made.
void setLink(uint64_t* slot,uint64_t backpack,const std::function<void(uint64_t*)>& unlink,const std::function<void(uint64_t*)>& link);
struct BackpackApi {
    std::function<void(uint64_t porter,uint64_t backpack)> set;
    std::function<std::optional<uint64_t>(uint32_t name)> find;   // 0: missing, nullopt: no player
    std::function<void(uint32_t name)> erase;
    std::function<void(uint32_t name,uint64_t child)> add;         // native register ignores duplicate names
    std::function<bool(uint64_t copy)> alive;
};
class BackpackRestore {
public:
    static constexpr unsigned RemovalTicks=120;
    BackpackRestore(const discovery::Sampler& s,BackpackApi api,bool checked,std::function<void(const std::string&)> log)
        :s_(s),api_(std::move(api)),checked_(checked),log_(std::move(log)){}
    bool copyAllowed(uint64_t source);   // a bad signature disables backpack copies only
    void tick(uint64_t porter);
    void created(uint64_t copy);         // immediately after create returns, before attach
    void removed(uint64_t copy);         // removal is queued; keep its identity for RemovalTicks
    bool owns(uint64_t entity) const;
private:
    const discovery::Sampler& s_;BackpackApi api_;bool checked_,warned_=false;std::function<void(const std::string&)> log_;
    uint64_t porter_=0;std::set<uint64_t> copies_;std::map<uint64_t,unsigned> recent_;unsigned restored_[3]{};
    void restore();
    void note(unsigned kind);
};
// A porter's gear entity as it stands now: a plain entity, the backpack or a weapon (by vtable) whose parent is the porter.
bool sourceWorn(const discovery::Sampler&,uint64_t porter,uint64_t entity);
// Makes and keeps the copies on one body. Call tick once per game-thread tick.
class Mirror {
public:
    static constexpr unsigned PerTick=2,MaxFailures=3;
    // The porter's visible gear is read again every CheckEvery ticks (about 1 s) while the body shows; a different set
    // seen StableChecks times in a row replaces the copies; a new body gets its first copies the same way. Right after a
    // load the game shows gear it hides moments later (live: 15 pieces, then 2), and the porter's gear changes in
    // play. An empty set is never taken: the cargo menu moves the porter's gear onto the resident double for its
    // preview.
    static constexpr unsigned CheckEvery=20,StableChecks=3;
    Mirror(Api api,std::function<void(const std::string&)> log):api_(std::move(api)),log_(std::move(log)){}
    // body: the partner body (0: none); world: the porter entity (a new one means a new world, whose entities
    // replaced the old ones: the old copies are forgotten, never touched). pieces: the plan, taken when a body is
    // first seen. at: where new copies are made before they are attached. shown: the body is visible.
    // budget (optional): how many more entities the game may be asked for now; counted down for every one asked for.
    // Several mirrors share one (Mirrors, below), so many bodies arriving together do not hold the game thread.
    void tick(uint64_t body,uint64_t world,const std::function<std::vector<Piece>()>& pieces,const puppet::Transform& at,bool shown,unsigned* budget=nullptr);
    // Removes every copy still alive (the body stays). The next tick on a body makes them again.
    void clear();
    // While held nothing is read from the porter and no copy is made (a game event is on or only just over: the
    // porter's gear is being replaced). Copies that exist stay and keep following the body's visibility.
    void hold(bool on){hold_=on;}
    // The last game event was no more than a terminal or the cargo menu (selfview.h, CalmEvent): the porter wears what they wore before, so a new body
    // gets its copies from one read instead of StableChecks. A later change of the gear still has to hold still.
    void calm(bool on){calm_=on;}
    // Where pieces hang on this body (empty: at Sam's helper names, as on a Sam body). Taken by every copy made from now on.
    void places(Places p){places_=std::move(p);}
    uint64_t body() const {return body_;}
    void stop(){clear();stopped_=true;}
    void start(){stopped_=false;}
    size_t made() const;
    // The copies that exist on the body: (the porter's own piece it was made from, the copy), in plan order.
    std::vector<std::pair<uint64_t,uint64_t>> copies() const;
    // The helpers of the pieces that have a copy on the body (a direct child of it), in plan order.
    std::vector<std::string> helpers() const {std::vector<std::string> h;for(size_t i=0;i<pieces_.size()&&i<made_.size();++i)if(made_[i].entity&&pieces_[i].parent<0)h.push_back(pieces_[i].helper);return h;}
    bool done() const {return body_&&next_>=pieces_.size();}
#ifndef MUTANT_GEAR_PLANNED_ALWAYS
    bool planned() const {return !pieces_.empty();}   // a plan was taken on this body (done() alone is also true before the first plan)
#else
    bool planned() const {return true;}
#endif
    // The copy made for the piece on the body at `helper` (a direct child of the body), or 0.
    uint64_t copyAt(const std::string& helper) const {
        for(size_t i=0;i<pieces_.size()&&i<made_.size();++i)if(pieces_[i].parent<0&&pieces_[i].helper==helper)return made_[i].entity;
        return 0;}
private:
    struct Made {uint64_t entity=0;bool shown=false;std::optional<Mat44> local,joint;bool ownHelper=false;float scale=1.f;};   // joint: the Place's matrix it hangs by
    Api api_;std::function<void(const std::string&)> log_;Places places_;std::set<std::string> unplaced_;
    std::vector<std::pair<std::string,uint64_t>> keys_;   // each planned piece's helper and resource, as planned
    uint64_t body_=0,world_=0;std::vector<Piece> pieces_;std::vector<Made> made_;size_t next_=0;unsigned failures_=0;bool stopped_=false,hold_=false,calm_=false,replan_=false;
    std::vector<Piece> candidate_;unsigned stable_=0,ticks_=0;
    void removeCopies();
};
// A backpack carries a cargo carrier component (DSBaggage2CarrierComponent, vtable image+3dd9750). The game's cargo
// manager gives the porter's backpack its carrier (component +50); a copy gets none, and the backpack's update
// (2be3a84) passes that carrier to the slot lookup 2c52010 (slot count +10, slot array +18, slot type at slot +1)
// without a null check and writes the found slot's +70: live 2026-11-08 a job faulted reading address 0x18 and the
// game waited for it forever. The mirror gives each backpack copy an empty carrier the mod owns: one slot for every
// slot type, no stacks, no items, unknown to the cargo manager, so the copy draws no cargo. The carrier (+a0) and every
// slot (+78) hold a Windows CRITICAL_SECTION the game enters (2c5ce00); a zeroed one faulted live (write to 0x24), so
// both are initialised.
constexpr uint64_t CarrierComponentVtable=game::DSBaggage2CarrierComponent::Vtable,ComponentCount=game::Entity::ComponentCount,
    ComponentArray=game::Entity::Components,ComponentCarrier=game::DSBaggage2CarrierComponent::Carrier;
constexpr uint64_t CarrierLock=0xa0,SlotLock=0x78,LockSize=0x28;
constexpr unsigned CarrierSlotTypes=32,MaxComponents=256;
struct EmptyCarrier {
    alignas(16) unsigned char carrier[0x100]{};
    uint64_t slots[CarrierSlotTypes]{};
    alignas(16) unsigned char slot[CarrierSlotTypes][0x100]{};
    EmptyCarrier();   // count and array filled in; slot i has type i
    uint64_t address() const {return reinterpret_cast<uint64_t>(carrier);}
};
// The carrier component among the entity's components (+90 count, +98 array, bounded), 0 when absent.
uint64_t carrierComponent(const discovery::Sampler&,uint64_t entity);
// --- The partner's own gear over the wire (CARGO events of type 7) ---
// Every porter has the same direct children (the gear he does not show is there, hidden), so a worn piece is named by
// its helper (hashed) and its position among the porter's direct children with that helper. Each side sends what its
// porter shows; the receiver copies the matching pieces of its own porter, visible or not. Without a set from the
// partner (an older mod, or none received yet) the local porter's visible gear is used.
constexpr uint8_t GearWireType=7;
struct Worn {
    uint32_t helper=0;   // helperHash of the helper name
    uint8_t ordinal=0;   // among the porter's direct children with this helper, in list order
    bool operator==(const Worn& o) const {return helper==o.helper&&ordinal==o.ordinal;}
    bool operator!=(const Worn& o) const {return !(*this==o);}
};
using WornSet=std::vector<Worn>;
uint32_t helperHash(const std::string&);   // FNV-1a, 32 bits
WornSet worn(const std::vector<Node>&,mod::ImageBase image);   // what plan() would copy, as identities
// The entities behind worn(), in the same order (this porter's own pieces); and, for one identity, this porter's own piece
// that planFor would copy for it (0: this porter has none). Both are for the gear looks (gearlook.h).
std::vector<uint64_t> wornSources(const std::vector<Node>& nodes,mod::ImageBase image);
uint64_t sourceFor(const std::vector<Node>& nodes,mod::ImageBase image,const Worn& id);
// A weapon in a set (lab, config `others_weapon`; the stand-ins of coop-swarm --weapon send it, a real porter's set
// never holds one): helper = WeaponHash, ordinal = which of this porter's weapon entities (DSWeaponEntity children,
// shown or not, in list order; the ordinal modulo how many he has). It is copied from that entity's resource and hung
// on the body at `weaponAt`: a helper name, or WeaponHolster for the helper the porter's own weapon hangs on. With
// weaponAt empty (the default) a weapon in a set is ignored, as an older mod ignores a helper it does not have.
constexpr const char* WeaponTag="@weapon";constexpr const char* WeaponHolster="holster";
inline constexpr uint32_t fnv(const char* s,uint32_t h=common::Fnv32Basis){return common::fnv1a32c(s,h);}
constexpr uint32_t WeaponHash=fnv(WeaponTag);
std::vector<Piece> planFor(const std::vector<Node>&,mod::ImageBase image,const WornSet&,const std::string& weaponAt={});
size_t weapons(const std::vector<Node>&,mod::ImageBase image);   // this porter's weapon entities (direct children)
// One event per piece (an empty set is one event with total 0). item = helper hash; ref packs index (5 bits), total
// (5), ordinal (4) and the set's generation (16).
std::vector<ds::CargoEvent> encode(const WornSet&,uint16_t generation);
class WornReceiver {
public:
    std::optional<WornSet> feed(const ds::CargoEvent&);
    void reset(){pending_.clear();active_=false;}
private:
    WornSet pending_;bool active_=false;uint16_t generation_=0;uint8_t total_=0;
};
// Sends the set once it has held for Stable ms, at most once per MinGap ms, and again on every new connection.
class WornSender {
public:
    // Right after a load the porter shows gear he then hides for a few seconds (live: 7 pieces sent, then 2).
    static constexpr uint64_t Stable=5000,MinGap=1000;
    std::vector<ds::CargoEvent> observe(const std::optional<WornSet>& read,bool connected,uint64_t now);
    // The set goes out again at the next observe that has one (the looks that ride in front of it changed).
    void resend(){resend_=true;}
private:
    WornSet candidate_,sent_;uint64_t since_=0,lastSend_=0;bool haveCandidate_=false,haveSent_=false,wasConnected_=false,resend_=false;
    uint16_t generation_=0;
};
// Several mirrors, one per body, by key (the mod uses 0 for the partner and a player's id for another player). They
// share one Api and one budget: the game is asked for at most PerTick new entities a game-thread tick over all bodies,
// in the order listed (the caller lists the partner first), so the partner alone gets what a single Mirror gave him.
// A key that is no longer listed (the player left, the setting went off) has its copies removed and its mirror dropped.
// A listed key without a body, or whose body changed, has its copies removed as a single Mirror does. A body whose
// place cannot be read is left exactly as it is for this tick. A new world: every mirror forgets, none touches.
//
// What a body wears: the set that player sent (WornSet), copied from the matching pieces of this porter. Without a set
// `local` decides: true is the partner's rule (what this porter shows), false makes nothing until a set has arrived
// (another player has a save of their own, so this porter's gear says nothing about theirs).
//
// The porter's subtree is read through `nodes`. Key 0 reads it anew for every look, as the single Mirror did; all other
// keys share one reading, taken again when it is ReadEvery ticks old, so thirty bodies cost one read a second and not
// thirty. A mirror looks every Mirror::CheckEvery ticks, so two looks of one mirror never see the same reading.
struct Wearer {uint64_t key=0,body=0;std::optional<WornSet> worn;bool local=false;Places places;};   // places: a character body's (chargear.h)
struct Site {bool shown=false;puppet::Transform at;};
class Mirrors {
public:
    static constexpr unsigned PerTick=Mirror::PerTick,ReadEvery=Mirror::CheckEvery;
    using Look=std::function<std::optional<Site>(uint64_t body)>;   // is the body visible, and where; nothing: unreadable
    using Nodes=std::function<std::vector<Node>()>;                  // snapshot() of this porter
    Mirrors(Api api,Look look,Nodes nodes,mod::ImageBase image,std::function<void(const std::string&)> log)
        :api_(std::move(api)),look_(std::move(look)),nodes_(std::move(nodes)),image_(image),log_(std::move(log)){}
    // One game-thread tick with everybody who should wear gear now. world: the porter entity, never 0.
    void tick(uint64_t world,const std::vector<Wearer>&);
    void restoreBackpack(uint64_t porter){if(api_.restoreBackpack)api_.restoreBackpack(porter);}
    // The porter's own piece (Api::sourceState, sourceShow): nothing/no-op where the Api has none (the fake world).
    std::optional<std::pair<bool,bool>> sourceState(uint64_t source,uint64_t porter) const {return api_.sourceState?api_.sourceState(source,porter):std::nullopt;}
    void sourceShow(uint64_t source,uint64_t porter,bool on){if(api_.sourceShow)api_.sourceShow(source,porter,on);}
    // That key's copies removed now and its mirror dropped. world: the porter entity now (0: none); copies of another
    // world are forgotten, never touched.
    void remove(uint64_t key,uint64_t world);
    // The copies on that body removed now (its entity is about to go: a character body taken away), whoever wears them; the
    // mirror stays and makes them again on the next body it is given. world: the porter entity now.
    void removeBody(uint64_t body,uint64_t world);
    void clear();                    // every key's copies removed, whatever the world: only for tests and shutdown paths that know it is the same world
    std::vector<uint64_t> keys() const {std::vector<uint64_t> k;for(auto& [key,m]:mirrors_)k.push_back(key);return k;}
    // Where a weapon in a set hangs (planFor): "" off, a helper name, or WeaponHolster. Taken at the next look of each
    // mirror (a change replaces only the weapon's copy).
    void weaponAt(std::string at){weaponAt_=std::move(at);}
    // Every mirror holds (see Mirror::hold) from the next tick on.
    void hold(bool on){hold_=on;}
    void calm(bool on){calm_=on;}
    const std::string& weaponAt() const {return weaponAt_;}
    Mirror* of(uint64_t key){auto it=mirrors_.find(key);return it==mirrors_.end()?nullptr:it->second.get();}
    uint64_t copyAt(uint64_t key,const std::string& helper) const {auto it=mirrors_.find(key);return it==mirrors_.end()?0:it->second->copyAt(helper);}
    std::vector<std::string> helpers(uint64_t key) const {auto it=mirrors_.find(key);return it==mirrors_.end()?std::vector<std::string>{}:it->second->helpers();}
    std::vector<std::pair<uint64_t,uint64_t>> copies(uint64_t key) const {auto it=mirrors_.find(key);return it==mirrors_.end()?std::vector<std::pair<uint64_t,uint64_t>>{}:it->second->copies();}
    size_t size() const {return mirrors_.size();}
    size_t made() const {size_t n=0;for(auto& [key,m]:mirrors_)n+=m->made();return n;}   // copies that exist, all bodies
    size_t made(uint64_t key) const {auto it=mirrors_.find(key);return it==mirrors_.end()?0:it->second->made();}
    uint64_t reads() const {return reads_;}   // how often the porter's subtree was read
private:
    Api api_;Look look_;Nodes nodes_;mod::ImageBase image_;std::function<void(const std::string&)> log_;
    std::map<uint64_t,std::unique_ptr<Mirror>> mirrors_;
    std::vector<Node> shared_;uint64_t tick_=0,sharedAt_=0,sharedWorld_=0,reads_=0;bool haveShared_=false;
    std::string weaponAt_;bool unarmedNoted_=false,hold_=false,calm_=false;
};
// Signature-checked native calls (Windows); throws elsewhere or when the pinned image differs.
Api nativeApi(discovery::Sampler&,std::function<void(const std::string&)> log={});
}
