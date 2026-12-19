#pragma once
// Enemy puppets frozen, placed and given back over the game's own calls (docs/reference/features/enemies.md "Puppets"). In a game that does not
// hold a member (authority.h), its copy is a puppet: until now its AI was asleep and it slid in its standing pose (research/multi-sam-authority.md).
// A frozen puppet is held by the game's own Occupied message (the sequence hold the game uses for a MULE in a scripted scene: the AI and the weapon
// switch off, the actor stays where it is put), placed at the authority's place every look (the transform set within 2 m, the actor teleport
// beyond it, at most twice a second), its joints written from the authority's pose stream (enemypose.h, the animation worker threads' Board), and
// given back by the lease rules (enemypuppet_rules.h) when the frames stop, the copy leaves its range, a cutscene ends or this game takes the member.
// An unloaded copy has no entity to freeze: it is parked at the authority's place (the game's far placement) and put back when the frames stop.
//
// Fleet follows many members at once: a slot book keeps the nearest few (interest and a cap, for N players), a cutscene holds all of them.
// The rules are enemypuppet_rules.h; this is the engine that applies them through Ops, so a game-free test runs it over fake copies and the native
// Ops (Windows) are the calls themselves, pinned by their bytes.
//
// Ported from Stranded Together (TrollTaylor, pinned commit 937adbe: native/mod/enemy_sync.cpp FreezeCopy, UnfreezeCopy, PostRelease, ReleaseMirror,
// ActorPlaceFar, RestoreWeapon, the mirror driver and its lease loop). Static only: nothing here has run in OpenStrand.
#include "codepins.h"
#include "discovery.h"
#include "enemypuppet_rules.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
namespace mod::enemypuppet {
using Vec3=std::array<double,3>;   // the entity's own axes as the game stores them (x, y, z: enemy_poses.h)
// The copy as the game has it now.
struct View {
    bool realized=false;           // actor in use, entity known
    bool dead=false;               // +0xea0 3 or 5
    bool hidden=false,asleep=false;// +0x88 bits 0 / 1
    bool occupied=false;           // +0xea4 bit 14
    bool required=false;           // +0xea4 bit 13
    bool inVehicle=false;
    Vec3 pos{};float yaw=0;
    uint32_t state=0,flags88=0;
    uint8_t weapon=0;              // the weapon component's flag (+0x268)
};
struct Ops {
    std::function<View()> view;
    std::function<bool(bool occupied)> postOccupied;           // MsgGameActorSequenceOccupied{flag}
    std::function<bool(bool required)> postRequired;           // MsgGameActorSequenceRequired{flag} (only Required{0}: after a freeze that found bit 13 clear)
    std::function<bool(const Vec3&,float yaw,bool teleport)> place;   // set the transform (vt+0x10 and SetWorldTransform), or the actor teleport
    std::function<bool(bool hidden)> setHidden;                // vt+0x48
    std::function<bool(bool asleep)> setAsleep;                // vt+0x50
    std::function<bool(uint8_t)> writeWeapon;                  // the weapon flag
    std::function<bool(const Vec3&,float yaw)> farPlace;       // an unloaded copy: vt+0x40 with the bytes +0xd0..+0x10b put back
};
// The newest frame of the member's authority.
struct Frame {
    bool have=false;
    double ageMs=-1;
    Vec3 pos{};float yaw=0;
    bool realized=true,hidden=false,dead=false;
};
struct Env {
    double now=0;
    bool hold=false;               // a cutscene (CutsceneHold)
    bool off=false;                // the world, the link or the switch: give everything back
    bool mine=false;               // this game holds the member
    bool ownerDown=false;
    double distM=0;                // this game's porter to the copy
    double ownerSamM=-1,ownerFarM=0;
    bool interested=true,slotFree=true;
    bool hideWhenOwnerHidden=false;   // the authority's copy is hidden: ours is hidden and asleep when given back (off by default)
    bool noPlace=false;               // the pose stream places the copy (enemyAnimPlaces): the lease and the freeze apply, the placing does not
    bool farOnly=false;               // an unloaded copy beyond the slot book: only the far placement applies
};
struct Counters {uint64_t freezes=0,releases=0,forgotten=0,places=0,teleports=0,holds=0,refusals=0,farPlaces=0,farRestores=0,weaponRestores=0,failed=0;};
enum class Act : uint8_t { None, Froze, Placed, Held, Released, Forgot, FarPlaced, FarRestored };
struct Out {Act act=Act::None;Refusal refusal=Refusal::Ok;Lease lease=Lease::None;};
// One member's copy.
class Puppet {
public:
    Puppet(Ops,std::function<void(const std::string&)> log,std::string name="");
    void bind(Ops o){ops_=std::move(o);}   // the copy's calls this look (its actor may have been made again)
    Out step(const Frame&,const Env&);
    bool frozen() const {return frozen_;}
    // Let go without a state check (the actor is gone, or this game's own area changed): posts nothing.
    void forget(const char* why);
    const Counters& counters() const {return counters_;}
    const View& lastView() const {return v_;}
private:
    void release(const Frame&,const Env&,Lease why);
    void restoreWeapon();
    Ops ops_;std::function<void(const std::string&)> log_;std::string name_;
    Counters counters_;View v_;
    bool frozen_=false,bit13Pre_=false,weHid_=false;uint8_t weaponPre_=0;
    double lastTeleport_=-1e18,retryUntil_=-1e18,lastFar_=-1e18;
    double teleports_[bossmirror::NotHoldTeleports]={-1e18,-1e18,-1e18};unsigned tHead_=0;
    std::optional<Vec3> farOriginal_;float farOriginalYaw_=0;
};
// What the fleet knows of one member this look.
struct Member {
    uint64_t key=0;
    Frame frame;
    double distM=-1;               // this game's porter to the copy (-1 unknown)
    bool noPlace=false;            // placed by the pose stream
    bool loaded=true;              // the copy is realized here (an unloaded one is only parked: FleetEnv::farReachM)
    bool mine=false;               // this game holds it
    bool ownerDown=false;
    double ownerSamM=-1;
};
struct FleetEnv {
    double now=0;
    bool cutscene=false;           // a cutscene plays here (the hold starts at once and ends 2 s after)
    bool off=false;
    unsigned cap=SlotsDefault;
    double ownerFarM=0;
    bool hideWhenOwnerHidden=false;
    double farReachM=500;          // an unloaded copy within this of this game's porter is parked at its authority's place
    unsigned farCap=32;            // at most this many parked per look
};
// Many puppets. opsFor(key) gives the member's ops (nullopt: its actor is not known here).
class Fleet {
public:
    using OpsFor=std::function<std::optional<Ops>(uint64_t key)>;
    Fleet(OpsFor,std::function<void(const std::string&)> log);
    // One look at every member. A member not listed is forgotten (nothing posted: its actor may be gone).
    void tick(const std::vector<Member>&,const FleetEnv&);
    // Give every frozen copy back (when the hold allows) and forget them.
    void releaseAll(double now,const char* why);
    unsigned frozen() const;
    bool frozen(uint64_t key) const;
    unsigned followed() const {return slots_.used();}
    const Counters& counters() const {return total_;}
    const Puppet* find(uint64_t key) const {auto it=p_.find(key);return it==p_.end()?nullptr:&it->second.puppet;}
    int lastHold() const {return hold_;}
private:
    struct Entry {Puppet puppet;};
    OpsFor opsFor_;std::function<void(const std::string&)> log_;
    std::map<uint64_t,Entry> p_;Slots slots_;CutsceneHold hold_state_;int hold_=0;Counters total_;
    void add(const Counters&);
};
// The native Ops for one MULE actor (Windows): the pinned calls of enemypuppet_layout.h and boss_layout.h on the actor `actor` with its entity
// `entity`. Throws when this build differs or the actor is not a MULE's. Elsewhere it throws.
Ops nativeOps(discovery::Sampler&,uint64_t actor,uint64_t entity);
// The pins nativeOps checks first (each call's entry, and the weapon's Occupied handler that sets the flag): the pinned build's
// bytes, and the Xbox app's own where it compiles them otherwise.
const codepins::Table& nativePins();
// The copy as the game has it now; View{} (not realized) when the actor is not a MULE's. Windows only.
View nativeView(discovery::Sampler&,uint64_t actor,uint64_t entity);
}
