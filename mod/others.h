#pragma once
// Others: more remote players than the one partner, presence only. Each other player has a 64-bit id (given by
// the server, crowd.h) and a body of its own (an OwnBody driven by a Double, double.h). Nothing of the two-player layer
// that changes the world exists for them: no cargo put down or picked up, structures, enemies, orders, story, vehicles.
// What is only shown can be: the gear a player wears and the cases a player carries (Settings::gear, Settings::carry),
// from the same reliable events the partner path uses, kept per player and drawn on that player's body.
//
// Parts, all game-free:
//   Body, Bodies   one more Sam and a keyed set of them (also what the lab command `crowd N` uses);
//   Players        what the mod asks of the other players; Crowd (crowd.h) is the one that answers;
//   wearers, carriers   who wears what and whose cases are drawn, for gear::Mirrors and stack::Stacks.
// Nothing here opens a socket.
#include "../core/core.h"
#include "double.h"
#include "nametag.h"
#include "gear.h"
#include "looks.h"
#include "charwire.h"
#include "held.h"
#include "gearlook.h"
#include "carry_visual.h"
#include "carry_place.h"
#include "cargo_stack.h"
#include <array>
#include <optional>
#include <utility>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::others {
constexpr size_t MaxOthers=32;            // the most sessions (config `others` is capped here)
constexpr uint64_t MakeEveryMs=300;       // one new body at a time: making one takes the game a while

