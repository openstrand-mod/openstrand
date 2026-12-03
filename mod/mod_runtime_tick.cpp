#include "runtime.h"
#include "cargo_snapshot.h"
#include "recprobe.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    bool Runtime::tickOnce(std::string& err,bool gameContext) {
        std::lock_guard<std::timed_mutex> guard(mutex);
        stages.enter("start",mod::nowUs());++tickId;
        if(failed) {err=failure;return false;}
        try {
            if(gameContext)sampleCutscene(mod::cutscene::Callback::Tick);
            auto clock=mod::nowUs();auto now=clock/1000;
            if(gameContext)tickCutvote(now);
            if(gameContext)tickHandin();
            if(core)for(auto& e:core->takeCargo(mod::bugmark::WireType))
                if(auto mark=mod::bugmark::Decode(e))diagnostic.Bugmark(*mark);
            // Group play: the marks of the players near, passed on by the server (the sender's name as its roster gave it).
            if(crowd)for(auto& m:crowd->client().takeMarks())
                diagnostic.Bugmark(m.mark,diag::UtcMs(),m.name.empty()?"player "+std::to_string(m.source):m.name);
            if(lastProvider)providerTick.add(clock-lastProvider);
            lastProvider=clock;++ticks;
            if(auto mark=config.group?bugButton.press(modKey(mod::bugmark::Key),mod::bugmark::GroupPrefix(config.playerId),mod::bugmark::GroupBits)
                                     :bugButton.press(modKey(mod::bugmark::Key),config.slot)) {
                diagnostic.Bugmark(*mark);
                if(core&&core->connected()&&!config.group)core->queueCargo(mod::bugmark::Encode(*mark));
                // Group play over the broadcast relay: to the server (its log) and the players near who see this porter.
#ifndef MOD_MUTANT_MARK_GROUP
                if(crowd&&!crowd->client().mark(*mark,now))
                    diagnostic.Line("BUGMARK "+std::to_string(*mark)+" not sent to the server: "+(crowd->client().online()?"at most one every 2 s and 30 an hour":"offline"));
#endif
            }
            if(now>=flightAt){flightAt=now+250;std::ostringstream row;
                row<<"STATE presence="<<cache.available<<" gated="<<cache.gated<<" link="<<(core&&core->connected())
                   <<" sent="<<sent<<" received="<<received<<" dropped="<<dropped
                   <<" local="<<cache.local.position[0]<<","<<cache.local.position[1]<<","<<cache.local.position[2]
                   <<" partner="<<cache.remote.state.position[0]<<","<<cache.remote.state.position[1]<<","<<cache.remote.state.position[2];
                diagnostic.Flight(row.str());}

            stages.enter("provider",mod::nowUs());
            cache.sampledAt=now;cache.available=provider->readLocal(cache.local);cache.gated=provider->isInCutsceneOrLoading();
            // Riding along on the partner's truck (passenger.h): the porter moves with the truck, not on his feet. The
            // partner's game shows his body from these samples: with no speed it holds still at the truck's side
            // instead of running beside it.
            if(cache.available&&rider.riding()){cache.local.velocity={0,0,0};cache.local.flags|=ds::Passenger;}
            // Sitting down to rest: the porter's own Is_TakeABreak (his rest state writes it).
            if(cache.available&&sampler){auto a=anchorNow();if(a.entity){auto v=mod::puppet::readFloatVariable(*sampler,a.entity,sampler->base+0x3d09910,"Is_TakeABreak",restVar);
                // A bool control's byte read as a float is a denormal, which the game's floating-point mode takes for zero: the bits.
                uint32_t bits=0;if(v)std::memcpy(&bits,&*v,4);bool resting=(bits&0xff)!=0;if(resting)cache.local.flags|=ds::Rest;
                if(resting!=localResting){localResting=resting;note(resting?"REST this porter sits down to rest\n":"REST this porter is up again\n");}}}
            if(gameContext)forgetCartsAtWorldChange();   // before any cart read or move this tick
            stages.enter("route",mod::nowUs());
            tickRoute(now);
            stages.enter("jobs",mod::nowUs());
            tickJobs(now);
            tickStrandbox(now);
            tickJobBoard(now);
            // The porter's own animation controls (controls.h), every frame: a one-frame pulse is seen only so.
            stages.enter("controls",mod::nowUs());
            bool othersUp=others&&others->connected();   // other players (others.h) get the controls too, at their own rate
            othersControls.store(othersUp,std::memory_order_relaxed);
            controlsWanted.store(config.partnerAnimation&&cache.available&&sampler&&core&&(core->connected()||othersUp),std::memory_order_release);
            if(config.partnerAnimation&&cache.available&&sampler&&core&&(core->connected()||othersUp||twinMode==TwinMode::Echo)){auto a=anchorNow();
                std::lock_guard<std::mutex> controlsGuard(controlsLock);
                if(!othersUp&&othersGather.ready())othersGather.reset();
                std::array<uint8_t,ds::AnimationBoolBytes> held{};std::array<float,ds::AnimationFloats> floats{};
                controlEntity=a.entity;
                if(a.entity&&mod::controls::readPorter(*sampler,a.entity,animatorVtable,controlBinding,held,floats)){
                    if(controlBinding.rebound){controlBinding.rebound=false;std::ostringstream o;
                        o<<"CONTROLS the porter's animation manager has "<<controlBinding.count<<" controls; not mirrored ("<<controlBinding.unknown.size()<<"):";
                        for(auto& n:controlBinding.unknown)o<<" "<<n;
                        o<<"\n";note(o.str().c_str());}
                    if(twinMode==TwinMode::Echo){ds::Animation e;e.held=held;e.floats=floats;
                        if(echoHave)for(size_t k=0;k<held.size();++k)e.rose[k]=uint8_t(held[k]&~echoLast[k]);
                        echoLast=held;echoHave=true;echoControls.emplace_back(now,e);}
                    controlGather.add(held,floats);
                    // Lab (record_animation): a sent sample into the presence log, on its clock, for a stand-in to replay.
                    auto record=[this](const ds::Animation& sent){if(!config.recordAnimation||!presence||presence->stopped())return;
                        auto pay=ds::encodeAnimationPayload(sent);
                        static const char hex[]="0123456789abcdef";std::string h;h.reserve(pay.size()*2);for(auto b:pay){h+=hex[b>>4];h+=hex[b&15];}
                        writePresence("{\"t_us\":"+std::to_string(mod::nowUs())+",\"animation\":\""+h+"\"}\n");};
                    if(othersUp){othersGather.add(held,floats);auto mine=othersGather.current();
                        // The carts he tows, as in the partner's sample; the copies shown here for others stay out.
                        if(config.othersCarts&&a.pose.available){
                            auto towed=mod::carts::towed(mod::carts::read(*sampler,sampler->base),mod::puppet::transform(a.pose).position,otherCartIds());
                            mine.cartCount=uint8_t(std::min(towed.size(),mine.carts.size()));for(size_t i=0;i<mine.cartCount;++i)mine.carts[i]=towed[i];
                            if(towed.size()!=groupCartsNoted){groupCartsNoted=towed.size();note(("CART this porter tows "+std::to_string(groupCartsNoted)+" floating carriers (to the others)\n").c_str());}}
                        if(others->animation(mine,now)&&!core->connected())record(mine);   // with no partner, what the others were sent
                        othersGather.sent();}
                    // What he holds in his hands, relative to his root: it moves with the mirrored arms (carry_visual).
                    stages.enter("hands",mod::nowUs());
                    {std::array<ds::HeldCase,ds::AnimationHands> hands{};uint8_t count=0;uint64_t manager=0;
                     if(config.carryVisual&&cargoManagerSlot&&a.pose.available&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
                         if(auto inHands=mod::carryplace::readPlaced(*sampler,a.entity,sampler->base+mod::carry::ComponentVtable,manager,mod::puppet::transform(a.pose),true,&handSlots,now))
                             for(auto& p:*inHands)if(count<hands.size())hands[count++]=mod::carryplace::toHeld(p);
                     controlGather.hands(hands,count);
                     if(count!=handsNoted){handsNoted=count;note(("CARRY this porter holds "+std::to_string(count)+" cases in his hands\n").c_str());}}
                    // Driving: the vehicle's wheel joints as the game posed them (wheels.h); the controls stay out of that
                    // sample (the partner does not mirror them on a vehicle, and the datagram must stay under the MTU).
                    auto sample=controlGather.current();
                    // The carts he tows, relative to his root (carts.h); the ones drawn here for the partner stay out.
                    if(config.partnerCart&&a.pose.available){stages.enter("carts",mod::nowUs());
                        auto towed=mod::carts::towed(mod::carts::read(*sampler,sampler->base),mod::puppet::transform(a.pose).position,cartDisplay.ids());
                        sample.cartCount=uint8_t(towed.size());for(size_t i=0;i<towed.size();++i)sample.carts[i]=towed[i];
                        if(towed.size()!=cartsNoted){cartsNoted=towed.size();note(("CART this porter tows "+std::to_string(cartsNoted)+" floating carriers\n").c_str());}}
                    if(config.partnerVehicle&&localVehicle.riding&&localVehicle.entity&&localVehicle.at+1500>now){
                        stages.enter("wheels",mod::nowUs());
#ifdef _WIN32
                        if(auto w=mod::wheels::read(*sampler,localVehicle.entity,localVehicle.kind)){
                            sample.held={};sample.rose={};sample.floats={};sample.skeleton=w->skeleton;sample.jointCount=uint8_t(std::min(w->joints.size(),sample.joints.size()));
                            for(size_t i=0;i<sample.jointCount;++i)sample.joints[i]=mod::wheels::toWire(w->joints[i]);
                            if(!wheelsReadNoted){wheelsReadNoted=true;note(("WHEELS this porter's vehicle: "+std::to_string(sample.jointCount)+" joints of "+std::to_string(w->skeleton)+" sent\n").c_str());}}
#endif
                    }
                    if(core->connected()&&core->sendAnimation(sample,now)){controlGather.sent();
                        record(sample);}}}
            stages.enter("start",mod::nowUs());
            // A bounded, read-only observation; never writes story or save state.
            if(game&&cache.available&&sampler&&now>=nextProgressRead){
                auto progress=mod::join::ProgressReader(*sampler).read();cache.story=progress.value;nextProgressRead=now+1000;
                // Hold the first handshake until the episode is known (the first reads, before the world has loaded,
                // return unknown), but never more than 20 s after the first read.
                if(!firstProgressRead)firstProgressRead=now;
#ifdef MOD_FAKE_NETWORK
                constexpr uint64_t progressWaitMs=0;      // the fake world carries no story data: nothing to wait for
#else
                const uint64_t progressWaitMs=mod::activeTimers().progressWaitMs;
#endif
                cache.progressReady=progress.value.episode!=ds::UnknownProgress||now-firstProgressRead>=progressWaitMs;
                if(progress.reason!=progressReason){progressReason=progress.reason;   // why an episode is (not) known, once per change
                    note(("PROGRESS episode="+(progress.value.episode==ds::UnknownProgress?std::string("unknown"):std::to_string(progress.value.episode))+" reason="+progress.reason+"\n").c_str());}
            }
            if(gameContext){
                bool nextPhoto=false;
#ifdef MOD_FAKE_NETWORK
                nextPhoto=fakePhotoMode.load();
#else
                if(sampler)nextPhoto=mod::photomode::active(mod::ui::read(*sampler,sampler->base,cache.available));
#endif
                if(nextPhoto!=photoModeNow){
                    photoModeNow=nextPhoto;
                    if(nextPhoto)note(("PHOTO mode on: freezing "+std::to_string(otherBodies?otherBodies->size():0)+" other bodies\n").c_str());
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
                // In the private room the game uses this porter's own double: tell the partner, whose core then hides us.
                // Same for a game event or cutscene: the partner hides us instead of showing a porter in a cutscene pose.
                // In Photo Mode this porter is still standing in the world (do not mark PrivateRoom).
                const bool eventNow=gameEvent?gameEvent():inEvent;
                if(anchor.entity&&twin&&(doubleBusy(anchor.entity)||(eventNow&&!photoModeNow)))cache.local.flags|=ds::PrivateRoom;
                // Down or caught by BTs (vitals.h), read ten times a second; the partner is told in his info log.
                if(now>=vitalsAt){
                    vitalsAt=now+100;auto v=mod::vitals::read(*sampler,anchor.entity);
#ifdef MOD_FAKE_NETWORK
                    if(fakeVitalsSet)v=fakeVitals;   // mod_test_set_vitals: the fake porter's state
#endif
                    vitalsFlags=vitalsReport.flags(now,v);
                    if(!(v==vitalsSeen)){vitalsSeen=v;note(("VITALS known="+std::to_string(v.known)+" dead="+std::to_string(v.dead)+" caught="+std::to_string(v.caught)+" crouch="+std::to_string(v.crouch)+"\n").c_str());}}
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
            if(cache.available) {
                // A jump flag must survive until a presence packet carrying it has been sent.
                if(cache.local.flags&ds::Teleport)cache.stickyTeleport=true;else if(cache.stickyTeleport)cache.local.flags|=ds::Teleport;
            }
            // The other players' sessions read this porter from here (each keeps the jump until it has sent it).
            if(others){mod::others::Local l;l.state=cache.local;l.available=cache.available;l.gated=cache.gated;l.jumped=jumped;l.sampledAt=cache.sampledAt;l.area=gameArea;
                if(gameContext&&cache.available)groupGaugesInto(l.state,now);   // group_signals: blood and stamina in presence (groupsignals.h)
#ifndef MOD_MUTANT_PHOTO_HIDES
                l=photoGuard.filterLocal(l);
#endif
                others->local(l);}
            if(game){poseAvailable=cache.available;poseReason=game->reason();}
            // Read-only, explicit per-process command; also usable with the ordinary self-tick provider.
            if(vehicleMonitor) {
                if(commandWaiting(vehicleCommand)) {
                    auto command=takeCommand(vehicleCommand,"vehicle");
                    note(vehicleMonitor->command(command,mod::runStamp(),clock)?"VEHICLE command accepted\n":"VEHICLE ignored command for another process or malformed command\n");
                }
                auto row=vehicleMonitor->tick(clock);if(!row.empty())note(row.c_str());
            }
            // Render at the actual apply time, not the preceding network iteration.
            core->frame(now);provider->applyRemote(cache.remote);
            // The delay follows the link (core): say so when it has moved, so a log shows what the link was like.
            if(core->connected()){uint32_t d=core->presentationDelayMs();if(d>notedDelay+30||d+30<notedDelay){
                std::ostringstream o;o<<"LINK partner shown "<<d<<" ms behind (was "<<notedDelay<<"), round trip "<<std::lround(core->rttMs())<<" ms\n";note(o.str().c_str());notedDelay=d;}}
            stage="cull wait";stages.enter("cull wait",mod::nowUs());
            if(twin&&gameContext)cullQuiet(now);
            repTickStart();
            stage="puppet";stages.enter("puppet",mod::nowUs());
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
            stage="double";stages.enter("double",mod::nowUs());
            if(twin&&gameContext)tickTwin(now);
            // Join-at-host: runs only in the verified game callback. Moves the porter only with join_move native.
            if(config.joinAtHost&&gameContext){
                mod::join::Input input;input.enabled=true;input.gameThread=true;input.connected=core->connected();input.connection=core->connectionSerial();
                input.role=(config.role=="guest"||config.role=="client")?mod::join::Role::Guest:config.role=="host"?mod::join::Role::Host:mod::join::Role::None;
                input.localGameplay=cache.available&&!cache.gated&&twin&&gameEvent&&!inEvent;
                input.local=cache.local;input.host=core->latestPresence(now);
                if(auto plan=joinDecision.tick(input)){
                    if(!joinMover)note(mod::join::wouldMove(*plan).c_str());
                    else{note(mod::join::willMove(*plan).c_str());stage="join move";stages.enter("join move",mod::nowUs());note(joinMover->start(*plan,now).c_str());}
                }
                if(joinMover){stage="join settle";stages.enter("join settle",mod::nowUs());auto line=joinMover->tick(now);if(!line.empty())note(line.c_str());}
            }
            // End join dispatch.
            // Environment dispatch: reads are optional; writes require the independently attested callback.
            if(environmentReader&&(environmentSend||commandWaiting(environmentCommand))) {
                bool requested=false;
                if(commandWaiting(environmentCommand)) {
                    auto command=takeCommand(environmentCommand,"environment");
                    requested=mod::environment::readCommand(command,mod::runStamp());
                    if(!requested)note("ENVIRONMENT ignored command for another process or malformed command\n");
                }
                auto anchor=environmentSend&&gameContext?anchorNow():mod::puppet::Anchor{};
                bool gameplay=cache.available&&!cache.gated&&gameContext&&gameEvent&&!gameEvent()&&!(cache.local.flags&ds::PrivateRoom)&&
                    anchor.entity&&twin&&!doubleBusy(anchor.entity);
                std::array<double,3> position{cache.local.position[0],cache.local.position[2],cache.local.position[1]};
                if(!cache.available)position.fill(std::nan("")); // no stale porter position for a weather query in menus
                if(requested||(environmentSend&&gameplay&&now>=environmentReadAt)) {
                    auto observation=environmentReader->read(position);
                    // A host reads every second: log a reading only when it changed (or a test asked for it), not 3600 lines an hour.
                    auto envRow=mod::environment::row(observation);
                    if(requested||envRow!=environmentLastRow){note(envRow.c_str());environmentLastRow=envRow;}
                    environmentReadAt=now+1000;
                    if(environmentSend&&gameplay&&observation.available&&config.role=="host"){
                        ds::Environment sample{uint32_t(std::min<double>(ds::EnvironmentDayMs-1,std::llround(double(observation.hour)*3600000)))};
                        if(observation.weatherAvailable&&std::isfinite(observation.rainFromMap)){sample.haveRain=true;sample.rain=std::clamp(observation.rainFromMap,-ds::EnvironmentRainMax,ds::EnvironmentRainMax);}
                        core->sendEnvironment(sample,now);}
                }
                if(environmentSync&&gameContext&&now>=environmentApplyAt) {
                    environmentApplyAt=now+1000;
                    mod::environment::Input input;input.enabled=true;input.guest=config.role=="guest"||config.role=="client";
                    input.gameThread=gameContext;input.networkEnforced=gameContext; // dispatch Gate requires network_enforced==1
                    input.gameplay=gameplay;input.connected=core->connected();input.nowMs=now;input.host=core->latestEnvironment(now);input.gamePosition=position;
                    auto line=environmentSync->tick(input);if(!line.empty())note(line.c_str());
                }
                // Shared rain (guest): the host's last rain sample (sent every 30 s) is used for 40 s, placed at the
                // partner's position in this world.
                if(weatherShare&&gameContext) {
                    if(auto e=core->latestEnvironment(now);e&&e->haveRain){hostRain=e->rain;hostRainAt=now;}
                    if(hostRain&&now-hostRainAt>40000)hostRain.reset();
                    std::optional<std::array<double,3>> partnerAt;
                    if(cache.remote.visible){auto& r=cache.remote.state.position;partnerAt=std::array<double,3>{r[0],r[2],r[1]};}
                    weatherShare->tick(now,gameplay&&core->connected(),hostRain,partnerAt);
                }
            }
            // End environment dispatch.
            stage="cargo";stages.enter("cargo",mod::nowUs());
            if(twin&&gameContext)tickCargo(now);
            stage="carry";stages.enter("carry",mod::nowUs());   // ds3
            if(twin&&gameContext)tickCarry(now);
            stage="structures";stages.enter("structures",mod::nowUs());
            if(twin&&gameContext)tickStructures(now);
            stage="enemies";stages.enter("enemies",mod::nowUs());
            if(twin&&gameContext)tickEnemies(now);
            if(gameContext){tickBoard(now);tickGroupEnemies(now);tickGroupEnemyPositions(now);tickGroupVoidouts(now);tickGroupOrders(now);tickGroupReplays(now);tickGroupRoads(now);tickGroupFootpaths(now);}
            if(gameContext)tickGroupMaterials(now);
            if(gameContext)tickGroupTogether(now);
            if(gameContext)tickGroupWear(now);
            if(twin&&gameContext)tickEnemyPositions(now);
            if(gameContext)tickMuleGoto(now);
            stage="bts";stages.enter("bts",mod::nowUs());
            if(twin&&gameContext)tickBts(now);
            if(gameContext){tickFights(now);tickStoryBoss(now);}
            if(twin&&gameContext)tickVoidouts(now);
            stage="roads";stages.enter("roads",mod::nowUs());
            if(twin&&gameContext)tickRoads(now);
            stage="orders";stages.enter("orders",mod::nowUs());
            if(twin&&gameContext)tickOrders(now);
            if(twin&&gameContext)tickRewards(now);
            stage="story";stages.enter("story",mod::nowUs());
            if(gameContext)tickStory(now);
            tickGuard();
            stage="markers";stages.enter("markers",mod::nowUs());
            if(twin&&gameContext)tickMarkers(now);
            stage="likes";stages.enter("likes",mod::nowUs());
            if(twin&&gameContext)tickLikes(now);
            if(gameContext)tickGroupPings(now);
            if(gameContext)tickGroupSignals(now);
            if(gameContext)routeHandKey(now);   // H: carrying or the hand-over, before either tick looks at it
            if(gameContext)tickGroupHandover(now);
            if(gameContext)tickGroupRescue(now);
            if(gameContext)tickGestures(now);
            if(gameContext)tickGroupScan(now);
            if(gameContext)tickGroupCarry(now);
            stage="signals";stages.enter("signals",mod::nowUs());
            if(twin&&gameContext)tickSignals(now);
            stage="online";stages.enter("online",mod::nowUs());
            if(gameContext)tickOnline(now);
            stage="received";stages.enter("received",mod::nowUs());
            if(gameContext){tickReceived();tickLiveBuild(now);tickGroupSigns(now);tickGroupCargo(now);tickCaseLedger(now);tickParked(now);}
            stage="ziplines";stages.enter("ziplines",mod::nowUs());
            if(gameContext)tickGroupZiplines(now);
            stage="offer";stages.enter("offer",mod::nowUs());
            if(gameContext)tickOffer(now);
            stage="test mode";stages.enter("test mode",mod::nowUs());
            if(gameContext)tickTestMode(now);
            stage="debug menu";stages.enter("debug menu",mod::nowUs());
            if(gameContext){tickDebugMenu(now);tickDebugPanel(now);tickDebugActions(now);tickVehicleBodies(now,gameContext);}
            stage="server page";stages.enter("server page",mod::nowUs());
            if(gameContext){tickServerInfo(now);tickTravel(now);}
            stage="map";stages.enter("map",mod::nowUs());
            if(gameContext){tickArea();tickPlayerMap(now);tickGroupMarkers(now);tickGroupRoster(now);tickHudMarkers(now);tickServerWorld(now);tickTow(now);tickReplayWatch(now);}
            tickPlayerColours();tickServerFailures(now);
            stage="chat";stages.enter("chat",mod::nowUs());
            if(gameContext){tickChat(now);tickQuickChat(now);}
            stage="spectate";stages.enter("spectate",mod::nowUs());
            if(gameContext)tickSpectate(now);
            stage="notices";stages.enter("notices",mod::nowUs());
            if(gameContext)tickNotices(now);
            stage="help";stages.enter("help",mod::nowUs());
            if(gameContext)tickHelp(now);
            if(gameContext){tickSpawners(now);tickArenaTrap(now);tickBosses(now);tickSpawnReg(now);tickTrapSteer(now);
                if(config.groupEnemyAuthority)tickPuppets(now,true);
                tickEnemyAnim(now);tickHandsWatch(now);
#ifndef MOD_FAKE_NETWORK
                tickLabTitans(now);
#endif
                tickAiTargetWatch(now);tickLpRedirect(now);tickPerception(now);tickAnimCopy(now,gameContext);tickWriteWatch(now);tickRoomExit(now);tickBossState(now,gameContext);tickGodmode(now,gameContext);tickMuleAt(now,gameContext);tickBtAreas(now,gameContext);tickBtProbe(gameContext);tickPromptLab(gameContext);}
#ifndef COOP_RELEASE
            stage="feature module";stages.enter("feature module",mod::nowUs());
            if(gameContext&&featHost)featHost->tick(mod::nowMs());
#endif
            stage="cargo command";stages.enter("cargo command",mod::nowUs());
#ifdef MOD_FAKE_NETWORK
            // The fake world has no cargo calls, so nothing there takes puppet.cargo. It takes the one line whose effect is
            // the mod's own: catcherat_end for the fight this game shows for a visit (runSpawner). Every other line has no
            // handler here and is dropped, as it would be when it expires.
            while(gameContext&&commandInbox.pending("puppet.cargo")){
                auto spawn=mod::spawners::parse(*commandInbox.take("puppet.cargo"),mod::runStamp());
                if(spawn&&spawn->verb==mod::spawners::Verb::CatcherAtEnd&&fights&&fights->shown())runSpawner(*spawn,anchorNow(),gameContext);}
#endif
            if(cargoCreate&&gameContext&&commandWaiting(cargoCommand)) {
                auto text=takeCommand(cargoCommand,"cargo");
#ifndef COOP_RELEASE
                // The feature module's loader and the module see the line first (featOffer); a line they take reaches
                // no other handler. Here, between two module calls, is the reload's safe point on the game thread.
                if(featOffer(text))text.clear();
#endif
                auto id=mod::puppet::parseCargoCommand(text,mod::runStamp());auto anchor=anchorNow();
                auto give=mod::puppet::parseCargoCommand(text,mod::runStamp(),"give");
                auto erase=mod::puppet::parseCargoCommand(text,mod::runStamp(),"delete");
                auto list=mod::puppet::parseCargoCommand(text,mod::runStamp(),"list");
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfrate"))perfRate=uint8_t(std::min<uint32_t>(*v,9));
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfshadow"))perfShadow=uint8_t(std::min<uint32_t>(*v,9));
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfhide"))perfHideMetres=double(*v);
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perffar"))perfFarMetres=double(*v);
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"reptrace"))reptraceWanted=*v!=0;
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"replay")){
                    if(!replayCallsUsable())note("REPLAY unavailable: the functions differ\n");
                    else{replayWatch=true;
#ifdef _WIN32
                        uint64_t s=0;
                        if(*v&&sampler->read(sampler->base+0x7c0aff8,&s,8)&&s){reinterpret_cast<void(*)(uint64_t,uint64_t,bool,bool)>(sampler->base+0x33b80a0)(s,uint64_t(*v),false,false);note(("REPLAY asked the game to start mission "+std::to_string(*v)+"\n").c_str());}
#endif
                        note("REPLAY watching\n");}}
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"replaylog")){
                    replayLog=*v!=0;replayWatch=replayWatch||replayLog;
                    if(replayLog&&!mod::replayhooks::installed()){try{mod::replayhooks::install(*sampler);note("REPLAYLOG hooks on\n");}catch(const std::exception& e){note((std::string("REPLAYLOG unavailable: ")+e.what()+"\n").c_str());}}}
                if(auto rp=mod::recprobe::parse(text,mod::runStamp())){
                    // Lab: one cargo record read, or one field written and read back (recprobe.h; the case ledger's live
                    // checks, research/cargo-identity-re.md). Only a record in use (+28 set) of the manager this build knows.
                    uint64_t manager=0,vtable=0,item=0;uint8_t rec[mod::recprobe::RecordSize]{};
                    auto readRec=[&]{return mod::cargo::readRecordField(*sampler,manager,rp->index,0,rec,sizeof rec);};
                    if(!cargoManagerSlot||!sampler->read(cargoManagerSlot,&manager,8)||!manager||!sampler->read(manager,&vtable,8)||vtable!=cargoManagerVtable)
                        note("CARGO rec: no cargo manager\n");
                    else if(!readRec())note("CARGO rec: unreadable\n");
                    else{
                        std::memcpy(&item,rec+0x28,8);
                        if(rp->move){
                            // The game's own placing call keeps the record and its entity together (a written +38 snaps back).
                            if(!item||rec[0x21]!=1||!cargoPlace)note("CARGO move: not a case lying in the world, or no place call\n");
                            else{mod::puppet::Transform t;for(int k=0;k<3;++k)t.position[k]=rp->at[k];std::memcpy(t.rotation.data(),rec+0x50,36);
                                cargoPlace(manager+0x20+uint64_t(mod::recprobe::RecordSize)*rp->index,t);note("CARGO move done\n");readRec();}}
                        else if(rp->write&&!item)note("CARGO field: record not in use, nothing written\n");
                        else if(rp->write){
#ifdef _WIN32
                            auto* field=reinterpret_cast<uint8_t*>(manager+0x20+uint64_t(mod::recprobe::RecordSize)*rp->index+rp->offset);
                            switch(rp->type){
                                case mod::recprobe::Type::U8:{uint8_t v=uint8_t(rp->value);std::memcpy(field,&v,1);break;}
                                case mod::recprobe::Type::U32:{uint32_t v=uint32_t(rp->value);std::memcpy(field,&v,4);break;}
                                case mod::recprobe::Type::U64:{std::memcpy(field,&rp->value,8);break;}
                                case mod::recprobe::Type::F32:{std::memcpy(field,&rp->real,4);break;}}
                            std::ostringstream o;o<<"CARGO field "<<rp->index<<" +0x"<<std::hex<<rp->offset<<std::dec<<" written\n";note(o.str().c_str());
#else
                            note("CARGO field: writes need the game\n");
#endif
                            readRec();}
                        uint32_t amount=0;int64_t itemAmount=item&&sampler->read(item+0x48,&amount,4)?int64_t(amount):-1;
                        note(mod::recprobe::dump(rec,rp->index,itemAmount).c_str());}
                }
                if(auto exit=mod::roomexit::parse(text,mod::runStamp()))requestRoomExit(gameContext,*exit);
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"privateroom")){replayWatch=true;
                    // Live bd4 and bd7: the exit (game-flow event 0x303767f9 sent directly) was followed by a fault in an
                    // entity update reading *(*(image+0x7be7980)+0x207c8)+0x28 (null) at 0x27ea61c and a hung main thread,
                    // also from a settled room. The game's own exit posts {0x52015c68, 0x303767f9} to the mission system
                    // (0x33bac50(*(S+0x60), ...), 0x33e60bc / 0x33e662c) after its own player-state steps. So 0 is refused;
                    // 2 asks the old direct exit anyway (lab, known to crash).
                    if(*v==1)requestPrivateRoom(true);
                    else if(*v==2)requestPrivateRoom(false);
                    else note("REPLAY private room exit refused: the direct exit crashed the game (bd4, bd7); privateroom 2 forces it (lab)\n");}
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"replaycode")){
                    // CODE (0x1f + row; ranking 0x24..0x2b), plus 256 for the game's flag call first (writeReplayCode).
                    replayWatch=true;const int32_t code=int32_t(*v&0xff);
                    note(writeReplayCode(code,(*v&0x100)!=0)?("REPLAY code "+std::to_string(code)+" written to the private room's blackboard\n").c_str():"REPLAY code not written: not in the private room, or the flag call's function differs\n");}
                if(auto boss=mod::arenaplan::parse(text,mod::runStamp())){
                    const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
                    const mod::arenaplan::Gate g{config.puppetProbe&&!cargoCommand.empty(),gameContext,
                        cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)))};
                    mod::arenaplan::inspect(*sampler,*boss,g,mod::arenaplan::native(sampler->base),
                        [this](const std::string& row){note(row.c_str());});}
                if(auto c=mod::muleat::parse(text,mod::runStamp()))runMuleAt(*c,gameContext);
                if(auto c=mod::arenaload::parse(text,mod::runStamp()))runArenaLoad(*c,gameContext);
                if(auto c=mod::humanload::parse(text,mod::runStamp()))runHumanLoad(*c,gameContext);
                if(auto c=mod::bossapi::parse(text,mod::runStamp()))runBossLine(*c);
                if(auto c=spawnFront.parse(text,mod::runStamp()))runSpawnLine(*c);
                if(auto a=mod::mstate::parseState(text,mod::runStamp()))runMState(*a);
                if(auto t=mod::mstate::parseReset(text,mod::runStamp()))runMReset(*t);
                if(auto m=mod::mstate::parseMembers(text,mod::runStamp()))runSpawnMembers(*m);
                if(auto au=mod::authority::parse(text,mod::runStamp())){
                    if(au->able)runAble(*au);
#ifndef MOD_FAKE_NETWORK
                    else runAuthority(*au);
#endif
                }
                if(mod::labreads::parseWord(text,mod::runStamp(),"worldmules"))runWorldMules();
                if(mod::labreads::parseWord(text,mod::runStamp(),"worldbts"))runWorldBts();
                if(auto eh=mod::enemyhit::parse(text,mod::runStamp())){labHitQueue.push_back(*eh);note("ENEMYHIT lab hit queued for the next tick\n");}
                if(auto me=mod::muleengage::parse(text,mod::runStamp())){labEngageQueue.push_back(*me);note("MULEENGAGE lab line queued for the next tick\n");}
                if(!mod::runStamp().empty()&&text.rfind("mulehit stats ",0)==0&&text.find(mod::runStamp())!=std::string::npos)runMuleStats();
                if(mod::mstate::parsePorter(text,mod::runStamp()))runPorterState();
                if(auto a=mod::tarstructs::parse(text,mod::runStamp()))runStructState(*a);
                if(auto k=mod::labreads::parseKill(text,mod::runStamp()))runKillGroup(*k);
                if(auto k=mod::labreads::parseLife(text,mod::runStamp()))runLifeState(*k);
                {const std::string stamp=mod::runStamp();const std::string head="enemyanim write ";
                 if(config.puppetProbe&&!cargoCommand.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    animWrites=text.compare(head.size(),2,"on")==0;
                    note(animWrites?"ENEMYANIM writes on: puppets get their authority's controls\n":"ENEMYANIM writes off: puppets are placed only (the control)\n");}}
                {const std::string stamp=mod::runStamp();const std::string head="enemyanim pose ";
                 if(config.puppetProbe&&!cargoCommand.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    poseOn=text.compare(head.size(),2,"on")==0;
                    note(poseOn?"ENEMYPOSE stream on\n":"ENEMYPOSE stream off: puppets by their records only (the control)\n");}}
                {const std::string stamp=mod::runStamp();const std::string head="enemyanim dump ";
                 if(config.puppetProbe&&!cargoCommand.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    animDumpAll=text.compare(head.size(),3,"all")==0;
                    note(animDumpAll?"ENEMYPOSE dumps for every copy\n":"ENEMYPOSE dumps for the two copies nearest this porter\n");}}
                {const std::string stamp=mod::runStamp();const std::string head="enemyanim camera ";
                 if(config.puppetProbe&&!cargoCommand.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    animCameraCopied=text.compare(head.size(),2,"on")==0;for(auto& [k,p]:animPuppets)p.manager=0;for(auto& [k,m]:animMine)m.b.manager=0;   // rebind: the skip list again
                    note(animCameraCopied?"ENEMYANIM camera on: puppets get the authority's Distance_To_Camera\n":"ENEMYANIM camera off: each game's own Distance_To_Camera\n");}}
                if(mod::labreads::parseWord(text,mod::runStamp(),"lastrun"))runLastRun();
                if(mod::labreads::parseWord(text,mod::runStamp(),"jobdoc"))runJobDoc();
                if(mod::labreads::parseWord(text,mod::runStamp(),"boardstate"))runBoardState();
                if(auto m=mod::labreads::parseMem(text,mod::runStamp()))runMemState(*m);
                if(config.puppetProbe&&!cargoCommand.empty()){
                    const std::string st=mod::runStamp();
                    if(text.rfind("seqflag on",0)==0&&text.find(st)!=std::string::npos)runSeqFlag(true,gameContext);
                    else if(text.rfind("seqflag off",0)==0&&text.find(st)!=std::string::npos)runSeqFlag(false,gameContext);
                    if(text.rfind("dummyai on",0)==0&&text.find(st)!=std::string::npos)runDummyAi(true,gameContext);
                    else if(text.rfind("dummyai off",0)==0&&text.find(st)!=std::string::npos)runDummyAi(false,gameContext);
                    if(text.rfind("perceive off",0)==0&&text.find(st)!=std::string::npos)runPerceive(false,gameContext);
                    else if(text.rfind("perceive on",0)==0&&text.find(st)!=std::string::npos)runPerceive(true,gameContext);}
                {const std::string stamp=mod::runStamp();const std::string head="peekq ";   // lab, read only: N qwords at an absolute address
                 if(config.puppetProbe&&!cargoCommand.empty()&&sampler&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    std::istringstream in(text.substr(head.size()));std::string a;unsigned n=0;uint64_t at=0;
                    if(in>>a>>n&&n&&n<=32&&(at=std::strtoull(a.c_str(),nullptr,16))&&at<0x800000000000ULL){std::ostringstream o;o<<"PEEKQ "<<a;
                        for(unsigned i=0;i<n;++i){uint64_t v=0;if(!sampler->read(at+8*i,&v,8)){o<<" ?";continue;}o<<" "<<std::hex<<v;
                            uint32_t d=0;if(v>0x10000&&v<0x800000000000ULL&&sampler->read(v,&d,4))o<<"("<<std::dec<<d<<")"<<std::hex;}
                        o<<"\n";note(o.str().c_str());}else note("PEEKQ usage: peekq HEXADDR N(1..32)\n");}}
                {const std::string stamp=mod::runStamp();const std::string head="animset ";
                 if(config.puppetProbe&&!cargoCommand.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    std::istringstream in(text.substr(head.size()));std::string nm,k;float v=0;
                    if(in>>nm>>k>>v&&(k=="b"||k=="f"))runAnimSet(nm,k[0],v,gameContext);else note("ANIMSET usage: animset NAME b|f VALUE\n");}}
                {const std::string stamp=mod::runStamp();const std::string head="btprobe ";   // lab: the BT probe (btprobe.h)
                 if(!stamp.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("BTPROBE refused: needs puppet_probe (the lab's command files)\n");
                    else if(const auto c=mod::btprobe::parse(text,stamp))runBtProbe(*c,gameContext);
                    else note("BTPROBE usage: list | watch ID SECONDS | sleep ID | wake ID | pause ID on [actor]|off | place ID X Y Z [YAW] | hold ID | pose ID on [bend J]|off | copy SRC DST | off (each then the stamp)\n");}}
                {const std::string stamp=mod::runStamp();const std::string head="prompt ";   // lab: the game's own interaction prompt (promptlab.h)
                 if(!stamp.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("PROMPT refused: needs puppet_probe (the lab's command files)\n");
                    else if(const auto c=mod::promptlab::parse(text,stamp))runPromptLab(*c,gameContext);
                    else note((std::string("PROMPT usage: ")+mod::promptlab::usage()+"\n").c_str());}}
                {const std::string stamp=mod::runStamp();const std::string head="animcopy ";
                 if(config.puppetProbe&&!cargoCommand.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos)runAnimCopy(text.substr(head.size()),gameContext);}
                if(mod::labreads::parseWord(text,mod::runStamp(),"animvars")){
                    if(config.puppetProbe&&!cargoCommand.empty())runAnimVars();else note("ANIMVARS refused: needs puppet_probe (the lab's command files)\n");}
                if(auto n=mod::multitarget::parseInfo(text,mod::runStamp())){
                    if(config.puppetProbe&&!cargoCommand.empty())runTargetInfo(*n);else note("TARGETINFO refused: needs puppet_probe (the lab's command files)\n");}
                if(auto a=mod::multitarget::parseTarget(text,mod::runStamp()))runAiTarget(*a,gameContext);
                if(auto a=mod::lpredirect::parse(text,mod::runStamp()))runLpRedirect(*a);
                if(auto a=mod::perception::parse(text,mod::runStamp()))runPerception(*a,gameContext);
                if(auto c=mod::writewatch::parse(text,mod::runStamp()))runWriteWatch(*c);
                if(auto t=mod::spawnreg::parseTrapLife(text,mod::runStamp())){if(config.puppetProbe&&!cargoCommand.empty())runTrapLife(*t);}
                if(const auto mode=mod::spawnreg::parseSpawnMode(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("SPAWNMODE refused: needs puppet_probe (the lab's command files)\n");
                    else{spawnModeLab=*mode;note(*mode?"SPAWNMODE asked on: every kind's files load now (as the Strandbox opening does)\n":"SPAWNMODE asked off\n");
#ifndef MOD_FAKE_NETWORK
                        if(sampler&&gameContext)tickSpawnMode(mod::nowMs());
#endif
                    }}
                else if(const auto points=mod::groundz::parse(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("GROUNDZ refused: needs puppet_probe (the lab's command files)\n");
                    else if(!gameContext)note("GROUNDZ refused: not on the game thread\n");
                    else for(const auto& q:*points){const auto g=groundUnder(q[0],q[1],std::isnan(q[2])?std::nullopt:std::optional<double>(q[2]));
                        std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"GROUNDZ "<<q[0]<<" "<<q[1]<<" ";
                        if(g.found||!std::isnan(q[2]))o<<g.z;else o<<"none";o<<" "<<g.source<<"\n";note(o.str().c_str());}}
                else if(const auto kinds=mod::spawnreg::parsePreload(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("SPAWNPRELOAD refused: needs puppet_probe (the lab's command files)\n");
                    else{spawnRegSetup();const uint64_t t=mod::nowMs();
                        for(const auto& kind:*kinds){
                            if(const auto b=mod::bossapi::kindNamed(kind)){bossFront.preload(*b,t);note(("SPAWNPRELOAD "+kind+": its arena loads now, kept "+std::to_string(mod::bossapi::PreloadMs/60000)+" min\n").c_str());}
                            else if(spawnFront.preload(kind,t))note(("SPAWNPRELOAD "+kind+": its files load now, kept "+std::to_string(mod::spawnreg::PreloadMs/60000)+" min\n").c_str());
                            else note(("SPAWNPRELOAD "+kind+": nothing to load ahead ("+(mod::spawnreg::status(kind).empty()?std::string("resident, or placed by its own stream"):mod::spawnreg::status(kind))+")\n").c_str());}}}
                else if(const auto ws=mod::spawnreg::parseWalkStart(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("WALKSTART refused: needs puppet_probe (the lab's command files)\n");
                    else{walkStart=*ws;note(*ws?"WALKSTART on: a walking member that stands is switched onto its group's path to start a walk; put there after 15 s or beyond 60 m\n"
                                             :"WALKSTART off: a walking member that stands is put there after 3 s beyond 6 m, or beyond 25 m at once\n");}}
                else if(const auto fog=mod::spawnreg::parseSceneFog(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("SCENEFOG refused: needs puppet_probe (the lab's command files)\n");
                    else{sceneFogLab=*fog;sceneFog.want(*fog);placedSpheresAt=0;
                        note(*fog?"SCENEFOG off: each placed fight's parameter gets IsDisableWeatherControl (+0xb7) while it fights: its own rain is not renewed\n"
                                 :"SCENEFOG on: the placed fights' parameters get their own weather back\n");}}
                else if(mod::spawnreg::parseHuntNear(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("HUNTNEAR refused: needs puppet_probe (the lab's command files)\n");
                    else if(sampler&&cache.available){auto g=btAreasGate(gameContext);
                        const mod::btareas::Vec3 porter{cache.local.position[0],cache.local.position[2],cache.local.position[1]};   // presence axes to the game's
                        mod::btareas::huntNear(*sampler,porter,g,[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);},
                            [this](const std::string& row){note(row.c_str());});}}
                if(auto v=mod::spawnreg::parseHandsWatch(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("HANDSWATCH refused: needs puppet_probe (the lab's command files)\n");
                    else{handsWatchOn=*v;handsWatchLog=0;handsWatchState.clear();handsWatchH.reset();handsWatchCrowd.reset();handsWatchGazer=0;handsWatchGazerBytes.reset();
                        note(*v?"HANDSWATCH on: the hunter manager, its crowd and the BT state logged on change, twice a second\n":"HANDSWATCH off\n");}}
                if(auto p=mod::arenakinds::parseProbe(text,mod::runStamp())){
                    const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
                    const mod::arenakinds::Gate g{config.puppetProbe&&!cargoCommand.empty(),gameContext,
                        cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)))};
                    mod::arenakinds::probe(*sampler,*p,g,[this](const std::string& row){note(row.c_str());});}
                if(auto r=mod::multiboss::parse(text,mod::runStamp()))runMultiboss(*r,gameContext);
                if(auto c=mod::bossstate::parse(text,mod::runStamp()))runBossState(*c,gameContext);
                if(auto c=mod::unitcensus::parse(text,mod::runStamp()))runUnitCensus(*c,gameContext);
                if(auto v=mod::godmode::parse(text,mod::runStamp()))runGodmode(*v,gameContext);
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"higgswatch")){   // higgswatch S: each owned Higgs every 10 s for S seconds (0: once)
                    if(config.puppetProbe&&!cargoCommand.empty()){note(mod::spawners::higgsWatch(*sampler,sampler->base,higgsMade).c_str());
                        higgsWatchUntil=*v?mod::nowMs()+uint64_t(*v)*1000:0;higgsWatchNext=mod::nowMs()+10000;}}
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"bosslife")){bossLifeSurvey=*v!=0;note(bossLifeSurvey?"BOSSLIFE survey on\n":"BOSSLIFE survey off\n");}
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"storybosshit");v&&*v>100&&*v<=200){
                    // "storybosshit 100+N": takes N percent off the story boss as group_bosses reads it (the titan, Higgs with
                    // group_boss_higgs), through the writer the sharing uses: the lab hit the catcher command cannot give.
                    mod::storyboss::Settings humans;humans.higgs=config.groupBossHiggs;humans.cliff=config.groupBossCliff;
                    humans.higgsUnitRva=config.groupBossHiggsUnitRva;humans.cliffUnitRva=config.groupBossCliffUnitRva;
                    auto u=mod::ui::read(*sampler,sampler->base,cache.available);
                    auto l=mod::storyboss::readLocal(*sampler,sampler->base,{0,0,0},0,true,false,replayFact()==1,u.flags,u.flagsKnown,true,humans);
                    std::string row="STORYBOSS test: ";
                    // As the sharing: never during a load, a Game Over or a cutscene (the boss's memory may be going).
                    if(!cache.available||cache.gated)row+="refused: not in play (a load, a Game Over or a cutscene)";
                    else if(l.understood&&!l.parts.empty()){
                        const float before=l.parts[0].percent,next=std::max(before-float(*v-100),mod::storyboss::Floor);
                        if(!(next<before))row+=std::string(mod::storyboss::kindName(l.kind))+" at "+std::to_string(before)+" %: at the floor, nothing written";
                        else try{mod::storyboss::nativeHurt(*sampler)(l.parts[0],next);
                            // The writer re-reads and may refuse: only a life that changed is a hit.
                            auto after=mod::storyboss::readLocal(*sampler,sampler->base,{0,0,0},0,true,false,replayFact()==1,u.flags,u.flagsKnown,true,humans);
                            const float now=after.understood&&!after.parts.empty()?after.parts[0].percent:before;
                            row+=now<before?std::string(mod::storyboss::kindName(l.kind))+" at "+std::to_string(before)+" % hurt by "+std::to_string(*v-100)+", now "+std::to_string(now)+" %"
                                           :std::string(mod::storyboss::kindName(l.kind))+" at "+std::to_string(before)+" %: the writer refused (life unchanged)";}
                        catch(const std::exception& e){row+=std::string("no writer: ")+e.what();}
                    }else row+="no understood story boss ("+l.refusalReason+")";
                    note((row+"\n").c_str());
                }
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfminlod"))perfMinLod=std::min<uint32_t>(*v,99);
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfpbd"))perfPbd=std::min<uint32_t>(*v,999);
                if(give&&cargoGive){cargoGive(*give);note(("CARGO give id="+std::to_string(*give)+"\n").c_str());}
                else if(auto hand=mod::puppet::parseCargoCommand(text,mod::runStamp(),"hand");hand&&(*hand==6||*hand==7)&&anchor.entity) {
                    // Lab: the top case of the porter's back into a hand slot (6 left, 7 right) with the game's own calls,
                    // as its hand-to-carrier move does (27eb050): remove 2c50150(carrier, record, 0x4f, 1, 0), insert
                    // 2c7dbd0(carrier, slot, record, 2, 1). The case stays only while the player grips (both mouse buttons).
#ifdef _WIN32
                    static const uint8_t removeHead[8]={0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x89},insertHead[8]={0x48,0x89,0x5c,0x24,0x10,0x55,0x56,0x57};
                    uint8_t got[8]{},got2[8]{};uint64_t comp=0,vt=0,carrier=0,slots=0,record=0;int32_t count=0;
                    bool ok=sampler->read(sampler->base+0x2c50150,got,8)&&!std::memcmp(got,removeHead,8)&&sampler->read(sampler->base+0x2c7dbd0,got2,8)&&!std::memcmp(got2,insertHead,8)
                        &&sampler->read(anchor.entity+0x54d0,&comp,8)&&comp&&sampler->read(comp,&vt,8)&&vt==sampler->base+0x3dd9750&&sampler->read(comp+0x50,&carrier,8)&&carrier
                        &&sampler->read(carrier+0x10,&count,4)&&count>0&&count<64&&sampler->read(carrier+0x18,&slots,8)&&slots;
                    for(int32_t i=0;ok&&i<count&&!record;++i){uint64_t slot=0;uint8_t type=0;int32_t stacks=0;uint64_t arr=0;
                        if(!sampler->read(slots+8ull*uint32_t(i),&slot,8)||!slot||!sampler->read(slot+1,&type,1)||type!=1)continue;
                        if(!sampler->read(slot+0x18,&stacks,4)||stacks<=0||stacks>16||!sampler->read(slot+0x20,&arr,8))break;
                        uint64_t stack=0;int32_t n=0;uint64_t recs=0;
                        if(sampler->read(arr+8ull*uint32_t(stacks-1),&stack,8)&&stack&&sampler->read(stack+0x10,&n,4)&&n>0&&n<=32&&sampler->read(stack+0x18,&recs,8))
                            sampler->read(recs+8ull*uint32_t(n-1),&record,8);}
                    if(!ok||!record)note("CARGO hand refused: no carrier, no back case or the calls differ\n");
                    else{reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t,uint8_t,uint64_t)>(sampler->base+0x2c50150)(carrier,record,0x4f,1,0);
                        reinterpret_cast<void(*)(uint64_t,uint32_t,uint64_t,int32_t,uint8_t)>(sampler->base+0x2c7dbd0)(carrier,uint32_t(*hand),record,2,1);
                        std::ostringstream o;o<<"CARGO hand "<<*hand<<": record 0x"<<std::hex<<record<<" moved\n";note(o.str().c_str());}
