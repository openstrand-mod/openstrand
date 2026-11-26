    // ---- The Strandbox live matrix's lab reads and commands (labreads.h; lab): killgroup, lifestate, lastrun, jobdoc, boardstate,
    // memstate. Included in mod.cpp's runtime class. Each is refused in a release build and without puppet_probe. The
    // only effect on the game is killgroup's: a group's members given back by their family's own release (the code a
    // despawn runs), outside the registry, which then counts the group beaten.
    mod::labreads::MemMark memMark;
    mod::labreads::Gate labReadsGate(){
        mod::labreads::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();
#ifdef COOP_RELEASE
        g.release=true;
#endif
        return g;}
    bool labReadsAllowed(const char* what){
        const char* why=mod::labreads::refusal(labReadsGate());
        if(!*why)return true;
        note((std::string(what)+" refused: "+why+"\n").c_str());return false;}
    void runKillGroup(const mod::labreads::KillAsk& a){
        namespace lr=mod::labreads;
        if(!labReadsAllowed("KILLGROUP"))return;
        spawnRegSetup();uint32_t tag=a.n;
        if(a.by==lr::KillAsk::Trap){
            const auto* r=jobGlue?jobGlue->runner():nullptr;std::optional<uint32_t> t;
            if(r)t=lr::trapTag(r->job(),jobGlue->spawnTraps(),a.trap);
            if(!t){note(("KILLGROUP refused: the loaded job has no open spawn trap of trigger "+a.trap+"\n").c_str());return;}
            tag=*t;}
        const auto v=lr::kill(spawnReg,lr::killKeys(spawnReg.groups(),a,tag));
        for(const auto& l:lr::killLines(lr::askText(a),v))note((l+"\n").c_str());
        tickSpawnReg(mod::nowMs());}   // the registry finds the groups empty in this frame: beaten
    // lifestate: each member's life as the registry reads it for `beaten in a fight` (read only).
    void runLifeState(const mod::labreads::KillAsk& a){
        namespace lr=mod::labreads;
        if(!labReadsAllowed("LIFESTATE"))return;
        spawnRegSetup();uint32_t tag=a.n;
        if(a.by==lr::KillAsk::Trap){
            const auto* r=jobGlue?jobGlue->runner():nullptr;std::optional<uint32_t> t;
            if(r)t=lr::trapTag(r->job(),jobGlue->spawnTraps(),a.trap);
            if(!t){note(("LIFESTATE refused: the loaded job has no open spawn trap of trigger "+a.trap+"\n").c_str());return;}
            tag=*t;}
        std::vector<lr::LifeGroup> v;
        for(const uint32_t key:lr::killKeys(spawnReg.groups(),a,tag)){
            const auto& g=spawnReg.groups().at(key);lr::LifeGroup lg;lg.group=&g;
            if(const auto ms=lifeMembers(g)){lg.lives=true;
                for(const auto& m:*ms){lr::LifeSeen x;x.id=m.id;x.actor=m.actor;x.body=m.body;float hp=0;x.read=lifeRead(m,&hp);if(x.read.live&&m.body!=mod::spawnreg::life::Body::Other)x.hp=hp;lg.members.push_back(x);}}
            v.push_back(lg);}
        for(const auto& l:lr::lifeLines(lr::askText(a),v))note((l+"\n").c_str());}
    void runLastRun(){
        if(!labReadsAllowed("LASTRUN"))return;
        note(("LASTRUN "+(jobGlue?jobGlue->lastRunJson(mod::nowMs()):std::string("{\"run\":false,\"outcome\":\"none\",\"jobs\":false}"))+"\n").c_str());}
    void runJobDoc(){
        if(!labReadsAllowed("JOBDOC"))return;
        note(("JOBDOC "+mod::labreads::jobdocJson(editor.get())+"\n").c_str());}
    void runBoardState(){
        if(!labReadsAllowed("BOARDSTATE"))return;
        note(("BOARDSTATE "+mod::labreads::boardJson(jobBoard.get(),boardUp)+"\n").c_str());}
    void runMemState(bool mark){
        if(!labReadsAllowed("MEMSTATE"))return;
        mod::labreads::Memory m;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        PROCESS_MEMORY_COUNTERS_EX c{};
        if(K32GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&c),sizeof c)){
            m.workingSet=uint64_t(c.WorkingSetSize);m.privateBytes=uint64_t(c.PrivateUsage);m.peak=uint64_t(c.PeakWorkingSetSize);}
#endif
        const uint64_t now=mod::nowMs();
        if(mark)memMark.mark(m,now);
        note(("MEMSTATE "+memMark.json(m,now,spawnModeOn?spawnModeMb:0)+"\n").c_str());}
