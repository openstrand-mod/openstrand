#pragma once
// What every option of the launcher does, in words for players: one source for the help line, the tooltips and the
// game-free check that no option is left unexplained (options_text_test.cpp). Portable: no window, no files.
//
// An option is a control of the launcher window (`control` is the name of its identifier in main.cpp) or a key of
// launcher.ini (`ini`), or both. The text is plain: what it does, who it affects, when it applies, and whether it is
// experimental. It never names an internal key; docs/reference/launcher-options.md has the table for developers.
#include <string>
#include <vector>

namespace launcher::optiontext {
enum class When {Now, NextGame, AsHost, Click, NextStart};   // takes effect now / the next game start / only as host / when clicked / the next launcher start
enum class Who {Me, Group, Host};                             // only the player / everyone in the group must agree / the host decides
enum class Status {Plain, Experimental, InDevelopment};       // docs/STYLE.md terms; Plain: part of the normal setup
struct Option {
    const char* control;   // identifier of the control in main.cpp ("" none)
    const char* ini;       // key in launcher.ini ("" none)
    const char* label;     // short name, as the player knows it
    const char* what;      // one or two sentences: what it does
    When when;
    Who who;
    Status status;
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
