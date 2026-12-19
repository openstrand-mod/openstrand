#pragma once
// A dead MULE's corpse in group play (docs/reference/features/enemies.md "Corpses"). A down is already shared by the MULE's locator UUID
// (enemies.h: Dead is the game's defeat kind 3); what is shared here is what happens to the corpse afterwards. A corpse is lying, carried
// by a porter, or gone (incinerated, voided out or removed). Without this every game kept its own corpse: one player carried it to an
// incinerator and the others' games still had it lying there, to be carried again or to void out where nobody expected it (a corpse left
// lying is a voidout risk in every game that has it).
//
// The states ride the existing `mule` world event, whose value is the down kind 0..3 (enemies.h); no new server kind. Value 3 (Dead)
// says the corpse lies, 4 says a porter carries it, 5 says it is gone. A game that does not know 4 and 5 ignores them (enemies::nativeDefeat
// refuses a kind above Dead), so older builds are safe. Every state means "dead": a game whose copy still stands puts it down first.
//
// This is the pure part. The sender's Watch turns each look at this game's MULEs into the edges worth saying, the Table keeps what the
// others said (newest server revision wins, gone is final), act() decides what this game does to its copy. The glue
// (mod_runtime_replay.cpp tickGroupEnemies) reads the MULEs, posts the events and makes the game's own hide call.
//
// Design from Stranded Together (native/mod/enemy_rules.hpp CorpseState, HostCorpseState, CorpseLease; docs/enemy-sync.md section 35),
// rewritten for N players: no host, the server's revision orders the news, a key held by another game is never said again from here.
#include "codepins.h"
#include "discovery.h"
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <vector>
namespace mod::corpse {
// The values of the `mule` event. 0..2 are the live-down kinds (knocked, fainted, asleep), not corpses.
constexpr uint8_t ValueLying=3,ValueCarried=4,ValueGone=5;
enum class State:uint8_t{None=0,Lying,Carried,Hidden,Unloaded,Gone};
const char* text(State);
// What the event value says (3, 4, 5), nullopt for anything else; and the value a state is said as (Lying, Carried, Gone only).
std::optional<State> fromValue(uint8_t value);
std::optional<uint8_t> toValue(State);
// One MULE as this game sees it now: dead (the game's state 3, or 5 removed), carried (its entity has a parent: a porter holds it), realized
// (LOD 2 with a body), hidden (the actor's flags bit 0). `removed`: the game's state 5.
struct Look {uint64_t key=0;bool dead=false,carried=false,realized=false,hidden=false,removed=false;};
// The state a look shows. Alive: None. A removed one is not a state (the Watch counts it as absent).
State stateOf(const Look&);
struct Fate {uint64_t key=0;uint8_t value=ValueLying;};
// The sender. One call per look of this game's MULEs. The first look only learns. Gone is said only after GoneLooks looks in a row with the
// corpse missing or removed (the census loses an unloaded corpse for a moment; a world change calls reset()). `held`: keys another game
// has said are carried or gone: nothing is said for them except a corpse this porter picks up himself.
constexpr unsigned GoneLooks=3;
class Watch {
public:
    std::vector<Fate> observe(const std::vector<Look>&,const std::function<bool(uint64_t)>& held={});
    void reset(){seen_.clear();primed_=false;}
    size_t tracked() const {return seen_.size();}
private:
    struct Row{State last=State::None;unsigned absent=0;};
    std::map<uint64_t,Row> seen_;bool primed_=false;
};
// The receiver: the newest news of each key. `stamp` is the server's revision of the event (groupevents::Event::stamp). Gone is final: a
// dead MULE does not come back, so a later lying or carried (an old event heard late) never replaces it. An older stamp never replaces a newer.
class Table {
public:
    bool merge(uint64_t key,State,uint64_t stamp);   // true when the record changed
    State get(uint64_t key) const;
    bool held(uint64_t key) const;                   // carried or gone somewhere else: this game does not say it
    void clear(){m_.clear();}
    size_t size() const {return m_.size();}
private:
    struct Rec{State state=State::None;uint64_t stamp=0;};
    std::map<uint64_t,Rec> m_;
};
// What this game does to its own copy of the MULE. PutDown only for carried and gone (lying is the down event, applied by the down rules).
enum class Act:uint8_t{None,PutDown,Hide,Show};
const char* text(Act);
// present: the MULE is in this game's list with a body to act on; dead: its state is dead; carriedHere: a porter of this game carries it
// (never taken from his hands); hidden: the actor is hidden now; hiddenByUs: this feature hid it (only that is shown again).
struct Local {bool present=false,dead=false,carriedHere=false,hidden=false,hiddenByUs=false;};
Act act(State remote,const Local&);
// Two porters have one corpse: this game's porter carries it and the news says another carries it. Said in a log line; nothing is refused.
bool contested(State remote,bool carriedHere);
// ---- the game: the actor's hide (vtable +0x48, DSMuleGameActor 0x2ab1090), checked by its bytes. Windows, game thread. -----------------------
constexpr uint64_t RvaHide=0x2ab1090,SlotHide=0x48,FlagsOffset=0x88;
constexpr uint32_t HiddenBit=1;
const codepins::Table& hidePin();   // the MULE actor hide function, with the Xbox build's own bytes (same vfunc, same fields)
std::function<void(uint64_t actor,bool hidden)> nativeHide(discovery::Sampler&);   // throws when the code differs, and off Windows
}
