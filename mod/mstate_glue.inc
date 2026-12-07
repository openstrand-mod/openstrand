    // ---- The live matrix's state lines (mstate.h; lab): `mstate [all|KEY]`, `mreset [SECONDS]` --------------------------
    // Included in the runtime class (runtime.h; the bodies are in mod_runtime_registry.cpp). It reads what the spawners keep for the registry's groups (the Director's
    // bosses and their options, spawnMules, spawnBts, the owned lists, the walkers) and the game, and prints one line per
    // group and member (mstate.h has the format). The only write is mreset's: the cleared spheres at the row's points
    // taken out (bossapi::removeSpheresAt, as tickPlacedSpheres does for placed fights). Nothing here changes a spawner.
    mod::mstate::Timings mstateTimes;mod::mstate::Reset mstateReset;uint64_t mstateAt=0;uint32_t mstateRowFrom=1;
    mod::mstate::PorterWatch porterWatch;   // porterstate: a catch seen between reads, Game Overs counted
    // Members of a group still in the world: a boss whose fight is not gone yet (the registry's release asks the Director,
    // which ends the fight over the next ticks); every other family gives its members back within the release.
    uint32_t mstatePresent(const mod::spawnreg::Group& g);
    size_t mstateLoaded();
    // The human actors of a group still owned (released ones leave the owned lists).
    uint32_t mstateHumans(const mod::spawnreg::Group& g);
    // The row's points (each group's point and its members' own points since the reset before): cleared spheres there.
    std::vector<mod::bossapi::Vec3> mstatePoints();
    mod::mstate::Census mstateCensus(uint64_t now);
    void mstateTick(uint64_t now);
    void runMReset(uint64_t timeoutMs);   // released in this frame
    // One member of a group, read (index i, its id in the group's members).
    mod::mstate::Member mstateMember(uint32_t key,const mod::spawnreg::Group& g,size_t i,const std::optional<mod::spawnreg::Vec3>& porter,uint64_t porterObject,
                                     const std::optional<mod::bossstate::Snapshot>& snap);   // in mod_runtime_registry.cpp
    // The porter's place, his AI object (what an AI's target names) and the boss snapshot, for one read.
    struct MstateLook {std::optional<mod::spawnreg::Vec3> porter;uint64_t porterObject=0;std::optional<mod::bossstate::Snapshot> snap;};
    MstateLook mstateLook();
    bool mstateAllowed(const char* what);
    void runSpawnMembers(const mod::mstate::MembersAsk& ask);
    void runPorterState();
    void runMState(const mod::mstate::Ask& ask);