#endif
                }
                else if(auto load=mod::puppet::parseCargoCommand(text,mod::runStamp(),"tocart");load&&*load>0&&*load<=12&&anchor.entity&&anchor.pose.available) {
                    // Lab: the top N cases of the porter's back onto the nearest attached cart (its one slot, type 0) with
                    // the game's own calls (remove 2c50150 as above, insert 2c7dbd0(cart carrier, 0, record, 2, 1)).
#ifdef _WIN32
                    static const uint8_t removeHead[8]={0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x89},insertHead[8]={0x48,0x89,0x5c,0x24,0x10,0x55,0x56,0x57};
                    uint8_t got[8]{},got2[8]{};uint64_t comp=0,vt=0,carrier=0,slots=0;int32_t count=0;
                    bool ok=sampler->read(sampler->base+0x2c50150,got,8)&&!std::memcmp(got,removeHead,8)&&sampler->read(sampler->base+0x2c7dbd0,got2,8)&&!std::memcmp(got2,insertHead,8)
                        &&sampler->read(anchor.entity+0x54d0,&comp,8)&&comp&&sampler->read(comp,&vt,8)&&vt==sampler->base+0x3dd9750&&sampler->read(comp+0x50,&carrier,8)&&carrier
                        &&sampler->read(carrier+0x10,&count,4)&&count>0&&count<64&&sampler->read(carrier+0x18,&slots,8)&&slots;
                    uint64_t cart=0;double best=1e18;auto here=mod::puppet::transform(anchor.pose).position;
                    for(auto& c:mod::carts::read(*sampler,sampler->base))if(c.attached){double d=0;for(int k=0;k<3;++k)d+=(c.position[k]-here[k])*(c.position[k]-here[k]);if(d<best){best=d;cart=c.carrier;}}
                    unsigned moved=0;
                    for(uint32_t n=0;ok&&cart&&n<*load;++n){uint64_t record=0;
                        for(int32_t i=0;i<count&&!record;++i){uint64_t slot=0;uint8_t type=0;int32_t stacks=0;uint64_t arr=0;
                            if(!sampler->read(slots+8ull*uint32_t(i),&slot,8)||!slot||!sampler->read(slot+1,&type,1)||type!=1)continue;
                            if(!sampler->read(slot+0x18,&stacks,4)||stacks<=0||stacks>16||!sampler->read(slot+0x20,&arr,8))break;
                            uint64_t stack=0;int32_t k=0;uint64_t recs=0;
                            if(sampler->read(arr+8ull*uint32_t(stacks-1),&stack,8)&&stack&&sampler->read(stack+0x10,&k,4)&&k>0&&k<=32&&sampler->read(stack+0x18,&recs,8))
                                sampler->read(recs+8ull*uint32_t(k-1),&record,8);}
                        if(!record)break;
                        reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t,uint8_t,uint64_t)>(sampler->base+0x2c50150)(carrier,record,0x4f,1,0);
                        reinterpret_cast<void(*)(uint64_t,uint32_t,uint64_t,int32_t,uint8_t)>(sampler->base+0x2c7dbd0)(cart,0,record,2,1);++moved;}
                    note(("CARGO tocart: "+std::to_string(moved)+" cases moved"+(cart?"\n":" (no attached cart)\n")).c_str());
