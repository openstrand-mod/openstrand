#include "runtime.h"
#include "board.h"
#include "catchfeed.h"
#include "ruinedcargo.h"
#include "body.h"
#include "environment.h"
#include "commands.h"
#include "groupreplay.h"
#include "hotload_host.h"
#include "lostcargo.h"
#include "othervehicles.h"
#include "serverinfo.h"
#include "gamelayout.h"
#include "bt_layout.h"
#include "gazerhook.h"
#include "throwsend.h"
#include "warshell.h"
#include "cargo_snapshot.h"
#include "recprobe.h"
#include "worldlab.h"

// One feature's part of the tick outside the table below, contained (Runtime::runFeature): an exception stops that
// feature only. The call's text names it in the log and on the status screen.
#define FEATURE(call) runFeature(#call,[&]{call;})

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
#ifndef COOP_RELEASE
    bool Runtime::featOffer(const std::string& line){
        const auto verbArgs=mod::hotload::unstamped(line,mod::runStamp());
        if(verbArgs.empty())return false;
        if(!featHost){
            std::istringstream in(verbArgs);std::string verb;in>>verb;
            if(verb!="reload"&&verb!="featstatus"&&verb!="featunload")return false;
            if(!(config.puppetProbe&&!cargoCommand.empty())||!sampler){note("FEAT refused: the feature module needs puppet_probe (the lab's command files)\n");return true;}
            auto read=[this](uint64_t a,void* o,size_t n){return sampler&&sampler->read(a,o,n);};
            featLoader=mod::hotload::nativeLoader();featMemory=mod::hotload::processMemory(read);
            mod::hotload::Services s;
            // Never an exception into the module's frames: a log that cannot be written is the resident's failure
            // (its next own note fails the same way).
            s.log=[this](const std::string& l){try{note(l.c_str());}catch(...){}};
            s.post=[this](const std::string& f,const std::string& l){
                try{const auto t=mod::commands::line(l,mod::runStamp());return !t.empty()&&commandInbox.post(f,t,mod::nowMs());}catch(...){return false;}};
            s.read=read;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
            // Data writes into game memory the guarded reader can read (code goes through the patch table).
            s.write=[this](uint64_t a,const void* in,size_t n){
                std::vector<uint8_t> probe(n);if(!sampler||!sampler->read(a,probe.data(),n))return false;
                std::memcpy(reinterpret_cast<void*>(a),in,n);return true;};
#endif
            s.now=[]{return mod::nowMs();};
            s.imageBase=sampler->base;
            // ABI 2: the typed services. The world as the resident's own lab gates read it (the command and tick stages
            // that call the module run on the game thread only).
            s.world=[this](modfeat_world& w){
                const auto g=bossStateGate(true);w.lab=g.lab;w.thread=1;w.settled=g.loaded;
                const auto anchor=anchorNow();w.porter=anchor.entity;
                if(anchor.pose.available){w.porter_known=1;const auto at=mod::puppet::transform(anchor.pose).position;for(int i=0;i<3;++i)w.porter_at[i]=at[size_t(i)];}
                return true;};
            // The spawn registry's spawners for the module that holds the registry (spawnfront.h): the resident's own.
            s.spawnerHas=[this](uint32_t f){spawnRegSetup();return mod::spawnfront::spawnerHas(spawnReg,f);};
            s.spawner=[this](uint32_t f,uint32_t op,const std::string& in,std::string& out){return mod::spawnfront::serveSpawner(spawnReg,f,op,in,out);};
            s.weaponSlots=[this]()->int64_t{return spawnReg.slots?spawnReg.slots():INT64_MIN;};
            s.slotsText=[this](std::string& t){if(!spawnReg.slotsText)return false;t=spawnReg.slotsText();return true;};
            // The Director's Exec of the step the module runs now (bossfront.h).
            s.boss=[this](uint32_t op,const std::string& in,std::string& out){return mod::bossfront::serveExec(bossFront.exec(),op,in,out);};
            bossFront.note=[this](const std::string& l){note(l.c_str());};
            spawnFront.companion=[this](const std::string& st){bossFront.restored(st);};
            // Lent before a change of module, taken back after it when no module claimed it.
            s.beforeChange=[this]{spawnRegSetup();
                bossFront.beforeChange([this](const std::string& st){mod::hotload::Entry e;e.kind=mod::bossfront::Kind;e.schema=mod::bossfront::Schema;e.data=st;
                    std::string why;if(featHost->park(e,why))return true;note(("BOSSAPI not lent to the feature module: "+why+"\n").c_str());return false;});
                spawnFront.beforeChange([this](const std::string& st){mod::hotload::Entry e;e.kind=mod::spawnreg::wire::Kind;e.schema=mod::spawnreg::wire::Schema;e.data=st;
                    std::string why;if(featHost->park(e,why))return true;note(("SPAWNREG not lent to the feature module: "+why+"\n").c_str());return false;});};
            s.afterChange=[this]{
                {std::optional<std::string> left;for(auto& e:featHost->claim(mod::bossfront::Kind,mod::bossfront::Schema))left=std::move(e.data);
                 const auto line=bossFront.afterChange(left,featHost->running(),[this](const std::string& svc,const std::string& in,std::string& out){return featHost->call(svc,in,out);});
                 if(!line.empty())note(line.c_str());}
                std::optional<std::string> left;for(auto& e:featHost->claim(mod::spawnreg::wire::Kind,mod::spawnreg::wire::Schema))left=std::move(e.data);
                const auto line=spawnFront.afterChange(left,featHost->running(),[this](const std::string& svc,const std::string& in,std::string& out){return featHost->call(svc,in,out);});
                if(!line.empty())note(line.c_str());};
            featHost=std::make_unique<mod::hotload::Host>(*featLoader,*featMemory,std::move(s),cargoCommand.parent_path(),mod::runStamp());
        }
        return featHost->command(verbArgs);
    }
