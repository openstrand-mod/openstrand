#include "codepins.h"
#include "image.h"
#include "runtime.h"
#include "body.h"
#include "environment.h"
#include "gamelayout.h"
#include "runtime_chargear.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
// One of the other players' bodies' game calls timed as a TICK stage of its own ("body create", "body dress", "body network",
// "body boots"), then back to the stage it ran in. Making a body is spread over ticks (others.h Body::tick): a tick that still
// makes two of the heavy calls (creation, dress, network) is counted and said at most once a minute. Game thread only.
struct BodyCalls {uint64_t tick=0,shared=0;unsigned inTick=0;};
BodyCalls bodyCalls;
template<class F> auto bodyCall(Runtime& r,const char* stage,bool heavy,F&& f){
    struct Back {Runtime& r;const char* stage;~Back(){r.stages.enter(stage,mod::nowUs());}} back{r,r.stages.name};
    r.stages.enter(stage,mod::nowUs());
    if(heavy){
        if(bodyCalls.tick!=r.tickId){bodyCalls.tick=r.tickId;bodyCalls.inTick=0;}
        if(++bodyCalls.inTick==2){++bodyCalls.shared;r.noteLimited("bodyheavy",60000,"BODY a tick made more than one heavy body call ("+std::to_string(bodyCalls.shared)+" so far)");}
    }
    return f();
}
}
    void Runtime::loop() {
        try {
            mod::Cadence cadence(2000);
            while(running) {
                {std::unique_lock<std::timed_mutex> guard(mutex,std::chrono::seconds(5));
                if(!guard.owns_lock()){
#ifndef MOD_MUTANT_NO_STALL_REPORT
                    if(!stallNoted){stallNoted=true;std::string m=std::string("STALL the game thread has held the mod for over 5 s in '")+stage.load()+"'; the mod has stopped\n";try{note(m.c_str());}catch(...){}}
#endif
                    continue;
                }
                auto clock=mod::nowUs();auto now=clock/1000;
                watchRing(clock);
                if(lastNetwork)networkTick.add(clock-lastNetwork);
                lastNetwork=clock;
                // The transport for other players is polled here, under this lock, and feeds othersEntered / othersLeft /
                // othersReceived; then their sessions tick.
                relayPoll(now);
                if(others)others->tick(now);}
                cadence.wait();
            }
        } catch(const std::exception& e) {std::lock_guard<std::timed_mutex> guard(mutex);failed=true;failure=e.what();try{note(failure.c_str());}catch(...){}running=false;}
    }
    bool Runtime::startPart(const char* name,const std::function<void()>& f){
        try{
#ifdef MOD_FAKE_NETWORK
            // The fake world has no game code: a test names the parts whose pins refuse (MOD_TEST_MISMATCH=puppet,cargo_give).
            if(const char* t=std::getenv("MOD_TEST_MISMATCH")){const std::string list=std::string(",")+t+",";
                if(list.find(std::string(",")+name+",")!=std::string::npos)throw std::runtime_error(std::string(name)+" test pin (0x1000) has no place in this game build (fake)");}
#endif
            f();return true;
        }catch(const std::exception& e){
#ifdef MUTANT_FEATUREOFF_REFUSE_ALL
            throw;   // the mutant: any part refuses the mod, as before this framework
#endif
            if(mod::featureoff::isCore(name))throw;   // nothing works without it: the mod refuses as before
            partOff(name,e.what());return false;}
    }
    void Runtime::partOff(const std::string& name,const std::string& why){
        namespace fo=mod::featureoff;
        if(featuresOff.off(name,why))note((fo::line(name,why)+"; the rest of the mod keeps running\n").c_str());
        const auto* p=fo::part(name);if(!p)return;
        const auto now=mod::nowMs();
        std::vector<std::string> keys(p->keys.begin(),p->keys.end());
        for(auto& k:keys){health.unavailable(k,fo::reasonFor(*p,why),now);
            if(featuresOff.off(k,why,name))note((fo::line(k,"needs "+name)+"\n").c_str());}
        for(auto& k:fo::dependents(keys)){
            std::string parent;for(auto& f:mod::modstatus::registry())if(k==f.key)parent=f.parent;
            health.unavailable(k,fo::reasonNeeds(mod::modstatus::titleOf(parent)),now);
            if(featuresOff.off(k,"needs "+parent,parent))note((fo::line(k,"needs "+parent)+"\n").c_str());}
#ifndef MUTANT_FEATUREOFF_ROWS_RUN
        for(auto* row:p->rows)if(!featureStopped(row))stoppedFeatures.push_back(row);
#endif
    }
    void Runtime::init(const std::filesystem::path& path) {
        modFolder=path.parent_path();
        config=mod::parseConfig(readConfig(path));
        {using namespace common;const auto board=ownkeys::parse(config.ownKeys);ownkeys::use(board);
         if(ownkeys::changed()){tongue::finish([](const std::string& english,std::string said){return ownkeys::words(english,std::move(said));});}else tongue::finish(nullptr);}
        mod::setFastTimers(config.testFastTimers);
        diagnostic.Bind(diagnosticHost);
        if(!diagnostic.Open(diag::DefaultLogsDir(),"game",config.maxLogMb))
            std::cerr<<"mod: player diagnostic log unavailable\n";
        if(config.logging) {
#ifdef _WIN32
            auto filename=path.parent_path()/("mod-"+mod::runStamp()+".log");safePath(filename);
            if(!log.open(filename)) throw std::runtime_error("cannot exclusively create instance mod log");
#else
            auto filename=path.parent_path()/("mod-"+mod::runStamp()+".log");safePath(filename);if(!log.open(filename))throw std::runtime_error("cannot create mod log");
#endif
        }
        if(common::ownkeys::changed())note(("OWNKEYS "+common::ownkeys::format(common::ownkeys::parse(config.ownKeys))+"\n").c_str());
        if(mod::fastTimersEnabled())note("TEST-ONLY test_fast_timers enabled\n");
        for(const auto& k:config.retiredKeys)note(("CONFIG "+k+": a retired feature's key, ignored\n").c_str());
        routeStart();   // a bad challenge string refuses the start with its reason
        jobStart();     // so does a job in the config that cannot be loaded
        strandboxStart();
        if(config.discovery) {
            discovery=std::make_unique<mod::discovery::Worker>(path,config.discoveryOptions);
            note("read-only discovery worker started; no provider, network or game calls\n");
            return;
        }
        if(config.provider!="game")worldCargoStart();
        if(config.provider=="game") {
            // Real failures (cannot create the log, hash mismatch, signature scan failure) throw and refuse startup.
            // An unavailable pose (main menu, loading) is NORMAL: presence stays gated until a pose is available.
            openPresenceLog(path);
            sampler=openSampler();stages.reads=sampler?&sampler->reads:nullptr;
            // Which executable this is (builds.h): the pinned Steam ds.exe, or a build mapped onto it (docs/design/epic.md).
            if(sampler){const auto* m=sampler->base.map();note((std::string("GAME build ")+(m?m->name:"steam")+(m?" (mapped onto the pinned build, "+std::to_string(m->count)+" runs)":std::string(" (the pinned build)"))+"\n").c_str());}
            answerGuardStart();routeGuardStart();worldCargoStart();
            // The MULE manager's actor pool (mulepool.h): written now or never, before the game builds the manager.
            {const unsigned want=config.muleActorPool?config.muleActorPool:(config.puppetProbe||config.strandbox)?512u:256u;uint32_t wrote=256;
             const auto why=mod::mulepool::install(*sampler,want,wrote);
             note(why.empty()?("MULEPOOL actor pool "+std::to_string(wrote)+(wrote!=256?" (patched at start-up; the game's registry bounds it to "+std::to_string(mod::mulepool::Max)+")":" (the game's)")+"\n").c_str()
                             :("MULEPOOL actor pool left at 256: "+why+"\n").c_str());}
#ifdef _WIN32
            // skip_logos: patch the boot-splash update slot at the earliest safe point, before the game's frame loop. The
            // first game-thread tick runs after that frame's UI update, so installing there always missed the page-on
            // state 0 (the observed first receipt was state 1) and, when auto_load finished the splash in the same tick,
            // could miss every splash update. Only the pinned static vtable slot is written (one atomic 8-byte store,
            // no loader API); the splash page does not exist yet, so no game thread reads the slot.
            if(config.skipLogos&&config.gameThread){
                const auto why=mod::titleflow::installSkipLogos(*sampler);
                if(why.empty()){ssSplashTried=true;note("TITLE boot-logo skip installed\n");}
                else note(("TITLE boot-logo skip startup install deferred: "+why+"\n").c_str());
            }
#endif
            vehicleCommand=path.parent_path()/"puppet.vehicle";storyFolder=path.parent_path();storyCommand=path.parent_path()/"puppet.story";storyViewCommand=path.parent_path()/"puppet.storyview";
            vehicleMonitor=std::make_unique<mod::vehicle::Monitor>(*sampler);
            environmentCommand=path.parent_path()/"puppet.environment";
            environmentReader=std::make_unique<mod::environment::Reader>(*sampler);
            if(config.gameThread) {
#ifdef MOD_FAKE_NETWORK
                const auto sites=mod::dispatch::FixtureSites;
                fake->dispatchSites(sites);
#else
                const auto sites=mod::dispatch::PinnedSites;
#endif
                startPart("dispatch",[&]{mod::dispatch::validateSites(*sampler,sites);gameGate=mod::dispatch::Gate(sites.framePattern+16);dispatchVerified=true;});   // core: refuses the mod
            }
            if(config.puppetProbe) {
                puppetCommand=path.parent_path()/"puppet.spawn";
                // Each part of the game's calls below starts on its own (startPart): one this build does not have as pinned is
                // off with its features, the rest start (featureoff.h).
                mod::puppet::Api api;bool apiOn=true;
#ifdef MOD_FAKE_NETWORK
                apiOn=startPart("puppet",[]{});
                api.local=[this]{return anchorNow();};
                api.read=[this](uint64_t e){return mod::puppet::readEntityPose(*sampler,e);};
                api.canCreate=[](uint64_t){return true;};
                api.resource=[this](uint64_t){return fake->base+0x9000;};
                api.create=[this](uint64_t,const mod::puppet::Transform& t){fake->setEntityPose(0x8000,t.position.data(),t.rotation.data());return fake->base+0x8000;};
                api.place=[this](uint64_t,const mod::puppet::Transform& t){fake->setEntityPose(0x8000,t.position.data(),t.rotation.data());};
                api.remove=[this](uint64_t){fake->mutate([&]{fake->blocked=fake->base+0x80c8;});};
#else
                apiOn=startPart("puppet",[&]{api=mod::puppet::nativeApi(*sampler);});
#ifdef MOD_PUPPET_DOUBLE_RESOURCE
                if(apiOn)
                // Experiment builds only: create from the resident double's resource, which has no player controller.
                {auto getResource=api.resource;auto* sp=&*sampler;uint64_t camera=sampler->base+0x3d198e8,akukan=sampler->base+mod::game::DSPlayerAKukanEntity::Vtable;
                 api.resource=[getResource,sp,camera,akukan](uint64_t porter){auto d=mod::puppet::findDouble(*sp,porter,camera,akukan);return d?getResource(d):0;};
                 api.canCreate=[](uint64_t r){return r!=0;};}
#endif
#endif
                if(apiOn)puppet=std::make_unique<mod::puppet::Probe>(std::move(api),[this](const std::string& row){note(row.c_str());});
                twinCommand=path.parent_path()/"puppet.double";cargoCommand=path.parent_path()/"puppet.cargo";bodyCommand=path.parent_path()/"puppet.body";gearCommand=path.parent_path()/"puppet.gear";
                markerCommand=path.parent_path()/"puppet.marker";rideCommand=path.parent_path()/"puppet.ride";helpCommand=path.parent_path()/"puppet.help";rosterCommand=path.parent_path()/"puppet.roster";spectateCommand=path.parent_path()/"puppet.spectate";flycamCommand=path.parent_path()/"puppet.flycam";wildCommand=path.parent_path()/"puppet.wild";characterCommand=path.parent_path()/"puppet.character";mapCommand=path.parent_path()/"puppet.map";pinsCommand=path.parent_path()/"puppet.pins";chatCommand=path.parent_path()/"puppet.chat";
#ifdef MOD_FAKE_NETWORK
                // Fake tree: player entity 0x6000 -> CameraEntity 0xa000 -> parked double 0xa800.
                fake->mutate([&]{auto B=fake->base;fake->put<uint64_t>(0x6078,B+0xa000);
                    fake->put<uint64_t>(0xa000,B+0xff00);fake->put<uint64_t>(0xa070,B+0x6000);fake->put<uint64_t>(0xa078,B+0xa800);
                    fake->put<uint64_t>(0xa800,B+0xff10);fake->put<uint64_t>(0xa870,B+0xa000);fake->put<uint64_t>(0xa888,mod::puppet::FlagSleeping|0x551);
                    const double camOrigin[3]{0,0,1.6},origin[3]{};const float identity[9]{1,0,0,0,1,0,0,0,1};
                    memcpy(fake->data.data()+0xa0c8,camOrigin,24);memcpy(fake->data.data()+0xa0e0,identity,36);
                    memcpy(fake->data.data()+0xa8c8,origin,24);memcpy(fake->data.data()+0xa8e0,identity,36);});
                mod::puppet::DoubleApi twinApi;const bool twinOn=startPart("double",[]{});
                twinApi.local=[this]{return anchorNow();};
                twinApi.find=[this](uint64_t p){return mod::puppet::findDouble(*sampler,p,fake->base+0xff00,fake->base+0xff10);};
                twinApi.flags=[this](uint64_t e){return mod::puppet::readFlags(*sampler,e);};
                twinApi.read=[this](uint64_t e){return mod::puppet::readEntityPose(*sampler,e);};
                auto flag=[this](uint64_t bit,bool on){fake->mutate([&]{uint64_t f=0;memcpy(&f,fake->data.data()+0xa888,8);fake->put<uint64_t>(0xa888,on?f|bit:f&~bit);});};
                twinApi.sleep=[flag](uint64_t,bool b){flag(mod::puppet::FlagSleeping,b);};
                twinApi.visible=[flag](uint64_t,bool b){flag(mod::puppet::FlagVisible,b);};
                twinApi.place=[this](uint64_t,const mod::puppet::Transform& t){fake->setEntityPose(0xa800,t.position.data(),t.rotation.data());};
                twinApi.anchor=[this](uint64_t,const mod::puppet::Transform& t){fake->mutate([&]{memcpy(fake->data.data()+0xab58,&t,60);});};
                twinApi.animate=[](uint64_t,double,uint32_t){};
                twinApi.upgrade=[](uint64_t,uint64_t){return uint64_t(0);};twinApi.downgrade=[](uint64_t,uint64_t){};
                twinApi.effects=[](uint64_t,bool){};
#else
                mod::puppet::DoubleApi twinApi;const bool twinOn=startPart("double",[&]{twinApi=mod::puppet::nativeDoubleApi(*sampler);});
                twinApi.local=[this]{return anchorNow();};   // the porter resolved once a tick, as everywhere (localplayer.h)
#ifdef _WIN32
                {   // the creation-callback guard (guard_win.h), once the call site is known to be the one read
                    const uint8_t want[8]={0xff,0xd0,0xb0,0x01,0x48,0x83,0xc4,0x28};   // call rax; mov al,1; add rsp,0x28
                    uint8_t have[8]{};const auto where=mod::guard::places(sampler->base);   // this build's own places
                    if(where.image&&sampler->read(where.call-2,have,8)&&!std::memcmp(have,want,8)){{uint64_t size=0;for(auto& sec:sampler->sections)size=std::max(size,sampler->base.offset(sec.address+sec.size));if(size)mod::guard::imageSize.store(size);}
                        mod::guard::install(sampler->base);note((std::string("GUARD creation callback guard installed; queue walk ")+(mod::guard::walkOk.load()?"known":"not this code")+", culling job "+(mod::guard::cullOk.load()?"known":"not this code")+"\n").c_str());}
                    else note("GUARD not installed: the call site differs\n");
                }
#endif
                startPart("cargo_create",[&]{cargoCreate=mod::puppet::nativeCargoCreate(*sampler);});startPart("cargo_give",[&]{cargoGive=mod::puppet::nativeCargoGive(*sampler);});
                if(cargoCreate&&cargoGive)try{mod::cargo::setKnownItem(mod::puppet::nativeKnownItem(*sampler));
                    // Never queue an id no item has: its spawn never resolves and a private room's setup waits for it (cargo.h).
                    auto refuse=[this](uint32_t id,const char* what){health.fail("case_ledger","a friend's case could not be made here: the game has no item with its id",mod::nowMs());
                        if(cargoIdRefusals.tell(id))note(("CARGO refused to "+std::string(what)+" id "+std::to_string(id)+
                        ": no item has it, the game would never finish making it ("+std::to_string(cargoIdRefusals.count[id])+" times)\n").c_str());};
                    cargoCreate=[make=cargoCreate,refuse](uint32_t id,const mod::puppet::Transform& t){if(!mod::cargo::knownItem(id)){refuse(id,"make");return;}make(id,t);};
                    cargoGive=[give=cargoGive,refuse](uint32_t id){if(!mod::cargo::knownItem(id)){refuse(id,"give");return;}give(id);};}
                catch(const std::exception& e){note((std::string("CARGO id check unavailable: ")+e.what()+"\n").c_str());}
                startPart("cargo_delete",[&]{cargoDelete=mod::puppet::nativeCargoDelete(*sampler);});try{cargoPlace=mod::puppet::nativeCargoPlace(*sampler);}catch(const std::exception& e){note((std::string("CARGO place unavailable: ")+e.what()+"\n").c_str());}startPart("construct",[&]{construct=mod::puppet::nativeConstruct(*sampler);});try{constructRequest=mod::puppet::nativeConstructRequest(*sampler);}catch(const std::exception& e){note((std::string("CONSTRUCT request unavailable: ")+e.what()+"\n").c_str());}startPart("part_toggle",[&]{partToggle=mod::puppet::nativePartToggle(*sampler);});startPart("unconstruct",[&]{unconstruct=mod::puppet::nativeRemoveConstructions(*sampler);});
                startPart("game_event",[&]{gameEvent=mod::puppet::nativeGameEvent(*sampler);});
                if(config.autoContinue&&startPart("continue",[&]{continueLastSave=mod::puppet::nativeContinueLastSave(*sampler);}))autoContinue=mod::AutoContinue(true);
                startPart("body",[&]{body=std::make_unique<mod::body::Probe>(mod::body::nativeApi(*sampler),sampler->base+mod::game::DSPlayerAKukanEntity::Vtable,[this](const std::string& row){note(row.c_str());});});
#endif
#ifdef MOD_FAKE_NETWORK
                gameEvent=[this]{return fakeEvent.load();};
                // The other players' bodies in the fake world (others.h): up to eight entities of the double's class in
                // 0xd000..0xefff, each made visible and awake as the game makes one, driven through the same calls.
                bodyParts=[this,twinApi]{
                    constexpr size_t First=0xd000,Each=0x400,Count=8;
                    mod::others::BodyParts p;auto at=[this](uint64_t e){return size_t(e-fake->base);};
                    auto flag=[this,at](uint64_t e,uint64_t bit,bool on){fake->mutate([&]{uint64_t f=0;memcpy(&f,fake->data.data()+at(e)+mod::game::Entity::Flags,8);fake->put<uint64_t>(at(e)+mod::game::Entity::Flags,on?f|bit:f&~bit);});};
                    p.own.resource=[this](uint64_t porter){return mod::puppet::findDouble(*sampler,porter,fake->base+0xff00,fake->base+0xff10)?fake->base+0x9000:0;};
                    p.own.create=[this](uint64_t,const mod::puppet::Transform& t)->uint64_t{
                        size_t slot=0;bool found=false;
                        fake->mutate([&]{for(size_t i=0;i<Count&&!found;++i){uint64_t v=0;memcpy(&v,fake->data.data()+First+i*Each,8);if(!v){slot=First+i*Each;found=true;}}
                            if(found){fake->put<uint64_t>(slot,fake->base+0xff10);fake->put<uint64_t>(slot+mod::game::Entity::Flags,mod::puppet::FlagVisible|0x453);}});
                        if(!found)return 0;
                        fake->setEntityPose(slot,t.position.data(),t.rotation.data());return fake->base+slot;};
                    p.own.alive=[this](uint64_t b){uint64_t v=0;return sampler->read(b,&v,8)&&v==fake->base+0xff10;};
                    p.own.park=[flag](uint64_t b){flag(b,mod::puppet::FlagVisible,false);flag(b,mod::puppet::FlagSleeping,true);};
                    p.own.dress=[](uint64_t){return true;};
                    p.own.remove=[this,at](uint64_t b){
                        // A body removed while gear copies still hang on it (others.h, undress: they come off first).
                        for(auto& [id,x]:fakePieces)if(x.parent==b)++fakeOrphaned;
                        fake->mutate([&]{fake->put<uint64_t>(at(b),0);});};
                    p.drive=twinApi;
                    p.drive.sleep=[flag](uint64_t e,bool b){flag(e,mod::puppet::FlagSleeping,b);};
                    p.drive.visible=[flag](uint64_t e,bool b){flag(e,mod::puppet::FlagVisible,b);};
                    p.drive.place=[this,at](uint64_t e,const mod::puppet::Transform& t){fake->setEntityPose(at(e),t.position.data(),t.rotation.data());};
                    p.drive.anchor=[this,at](uint64_t e,const mod::puppet::Transform& t){fake->mutate([&]{memcpy(fake->data.data()+at(e)+0x358,&t,60);});
                        if(!fakePhotoMode.load())fake->setEntityPose(at(e),t.position.data(),t.rotation.data());};
                    p.drive.animate=[this](uint64_t e,double,uint32_t actions){fakeOtherActions[e]=actions;};
                    return p;};
                if(!(apiOn&&twinOn))otherBodies=std::make_unique<mod::others::Bodies>(mod::others::Bodies::Make{});   // as in the game: no maker without both parts
                else otherBodies=std::make_unique<mod::others::Bodies>([this](uint64_t){
                    return std::make_unique<mod::others::Body>(bodyParts(),[this](const std::string& row){note(("OTHERS "+row).c_str());});});
                // The fake engine's side of gear.h: a piece is a row in a table, with its parent, helper and visibility.
                {mod::gear::Api api;
                 api.resource=[](uint64_t e){return e;};
                 api.create=[this](uint64_t,const mod::puppet::Transform&)->uint64_t{fakePieces[fakePieceNext+=0x40]={};return fakePieceNext;};
                 api.attach=[this](uint64_t e,uint64_t parent,const std::string& helper){auto& x=fakePieces.at(e);x.parent=parent;x.helper=helper;};
                 api.visible=[this](uint64_t e,bool on){auto it=fakePieces.find(e);if(it!=fakePieces.end())it->second.visible=on;};
                 api.remove=[this](uint64_t e){fakePieces.erase(e);};
                 api.alive=[this](uint64_t e){return fakePieces.count(e)!=0;};
                 startPart("gear",[&]{makeGears(std::move(api));});}
#endif
#if defined(MOD_PUPPET_DOUBLE_RESOURCE) && !defined(MOD_FAKE_NETWORK)
                // Experiment builds only: once the probe has created our own body, the double backend drives it
                // instead of the game's resident double.
                {auto origFind=twinApi.find;twinApi.find=[this,origFind](uint64_t player){return ownedBody?ownedBody:origFind(player);};
                 parkSleep=twinApi.sleep;parkVisible=twinApi.visible;}
#endif
                if(config.bodyRepGuard)twinApi.guard=[](uint64_t e){mod::repguard::borrowed(e);};   // it must not show this porter's cargo while borrowed
                if(twinOn){twin=std::make_unique<mod::puppet::Double>(std::move(twinApi),[this](const std::string& row){note(row.c_str());});
                    twin->walk(true);}   // borrow the porter's animation network (game_offsets.md)
#ifndef MOD_FAKE_NETWORK
                {
                    auto* sp=&*sampler;uint64_t camera=sampler->base+0x3d198e8,akukan=sampler->base+mod::game::DSPlayerAKukanEntity::Vtable;
                    try{mod::puppet::nativeBootsApi(*sampler);}catch(const std::exception& e){note((std::string("BODY boots unavailable: ")+e.what()+"\n").c_str());}
                    // Another player's Sam, made from the resident double's resource and driven by a backend of its own (others.h).
                    bodyParts=[this,sp,camera,akukan]{
                        mod::others::BodyParts p;auto made=mod::puppet::nativeApi(*sp);p.drive=mod::puppet::nativeDoubleApi(*sp,true);
                        auto resourceOf=made.resource;
                        p.own.resource=[resourceOf,sp,camera,akukan](uint64_t porter){auto d=mod::puppet::findDouble(*sp,porter,camera,akukan);return d?resourceOf(d):0;};
                        p.own.create=[this,f=made.create](uint64_t r,const mod::puppet::Transform& t){return bodyCall(*this,"body create",true,[&]{return f(r,t);});};
                        p.own.remove=made.remove;
                        if(p.drive.upgrade)p.drive.upgrade=[this,f=p.drive.upgrade](uint64_t d,uint64_t from){return bodyCall(*this,"body network",true,[&]{return f(d,from);});};
                        p.own.alive=[sp,akukan](uint64_t b){uint64_t v=0;return sp->read(b,&v,8)&&v==akukan;};
                        auto hide=p.drive.visible;auto rest=p.drive.sleep;p.own.park=[hide,rest](uint64_t b){hide(b,false);rest(b,true);};
                        p.own.dress=[this,f=mod::puppet::nativeDress(*sp,[this]{return dressMask;},[this](const std::string& row){note(row.c_str());})](uint64_t b){
                            return bodyCall(*this,"body dress",true,[&]{return f(b);});};
                        p.own.ready=[sp](uint64_t porter){return mod::puppet::wornParts(*sp,porter,sp->base+0x3cf2b18)>1;};
                        p.own.variant=[sp](uint64_t porter){return mod::puppet::readBodyVariant(*sp,porter);};
                        p.own.dressable=[sp,camera,akukan](uint64_t porter){const uint64_t parts=sp->base+0x3cf2b18;if(mod::puppet::wornParts(*sp,porter,parts)>1)return true;
                            auto d=mod::puppet::findDouble(*sp,porter,camera,akukan);return d&&mod::puppet::wornParts(*sp,d,parts)>1;};
                        try{auto ba=mod::puppet::nativeBootsApi(*sp);ba.source=[sp](uint64_t porter){return mod::gear::bootsEntity(*sp,porter);};
                            auto boots=std::make_shared<mod::puppet::Boots>(std::move(ba),[this](const std::string& row){note(row.c_str());});
                            p.own.boots=[this,boots](uint64_t body,uint64_t porter){return bodyCall(*this,"body boots",false,[&]{return boots->tick(body,porter);});};p.own.dropBoots=[boots](uint64_t){boots->drop();};}
                        catch(const std::exception&){}   // said once above
                        // Its inventory component kept quiet (quietBodyInventory).
                        struct Kept{uint64_t quietBody=0,quietComponent=0;};auto kept=std::make_shared<Kept>();
                        p.settle=[this,kept](uint64_t body,uint64_t,uint64_t now){
                            quietInventoryOf(body,now,kept->quietBody,kept->quietComponent);};
                        return p;};
                    // Other players' bodies need the actor calls and the double's: without either, none is made (Bodies with no maker).
                    auto bodiesNamed=[this,made=apiOn&&twinOn](const char* label){if(!made)return std::make_unique<mod::others::Bodies>(mod::others::Bodies::Make{});
                        return std::make_unique<mod::others::Bodies>([this,label](uint64_t){
                        return std::make_unique<mod::others::Body>(bodyParts(),[this,label](const std::string& row){note((std::string(label)+row).c_str());});});};
                    crowdBodies=bodiesNamed("CROWD ");otherBodies=bodiesNamed("OTHERS ");
                    startPart("gear",[&]{makeGears(mod::gear::nativeApi(*sampler,[this](const std::string& row){note(row.c_str());}));});
                }
#endif
            }
            presence=std::make_unique<mod::PresenceLog>([this](const std::string& line){return writePresence(line);},uint64_t(config.presenceLogMaxMiB)*1024*1024,[this](const char* s){note(s);});
            auto* raw=sampler.get();
            auto g=std::make_unique<mod::GameProvider>([this,raw]{return mod::PoseReader(*raw).read(localNow());},mod::nowUs,presence.get());
            // What the porter rides travels in every presence packet (read-only; vehicle.h). Kind changes are logged.
            {auto rides=std::make_shared<mod::vehicle::Reader>(*raw);auto lastKind=std::make_shared<int>(-1);
             auto steerVar=std::make_shared<mod::puppet::FloatVariable>();
             g->ride([this,rides,lastKind,steerVar,raw](const mod::Pose& p){
#ifdef MOD_FAKE_NETWORK
                if(fakeRideKind){localVehicle={true,fakeRideKind,p.position,p.rotation,mod::nowMs(),FakeOwnVehicle};return mod::rideFrom(fakeRideKind,p.position,p.rotation,p.position);}   // mod_test_set_ride_kind
#endif
                auto o=rides->read(mod::nowUs(),localNow());mod::Ride r;
#ifdef MOD_FAKE_NETWORK
                if(fakeRide.kind){   // the fake porter rides (mod_test_set_ride_offset): his vehicle beside him, facing north
                    const std::array<double,3> at{p.position[0]+fakeRide.offset[0],p.position[1]+fakeRide.offset[1],p.position[2]+fakeRide.offset[2]};
                    r=mod::rideFrom(fakeRide.kind,at,{1,0,0,0,1,0,0,0,1},p.position);localVehicle={true,fakeRide.kind,at,{1,0,0,0,1,0,0,0,1},mod::nowMs(),0};return r;}
#endif
                if(o.available&&o.riding){
                    uint8_t kind=o.kind==mod::vehicle::Kind::Motorbike?ds::Motorbike:o.kind==mod::vehicle::Kind::Truck?ds::Truck:o.kind==mod::vehicle::Kind::Car?ds::Car:0;
                    r=mod::rideFrom(kind,o.position,o.rotation,p.position);
                    // The rider's steering: the porter's own Turn_Heading control (read-only).
                    if(auto t=mod::puppet::readFloatVariable(*raw,o.porter,raw->base+0x3d09910,"Turn_Heading",*steerVar))r.steer=std::clamp(double(*t),-ds::SteerMax,ds::SteerMax);
                    if(o.variant<=ds::VehicleVariantMax){r.variant=uint8_t(o.variant);r.look=o.appearance;}
                }
                if(o.available)localVehicle={o.riding,r.kind,o.position,o.rotation,mod::nowMs(),o.riding?o.vehicle:0};   // an unavailable read keeps the last one
                if(o.available&&int(r.kind)!=*lastKind){*lastKind=r.kind;
                    std::ostringstream m;m<<"RIDE local kind="<<int(r.kind)<<" vehicle=0x"<<std::hex<<o.vehicle<<"\n";note(m.str().c_str());}
                return r;});}
            game=g.get();provider=std::move(g);
        } else provider=std::make_unique<mod::SyntheticProvider>(config.slot);
        padCommand=path.parent_path()/"pad.script";uiCommand=path.parent_path()/"puppet.ui";padShared.enabled=config.virtualPad;
        if(config.puppetProbe)handinCommand=path.parent_path()/"puppet.handin";
        if(sampler)animatorVtable=sampler->base+0x3d09910;   // MorphemeAnimationManager (pinned build)
#ifndef MOD_FAKE_NETWORK
        if(sampler){
            cargoManagerSlot=sampler->base+mod::game::DSBaggage2Manager::Slot;cargoManagerVtable=sampler->base+mod::game::DSBaggage2Manager::Vtable;   // DSBaggage2Manager global, vtable
#ifndef MOD_MUTANT_VITALS_DEBUG_ONLY
            porterVitals=[this](uint64_t entity){return mod::vitals::read(*sampler,entity);};
#endif
        }
        if(sampler&&(config.testMode.on||config.debugMenu||config.hostile)){   // test mode (tickTestMode), hostile mode's stamina: the game's calls and memory
            testCreate=cargoCreate;
            testRecords=[this](unsigned limit){uint64_t manager=0;if(!cargoManagerSlot||!sampler->read(cargoManagerSlot,&manager,8))return std::vector<mod::cargo::Record>{};
                return mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,limit);};
            testBlock=[this](uint64_t entity){return mod::testmode::statusComponent(*sampler,sampler->base,entity);};
#ifdef MOD_MUTANT_VITALS_DEBUG_ONLY
            porterVitals=[this](uint64_t entity){return mod::vitals::read(*sampler,entity);};
#endif
            testWritable=mod::mulegoal::nativeWritable();testPoke=mod::mulegoal::nativePoke();}
