#pragma once
// What every option of the launcher does, in words for players: one source for the help line, the tooltips and the
// game-free check that no option is left unexplained (options_text_test.cpp). Portable: no window, no files.
//
// An option is a control of the launcher window (`control` is the name of its identifier in main.cpp) or a key of
// launcher.ini (`ini`), or both. The text is plain: what it does, who it affects, when it applies, and whether the
// feature is unfinished. It never names an internal key; docs/reference/launcher-options.md has the table for developers.
//
// The launcher is for testers to try everything that is built (owner, 2026-12-01). A feature that is built but not, or only
// partly, tried in a real game gets no label. The one label is "Unfinished: <what is missing>", for a feature with a part not
// wired, a known fault or a stub. An option whose key the mod does not read is not listed at all.
#include <string>
#include <vector>

namespace launcher::optiontext {
enum class When {Now, NextGame, AsHost, Click, NextStart};   // takes effect now / the next game start / only as host / when clicked / the next launcher start
enum class Who {Me, Group, Host};                             // only the player / everyone in the group must agree / the host decides
// Plain, Experimental and InDevelopment show no label: they say how far the feature has been tried, which is for developers
// (docs/status/features.toml). Unfinished shows "Unfinished: " and `missing`.
enum class Status {Plain, Experimental, InDevelopment, Unfinished};
struct Option {
    const char* control;   // identifier of the control in main.cpp ("" none)
    const char* ini;       // key in launcher.ini ("" none)
    const char* label;     // short name, as the player knows it
    const char* what;      // one or two sentences: what it does
    When when;
    Who who;
    Status status;
    const char* missing="";   // Unfinished only: what is missing, in plain words, without the final full stop
};
const std::vector<Option>& all();
// By control identifier ("Lan") or launcher.ini key ("port_mapping"); nullptr when there is none.
const Option* forControl(const std::string& control);
const Option* forIni(const std::string& key);
// The sentences for `o`: what it does, who it affects, when it applies, its status. At most MaxHelp characters.
std::string help(const Option& o);
// The help line for a control: its short name and help(). "" for a control without an entry.
std::string helpLine(const std::string& control);
inline constexpr size_t MaxHelp=300;
}
