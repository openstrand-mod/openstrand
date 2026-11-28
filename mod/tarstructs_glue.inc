    // ---- Structures in a boss trap's tar (tarstructs.h): the spared circles each tick, `structstate X Y R [mark]` ----
    // Included in mod.cpp's runtime class after mstate_glue.inc. The circles come from the registry's groups; the hook is
    // installed the first time a circle is needed (never removed: with no circle it hands the game's value on).
    mod::tarstructs::Tracker tarTracker;std::vector<mod::tarstructs::Circle> tarCircles;std::string tarHook="off";
    std::map<uint32_t,mod::tarstructs::Mark> tarMarks;
    void tarStructsTick(uint64_t now);
    void runStructState(const mod::tarstructs::Ask& a);