#else
#ifndef MOD_MUTANT_VITALS_DEBUG_ONLY
        if(sampler)porterVitals=[this](uint64_t){return fakeVitals;};
#endif
        if(sampler&&(config.testMode.on||config.debugMenu||config.hostile)){   // the fake world: crates recorded, the status block at 0xf800, the state the test sets
            testCreate=[this](uint32_t hash,const mod::puppet::Transform& t){fakeDrops.push_back({hash,t.position});};
            testRecords=[this](unsigned){std::vector<mod::cargo::Record> out;uint32_t i=0;
                for(auto& d:fakeDrops){mod::cargo::Record r;r.hash=d.hash;r.position=d.at;r.state=uint32_t(mod::cargo::InWorld)<<8|mod::cargo::SharedKind;r.index=i++;out.push_back(r);}
                return out;};
            testBlock=[this](uint64_t entity){return entity?fake->base+0xf800:0;};
#ifdef MOD_MUTANT_VITALS_DEBUG_ONLY
            porterVitals=[this](uint64_t){return fakeVitals;};
#endif
            testWritable=[this](uint64_t at,size_t n){return (at>=fake->base+0xf800&&at+n<=fake->base+0xfa00)||(at>=fake->base+0xe810&&at+n<=fake->base+0xe818);};
            testPoke=[this](uint64_t at,const void* from,size_t n){fake->mutate([&]{std::memcpy(fake->data.data()+(at-fake->base),from,n);});};}
