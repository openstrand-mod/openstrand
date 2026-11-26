    // ---- The live matrix's state lines (mstate.h; lab): `mstate [all|KEY]`, `mreset [SECONDS]` --------------------------
    // Included in mod.cpp's runtime class. It reads what the spawners keep for the registry's groups (the Director's
    // bosses and their options, spawnMules, spawnBts, the owned lists, the walkers) and the game, and prints one line per
    // group and member (mstate.h has the format). The only write is mreset's: the cleared spheres at the row's points
    // taken out (bossapi::removeSpheresAt, as tickPlacedSpheres does for placed fights). Nothing here changes a spawner.
    mod::mstate::Timings mstateTimes;mod::mstate::Reset mstateReset;uint64_t mstateAt=0;uint32_t mstateRowFrom=1;
    mod::mstate::PorterWatch porterWatch;   // porterstate: a catch seen between reads, Game Overs counted
    // The patrol nodes each walking member reached (spawnmembers `visited`): its walker's next node, each change a node reached.
    struct MstateVisit {size_t next=0;std::set<size_t> reached;};std::map<uint64_t,MstateVisit> mstateVisits;
    // Members of a group still in the world: a boss whose fight is not gone yet (the registry's release asks the Director,
    // which ends the fight over the next ticks); every other family gives its members back within the release.
    uint32_t mstatePresent(const mod::spawnreg::Group& g){
        const auto* k=mod::spawnkinds::find(g.p.kind);if(!k||k->family!=mod::spawnreg::Family::Boss)return 0;
        uint32_t n=0;namespace ba=mod::bossapi;
        for(auto m:g.members){auto b=bosses.bosses().find(uint32_t(m));if(b!=bosses.bosses().end()&&b->second.state!=ba::State::Gone&&b->second.state!=ba::State::Refused)++n;}
        return n;}
    size_t mstateLoaded(){
        size_t in=0;for(const auto& name:spawnModeKinds){if(const auto b=mod::bossapi::kindNamed(name))in+=bosses.loaded(*b);else in+=spawnReg.loaded(name);}return in;}
    // The human actors of a group still owned (released ones leave the owned lists).
    uint32_t mstateHumans(const mod::spawnreg::Group& g){
        const auto k=mod::humanload::kindNamed(g.p.kind);if(!k)return 0;namespace hl=mod::humanload;using mod::spawnreg::stillOwned;
        const auto f=hl::family(*k);
        return f==hl::Family::Soldier?stillOwned(warriorMade.owned,g.members):f==hl::Family::Higgs?stillOwned(higgsMade.owned,g.members)
            :f==hl::Family::Cliff?stillOwned(cliffMade.owned,g.members):stillOwned(actorMade.owned,g.members);}
    // The row's points (each group's point and its members' own points since the reset before): cleared spheres there.
    std::vector<mod::bossapi::Vec3> mstatePoints(){
        std::vector<mod::bossapi::Vec3> v;
        for(const auto& [k,g]:spawnReg.groups()){if(k<mstateRowFrom)continue;v.push_back(g.p.at);
            for(size_t i=0;i<g.p.count&&i<64;++i)v.push_back(mod::mstate::homeOf(g.p,i));}
        return v;}
    mod::mstate::Census mstateCensus(uint64_t now){
        namespace sr=mod::spawnreg;mod::mstate::Census c;
        for(const auto& [k,g]:spawnReg.groups()){
            if(g.state==sr::State::Queued||g.state==sr::State::Placing||g.state==sr::State::Alive||g.state==sr::State::Releasing)++c.groups;
            c.bosses+=mstatePresent(g);
            if(k>=mstateRowFrom)c.humans+=mstateHumans(g);}
        c.mules=spawnMules.size();c.bts=spawnBts.size();c.drops=pendingDrops.size();c.paths=patrolPaths.count();
#ifndef MOD_FAKE_NETWORK
        if(!sampler){c.world=false;return c;}
        {const auto l=spawnLook();const auto going=worldGoing();c.world=l.loaded&&l.inWorld&&l.porter&&!going.first&&!going.second;}
        if(c.world){auto centres=placedSpheres.centres(now);for(const auto& p:mstatePoints())centres.push_back(p);
            if(const size_t k=mod::bossapi::removeSpheresAt(*sampler,centres,[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);}))
                note(("MRESET took out "+std::to_string(k)+" cleared sphere(s) at the row's points\n").c_str());
            for(const auto& s:mod::spawners::clearedSpheres(*sampler,sampler->base))
                for(const auto& p:centres)if(std::hypot(double(s[0])-p[0],double(s[1])-p[1])<=mod::bossapi::SphereNear){++c.spheres;break;}}