#endif
#ifndef MOD_FAKE_NETWORK
    void Runtime::runAuthority(const mod::authority::Ask& a){
        size_t n=0;
        for(const auto& [key,g]:spawnReg.groups()){
            if(!syncAuthority(g)||(a.tag&&g.p.owner!=mod::spawnreg::ownerOfTag(*a.tag)))continue;
            auto ws=walkers.find(key);const size_t count=ws!=walkers.end()?ws->second.size():g.p.count;
            for(size_t i=0;i<count;++i){const auto mk=trapMemberKey(key,i);if(!mk)continue;
                if(a.member&&mod::trapsteer::keyMember(*mk)!=*a.member)continue;
                if(a.give)trapAuth.pin(*mk,a.me?config.playerId:a.player);
                const auto* e=trapAuth.find(*mk);const Walker* w=ws!=walkers.end()&&i<ws->second.size()?&ws->second[i]:nullptr;
                std::ostringstream o;o<<"AUTHORITY "<<g.p.owner<<" group "<<key<<" "<<g.p.kind<<" member "<<mod::trapsteer::keyMember(*mk)<<" key 0x"<<std::hex<<*mk<<std::dec;
                if(!e)o<<" untracked";
                else o<<" player "<<e->player<<" epoch "<<int(e->epoch)<<" mine "<<(e->player==config.playerId?"yes":"no")<<" handovers "<<e->handovers<<" claims "<<e->claims
                    <<" pin "<<(e->pin?std::to_string(e->pin):std::string("-"))<<" heard_ms "<<(mod::nowMs()-e->heardAt);
                if(e){o<<std::fixed<<std::setprecision(2);for(const auto& [p,th]:e->threats){const double t=trapAuth.threatOf(*mk,p,mod::nowMs());if(t>0.005)o<<" threat_p"<<p<<" "<<t;}
                    if(const auto h=hitActorOf(*mk))if(const auto v=readVitals(*h))o<<" cond "<<mod::enemyhit::conditionName(v->cond)<<" life "<<v->life<<"/"<<v->full<<" stamina "<<v->stamina<<"/"<<v->fullStamina;
                    // The Sams this game decides with and their distance to the member's place as this game knows it (`!`: unable).
                    std::optional<mod::authority::Vec3> place;
                    if(e->player==config.playerId){if(const auto h=hitActorOf(*mk))place=actorAt(*h);}
                    else place=mirroredPlace(*mk,mod::nowMs());
                    o<<" sams ";
                    if(!place)o<<"noplace";
                    else{const auto sams=liveSams();if(sams.empty())o<<"none";
                        for(size_t k=0;k<sams.size();++k)o<<(k?",":"")<<"p"<<sams[k].player<<":"<<std::hypot(sams[k].at[0]-(*place)[0],sams[k].at[1]-(*place)[1])<<(sams[k].able?"":"!");}}
                if(const auto v=engageView(*mk))o<<" engaged "<<v->engaged<<" noticed "<<v->noticed<<" suspicion "<<std::fixed<<std::setprecision(2)<<v->suspicion;
                if(w)o<<" puppet "<<(w->puppet?"yes":"no")<<" asleep "<<(w->slept||w->asleep?"yes":"no")<<" steps "<<w->puppetSteps<<" snaps "<<w->puppetSnaps<<" sleeps "<<w->sleeps<<" wakes "<<w->wakes;
                else o<<" walker none";
                o<<" frozen "<<(puppetFrozen(*mk,false)?"yes":"no");   // the game's own Occupied message holds this copy (enemypuppet.h)
                o<<(a.give?" (pinned)":"")<<"\n";note(o.str().c_str());++n;}}
        note(("AUTHORITY "+std::to_string(n)+" member(s), this game player "+std::to_string(config.playerId)+", poses ignored "+std::to_string(trapAuth.ignored)+", able "+(ownAble()?"yes":"no")+(ableOverride>=0?" (lab override)":"")+"\n").c_str());
    }
