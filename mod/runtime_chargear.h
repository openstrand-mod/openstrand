#pragma once
// Gear on character bodies (chargear.h, docs/design/character-choice.md stage 7): the runtime's side. Which body a player's
// gear copies are on (their character body while it is shown), where each copy hangs on it, the copies taken off a character
// body before its entity goes, and the lab line that checks a copy sits where its anchor says. Read by
// mod_runtime_chargear.cpp; called from tickGear (mod_runtime_network.cpp), the carried cases (mod_runtime_presence.cpp) and
// the character bodies' teardown (mod_runtime_characters.cpp). Game thread.
#include "chargear.h"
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
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
// The wearers of gear.h Mirrors with each player's gear on the body it belongs on (chargear::gearBody) and, on a character
// body, the places its pieces hang (chargear::anchorFor). Without character_gear the wearers are left as they are.
void charGearWearers(Runtime&,std::vector<mod::gear::Wearer>&);
// The body a player's carried cases are drawn with: the character body while it is shown (with character_gear), else `sam`.
uint64_t charGearBody(Runtime&,uint64_t player,uint64_t sam);
// A character body is about to go: the gear copies on it are removed first.
void charGearDetach(Runtime&,uint64_t entity);
// Lab line (puppet_probe or skeleton_log): every 2 s each copy on a character body, where it stands in its joint's frame
// against where this porter's own piece stands in the frame of the same joint ("GEARFIT ..."), said once and then when it
// moves by a centimetre or more.
void charGearCheck(Runtime&,uint64_t now);
}  // namespace mod_runtime