// ---- Bodies ---------------------------------------------------------------------------------------------------------
// What the game side gives for one more Sam. own: how a body is made, dressed, parked and removed. drive: the calls that
// move it; `find` is replaced (the Double drives this body, never the game's resident double). settle: optional, after
// every drive of a body that exists (the mod keeps the body's inventory component quiet there).
struct BodyParts {
    puppet::OwnBodyApi own;puppet::DoubleApi drive;
    std::function<void(uint64_t body,uint64_t porter,uint64_t now)> settle;
};
class Body {
public:
    Body(BodyParts parts,std::function<void(const std::string&)> log);
    Body(const Body&)=delete;Body& operator=(const Body&)=delete;
    // One game-thread tick. The body is made when the porter's world allows it (once per world: OwnBody) and mayMake
    // says so, then driven to goal with that speed, those actions and that animation sample. goal==nullptr: hidden and
    // asleep where it stands, still the mod's (no new acquire when it is shown again). Returns the body's entity, 0
    // while there is none.
    // budget: no other heavy game call ran this tick (Bodies::drive). One heavy call per body tick at most: a step of making
    // the body (OwnBody) or the first acquire of the porter's animation network for it (the Double's upgrade), never both.
    uint64_t tick(const puppet::Anchor& porter,const puppet::Transform* goal,const ds::Animation* sample,bool fresh,double speed,uint32_t actions,uint64_t now,bool mayMake=true,bool freeze=false,bool grace=false,bool event=false,bool budget=true);
    void world(const puppet::Anchor& porter); // forget a lost world's body before even an unwanted/frozen tick
    uint64_t creations() const {return creations_;}   // entities the game made for this body (one per world)
    void remove();                          // handed back and removed by the game
    uint64_t entity() const {return entity_;}
    bool givenUp() const {return own_.exhausted();}
    // Creation refused too often, or the last placement failed: the body is missing for now and tried again (retry.h).
    bool troubled() const {return own_.exhausted()||drive_.failing();}
    unsigned takeFailures(){return own_.takeRefusals()+drive_.takeFailures();}   // new failures since the last call
    void retryNow(){own_.retryNow();drive_.retryNow();}                          // the world was reloaded under the same porter
    void force(unsigned place,unsigned create){if(place)drive_.forceFail(place);if(create){own_.forceRefuse(create);if(entity_)remove();}}   // lab: a made body is removed (the way a body goes away) so that the next creation is the refused one
    bool driving() const {return drive_.stage()==puppet::Double::Stage::Driving;}
    bool follow(const puppet::Transform& at){return entity_&&drive_.follow(at);}   // between the ticks (Double::follow)
    bool heavy() const {return heavy_;}     // the last tick made a heavy game call
private:
    std::function<void(uint64_t,uint64_t,uint64_t)> settle_;uint64_t entity_=0,porter_=0,creations_=0;bool heavy_=false;
    puppet::OwnBody own_;puppet::Double drive_;
};
// What one body is to do this tick. The pointers must stay valid until drive() returns.
// freeze: keep the existing body untouched in its current pose (Photo Mode / resume grace); grace: do not false-yield
// in Double::drive() while the engine's movers unpause.
struct Want {uint64_t key=0;const puppet::Transform* goal=nullptr;const ds::Animation* sample=nullptr;bool fresh=false;double speed=0;uint32_t actions=0;bool freeze=false;bool grace=false;};
// A set of bodies by key (a player id, or an index for the crowd). drive(): a body whose key is no longer wanted is
// removed; a wanted key without a body gets one; every body is driven with its own Want and nothing else. The game is
// asked for at most one new entity every MakeEveryMs, also when a new world needs every body made again, and at most one
// heavy call is made per drive() over all bodies (Body::tick budget).
class Bodies {
public:
    using Make=std::function<std::unique_ptr<Body>(uint64_t key)>;
    explicit Bodies(Make make):make_(std::move(make)){}
    bool available() const {return bool(make_);}
    static constexpr unsigned QuietTicks=100;   // about 5 s of play after an event before a new body (issue #10: a remake too soon crashed)
    void event(bool active){event_=active;} // for a caller whose crowd planner invokes drive()
    void drive(const std::vector<Want>& wants,const puppet::Anchor& porter,uint64_t now,bool event=false);
    size_t size() const {return bodies_.size();}
    std::vector<uint64_t> keys() const {std::vector<uint64_t> out;out.reserve(bodies_.size());for(const auto& [k,b]:bodies_)out.push_back(k);return out;}
    uint64_t entity(uint64_t key) const {auto it=bodies_.find(key);return it==bodies_.end()?0:it->second->entity();}
    bool follow(uint64_t key,const puppet::Transform& at){auto it=bodies_.find(key);return it!=bodies_.end()&&it->second->follow(at);}
    size_t made() const {return made_;}           // bodies that exist in the game, as of the last drive()
    size_t driving() const {return driving_;}
    size_t givenUp() const {return givenUp_;}
    size_t troubled() const {return troubled_;}   // bodies missing for now (creation refused, or the placement failed), as of the last drive()
    // New failures of any body since the last call (each said once in the log by its body).
    unsigned takeFailures(){return std::exchange(failures_,0u);}
    // The loaded world, as the caller knows it (cutfollow nativeWorld: 0 while loading or in the title, nothing when unreadable).
    // A world that was gone for a moment and came back under the same porter pointer is a new world: every failed body is tried again at once.
    void loaded(std::optional<uint64_t> world);
    // Lab: the next `place` placements and `create` creations of the bodies that exist, and of the next body made, fail.
    void force(unsigned place,unsigned create);
    uint64_t makes() const {return makes_;}       // entities the game was asked for and made
    uint64_t removes() const {return removes_;}
private:
    Make make_;std::map<uint64_t,std::unique_ptr<Body>> bodies_;uint64_t madeAt_=0,makes_=0,removes_=0;bool madeOnce_=false,event_=false;unsigned quiet_=QuietTicks;
    size_t made_=0,driving_=0,givenUp_=0,troubled_=0;unsigned failures_=0,forcePlace_=0,forceCreate_=0;uint64_t world_=0;bool gap_=true;
};