#endif
    // ---- The tick's features, in the order they run: one row each, or a stage row that starts a block of the
    // tick profiler (tickstages.h). Every feature row runs contained (runFeature: an exception stops that feature alone)
    // and is a stage of its own, named by its row; a block's stage keeps the time between its features. `when`: Always,
    // Game (the game thread) or Twin (the game thread with the partner's body, puppet::Double); `on`, when set, must
    // hold too. A segment runs where tickOnce runs it, between the tick's own blocks (provider, controls, puppet and the
    // lab commands, which are not features). Adding a feature is one row.
    namespace {
    enum class When:uint8_t {Always,Game,Twin};
    struct TickRow {
        const char* stage;   // a stage row: the profiler's block from here on (and the stall watch's `stage`)
        const char* name;    // a feature row: its name in the log, the status screen and the TICK line
        When when;
        void(*run)(Runtime&,uint64_t now,bool gameContext);
        bool(*on)(const Runtime&);
    };
    constexpr TickRow Stage(const char* stage){return {stage,nullptr,When::Always,nullptr,nullptr};}
    constexpr TickRow Feature(const char* name,When when,void(*run)(Runtime&,uint64_t,bool),bool(*on)(const Runtime&)=nullptr){
        return {nullptr,name,when,run,on};}
#define TICK_ROW(name,when,call) Feature(#name,When::when,[](Runtime& r,uint64_t now,bool gameContext){(void)now;(void)gameContext;r.call;})
    // Before the provider's read.
    constexpr TickRow TickFirst[]={
        TICK_ROW(tickCutvote,Game,tickCutvote(now)),
        TICK_ROW(tickFlow,Game,tickFlow(now)),   // after it: the scene it read, and the vote's rule
        TICK_ROW(tickLogin,Game,tickLogin(now)),
        TICK_ROW(tickSetup,Game,tickSetup(now)),   // a load that does not end: the log says what it waits for
        TICK_ROW(tickTimers,Game,tickTimers(now)),
        TICK_ROW(tickCutFollow,Game,tickCutFollow(now)),
        TICK_ROW(tickSteps,Game,tickSteps(now)),
        TICK_ROW(tickMissionStartProbe,Game,tickMissionStartProbe(now)),   // lab only: off unless lab_mission_start_probe
        TICK_ROW(tickStoryFacts,Game,tickStoryFacts(now)),
        TICK_ROW(tickStorySmall,Game,tickStorySmall(now)),
        TICK_ROW(tickHandin,Game,tickHandin()),
    };
    constexpr TickRow TickProvider[]={
        TICK_ROW(forgetCartsAtWorldChange,Game,forgetCartsAtWorldChange()),   // before any cart read or move this tick
    };
    constexpr TickRow TickJobs[]={
        Stage("route"),TICK_ROW(tickRoute,Always,tickRoute(now)),
        Stage("jobs"),TICK_ROW(tickJobs,Always,tickJobs(now)),TICK_ROW(tickStrandbox,Always,tickStrandbox(now)),TICK_ROW(tickJobBoard,Always,tickJobBoard(now)),
    };
    constexpr TickRow TickCull[]={Stage("cull wait"),TICK_ROW(cullQuiet,Twin,cullQuiet(now))};
    constexpr TickRow TickBodies[]={Stage("bodies"),TICK_ROW(tickBodies,Twin,tickBodies(now)),
        TICK_ROW(tickSelfView,Game,tickSelfView(now)),TICK_ROW(tickMenuFigure,Game,tickMenuFigure(now)),TICK_ROW(tickPackLooks,Game,tickPackLooks(now))};   // the self view, after the others' bodies (the animate hook's forced updates ran)
    constexpr TickRow TickGroup[]={
        Stage("carry"),
        TICK_ROW(tickCarry,Twin,tickCarry(now)),   // what this porter carries, for the other players
        TICK_ROW(tickHeld,Twin,tickHeld(now)),   // what players hold in their hands (others_held)
        TICK_ROW(tickBoard,Game,tickBoard(now)),TICK_ROW(tickGroupEnemies,Game,tickGroupEnemies(now)),TICK_ROW(tickGroupVoidouts,Game,tickGroupVoidouts(now)),TICK_ROW(tickGroupCleared,Game,tickGroupCleared(now)),
        TICK_ROW(tickGroupOrders,Game,tickGroupOrders(now)),TICK_ROW(tickGroupReplays,Game,tickGroupReplays(now)),TICK_ROW(tickGroupRoads,Game,tickGroupRoads(now)),
        TICK_ROW(tickGroupFootpaths,Game,tickGroupFootpaths(now)),TICK_ROW(tickEntityListener,Game,tickEntityListener(now)),
        TICK_ROW(tickGroupMaterials,Game,tickGroupMaterials(now)),TICK_ROW(tickGroupTogether,Game,tickGroupTogether(now)),
        TICK_ROW(tickGroupWear,Game,tickGroupWear(now)),TICK_ROW(tickMuleGoto,Game,tickMuleGoto(now)),TICK_ROW(tickEnemySep,Game,tickEnemySep(now)),
        TICK_ROW(tickCatchFeed,Game,tickCatchFeed(now)),TICK_ROW(tickFights,Game,tickFights(now)),TICK_ROW(tickStoryBoss,Game,tickStoryBoss(now)),TICK_ROW(tickShots,Game,tickShots(now)),TICK_ROW(tickWarShells,Game,tickWarShells(now)),TICK_ROW(tickThrowsSend,Game,tickThrowsSend(now)),TICK_ROW(tickVehicleTackle,Game,tickVehicleTackle(now)),TICK_ROW(tickThrows,Game,tickThrows(now)),
        Stage("story"),
        TICK_ROW(tickStory,Game,tickStory(now)),TICK_ROW(tickGuard,Always,tickGuard()),
        TICK_ROW(tickGroupPings,Game,tickGroupPings(now)),TICK_ROW(tickGroupSignals,Game,tickGroupSignals(now)),
        TICK_ROW(routeHandKey,Game,routeHandKey(now)),   // H: carrying or the hand-over, before either tick looks at it
        TICK_ROW(tickGroupHandover,Game,tickGroupHandover(now)),TICK_ROW(tickGroupRescue,Game,tickGroupRescue(now)),
        TICK_ROW(tickGestures,Game,tickGestures(now)),TICK_ROW(tickOwnLook,Game,tickOwnLook(now)),TICK_ROW(tickSuitColor,Game,tickSuitColor(now)),TICK_ROW(tickOwnWear,Game,tickOwnWear(now)),TICK_ROW(tickGroupScan,Game,tickGroupScan(now)),TICK_ROW(tickGroupCarry,Game,tickGroupCarry(now)),
        Stage("online"),TICK_ROW(tickOnline,Game,tickOnline(now)),
        Stage("received"),
        TICK_ROW(tickReceived,Game,tickReceived()),TICK_ROW(tickLiveBuild,Game,tickLiveBuild(now)),TICK_ROW(tickStrandSay,Game,tickStrandSay(now)),TICK_ROW(tickGroupSigns,Game,tickGroupSigns(now)),
        TICK_ROW(tickCaseLedger,Game,tickCaseLedger(now)),TICK_ROW(tickRuinedCargo,Game,tickRuinedCargo(now)),TICK_ROW(tickHealth,Game,tickHealth(now)),TICK_ROW(tickParked,Game,tickParked(now)),
    };
    constexpr TickRow TickPanels[]={
        Stage("ziplines"),TICK_ROW(tickGroupZiplines,Game,tickGroupZiplines(now)),
        Stage("offer"),TICK_ROW(tickOffer,Game,tickOffer(now)),
        Stage("test mode"),TICK_ROW(tickTestMode,Game,tickTestMode(now)),
        Stage("debug menu"),
        TICK_ROW(tickDebugMenu,Game,tickDebugMenu(now)),TICK_ROW(tickDebugPanel,Game,tickDebugPanel(now)),TICK_ROW(tickDebugActions,Game,tickDebugActions(now)),
        TICK_ROW(tickAchievements,Game,tickAchievements(now)),   // after the menus: what is open and what ran this tick
        TICK_ROW(tickVehicleBodies,Game,tickVehicleBodies(now,gameContext)),
        Stage("server page"),TICK_ROW(tickServerInfo,Game,tickServerInfo(now)),TICK_ROW(tickTravel,Game,tickTravel(now)),TICK_ROW(tickAskCard,Game,tickAskCard(now)),
    };
    constexpr TickRow TickScreens[]={
        Stage("map"),
        TICK_ROW(tickArea,Game,tickArea()),TICK_ROW(tickPlayerMap,Game,tickPlayerMap(now)),TICK_ROW(tickGroupMarkers,Game,tickGroupMarkers(now)),
        TICK_ROW(tickGroupRoster,Game,tickGroupRoster(now)),TICK_ROW(tickStoryPanel,Game,tickStoryPanel(now)),TICK_ROW(tickHudMarkers,Game,tickHudMarkers(now)),
        TICK_ROW(tickCaseMarkers,Game,tickCaseMarkers(now)),TICK_ROW(tickServerWorld,Game,tickServerWorld(now)),TICK_ROW(tickTow,Game,tickTow(now)),
        TICK_ROW(tickReplayWatch,Game,tickReplayWatch(now)),
        TICK_ROW(tickPlayerColours,Always,tickPlayerColours()),TICK_ROW(tickServerFailures,Always,tickServerFailures(now)),
        Stage("chat"),TICK_ROW(tickChat,Game,tickChat(now)),TICK_ROW(tickQuickChat,Game,tickQuickChat(now)),
        Stage("spectate"),TICK_ROW(tickSpectate,Game,tickSpectate(now)),TICK_ROW(tickFlycam,Game,tickFlycam(now)),TICK_ROW(tickWild,Game,tickWild(now)),TICK_ROW(tickStageSet,Game,tickStageSet(now)),TICK_ROW(tickScenery,Game,tickScenery(now)),TICK_ROW(tickPeople,Game,tickPeople(now)),TICK_ROW(tickLabels,Game,tickLabels(now)),TICK_ROW(tickSky,Game,tickSky(now)),TICK_ROW(tickJobCargo,Game,tickJobCargo(now)),TICK_ROW(tickJobVehicles,Game,tickJobVehicles(now)),TICK_ROW(tickJobSky,Game,tickJobSky(now)),TICK_ROW(tickJobBack,Game,tickJobBack(now)),TICK_ROW(tickFinder,Game,tickFinder(now)),TICK_ROW(tickHomes,Game,tickHomes(now)),TICK_ROW(tickGroupMenu,Game,tickGroupMenu(now)),TICK_ROW(tickCards,Game,tickCards(now)),
        Stage("notices"),TICK_ROW(tickNotices,Game,tickNotices(now)),
        Stage("help"),TICK_ROW(tickHelp,Game,tickHelp(now)),
        Stage("enemies"),
        TICK_ROW(tickSpawners,Game,tickSpawners(now)),TICK_ROW(tickArenaTrap,Game,tickArenaTrap(now)),TICK_ROW(tickBosses,Game,tickBosses(now)),
        TICK_ROW(tickSpawnReg,Game,tickSpawnReg(now)),TICK_ROW(tickTrapSteer,Game,tickTrapSteer(now)),
        Feature("tickPerceive",When::Game,[](Runtime& r,uint64_t now,bool){r.tickPerceive(now);},[](const Runtime& r){return (r.config.groupEnemyPerceive&&r.config.groupEnemyAuthority)||r.calmTicks();}),
        Feature("tickPuppets",When::Game,[](Runtime& r,uint64_t now,bool){r.tickPuppets(now,true);},[](const Runtime& r){return r.config.groupEnemyAuthority;}),
        TICK_ROW(tickSound,Game,tickSound(now)),
        TICK_ROW(tickEnemyAnim,Game,tickEnemyAnim(now)),TICK_ROW(tickHandsWatch,Game,tickHandsWatch(now)),TICK_ROW(tickHunts,Game,tickHunts(now)),
        Stage("lab"),
#ifndef MOD_FAKE_NETWORK
        TICK_ROW(tickLabTitans,Game,tickLabTitans(now)),
#endif
        TICK_ROW(tickAnimCopy,Game,tickAnimCopy(now,gameContext)),TICK_ROW(tickWriteWatch,Game,tickWriteWatch(now)),TICK_ROW(tickRoomExit,Game,tickRoomExit(now)),
        TICK_ROW(tickBossState,Game,tickBossState(now,gameContext)),TICK_ROW(tickGodmode,Game,tickGodmode(now,gameContext)),
        TICK_ROW(tickMuleAt,Game,tickMuleAt(now,gameContext)),TICK_ROW(tickBtAreas,Game,tickBtAreas(now,gameContext)),
        TICK_ROW(tickGazerWatch,Game,tickGazerWatch(now)),
        TICK_ROW(tickBtProbe,Game,tickBtProbe(gameContext)),TICK_ROW(tickPromptLab,Game,tickPromptLab(gameContext)),
#ifndef COOP_RELEASE
        TICK_ROW(tickUiProbe,Always,tickUiProbe(gameContext)),   // the native-UI lab (uiprobe.h) is not in the player build
#endif
    };
    constexpr TickRow TickLast[]={
        Stage("body"),Feature("tickBody",When::Game,[](Runtime& r,uint64_t,bool){r.tickBody();},[](const Runtime& r){return bool(r.body);}),
        Stage("pad"),TICK_ROW(tickUi,Always,tickUi()),TICK_ROW(tickPad,Always,tickPad()),TICK_ROW(notePose,Always,notePose()),
    };
#undef TICK_ROW
    // One segment of the table, in order (game thread, under the runtime lock).
    template<size_t N> void runTickRows(Runtime& r,const TickRow(&rows)[N],uint64_t now,bool gameContext){
        for(auto& row:rows){
            if(row.stage){r.stage=row.stage;r.stages.enter(row.stage,mod::nowUs());continue;}
            if(row.when!=When::Always&&!gameContext)continue;
            if(row.when==When::Twin&&!r.twin)continue;
            if(row.on&&!row.on(r))continue;
            r.runFeature(row.name,[&]{row.run(r,now,gameContext);});
        }
    }
    }  // namespace
    bool Runtime::tickOnce(std::string& err,bool gameContext) {
        std::lock_guard<std::timed_mutex> guard(mutex);
        stages.tick("start",mod::nowUs());++tickId;
        if(const auto line=stages.hitch(mod::nowUs());!line.empty())note(line.c_str());
        if(failed) {err=failure;return false;}
        try {
            if(gameContext)sampleCutscene(mod::cutscene::Callback::Tick);
            auto clock=mod::nowUs();auto now=clock/1000;
            runTickRows(*this,TickFirst,now,gameContext);
            // Group play: the marks of the players near, passed on by the server (the sender's name as its roster gave it).
            if(crowd)for(auto& m:crowd->client().takeMarks())
                diagnostic.Bugmark(m.mark,diag::UtcMs(),m.name.empty()?"player "+std::to_string(m.source):m.name);
            if(lastProvider)providerTick.add(clock-lastProvider);
            lastProvider=clock;++ticks;
            if(auto mark=bugButton.press(modKey(mod::bugmark::Key),mod::bugmark::GroupPrefix(config.playerId),mod::bugmark::GroupBits)) {
                diagnostic.Bugmark(*mark);
                // Group play over the broadcast relay: to the server (its log) and the players near who see this porter.
#ifndef MOD_MUTANT_MARK_GROUP
                if(crowd&&!crowd->client().mark(*mark,now))
                    diagnostic.Line("BUGMARK "+std::to_string(*mark)+" not sent to the server: "+(crowd->client().online()?"at most one every 2 s and 30 an hour":"offline"));
#endif
            }
            if(now>=flightAt){flightAt=now+250;std::ostringstream row;
                row<<"STATE presence="<<cache.available<<" gated="<<cache.gated
                   <<" local="<<cache.local.position[0]<<","<<cache.local.position[1]<<","<<cache.local.position[2];
                diagnostic.Flight(row.str());}

            stages.enter("provider",mod::nowUs());
            cache.sampledAt=now;cache.available=provider->readLocal(cache.local);cache.gated=provider->isInCutsceneOrLoading();
            // Riding along on another player's truck (passenger.h): the porter moves with the truck, not on his feet. The
            // driver's game shows his body from these samples: with no speed it holds still at the truck's side
            // instead of running beside it.
            if(cache.available&&(rider.riding()||beastSits())){cache.local.velocity={0,0,0};cache.local.flags|=ds::Passenger;}   // (on a monster's back too: beastRiderAt)
            // Sitting down to rest: the porter's own Is_TakeABreak (his rest state writes it).
            if(cache.available&&sampler){auto a=anchorNow();if(a.entity){auto v=mod::puppet::readFloatVariable(*sampler,a.entity,sampler->base+0x3d09910,"Is_TakeABreak",restVar);
                // A bool control's byte read as a float is a denormal, which the game's floating-point mode takes for zero: the bits.
                uint32_t bits=0;if(v)std::memcpy(&bits,&*v,4);bool resting=(bits&0xff)!=0;if(resting)cache.local.flags|=ds::Rest;
                if(resting!=localResting){localResting=resting;note(resting?"REST this porter sits down to rest\n":"REST this porter is up again\n");}}}
            if(cache.available&&calmRun())cache.local.flags|=ds::Calm;   // a job whose players the world's enemies leave alone: the others' games leave him alone too
            runTickRows(*this,TickProvider,now,gameContext);
            runTickRows(*this,TickJobs,now,gameContext);
            // The porter's own animation controls (controls.h), every frame: a one-frame pulse is seen only so.
            stages.enter("controls",mod::nowUs());
            runFeature("controls",[&]{
            bool othersUp=others&&others->connected();   // other players (others.h) get the controls, at their own rate
            othersControls.store(othersUp,std::memory_order_relaxed);
            controlsWanted.store(config.partnerAnimation&&cache.available&&sampler&&othersUp,std::memory_order_release);
            if(config.partnerAnimation&&cache.available&&sampler&&othersUp){auto a=anchorNow();
                std::lock_guard<std::mutex> controlsGuard(controlsLock);
                std::array<uint8_t,ds::AnimationBoolBytes> held{};std::array<float,ds::AnimationFloats> floats{};
                controlEntity=a.entity;
                if(a.entity&&mod::controls::readPorter(*sampler,a.entity,animatorVtable,controlBinding,held,floats)){
                    if(controlBinding.rebound){controlBinding.rebound=false;std::ostringstream o;
                        o<<"CONTROLS the porter's animation manager has "<<controlBinding.count<<" controls; not mirrored ("<<controlBinding.unknown.size()<<"):";
                        for(auto& n:controlBinding.unknown)o<<" "<<n;
                        o<<"\n";note(o.str().c_str());}
                    // Lab (record_animation): a sent sample into the presence log, on its clock, for a stand-in to replay.
                    auto record=[this](const ds::Animation& sent){if(!config.recordAnimation||!presence||presence->stopped())return;
                        auto pay=ds::encodeAnimationPayload(sent);
                        static const char hex[]="0123456789abcdef";std::string h;h.reserve(pay.size()*2);for(auto b:pay){h+=hex[b>>4];h+=hex[b&15];}
                        writePresence("{\"t_us\":"+std::to_string(mod::nowUs())+",\"animation\":\""+h+"\"}\n");};
                    othersGather.add(held,floats);auto mine=othersGather.current();
                    // The carts he tows; the copies shown here for others stay out.
                    if(config.othersCarts&&a.pose.available&&cartScan.due(now)){
                        auto towed=mod::carts::towed(censusNow().carts(*sampler),mod::puppet::transform(a.pose).position,otherCartIds());
                        cartScan.found(!towed.empty());
                        mine.cartCount=uint8_t(std::min(towed.size(),mine.carts.size()));for(size_t i=0;i<mine.cartCount;++i)mine.carts[i]=towed[i];
                        if(towed.size()!=groupCartsNoted){groupCartsNoted=towed.size();note(("CART this porter tows "+std::to_string(groupCartsNoted)+" floating carriers (to the others)\n").c_str());}}
                    // Their whole final skeleton pose (skeleton.h), in what the sample leaves of the server's limit.
                    runFeature("skeletonSay",[&]{skeletonSay(a.entity,mine,now);});
                    if(others->animation(mine,now))record(mine);   // what the others were sent
                    othersGather.sent();}}
            });
            stages.enter("start",mod::nowUs());
            // A bounded, read-only observation; never writes story or save state.
            if(game&&cache.available&&sampler&&now>=nextProgressRead){
                auto progress=mod::join::ProgressReader(*sampler).read();nextProgressRead=now+1000;
                if(progress.reason!=progressReason){progressReason=progress.reason;   // why an episode is (not) known, once per change
                    note(("PROGRESS episode="+(progress.value.episode==ds::UnknownProgress?std::string("unknown"):std::to_string(progress.value.episode))+" reason="+progress.reason+"\n").c_str());}
            }
            if(gameContext){
                bool nextPhoto=false;
#ifdef MOD_FAKE_NETWORK
                nextPhoto=fakePhotoMode.load();
                {mod::ui::State fake;fake.flagsKnown=true;fake.flags=fakeUiFlags.load();pauseOnlyNow=mod::photomode::pausedOnly(fake);terminalNow=mod::ui::terminalOpen(fake);}
#else
                // Photo Mode, or a pause menu with nothing else going on (photo_mode.h): the others stay, frozen.
                pauseOnlyNow=false;terminalNow=false;gameStateNow=0;
                if(sampler){auto ui=mod::ui::read(*sampler,sampler->base,cache.available);
                    nextPhoto=mod::photomode::active(ui);pauseOnlyNow=mod::photomode::pausedOnly(ui);terminalNow=mod::ui::terminalOpen(ui);gameStateNow=ui.flagsKnown?ui.flags:0;}
#endif
                nextPhoto=nextPhoto||pauseOnlyNow;
                if(nextPhoto!=photoModeNow){
                    photoModeNow=nextPhoto;
                    const char* what=pauseOnlyNow?"PAUSE menu open":"PHOTO mode on";
                    if(nextPhoto)note((std::string(what)+": freezing "+std::to_string(otherBodies?otherBodies->size():0)+" other bodies\n").c_str());
                    else note(("PHOTO mode off: resuming other bodies (grace "+std::to_string(mod::photomode::ResumeGraceMs)+" ms)\n").c_str());
                }
                photoGuard.step(photoModeNow,now,otherBodies?otherBodies->keys():std::vector<uint64_t>{});
            }
            if(game&&cache.available&&gameContext) {
                // What the porter is doing, from his own animation variables (read-only): sprint and crouch.
                auto anchor=anchorNow();
                stages.enter("actions",mod::nowUs());
                if(anchor.entity){auto a=mod::puppet::readActions(*sampler,anchor.entity,animatorVtable,actionCache);
                    cache.local.flags|=uint16_t(a&0xffff);cache.local.action=uint8_t((a>>16)&31);}
                // In the private room the game uses this porter's own double: tell the other players, whose games then hide us.
                // Same for a game event or cutscene: they hide us instead of showing a porter in a cutscene pose.
                // In Photo Mode this porter is still standing in the world (do not mark PrivateRoom).
                const bool eventNow=gameEvent?gameEvent():inEvent;
                if(anchor.entity&&twin&&(doubleBusy(anchor.entity)||(eventNow&&!photoModeNow)))cache.local.flags|=ds::PrivateRoom;
                // Down, caught by BTs or holding his breath (vitals.h), read ten times a second; it goes out in this porter's presence.
                if(now>=vitalsAt){
                    vitalsAt=now+100;auto v=mod::vitals::read(*sampler,anchor.entity);
#ifdef MOD_FAKE_NETWORK
                    if(fakeVitalsSet)v=fakeVitals;   // mod_test_set_vitals: the fake porter's state
#endif
                    vitalsFlags=vitalsReport.flags(now,v);
                    if(!(v==vitalsSeen)){vitalsSeen=v;note(("VITALS known="+std::to_string(v.known)+" dead="+std::to_string(v.dead)+" caught="+std::to_string(v.caught)+" crouch="+std::to_string(v.crouch)+" quiet="+std::to_string(v.quiet)+"\n").c_str());}}
                cache.local.flags|=vitalsFlags;
                // A call-out (the shout key), from the upper-body layer's two values.
                {bool callingNow=mod::vitals::calling(mod::puppet::readFloatVariable(*sampler,anchor.entity,animatorVtable,"Basic_Upper_Type",callTypeVar),
                                                     mod::puppet::readFloatVariable(*sampler,anchor.entity,animatorVtable,"Basic_Upper_Force_Type",callForceVar));
#ifdef MOD_FAKE_NETWORK
                    if(fakeCall)callingNow=true;   // mod_test_set_call: the fake porter calls out
#endif
                    if(callingNow!=callSeen){callSeen=callingNow;note(callingNow?"CALL the porter calls out\n":"CALL over\n");}
                    cache.local.flags|=callReport.flags(now,callingNow);}
                stages.enter("start",mod::nowUs());
            }
            bool jumped=cache.available&&(cache.local.flags&ds::Teleport);   // the provider's own flag, on the tick it rose
            // The other players' sessions read this porter from here (each keeps the jump until it has sent it).
            if(others){mod::others::Local l;l.state=cache.local;l.available=cache.available;l.gated=cache.gated;l.jumped=jumped;l.sampledAt=cache.sampledAt;l.area=gameArea;
                if(gameContext&&cache.available)groupGaugesInto(l.state,now);   // group_signals: blood and stamina in presence (groupsignals.h)
#ifndef MOD_MUTANT_PHOTO_HIDES
                l=photoGuard.filterLocal(l);
#endif
                others->local(l);}
            if(game){poseAvailable=cache.available;poseReason=game->reason();}
            // Read-only, explicit per-process command; also usable with the ordinary self-tick provider.
            runFeature("vehicle monitor",[&]{
            if(vehicleMonitor) {
                if(commandWaiting(vehicleCommand)) {
                    auto command=takeCommand(vehicleCommand,"vehicle");
                    note(vehicleMonitor->command(command,mod::runStamp(),clock)?"VEHICLE command accepted\n":"VEHICLE ignored command for another process or malformed command\n");
                }
                auto row=vehicleMonitor->tick(clock);if(!row.empty())note(row.c_str());
            }
            });
            runTickRows(*this,TickCull,now,gameContext);
            provider->applyRemote({});   // the presence log's row for this tick (providers.h); nobody is shown through it
            repTickStart();
            stage="puppet";stages.enter("puppet",mod::nowUs());
            runFeature("puppet",[&]{
            if(puppet&&gameContext) {
                if(!puppet->armed()&&std::filesystem::exists(puppetCommand)) {
                    auto command=readConfig(puppetCommand);
                    if(command=="spawn "+mod::runStamp()+"\n") {
                        if(!std::filesystem::remove(puppetCommand))throw std::runtime_error("cannot consume puppet command");
                        note("PUPPET command consumed for this process; one experiment only\n");puppet->arm();
                    } else if(!staleCommandNoted){note("PUPPET ignored command for another process\n");staleCommandNoted=true;}
                }
                puppet->tick(now,true);
#ifdef MOD_PUPPET_DOUBLE_RESOURCE
                if(puppet->actor()&&!ownedBody){
                    // Created visible and awake; the double backend takes only a parked body, so park it first.
                    ownedBody=puppet->actor();if(parkVisible)parkVisible(ownedBody,false);if(parkSleep)parkSleep(ownedBody,true);
                    note("BODY own body parked and ready for the double backend\n");}
#endif
            }
            });
            runTickRows(*this,TickBodies,now,gameContext);
            // Lab: one reading of the time and the weather where the porter stands (puppet.environment); read-only.
            runFeature("environment",[&]{
            if(environmentReader&&commandWaiting(environmentCommand)) {
                auto command=takeCommand(environmentCommand,"environment");
                if(auto l=mod::commands::arguments(command,"flow",mod::runStamp())){flowLine(*l);return;}
                if(auto l=mod::commands::arguments(command,"labels",mod::runStamp())){labelsLine(*l);return;}   // `labels all|few|none|crates N|load` (mod_runtime_labels.cpp)
                if(auto l=mod::commands::arguments(command,"scenery",mod::runStamp())){sceneryLine(*l);return;}   // `scenery put|move|clear|list` (mod_runtime_scenery.cpp)
                if(auto l=mod::commands::arguments(command,"cargoput",mod::runStamp())){   // lab: `cargoput INDEX X Y Z` (game axes): a record that lies in the world, put somewhere else
                    std::istringstream in(*l);uint32_t index=0;std::array<double,3> at{};uint64_t manager=0,slot=0;bool ok=false;
                    if(in>>index>>at[0]>>at[1]>>at[2]&&sampler->read(cargoManagerSlot,&manager,8)&&manager&&mod::cargo::readRecordField(*sampler,manager,index,mod::game::DSBaggage2::Handle,&slot,8))ok=moveCargo(index,slot,at);
                    note(("CARGOPUT record "+std::to_string(index)+(ok?" moved":" not moved")+"\n").c_str());return;}
                if(auto l=mod::commands::arguments(command,"cargolose",mod::runStamp())){   // lab: `cargolose INDEX`: the game's own "this case is out of the world" for a record
                    std::istringstream in(*l);uint32_t index=0;uint64_t manager=0,slot=0;namespace rc=mod::ruinedcargo;
                    const bool ok=in>>index&&index<mod::game::DSBaggage2Manager::RecordCount&&sampler->read(cargoManagerSlot,&manager,8)&&manager&&mod::cargo::readRecordField(*sampler,manager,index,mod::game::DSBaggage2::Handle,&slot,8)&&slot;
                    if(ok)reinterpret_cast<void(*)(uint64_t,uint32_t,int)>(uint64_t(sampler->base+rc::DestroyRva))(manager+mod::game::DSBaggage2Manager::Records+index*mod::game::DSBaggage2Manager::RecordStride,rc::OutOfWorld,2);
                    note(("CARGOLOSE record "+std::to_string(index)+(ok?" given up\n":" is no case\n")).c_str());return;}
                if(auto l=mod::commands::arguments(command,"sky",mod::runStamp())){environmentLine(*l);return;}   // `sky music list|play ID|stop`
                if(!mod::environment::readCommand(command,mod::runStamp())){note("ENVIRONMENT ignored command for another process or malformed command\n");return;}
                std::array<double,3> position{cache.local.position[0],cache.local.position[2],cache.local.position[1]};
                if(!cache.available)position.fill(std::nan("")); // no stale porter position for a weather query in menus
                note(mod::environment::row(environmentReader->read(position)).c_str());
            }
            });
            runTickRows(*this,TickGroup,now,gameContext);
            if(gameContext&&muleFixLogAt&&now>=muleFixLogAt){muleFixLogAt=0;muleFixDump(muleFixUuid,"later");}
            runTickRows(*this,TickPanels,now,gameContext);
            // The player's controls, locked while a dialogue of ours is up, back once it has closed and its keys are up (dialog.h Hold).
            // The story dialogs (storydialog.h) hold them the same way.
            if(gameContext&&((dialogState==1&&dialogApi&&dialogApi->settle)||storyDialogPort)){bool held=false;for(unsigned vk:mod::dialog::AnswerKeys)held=held||rawKeyDown(vk);
                if(dialogState==1&&dialogApi&&dialogApi->settle)FEATURE(dialogApi->settle(held,now));
                if(storyDialogPort)FEATURE(storyDialogs.settle(*storyDialogPort,held,now));}
            runTickRows(*this,TickScreens,now,gameContext);
#ifndef COOP_RELEASE
            stage="feature module";stages.enter("feature module",mod::nowUs());
            if(gameContext&&featHost)FEATURE(featHost->tick(mod::nowMs()));
#endif
            stage="cargo command";stages.enter("cargo command",mod::nowUs());
            runFeature("lab commands",[&]{
#ifdef MOD_FAKE_NETWORK
            // The fake world has no cargo calls, so nothing there takes puppet.cargo. It takes the one line whose effect is
            // the mod's own: catcherat_end for the fight this game shows for a visit (runSpawner). Every other line has no
            // handler here and is dropped, as it would be when it expires.
            while(gameContext&&commandInbox.pending("puppet.cargo")){
                auto line=*commandInbox.take("puppet.cargo");++achCommands;   // a lab line taken (achievements.h)
                auto spawn=mod::spawners::parse(line,mod::runStamp());
                if(spawn&&spawn->verb==mod::spawners::Verb::CatcherAtEnd&&fights&&fights->shown())runSpawner(*spawn,anchorNow(),gameContext);}
#endif
#ifndef COOP_RELEASE
            if(gameContext&&labAsset)tickLabAsset(now);
#endif
            if(cargoCreate&&gameContext&&commandWaiting(cargoCommand))runLabLine(gameContext,now);   // the interpreter: mod_runtime_lab.cpp
});
            stage="continue";stages.enter("continue",mod::nowUs());
            runFeature("auto continue",[&]{
            if(continueLastSave&&gameContext) {
                if(continueAgain){continueAgain=false;autoContinue.again(now-startedAt);autoNoted=false;note("AUTO continue asked again (test command)\n");}
                const bool named=!config.autoLoad.empty()&&(!ssLoadChecked||ssLoadSpec)&&!autoLoadPace.done();   // auto_load's save goes alone
                if(autoContinue.tick(now-startedAt,cache.available,named)){continueLastSave();if(autoContinue.calls()==1)note("AUTO continue: asking the game to load the last save\n");}
                if(autoContinue.done()&&!autoNoted){autoNoted=true;note(("AUTO in game after "+std::to_string((now-startedAt)/1000)+" s, "+std::to_string(autoContinue.calls())+" requests\n").c_str());}
            }
            });
            runTickRows(*this,TickLast,now,gameContext);
            repTickEnd(now);
            stage="idle";stages.enter("idle",mod::nowUs());
            if(gameContext){auto line=stages.report(mod::nowUs());if(!line.empty()){note(line.c_str());
                note(("CONTROLS read between ticks: "+std::to_string(frameSamples.exchange(0))+" frames in the last minute\n").c_str());}
}
            if(gameContext&&now>=gameFramesAt+15000){const uint64_t frames=gameFrames.exchange(0);if(gameFramesAt)note(("FRAMES "+std::to_string(frames)+" game frames in the last 15 s ("+std::to_string(frames/15)+" a second)\n").c_str());gameFramesAt=now;}
            if(!cache.available && !game) {err="provider unavailable during tick";note(err.c_str());return false;}
            return true;
        }catch(const std::exception& e){err=e.what();return false;}
    }
    std::string Runtime::featureName(const char* call){
        const char* end=std::strchr(call,'(');return end?std::string(call,size_t(end-call)):std::string(call);}
    bool Runtime::featureStopped(const char* call) const {
        const auto name=featureName(call);
        for(auto& s:stoppedFeatures)if(s==name)return true;
        return false;
    }
    void Runtime::stopFeature(const char* call,const char* what){
        const auto name=featureName(call);
        if(std::find(stoppedFeatures.begin(),stoppedFeatures.end(),name)==stoppedFeatures.end())stoppedFeatures.push_back(name);
        // A game function this build does not have as pinned, found by the feature itself: off as at the start-up (featureoff.h).
        if(mod::featureoff::isMismatch(what)){
            health.refuse(name,"off: a game function differs in this game build ("+std::string(what)+"); the rest of OpenStrand keeps running",mod::nowMs());
            if(featuresOff.off(name,what))note((mod::featureoff::line(name,what)+"; the rest of the mod keeps running\n").c_str());
            return;}
        health.refuse(name,"stopped after an error ("+std::string(what)+"); the rest of OpenStrand keeps running",mod::nowMs());
        note(("FEATURE "+name+" stopped for this session after an error: "+what+"; the rest of the mod keeps running\n").c_str());
    }
    void Runtime::tickLoop() {
        mod::FixedRate schedule(50000);
        while(running) {
            auto now=mod::nowUs();
            if(schedule.due(now)) {
                std::string err;
                if(!tickOnce(err)) {std::lock_guard<std::timed_mutex> guard(mutex);if(!failed){failed=true;failure=err;}running=false;try{note(err.c_str());}catch(...){}break;}
            }
            auto wait=schedule.deadline>mod::nowUs()?schedule.deadline-mod::nowUs():0;
            std::this_thread::sleep_for(std::chrono::microseconds(std::min<uint64_t>(std::max<uint64_t>(wait,500),5000)));
        }
    }
    Runtime::~Runtime() {
        running=false;if(ticker.joinable())ticker.join();if(worker.joinable())worker.join();
        mod::missionsteps::uninstall();mod::missionstart::uninstall();mod::worldcargo::uninstall();std::this_thread::sleep_for(std::chrono::milliseconds(50));
        // Capsules out of the world while their bodies still exist; the camera detours and the save kick's slot back before this module goes.
        try{if(collide&&collideApi)collide->releaseAll(*collideApi);}catch(...){}
        try{mod::ridecam::uninstall();mod::saveguard::uninstall();std::this_thread::sleep_for(std::chrono::milliseconds(50));}catch(...){}
        mod::ruinedcargo::uninstall(); // an order's destroyed case is the game's again
        mod::catchfeed::uninstall();   // the notify's entry back (its trampoline stays mapped for a thread still inside)
        vehicleTackleReset(nullptr);
        {std::string ignore;mod::loginticket::uninstall(ignore);}   // the Steam ticket guard's detour back
        mod::gazerhook::uninstall();   // A7 observation (if a lab line installed it): the update detour back, queued events dropped
        if(mod::warshell::installed())mod::warshell::uninstall();   // the launcher fire's observation detour back (war_shells)
        if(mod::throwsend::installed())mod::throwsend::uninstall();   // the throwable ejector's observation detour back (throw_send)
        stopHandPrompt("shutdown",mod::nowMs());
        try{for(const auto& line:mod::hudrow::rowShutdown())note((line+"\n").c_str());}catch(...){}   // restore HUD hooks and glyph opacity before unload
        try{shutdownStoryDialogs();}catch(...){}   // a dialogue of ours closed, its two handler slots back
        try{if(dialogApi&&dialogApi->release)dialogApi->release();}catch(...){}   // the player's controls, if a dialogue of ours still holds them (dialog.h Hold)
        try{shutdownStoryPanel();}catch(...){}   // the story display hidden and its HUD tap out before the HUD slot goes back
#ifndef COOP_RELEASE
        try{for(const auto& line:uiProbe.shutdown())note((line+"\n").c_str());mod::uiprobe::shutdown();}catch(...){}   // the UI probe's input lock, its HUD tap and dialogue slots
#endif
        try{if(mod::uinative::shutdown())std::this_thread::sleep_for(std::chrono::milliseconds(50));}catch(...){}   // the HUD slot back; a HUD update still inside returns through this module
        try{if(worldLight)worldLight->leave(liveWrite);}catch(...){}   // the light of a job: the game's list has its place and asks nothing of this module any more
        {std::string why;try{if(!restoreHooks(why))note(("shutdown: hooks left in place: "+why+"\n").c_str());}catch(...){}}   // the slots the game's workers call into this module go back first
        mod::cutscene::native::shutdown();
        mod::handin::native::shutdown();
        // Debug registers of the write watch cleared on every thread and its handler removed before this module goes.
        mod::writewatch::engine::shutdown();
        // The weapon slot overflow's detours point into this module: the game's bytes go back before it unloads, then a
        // moment for a job thread still inside allocate(). Overflow slots in use stay (their memory is not the module's).
        try{stopPerceive();}catch(...){}   // the stimuli and the detours into this module: out first
        try{stopEntityListener();}catch(...){}   // the world's listener list points into this module: out of it first
        if(mod::whaleclamp::installed())mod::whaleclamp::uninstall();
        if(mod::moverclamp::installed())mod::moverclamp::uninstall();
        if(mod::bossmirror::Glue::stopArena())std::this_thread::sleep_for(std::chrono::milliseconds(50));
        if(mod::bossmirror::hook::installed()){mod::bossmirror::hook::uninstall();std::this_thread::sleep_for(std::chrono::milliseconds(50));}
        if(mod::weaponslots::installed()){mod::weaponslots::uninstall();std::this_thread::sleep_for(std::chrono::milliseconds(50));}
        // All async readers must finish while their sampler, logs and Winsock
        // still exist (member destruction used to happen after Close/WSACleanup).
        stackJob.wait();likesJob.wait();rescueJob.wait();pullJob.wait();gestureJob.wait();rosterJob.wait();
        voiceJob.wait();onlineJob.wait();noticeJob.wait();dialogJob.wait();chatHudJob.wait();
        spectateCamJob.wait();spectateStackJob.wait();spectateHudJob.wait();travelNativeJob.wait();helpJob.wait();
        pinsApiJob.wait();tagJob.wait();
        discovery.reset();serverWorldLink.reset();liveReader.reset();handCourier.reset();
        mapLink.reset();rosterMapLink.reset();deliveryBoard.reset();enemyCourier.reset();deliveryCourier.reset();
        if(others){try{others->clear(mod::nowMs());}catch(...){}}
        relayStop();
        playerColours.reset();
        if(quickWheel){quickWheel->close();if(quickNative.setActive)quickNative.setActive(false);}
        try{endedSave();}catch(...){}
        try{askStop();}catch(...){}try{groupMenuStop();}catch(...){}   // the keys and the mouse back; its thread ends within a read's time-outs
        if(debugPanel){debugPanel->close();if(panelKeysTaken&&panelKeys.give)panelKeys.give();panelKeysTaken=false;}menuOpenNow=false;menuListening=false;
        if(chatBox)chatBox->close();chatTyping=false;chatLink.reset();   // its thread ends within a read's time-outs
        try{if(flycamCamera&&flycamCamera->held())flycamStop("shutdown");}catch(...){}   // the camera off the stack, the world around Sam again
        spectateStop("shutdown");spectator.reset();
        if(travelRead.valid())travelRead.wait(); // End travel HTTP work before socket teardown.
        if(storyPolicyRead.valid())storyPolicyRead.wait();
        if(infoRead.valid())infoRead.wait();   // a read of the server page ends within its time-outs
        parkedCourier.reset();
        strandPoller.reset();   // its thread ends within a read's time-outs, before the sockets' library goes
        lostReader.reset();
        signReader.reset();
        footpathPoller.reset(); // its thread ends within a read's time-outs, before logs and sockets go
        pinsLink.reset();   // the same for the map pins' link
        padShared.enabled=false;{std::lock_guard<std::mutex> l(padShared.lock);padShared.player.stop();}
        chatTyping=false;spectatingNow=false;listKey=0;writesNow=0;digitsNow=false;
        diagnostic.Close();
#ifdef _WIN32
        if(wsa)WSACleanup();
        if(presenceLog!=INVALID_HANDLE_VALUE)CloseHandle(presenceLog);
#else
        if(presenceLog!=-1)close(presenceLog);
#endif
        log.close();   // the one flush to the disk
    }

    // A7 observation (`gazerwatch 1`): the detour only records death edges. Drain them here, on the game thread, and
    // drop everything when the gazer manager changes (a load made another world: its actor addresses are stale).
    void Runtime::tickGazerWatch(uint64_t now) {
        (void)now;
        if (!mod::gazerhook::observing()) return;
        uint64_t manager = 0;
        if (sampler && sampler->read(sampler->base + mod::game::GazerManager::Slot, &manager, sizeof manager))
            mod::gazerhook::worldMarker(manager);
        for (const auto& e : mod::gazerhook::drain()) {
            std::ostringstream o;
            o << "GAZERWATCH death id " << e.id << " cause " << e.reason << " killer " << e.killer
              << " flags " << e.flags << " at " << int(e.pos[0]) << "," << int(e.pos[1]) << "," << int(e.pos[2]) << "\n";
            note(o.str().c_str());
        }
    }

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
