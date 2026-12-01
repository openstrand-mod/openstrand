    // ---- The live matrix's state lines (mstate.h; lab): `mstate [all|KEY]`, `mreset [SECONDS]` --------------------------
    // Included in mod.cpp's runtime class. It reads what the spawners keep for the registry's groups (the Director's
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
        if(const auto v=patrolVisits.visited(actor))m.visited=*v;   // the game's patrol and the steering, each node once
        uint64_t cfg=0;
        {uint32_t st=0,fl=0;if(sampler->read(actor+sr::life::MuleState,&st,4)&&sampler->read(actor+sr::life::MuleFlags,&fl,4))m.cond=st==5?"gone":mod::enemyhit::conditionName(mod::enemies::condition(st,fl));}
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
                if(x.steering&&!x.patrol.nodes.empty())m.steer=int64_t(x.patrol.next);   // only while the forced destination drives it
                m.patrol=ms::patrolOf(ownsPath,x.nativeStalled,!patrolPaths.fallbackReason(key).empty(),x.leashed,x.engaged);
                m.held=g.p.behaviour==sr::Behaviour::Hold&&!x.engaged&&(ownsPath||!x.patrol.nodes.empty())?1:0;
                m.walks=int64_t(x.nudges);m.forced=int64_t(x.forced);m.puts=int64_t(x.puts);
                if(syncAuthority(g)){m.puppet=x.puppet?1:0;m.puppetSteps=int64_t(x.puppetSteps);
                    for(size_t i=0;i<w->second.size();++i)if(&w->second[i]==&x)if(const auto mk=trapMemberKey(key,i))if(const auto* e=trapAuth.find(*mk)){
                        m.auth=int64_t(e->player);m.authEpoch=e->epoch;m.authMine=e->player==config.playerId?1:0;
                        if(const auto v=engageView(*mk)){m.engaged=v->engaged;m.noticed=v->noticed;m.suspicion=v->suspicion;}}}}}
        else{m.aware="normal";if(ownsPath&&g.p.behaviour==sr::Behaviour::Hold)m.held=1;
            m.patrol=ms::patrolOf(ownsPath,false,!patrolPaths.fallbackReason(key).empty());}
#else
        (void)snap;(void)porter;
#endif
        return m;}
    // The porter's place, his AI object (what an AI's target names) and the boss snapshot, for one read.
    struct MstateLook {std::optional<mod::spawnreg::Vec3> porter;uint64_t porterObject=0;std::optional<mod::bossstate::Snapshot> snap;};
    MstateLook mstateLook();
    bool mstateAllowed(const char* what);
    void runSpawnMembers(const mod::mstate::MembersAsk& ask);
    void runPorterState();
    void runMState(const mod::mstate::Ask& ask);