// ---- The players ----------------------------------------------------------------------------------------------------
// This porter, once per game-thread tick. jumped: this sample is a jump (the provider's teleport flag on the tick it
// rose); it is kept until a presence update carrying it has gone out.
struct Local {ds::State state;bool available=false,gated=true,jumped=false;uint64_t sampledAt=0;uint32_t area=0;};   // area: the map he is in (0: not known)
struct Settings {
    uint64_t self=0;                     // this player's id on the link; nonzero
    size_t cap=0;                        // the most other players at once; 0 = off
    std::array<uint8_t,16> build{};      // the adapter's wire identity (identity.h), bytes 16..31 of every datagram
    std::string nickname;
    uint32_t delayMs=120;
    // The reliable events others take besides the name (everything else is acknowledged and dropped):
    bool held=false;                     // with gear: what a player holds (held.h) rides behind the looks, and is shown
    bool outfit=false;                   // with gear: how a player looks (looks.h) rides in front of the gear set, and is shown
    bool gearLooks=false;                // with gear: how each piece looks and the BB (gearlook.h) ride in front of the gear set, and are shown
    bool gear=false;                     // type 7: what a player wears (gear.h). Also: this porter's set is sent
    bool characters=false;               // with gear: which character a player is (charwire.h) rides first in the gear blob, and is shown; this porter's pick is sent
    bool carry=false;                    // types 6 and 16: what a player carries and where each case sits
                                         // (carry_visual.h, carry_place.h). Also: this porter's are sent
};
// One other player for this game-thread tick. visible: connected, fresh enough and not in a private room or cutscene
// (the core's rule) and this game is not gated; otherwise the body is hidden.
struct Shown {
    uint64_t id=0;bool connected=false,visible=false;ds::Render render;std::string name;
    std::optional<ds::AnimationShown> animation;   // the sample due now, when one is
    // The latest complete sets that player sent (none: nothing has arrived, or the setting is off). What is carried is
    // forgotten when the session drops; what is worn stays until another set arrives.
    std::optional<gear::WornSet> worn;
    std::optional<held::Held> held;       // what that player holds in each hand (held.h): rides with the gear set
    std::optional<gearlook::Looks> gearLooks;   // how his gear looks and his BB (gearlook.h): rides with the gear set; none: nothing arrived
    std::optional<looks::Looks> outfit;   // how that player's Sam looks (suit colour, exos variation, cap, glasses): rides with the gear set
    std::optional<uint8_t> character;     // the character that player chose (charwire.h, the table's id): rides first with the gear set; none: nothing arrived (drawn as Sam)
    std::optional<carry::Summary> carried;
    std::optional<std::vector<carryplace::Placed>> places;
};
// How a body shows a player: where it stands, how fast, which of the game's own poses.
struct Drive {bool shown=false;puppet::Transform goal;double speed=0;uint32_t actions=0;bool mirror=false;};
Drive drive(const Shown&,bool poses=true);
// The Wants for these players, one each, in the same order (a hidden player's has no goal). plan keeps what the Wants
// point at. show=false: nobody is shown (a local game event). animation=false: no controls are mirrored.
struct Plan {std::vector<Drive> drives;std::vector<std::optional<ds::Animation>> samples;std::vector<Want> wants;};
void plan(const std::vector<Shown>&,bool show,bool poses,bool animation,Plan&);
// The labels for these players (nametag.h, Tags): one for every player whose body exists, keyed by the player's id, with
// the name that player sent ("Porter" until one has arrived). Whether a label is shown is the body's affair: Tags asks
// where the body is and draws nothing over a hidden one.
// bodyFallback: a body for a player who has no Sam body here (0: none): the character body he is drawn as (a name over a character that
// stands in for his Sam), so his name is not missing while only that body exists.
std::vector<nametag::Named> labels(const std::vector<Shown>&,const class Bodies&,const std::function<uint64_t(uint64_t)>& bodyFallback={});
// Who wears gear (gear.h, Mirrors): one wearer for every player whose body exists, keyed by the player's id, with the
// set that player sent. Without a set nothing is made for that body: this porter's gear says nothing about a player
// with a save of their own. Whether the copies show is the body's affair (Mirrors asks whether the body is visible).
// drawnAs: the character body a player is drawn as (0: none): he wears it there while his Sam body is away (a menu or a scene took it,
// and it is made again only seconds after).
std::vector<gear::Wearer> wearers(const std::vector<Shown>&,const class Bodies&,const std::function<uint64_t(uint64_t id)>& drawnAs={});
// A body that still wears copies when its player has left (or is no longer listed): the copies come off first. Given
// the keys that wear copies now, returns those whose player is not in `shown`, and keeps each one's body for this tick,
// hidden (a Want without a goal). The caller removes those keys' copies now; next tick they wear nothing and their
// bodies go. So the game is asked to remove a body's attached copies one tick before the body itself, never after.
std::vector<uint64_t> undress(const std::vector<Shown>&,const std::vector<uint64_t>& dressed,Plan&);
// Whose carried cases are drawn (cargo_stack.h, Stacks). A full backpack is up to 24 meshes, so only the nearest few
// players get theirs: CarriersAtOnce by default, at most MaxCarriers (config others_carry: 8 in a release build, every
// player in the lab, for a crowd of stand-ins with a few cases each). A player who has them keeps them until another is
// KeepMetres nearer (nametag.h), so two at about the same distance do not swap every tick.
constexpr size_t CarriersAtOnce=4,MaxCarriers=MaxOthers;
class Nearest {
public:
    // Which of these (key, distance) are among the `limit` nearest, a holder counted KeepMetres nearer; remembers them.
    std::vector<bool> choose(const std::vector<std::pair<uint64_t,double>>&,size_t limit);
    bool holds(uint64_t key) const {return held_.count(key)!=0;}
private:
    std::set<uint64_t> held_;
};
// One player's cases: on `pack`, the copy of the backpack that player's body wears. placed: where each case sits
// relative to it, as that player's game measured it (then `items` are those cases, hips and arms included); without
// it `items` are the backpack's cases from the summary, packed by the stack's layout.
struct Carrier {uint64_t key=0,body=0,pack=0;std::vector<stack::Item> items;std::optional<std::vector<puppet::Transform>> placed;};
// The carriers among these players: connected, visible, with a body, with a copy of the backpack on it (pack(id), 0:
// none; without one there is nothing to hang the cases on) and carrying something; of those the `limit` nearest to
// `viewer` (this porter, in the wire's axes; without it, as listed). show=false (a local game event): nobody.
std::vector<Carrier> carriers(const std::vector<Shown>&,const class Bodies&,const std::function<uint64_t(uint64_t id)>& pack,bool show,
                              const std::array<double,3>* viewer,size_t limit,Nearest&,const std::function<uint64_t(uint64_t id)>& drawnAs={});
