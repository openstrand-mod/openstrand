#pragma once
// What every option of the launcher does, in words for players: one source for the help line, the tooltips and the
// game-free check that no option is left unexplained (options_text_test.cpp). Portable: no window, no files.
//
// An option is a control of the launcher window (`control` is the name of its identifier in main.cpp) or a key of
// launcher.ini (`ini`), or both. The text is plain: what it does, who it affects, when it applies, and whether the
// feature is unfinished. It never names an internal key; docs/reference/launcher-options.md has the table for developers.
//
// Every option says how far it is, in a short tag the player sees (owner, 2026-12-04): "New - please test" for a story co-op
// feature not yet tried live with players (the testing focus of this release), "In development" for a mode that is not ready, "Legacy" for the two-player lobby (kept working, not developed further), "Unfinished: <what is
// missing>" for a feature with a part not wired, a known fault or a stub, and no tag for a finished one. An option whose key the
// mod does not read is not listed at all.
#include <string>
#include <vector>

namespace launcher::optiontext {
enum class When {Now, NextGame, AsHost, Click, NextStart};   // takes effect now / the next game start / only as host / when clicked / the next launcher start
enum class Who {Me, Group, Host};                             // only the player / everyone in the group must agree / the host decides
// Plain: finished, no tag. New: tag "New \xe2\x80\x94 please test". Legacy: tag "Legacy". InDevelopment: tag "In development \xe2\x80\x94 not ready for testing". Unfinished: "Unfinished: " and `missing`.
enum class Status {Plain, New, Legacy, InDevelopment, Unfinished};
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
// The tag of `o` for a label or a help line: "New \xe2\x80\x94 please test", "Legacy", "In development \xe2\x80\x94 not ready for testing", "Unfinished" or "" for a finished one.
std::string badge(const Option& o);
// The sentences for `o`: its tag in brackets when it has one, what it does, who it affects, when it applies. At most MaxHelp bytes.
std::string help(const Option& o);
// The help line for a control: its short name and help(). "" for a control without an entry.
std::string helpLine(const std::string& control);
inline constexpr size_t MaxHelp=340;
}
