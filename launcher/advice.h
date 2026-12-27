#pragma once
// What the launcher recommends on the Group settings page and what each choice means for the players: the play styles (one
// choice that sets the rest), the recommended values and the consequence of every value. Portable: no window, no files.
//
// Recommended means shown working in real games with two or three players (docs/VERIFICATION.md) and the least likely to
// hold anybody up. Nothing here says how far an option was tried (owner, 2026-12-01): an option is recommended or it is not.
#include "group_features.h"
#include "../world/menusettings_format.h"
#include <string>
#include <utility>
#include <vector>

namespace launcher::advice {
// Everything a play style sets. Keys and the distances of far characters are the player's own and never touched.
struct Set {GroupChoices choices;bool quickChat=false;};
enum class Style {Story,Together,Own,Custom};
struct StyleText {
    Style style;
    const char* label;                 // the tile
    const char* who;                   // who it is for, one line
    std::vector<const char*> means;    // what happens, one sentence each
    const char* watch;                 // what it costs, one or two sentences
    const char* brief;                 // the tile's own line
};
const std::vector<StyleText>& styles();        // the three to choose from, the recommended one first
const StyleText& text(Style);                  // not Custom
// `s` with what the style sets. Custom changes nothing.
Set apply(Style,Set s);
// The style these choices are exactly, or Custom.
Style styleOf(const Set&);

// One value of a setting: its launcher.ini text, the words in the list, and its consequence. A switch has "0" and "1".
struct Value {std::string value;std::string label;std::string effect;};
struct Setting {std::string key;std::string label;std::string recommended;std::vector<Value> values;};   // recommended "": the player's taste
const std::vector<Setting>& settings();
const Setting* setting(const std::string& key);
// The value of a setting in `s` as its launcher.ini text, and the consequence of that value ("" for an unknown key).
std::string valueOf(const Set& s,const std::string& key);
std::string effect(const Set& s,const std::string& key);
// The line under a switch: what it does while on; while off what that means, then what turning it on would do.
std::string switchEffect(const Set& s,const std::string& key);
// The words of a value in a list: its label, with " (recommended)" where it is.
std::string listLabel(const Setting&,const Value&);
// The settings that are not what Story sets, in words: "Finishing early: As the game allows (recommended: ...)".
std::vector<std::string> differences(const Set&);
// ---- The host's choices for everyone who joins (the server's rule play_style). Only the settings the group must agree on travel:
// what is a matter of each player's own game (quick chat, gestures, the player list, watching, how others look) stays theirs.
bool shared(const std::string& key);
constexpr size_t MaxRule=380;              // what the server takes
std::string rule(const Set&);              // the nearest style, then +key=value for each shared setting that differs
// `s` with a rule's shared settings. Unknown parts are skipped (a newer launcher's); anything that is not a rule changes nothing.
Set follow(const std::string& rule,Set s);
// The settings as the game's menu shows them (../world/menusettings_format.h). hosts: what the host decides for everybody, null where each has his own.
std::vector<world::menusettings::Choice> forMenu(const Set& mine,const Set* hosts);
// `s` with what was changed in the game. Only settings the menu offers, with values they have, and none that `hosted` leaves to the host.
Set wished(Set s,const world::menusettings::Wishes&,bool hosted);
std::string ruleWords(const std::string& rule);   // "Stay together", "Stay together, with the host's own changes", "" for none
// The one-time upgrade to the defaults of this version (owner, 2026-12-04): every new feature a launcher.ini has turned off is
// turned on, once, and recorded (defaults_version). Later starts keep the player's choices. A launcher.ini that was never saved
// has nothing to change, and one whose style is Own pace is left alone. Version 2 (2026-12-16) added the shared catcher fights
// (host_fights, join_fights): a file recorded at version 1 gets only those two turned on. `turnedOn` lists the launcher.ini keys that changed
// from 0 to 1.
inline constexpr const char* DefaultsKey="defaults_version";
inline constexpr const char* DefaultsVersion="2";
struct Upgrade {std::string ini;std::vector<std::string> turnedOn;};
Upgrade upgradeDefaults(const std::string& ini);
// What the one-time upgrade tells the player (group_features.h upgradeDefaults): the settings it turned on, by their names in the
// launcher. "" for none.
std::string upgradeNotice(const std::vector<std::string>& keys);
// A launcher that was never started (no player number, no group choice saved) begins with the recommended style. Saved
// choices are never changed.
bool fresh(const std::string& ini);
}