struct Counters {
    uint64_t sent=0,received=0,accepted=0;
    uint64_t unknown=0;        // from an id that has not entered
    uint64_t malformed=0;      // not a datagram of the presence core (size)
    uint64_t foreignBuild=0;   // another adapter identity
    uint64_t kind=0;           // a kind others never carry (environment, enemies)
    uint64_t refused=0;        // refused by the session's core
    uint64_t full=0;           // entered over the cap
    uint64_t events=0;         // reliable events others do not take: acknowledged and dropped
    uint64_t gear=0,carried=0; // complete sets taken: what a player wears; what a player carries or where it sits
};
// What the mod asks of the other players: Crowd (crowd.h), one broadcast client for everybody. The bodies, labels,
// gear and cases (Bodies, plan, labels, wearers, carriers) take the Shown it gives.
class Players {
public:
    virtual ~Players()=default;
    // local: before tick and frame of the same game-thread tick. tick: the network thread's pass. animation: this
    // porter's controls (rose = the pulses since the previous call); true when any was sent. frame: every player as
    // shown now, by id.
    virtual void local(const Local&)=0;
    virtual void tick(uint64_t nowMs)=0;
    virtual bool animation(const ds::Animation&,uint64_t nowMs)=0;
    // What this porter wears and carries, whenever the mod has read it again (nothing: the read failed); `placed` only
    // on the passes that measured the places. Without Settings::gear / Settings::carry nothing is sent. Returns the
    // events queued.
    virtual size_t wears(const std::optional<gear::WornSet>&,uint64_t nowMs)=0;
    // This porter's looks (looks.h), read whenever the gear is; they go with the next gear set when they have held still.
    virtual void outfits(const std::optional<looks::Looks>&,uint64_t nowMs)=0;
    // This porter's held items (held.h): a change that held still goes out with the next gear set (the next `wears`).
    // True when one is due, which the caller follows with `wears` at once.
    virtual bool helds(const std::optional<held::Held>&,uint64_t nowMs)=0;
    // This porter's gear looks and BB (gearlook.h), read whenever the gear is; they go with the next gear set when they have held still.
    virtual void gearLooks(const std::optional<gearlook::Looks>&,uint64_t nowMs){(void)nowMs;}
    // This porter's character (charwire.h; the table's id, Sam's when nothing else is chosen): it goes first in the next gear set, and a
    // change goes out at once with the set (the next `wears`). Nothing is sent without Settings::characters.
    virtual void character(uint8_t id,uint64_t nowMs){(void)id;(void)nowMs;}
    virtual size_t carries(const std::optional<carry::Summary>&,const std::optional<std::vector<carryplace::Placed>>&,uint64_t nowMs)=0;
    virtual std::optional<std::array<double,3>> here() const=0;   // this porter (wire axes)
    virtual std::vector<Shown> frame(uint64_t nowMs)=0;
    virtual void clear(uint64_t nowMs)=0;   // everybody leaves (the link went away)
    virtual size_t size() const=0;          // the players taken (at most Settings::cap)
    virtual size_t connected() const=0;     // of those, the ones heard from now
    virtual const Counters& counters() const=0;
    virtual const Settings& settings() const=0;
};
}