#else
        (void)now;
#endif
        return c;}
    void mstateTick(uint64_t now){
#ifndef MOD_FAKE_NETWORK
        if(sampler){const uint64_t porter=anchorNow().entity;std::optional<bool> caught;
            if(porter){const auto v=mod::vitals::read(*sampler,porter);if(v.known)caught=v.caught;}
            porterWatch.observe(caught,worldGoing().first,now);
            for(const auto& [key,g]:spawnReg.groups()){
                if(g.state!=mod::spawnreg::State::Alive||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
                for(uint64_t a:groupActors(key,g)){
                    const auto mp=mod::patrolpath::readMemberPatrol(*sampler,sampler->base,a);
                    if(mp.activePath&&mp.node&&patrolPaths.isOurs(mp.activePath))patrolVisits.observe(a,*mp.node);}}}
#endif
        for(const auto& [key,ws]:walkers)for(const auto& w:ws){if(!w.actor||w.patrol.nodes.empty())continue;
            auto it=mstateVisits.find(w.actor);
            if(it==mstateVisits.end()){mstateVisits[w.actor].next=w.patrol.next;continue;}
            if(w.patrol.next!=it->second.next){it->second.reached.insert(it->second.next);it->second.next=w.patrol.next;}}
        mstateTimes.observe(spawnReg.groups(),now,[this](const mod::spawnreg::Group& g){return mstatePresent(g);});
        mstateTimes.mode(spawnModeOn,spawnModeAt,mstateLoaded(),spawnModeKinds.size(),now);
        if(!mstateReset.active()||now<mstateAt)return;
        mstateAt=now+250;
        if(auto line=mstateReset.step(mstateCensus(now),now))note((*line+"\n").c_str());}
    void runMReset(uint64_t timeoutMs){
        if(!(config.puppetProbe&&!cargoCommand.empty())){note("MRESET refused: needs puppet_probe (the lab's command files)\n");return;}
        spawnRegSetup();const uint64_t now=mod::nowMs();
        mstateRowFrom=mstateReset.firstKey();   // the last row's groups: their spheres and actors are what is checked
        const uint32_t first=mod::mstate::nextKey(spawnReg.groups());const size_t n=spawnFront.releaseAll();
        mstateReset.ask(now,first,timeoutMs);mstateAt=0;mstateVisits.clear();patrolVisits.clear();
        patrolPaths.resetCounts();patrolBorrowed=0;patrolStalls=0;if(!patrolPaths.count())patrolBase.reset();
        note(("MRESET row=asked released="+std::to_string(n)+" first_key="+std::to_string(first)+" timeout_ms="+std::to_string(timeoutMs)+"\n").c_str());
        tickSpawnReg(now);}   // released in this frame
    // One member of a group, read (index i, its id in the group's members).
    mod::mstate::Member mstateMember(uint32_t key,const mod::spawnreg::Group& g,size_t i,const std::optional<mod::spawnreg::Vec3>& porter,uint64_t porterObject,
                                     [[maybe_unused]] const std::optional<mod::bossstate::Snapshot>& snap){
        namespace sr=mod::spawnreg;namespace ms=mod::mstate;
        ms::Member m;m.group=key;m.index=i;m.kind=g.p.kind;m.point=g.p.at;m.home=ms::homeOf(g.p,i);m.porter=porter;m.move=ms::moveOf(g.p);
        m.alive=g.state==sr::State::Alive||g.state==sr::State::Releasing;m.state=m.alive?"alive":sr::name(g.state);
        if(i<g.members.size())m.id=int64_t(g.members[i]);
        (void)porterObject;
        if(!ms::readsActor(g.state))return m;   // gone: its state, never another group's actor by a reused id
#ifndef MOD_FAKE_NETWORK
        const auto* k=mod::spawnkinds::find(g.p.kind);if(!k||!sampler||i>=g.members.size())return m;
        const uint64_t id=g.members[i];namespace sp=mod::spawners;namespace ba=mod::bossapi;namespace mg=mod::mulegoal;
        auto f32=[this](uint64_t at)->std::optional<double>{float v=0;if(!at||!sampler->read(at,&v,4)||!std::isfinite(v))return std::nullopt;
            return double(v);};
        auto actorAt=[this](uint64_t a)->std::optional<sr::Vec3>{sr::Vec3 p{};uint8_t live=0;
            if(a&&sampler->read(a+sp::ActorLive,&live,1)&&live&&sampler->read(a+sp::ActorPosition,p.data(),24)&&std::isfinite(p[0])&&std::isfinite(p[1]))return p;
            return std::nullopt;};
        uint64_t actor=0;
        if(k->family==sr::Family::Boss){
            m.alive=false;
            auto b=bosses.bosses().find(uint32_t(id));if(b==bosses.bosses().end()){m.state="-";return m;}
            const auto& boss=b->second;m.state=ba::name(boss.state);m.alive=boss.state==ba::State::Fighting&&bosses.present(uint32_t(id));
            m.held=boss.anchored||(boss.kind==ba::Kind::Titan&&boss.behaviour==ba::Behaviour::Hold&&boss.route.empty()&&!boss.follow)?1:0;
            auto f=spawnMade.fights.find(uint32_t(id));
            if(f!=spawnMade.fights.end()&&snap)for(const auto& a:snap->actors)if((a.id&mod::bossstate::NoActor)==(f->second.fight.id&sp::NoActor)){
                m.at=a.position;if(a.life){m.life=a.life->current;m.lifeFull=a.life->full;}}
            auto st=optStates.find(uint32_t(id));
            if(st!=optStates.end()){m.aware=st->second.asleep?(st->second.woken?"woken":"calm"):"normal";}else m.aware="normal";
            if(boss.entity){std::string why;
                if(boss.kind==ba::Kind::Titan){const uint64_t c=ba::componentOf(*sampler,boss.entity,ba::TitanDamageType,why);const auto now=c?f32(c+ba::TitanScale):std::nullopt;
                    const bool changed=st!=optStates.end()&&st->second.scale0>0;m.lifePct=ms::ratioPct(changed?std::optional<double>(st->second.scale0):now,now);}
                else{const uint64_t c=ba::componentOf(*sampler,boss.entity,ba::BaseComponentType,why);uint64_t P=0;
                    if(c&&sampler->read(c+ba::CompParam,&P,8)&&P){
                        const uint64_t from=st!=optStates.end()&&st->second.param==P&&st->second.from?st->second.from:P;
                        m.lifePct=ms::ratioPct(f32(P+ba::ParamMaxLife),f32(from+ba::ParamMaxLife));
                        uint8_t off=0;if(sampler->read(P+ba::ParamWeatherOff,&off,1))m.weatherOff=double(off);
                        m.encounter=f32(P+ba::ParamActive);}}
                if(boss.kind==ba::Kind::Whale){const uint64_t W=ba::whaleComponent(*sampler,boss.entity,why);uint8_t dv=0,fl=0;
                    if(W&&sampler->read(W+0x154,&dv,1))m.dive=double(dv);
                    if(W&&sampler->read(W+0x157,&fl,1))m.fly=double(fl);}}
            return m;}
        uint64_t resource=0;   // a MULE-class member's unit resource (its MuleType at +0x58, GetMuleType 0x2aac870)
        if(k->family==sr::Family::Mule){auto s=spawnMules.find(key);if(s!=spawnMules.end())for(const auto& b:s->second.batches)for(const auto& o:b.actors)if(uint64_t(o.id)==id){actor=o.actor;resource=b.resource;}}
        else if(k->family==sr::Family::Human){
            auto take=[&](const auto& owned){for(const auto& o:owned)if(uint64_t(o.id)==id)actor=o.actor;};
            if(g.p.kind.rfind("soldier",0)==0){for(const auto& o:warriorMade.owned)if(uint64_t(o.id)==id){actor=o.actor;resource=o.resource;}}else if(g.p.kind=="higgs")take(higgsMade.owned);
            else if(g.p.kind.rfind("cliff",0)==0)take(cliffMade.owned);else take(actorMade.owned);}
        else if(g.p.kind=="hands")actor=id;
        else if(g.p.kind=="btarea"){auto s=spawnBts.find(key);m.alive=s!=spawnBts.end()&&s->second.areaActive();m.at=g.p.at;m.state=m.alive?"alive":"gone";return m;}
        else{auto s=spawnBts.find(key);if(s!=spawnBts.end())for(const auto& o:s->second.owned())if(uint64_t(o.id)==id)actor=o.actor;}
        m.at=actorAt(actor);m.alive=m.at.has_value();m.state=m.alive?"alive":actor?"not_live":"released";
        if(!actor)return m;
        if(g.p.kind=="gazer"||g.p.kind=="jellyfish"){m.life=f32(actor+sr::GazerLife);return m;}
        if(!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))return m;
        // The walking kinds (MULE-class): life from the unit config, speed from the ground movement, native patrol path + node, the mod's walker state.
        {uint8_t t=0;if(resource&&sampler->read(resource+sp::ResourceCatcherType,&t,1))m.muleType=int64_t(t);}
        {const auto mp=mod::patrolpath::readMemberPatrol(*sampler,sampler->base,actor);
         if(const auto lbl=patrolPaths.ownerLabel(mp))m.path=*lbl;
         if(mp.node)m.node=int64_t(*mp.node);}
        if(const auto v=patrolVisits.visited(actor))m.visited=*v;
        else if(auto v=mstateVisits.find(actor);v!=mstateVisits.end())m.visited=int64_t(v->second.reached.size());
        uint64_t cfg=0;
        if(sampler->read(actor+sr::ActorUnitConfig,&cfg,8)&&cfg){m.life=f32(actor+sr::ActorLife);m.lifeFull=f32(cfg+sr::ConfigMaxLife);
            auto t=walkTold.find(key);const uint64_t from=t!=walkTold.end()&&t->second.config&&uint64_t(t->second.config)==cfg&&t->second.from?t->second.from:cfg;
            m.lifePct=ms::ratioPct(m.lifeFull,f32(from+sr::ConfigMaxLife));}
        {uint64_t weak=0;int32_t n=0;uint64_t comps=0;
         if(sampler->read(actor+mg::ActorEntity,&weak,8)&&weak>mg::EntityBias){const uint64_t e=weak-mg::EntityBias;
             if(sampler->read(e+mg::ComponentCount,&n,4)&&n>0&&n<=int32_t(mg::MaxComponents)&&sampler->read(e+mg::ComponentArray,&comps,8)&&comps)
                 for(int32_t c=0;c<n;++c){uint64_t comp=0,vt=0;
                     if(!sampler->read(comps+8*uint64_t(c),&comp,8)||!comp||!sampler->read(comp,&vt,8)||vt!=sampler->base+sr::GroundMovementVtable)continue;
                     if(const auto s=f32(comp+sr::MoveScale))m.speedPct=*s*100.0;
                     break;}}}
        {const auto mind=mod::multitarget::readMind(*sampler,sampler->base,mod::multitarget::actorEntity(*sampler,actor));
         if(mind.alert)m.aiAlert=*mind.alert;
         if(mind.wanted)m.aiWanted=*mind.wanted;
         if(mind.target)m.aiTarget=!*mind.target?"none":porterObject&&*mind.target==porterObject?"porter":"other";}
        const bool ownsPath=patrolPaths.forGroup(key)!=nullptr;
        auto w=walkers.find(key);
        if(w!=walkers.end()){for(const auto& x:w->second)if(x.actor==actor){
                const std::string aware=g.p.options.get("target")=="none"?std::string("calm"):g.p.options.get("aware");
                m.aware=x.asleep?"calm":x.aware&&aware=="alert"?"alert":x.aware&&aware=="calm"?"woken":"normal";
                if((!ownsPath||x.nativeStalled)&&!x.patrol.nodes.empty())m.steer=int64_t(x.patrol.next);
                m.patrol=ms::patrolOf(ownsPath,x.nativeStalled,!patrolPaths.fallbackReason(key).empty());
                m.held=g.p.behaviour==sr::Behaviour::Hold&&(ownsPath||!x.patrol.nodes.empty())?1:0;}}
        else{m.aware="normal";if(ownsPath&&g.p.behaviour==sr::Behaviour::Hold)m.held=1;
            m.patrol=ms::patrolOf(ownsPath,false,!patrolPaths.fallbackReason(key).empty());}
#else
        (void)snap;(void)porter;
#endif
        return m;}
    // The porter's place, his AI object (what an AI's target names) and the boss snapshot, for one read.
    struct MstateLook {std::optional<mod::spawnreg::Vec3> porter;uint64_t porterObject=0;std::optional<mod::bossstate::Snapshot> snap;};
    MstateLook mstateLook(){
        MstateLook l;
#ifndef MOD_FAKE_NETWORK
        if(sampler){const auto a=anchorNow();
            if(a.entity&&a.pose.available)l.porter=mod::puppet::transform(a.pose).position;
            if(a.entity)sampler->read(a.entity+mod::multitarget::EntityAiObject,&l.porterObject,8);
            try{l.snap=mod::bossstate::read(*sampler,a.entity);}catch(const std::exception&){}}
#endif
        return l;}
    bool mstateAllowed(const char* what){
        if(config.puppetProbe&&!cargoCommand.empty()){spawnRegSetup();return true;}
        note((std::string(what)+" refused: needs puppet_probe (the lab's command files)\n").c_str());return false;}
    void runSpawnMembers(const mod::mstate::MembersAsk& ask){
        namespace ms=mod::mstate;if(!mstateAllowed("SPAWNMEMBERS"))return;
        const auto l=mstateLook();const auto keys=ms::selected(spawnReg.groups(),ask,mstateReset.firstKey());std::vector<ms::Member> all;
        for(const uint32_t key:keys){const auto& g=spawnReg.groups().at(key);
            for(size_t i=0;i<g.members.size()&&i<256;++i)all.push_back(mstateMember(key,g,i,l.porter,l.porterObject,l.snap));}
        const std::string what=ask.by==ms::MembersAsk::All?"all":ask.by==ms::MembersAsk::Key?std::to_string(ask.n):"tag "+std::to_string(ask.n);
        note((ms::membersLine(what,keys,all,mstateTimes)+"\n").c_str());}
    void runPorterState(){
        namespace ms=mod::mstate;if(!mstateAllowed("PORTER"))return;
        const uint64_t now=mod::nowMs();mstateTick(now);   // the watch read once more now
        const auto l=mstateLook();ms::Porter p;p.at=l.porter;
#ifndef MOD_FAKE_NETWORK
        if(l.snap&&l.snap->porter.blood){p.blood=l.snap->porter.blood->current;p.bloodFull=l.snap->porter.blood->full;}
        if(sampler)if(const uint64_t e=anchorNow().entity){const auto v=mod::vitals::read(*sampler,e);if(v.known){p.dead=v.dead;p.caught=v.caught;}}
#endif
        note((ms::porterLine(p,porterWatch,now)+"\n").c_str());porterWatch.read();}
    void runMState(const mod::mstate::Ask& ask){
        namespace ms=mod::mstate;
        if(!mstateAllowed("MSTATE"))return;
        const auto look=mstateLook();const auto& porter=look.porter;const uint64_t porterObject=look.porterObject;const auto& snap=look.snap;
        ms::World w;w.porter=porter;w.spawnMode=spawnModeOn;w.kinds=spawnModeKinds.size();w.loaded=mstateLoaded();w.firstKey=mstateReset.firstKey();w.reset=mstateReset.state();
        for(const auto& [k,g]:spawnReg.groups())w.groupsLive+=g.state==mod::spawnreg::State::Queued||g.state==mod::spawnreg::State::Placing||g.state==mod::spawnreg::State::Alive||g.state==mod::spawnreg::State::Releasing;
        w.godmode=godmode.isOn();w.mercy=mercyOurs;
#ifndef MOD_FAKE_NETWORK
        if(sampler)w.patrolPaths=mod::patrolpath::countRegisteredPaths(*sampler,sampler->base);
#endif
        w.modPaths=patrolPaths.count();w.pathsMade=patrolPaths.made();w.pathsTorn=patrolPaths.torn();w.pathsBorrowed=patrolBorrowed;w.pathsBase=patrolBase;
        note((ms::worldLine(w,mstateTimes)+"\n").c_str());
        size_t groups=0,members=0;
        for(const uint32_t key:ms::selected(spawnReg.groups(),ask,mstateReset.firstKey())){
            const auto& g=spawnReg.groups().at(key);++groups;
            note((ms::groupLine(g,mstateTimes,mstatePresent(g))+"\n").c_str());
            for(size_t i=0;i<g.members.size()&&i<256;++i){++members;note((ms::memberLine(mstateMember(key,g,i,porter,porterObject,snap),mstateTimes)+"\n").c_str());}}
        note((ms::endLine(groups,members)+"\n").c_str());}
