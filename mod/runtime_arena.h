#pragma once
// The titan and whale traps' drivers and what the job glue exchanges with them (bosstrap.h), Runtime::arena: read only by
// mod_runtime_registry.cpp (tickArenaTrap) and mod_runtime_interface.cpp (tickJobs), so a change here recompiles those
// parts alone. The rules are in runtime.h above ArenaState.
#include "runtime.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::ArenaState {
    std::array<mod::bosstrap::Driver,2> arenaTraps;std::array<mod::jobrunner::ArenaWant,2> arenaWanted;std::vector<mod::bosstrap::News> arenaNews;
    std::array<bool,2> arenaLost{};   // the job ended while the world is going (the boss won): the driver's Want::lost, once
    std::array<std::optional<uint32_t>,2> arenaKey;   // the key of a driver's keyed far fight, until its drop
    std::array<mod::jobs::Sample::ArenaSeen,2> jobArenaSeen;
#ifdef MOD_FAKE_NETWORK
    std::array<mod::bosstrap::Sandbox,2> fakeArenas;   // the fake world's arenas, far fights and world (mod_test_arena_trap)
#endif
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
