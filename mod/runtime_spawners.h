#pragma once
// The spawners' and the boss API's own state (spawners.h, bossapi.h, arenaload.h, muleat.h, weaponslots.h), Runtime::spawnerState:
// read only by mod_runtime_spawn.cpp and mod_runtime_registry.cpp, so a change here recompiles those parts alone. What the
// lab's command block, the jobs and the replays also read (spawnMade, farState, the made Higgs, warriors and humans, bosses,
// the fronts, the cap, the hands watch) stays in runtime.h.
#include "runtime.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
// A fight's trap options as applied (bossapi TrapOptions): its private parameter, the titan's scale, calm, whale.
// scale0, from: the titan's scale and the parameter before (mstate reads them back).
struct Runtime::OptState {uint64_t entity=0,param=0,since=0,next=0,checkAt=0;float scale=0;float scale0=0;uint64_t from=0;
    bool applied=false,asleep=false,woken=false,checked=false;mod::bossapi::Vec3 at{};
    int32_t parts=0;uint64_t grownAt=0;};   // of one that a player leads: how many components its entity had first, and since when it has those of one that has come up
struct Runtime::SpawnerState {
    // Cleanup lines (catcherat_end, mulerelease) the gate refused (a load, a cutscene): tried again until SpawnRetryMs.
    std::vector<std::pair<mod::spawners::Command,uint64_t>> spawnRetry;
    // catcherfar ... path=hold: the routes and the engine's weak-reference calls (spawners.h), made once when first needed.
    std::optional<mod::spawners::HoldApi> holdApi;bool holdUnavailable=false;
    // arenaload: what it asked the game for (the forced state of a scene, a mission's activation fact), given back by arenaunload.
    // One per catcher kind (arenakinds.h): titan, whale, octopus, quad, ghost may be loaded independently.
    std::array<mod::arenaload::State,size_t(mod::arenakinds::Kind::Count)> arenaLoads;
    mod::muleat::State muleAtState;
    std::optional<mod::muleat::Api> muleAtApi;
    uint64_t muleAtPoll=0;
    // The weapon slot overflow (weaponslots.h): installed once, trimmed at a world change (runtime.h ensureWeaponSlots).
    bool weaponSlotsTried=false;uint64_t weaponSlotsWorld=0,weaponSlotsTrimAt=0;
    uint64_t higgsFallNext=0;   // higgswatch's fall lines
    // The spawner lines' result for a caller that needs it (runtime.h runSpawner): false with spawnWhy when refused.
    std::string spawnWhy;bool spawnOk=true;
    uint32_t bossPoolAsk=0;
    // The ghost's end (live hg8/hd3: its record went within 0.5 s of its entity appearing): every frame from the entity's
    // first sight for 2 s, and 1 s after the record goes, what changed in the record, the manager, the catcher component
    // and the ghost unit's actor, then the end path those traces point to (bossapi.h GhostTrace). By key, with the
    // fight's id, so a trace outlives its boss's release.
    std::map<uint32_t,std::pair<uint32_t,mod::bossapi::GhostTrace>> ghostTraces;
    // A held quad's writer (bossapi.h QuadTrace): every tick for 10 s from its hold, each move over 0.5 m and what changed.
    std::map<uint32_t,mod::bossapi::QuadTrace> quadTraces;
    uint64_t putBacks=0,putBacksSaid=0,putBackLogAt=0;
    std::map<uint32_t,uint64_t> pendingDrops;uint64_t pendingDropsNext=0;
    std::map<uint32_t,OptState> optStates;
    uint8_t* paramPool=nullptr;size_t paramUsed=0;   // private parameters (ParamSlots): mod memory, never freed
    // A held boss's territory radius raised for held fights (runtime.h keepTerritory): territory -> original radius.
    std::map<uint64_t,std::pair<float,mod::bossapi::Kind>> keptRadius;
    // Placed fights' cleared spheres (runtime.h tickPlacedSpheres); the lab's placedSpheresAt stays in runtime.h.
    mod::bossapi::PlacedSpheres placedSpheres;uint64_t placedSpheresPorter=0;
    mod::bossapi::ParamPatch quadPatch;bool mercyOurs=false;   // kind.reinforce=false (quads), mercy (bossapi.h)
    bool ghostArena=false;   // the ghost's source: the octopus arena loaded for it by the Director (given back with it)
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
