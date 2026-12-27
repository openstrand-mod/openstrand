#pragma once
// Who is drawn as which character on this game, each tick (docs/design/character-choice.md 3.7 and stage 5): the one place
// where the rules of character_rules.h meet the state of the game. For every other player it decides the wanted id (the
// player's pick if the server rule allows it and show_characters is on, the lab's forced one otherwise), debounces it, runs
// the budget (the nearest character_bodies within character_metres, at most character_kinds different characters, a hold and
// a margin so nobody flaps), and hands charbody.h the list of what each player is to be drawn as. A load, a private room or a
// long scene takes every body away at once (the remake waits for the quiet time, charbody.h); the cargo menu, a terminal or a
// short scene only hides them, so a friend is himself again the moment it ends; show_characters off takes them all
// at once, and a world change forgets everything without native calls. Pure: no game, no clock (the caller passes ms).
//
// The budget follows Stranded Together (TrollTaylor/stranded-together@781ee2a, native/mod/body_choice.cpp); the rest is ours.
#include "charbody.h"
#include "character_rules.h"
#include <array>
#include <optional>
namespace mod::charplan {
struct Player {
    uint64_t id=0;
    std::optional<uint8_t> chose;            // the character event this player sent, if one arrived
    std::optional<puppet::Transform> goal;   // where the player is drawn now; nothing: hidden (stale, a private room, too far)
    uint8_t forced=0;                        // the lab forces this character (0: none); it bypasses the pick, not the budget
};
struct Frame {
    uint64_t now=0,world=0;
    bool event=false;                        // a load, a private room or a long scene is on (not Photo Mode): no body stays
    bool hushed=false;                       // a menu, a terminal or a short scene is on: the bodies stay, hidden, and nothing is decided
    bool showCharacters=true;                // show_characters
    characters::Rule rule;                   // the server's rule
    std::optional<std::array<double,3>> here;// this game's player; nothing: unknown (every distance is 0)
};
class Planner {
public:
    explicit Planner(characterrules::Settings s={}):settings_(std::move(s)) {}
    void settings(const characterrules::Settings& s) {settings_=s;}
    const characterrules::Settings& settings() const {return settings_;}
    // The wants for charbody::Bodies::tick: one per player that has been seen, in the order given. Empty during an event;
    // while hushed the last list with everybody hidden (the caller lists nobody then: their Sam bodies have to go).
    std::vector<charbody::Want> plan(const Frame&,const std::vector<Player>&);
    // Where that player was last seen (a hidden player's body stays there); nothing: never.
    std::optional<puppet::Transform> where(uint64_t id) const {auto it=lastAt_.find(id);if(it==lastAt_.end())return std::nullopt;return it->second;}
    size_t wanted() const {return wanted_;}  // players wanted as a character other than Sam this tick (before the budget)
    size_t chosen() const {return chosen_;}  // ... and given a body by the budget
private:
    characterrules::Settings settings_;characterrules::Budget budget_;
    std::map<uint64_t,characterrules::Stable> stable_;std::map<uint64_t,puppet::Transform> lastAt_;
    std::vector<charbody::Want> given_;     // the last list, for a hushed tick
    uint64_t world_=0;bool started_=false;size_t wanted_=0,chosen_=0;
};
}
