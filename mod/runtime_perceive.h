#pragma once
// The state of enemies perceiving every Sam (perceive.h, perceive_stim.h, perceive_hook.h; config group_enemy_perceive),
// Runtime::perceive: read only by mod_runtime_perceive.cpp, so a change here recompiles that part alone.
#include "runtime.h"
#include "perceive.h"
#include "perceive_hook.h"
#include "perceive_stim.h"
#include <map>
#include <memory>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::PerceiveState {
    mod::perceive::Tracker tracker;
    std::map<uint64_t,mod::perceive::Motion> motion;
    mod::perceive::stim::Calls calls;   // bound once (pins checked before the detours are in); later ticks reuse them
    std::unique_ptr<mod::perceive::stim::Stimuli> stim;
    std::unique_ptr<mod::perceive::Sensor> sensor;
    bool tried=false,bound=false,hooked=false,sensorHooked=false,resourceNoted=false;
    uint64_t at=0,noteAt=0,planned=0,placed=0,refusedNoted=0,enemiesSeen=0;
    std::string why;   // why nothing is written to the game (the first reason)
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
