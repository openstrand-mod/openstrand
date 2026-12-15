#pragma once
// The state of the character bodies on other players (charbody.h, docs/design/character-choice.md stage 3): read only by
// mod_runtime_characters.cpp. Game thread.
#include "runtime.h"
#include "charbody.h"
#include "charpose.h"
#include "skeleton.h"
#include "character_rules.h"
#include "charplan.h"
#include "runtime_chargear.h"
#include <map>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::CharactersState {
    std::unique_ptr<mod::charbody::Bodies> bodies;bool tried=false;uint64_t porter=0;
    mod::charplan::Planner planner;                             // who is drawn as what: pick, debounce, budget, event and world rules (charplan.h)
    uint8_t forcedAll=0;std::map<uint64_t,uint8_t> forced;      // puppet.character: the lab forces a character (0: none)
    CharGearState gear;                                         // gear on the character bodies (runtime_chargear.h, stage 7)
    std::array<size_t,4> noted{{~size_t(0),0,0,0}};uint64_t notedAt=0;
    // Poses on the bodies (charpose.h, stage 4b): which bodies are in the animate hook, and each shown body's fade and last pose.
    std::unique_ptr<mod::charpose::Poser> poser;
    struct PoseBody {uint64_t entity=0;mod::skeleton::Fade fade;std::optional<mod::skeleton::Pose> last;bool mismatchTold=false;};
    std::map<uint64_t,PoseBody> poseBody;
    uint64_t samSkeleton=0;std::vector<std::string> samNames;   // Sam's skeleton (this game's porter) and its joint names: the pose's layout
    uint64_t posePublished=0,poseMismatch=0,poseNoteAt=0;bool poseOffTold=false;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
