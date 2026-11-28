    // ---- The Strandbox live matrix's lab reads and commands (labreads.h; lab): killgroup, lifestate, lastrun, jobdoc, boardstate,
    // memstate. Included in mod.cpp's runtime class. Each is refused in a release build and without puppet_probe. The
    // only effect on the game is killgroup's: a group's members given back by their family's own release (the code a
    // despawn runs), outside the registry, which then counts the group beaten.
    mod::labreads::MemMark memMark;
    mod::labreads::Gate labReadsGate();
    bool labReadsAllowed(const char* what);
    void runKillGroup(const mod::labreads::KillAsk& a);   // the registry finds the groups empty in this frame: beaten
    // lifestate: each member's life as the registry reads it for `beaten in a fight` (read only).
    void runLifeState(const mod::labreads::KillAsk& a);
    void runLastRun();
    void runJobDoc();
    void runBoardState();
    void runMemState(bool mark);
