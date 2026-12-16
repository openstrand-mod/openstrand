#pragma once
// What other players hold in their hands (config key `others_held`, with `others_gear`; the native writes behind
// `others_held_apply`; game_offsets.md, "Held items and weapons on other players' bodies"). Each game reads what its own
// porter holds in each hand and sends it in front of the gear set; a receiver hangs a cutscene prop of the same kind on the
// hand of the body it made for that player.
//
// What the porter holds. Every weapon, grenade and hand tool is a DSWeaponEntity, a direct child of the porter on a named
// helper (gear.h, WeaponVtable). The weapon system hangs the drawn one on `MTP_R_Hand_a..c` or `MTP_L_Hand_a..c` (the game's
// own AttachTo, 0x2911300, from the equip function 0x27abce0 and the grenade state machine 0x28827f0) and keeps the others
// hidden on the backpack's hangers (`HLP_Weapon...`). The held item is the visible weapon entity whose mover's helper names
// a hand; its resource path (ds/entities/weapons/NAME, read through the entity's resource reference at +0x58) names the
// item.
//
// What is drawn. A copy of the game's own DSWeaponEntity crashes the game (its update reads a weapon instance a copy does
// not have, 0x142933FA6), and re-typing the item's resource to make a plain entity of it (the partner's "held clone") changes
// the game's own objects for one call: neither is done. Eight weapons have a cutscene prop of the same model
// (ds/entities/cinematics/demo_*, a DSControlledEntity made by a spawner from its path and GUID; the prop table below), the
// other guns get the prop of their class (a gun for a gun), the tools (ladder, PCC, climbing anchor ...) get none: a gun in
// place of a ladder would mislead. Hanging the prop on the hand, and making it, are native calls; they run only with
// `others_held_apply` (off until a live run has shown them), pinned and checked before the first call.
//
// The wire: one event of the gear state's type (7), after the looks event when there is one, in front of the gear set:
// item = right code | right class << 8 | left code << 16 | left class << 24, ref = 2^33 (the mark; the looks event's is
// 2^32). The gear receiver never sees it. A code is the item's place in Cores (1..), or Other with the class.
//
// The design and the prop table are from Stranded Together (TrollTaylor/stranded-together@937adbe, native/mod/
// partner_gear.cpp, native/mod/held_rules.hpp, native/mod/partner_holo.cpp, docs/real-partner-body.md sections 17 and 31);
// the addresses were checked in the RE atlas and the executable. Everything here is game-free except nativeApi (Windows).
#include "entityspawn.h"
#include "gear.h"
#include "discovery.h"
#include "../core/core.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::held {
constexpr uint8_t WireType=7;                 // gear::GearWireType (static_assert in held.cpp)
constexpr uint64_t WireMark=2ull<<32;         // the ref's high word: looks have 1
// The game's spawner, prop and removal calls (RVAs): the spawner's are entityspawn.h's (this file keeps their names), the
// prop's (hang it on a hand, show it) are pinned in held.cpp. RemoveEntity is bosstrap.h's.
constexpr uint64_t CreateSpawner=entityspawn::CreateSpawner,StartSpawner=entityspawn::StartSpawner,RealizeSpawner=entityspawn::RealizeSpawner,
    CancelSpawner=entityspawn::CancelSpawner,StrCtor=entityspawn::StrCtor,StrDtor=entityspawn::StrDtor,AttachToParent=0x234ceb0,SetVisible=0x2361e90,
    SpawnerVtable=entityspawn::SpawnerVtable,StreamManagerVtable=entityspawn::StreamManagerVtable,SpawnerCtorStore=entityspawn::SpawnerCtorStore;
