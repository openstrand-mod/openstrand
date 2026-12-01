#pragma once
// What the launcher recommends on the Group settings page and what each choice means for the players: the play styles (one
// choice that sets the rest), the recommended values and the consequence of every value. Portable: no window, no files.
//
// Recommended means shown working in real games with two or three players (docs/VERIFICATION.md) and the least likely to
// hold anybody up. Nothing here says how far an option was tried (owner, 2026-12-01): an option is recommended or it is not.
#include "group_features.h"
#include <string>
#include <utility>
#include <vector>

namespace launcher::advice {
// Everything a play style sets. Keys and the distances of far characters are the player's own and never touched.
struct Set {GroupChoices choices;bool quickChat=false,newFeatures=false;};
enum class Style {Story,Together,Own,Everything,Custom};
struct StyleText {
    Style style;
    const char* label;                 // the tile
    const char* who;                   // who it is for, one line
    std::vector<const char*> means;    // what happens, one sentence each
    const char* watch;                 // what it costs, one or two sentences
};
const std::vector<StyleText>& styles();        // the four to choose from, the recommended one first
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
// A launcher that was never started (no player number, no group choice saved) begins with the recommended style. Saved
// choices are never changed.
bool fresh(const std::string& ini);
}
