#pragma once
// Hostile vehicle tackle state (vehicletackle.h, F4), Runtime::vehicleTackleState: read only by mod_runtime_vehicletackle.cpp. Game thread.
#include "runtime.h"
#include "vehicletackle.h"
#include <cstdint>
#include <string>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::VehicleTackleState {
    bool pinsTried = false;
    bool pinsOk = false;
    std::string pinsWhy;
    bool samTried = false;
    bool samOn = false;
    std::string samWhy;
    bool hostileOn = false;
    uint64_t notedAt = 0;
    // Lab one-shot bracket emit (`vehicletackle fire`): one per process, cleared only by `vehicletackle reset`.
    bool oneShotUsed = false;
    uint64_t oneShotVehicle = 0;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