enum Hand:uint8_t {Right=0,Left=1,Hands=2};
enum class Class:uint8_t {Unknown=0,Handgun,LongGun,Launcher,Grenade,Maser,Tool};
constexpr uint8_t Other=0xfe;                 // a code: an item that is not in Cores, with its class
constexpr const char* CorePrefix="ds/entities/weapons/";
// The weapon cores that have a place on the wire (the path after CorePrefix). Appending is a wire change, reordering breaks it.
// prop: the film prop of that model (a Prop index) or -1; exact: the prop is the item's own model.
struct Core {const char* name;Class cls;int8_t prop;bool exact;};
const Core* cores(size_t& n);
// The film props (ds/entities/cinematics, DSControlledEntityResource): path and GUID text of the resource.
enum PropId:int8_t {PropNone=-1,PropAssaultRifle=0,PropBloodGrenade,PropElectricGrenade,PropGrenade,PropSmokeGrenade,PropMultiRod,PropHandgun,PropShotgun,PropCount};
struct Prop {const char* key;const char* path;const char* guid;};
const Prop& prop(int id);
// The GUID text as the game holds it in memory (the first three fields little-endian); false: not 36 characters of hex and dashes.
bool parseGuid(const char* text,uint8_t (&out)[16]);
// ---- What an item is ----
struct Item {
    uint8_t code=0,cls=0;   // code 0: nothing in the hand
    bool operator==(const Item& o) const {return code==o.code&&cls==o.cls;}
    bool operator!=(const Item& o) const {return !(*this==o);}
};
using Held=std::array<Item,Hands>;
// The item a weapon resource path names: a core of the table, any other grenade (Other, Grenade), or nothing (a path that is
// not a held weapon: projectiles, parameter sets, anything outside CorePrefix).
Item classify(const std::string& path);
Class classOf(const Item&);
const char* className(Class);
std::string describe(const Item&);          // "assault_rifle (long gun)", "grenade (other)", "-"
// The prop an item is drawn as: its core's own, else with `fallback` the prop of its class (handgun and maser gun the
// handgun, long gun and launcher the rifle, grenade the grenade), else PropNone (tools, unknown).
int propFor(const Item&,bool fallback);
// Which hand a helper name is: MTP_R_Hand_a..c right, MTP_L_Hand_a..c left; -1 for any other helper (a hanger).
int handOf(const std::string& helper);
// The helper a prop hangs on for a hand: MTP_R_Hand_a / MTP_L_Hand_a, where the game hangs the real weapon.
const char* handHelper(int hand);
// ---- Reading this porter ----
// The visible DSWeaponEntity children of the porter whose helper is a hand's, by hand; the first one found in a hand holds it.
// corePath gives an entity's resource path ("": unreadable).
Held read(const std::vector<gear::Node>& nodes,mod::ImageBase image,const std::function<std::string(uint64_t entity)>& corePath);
// One row per DSWeaponEntity among the children (lab verb "gear 10"): entity, helper, hand, visible, path, item.
std::vector<std::string> describeWeapons(const std::vector<gear::Node>& nodes,mod::ImageBase image,const std::function<std::string(uint64_t entity)>& corePath);
// The porter's weapon entities among his direct children, with the vtable, flags, mover and helper (the first level of gear::snapshot, read cheaply
// enough to run four times a second: one read of the list, the whole block only of a weapon).
// Nothing: the porter's list cannot be read (a torn or moved entity).
std::optional<std::vector<gear::Node>> weapons(const discovery::Sampler&,uint64_t porter);
// An entity's resource path through its resource reference (entity +0x58 -> handle -> entry; the entry's String at +0x0), ""
// when any link does not check out. Paths are at most 96 characters of printable ASCII.
constexpr uint64_t ResourceRef=0x58,EntryString=0x0,EntryGuid=0x10,EntryObject=0x20;
constexpr unsigned MaxPath=96;
std::string resourcePath(const discovery::Sampler&,uint64_t entity);
// ---- The wire ----
ds::CargoEvent encode(const Held&);
bool isHeld(const ds::CargoEvent&);                  // the marked event
std::optional<Held> decode(const ds::CargoEvent&);   // nothing: not a held event, or a code or class outside the table
// A change is sent only after it has held for Stable ms (a hand changes item through an empty moment, and a grenade is
// hidden and shown again as it is thrown), at most every MinGap ms, and again with `resend`.
class Sender {
public:
    static constexpr uint64_t Stable=150,MinGap=250;
    // True when the held state should go out now (changed and held, or `resend`).
    bool due(const std::optional<Held>& read,uint64_t now,bool resend=false);
    const std::optional<Held>& sent() const {return sent_;}
private:
    std::optional<Held> candidate_,sent_;uint64_t since_=0,lastSend_=0;bool sentOnce_=false;
};
// ---- Props on bodies ----
// The game's side, one function each (all on the game thread). A token stands for a prop being made (the spawner); the
// entity exists once Poll says Ready.
using Poll=entityspawn::Poll;
struct Api {
    std::function<uint64_t(const Prop&,const puppet::Transform& at)> begin;   // 0: refused, nothing was started
    std::function<Poll(uint64_t token,uint64_t& entity)> poll;
    std::function<bool(uint64_t entity,uint64_t body,const std::string& helper)> attach;
    std::function<void(uint64_t entity,bool shown)> visible;
    std::function<void(uint64_t token,uint64_t entity)> end;                  // removes the prop (or cancels the load) and lets the token go
    std::function<bool(uint64_t entity)> alive;                               // still the entity we made
    std::function<void()> forgetWorld;                                       // discard identities without native calls
};
// Local, bounded use of the same native spawner without a parent body.
struct AssetCommand {
    bool drop = false;
    std::string path, guid;
    puppet::Transform at;
};
std::optional<AssetCommand> parseAssetCommand(const std::string& line, const std::string& stamp);
class AssetSpawn {
public:
    static constexpr uint64_t TimeoutMs = 15000;
    explicit AssetSpawn(Api api) : api_(std::move(api)) {}
    bool begin(const AssetCommand&, uint64_t now);
    bool busy() const { return token_ != 0; }
    uint64_t entity() const { return entity_; }
    enum class Step { Idle, Loading, Realized, Lost, Failed, TimedOut };
    Step tick(uint64_t now);
    void drop();
private:
    Api api_;
    uint64_t token_ = 0, entity_ = 0, startedAt_ = 0;
};
struct Counters {unsigned begun=0,attached=0,ended=0,failed=0,timeouts=0,lost=0;};
// One hand of one body.
class Slot {
public:
    static constexpr uint64_t LoadTimeoutMs=15000,RetryMs=30000;
    // body 0 or want PropNone: nothing is wanted. at: where a new prop is made before it is attached. budget (optional):
    // how many props the game may be asked for now; counted down for every one asked for.
    void step(uint64_t key,int hand,uint64_t body,int want,bool shown,const puppet::Transform& at,Api&,uint64_t now,unsigned* budget,
        const std::function<void(const std::string&)>& log,Counters&);
    // Removes what is there (the body is going or the setting went off).
    void clear(Api&,Counters&);
    // Forgets what is there without touching it (a new world: the old entities were replaced).
    void forget(){*this=Slot{};}
    int have() const {return has_;}
    uint64_t entity() const {return entity_;}
    bool ready() const {return state_==State::Ready;}
private:
    enum class State:uint8_t {Idle,Loading,Ready};
    State state_=State::Idle;int has_=-1;uint64_t token_=0,entity_=0,body_=0,startedAt_=0,retryAt_=0;bool shown_=false;
};
struct Wearer {uint64_t key=0,body=0;std::optional<Held> held;};
// Several bodies, by player key; at most PerTick props are asked of the game a tick over all of them.
class Hangers {
public:
    static constexpr unsigned PerTick=1;
    using Look=std::function<std::optional<gear::Site>(uint64_t body)>;
    Hangers(Api api,Look look,bool fallback,std::function<void(const std::string&)> log):api_(std::move(api)),look_(std::move(look)),fallback_(fallback),log_(std::move(log)){}
    // One game-thread tick. world: the porter entity (a new one means a new world: everything is forgotten, none touched).
    // A key no longer listed, or whose body changed, has its props removed.
    void tick(uint64_t world,const std::vector<Wearer>&,uint64_t now);
    void clear();                       // every prop removed now
    size_t props() const;               // props that exist
    size_t size() const {return bodies_.size();}
    const Counters& counters() const {return n_;}
    int have(uint64_t key,int hand) const {auto it=bodies_.find(key);return it==bodies_.end()?-1:it->second.slots[hand].have();}
    uint64_t entity(uint64_t key,int hand) const {auto it=bodies_.find(key);return it==bodies_.end()?0:it->second.slots[hand].entity();}
private:
    struct Body {uint64_t body=0;std::array<Slot,Hands> slots;};
    Api api_;Look look_;bool fallback_;std::function<void(const std::string&)> log_;
    std::map<uint64_t,Body> bodies_;uint64_t world_=0;Counters n_;
};
// What a spawner made for a prop must be undone with: the steps the partner's teardown takes (partner_holo.cpp RemoveSteps).
// realized: Realize has run (the entity exists); alive: that entity is still the one we made; loaded: the load finished.
using Teardown=entityspawn::Teardown;
// release: our one reference to the spawner may be let go afterwards (false: the entity may still be referenced; both leak).
inline Teardown teardownPlan(bool realized,bool alive,bool loaded,bool canRemove,bool* release){return entityspawn::teardownPlan(realized,alive,loaded,canRemove,release);}
// Windows only: the pinned calls (refused when the bytes differ). `porter` gives this game's porter entity now (0: none),
// whose resource reference holds the streaming manager.
Api nativeApi(discovery::Sampler&,std::function<uint64_t()> porter,std::function<void(const std::string&)> log={});
}
