#pragma once
// Gear on character bodies (chargear.h, docs/design/character-choice.md stage 7): the runtime's side. Which body a player's
// gear copies are on (their character body while it is shown), where each copy hangs on it, the copies taken off a character
// body before its entity goes, and the lab line that checks a copy sits where its anchor says. Read by
// mod_runtime_chargear.cpp; called from tickGear (mod_runtime_network.cpp), the carried cases (mod_runtime_presence.cpp) and
// the character bodies' teardown (mod_runtime_characters.cpp). Game thread.
#include "chargear.h"
#include "cargo_stack.h"
#include "carry_visual.h"
#include "carry_place.h"
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod_runtime {
struct Runtime;
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct CharGearState {
    uint64_t world=0;                                        // the porter the caches below belong to (a new world drops them)
    std::optional<mod::chargear::Model> sam;bool samTold=false;   // this porter's helpers and joints: where Sam's gear goes
    std::map<uint64_t,mod::chargear::Model> models;          // each character body's, by entity (read once)
    std::set<uint64_t> unread;                               // bodies whose model did not read (said once)
    std::map<uint64_t,std::map<std::string,mod::chargear::Anchor>> anchors;   // by body entity: Sam's helper -> its anchor there
    std::map<uint64_t,uint8_t> ids;                          // the character of each body (its gear fit)
    std::map<uint64_t,uint64_t> keys;                        // the player each body wears the gear of
    struct Seen {double off=0;unsigned n=0;};
    std::map<uint64_t,Seen> checked;                         // the lab check's last offset per copy
    uint64_t checkAt=0;unsigned onCharacter=0;               // players whose gear is on a character body (the last tick)
    // The player's own gear on the self body (SelfGearKey): the pieces we hid on the porter, and what he carries (for the cases)
    mod::chargear::SourceHider hider;
    bool selfTold=false;uint64_t selfNotedAt=0,sourcesAt=0;std::vector<uint64_t> sources;   // the porter's own pieces that have a copy (read every 100 ms)
    std::vector<mod::stack::Item> carryItems;                 // what the porter carries on his back (cargo_stack.h), last read
    std::optional<std::vector<mod::carryplace::Placed>> carryPlaced;   // where each case sits against his backpack, last measured
    bool carryKnown=false;
    uint64_t hideUs=0,hideMaxUs=0,hideTicks=0;               // what charGearSelfHide cost while the body stood in (microseconds, summed / worst / ticks)
    mod::chargear::SelfWait wait;unsigned waitsTold=0;      // a new self body's first stand-in waits for its copies
    mod::chargear::SelfUnsolid unsolid;mod::chargear::SelfUnsolid::Api solid;bool solidTried=false;   // the own gear is never solid (every 250 ms)
    uint64_t unsolidAt=0;unsigned unsolidTold=0;
    mod::chargear::SelfUnsolid othersUnsolid;uint64_t othersUnsolidAt=0;size_t othersUnsolidTold=0;   // nor is what the other players wear
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
// The wearers of gear.h Mirrors with each player's gear on the body it belongs on (chargear::gearBody) and, on a character
// body, the places its pieces hang (chargear::anchorFor). Without character_gear the wearers are left as they are.
void charGearWearers(Runtime&,std::vector<mod::gear::Wearer>&);
// The own gear on the self body (selfview, 3.8): charGearSelfOn says the copies are wanted now (character_gear and self_character on,
// a live self body: standing in, latching or the camera inside it under the ground, or only hidden; chargear::selfGearBody);
// charGearWearers adds the self wearer; charGearSelfHide, called at the end of tickSelfView, hides the porter's own pieces that have a
// copy while the body stands in and shows them again the tick it stops standing in. charGearSelfReady: the self body may stand in now
// (could: it would; a new body's first stand-in waits for its copies, chargear::SelfWait). charGearSelfMasked: our bit hides Sam (his
// pod follows the mask and still counts as worn).
bool charGearSelfOn(Runtime&);
// What the other players wear on these bodies is no obstacle here (every 250 ms): the body's capsule is (collide.h).
void othersGearUnsolid(Runtime&,const std::vector<uint64_t>& bodies,uint64_t now);
uint64_t charGearSelfBody(Runtime&);
bool charGearSelfReady(Runtime&,bool could,uint64_t now);
bool charGearSelfMasked(Runtime&);
// The porter's own piece was hidden by charGearSelfHide (it still counts as his shown gear).
bool charGearHides(Runtime&,uint64_t entity);
// between: a game frame between two ticks, where the pieces the game has shown again are hidden from the list the tick read.
void charGearSelfHide(Runtime&,bool between=false);
// What the porter carries, as the carry read gave it (and where each case sits, when measured): for the cases on the self body's backpack.
void charGearOwnCarry(Runtime&,const std::optional<mod::carry::Summary>& read,const std::optional<std::vector<mod::carryplace::Placed>>& placed);
// The cases of the porter's own cargo on the copy of his backpack; the load of the stack with key SelfGearKey (not permitted: none).
bool charGearSelfLoad(Runtime&,mod::stack::Load&);
// The body a player's carried cases are drawn with: the character body while it is shown (with character_gear), else `sam`.
uint64_t charGearBody(Runtime&,uint64_t player,uint64_t sam);
// A character body is about to go: the gear copies on it are removed first.
void charGearDetach(Runtime&,uint64_t entity);
// Lab line (puppet_probe or skeleton_log): every 2 s each copy on a character body, where it stands in its joint's frame
// against where this porter's own piece stands in the frame of the same joint ("GEARFIT ..."), said once and then when it
// moves by a centimetre or more.
void charGearCheck(Runtime&,uint64_t now);
}  // namespace mod_runtime