#endif
        cache.sampledAt=mod::nowMs();
        if(!config.gameThread){cache.available=provider->readLocal(cache.local);cache.gated=provider->isInCutsceneOrLoading();provider->applyRemote({});}
        if(game){poseAvailable=cache.available;poseReason=game->reason();}
        if(!cache.available && !game) throw std::runtime_error("provider unavailable: synthetic provider failed; mod startup refused");
#ifndef MOD_FAKE_NETWORK
#ifdef _WIN32
        WSADATA data;if(WSAStartup(MAKEWORD(2,2),&data)) throw std::runtime_error("WSAStartup failed");wsa=true;
#endif
        // No direct socket: other players come through the relay's own socket (relayStart).
#endif
        relayStart();
        strandStart();
        lostStart();
        startedAt=mod::nowMs();
        auto prev=mod::nowUs();for(unsigned i=0;i<4096;++i) {auto t=mod::nowUs();if(t>prev && (!observedClockStep || t-prev<observedClockStep))observedClockStep=t-prev;prev=t;}
        note(config.gameThread?"network ready; awaiting validated game-thread callback\n":game?"network ready; game provider (read-only pose, guarded copies, no writes, no actor); no game hook installed\n":"network ready; synthetic provider; no game hook installed\n");running=true;worker=std::thread([this]{loop();});
        if(config.selfTick)ticker=std::thread([this]{tickLoop();});
    }
    void Runtime::openPresenceLog(const std::filesystem::path& path) {
#ifdef _WIN32
        auto filename=path.parent_path()/("presence-"+mod::runStamp()+".jsonl");safePath(filename);
        presenceLog=CreateFileW(filename.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(presenceLog==INVALID_HANDLE_VALUE) throw std::runtime_error("cannot exclusively create presence log");
#else
        auto filename=path.parent_path()/("presence-"+mod::runStamp()+".jsonl");safePath(filename);
        presenceLog=open(filename.c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);if(presenceLog==-1)throw std::runtime_error("cannot create presence log");
#endif
    }
    bool Runtime::writePresence(const std::string& line) {
        if(line.find("\"animation\"")==std::string::npos)diagnostic.Flight("PRESENCE "+line);
#ifdef _WIN32
        DWORD n=0;return WriteFile(presenceLog,line.data(),DWORD(line.size()),&n,nullptr)&&n==line.size();   // no disk flush per line (modlog.h says why)
#else
        return write(presenceLog,line.data(),line.size())==static_cast<ssize_t>(line.size());
#endif
    }
    std::unique_ptr<mod::discovery::Sampler> Runtime::openSampler() {
#ifdef MOD_FAKE_NETWORK
        // Test build: fake process memory in the live layout. It starts in the main menu (manager null).
        fake=std::make_unique<fakemem::Fake>();fake->select(2);fake->menu();
        auto* memory=fake.get();
        auto s=std::make_unique<mod::discovery::Sampler>([memory](uint64_t a,void* p,size_t n){return memory->readLocked(a,p,n);},fake->base);
        s->scan(mod::discovery::PinnedHash,config.discoveryOptions.sha256);return s;
#else
        return mod::discovery::openHostSampler(config.discoveryOptions.sha256);
#endif
    }
    void Runtime::tickBody() {
        if(commandWaiting(bodyCommand)) {
            auto command=takeCommand(bodyCommand,"body");auto stamp=" "+mod::runStamp()+"\n";
            if(command=="remove"+stamp)body->remove();
            else note("BODY ignored command for another process\n");
        }
        body->tick();
    }
    void Runtime::tickGear(const mod::puppet::Anchor& anchor,uint64_t now) {
        if(!gears)return;
        gears->restoreBackpack(anchor.entity);
        if(commandWaiting(gearCommand)) {
            auto command=takeCommand(gearCommand,"gear");auto stamp=" "+mod::runStamp()+"\n";
            // Lab: "weapon hand|holster|HLP_... <stamp>" moves the weapon other players' bodies hold (only with others_weapon).
            if(command.rfind("weapon ",0)==0&&command.size()>7+stamp.size()&&command.compare(command.size()-stamp.size(),stamp.size(),stamp)==0){
                auto at=command.substr(7,command.size()-7-stamp.size());if(at=="hand")at="HLP_R_Hand";
                bool helper=at.size()>4&&at.size()<=mod::gear::MaxHelper&&at.compare(0,4,"HLP_")==0&&at.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")==std::string::npos;
                if(config.othersWeapon.empty())note("GEAR weapon refused: others_weapon is off\n");
                else if(at!=mod::gear::WeaponHolster&&!helper)note("GEAR weapon refused: hand, holster or HLP_...\n");
                else{gears->weaponAt(at);note(("GEAR weapon at "+at+"\n").c_str());}}
            else note("GEAR ignored command for another process\n");
        }
        // forOthers: the other players' bodies (others_gear).
        bool forOthers=config.othersGear&&others&&otherBodies;
        // The self body wears the player's own gear while it stands in for Sam (self view, character_gear): also when no other player's gear is wanted.
        const bool forSelf=charGearSelfOn(*this);
        if(!anchor.entity)return;
#ifndef MOD_MUTANT_PHOTO_HIDES
        if(photoGuard.paused())return;
#endif
        if(!forOthers&&!forSelf){if(gears->size())gears->tick(anchor.entity,{});return;}   // whatever is left comes off
        // What this porter shows (read once a second) goes to the other players, each session with a sender of its own;
        // the read also finds his backpack (tickCarry measures the cases from it). Nothing is read until a load (a game
        // event) has been over for SettleMs: right after one the porter shows gear and parts he hides seconds later (live:
        // 7 pieces sent, then 2).
        const uint64_t SettleMs=gearSettle();
        bool settled=!inEvent&&now-eventOverAt>=SettleMs&&anchor.pose.available;
        if(settled&&now-wornReadAt>=mod::activeTimers().wornReadMs){wornReadAt=now;stages.enter("gear worn",mod::nowUs());
            auto nodes=gearNodes(anchor.entity);
            ownBackpack=0;for(auto& n:nodes)if(n.parent<0&&n.vtable==sampler->base+mod::gear::BackpackVtable){ownBackpack=n.entity;break;}
            if(forOthers){
            auto mine=mod::gear::worn(nodes,sampler->base);
            if(config.othersLooks){
                auto readLooks=mod::looks::read(*sampler,anchor.entity);
                // Said once per loss: a porter whose outfit cannot be read sends no looks (with or without gear).
                if(!readLooks&&!looksUnreadNoted){looksUnreadNoted=true;note("LOOKS this porter's outfit cannot be read (porter, inventory or streaming control do not check out); no looks are sent\n");}
                if(readLooks){looksUnreadNoted=false;charLooksStamp(*readLooks,anchor.entity);}   // his skeleton and hood (charlooks.h)
                others->outfits(readLooks,now);   // goes out with the set below, also when that set is empty
            }
            if(config.othersGearLooks){
                // How each of this porter's pieces looks and his BB, in the order of the set below; goes out with it.
                auto gl=mod::gearlook::read(*sampler,mod::gear::wornSources(nodes,sampler->base),anchor.entity);
                if(ownBackpack)gl.pack=mod::packlook::read(*sampler,ownBackpack);   // the pack under its load
                others->gearLooks(gl,now);
            }
            heldWorn=mine;
            if(auto sent=others->wears(mine,now))note(("GEAR "+std::to_string(sent)+" events of this porter's "+std::to_string(mine.size())+" pieces -> other players\n").c_str());}}
        stages.enter("gear mirror",mod::nowUs());
        std::vector<mod::gear::Wearer> wearers;
        // Every other player whose body exists (key: the player's id): what that player sent, nothing until then.
        // Nobody wears anything while the bodies are away for an event: a mirror made again here kept its body wanted,
        // and with others_gear (the launcher's group play) no body ever left (2026-11-30).
#ifndef MOD_MUTANT_OTHERS_EVENT_GEAR
        if(!othersAway)
#endif
        if(forOthers)for(auto& w:mod::others::wearers(othersShown,*otherBodies,[this](uint64_t id){return charWears(id);}))wearers.push_back(std::move(w));
        if(othersAway&&forOthers)for(auto key:gears->keys())if(key!=mod::chargear::SelfGearKey&&charGearStays(key)){mod::gear::Wearer w;w.key=key;w.body=charWears(key);wearers.push_back(std::move(w));}
#ifndef MOD_MUTANT_PHOTO_HIDES
        if(photoGuard.inGrace(now))for(auto key:gears->keys())if(key&&photoGuard.holding(key,now)){
            bool listed=std::any_of(wearers.begin(),wearers.end(),[key](const mod::gear::Wearer& w){return w.key==key;});
            if(!listed)if(uint64_t e=otherBodies->entity(key)){mod::gear::Wearer w;w.key=key;w.body=e;wearers.push_back(std::move(w));}}
#endif
        gearPorter=anchor.entity;
        // A player drawn as a character wears the copies on that body (stage 7, runtime_chargear.h).
        charGearWearers(*this,wearers);
        gears->calm(calmEvent.calm());gears->hold(!settled);   // no copy is made from the porter's gear while an event is on or just over
        gears->tick(anchor.entity,wearers);
        charGearCheck(*this,now);
        if(!forOthers)return;
        tickLooks(anchor.entity,othersAway,now);
        tickGearLooks(anchor.entity,othersAway,now);
    }
    // The looks other players sent, on their bodies (config others_looks; looks.h): the suit colour, the exos variation, the
    // cap and the glasses, one step per body every 250 ms. Not while the bodies are away for an event.
    void Runtime::tickLooks(uint64_t porter,bool away,uint64_t now) {
        if(!config.othersLooks||!otherBodies){if(looksDress&&looksDress->size()&&looksApi)looksDress->tick({},*looksApi,now,{});return;}
        if(!looksDress)looksDress=std::make_unique<mod::looks::Dressers>();
#ifndef MOD_FAKE_NETWORK
        if(!looksApi&&!looksFailed){
            try{looksApi=std::make_unique<mod::looks::Api>(mod::looks::nativeApi(*sampler,[this]{return gearPorter;}));note("LOOKS native calls checked\n");}
            catch(const std::exception& e){looksFailed=true;note((std::string("LOOKS unavailable: ")+e.what()+"\n").c_str());}
        }
#endif
        if(!looksApi||!porter)return;
        std::vector<mod::looks::Dressers::Wearer> wearers;
        if(!away)for(auto& v:othersShown){
            mod::looks::Dressers::Wearer w;w.key=v.id;w.body=otherBodies->entity(v.id);w.looks=v.outfit;
            auto body=w.body;w.heads=[this,body]{return mod::looks::headsOf(*sampler,body);};
            wearers.push_back(std::move(w));}
        looksDress->tick(wearers,*looksApi,now,[this](const std::string& row){note(row.c_str());});
        tickCharLooksDress(away,now);   // the character bodies and their carriers (charlooks.h)
    }
    // What this porter holds goes out when it has held still (about four reads a second); what the other players hold is
    // hung on their bodies' hands. Nothing is read or drawn while a game event is on or just over (gear's rule), and the
    // props go when the setting goes (config others_held).
    void Runtime::tickHeld(uint64_t now) {
        if(!config.othersHeld||!config.othersGear||!others||!otherBodies){
            if(heldHangers&&heldHangers->size())heldHangers->clear();
            heldNoted.clear();return;}
        auto anchor=anchorNow();
        if(!anchor.entity||photoGuard.paused())return;
        const bool settled=!inEvent&&now-eventOverAt>=gearSettle()&&anchor.pose.available;
        // The send side: this porter's hands, read cheaply (one list, the weapons' own blocks only).
        if(settled&&others&&now-heldReadAt>=200){heldReadAt=now;
            std::optional<mod::held::Held> read;
#ifdef MOD_FAKE_NETWORK
            {const uint32_t w=fakeHands.load();mod::held::Held h{};h[mod::held::Right]={uint8_t(w),uint8_t(w>>8)};h[mod::held::Left]={uint8_t(w>>16),uint8_t(w>>24)};read=h;}
#else
            if(auto nodes=mod::held::weapons(*sampler,anchor.entity))read=mod::held::read(*nodes,sampler->base,[this](uint64_t e){return mod::held::resourcePath(*sampler,e);});
#endif
            if(read&&(!heldMine||*heldMine!=*read)){heldMine=read;note(("HELD this porter holds right "+mod::held::describe((*read)[mod::held::Right])+" left "+mod::held::describe((*read)[mod::held::Left])+"\n").c_str());}
            if(others->helds(read,now)&&heldWorn)others->wears(heldWorn,now);   // a change goes out at once, not with the next resend
        }
        // The receive side.
        std::vector<mod::held::Wearer> wearers;
        if(!othersAway)for(auto& v:othersShown){mod::held::Wearer w;w.key=v.id;w.body=otherBodies->entity(v.id);w.held=v.held;wearers.push_back(std::move(w));}
        if(!config.othersHeldApply){
            // Off until proven live: what would be drawn is logged when it changes, nothing is made.
            for(auto it=heldNoted.begin();it!=heldNoted.end();){bool here=false;for(auto& w:wearers)here=here||w.key==it->first;if(here)++it;else it=heldNoted.erase(it);}
            for(auto& w:wearers){
                if(!w.body||!w.held)continue;auto found=heldNoted.find(w.key);
                if(found!=heldNoted.end()&&found->second==*w.held)continue;
                heldNoted[w.key]=*w.held;
                note(("HELD player "+std::to_string(w.key)+" holds right "+mod::held::describe((*w.held)[mod::held::Right])+" left "+mod::held::describe((*w.held)[mod::held::Left])+" (would draw; others_held_apply is off)\n").c_str());}
            return;}
        if(!heldHangers&&!heldFailed){
            mod::held::Api api;
#ifdef MOD_FAKE_NETWORK
            {static std::map<uint64_t,bool> alive;
             api.begin=[this](const mod::held::Prop&,const mod::puppet::Transform&)->uint64_t{++fakeHandBegun;return 0x50000000+fakeHandBegun.load()*0x10;};
             api.poll=[](uint64_t t,uint64_t& e)->mod::held::Poll{e=t+8;return mod::held::Poll::Ready;};
             api.attach=[this](uint64_t,uint64_t,const std::string&){++fakeHandProps;return true;};
             api.visible=[](uint64_t,bool){};
             api.end=[this](uint64_t,uint64_t e){if(e&&fakeHandProps>0)--fakeHandProps;};
             api.alive=[](uint64_t){return true;};}
#else
            try{api=mod::held::nativeApi(*sampler,[this]{return gearPorter;},[this](const std::string& row){note(row.c_str());});note("HELD native calls checked\n");}
            catch(const std::exception& e){heldFailed=true;note((std::string("HELD unavailable: ")+e.what()+"\n").c_str());return;}
#endif
            heldHangers=std::make_unique<mod::held::Hangers>(std::move(api),[this](uint64_t body){return gearSite(body);},true,[this](const std::string& row){note(row.c_str());});
        }
        if(heldHangers)heldHangers->tick(anchor.entity,wearers,now);
    }

    // The gear looks other players sent, on the copies of their gear (config others_gearlooks; gearlook.h): variations and
    // shader variables of each piece, and the pod's light from the BB's stress, one change per body every 250 ms. A body's pieces
    // are found through the set that came with the looks: the piece of this porter that set names is what the copy was made from.
    void Runtime::tickGearLooks(uint64_t porter,bool away,uint64_t now) {
        if(!config.othersGearLooks||!gears||!otherBodies||!porter){
            if(glDress&&glDress->size()&&glApi)glDress->tick({},*glApi,now,{});
            glNoted.clear();return;}
        if(now-glAt<mod::gearlook::Dress::StepMs)return;
        glAt=now;
        std::vector<mod::gearlook::Idle::Shown> shown;
        if(!away)for(auto& v:othersShown)if(v.gearLooks&&v.worn&&!v.gearLooks->empty())shown.push_back({v.id,*v.gearLooks,gears->copies(v.id)});
        if(glIdle.skip(porter,std::move(shown),glDress&&glDress->settled(now),now))return;
        std::vector<mod::gearlook::Dressers::Wearer> wearers;std::vector<mod::gear::Node> nodes;bool haveNodes=false;
        if(!away)for(auto& v:othersShown){
            if(!v.gearLooks||!v.worn||v.gearLooks->empty())continue;
            if(!haveNodes){nodes=gearNodes(porter);haveNodes=true;}
            const auto copies=gears->copies(v.id);
            mod::gearlook::Dressers::Wearer w;w.key=v.id;w.looks=v.gearLooks;
            auto copyOf=[&](uint64_t source){for(auto& c:copies)if(c.first==source)return c.second;return uint64_t(0);};
            for(auto& p:v.gearLooks->pieces){
                if(p.index>=v.worn->size())continue;
                uint64_t source=mod::gear::sourceFor(nodes,sampler->base,(*v.worn)[p.index]),copy=copyOf(source);
                if(source&&copy)w.targets.push_back({p.index,copy,source,mod::gearlook::isPodEntity(*sampler,copy)});
            }
            // The pod's copy takes the BB's light, whether or not the sender said anything else about the pod.
            if(v.gearLooks->bb)for(auto& c:copies){
                if(!mod::gearlook::isPodEntity(*sampler,c.second))continue;
                bool listed=false;for(auto& t:w.targets)listed=listed||t.copy==c.second;
                if(!listed)w.targets.push_back({0xfe,c.second,c.first,true});
                break;}
            if(!w.targets.empty())wearers.push_back(std::move(w));
        }
        if(!config.othersGearLooksApply){
            // Off until proven live: what would be done is logged when it changes, nothing is written.
            for(auto it=glNoted.begin();it!=glNoted.end();){bool here=false;for(auto& w:wearers)here=here||w.key==it->first;if(here)++it;else it=glNoted.erase(it);}
            for(auto& w:wearers){
                auto found=glNoted.find(w.key);
                if(found!=glNoted.end()&&found->second==*w.looks)continue;
                glNoted[w.key]=*w.looks;
                size_t variations=0,vars=0;for(auto& p:w.looks->pieces){variations+=p.variations.size();vars+=p.vars.size();}
                note(("GEARLOOK player "+std::to_string(w.key)+" shows "+std::to_string(variations)+" variations and "+std::to_string(vars)+" variables on "+std::to_string(w.looks->pieces.size())+" pieces"
                    +(w.looks->bb?std::string(", BB ")+(w.looks->bb->pct==mod::gearlook::PctUnknown?std::string("?"):std::to_string(w.looks->bb->pct))+" percent":std::string())+" ("+std::to_string(w.targets.size())+" copies found; would apply; others_gearlooks_apply is off)\n").c_str());}
            return;}
        if(!glDress)glDress=std::make_unique<mod::gearlook::Dressers>();
#ifndef MOD_FAKE_NETWORK
        if(!glApi&&!glFailed){
            try{glApi=std::make_unique<mod::gearlook::Api>(mod::gearlook::nativeApi(*sampler,[this](const mod::gearlook::Target& t){return std::vector<uint64_t>{t.copy,t.source,gearPorter};}));note("GEARLOOK native calls checked\n");}
            catch(const std::exception& e){glFailed=true;note((std::string("GEARLOOK unavailable: ")+e.what()+"\n").c_str());}
        }
#endif
        if(!glApi)return;
        glDress->tick(wearers,*glApi,now,[this](const std::string& row){note(row.c_str());});
    }
    void Runtime::tickBodies(uint64_t now) {
        // The other players' bodies, and what is drawn on them, once per game-thread tick.
        if(commandWaiting(twinCommand)) {
            auto command=takeCommand(twinCommand,"double");auto stamp=" "+mod::runStamp()+"\n";
            // Lab: "crowd N" makes N more Sams in rings around this porter (others.h Bodies), to measure many bodies.
            if(command.rfind("crowd ",0)==0&&command.size()>stamp.size()&&command.compare(command.size()-stamp.size(),stamp.size(),stamp)==0){
                auto n=command.substr(6,command.size()-stamp.size()-6);
                if(n.empty()||n.size()>3||n.find_first_not_of("0123456789")!=std::string::npos)note("CROWD refused: crowd <0..200>\n");
                else{crowdWanted=std::min<size_t>(200,size_t(std::stoul(n)));note(("CROWD wanted "+std::to_string(crowdWanted)+(crowdBodies?"\n":" (unavailable in this build)\n")).c_str());}}
            // Lab: "failplace N" / "failcreate N" make the next N placements / creations of the other players' bodies fail (the bodies that
            // exist now and the next one made), to watch them come back (others.h Bodies::force; retry.h: 5 s, 30 s, ...).
            else if((command.rfind("failplace ",0)==0||command.rfind("failcreate ",0)==0)&&command.size()>stamp.size()&&command.compare(command.size()-stamp.size(),stamp.size(),stamp)==0){
                const bool place=command[4]=='p';auto n=command.substr(place?10:11,command.size()-stamp.size()-(place?10:11));
                if(n.empty()||n.size()>2||n.find_first_not_of("0123456789")!=std::string::npos||!otherBodies)note("BODY refused: failplace N or failcreate N (0..99), with other players' bodies\n");
                else{const unsigned k=unsigned(std::stoul(n));otherBodies->force(place?k:0,place?0:k);note(("BODY lab: the next "+n+(place?" placements":" creations")+" of other players' bodies fail\n").c_str());}}
            else note("DOUBLE ignored command for another process\n");
        }
        // A local game event or cutscene: the bodies go away, so none appears in one.
        bool event=gameEvent&&gameEvent();
        if(event||inEvent){const auto r=event&&sampler?mod::cutstate::read(*sampler,0):mod::cutstate::Reading{};calmEvent.step(event,r.gsKnown,r.gs);}
        if(event!=inEvent){inEvent=event;if(!event)eventOverAt=now;note(event?"DOUBLE game event: double handed back\n":"DOUBLE game event over\n");}
        auto anchor=anchorNow();
        stages.enter("crowd",mod::nowUs());
        if(crowdBodies)crowdBodies->event(event||cache.gated);
        tickCrowd(anchor,now);
        stages.enter("others",mod::nowUs());
        tickOthers(anchor,event,now);tickRepGuard(now);tickAnswerGuard();
        stages.enter("gear",mod::nowUs());
        tickGear(anchor,now);
        stages.enter("stack",mod::nowUs());
        tickStack(anchor);charactersCases();othersCases();
        stages.enter("tag",mod::nowUs());
        tickTag(anchor);
        stages.enter("ride",mod::nowUs());
        tickRide(anchor,now);
    }

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
