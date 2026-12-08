#pragma once
// The group story state's snapshot and the lab's replay (../world/storystate.h), Runtime::StorySnapshot and
// Runtime::storyReplays: read only by mod_runtime_storystate.cpp and mod_runtime_events.cpp, so ../world/storystate.h (and
// its mutants) reaches those parts alone. Both are taken under storyViewLock (any thread); the rules are in runtime.h
// above publishStoryState.
#include "runtime.h"
#include "../world/storystate.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::StorySnapshot {world::storystate::State state;uint64_t revision=0;};
struct Runtime::StoryReplayState {
    std::vector<world::storystate::Frame> storyReplay;uint64_t storyReplayStart=0;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
