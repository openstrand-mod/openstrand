#pragma once
// The state of the character bodies on other players (charbody.h, docs/design/character-choice.md stage 3): read only by
// mod_runtime_characters.cpp. Game thread.
#include "runtime.h"
#include "charbody.h"
#include "character_rules.h"
#include <map>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::CharactersState {
    std::unique_ptr<mod::charbody::Bodies> bodies;bool tried=false;uint64_t porter=0;
    mod::characterrules::Settings settings;mod::characterrules::Budget budget;
    std::map<uint64_t,mod::characterrules::Stable> stable;     // the debounce of each player's wanted id
    std::map<uint64_t,mod::puppet::Transform> lastAt;           // where each player was last seen (a hidden player's body stays there)
    uint8_t forcedAll=0;std::map<uint64_t,uint8_t> forced;      // puppet.character: the lab forces a character (0: none)
    std::array<size_t,3> noted{{~size_t(0),0,0}};uint64_t notedAt=0;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
