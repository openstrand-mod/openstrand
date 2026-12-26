#pragma once
// The state of enemies perceiving every Sam (perceive.h, perceive_stim.h, perceive_hook.h; config group_enemy_perceive),
// Runtime::perceive: read only by mod_runtime_perceive.cpp, so a change here recompiles that part alone.
#include "runtime.h"
#include "perceive.h"
#include "perceive_hook.h"
#include "perceive_stim.h"
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <unordered_set>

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
    // A job's calm: the players left alone in this game now, when the job's own enemies were last looked up, whether the poles' detour was tried.
    std::set<uint64_t> calm;std::unordered_set<uint64_t> own;uint64_t ownAt=0,calmNoteAt=0,leftNoted=0;bool polesTried=false,polesIn=false;
    // An alarm that is on already, taken back (Runtime::settle): the two calls, when it was looked at last, how many.
    std::function<void(const std::array<uint8_t,16>&)> campSettle;std::function<std::string(uint64_t ai,uint64_t actor)> forget;std::function<std::string(uint64_t ai,uint8_t kind)> drop;bool toldTried=false,toldIn=false;uint64_t settleAt=0,settled=0,forgot=0;bool settleTried=false;
    struct Stay {uint32_t phase=0;unsigned calls=0;};std::map<uint64_t,Stay> stays;std::map<uint64_t,std::string> knew;std::map<uint64_t,uint64_t> emptied;   // camps the call did not move, by address: left alone until their phase is another
    std::string why;   // why nothing is written to the game (the first reason)
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