#endif
                }
                else if(erase&&cargoDelete){cargoDelete(*erase);note(("CARGO delete id="+std::to_string(*erase)+"\n").c_str());}
                else if(auto code=mod::puppet::parseCargoCommand(text,mod::runStamp(),"part");code&&partToggle&&ownEntity) {
                    // Research: "part <index*2+on> <stamp>" switches one art part of the own body.
                    bool ok=partToggle(ownEntity,*code/2,*code&1);
                    note(("PART "+std::to_string(*code/2)+(*code&1?" on":" off")+(ok?"\n":" failed\n")).c_str());
                }
                else if(auto stream=mod::puppet::parseCargoCommand(text,mod::runStamp(),"stream");stream) {
#ifdef _WIN32
                    // Research: the game's own save sections over a memory buffer (game_offsets.md, "Save sections").
                    // "stream 1" writes the weather forecast section to stream-weather.bin beside the command file,
                    // "stream 2" reads that file into this game's forecast, "stream 3" writes it again as
                    // stream-weather-after.bin (to compare).
                    const uint64_t base=sampler->base;uint64_t forecast=0;auto file=rideCommand.parent_path()/(*stream==3?"stream-weather-after.bin":"stream-weather.bin");
                    if(!sampler->read(base+0x7bf83b8,&forecast,8)||!forecast)note("STREAM no forecast object\n");
                    else if(*stream==1||*stream==3){
                        static std::vector<uint8_t> buffer(1<<20);alignas(16) static uint8_t memory[0x30],writer[0x1000];
                        std::memset(memory,0,sizeof memory);std::memset(writer,0,sizeof writer);
                        reinterpret_cast<void(*)(void*,uint8_t,void*,int32_t)>(base+0x18fc750)(memory,1,buffer.data(),int32_t(buffer.size()));
                        reinterpret_cast<void(*)(void*,void*,uint32_t,uint32_t)>(base+0x1d3d420)(writer,memory,0x40,0x2000);
                        reinterpret_cast<void(*)(void*,void*)>(base+0x2e1e990)(reinterpret_cast<void*>(forecast),writer);
                        reinterpret_cast<void(*)(void*)>(base+0x1d3e8d0)(writer);
                        uint64_t begin=0,cursor=0;std::memcpy(&begin,memory+0x18,8);std::memcpy(&cursor,memory+0x20,8);size_t n=size_t(cursor-begin);
                        if(n>buffer.size())n=0;
                        std::ofstream(file,std::ios::binary).write(reinterpret_cast<const char*>(buffer.data()),std::streamsize(n));
                        uint32_t sum=0;for(size_t i=0;i<n;++i)sum=sum*31+buffer[i];
                        std::ostringstream o;o<<"STREAM wrote weather section: "<<n<<" bytes, sum "<<std::hex<<sum<<std::dec<<"\n";note(o.str().c_str());
                    }
                    else if(*stream==2){
                        std::ifstream in(file,std::ios::binary);static std::vector<uint8_t> buffer;buffer.assign(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());
                        if(buffer.empty())note("STREAM no file to read\n");
                        else{
                            alignas(16) static uint8_t memory[0x30],reader[0x200];std::memset(memory,0,sizeof memory);std::memset(reader,0,sizeof reader);
                            reinterpret_cast<void(*)(void*,uint8_t,void*,int32_t)>(base+0x18fc750)(memory,0,buffer.data(),int32_t(buffer.size()));
                            reinterpret_cast<void(*)(void*,uint16_t,void*,uint32_t)>(base+0x1d3d270)(reader,0,memory,uint32_t(buffer.size()));
                            reinterpret_cast<void(*)(void*,void*)>(base+0x2e12520)(reinterpret_cast<void*>(forecast),reader);
                            std::ostringstream o;o<<"STREAM read weather section: "<<buffer.size()<<" bytes\n";note(o.str().c_str());
                        }
                    }
#endif
                }
                else if(auto churn=mod::puppet::parseCargoCommand(text,mod::runStamp(),"gear");churn&&gears) {
                    // Test: "gear 1" hides and shows the partner's gear copies 40 times; "gear 2" removes them all
                    // (the mirror makes them again), 10 times, 6 s apart. To find what upsets the game's culling tree.
                    gearChurnMode=*churn;gearChurnLeft=*churn==1?80:10;gearChurnAt=0;
                    note(("GEAR test: churn mode "+std::to_string(*churn)+"\n").c_str());
                }
                else if(auto up=mod::puppet::parseCargoCommand(text,mod::runStamp(),"upgrade");up) {
                    // Test: "upgrade 0" lists this porter's and the partner's structures with their levels;
                    // "upgrade ID" takes structure ID one level up as its menu would (materials delivered, level-up queued).
                    try{
                        uint64_t manager=0;sampler->read(sampler->base+0x7bf4960,&manager,8);if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
                        auto all=mod::structures::readTable(*sampler,manager,sampler->base,imageSize);auto api=mod::roads::nativeLevels(*sampler);std::ostringstream o;
                        for(auto& r:all){
                            if(r.id<mod::structures::PlayerFirst)continue;
                            if(!*up){o<<"STRUCT id "<<r.id<<" type "<<int(r.type)<<" state "<<int(r.state)<<" level "<<r.level<<" at "<<int(r.at.position[0])<<","<<int(r.at.position[1])<<" own";for(auto v:r.own)o<<" "<<v;o<<"\n";}
                            else if(r.id==*up){o<<"STRUCT test: upgrade of "<<r.id<<" from level "<<r.level<<": "<<api.upgrade(r.object,r.level+1)<<"\n";}
                            else if(*up>=1000000&&r.id==(*up-1000000)/10){mod::roads::Set s{};s[(*up-1000000)%10%6]=50;api.deliver(r.object,s);o<<"STRUCT test: 50 of material "<<(*up-1000000)%10<<" delivered to "<<r.id<<"\n";}
                        }
                        note(o.str().empty()?"STRUCT test: nothing\n":o.str().c_str());
                    }catch(const std::exception& e){note((std::string("STRUCT test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto sp=mod::puppet::parseCargoCommand(text,mod::runStamp(),"supply");sp) {
                    // Test (groupsupply.h): "supply 0" lists the structures with an online id (key, record id, owner,
                    // level, durability, this porter's, listed, others' materials and his repairs); "supply 2000000 +
                    // ID*10 + M" (10000000 + ID*10 + M for an ID of 100000 or more) repairs structure ID with 50 of material M as this porter (the menu's routines);
                    // "supply 3000000 + ID" wears it to half its durability (a lab write, to see a repair arrive).
                    try{
                        uint64_t manager=0;sampler->read(sampler->base+0x7bf4960,&manager,8);if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
                        auto table=mod::structures::readTable(*sampler,manager,sampler->base,imageSize);auto all=mod::groupsupply::read(*sampler,sampler->base,imageSize);std::ostringstream o;
                        auto idOf=[&](uint64_t object){for(auto& r:table)if(r.object==object)return r.id;return 0u;};
                        auto list=[&](const mod::groupsupply::Set& s){std::string x;for(auto v:s)x+=" "+std::to_string(v);return x;};
                        for(auto& s:all){
                            const uint32_t id=idOf(s.object);
                            if(!*sp)o<<"SUPPLY key "<<s.key<<" id "<<id<<" type "<<int(s.type)<<" owner "<<int(s.owner)<<" level "<<s.level<<"/"<<s.top<<" durability "<<s.durability
                                   <<" own"<<list(s.own)<<" listed"<<list(s.listed)<<" net"<<list(s.net)<<" repair"<<list(s.repair)<<"\n";
                            else if(*sp>=3000000&&*sp<10000000&&id==*sp-3000000){
                                uint64_t config=0;float most=0;const uint32_t i=std::min<uint32_t>(std::max<uint32_t>(s.level,1)-1,4);
                                if(sampler->read(s.object+0x90,&config,8)&&config&&sampler->read(config+0xa0+4*i,&most,4)&&std::isfinite(most)&&most>0){
                                    float half=most/2;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                                    std::memcpy(reinterpret_cast<void*>(s.object+0xd8),&half,4);
#endif
                                    o<<"SUPPLY test: "<<id<<" worn from "<<s.durability<<" to "<<half<<" of "<<most<<"\n";}
                                else o<<"SUPPLY test: "<<id<<" does not wear\n";}
                            else if(((*sp>=2000000&&*sp<3000000)||*sp>=10000000)&&id==(*sp-(*sp>=10000000?10000000:2000000))/10){
                                if(!supplyApi&&!supplyTried){supplyTried=true;try{supplyApi=mod::groupsupply::nativeApi(*sampler);}catch(const std::exception& e){o<<"SUPPLY unavailable: "<<e.what()<<"\n";}}
                                if(supplyApi){mod::groupsupply::Set c{};c[*sp%10%6]=50;const float a=supplyApi->deliverRepair(s.object,c);
                                    o<<"SUPPLY test: 50 of material "<<*sp%10%6<<" repaired into "<<id<<": durability +"<<a<<"\n";}}
                        }
                        note(o.str().empty()?"SUPPLY test: nothing\n":o.str().c_str());
                    }catch(const std::exception& e){note((std::string("SUPPLY test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto vo=mod::puppet::parseCargoCommand(text,mod::runStamp(),"voidout");vo&&anchor.pose.available) {
                    // Test: "voidout 0" lists the craters; "voidout N" adds a crater of N metres 70 m ahead of this porter
                    // (area: the one an existing crater names, or 0), as the partner's crater would be added.
                    auto table=mod::voidout::read(*sampler,sampler->base);std::ostringstream o;
                    o<<"VOIDOUT test: "<<(table.readable?"":"(unreadable) ")<<table.craters.size()<<" craters, counter "<<table.counter<<"\n";
                    for(auto& k:table.craters)o<<"VOIDOUT crater "<<k.id<<" at "<<int(k.position[0])<<","<<int(k.position[1])<<","<<int(k.position[2])<<" r "<<k.radius<<" area "<<k.area<<(k.active?" active":"")<<(k.disabled?" disabled":"")<<"\n";
                    if(*vo){
                        try{auto add=mod::voidout::nativeAdd(*sampler,[this](const std::string& row){note(row.c_str());});auto t=mod::puppet::transform(anchor.pose);mod::voidout::Crater k;k.radius=float(*vo);
                            for(int i=0;i<3;++i)k.position[size_t(i)]=t.position[size_t(i)]+70*double(t.rotation[size_t(3+i)]);
                            k.area=mod::voidout::nativeArea(*sampler)();k.yaw=0.7f;o<<"VOIDOUT test: area "<<k.area<<"\n";
                            // N >= 1000: a crater of N-1000 metres that the mod treats as this game's own voidout (sent to the partner).
                            bool own=*vo>=1000;if(own)k.radius=float(*vo-1000);
                            auto id=add(k);if(id&&!own)voidSync.applied(id);o<<"VOIDOUT test: crater "<<id<<(id?" added":" refused")<<(own?" as this game's own":"")<<"\n";}
                        catch(const std::exception& e){o<<"VOIDOUT test unavailable: "<<e.what()<<"\n";}
                    }
                    note(o.str().c_str());
                }
                else if(auto pv=mod::puppet::parseCargoCommand(text,mod::runStamp(),"paver");pv) {
                    // Test: "paver 0" lists the auto-pavers with their place in the game's online ledger (roads.h, Ledger);
                    // "paver ID*10+K" delivers 100 of material K to paver ID as this player would at its terminal;
                    // "paver 1000000+ID" delivers everything it still needs. 2000000 more does the same and also
                    // queues it for devoteHighwayResources, as the terminal does.
                    try{
                        auto api=mod::roads::nativeApi(*sampler);auto all=mod::roads::readPavers(*sampler,sampler->base);
                        const bool queued=*pv>=2000000;const uint32_t code=queued?*pv-2000000:*pv;
                        uint32_t id=code>=1000000?code-1000000:code/10;std::ostringstream o;
                        if(!*pv){
                            auto ledger=mod::roads::readLedger(*sampler,sampler->base);
                            o<<"ROAD test: "<<all.size()<<" pavers, ledger "<<(ledger.read?std::to_string(ledger.shares.size())+" shares, "+std::to_string(ledger.seen.size())+" answers seen":std::string("unreadable"))<<"\n";
                            for(auto& p:all){auto need=api.missing(p.address);double at[3]{};sampler->read(p.address+0x40,at,24);
                                o<<"ROAD paver "<<p.id<<" level "<<p.level<<" at "<<int(at[0])<<","<<int(at[1])<<" own";for(auto v:p.own)o<<" "<<v;o<<" net";for(auto v:p.net)o<<" "<<v;o<<" needs";for(auto v:need)o<<" "<<v;int32_t pending[6]{};if(sampler->read(p.address+0x524,pending,sizeof pending)){o<<" online pending";for(auto v:pending)o<<" "<<v;}
                                // Its ledger entry: the share of others' materials it takes, the paver built first, what it
                                // would still take per material ("-": no cap), and the last totals the server answered.
                                if(auto sh=ledger.shares.find(p.id);ledger.read&&sh==ledger.shares.end())o<<" ledger none";
                                else if(ledger.read){
                                    o<<" share "<<sh->second.factor;
                                    if(sh->second.after>=0){o<<" after "<<sh->second.after;bool known=false;for(auto& q:all)if(q.id==uint32_t(sh->second.after)){known=true;o<<" (level "<<q.level<<")";}if(!known)o<<" (unknown)";}
                                    mod::roads::Set h{};uint8_t uncapped=0;
                                    if(mod::roads::held(*sampler,p.address,h)&&sampler->read(p.address+0x5c4,&uncapped,1)){o<<" room";for(auto v:mod::roads::room(need,h,sh->second.factor,uncapped!=0)){if(v==mod::roads::Unlimited)o<<" -";else o<<" "<<v;}}
                                }
                                for(uint32_t k=0;k<mod::roads::Kinds;++k)if(auto f=ledger.seen.find({p.id,k});f!=ledger.seen.end())o<<" answered "<<k<<":"<<f->second.last<<" taken "<<f->second.taken;
                                o<<"\n";}
                        }else{
                            bool found=false;
                            for(auto& p:all)if(p.id==id){found=true;mod::roads::Set s{};if(code>=1000000)s=api.missing(p.address);else s[code%10%mod::roads::Kinds]=100;
                                api.deliver(p.address,s);o<<"ROAD test: delivered to paver "<<id<<":";for(auto v:s)o<<" "<<v;
                                if(queued)o<<(api.devote(id,s)?", queued for the server":", not queued (no highway manager)");
                                o<<"\n";}
                            if(!found)o<<"ROAD test: no paver "<<id<<"\n";
                        }
                        note(o.str().c_str());
                    }catch(const std::exception& e){note((std::string("ROAD test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto gz=mod::puppet::parseCargoCommand(text,mod::runStamp(),"gazer");gz&&anchor.pose.available) {
                    // Test: "gazer 1" destroys the nearest living gazer the way a partner's kill does ("gazer 2": the nearest with a body).
                    auto at=mod::puppet::transform(anchor.pose).position;double best=1e18;uint64_t pick=0;uint32_t lod=0;
                    for(auto& g:mod::bts::readGazers(*sampler,sampler->base)){
                        double p[3]{};if(!(g.life>0)||mod::bts::dynamic(g.flags)||(*gz==2&&g.lod!=2)||!sampler->read(g.address+0x28,p,24))continue;
                        double d=(p[0]-at[0])*(p[0]-at[0])+(p[1]-at[1])*(p[1]-at[1]);if(d<best){best=d;pick=g.address;lod=g.lod;}
                    }
                    try{if(pick)mod::bts::nativeDestroy(*sampler)(pick);}catch(const std::exception&){pick=0;}
                    std::ostringstream o;o<<"BT test: "<<(pick?"destroyed the nearest gazer":"no living gazer")<<" at "<<std::sqrt(best)<<" m lod "<<lod<<"\n";note(o.str().c_str());
                }
                else if(auto catcher=mod::puppet::parseCargoCommand(text,mod::runStamp(),"catcher");catcher) {
                    // Research: the game's catcher (boss BT) control command: 0 bring at the player, 1 return, 4 force off.
                    uint8_t got[7]{};static const uint8_t want[7]={0x40,0x55,0x48,0x8d,0x6c,0x24,0xa9};
                    if(sampler->read(sampler->base+0x2a928c0,got,7)&&!std::memcmp(got,want,7)){
                        if(*catcher>=100){
                            // "catcher 100+N": takes N percent off this game's first catcher, as a hit here would.
                            auto all=mod::bts::readCatchers(*sampler,sampler->base);
                            if(!all.empty()){float next=std::max(all[0].percent-float(*catcher-100),mod::bts::HealthSync::Floor);mod::bts::nativeHurt(*sampler)(all[0],next);}
                            note(all.empty()?"BT test: no catcher with a body\n":("BT test: catcher at "+std::to_string(all[0].percent)+" % hurt by "+std::to_string(*catcher-100)+"\n").c_str());
                        }else{
                        reinterpret_cast<void(*)(uint8_t)>(sampler->base+0x2a928c0)(uint8_t(*catcher));
                        note(("BT test: catcher command "+std::to_string(*catcher)+"\n").c_str());
                        }
                    }else note("BT test: catcher command function differs\n");
                }
                else if(auto del=mod::puppet::parseCargoCommand(text,mod::runStamp(),"cartdel");del) {
                    // Research: remove a GameActor by id the way the cargo manager removes a cart whose record went away
                    // (0x2c94a1b): 0x22fbd10(GameActor manager *(image+0x7bbb8c0), &id) -> true when its unit removed it.
                    uint64_t actors=0;uint8_t got[8]{};static const uint8_t want[8]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c};
                    if(sampler->read(sampler->base+0x7bbb8c0,&actors,8)&&actors&&sampler->read(sampler->base+0x22fbd10,got,8)&&!std::memcmp(got,want,8)){
                        uint32_t id=*del;bool ok=reinterpret_cast<bool(*)(uint64_t,const uint32_t*)>(sampler->base+0x22fbd10)(actors,&id);
                        note(("CART test: remove actor "+std::to_string(id)+(ok?" done\n":" not found\n")).c_str());
                    }else note("CART test: removal function differs\n");
                }
                else if(auto move=mod::puppet::parseCargoCommand(text,mod::runStamp(),"cartmove");move&&anchor.pose.available) {
                    // Research: every floating carrier (a cargo-manager carrier of type 2, entity = carrier +0x20 - 0x20,
                    // vtable image+0x3d5fed0) put N m east of this porter with the game's SetWorldTransform (0x2361ea0).
                    uint64_t manager=0,list=0;int32_t count=0;unsigned moved=0;
                    if(sampler->read(sampler->base+0x7bf4968,&manager,8)&&manager&&sampler->read(manager+0x46d280,&count,4)&&sampler->read(manager+0x46d288,&list,8)&&list&&count>0&&count<4096){
                        for(int32_t i=0;i<count;++i){uint64_t c=0,inner=0,vt=0;uint32_t type=0;
                            if(!sampler->read(list+8ull*i,&c,8)||!c||!sampler->read(c,&type,4)||type!=2||!sampler->read(c+0x20,&inner,8)||!inner)continue;
                            uint64_t e=inner-0x20;if(!sampler->read(e,&vt,8)||vt!=sampler->base+0x3d5fed0)continue;
                            auto t=mod::puppet::transform(anchor.pose);t.position[0]+=double(*move);
                            // The game's own cart placement (0x2cb2e00) teleports the entity with a message (vtable
                            // image+0x3dd96b8, +8 byte 0, +0x10 position, +0x28 rotation) sent by 0x235c990(entity, &msg, 0).
                            alignas(16) uint8_t msg[0x60]{};uint64_t mv=sampler->base+0x3dd96b8;std::memcpy(msg,&mv,8);
                            std::memcpy(msg+0x10,t.position.data(),24);std::memcpy(msg+0x28,t.rotation.data(),36);
                            reinterpret_cast<void(*)(uint64_t,uint8_t*,uint32_t)>(sampler->base+0x235c990)(e,msg,0);++moved;}}
                    note(("CART test: moved "+std::to_string(moved)+" carts\n").c_str());
                }
                else if(auto link=mod::puppet::parseCargoCommand(text,mod::runStamp(),"cartlink");link&&anchor.entity&&anchor.pose.available) {
                    // Research (game_offsets.md, floating carriers): the game's one link routine 0x265a260(cart, entity or 0,
                    // bool), as Attach and Detach Carrier call it. "cartlink 0": the nearest cart let go; 1: linked to this
                    // porter; 2: linked to the vehicle he rides. The cart's mode (+0x698: 1 ridden, 2 pulled) and puller id
                    // (+0x77c) are logged before and after.
#ifdef _WIN32
                    uint8_t got[14]{};static const uint8_t want[14]={0x40,0x55,0x56,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xfa,0x48,0x8b,0xf1};
                    const mod::carts::Cart* best=nullptr;double bestD=1e18;auto all=mod::carts::read(*sampler,sampler->base);auto here=mod::puppet::transform(anchor.pose).position;
                    for(auto& c:all){double d=std::hypot(c.position[0]-here[0],c.position[1]-here[1]);if(c.entity&&d<bestD){bestD=d;best=&c;}}
                    uint64_t target=*link==1?anchor.entity:*link==2?(localVehicle.riding?localVehicle.entity:0):0;
                    if(*link==3){std::ostringstream o;o<<"CART list "<<all.size()<<" carts";
                        for(auto& c:all){uint32_t m=0,id=0;if(c.entity){sampler->read(c.entity+0x698,&m,4);sampler->read(c.entity+0x77c,&id,4);}
                            o<<" | id "<<c.id<<" at "<<int(c.position[0])<<","<<int(c.position[1])<<","<<int(c.position[2])<<" attached "<<c.attached<<" mode "<<m<<" puller 0x"<<std::hex<<id<<std::dec;}
                        note((o.str()+"\n").c_str());}
                    else if(!sampler->read(sampler->base+0x265a260,got,14)||std::memcmp(got,want,14))note("CART link refused: the link routine differs\n");
                    else if(!best||bestD>30)note("CART link: no cart within 30 m\n");
                    else if(*link==2&&!target)note("CART link: this porter rides no vehicle\n");
                    else{
                        auto mode=[&]{uint32_t m=0,id=0;sampler->read(best->entity+0x698,&m,4);sampler->read(best->entity+0x77c,&id,4);std::ostringstream o;o<<"mode "<<m<<" puller 0x"<<std::hex<<id;return o.str();};
                        std::string before=mode();
                        reinterpret_cast<void(*)(uint64_t,uint64_t,bool)>(sampler->base+0x265a260)(best->entity,target,false);
                        std::ostringstream o;o<<"CART link "<<*link<<" cart "<<best->id<<" at "<<int(bestD)<<" m: "<<before<<" -> "<<mode()<<"\n";note(o.str().c_str());}
#else
                    note("CART link needs the game\n");
#endif
                }
                else if(auto cart=mod::puppet::parseCargoCommand(text,mod::runStamp(),"cart");cart&&anchor.pose.available) {
                    // Research: the game's floating-carrier creation (0x2669710(&id, request)): a 0x70-byte request that it
                    // hands to the GameActor manager as actor type 9. Request: +0 position (3 f64), +0x18 rotation
                    // (9 f32), +0x40 variant word (0xffff: default), +0x48 the carrier's cargo record (none here), +0x50
                    // id (the image's default at 0x4af1150), +0x54/+0x55 bytes, +0x58 level-2 flag. "cart N": N m east.
                    uint8_t got[8]{};static const uint8_t want[8]={0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48};
                    if(sampler->read(sampler->base+0x2669710,got,8)&&!std::memcmp(got,want,8)){
                        alignas(16) uint8_t request[0x70]{};auto t=mod::puppet::transform(anchor.pose);t.position[0]+=double(*cart);
                        std::memcpy(request,t.position.data(),24);std::memcpy(request+0x18,t.rotation.data(),36);
                        uint16_t variant=0xffff;std::memcpy(request+0x40,&variant,2);
                        uint32_t id=0;sampler->read(sampler->base+0x4af1150,&id,4);std::memcpy(request+0x50,&id,4);
                        uint32_t out=0;reinterpret_cast<uint32_t*(*)(uint32_t*,const uint8_t*)>(sampler->base+0x2669710)(&out,request);
                        std::ostringstream o;o<<"CART test: requested at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<" id "<<out<<"\n";note(o.str().c_str());
                    }else note("CART test: creation function differs\n");
                }
                else if(auto reason=mod::puppet::parseCargoCommand(text,mod::runStamp(),"catcherend");reason) {
                    // Research: the game's end-of-fight message to every active catcher (0x2a6cf20(manager, -1, &reason,
                    // 0, 0)); the reasons it is called with differ in what the fight leaves (a cleared sphere or not).
                    uint8_t got[8]{};static const uint8_t want[8]={0x4c,0x8b,0xdc,0x55,0x53,0x49,0x8d,0x6b};uint64_t manager=0;
                    if(sampler->read(sampler->base+0x2a6cf20,got,8)&&!std::memcmp(got,want,8)&&sampler->read(sampler->base+0x7bee060,&manager,8)&&manager){
                        uint32_t hash=*reason;reinterpret_cast<void(*)(uint64_t,int32_t,const uint32_t*,uint32_t,uint32_t)>(sampler->base+0x2a6cf20)(manager,-1,&hash,0,0);
                        note(("BT test: catcher end reason "+std::to_string(hash)+"\n").c_str());
                    }else note("BT test: catcher end function differs\n");
                }
                else if(auto rain=mod::puppet::parseCargoCommand(text,mod::runStamp(),"rain");rain&&anchor.pose.available) {
                    // Test: "rain <seconds>" places the game's own timed rain around this porter (the influence the shared
                    // rain uses), so a host can have timefall on demand.
                    try{
                        auto api=mod::weather::nativeApi(*sampler);auto at=mod::puppet::transform(anchor.pose).position;
                        bool ok=api.influence(mod::weather::Mode::Rain,at,250.f,float(std::min<uint32_t>(*rain,900)),0);
                        std::ostringstream o;o<<"WEATHER test: rain for "<<*rain<<" s at "<<at[0]<<","<<at[1]<<","<<at[2]<<(ok?" placed":" refused")<<"\n";note(o.str().c_str());
                    }catch(const std::exception& e){note((std::string("WEATHER test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto lose=mod::puppet::parseCargoCommand(text,mod::runStamp(),"unitlose");lose) {
                    // Test: "unitlose <mission id * 10 + n>" removes this game's cargo of unit n and leaves the unit undelivered
                    // (so the player can only make a partial hand-in).
                    uint64_t id=*lose/10;uint8_t n=uint8_t(*lose%10);unsigned removed=0;uint64_t manager=0;
                    if(cargoDelete&&cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
                        for(auto& r:mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords))
                            if(r.mission==id&&r.unit==n){cargoDelete(r.index);++removed;}
                    std::ostringstream o;o<<"ORDER test: cargo of unit "<<int(n)<<" of "<<std::hex<<id<<std::dec<<" removed ("<<removed<<")\n";note(o.str().c_str());
                }
                else if(auto info=mod::puppet::parseCargoCommand(text,mod::runStamp(),"loadinfo");info) {
                    // Test: "loadinfo <mission id>" logs every cargo record of that order as the shared load reads it, whether
                    // the record is in the manager's list of order cargo (+0x46d330), and the order's own flag word (+0x30).
                    uint64_t manager=0;unsigned n=0;
                    if(cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager){
                        int32_t listed=0;uint64_t list=0;sampler->read(manager+0x46d330,&listed,4);sampler->read(manager+0x46d338,&list,8);
                        for(auto& r:mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords)){
                            if(r.mission!=*info)continue;
                            uint64_t at=manager+0x20+0x240ull*r.index;bool in=false;
                            for(int32_t i=0;i<listed&&i<8192&&!in;++i){uint64_t p=0;in=sampler->read(list+8ull*i,&p,8)&&p==at;}
                            std::ostringstream o;o<<"ORDERLOAD info record "<<r.index<<std::hex<<" handle 0x"<<r.slot<<" unit "<<std::dec<<int(r.unit)<<" location "<<int(mod::cargo::location(r))<<" kind "<<int(mod::cargo::kind(r))
                                <<" type "<<int(r.type)<<std::hex<<" name 0x"<<r.hash<<" item 0x"<<r.item<<" flags 0x"<<r.flags<<" 0x"<<r.flags2<<std::dec<<" life "<<r.life[0]<<" "<<r.life[1]<<" listed "<<in
                                <<" at "<<r.position[0]<<","<<r.position[1]<<","<<r.position[2]<<"\n";note(o.str().c_str());++n;}
                    }
                    std::map<uint64_t,uint8_t> details;uint64_t system=0,array=0,data=0;int32_t count=0;uint32_t flags=0;bool found=false;
                    if(sampler->read(sampler->base+0x7c0aff8,&system,8)&&system&&sampler->read(system+0x108,&array,8)&&array&&sampler->read(array,&count,4)&&sampler->read(array+8,&data,8)&&data)
                        for(int32_t i=0;i<count&&i<8192&&!found;++i){uint64_t id=0;if(sampler->read(data+0xa0ull*i+0x38,&id,8)&&id==*info)found=sampler->read(data+0xa0ull*i+0x30,&flags,4);}
                    uint16_t state=0;for(auto& o:mod::orders::readOrders(*sampler,sampler->base,details))if(o.id==*info)state=o.state;
                    std::ostringstream o;o<<"ORDERLOAD info order "<<std::hex<<*info<<": "<<std::dec<<n<<" cargo record(s), state "<<state<<std::hex<<", order flags 0x"<<(found?flags:0xffffffffu)
                        <<std::dec<<", mirrored here "<<orderLoads.mirrored(*info)<<", waiting cases "<<orderLoads.waiting()<<"\n";note(o.str().c_str());
                }
                else if(auto save=mod::puppet::parseCargoCommand(text,mod::runStamp(),"loadsave");save) {
                    // Test: "loadsave <mission id * 100 + n>" remembers unit n's case of that order as a partner would be told
                    // of it; "loadmake 0" then makes it again 2 m behind the porter (after `unitlose` removed the original).
                    uint64_t id=*save/100;uint8_t n=uint8_t(*save%100);uint64_t manager=0;loadSaved.reset();
                    if(cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
                        for(auto& r:mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords))if(r.mission==id&&r.unit==n&&!loadSaved){
                            mod::cargo::Placement p{r.hash,r.position,1};p.mission=r.mission;p.unit=r.unit;p.type=r.type;p.item=r.item;p.flags=r.flags;p.flags2=r.flags2;p.life[0]=r.life[0];p.life[1]=r.life[1];
                            if(auto tag=mod::orderload::tagOf(p,true)){mod::orderload::Case c;c.tag=*mod::orderload::decode(mod::orderload::encode(*tag),true);c.name=r.hash;c.id=1;loadSaved=c;}}
                    note(loadSaved?"ORDERLOAD test: case remembered\n":"ORDERLOAD test: no such case, or not an order's\n");
                }
                else if(auto make=mod::puppet::parseCargoCommand(text,mod::runStamp(),"loadmake");make&&anchor.pose.available) {
                    needOrderCaseCreate();
                    if(!loadSaved||!orderCaseCreate)note("ORDERLOAD test: nothing remembered, or the creator is unavailable\n");
                    else{
                        auto t=mod::puppet::transform(anchor.pose);double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                        if(l>.5){t.position[0]-=2*fx/l;t.position[1]-=2*fy/l;}
                        t.position[2]+=.5;t.rotation={1,0,0,0,1,0,0,0,1};
                        auto c=*loadSaved;c.position=t.position;c.rotation=t.rotation;bool ok=orderCaseCreate(c);
                        std::ostringstream o;o<<"ORDERLOAD test: unit "<<int(c.tag.unit)<<" of "<<std::hex<<c.tag.mission<<std::dec<<(ok?" asked of the game's creator":" refused by the game (does the unit still exist here?)")<<"\n";note(o.str().c_str());
                    }
                }
                else if(auto unit=mod::puppet::parseCargoCommand(text,mod::runStamp(),"unit");unit) {
                    // Test: "unit <mission id * 10 + n>" marks unit n of that order delivered in this game (as a hand-in would).
                    uint64_t id=*unit/10;uint8_t n=uint8_t(*unit%10);bool done=false;
                    for(auto& u:mod::orders::readUnits(*sampler,sampler->base))if(u.mission==id&&u.unit==n&&u.state==mod::orders::NotDelivered){
#ifdef _WIN32
                        *reinterpret_cast<uint16_t*>(u.stateAt)=mod::orders::Delivered;done=true;
#endif
                    }
                    // ... and removes this game's cargo of that unit, wherever it is (as if the partner had handed it in).
                    unsigned removed=0;uint64_t manager=0;
                    if(done&&cargoDelete&&cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
                        for(auto& r:mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords))
                            if(r.mission==id&&r.unit==n){cargoDelete(r.index);++removed;}
                    std::ostringstream o;o<<"ORDER test: unit "<<int(n)<<" of "<<std::hex<<id<<std::dec<<(done?" marked delivered, ":" not waiting, ")<<removed<<" cargo record(s) removed\n";note(o.str().c_str());
                }
                else if(auto what=mod::puppet::parseCargoCommand(text,mod::runStamp(),"rewards");what) {
                    // Test: "rewards 0" prints every facility's connection points and level, "rewards 1" the porter's
                    // likes and grade totals (read-only, whatever share_rewards says).
                    if(*what==0){
                        auto facilities=mod::rewards::readFacilities(*sampler,sampler->base);
                        mod::rewards::readHighest(*sampler,sampler->base,facilities);
                        note(("REWARD test: "+std::to_string(facilities.size())+" facilities\n").c_str());
                        for(size_t i=0;i<facilities.size();++i)note(("REWARD test: "+std::to_string(i)+" "+rewardLine(facilities[i])+" "+rewardCap(facilities[i],facilities[i].points)+"\n").c_str());
                    }
                    else{
                        auto p=mod::rewards::readPorter(*sampler,sampler->base);std::ostringstream o;
                        o<<"REWARD test: porter "<<(p.readable?"readable":"unreadable")<<" likes "<<p.likes<<" online "<<p.likesOnline<<" experience";
                        for(auto x:p.experience)o<<" "<<x;
                        o<<" level";for(auto x:p.level)o<<" "<<x;
                        o<<"\n";note(o.str().c_str());
                    }
                }
                else if(auto add=mod::puppet::parseCargoCommand(text,mod::runStamp(),"reward_add");add) {
                    // Test: "reward_add <row * 10000 + points>" adds 1..9999 connection points to the facility in that
                    // row of "rewards 0" with the game's own routine (needs share_rewards).
                    try{
                        if(!config.shareRewards)throw std::runtime_error("share_rewards is off");
                        auto api=mod::rewards::nativeApi(*sampler);auto facilities=mod::rewards::readFacilities(*sampler,sampler->base);
                        size_t row=*add/10000;int32_t points=int32_t(*add%10000);
                        if(row>=facilities.size()||points<1||inEvent||!cache.available)note("REWARD test: add refused (row or points out of range, or the porter is not in the world)\n");
                        else{
                            auto& f=facilities[row];int32_t owed=mod::rewards::Sync::owed(f,{f.hash,f.points+points,f.level});
                            bool ok=owed>0&&api.add(f.resource,owed);int32_t after[2]{f.points,f.level};sampler->read(f.record+8,after,8);
                            std::ostringstream o;o<<"REWARD test: "<<rewardLine(f)<<": "<<owed<<(ok?" added":" not added")<<", now points "<<after[0]<<" level "<<after[1]<<" ("<<rewardCapNow(f,after[0])<<")\n";note(o.str().c_str());
                        }
                    }catch(const std::exception& e){note((std::string("REWARD test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto order=mod::puppet::parseCargoCommand(text,mod::runStamp(),"order");order) {
                    // Test: "order <mission id>" asks the game to start that order; + 1000000000 to complete it,
                    // + 2000000000 to give it up (the game's own queued requests, orders.h).
                    try{
                        auto request=mod::orders::nativeRequest(*sampler);uint8_t what=uint8_t(1+*order/1000000000u);uint64_t id=*order%1000000000u;
                        bool ok=what<=3&&request(id,what);
                        std::ostringstream o;o<<"ORDER test: request "<<int(what)<<" id "<<std::hex<<id<<std::dec<<(ok?" accepted":" refused")<<"\n";note(o.str().c_str());
                    }catch(const std::exception& e){note((std::string("ORDER test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto goal=mod::puppet::parseCargoCommand(text,mod::runStamp(),"goal");goal) {
                    // Lab, read-only: "goal <mission id>" logs where the game wants that static order delivered; "goal 0"
                    // logs every main order and every order under way (orders.h, Goal). Nothing of the game is changed.
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("ORDER goal refused: needs puppet_probe (the lab's command files)\n");
                    else try{
                        auto call=mod::orders::nativeGoal(*sampler);size_t n=0;
                        for(auto& g:mod::orders::readGoals(*sampler,sampler->base,*goal,call)){note((mod::orders::goalLine(g)+"\n").c_str());++n;}
                        std::ostringstream o;o<<"ORDER goal done "<<n<<"\n";note(o.str().c_str());
                    }catch(const std::exception& e){note((std::string("ORDER goal unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto finish=mod::puppet::parseCargoCommand(text,mod::runStamp(),"finish");finish) {
                    // Lab, game thread: "finish <mission id>" completes that main or sub order, whose units are all delivered, the way
                    // the delivery terminal does, story included (graph event, instance mark, completion entry: orders.h, FinishCalls);
                    // "finish <id + 1000000000>" does the same without the graph event. Refuses with a logged reason.
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("FINISH refused: needs puppet_probe (the lab's command files)\n");
                    else if(!gameContext||!sampler)note("FINISH refused: not on the game thread\n");
                    else try{
                        auto calls=mod::orders::nativeFinish(*sampler);auto ask=mod::orders::finishAsk(*finish);
                        auto result=mod::orders::finishOrder(*sampler,sampler->base,ask,calls);
                        std::ostringstream head;head<<"FINISH "<<std::hex<<ask.id<<std::dec<<(ask.graph?"":" (no graph event)")<<": ";
                        for(auto& step:result.steps)note((head.str()+step+"\n").c_str());
                        note((head.str()+(result.done?"done":"not done")+"\n").c_str());
                    }catch(const std::exception& e){note((std::string("FINISH unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto kind=mod::puppet::parseCargoCommand(text,mod::runStamp(),"mule");kind&&anchor.pose.available) {
                    // Test: "mule <kind>" puts the standing MULE nearest to the porter down (0 knocked, 1 fainted, 2 asleep, 3 dead).
                    try{
                        auto defeat=mod::enemies::nativeDefeat(*sampler);auto mules=mod::enemies::readMules(*sampler,sampler->base);
                        auto here=mod::puppet::transform(anchor.pose).position;const mod::enemies::Mule* best=nullptr;double bestD=1e18;
                        for(auto& m:mules){if(mod::enemies::condition(m.state,m.flags)!=mod::enemies::Up||m.state==5)continue;
                            double dx=m.position[0]-here[0],dy=m.position[1]-here[1],d=dx*dx+dy*dy;if(d<bestD){bestD=d;best=&m;}}
                        if(*kind==9){
                            auto alert=mod::enemies::nativeAlert(*sampler);auto camps=mod::enemies::readCamps(*sampler,sampler->base);
                            std::ostringstream o;o<<"MULE test: "<<camps.size()<<" camps, phases";for(auto& c:camps)o<<" "<<c.phase;
                            // the camp whose members are nearest is not known here: alert every calm camp (test only)
                            for(auto& c:camps)if(!mod::enemies::alarmed(c.phase))alert(c.uuid);
                            o<<"; all put on alert\n";note(o.str().c_str());
                        }
                        else if(!best||*kind>3)note("MULE test: none standing, or kind out of range\n");
                        else{defeat(best->address,uint8_t(*kind));std::ostringstream o;o<<"MULE test: id "<<std::hex<<best->id<<std::dec<<" kind "<<*kind<<" lod "<<best->lod<<" at "<<best->position[0]<<","<<best->position[1]<<","<<best->position[2]<<" ("<<std::sqrt(bestD)<<" m)\n";note(o.str().c_str());}
                    }catch(const std::exception& e){note((std::string("MULE test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto count=mod::puppet::parseCargoCommand(text,mod::runStamp(),"muleat");count&&anchor.pose.available) {
                    // Test, read-only: "muleat <n>" logs the n MULEs nearest to the porter (at most 12) as the position sync sees them.
                    auto mules=mod::enemies::readMules(*sampler,sampler->base);auto here=mod::puppet::transform(anchor.pose).position;
                    auto metres=[&](const mod::enemies::Mule& m){double d=0;for(int k=0;k<3;++k)d+=(m.position[k]-here[k])*(m.position[k]-here[k]);return std::sqrt(d);};
                    std::sort(mules.begin(),mules.end(),[&](const mod::enemies::Mule& a,const mod::enemies::Mule& b){return metres(a)<metres(b);});
                    std::ostringstream o;o<<"MULEPOS test: "<<mules.size()<<" MULEs, porter at "<<here[0]<<","<<here[1]<<","<<here[2]<<"\n";
                    for(size_t i=0;i<mules.size()&&i<std::min<uint32_t>(*count,12);++i){auto& m=mules[i];
                        o<<"MULEPOS test: key "<<std::hex<<mod::enemies::key(m.uuid)<<" id "<<m.id<<std::dec<<" lod "<<m.lod<<" state "<<m.state<<" at "<<m.position[0]<<","<<m.position[1]<<","<<m.position[2]
                         <<" heading "<<mod::enemyposes::heading(m.rotation)<<" "<<metres(m)<<" m"<<(m.rides?" rides":"")<<"\n";}
                    note(o.str().c_str());
                }
                else if(auto cm=mod::puppet::parseCargoCommand(text,mod::runStamp(),"mulemove");cm&&anchor.pose.available) {
                    // Test: "mulemove <cm>" moves the standing MULE nearest to the porter that many centimetres east with the
                    // MULE actor's own teleport (50 is one pull step, 500 a snap), and reads it back.
                    try{
                        auto move=mod::enemyposes::nativeTeleport(*sampler);auto mules=mod::enemies::readMules(*sampler,sampler->base);
                        auto here=mod::puppet::transform(anchor.pose).position;const mod::enemies::Mule* best=nullptr;double bestD=1e18;
                        for(auto& m:mules){if(mod::enemies::condition(m.state,m.flags)!=mod::enemies::Up||m.state==5)continue;
                            double d=0;for(int k=0;k<3;++k)d+=(m.position[k]-here[k])*(m.position[k]-here[k]);if(d<bestD){bestD=d;best=&m;}}
                        if(!best||*cm>10000)note("MULEPOS test: none standing, or more than 100 m asked\n");
                        else{mod::enemyposes::Place p;p.position=best->position;p.position[0]+=double(*cm)/100.;p.rotation=mod::enemyposes::upright(mod::enemyposes::heading(best->rotation));
                            bool ok=move(best->address,p);std::array<double,3> after{};sampler->read(best->address+0x28,after.data(),24);
                            std::ostringstream o;o<<"MULEPOS test: key "<<std::hex<<mod::enemies::key(best->uuid)<<std::dec<<" lod "<<best->lod<<" "<<std::sqrt(bestD)<<" m away, from "<<best->position[0]<<","<<best->position[1]<<","<<best->position[2]
                                <<" asked "<<p.position[0]<<","<<p.position[1]<<","<<p.position[2]<<" now "<<after[0]<<","<<after[1]<<","<<after[2]<<(ok?" moved":" REFUSED")<<"\n";note(o.str().c_str());}
                    }catch(const std::exception& e){note((std::string("MULEPOS test unavailable: ")+e.what()+"\n").c_str());}
                }
                else if(auto count=mod::puppet::parseCargoCommand(text,mod::runStamp(),"mulegoal");count&&anchor.pose.available) {
                    // Test, read-only (mule_goal.h): "mulegoal <n>" logs the movement goal of the n MULEs with a body nearest to
                    // the porter (at most 12): every link by guarded reads, `unreadable` for one that fails.
                    if(!config.shareEnemyPositions)note("MULEGOAL test: off (share_enemy_positions is not set)\n");
                    else{
                        auto mules=mod::enemies::readMules(*sampler,sampler->base);auto here=mod::puppet::transform(anchor.pose).position;
                        auto metres=[&](const mod::enemies::Mule& m){double d=0;for(int k=0;k<3;++k)d+=(m.position[k]-here[k])*(m.position[k]-here[k]);return std::sqrt(d);};
                        mules.erase(std::remove_if(mules.begin(),mules.end(),[](const mod::enemies::Mule& m){return m.lod!=2;}),mules.end());
                        std::sort(mules.begin(),mules.end(),[&](const mod::enemies::Mule& a,const mod::enemies::Mule& b){return metres(a)<metres(b);});
                        size_t n=std::min<size_t>(mules.size(),std::min<uint32_t>(*count,12));
                        std::ostringstream o;o<<"MULEGOAL test: "<<mules.size()<<" MULEs with a body, "<<n<<" shown, porter at "<<here[0]<<","<<here[1]<<","<<here[2]<<"\n";
                        for(size_t i=0;i<n;++i){auto& m=mules[i];
                            o<<"MULEGOAL test: key "<<std::hex<<mod::enemies::key(m.uuid)<<" id "<<m.id<<std::dec<<" life "<<m.state<<" at "<<m.position[0]<<","<<m.position[1]<<","<<m.position[2]<<" dist "<<metres(m)
                             <<mod::mulegoal::describe(mod::mulegoal::read(*sampler,sampler->base,m.address),sampler->base)<<"\n";}
                        note(o.str().c_str());
                    }
                }
                else if(auto argument=mod::puppet::parseCargoCommand(text,mod::runStamp(),"mulegoto");argument&&anchor.pose.available) {
                    // Test, a checked write and no call (mule_goal.h): "mulegoto <cm>" gives the nearest walking MULE with a body,
                    // 6 m or more from the porter, a forced destination that many centimetres (at most 5000) east of its own, once;
                    // "mulegoto <cm+1000000>" writes it every tick for 5 s. The goal is logged twice a second, and for 3 s after.
                    // "mulegoto <cm+2000000>": once, for the nearest MULE that stands at its walk goal, watched for 20 s.
                    auto wanted=mod::mulegoal::ask(*argument);
                    if(!config.shareEnemyPositions)note("MULEGOAL test: off (share_enemy_positions is not set)\n");
                    else if(!wanted)note("MULEGOAL test: forced refused: offset over 5000 cm\n");
                    else if(muleGoto.active)note("MULEGOAL test: forced refused: the last mulegoto is still watched\n");
                    else{
                        auto mules=mod::enemies::readMules(*sampler,sampler->base);auto here=mod::puppet::transform(anchor.pose).position;
                        auto metres=[&](const mod::enemies::Mule& m){double d=0;for(int k=0;k<3;++k)d+=(m.position[k]-here[k])*(m.position[k]-here[k]);return std::sqrt(d);};
                        std::sort(mules.begin(),mules.end(),[&](const mod::enemies::Mule& a,const mod::enemies::Mule& b){return metres(a)<metres(b);});
                        auto writable=mod::mulegoal::nativeWritable();const mod::enemies::Mule* best=nullptr;mod::mulegoal::Chain chain;std::string last="no standing MULE with a body";unsigned looked=0;
                        for(auto& m:mules){if(m.lod!=2||mod::enemies::condition(m.state,m.flags)!=mod::enemies::Up||m.state==5)continue;
                            if(++looked>12)break;
                            chain=mod::mulegoal::read(*sampler,sampler->base,m.address);last=mod::mulegoal::refusal(*sampler,sampler->base,chain,m.position,here,writable);
                            // "<cm+2000000>": a MULE that stands at its walk goal (everything else as for a walking one).
                            if(wanted->standing){if(last=="not walking"&&mod::mulegoal::refusal(*sampler,sampler->base,chain,m.position,here,writable,false).empty()){best=&m;break;}
                                if(last.empty())last="it walks";continue;}
                            if(last.empty()){best=&m;break;}}
                        if(!best)note(("MULEGOAL test: forced refused: none of the "+std::to_string(std::min(looked,12u))+" nearest can be forced, the last: "+last+"\n").c_str());
                        else{
                            auto destination=mod::mulegoal::east(*chain.destination,wanted->cm);uint64_t key=mod::enemies::key(best->uuid);
                            { std::ostringstream o;o<<"MULEGOAL test: forced before key "<<std::hex<<key<<std::dec<<" cm "<<wanted->cm<<" repeat "<<(wanted->repeat?1:0)<<" to "<<destination[0]<<","<<destination[1]<<","<<destination[2]
                                <<" at "<<best->position[0]<<","<<best->position[1]<<","<<best->position[2]<<" dist "<<metres(*best)<<mod::mulegoal::describe(chain,sampler->base)<<"\n";note(o.str().c_str()); }
                            auto why=mod::mulegoal::force(*sampler,sampler->base,chain,best->position,here,destination,!wanted->standing,writable,mod::mulegoal::nativePoke());
                            { std::ostringstream o;o<<"MULEGOAL test: forced after key "<<std::hex<<key<<std::dec<<" result "<<(why.empty()?"written":"REFUSED: "+why)
                                <<mod::mulegoal::describe(mod::mulegoal::read(*sampler,sampler->base,best->address),sampler->base)<<"\n";note(o.str().c_str()); }
                            if(why.empty()){auto& g=muleGoto;g=MuleGoto{};g.active=true;g.first=false;g.key=key;g.chain=chain;g.destination=destination;g.writes=1;
                                g.until=wanted->repeat?now+mod::mulegoal::RepeatMs:now;g.watchUntil=g.until+(wanted->standing?mod::mulegoal::StandingWatchMs:mod::mulegoal::WatchMs);g.logAt=now+mod::mulegoal::LogMs;}
                        }
                    }
                }
                else if(auto mask=mod::puppet::parseCargoCommand(text,mod::runStamp(),"unbuild");mask&&unconstruct&&anchor.entity&&anchor.pose.available) {
                    // Removal experiment: "unbuild <mask> <stamp>", a 6 x 6 x 10 m box around the point 4 m in front of the
                    // porter; mask bit 1 = owner 1, bit 2 = owner 0, bit 4 = owner 2.
                    auto t=mod::puppet::transform(anchor.pose);double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                    if(l>.5){t.position[0]+=4*fx/l;t.position[1]+=4*fy/l;}
                    unconstruct({-3,-3,-5,0},{3,3,5,0},t,*mask&1,*mask&2,*mask&4);
                    note(("UNBUILD mask "+std::to_string(*mask)+"\n").c_str());
                }
                else if(auto code=mod::puppet::parseCargoCommand(text,mod::runStamp(),"request");code&&constructRequest&&anchor.entity&&anchor.pose.available) {
                    // Research: "request <type + 1000*variant> <stamp>" queues a construction request built by the mod,
                    // 4 m in front of the porter, with a set of the request's flag bytes (game_offsets.md): 0 the wait for
                    // the build effect only (as the game's CreateConstruction export), 1 + the bytes both built and
                    // downloaded requests have, 2 + the built ones, 3 + the save's extra two, 4 = 3 + the upload flag,
                    // 5 no flag at all: built at once, 6 the upload flag only: built at once and uploaded.
                    uint32_t kind=*code%1000,variant=*code/1000;std::vector<uint16_t> flags;
                    if(variant<=4)flags.push_back(0x645);
                    if(variant>=1&&variant<=4)flags.insert(flags.end(),{0x625,0x627,0x631,0x632,0x634,0x63b});
                    if(variant>=2&&variant<=4)flags.insert(flags.end(),{0x641,0x644,0x647});
                    if(variant>=3&&variant<=4)flags.insert(flags.end(),{0x63d,0x63e});
                    if(variant==4||variant==6)flags.push_back(0x620);
                    if(kind>=46||variant>6)note("CONSTRUCT request refused: out of range\n");
                    else {
                        auto t=mod::puppet::transform(anchor.pose);double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                        if(l>.5){t.position[0]+=4*fx/l;t.position[1]+=4*fy/l;}
                        auto id=constructRequest(uint8_t(kind),t,flags);
                        std::ostringstream o;o<<"CONSTRUCT request type "<<kind<<" variant "<<variant<<" id "<<id<<" at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<"\n";note(o.str().c_str());
                    }
                }
                else if(auto type=mod::puppet::parseCargoCommand(text,mod::runStamp(),"construct");type&&construct&&anchor.entity&&anchor.pose.available) {
                    // Structure experiment: "construct <type> <stamp>" (type < 46; +100 sets the flag) 4 m in front of the porter.
                    bool flag=*type>=100;uint32_t kind=flag?*type-100:*type;
                    if(kind>=46)note("CONSTRUCT refused: type out of range\n");
                    else {
                        auto t=mod::puppet::transform(anchor.pose);double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                        if(l>.5){t.position[0]+=4*fx/l;t.position[1]+=4*fy/l;}
                        construct(uint8_t(kind),t,flag);
                        std::ostringstream o;o<<"CONSTRUCT type "<<kind<<" flag "<<flag<<" at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<"\n";note(o.str().c_str());
                    }
                }
                else if(auto spawn=mod::spawners::parse(text,mod::runStamp());spawn){
                    if(spawn->keyed)spawn->fights=uint8_t(fightCap.value);   // the lab's limit (multiboss cap); the job runner sets its own
                    runSpawner(*spawn,anchor,gameContext);}
                else if(auto bt=mod::btareas::parse(text,mod::runStamp());bt)runBtAreas(*bt,gameContext);
                else if(auto snapshot=mod::cargosnapshot::parse(text,mod::runStamp());snapshot){
                    uint64_t manager=0;if(cargoManagerSlot)sampler->read(cargoManagerSlot,&manager,8);
                    mod::cargosnapshot::Context c;if(anchor.pose.available)c.porter=anchor.pose.position;
                    c.made=[this](const mod::cargo::Record& r){return storyCases.made(r)||cargoSync.mirrored(r)||groupSync.mirrored(r);};
                    // Only name a porter index when the existing selection and carried-record readers agree.
                    if(anchor.entity&&sampler->signatures.size()==6){auto slot=sampler->signatures[0].targets.find("player_manager_global");
                        uint64_t pm=0,entity=0;
                        if(slot!=sampler->signatures[0].targets.end()&&sampler->read(slot->second,&pm,8)&&pm){
                            auto selected=sampler->selectPlayer(pm);
                            if(selected.player&&sampler->read(selected.player+0x70,&entity,8)&&entity==anchor.entity)
                                if(auto carried=mod::carry::readCarried(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager))
                                    for(const auto& r:*carried)c.porters[r.index]=unsigned((selected.slot-pm-0x48)/8);
                        }
                    }
                    mod::cargosnapshot::scan(*sampler,manager,cargoManagerVtable,*snapshot,c,[this](const std::string& line){note(line.c_str());});
                }
                else if(list) {
                    // Every record in use within `list` metres of the porter (0 = all): slot, +1c, +20, hash, position.
                    uint64_t manager=0;std::vector<mod::cargo::Record> records;
                    if(cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8))records=mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords);
                    std::ostringstream o;o<<"CARGO list "<<records.size()<<" records"<<std::hex;
                    for(auto& r:records){
                        double d=anchor.pose.available?std::hypot(r.position[0]-anchor.pose.position[0],r.position[1]-anchor.pose.position[1]):0;
                        if(*list&&(!anchor.pose.available||d>*list))continue;
                        o<<" | i="<<std::dec<<r.index<<std::hex<<" slot="<<r.slot<<" h=0x"<<r.holder<<" s=0x"<<r.state<<" item=0x"<<r.hash<<std::dec<<" at="<<std::setprecision(7)
                         <<r.position[0]<<","<<r.position[1]<<","<<r.position[2]<<std::hex;
                    }
                    note((o.str()+"\n").c_str());
                }
                else if(!id){}   // not a cargo line: another handler's (spawn, scenefog...), which answers itself (live sm1: "CARGO refused command" after each)
                else if(!anchor.entity||!anchor.pose.available)note("CARGO refused command: the porter is not readable now\n");
                else {
                    // Two metres behind the porter (the side he just came from is free), half a metre up, upright.
                    auto t=mod::puppet::transform(anchor.pose);double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                    if(l>.5){t.position[0]-=2*fx/l;t.position[1]-=2*fy/l;}
                    t.position[2]+=.5;
                    t.rotation={1,0,0,0,1,0,0,0,1};
                    cargoCreate(*id,t);
                    note(("CARGO create id="+std::to_string(*id)+"\n").c_str());
                }
            }
            stage="continue";stages.enter("continue",mod::nowUs());
            if(continueLastSave&&gameContext) {
                if(continueAgain){continueAgain=false;autoContinue.again(now-startedAt);autoNoted=false;note("AUTO continue asked again (test command)\n");}
                if(autoContinue.tick(now-startedAt,cache.available)){continueLastSave();if(autoContinue.calls()==1)note("AUTO continue: asking the game to load the last save\n");}
                if(autoContinue.done()&&!autoNoted){autoNoted=true;note(("AUTO in game after "+std::to_string((now-startedAt)/1000)+" s, "+std::to_string(autoContinue.calls())+" requests\n").c_str());}
            }
            stage="body";stages.enter("body",mod::nowUs());
            if(body&&gameContext)tickBody();
            stage="pad";stages.enter("pad",mod::nowUs());
            tickUi();tickPad();notePose();
            repTickEnd(now);
            stage="idle";stages.enter("idle",mod::nowUs());
            if(unappliedReceive) {receiveApply.add(clock-unappliedReceive);unappliedReceive=0;}
            if(gameContext){auto line=stages.report(mod::nowUs());if(!line.empty()){note(line.c_str());
                note(("CONTROLS read between ticks: "+std::to_string(frameSamples.exchange(0))+" frames in the last minute\n").c_str());}
}
            if(gameContext&&now>=gameFramesAt+15000){const uint64_t frames=gameFrames.exchange(0);if(gameFramesAt)note(("FRAMES "+std::to_string(frames)+" game frames in the last 15 s ("+std::to_string(frames/15)+" a second)\n").c_str());gameFramesAt=now;}
            if(!cache.available && !game) {err="provider unavailable during tick";note(err.c_str());return false;}
            if(now-startedAt>1000 && config.provider=="synthetic" && cache.remote.visible && core->connected()) {
                uint64_t behind=core->presentationDelayMs();auto truth=mod::trajectory(now>behind?now-behind:0,config.peerSlot);double e=0;
                for(unsigned i=0;i<3;++i) e+=std::pow(cache.remote.state.position[i]-truth.position[i],2);
                if(errors.size()<100000)errors.push_back(std::sqrt(e));
            }
            return true;
        }catch(const std::exception& e){err=e.what();return false;}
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
    void Runtime::releaseReloadWorld() {
        if(!sampler)return;
        spectateStop("reload");
        if(roster)roster->close();
        if(helpPage)helpPage->close();
        if(nameTags)nameTags->tick(false,{});
        if(markers)markers->clear();
        if(stacks)stacks->clear();
        if(gears)gears->clear(); // child entities must leave before their parents
        wbtRestore();
        worldRestore(mod::nowMs());   // the copies this game put to sleep are woken before the code that knows them goes
        animDrop();animWorld=0;animTickedAt=0;   // the enemies' bindings are the old world's
        if(ride)ride->tick(mod::nowMs(),false,0,nullptr);
        if(fleet)fleet->tick(mod::nowMs(),false,{});
        if(cartApi){cartDisplay.clear(*cartApi);for(auto& c:otherCarts)c.second.clear(*cartApi);}
        if(twin){twin->mirror(nullptr,false);twin->tick(true,nullptr);}
        if(ownTwin){ownTwin->mirror(nullptr,false);ownTwin->tick(true,nullptr);}
        if(own)own->remove();
        ownEntity=0;
        auto anchor=anchorNow();
        if(otherBodies)otherBodies->drive({},anchor,mod::nowMs());
        if(crowdBodies)crowdBodies->drive({},anchor,mod::nowMs());
        if(body)body->remove();
        if(puppet)puppet->stop();
    }
    Runtime::~Runtime() {
        running=false;if(ticker.joinable())ticker.join();if(worker.joinable())worker.join();
        stopHandPrompt("shutdown",mod::nowMs());
        try{for(const auto& line:mod::hudrow::rowShutdown())note((line+"\n").c_str());}catch(...){}   // restore HUD hooks and glyph opacity before unload
        {std::string why;try{if(!restoreHooks(why))note(("shutdown: hooks left in place: "+why+"\n").c_str());}catch(...){}}   // the slots the game's workers call into this module go back first
        mod::cutscene::native::shutdown();
        mod::handin::native::shutdown();
        // Debug registers of the write watch cleared on every thread and its handler removed before this module goes.
        mod::writewatch::engine::shutdown();
        // The weapon slot overflow's detours point into this module: the game's bytes go back before it unloads, then a
        // moment for a job thread still inside allocate(). Overflow slots in use stay (their memory is not the module's).
        if(mod::whaleclamp::installed())mod::whaleclamp::uninstall();
        if(mod::moverclamp::installed())mod::moverclamp::uninstall();
        if(mod::lpredirect::installed()){mod::lpredirect::uninstall();std::this_thread::sleep_for(std::chrono::milliseconds(50));}   // the stubs' page stays: a thread may still return through it
        // The perception lab's notice filters point into this module, its vtable copies at its thunks: put back first.
        if(mod::perception::hooks::shutdown())std::this_thread::sleep_for(std::chrono::milliseconds(50));
        if(mod::weaponslots::installed()){mod::weaponslots::uninstall();std::this_thread::sleep_for(std::chrono::milliseconds(50));}
        // All async readers must finish while their sampler, logs and Winsock
        // still exist (member destruction used to happen after Close/WSACleanup).
        stackJob.wait();likesJob.wait();rescueJob.wait();pullJob.wait();gestureJob.wait();rosterJob.wait();
        voiceJob.wait();pulseJob.wait();onlineJob.wait();noticeJob.wait();dialogJob.wait();chatHudJob.wait();
        spectateCamJob.wait();spectateStackJob.wait();spectateHudJob.wait();travelNativeJob.wait();helpJob.wait();
        pinsApiJob.wait();tagJob.wait();markerJob.wait();
        discovery.reset();serverWorldLink.reset();liveReader.reset();courier.reset();handCourier.reset();
        mapLink.reset();rosterMapLink.reset();deliveryBoard.reset();enemyCourier.reset();deliveryCourier.reset();
        if(core && socket!=INVALID_SOCKET) {try{core->disconnect(mod::nowMs());}catch(...){}}
        if(others){try{others->clear(mod::nowMs());}catch(...){}}
        relayStop();
        playerColours.reset();
        if(quickWheel){quickWheel->close();if(quickNative.setActive)quickNative.setActive(false);}
        if(debugPanel){debugPanel->close();if(panelKeysTaken&&panelKeys.give)panelKeys.give();panelKeysTaken=false;}menuOpenNow=false;menuListening=false;
        if(chatBox)chatBox->close();chatTyping=false;chatLink.reset();   // its thread ends within a read's time-outs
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
        if(socket!=INVALID_SOCKET)closesocket(socket);
        padShared.enabled=false;{std::lock_guard<std::mutex> l(padShared.lock);padShared.player.stop();}
        chatTyping=false;spectatingNow=false;
        diagnostic.Close();
#ifdef _WIN32
        if(wsa)WSACleanup();
        if(log!=INVALID_HANDLE_VALUE)CloseHandle(log);
        if(presenceLog!=INVALID_HANDLE_VALUE)CloseHandle(presenceLog);
#else
        if(log!=-1)close(log);
        if(presenceLog!=-1)close(presenceLog);
#endif
    }

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
