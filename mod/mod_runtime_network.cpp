#include "runtime.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    void Runtime::send(const ds::Bytes& input) {
        auto clock=mod::nowUs();
        if(input[6]==uint8_t(ds::Kind::Presence)) {
            if(lastPresence)sendInterval.add(clock-lastPresence);
            lastPresence=clock;
            sampleAge.add((clock/1000-cache.sampledAt)*1000);
            if(input[60]&ds::Teleport)cache.stickyTeleport=false;   // the jump has been sent
        }
        if(input[6]==uint8_t(ds::Kind::Ping)) {
            ++pingSent;lastPing=clock/1000-startedAt;if(pingSent==1)firstPing=lastPing;
        }
        auto b=input;std::copy(mod::WireBuild.begin(),mod::WireBuild.end(),b.begin()+16);
        if(config.fault=="build") b[12]^=1;
        if(config.fault=="version") b[4]=2;
        if(config.fault=="session") b[32]^=128;
        checksum(b);
        if(noPartner())return;   // the bookkeeping above still runs (a jump flag is not kept for ever)
        #ifdef MOD_FAKE_NETWORK
        if(outgoing.size()<256) {outgoing.push_back(b);++sent;} else ++dropped;
#else
        auto n=sendto(socket,reinterpret_cast<const char*>(b.data()),b.size(),0,reinterpret_cast<sockaddr*>(&peer),sizeof(peer));
        if(n==static_cast<int>(b.size())) ++sent;else ++dropped;
#endif
    }
    void Runtime::sendLong(const std::vector<uint8_t>& input) {
        if(input.size()<ds::WireSize||noPartner())return;
        auto b=input;std::copy(mod::WireBuild.begin(),mod::WireBuild.end(),b.begin()+16);checksum(b.data(),b.size());
#ifndef MOD_FAKE_NETWORK
        auto n=sendto(socket,reinterpret_cast<const char*>(b.data()),int(b.size()),0,reinterpret_cast<sockaddr*>(&peer),sizeof(peer));
        if(n==static_cast<int>(b.size())) {++sent;++animationSent;} else ++dropped;
#endif
    }
    void Runtime::accept(Pending p,uint64_t now) {
        uint64_t incomingSession=0;for(unsigned i=0;i<8;++i) incomingSession|=uint64_t(p.b[32+i])<<(8*i);
        bool badBuild=!std::equal(mod::WireBuild.begin(),mod::WireBuild.end(),p.b.begin()+16);
#ifndef MOD_MUTANT_BUILD
        if(badBuild) {++buildRefused;++dropped;return;}
#endif
        // Validate the full adapter identity first, then translate to the unchanged core pin.
        // Preserve original checksum failures: only rewrite identity on checksum-valid frames.
        auto check=p.b;checksum(check.data(),check.size());
        bool checksumOK=std::equal(check.begin()+120,check.begin()+124,p.b.begin()+120);
        if(checksumOK) {std::copy(ds::ModBuild.begin(),ds::ModBuild.end(),p.b.begin()+16);checksum(p.b.data(),p.b.size());}
        auto before=core->accepted();
        auto e=core->receive(p.b.data(),p.size,now);
        if(e==ds::Error::Progress&&!progressRefusalNoted){progressRefusalNoted=true;note("HANDSHAKE refused: story progress mismatch (progress_mismatch=refuse on one peer)\n");}
        noteHandshake();
        deliveryLateness.add((now-p.due)*1000);
        if(core->accepted()>before && !unappliedReceive)unappliedReceive=p.receivedUs;
        if(e==ds::Error::None && p.b[6]==uint8_t(ds::Kind::Pong)) {
            measuredRtt=core->rttMs();
            ++pongReceived;lastPong=now-startedAt;if(pongReceived==1)firstPong=lastPong;
        }
        if(e!=ds::Error::None) {
            ++dropped;if(e==ds::Error::Build)++buildRefused;if(e==ds::Error::Version)++versionRefused;if(e==ds::Error::Session)++sessionRefused;
        } else if(badBuild || p.b[12]!=uint8_t(ds::GameBuild) || p.b[4]!=1 || incomingSession!=config.session) ++wrongAccepted;
        paired|=core->connected();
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
                #ifndef MOD_FAKE_NETWORK
                for(unsigned budget=0;budget<64&&!config.group;++budget) {   // group play: no direct socket to read
                    sockaddr_in source{};
#ifdef _WIN32
                    int size=sizeof(source);
#else
                    socklen_t size=sizeof(source);
#endif
                    // Oversize datagrams must never be silently truncated to WireSize.
                    char raw[2048];int n=recvfrom(socket,raw,sizeof(raw),0,reinterpret_cast<sockaddr*>(&source),&size);
                    if(n<0) {
#ifdef _WIN32
                        int e=WSAGetLastError();if(e==WSAEWOULDBLOCK) break;
                        // A peer may not have bound yet; ICMP port-unreachable is transient.
                        if(e==WSAECONNRESET) {++dropped;break;}
                        if(e==WSAEMSGSIZE) {++dropped;continue;}
#else
                        if(errno==EAGAIN||errno==EWOULDBLOCK) break;
#endif
                        throw std::runtime_error("UDP receive failed");
                    }
                    ++received;
                    bool longKind=n>int(ds::WireSize)&&n<=int(ds::AnimationWireMax)&&(uint8_t(raw[6])==uint8_t(ds::Kind::Animation)||uint8_t(raw[6])==uint8_t(ds::Kind::Enemies));
                    bool fromPeer=source.sin_addr.s_addr==peer.sin_addr.s_addr&&source.sin_port==peer.sin_port;
                    // The checkpoint's datagrams (story.h) are not the core's: they carry their own secret and nonce.
                    if(fromPeer&&n>=13&&!std::memcmp(raw,"DSS1",4)&&(storyHost||storyFetch)){storyDatagram(std::string(raw,size_t(n)));continue;}
                    if((n!=int(ds::WireSize)&&!longKind)||!fromPeer) {++dropped;continue;}
                    std::vector<uint8_t> b(raw,raw+n);
                    auto fate=mod::link::fate(linkProfile,config.impairment,received,b[6]==uint8_t(ds::Kind::Presence));
                    if(fate.lost) {if(++linkLost%100==0){std::ostringstream o;o<<"LINK "<<config.link<<" lost "<<linkLost<<" of "<<received<<" received\n";note(o.str().c_str());}continue;}
                    uint64_t delay=fate.delayMs;
                    if(pending.size()>=256) {++dropped;continue;}
                    pending.push_back({mod::nowUs(),now+delay,b,size_t(n)});
                }
                #endif
                for(size_t i=0;i<pending.size();) if(pending[i].due<=now) {auto p=pending[i];pending.erase(pending.begin()+i);accept(p,now);} else ++i;
                storyPoll(now);
                core->tick(now);paired|=core->connected();
                // SEAM (others.h): the transport for other players is polled here, under this lock, and feeds
                // othersEntered / othersLeft / othersReceived; then their sessions tick like the partner's.
                relayPoll(now);
                if(others)others->tick(now);}
                cadence.wait();
            }
        } catch(const std::exception& e) {std::lock_guard<std::timed_mutex> guard(mutex);failed=true;failure=e.what();try{note(failure.c_str());}catch(...){}running=false;}
    }
    void Runtime::init(const std::filesystem::path& path) {
        modFolder=path.parent_path();
        config=mod::parseConfig(readConfig(path));mod::setFastTimers(config.testFastTimers);config.link=mod::link::chosen(config.link,std::getenv("COOP_LINK"));mod::link::profile(config.link,linkProfile);
#if defined(COOP_TEST_HOT_RELOAD) && !defined(COOP_RELEASE) && !defined(NDEBUG)
        if(auto* flag=std::getenv("COOP_MOD_HOT_RELOAD");flag&&std::string(flag)=="1")
            if(auto* why=mod::reload::unsupported(config))throw std::runtime_error(why);
#endif
        diagnostic.Bind(diagnosticHost);
        if(!diagnostic.Open(diag::DefaultLogsDir(),"game",config.maxLogMb))
            std::cerr<<"mod: player diagnostic log unavailable\n";
        cache.progressReady=config.provider!="game";
        if(config.logging) {
#ifdef _WIN32
            auto filename=path.parent_path()/("mod-"+mod::runStamp()+".log");safePath(filename);
            log=CreateFileW(filename.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(log==INVALID_HANDLE_VALUE) throw std::runtime_error("cannot exclusively create instance mod log");
#else
            auto filename=path.parent_path()/("mod-"+mod::runStamp()+".log");safePath(filename);log=open(filename.c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);if(log==-1)throw std::runtime_error("cannot create mod log");
#endif
        }
        if(mod::fastTimersEnabled())note("TEST-ONLY test_fast_timers enabled\n");
        routeStart();   // a bad challenge string refuses the start with its reason
        jobStart();     // so does a job in the config that cannot be loaded
        strandboxStart();
        if(config.discovery) {
            discovery=std::make_unique<mod::discovery::Worker>(path,config.discoveryOptions);
            note("read-only discovery worker started; no provider, network or game calls\n");
            return;
        }
        if(config.provider=="game") {
            // Real failures (cannot create the log, hash mismatch, signature scan failure) throw and refuse startup.
            // An unavailable pose (main menu, loading) is NORMAL: presence stays gated until a pose is available.
            openPresenceLog(path);
            sampler=openSampler();stages.sampler=sampler.get();
            // The MULE manager's actor pool (mulepool.h): written now or never, before the game builds the manager.
            {const unsigned want=config.muleActorPool?config.muleActorPool:(config.puppetProbe||config.strandbox)?512u:256u;uint32_t wrote=256;
             const auto why=mod::mulepool::install(*sampler,want,wrote);
             note(why.empty()?("MULEPOOL actor pool "+std::to_string(wrote)+(wrote!=256?" (patched at start-up; the game's registry bounds it to "+std::to_string(mod::mulepool::Max)+")":" (the game's)")+"\n").c_str()
                             :("MULEPOOL actor pool left at 256: "+why+"\n").c_str());}
            vehicleCommand=path.parent_path()/"puppet.vehicle";storyFolder=path.parent_path();storyCommand=path.parent_path()/"puppet.story";
            vehicleMonitor=std::make_unique<mod::vehicle::Monitor>(*sampler);
            environmentCommand=path.parent_path()/"puppet.environment";
            environmentReader=std::make_unique<mod::environment::Reader>(*sampler);
            if(config.shareEnvironment!="off") {
                std::function<void(float,float)> setter;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                auto address=environmentReader->setterAddress();
                setter=[address](float hour,float seconds){reinterpret_cast<void(*)(float,float)>(address)(hour,seconds);};
#endif
                // "rain" shares the host's rain only: the guest never applies the host's hour (the time setter can
                // advance the day counter, and the game shows no change of light; STATUS.md).
                if(config.shareEnvironment=="host")environmentSync=std::make_unique<mod::environment::Sync>(*sampler,std::move(setter));
                environmentSend=true;
                note(config.shareEnvironment=="host"?"ENVIRONMENT host sync enabled: time, and the host's rain (weather.h)\n":"ENVIRONMENT rain sharing enabled (no time)\n");
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                if(config.role=="guest"||config.role=="client") {
                    try{auto api=mod::weather::nativeApi(*sampler);auto* reader=environmentReader.get();
                        api.conditionAt=[reader](const std::array<double,3>& at)->std::optional<float>{
                            auto o=reader->read(at);if(!o.weatherAvailable||!std::isfinite(o.rainFromMap))return std::nullopt;return o.rainFromMap;};
                        weatherShare=std::make_unique<mod::weather::Share>(std::move(api),[this](const std::string& row){note(row.c_str());});}
                    catch(const std::exception& e){note((std::string("WEATHER unavailable: ")+e.what()+"\n").c_str());}
                }
#endif
            }
            if(config.gameThread) {
#ifdef MOD_FAKE_NETWORK
                const auto sites=mod::dispatch::FixtureSites;
                fake->dispatchSites(sites);
#else
                const auto sites=mod::dispatch::PinnedSites;
#endif
                mod::dispatch::validateSites(*sampler,sites);gameGate=mod::dispatch::Gate(sites.framePattern+16);dispatchVerified=true;
            }
            if(config.puppetProbe) {
                puppetCommand=path.parent_path()/"puppet.spawn";
#ifdef MOD_FAKE_NETWORK
                mod::puppet::Api api;
                api.local=[this]{return anchorNow();};
                api.read=[this](uint64_t e){return mod::puppet::readEntityPose(*sampler,e);};
                api.canCreate=[](uint64_t){return true;};
                api.resource=[this](uint64_t){return fake->base+0x9000;};
                api.create=[this](uint64_t,const mod::puppet::Transform& t){fake->setEntityPose(0x8000,t.position.data(),t.rotation.data());return fake->base+0x8000;};
                api.place=[this](uint64_t,const mod::puppet::Transform& t){fake->setEntityPose(0x8000,t.position.data(),t.rotation.data());};
                api.remove=[this](uint64_t){fake->mutate([&]{fake->blocked=fake->base+0x80c8;});};
#else
                auto api=mod::puppet::nativeApi(*sampler);
#ifdef MOD_PUPPET_DOUBLE_RESOURCE
                // Experiment builds only: create from the resident double's resource, which has no player controller.
                {auto getResource=api.resource;auto* sp=&*sampler;uint64_t camera=sampler->base+0x3d198e8,akukan=sampler->base+0x3d7de48;
                 api.resource=[getResource,sp,camera,akukan](uint64_t porter){auto d=mod::puppet::findDouble(*sp,porter,camera,akukan);return d?getResource(d):0;};
                 api.canCreate=[](uint64_t r){return r!=0;};}
#endif
#endif
                puppet=std::make_unique<mod::puppet::Probe>(std::move(api),[this](const std::string& row){note(row.c_str());});
                twinCommand=path.parent_path()/"puppet.double";cargoCommand=path.parent_path()/"puppet.cargo";bodyCommand=path.parent_path()/"puppet.body";gearCommand=path.parent_path()/"puppet.gear";
                markerCommand=path.parent_path()/"puppet.marker";rideCommand=path.parent_path()/"puppet.ride";helpCommand=path.parent_path()/"puppet.help";rosterCommand=path.parent_path()/"puppet.roster";spectateCommand=path.parent_path()/"puppet.spectate";mapCommand=path.parent_path()/"puppet.map";pinsCommand=path.parent_path()/"puppet.pins";chatCommand=path.parent_path()/"puppet.chat";
#ifdef MOD_FAKE_NETWORK
                // Fake tree: player entity 0x6000 -> CameraEntity 0xa000 -> parked double 0xa800.
                fake->mutate([&]{auto B=fake->base;fake->put<uint64_t>(0x6078,B+0xa000);
                    fake->put<uint64_t>(0xa000,B+0xff00);fake->put<uint64_t>(0xa070,B+0x6000);fake->put<uint64_t>(0xa078,B+0xa800);
                    fake->put<uint64_t>(0xa800,B+0xff10);fake->put<uint64_t>(0xa870,B+0xa000);fake->put<uint64_t>(0xa888,mod::puppet::FlagSleeping|0x551);
                    const double camOrigin[3]{0,0,1.6},origin[3]{};const float identity[9]{1,0,0,0,1,0,0,0,1};
                    memcpy(fake->data.data()+0xa0c8,camOrigin,24);memcpy(fake->data.data()+0xa0e0,identity,36);
                    memcpy(fake->data.data()+0xa8c8,origin,24);memcpy(fake->data.data()+0xa8e0,identity,36);});
                mod::puppet::DoubleApi twinApi;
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
                auto twinApi=mod::puppet::nativeDoubleApi(*sampler);
#ifdef _WIN32
                {   // the creation-callback guard (guard_win.h), once the call site is known to be the one read
                    const uint8_t want[8]={0xff,0xd0,0xb0,0x01,0x48,0x83,0xc4,0x28};uint8_t got[8]{};   // call rax; mov al,1; add rsp,0x28
                    if(sampler->read(sampler->base+0x22bdf18,got,8)&&!std::memcmp(got,want,8)){{uint64_t size=0;for(auto& sec:sampler->sections)size=std::max(size,sec.address+sec.size-sampler->base);if(size)mod::guard::imageSize.store(size);}
                        mod::guard::install(sampler->base);note("GUARD creation callback guard installed\n");}
                    else note("GUARD not installed: the call site differs\n");
                }
#endif
                cargoCreate=mod::puppet::nativeCargoCreate(*sampler);cargoGive=mod::puppet::nativeCargoGive(*sampler);cargoDelete=mod::puppet::nativeCargoDelete(*sampler);try{cargoPlace=mod::puppet::nativeCargoPlace(*sampler);}catch(const std::exception& e){note((std::string("CARGO place unavailable: ")+e.what()+"\n").c_str());}construct=mod::puppet::nativeConstruct(*sampler);try{constructRequest=mod::puppet::nativeConstructRequest(*sampler);}catch(const std::exception& e){note((std::string("CONSTRUCT request unavailable: ")+e.what()+"\n").c_str());}partToggle=mod::puppet::nativePartToggle(*sampler);unconstruct=mod::puppet::nativeRemoveConstructions(*sampler);
                gameEvent=mod::puppet::nativeGameEvent(*sampler);
                if(config.autoContinue){continueLastSave=mod::puppet::nativeContinueLastSave(*sampler);autoContinue=mod::AutoContinue(true);}
                body=std::make_unique<mod::body::Probe>(mod::body::nativeApi(*sampler),sampler->base+0x3d7de48,[this](const std::string& row){note(row.c_str());});
#endif
#ifdef MOD_FAKE_NETWORK
                {
                    // Own body in the fake world: made at 0xc800 (the double's class), visible and awake, as the game makes it.
                    mod::puppet::OwnBodyApi oa;
                    oa.resource=[this](uint64_t porter){return mod::puppet::findDouble(*sampler,porter,fake->base+0xff00,fake->base+0xff10)?fake->base+0x9000:0;};
                    oa.create=[this](uint64_t,const mod::puppet::Transform& t){++fakeOwnMade;fake->mutate([&]{fake->put<uint64_t>(0xc800,fake->base+0xff10);
                        fake->put<uint64_t>(0xc888,mod::puppet::FlagVisible|0x453);});fake->setEntityPose(0xc800,t.position.data(),t.rotation.data());return fake->base+0xc800;};
                    oa.alive=[this](uint64_t b){uint64_t v=0;return sampler->read(b,&v,8)&&v==fake->base+0xff10;};
                    oa.park=[this](uint64_t){fake->mutate([&]{uint64_t f=0;memcpy(&f,fake->data.data()+0xc888,8);fake->put<uint64_t>(0xc888,(f|mod::puppet::FlagSleeping)&~uint64_t(mod::puppet::FlagVisible));});};
                    oa.dress=[](uint64_t){return true;};oa.remove=[this](uint64_t b){
                        for(auto& [id,x]:fakePieces)if(x.parent==b)++fakeOrphaned;
                        if(ownTwin&&ownTwin->entity()==b)++fakeOwnBorrowed;
                        ++fakeOwnRemoved;fake->mutate([&]{fake->put<uint64_t>(0xc800,0);});};
                    oa.boots=[this](uint64_t,uint64_t){fakeOwnBoots=true;return true;};
                    oa.dropBoots=[this](uint64_t){if(fakeOwnBoots)++fakeOwnBootsRemoved;fakeOwnBoots=false;};
                    own=std::make_unique<mod::puppet::OwnBody>(std::move(oa),[this](const std::string& row){note(row.c_str());});
                    mod::puppet::DoubleApi oapi=twinApi;oapi.find=[this](uint64_t){return ownEntity;};
                    auto flag=[this](uint64_t bit,bool on){fake->mutate([&]{uint64_t f=0;memcpy(&f,fake->data.data()+0xc888,8);fake->put<uint64_t>(0xc888,on?f|bit:f&~bit);});};
                    oapi.sleep=[flag](uint64_t,bool b){flag(mod::puppet::FlagSleeping,b);};oapi.visible=[flag](uint64_t,bool b){flag(mod::puppet::FlagVisible,b);};
                    oapi.place=[this](uint64_t,const mod::puppet::Transform& t){fake->setEntityPose(0xc800,t.position.data(),t.rotation.data());};
                    ownTwin=std::make_unique<mod::puppet::Double>(std::move(oapi),[this](const std::string& row){note(row.c_str());});
                }
                gameEvent=[this]{return fakeEvent.load();};
                // The other players' bodies in the fake world (others.h): up to eight entities of the double's class in
                // 0xd000..0xefff, each made visible and awake as the game makes one, driven through the same calls.
                bodyParts=[this,twinApi]{
                    constexpr size_t First=0xd000,Each=0x400,Count=8;
                    mod::others::BodyParts p;auto at=[this](uint64_t e){return size_t(e-fake->base);};
                    auto flag=[this,at](uint64_t e,uint64_t bit,bool on){fake->mutate([&]{uint64_t f=0;memcpy(&f,fake->data.data()+at(e)+0x88,8);fake->put<uint64_t>(at(e)+0x88,on?f|bit:f&~bit);});};
                    p.own.resource=[this](uint64_t porter){return mod::puppet::findDouble(*sampler,porter,fake->base+0xff00,fake->base+0xff10)?fake->base+0x9000:0;};
                    p.own.create=[this](uint64_t,const mod::puppet::Transform& t)->uint64_t{
                        size_t slot=0;bool found=false;
                        fake->mutate([&]{for(size_t i=0;i<Count&&!found;++i){uint64_t v=0;memcpy(&v,fake->data.data()+First+i*Each,8);if(!v){slot=First+i*Each;found=true;}}
                            if(found){fake->put<uint64_t>(slot,fake->base+0xff10);fake->put<uint64_t>(slot+0x88,mod::puppet::FlagVisible|0x453);}});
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
                otherBodies=std::make_unique<mod::others::Bodies>([this](uint64_t){
                    return std::make_unique<mod::others::Body>(bodyParts(),[this](const std::string& row){note(("OTHERS "+row).c_str());});});
                // The fake engine's side of gear.h: a piece is a row in a table, with its parent, helper and visibility.
                {mod::gear::Api api;
                 api.resource=[](uint64_t e){return e;};
                 api.create=[this](uint64_t,const mod::puppet::Transform&)->uint64_t{fakePieces[fakePieceNext+=0x40]={};return fakePieceNext;};
                 api.attach=[this](uint64_t e,uint64_t parent,const std::string& helper){auto& x=fakePieces.at(e);x.parent=parent;x.helper=helper;};
                 api.visible=[this](uint64_t e,bool on){auto it=fakePieces.find(e);if(it!=fakePieces.end())it->second.visible=on;};
                 api.remove=[this](uint64_t e){fakePieces.erase(e);};
                 api.alive=[this](uint64_t e){return fakePieces.count(e)!=0;};
                 gearOn=config.partnerGear;makeGears(std::move(api));}
#endif
#if defined(MOD_PUPPET_DOUBLE_RESOURCE) && !defined(MOD_FAKE_NETWORK)
                // Experiment builds only: once the probe has created our own body, the double backend drives it
                // instead of the game's resident double.
                {auto origFind=twinApi.find;twinApi.find=[this,origFind](uint64_t player){return ownedBody?ownedBody:origFind(player);};
                 parkSleep=twinApi.sleep;parkVisible=twinApi.visible;}
#endif
                if(config.bodyRepGuard)twinApi.guard=[](uint64_t e){mod::repguard::borrowed(e);};   // it must not show this porter's cargo while borrowed
                twin=std::make_unique<mod::puppet::Double>(std::move(twinApi),[this](const std::string& row){note(row.c_str());});
                twin->walk(true);   // borrow the porter's animation network so the partner walks (game_offsets.md)
                // Join at host, join_move native: the game's player teleport, once per session (join.h). Code checked here.
                if(config.joinAtHost&&config.joinMove=="native") {
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                    mod::join::MoveApi move;auto* sp=&*sampler;auto vehicles=std::make_shared<mod::vehicle::Reader>(*sampler);
                    move.porter=[sp]{return mod::join::readPorter(*sp);};
                    move.gameplay=[this,sp]{(void)sp;auto a=anchorNow();
                        return provider&&!provider->isInCutsceneOrLoading()&&gameEvent&&!gameEvent()&&a.entity&&twin&&!doubleBusy(a.entity);};
                    move.riding=[vehicles]()->std::optional<bool>{auto o=vehicles->read(mod::nowUs());if(!o.available||!o.coherent)return std::nullopt;return o.riding;};
                    move.teleport=mod::join::nativeTeleport(*sampler);
                    joinMover=std::make_unique<mod::join::Mover>(std::move(move));note("JOIN native move armed: code identity verified\n");
#else
                    note("JOIN native move unavailable in this build; join_move native logs only\n");
#endif
                }
#ifndef MOD_FAKE_NETWORK
                {
                    auto made=mod::puppet::nativeApi(*sampler);auto driver=mod::puppet::nativeDoubleApi(*sampler,true);
                    auto* sp=&*sampler;uint64_t camera=sampler->base+0x3d198e8,akukan=sampler->base+0x3d7de48;
                    mod::puppet::OwnBodyApi oa;auto resourceOf=made.resource;
                    oa.resource=[resourceOf,sp,camera,akukan](uint64_t porter){auto d=mod::puppet::findDouble(*sp,porter,camera,akukan);return d?resourceOf(d):0;};
                    oa.create=made.create;oa.remove=made.remove;
                    oa.alive=[sp,akukan](uint64_t b){uint64_t v=0;return sp->read(b,&v,8)&&v==akukan;};
                    auto hide=driver.visible;auto rest=driver.sleep;oa.park=[hide,rest](uint64_t b){hide(b,false);rest(b,true);};
                    oa.dress=mod::puppet::nativeDress(*sampler,[this]{return dressMask;},[this](const std::string& row){note(row.c_str());});
                    oa.ready=[sp](uint64_t porter){return mod::puppet::wornParts(*sp,porter,sp->base+0x3cf2b18)>1;};   // dressed by the game
                    // Something to dress the body from: the porter or the resident double in more than one part (issue #10).
                    oa.dressable=[sp,camera,akukan](uint64_t porter){const uint64_t parts=sp->base+0x3cf2b18;if(mod::puppet::wornParts(*sp,porter,parts)>1)return true;
                        auto d=mod::puppet::findDouble(*sp,porter,camera,akukan);return d&&mod::puppet::wornParts(*sp,d,parts)>1;};
                    // The porter's boots on the body: one more art-parts set of the body's own (double.h, nativeBoots).
                    try{auto ba=mod::puppet::nativeBootsApi(*sampler);ba.source=[sp](uint64_t porter){return mod::gear::bootsEntity(*sp,porter);};
                        auto boots=std::make_shared<mod::puppet::Boots>(std::move(ba),[this](const std::string& row){note(row.c_str());});
                        oa.boots=[boots](uint64_t body,uint64_t porter){return boots->tick(body,porter);};oa.dropBoots=[boots](uint64_t){boots->drop();};}
                    catch(const std::exception& e){note((std::string("BODY boots unavailable: ")+e.what()+"\n").c_str());}
                    own=std::make_unique<mod::puppet::OwnBody>(std::move(oa),[this](const std::string& row){note(row.c_str());});
                    driver.find=[this](uint64_t){return ownEntity;};
                    ownTwin=std::make_unique<mod::puppet::Double>(std::move(driver),[this](const std::string& row){note(row.c_str());});
                    ownTwin->walk(true);
                    // One more Sam, made like the body above and driven by a backend of its own (others.h).
                    bodyParts=[this,sp,camera,akukan]{
                        mod::others::BodyParts p;auto made=mod::puppet::nativeApi(*sp);p.drive=mod::puppet::nativeDoubleApi(*sp,true);
                        auto resourceOf=made.resource;
                        p.own.resource=[resourceOf,sp,camera,akukan](uint64_t porter){auto d=mod::puppet::findDouble(*sp,porter,camera,akukan);return d?resourceOf(d):0;};
                        p.own.create=made.create;p.own.remove=made.remove;
                        p.own.alive=[sp,akukan](uint64_t b){uint64_t v=0;return sp->read(b,&v,8)&&v==akukan;};
                        auto hide=p.drive.visible;auto rest=p.drive.sleep;p.own.park=[hide,rest](uint64_t b){hide(b,false);rest(b,true);};
                        p.own.dress=mod::puppet::nativeDress(*sp,[this]{return dressMask;},[this](const std::string& row){note(row.c_str());});
                        p.own.ready=[sp](uint64_t porter){return mod::puppet::wornParts(*sp,porter,sp->base+0x3cf2b18)>1;};
                        p.own.dressable=[sp,camera,akukan](uint64_t porter){const uint64_t parts=sp->base+0x3cf2b18;if(mod::puppet::wornParts(*sp,porter,parts)>1)return true;
                            auto d=mod::puppet::findDouble(*sp,porter,camera,akukan);return d&&mod::puppet::wornParts(*sp,d,parts)>1;};
                        try{auto ba=mod::puppet::nativeBootsApi(*sp);ba.source=[sp](uint64_t porter){return mod::gear::bootsEntity(*sp,porter);};
                            auto boots=std::make_shared<mod::puppet::Boots>(std::move(ba),[this](const std::string& row){note(row.c_str());});
                            p.own.boots=[boots](uint64_t body,uint64_t porter){return boots->tick(body,porter);};p.own.dropBoots=[boots](uint64_t){boots->drop();};}
                        catch(const std::exception&){}   // said once for the partner's body above
                        // As for the partner's body: its inventory component kept quiet, and updated in this porter's group.
                        struct Kept{uint64_t quietBody=0,quietComponent=0,linkedBody=0,linkedTo=0;};auto kept=std::make_shared<Kept>();
                        p.settle=[this,kept](uint64_t body,uint64_t porter,uint64_t now){
                            quietInventoryOf(body,now,kept->quietBody,kept->quietComponent);
                            if(config.bodyUpdateLink&&porter&&(kept->linkedBody!=body||kept->linkedTo!=porter)){kept->linkedBody=body;kept->linkedTo=porter;joinUpdateGroup(body,porter);}};
                        return p;};
                    auto bodiesNamed=[this](const char* label){return std::make_unique<mod::others::Bodies>([this,label](uint64_t){
                        return std::make_unique<mod::others::Body>(bodyParts(),[this,label](const std::string& row){note((std::string(label)+row).c_str());});});};
                    crowdBodies=bodiesNamed("CROWD ");otherBodies=bodiesNamed("OTHERS ");
                    gearOn=config.partnerGear;
                    makeGears(mod::gear::nativeApi(*sampler,[this](const std::string& row){note(row.c_str());}));
                }
#endif
                // The partner shown from the start (config partner), as the puppet.double command would; the Double
                // backends wait for a porter and a partner before they borrow or drive anything.
                if(config.partner=="own"&&own&&ownTwin){twinMode=TwinMode::Own;ownTwin->enable();twin->enable();note("DOUBLE start mode own (config)\n");}
                else if(config.partner!="off"){twinMode=TwinMode::Peer;twin->enable();note("DOUBLE start mode peer (config)\n");}
            }
            presence=std::make_unique<mod::PresenceLog>([this](const std::string& line){return writePresence(line);},uint64_t(config.presenceLogMaxMiB)*1024*1024,[this](const char* s){note(s);});
            auto* raw=sampler.get();
            auto g=std::make_unique<mod::GameProvider>([raw]{return mod::PoseReader(*raw).read();},mod::nowUs,presence.get());
            // What the porter rides travels in every presence packet (read-only; vehicle.h). Kind changes are logged.
            {auto rides=std::make_shared<mod::vehicle::Reader>(*raw);auto lastKind=std::make_shared<int>(-1);
             auto steerVar=std::make_shared<mod::puppet::FloatVariable>();
             g->ride([this,rides,lastKind,steerVar,raw](const mod::Pose& p){
#ifdef MOD_FAKE_NETWORK
                if(fakeRideKind){localVehicle={true,fakeRideKind,p.position,p.rotation,mod::nowMs(),FakeOwnVehicle};return mod::rideFrom(fakeRideKind,p.position,p.rotation,p.position);}   // mod_test_set_ride_kind
#endif
                auto o=rides->read(mod::nowUs());mod::Ride r;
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
        if(sampler){cargoManagerSlot=sampler->base+0x7bf4968;cargoManagerVtable=sampler->base+0x3dd9338;}   // DSBaggage2Manager global, vtable
        if(sampler&&(config.testMode.on||config.debugMenu||config.hostile)){   // test mode (tickTestMode), hostile mode's stamina: the game's calls and memory
            testCreate=cargoCreate;
            testRecords=[this](unsigned limit){uint64_t manager=0;if(!cargoManagerSlot||!sampler->read(cargoManagerSlot,&manager,8))return std::vector<mod::cargo::Record>{};
                return mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,limit);};
            testBlock=[this](uint64_t entity){return mod::testmode::statusComponent(*sampler,sampler->base,entity);};
            porterVitals=[this](uint64_t entity){return mod::vitals::read(*sampler,entity);};
            testWritable=mod::mulegoal::nativeWritable();testPoke=mod::mulegoal::nativePoke();}
#else
        if(sampler&&(config.testMode.on||config.debugMenu||config.hostile)){   // the fake world: crates recorded, the status block at 0xf800, the state the test sets
            testCreate=[this](uint32_t hash,const mod::puppet::Transform& t){fakeDrops.push_back({hash,t.position});};
            testRecords=[this](unsigned){std::vector<mod::cargo::Record> out;uint32_t i=0;
                for(auto& d:fakeDrops){mod::cargo::Record r;r.hash=d.hash;r.position=d.at;r.state=uint32_t(mod::cargo::InWorld)<<8|mod::cargo::SharedKind;r.index=i++;out.push_back(r);}
                return out;};
            testBlock=[this](uint64_t entity){return entity?fake->base+0xf800:0;};
            porterVitals=[this](uint64_t){return fakeVitals;};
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
        // Group play (config without `peer`): no partner, so no direct socket at all: nothing is bound, nothing can be
        // sent to or taken from a partner's address. Other players come through the relay's own socket (relayStart).
        if(config.group)note("NET no partner (group play): the direct socket is not opened\n");
        else {
        socket=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(socket==INVALID_SOCKET) throw std::runtime_error("UDP socket failed");
        // The ports: the slots' (49000 + slot) unless the config names them (udp_port, peer_udp_port).
        auto localPort=[&]{return config.udpPort?uint16_t(config.udpPort):ds::portForSlot(config.slot);};
        auto peerPort=[&]{return config.peerUdpPort?uint16_t(config.peerUdpPort):ds::portForSlot(config.peerSlot);};
        peer.sin_family=AF_INET;peer.sin_port=htons(peerPort());peer.sin_addr.s_addr=htonl(config.peerAddress);
        // Local address: loopback for a loopback peer; otherwise the configured bind address, or the address of the
        // interface that routes to the peer (a connected UDP socket's name; nothing is sent). Never all interfaces.
        uint32_t localAddress=(config.peerAddress>>24)==127?(config.bindAddress?config.bindAddress:0x7f000001):config.bindAddress;
        if(!localAddress) {
            auto probe=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);sockaddr_in route{};
#ifdef _WIN32
            int size=sizeof(route);
#else
            socklen_t size=sizeof(route);
#endif
            bool ok=probe!=INVALID_SOCKET&&connect(probe,reinterpret_cast<sockaddr*>(&peer),sizeof(peer))==0&&getsockname(probe,reinterpret_cast<sockaddr*>(&route),&size)==0;
            if(probe!=INVALID_SOCKET){
#ifdef _WIN32
                closesocket(probe);
#else
                close(probe);
#endif
            }
            if(!ok||!route.sin_addr.s_addr) throw std::runtime_error("no local address routes to the peer");
            localAddress=ntohl(route.sin_addr.s_addr);
        }
        sockaddr_in local{};local.sin_family=AF_INET;local.sin_port=htons(localPort());local.sin_addr.s_addr=htonl(localAddress);
        if(bind(socket,reinterpret_cast<sockaddr*>(&local),sizeof(local))) throw std::runtime_error("slot UDP bind failed (busy?)");
        {std::ostringstream o;o<<"NET local "<<(localAddress>>24)<<'.'<<((localAddress>>16)&255)<<'.'<<((localAddress>>8)&255)<<'.'<<(localAddress&255)
                              <<':'<<localPort()<<" peer "<<config.peer<<':'<<peerPort()<<"\n";
         if(config.link!="none")o<<"LINK stand-in "<<config.link<<": loss "<<linkProfile.lossPerMille/10.0<<" %, delay "<<linkProfile.delayMinMs<<".."<<linkProfile.delayMinMs+linkProfile.delaySpanMs-1<<" ms on every received packet\n";
         note(o.str().c_str());}
#ifdef _WIN32
        u_long nonblock=1;if(ioctlsocket(socket,FIONBIO,&nonblock)) throw std::runtime_error("nonblocking UDP failed");
#else
        if(fcntl(socket,F_SETFL,O_NONBLOCK)<0) throw std::runtime_error("nonblocking UDP failed");
#endif
        }
        #endif
        relayStart();
        strandStart();
        lostStart();
        ds::Config c;c.role=(config.role=="host"||(config.role=="none"&&config.slot<config.peerSlot))?ds::Role::Host:ds::Role::Client;
        c.progressPolicy=config.progressMismatch=="refuse"?ds::ProgressPolicy::Refuse:ds::ProgressPolicy::Warn;c.session=config.session;c.nonce=nonce();
        core=std::make_unique<ds::Core>(c,cache,*this);
#ifdef MOD_MUTANT_BUILD
        ds::Protection protections;protections.build=false;core->setProtections(protections);
#endif
#ifdef MOD_MUTANT_INTERPOLATION
        ds::Protection protections;protections.delay=false;core->setProtections(protections);
#endif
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
        DWORD n=0;return WriteFile(presenceLog,line.data(),DWORD(line.size()),&n,nullptr)&&n==line.size()&&FlushFileBuffers(presenceLog);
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
    void Runtime::tickGear(uint64_t bodyEntity,const mod::puppet::Anchor& anchor,uint64_t now) {
        if(!gears)return;
        gears->restoreBackpack(anchor.entity);
        if(commandWaiting(gearCommand)) {
            auto command=takeCommand(gearCommand,"gear");auto stamp=" "+mod::runStamp()+"\n";
            // As the single mirror did: off removes the partner body's copies and stops; on lets it make them again.
            if(command=="on"+stamp){gearOn=true;if(auto* one=gears->of(0))one->start();note("GEAR on\n");}
            else if(command=="off"+stamp){gearOn=false;if(auto* one=gears->of(0))one->stop();note("GEAR off\n");}
            // Lab: "weapon hand|holster|HLP_... <stamp>" moves the weapon other players' bodies hold (only with others_weapon).
            else if(command.rfind("weapon ",0)==0&&command.size()>7+stamp.size()&&command.compare(command.size()-stamp.size(),stamp.size(),stamp)==0){
                auto at=command.substr(7,command.size()-7-stamp.size());if(at=="hand")at="HLP_R_Hand";
                bool helper=at.size()>4&&at.size()<=mod::gear::MaxHelper&&at.compare(0,4,"HLP_")==0&&at.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")==std::string::npos;
                if(config.othersWeapon.empty())note("GEAR weapon refused: others_weapon is off\n");
                else if(at!=mod::gear::WeaponHolster&&!helper)note("GEAR weapon refused: hand, holster or HLP_...\n");
                else{gears->weaponAt(at);note(("GEAR weapon at "+at+"\n").c_str());}}
            else note("GEAR ignored command for another process\n");
        }
        // gearOn: the partner's body (partner_gear, or the command). forOthers: the other players' bodies (others_gear).
        bool forOthers=config.othersGear&&others&&otherBodies;
        if(!anchor.entity)return;
#ifndef MOD_MUTANT_PHOTO_HIDES
        if(photoGuard.paused())return;
#endif
        if(!gearOn&&!forOthers){if(gears->size())gears->tick(anchor.entity,{});return;}   // whatever is left comes off
        if(gearOn&&gearChurnLeft){
            auto* one=gears->of(0);
            if(gearChurnMode==1){if(one)one->flash(gearChurnLeft%2==0?false:true);--gearChurnLeft;}
            else if(now-gearChurnAt>=6000){gearChurnAt=now;if(one)one->clear();--gearChurnLeft;}
#ifdef _WIN32
            if(!gearChurnLeft)note(("GEAR test: churn done, culling guard at "+std::to_string(mod::guard::cullSkipped.load())+"\n").c_str());
#endif
        }
        // What this porter shows goes to the partner (read once a second; sent when it holds still, and on every connection).
        // Nothing is read until a load (a game event) has been over for SettleMs: right after one the porter shows gear
        // and parts he hides seconds later (live: 7 pieces sent, then 2). The same read goes to the other players, each
        // session with a sender of its own.
        const uint64_t SettleMs=mod::activeTimers().gearSettleMs;
        bool settled=!inEvent&&now-eventOverAt>=SettleMs&&anchor.pose.available;
        if((core||forOthers)&&settled&&now-wornReadAt>=mod::activeTimers().wornReadMs){wornReadAt=now;stages.enter("gear worn",mod::nowUs());
            auto nodes=gearNodes(anchor.entity);
            ownBackpack=0;for(auto& n:nodes)if(n.parent<0&&n.vtable==sampler->base+mod::gear::BackpackVtable){ownBackpack=n.entity;break;}
            auto mine=mod::gear::worn(nodes,sampler->base);
            if(core&&gearOn){auto events=wornTx.observe(mine,core->connected(),now);
                if(!events.empty()){note(("GEAR sent "+std::to_string(mine.size())+" pieces\n").c_str());for(auto& e:events)core->queueCargo(e);}}
            if(forOthers)if(auto sent=others->wears(mine,now))note(("GEAR "+std::to_string(sent)+" events of this porter's "+std::to_string(mine.size())+" pieces -> other players\n").c_str());}
        stages.enter("gear",mod::nowUs());
        uint64_t flags=0;bool shown=bodyEntity&&sampler->read(bodyEntity+mod::gear::Flags,&flags,8)&&(flags&mod::gear::FlagVisible);
        // The outfit: this porter's art parts go to the partner; the body takes the partner's, a few parts a second.
        if(gearOn&&core&&now-outfitAt>=mod::activeTimers().outfitReadMs){outfitAt=now;stages.enter("gear outfit",mod::nowUs());
            if(settled)if(auto e=outfitTx.observe(mod::outfit::read(*sampler,anchor.entity),core->connected(),now)){note("OUTFIT sent\n");core->queueCargo(*e);}
            if(bodyEntity&&shown&&partnerParts&&partToggle)if(auto mine=mod::outfit::read(*sampler,bodyEntity)){
                auto todo=mod::outfit::changes(*mine,*partnerParts,4);unsigned done=0;
                for(auto& [index,on]:todo)done+=partToggle(bodyEntity,index,on);
                if(!todo.empty())note(("OUTFIT switched "+std::to_string(done)+" of "+std::to_string(todo.size())+" parts on the body\n").c_str());}}
        stages.enter("gear mirror",mod::nowUs());
        std::vector<mod::gear::Wearer> wearers;
        // The partner's body (key 0, first): the partner's own gear when they have sent it; else what this porter shows.
        if(gearOn){mod::gear::Wearer partner;partner.body=bodyEntity;partner.worn=partnerWorn;partner.local=true;wearers.push_back(std::move(partner));}
        // Every other player whose body exists (key: the player's id): what that player sent, nothing until then.
        // SEAM others_gear (off by default, not run live): per body these are the partner's calls, but the end-of-tick
        // flush of deferred rep calls (repTickEnd) watches only the partner's body. Whether attaching copies to other
        // bodies leaves calls waiting on their queues must be seen live (REP and GUARD lines, fault records) before
        // others_gear is on for anybody; generalising the watch to every body is the step after that.
        if(forOthers){
            // Nobody wears anything while the bodies are away for an event: a mirror made again here kept its body wanted,
            // and with others_gear (the launcher's group play) no body ever left (2026-11-30).
#ifndef MOD_MUTANT_OTHERS_EVENT_GEAR
            if(!othersAway)
#endif
            for(auto& w:mod::others::wearers(othersShown,*otherBodies))wearers.push_back(std::move(w));
#ifndef MOD_MUTANT_PHOTO_HIDES
            if(photoGuard.inGrace(now))for(auto key:gears->keys())if(key&&photoGuard.holding(key,now)){
                bool listed=std::any_of(wearers.begin(),wearers.end(),[key](const mod::gear::Wearer& w){return w.key==key;});
                if(!listed)if(uint64_t e=otherBodies->entity(key)){mod::gear::Wearer w;w.key=key;w.body=e;wearers.push_back(std::move(w));}}
#endif
        }
        gearPorter=anchor.entity;
        gears->hold(!settled);   // no copy is made from the porter's gear while an event is on or just over
        gears->tick(anchor.entity,wearers);
    }
    void Runtime::tickTwin(uint64_t now) {
        signalBody=0;
        if(commandWaiting(twinCommand)) {
            auto command=takeCommand(twinCommand,"double");auto stamp=" "+mod::runStamp()+"\n";
            if(command=="echo"+stamp){twinMode=TwinMode::Echo;echoOwn=false;}
            else if(command=="echoown"+stamp){twinMode=TwinMode::Echo;echoOwn=true;if(ownTwin)ownTwin->enable();}   // echo on the own body (controls test)
            else if(command=="peer"+stamp)twinMode=TwinMode::Peer;
            else if(auto ownMask=mod::puppet::parseOwnCommand(command,stamp)){
                // own: the porter's art parts (mask 8: drawn, stable; stretched-polygon artifacts). ownN / ownNN (hex),
                // research only: 1 cover, 2 cover+animation, 4 facial rig (lazy, empty components: 4 hangs the game),
                // 9 = 8 and remove the body's own ArtPartsData (hangs the game); 10 the engine's model swap, 20 the swap
                // then the apply if needed, 40 a read-only report (double.h). game_offsets.md, "Own-body mode".
                dressMask=*ownMask;twinMode=TwinMode::Own;if(ownTwin)ownTwin->enable();
                note(("DOUBLE own dress mask 0x"+[](unsigned m){std::ostringstream o;o<<std::hex<<m;return o.str();}(dressMask)+"\n").c_str());}
            else if(command.rfind("crowd ",0)==0&&command.size()>stamp.size()&&command.compare(command.size()-stamp.size(),stamp.size(),stamp)==0){
                auto n=command.substr(6,command.size()-stamp.size()-6);
                if(n.empty()||n.size()>3||n.find_first_not_of("0123456789")!=std::string::npos){note("CROWD refused: crowd <0..200>\n");return;}
                crowdWanted=std::min<size_t>(200,size_t(std::stoul(n)));note(("CROWD wanted "+std::to_string(crowdWanted)+(crowdBodies?"\n":" (unavailable in this build)\n")).c_str());return;}
            else if(command=="lead"+stamp)twinMode=TwinMode::Lead;
            else if(command=="still"+stamp){twin->walk(false);if(ownTwin)ownTwin->walk(false);note("DOUBLE own (private-room) network for the next acquire\n");return;}
            else if(command=="off"+stamp)twinMode=TwinMode::None;else {note("DOUBLE ignored command for another process\n");return;}
            note(("DOUBLE command "+command.substr(0,command.find(' '))+"\n").c_str());twin->enable();echo.clear();
        }
        std::optional<mod::puppet::Transform> target;double speed=0;uint32_t actions=0;
        auto packed=[](const ds::State& s){return uint32_t(s.flags)|(uint32_t(s.action&31)<<16);};
        auto horizontal=[](const ds::State& s){return std::hypot(s.velocity[0],s.velocity[2]);};
        if(partnerMode()&&cache.remote.visible){target=mod::puppet::fromState(cache.remote.state.position,cache.remote.state.yaw);speed=horizontal(cache.remote.state);actions=packed(cache.remote.state);
            // Riding: the body sits on the seat with the vehicle's pitch and roll, in the game's riding pose.
            if(auto kind=cache.remote.state.vehicle){target->rotation=mod::rotationFromAngles(cache.remote.state.vehicleAngles);actions|=uint32_t(kind)<<mod::puppet::VehicleShift;}}
        // Group play has no partner: `peer` copies the nearest other player the relay shows instead, 2 m to his right (his
        // own body stands where he is). Live gn164: `peer` in group play had nothing to copy and the double stayed away.
        if(twinMode==TwinMode::Peer&&noPartner()){
            const mod::others::Shown* best=nullptr;double bestD=0;
            for(auto& o:othersShown){if(!o.connected||!o.visible||o.render.stale)continue;
                const double d=std::hypot(o.render.state.position[0]-cache.local.position[0],o.render.state.position[2]-cache.local.position[2]);
                if(!best||d<bestD){best=&o;bestD=d;}}
            if(best){auto st=best->render.state;const double y=st.yaw;st.position[0]+=2*std::cos(y);st.position[2]-=2*std::sin(y);
                target=mod::puppet::fromState(st.position,y);speed=horizontal(best->render.state);actions=packed(best->render.state);}
            const uint64_t copied=best?best->id:0;
            if(copied!=peerCopied){peerCopied=copied;
                note(best?("DOUBLE peer in group play: copying the nearest other player, "+best->name+", 2 m to his right\n").c_str():"DOUBLE peer in group play: no other player shown to copy\n");}
        }else peerCopied=~0ull;
        // A partner riding along on this porter's truck (passenger.h): held at the rider's place on this game's own
        // truck, where it is now (his samples come a link delay late: at speed his body would trail behind).
        {bool aboard=target&&partnerMode()&&cache.remote.visible&&(cache.remote.state.flags&ds::Passenger)&&localVehicle.riding&&(localVehicle.kind==ds::Truck||localVehicle.kind==ds::Motorbike)&&localVehicle.at+1500>now;   // (read during this tick: at may be past now)
            // Seated in the cab beside this porter (the driver sits 0.43 m left of the truck's middle, 0.82 m ahead, 1.94 m
            // up: live), in the riding pose: held against the truck's side the body pushed the real truck (live).
            if(aboard&&localVehicle.kind==ds::Truck){auto& v=localVehicle;const double off[3]={0.43,0.82,1.94};
                for(int k=0;k<3;++k)target->position[k]=v.position[k]+off[0]*v.rotation[k]+off[1]*v.rotation[3+k]+off[2]*v.rotation[6+k];
                target->rotation=v.rotation;speed=0;actions=uint32_t(ds::Truck)<<mod::puppet::VehicleShift;}
            // On a bike: behind this porter, from where he sits now, leaning with the bike.
            else if(aboard){auto& v=localVehicle;auto me=mod::puppet::fromState(cache.local.position,cache.local.yaw);
                for(int k=0;k<3;++k)target->position[k]=me.position[k]-mod::passenger::BikeBehind*v.rotation[3+k]+mod::passenger::BikeUp*v.rotation[6+k];
                target->rotation=v.rotation;speed=0;actions=uint32_t(ds::Motorbike)<<mod::puppet::VehicleShift;}
            if(aboard!=partnerAboard){partnerAboard=aboard;std::ostringstream o;
                if(aboard)o<<"BODY the partner rides along on this "<<(localVehicle.kind==ds::Truck?"truck":"bike")<<"\n";
                else o<<"BODY the partner is off this truck (target "<<bool(target)<<" visible "<<cache.remote.visible<<" flag "<<bool(cache.remote.state.flags&ds::Passenger)<<" riding "<<localVehicle.riding<<" kind "<<int(localVehicle.kind)<<" read "<<int64_t(now)-int64_t(localVehicle.at)<<" ms ago)\n";
                note(o.str().c_str());}}
        // The partner's own animation controls (controls.h), taken every tick so that each pulse is given once. While he is
        // down, caught or riding the mod's own poses hold the body instead.
        std::optional<ds::AnimationShown> controlsShown;
        if(core&&core->connected())controlsShown=core->takeAnimation(now);
        bool mirrorOn=config.partnerAnimation&&controlsShown&&target&&partnerMode()&&cache.remote.visible&&!cache.remote.state.vehicle&&!partnerAboard
                      &&!(cache.remote.state.flags&(ds::Down|ds::Caught));
        // A partner who is down lies on his back where he fell (no locomotion underneath).
        if(config.partnerPoses&&target&&partnerMode()&&cache.remote.visible&&!cache.remote.state.vehicle){
            if(cache.remote.state.flags&ds::Down){speed=0;actions=mod::puppet::DeadPoseBit;target=mod::puppet::laidDown(*target);}   // the collapse, laid on his back
            else if(cache.remote.state.flags&ds::Caught){speed=0;actions=mod::puppet::DragPoseBit;}
            else if((cache.remote.state.flags&ds::Rest)&&!mirrorOn&&horizontal(cache.remote.state)<0.3){speed=0;actions=mod::puppet::RestPoseBit;}}
        {bool lay=target&&partnerMode()&&cache.remote.visible&&(cache.remote.state.flags&ds::Down)&&!cache.remote.state.vehicle;
            if(lay&&!config.partnerPoses){target=mod::puppet::laidDown(*target);speed=0;actions&=mod::puppet::FlagCrouchBit;}   // with poses: done above
            if(lay!=partnerLaid){partnerLaid=lay;note(lay?(config.partnerPoses?"BODY laid down: the partner is down (the game's collapse)\n":"BODY laid down: the partner is down\n"):"BODY upright again\n");}}
        if(twinMode==TwinMode::Echo&&cache.available) {
            echo.emplace_back(now,cache.local);
            while(echo.size()>1&&now-echo[1].first>=1000)echo.pop_front();
            if(now-echo.front().first>=1000) {
                auto s=echo.front().second;double y=s.yaw;
                // Game right vector (cos, -sin, 0) in adapter axes (x, up, z).
                s.position[0]+=2*std::cos(y);s.position[2]-=2*std::sin(y);
                target=mod::puppet::fromState(s.position,y);speed=horizontal(s);actions=packed(s);
                // The controls of the same moment; pulses of frames passed over go with the next one shown.
                while(echoControls.size()>1&&now-echoControls[1].first>=1000){auto r=echoControls.front().second.rose;echoControls.pop_front();
                    for(size_t k=0;k<r.size();++k)echoControls.front().second.rose[k]|=r[k];}
                if(config.partnerAnimation&&!echoControls.empty()&&now-echoControls.front().first>=1000){
                    controlsShown=ds::AnimationShown{echoControls.front().second,0,true};echoControls.front().second.rose={};mirrorOn=true;}
            }
        }
        if(twinMode==TwinMode::Lead&&cache.available) {
            // Single-copy view test: the double walks 3 m ahead and 1.5 m right of the porter, in front of the camera.
            auto s=cache.local;double y=s.yaw;
            s.position[0]+=3*std::sin(y)+1.5*std::cos(y);s.position[2]+=3*std::cos(y)-1.5*std::sin(y);
            target=mod::puppet::fromState(s.position,y);speed=horizontal(s);actions=packed(s);
        }
        if(twinMode==TwinMode::None)echo.clear();
        if(twinMode!=TwinMode::Echo){echoControls.clear();echoHave=false;}
        // During a local game event or cutscene the double goes back to the game, so it never appears in one.
        bool event=gameEvent&&gameEvent();
        if(event!=inEvent){inEvent=event;if(!event)eventOverAt=now;note(event?"DOUBLE game event: double handed back\n":"DOUBLE game event over\n");}
        // A partner who is only missing for now (late packets, private room) is hidden, not handed back; a game event
        // or the mode switched off hands the double back.
        const mod::puppet::Transform* goal=(target&&!event)?&*target:nullptr;bool hold=twinMode!=TwinMode::None&&!event;
        // Test toggle: hide the body (kept, not handed back) while the partner's vehicle is drawn.
        if(goal&&rideHideRider&&partnerMode()&&cache.remote.state.vehicle&&ride&&ride->entity()&&ride->kind()==cache.remote.state.vehicle)goal=nullptr;
        // Own body: made (once per world) and driven by its own backend; the resident double is released, never
        // dropped while borrowed. Until the body exists, or if the game refuses to make one, the resident double is used,
        // but not before play has settled after an event, as for a body (below).
        bool useOwn=(twinMode==TwinMode::Own||(twinMode==TwinMode::Echo&&echoOwn))&&own&&ownTwin&&!own->exhausted();
        auto anchor=anchorNow();
        stages.enter("body make",mod::nowUs());
        // Like the other players' bodies, this one borrows the porter's streamed outfit. Retire it before an event
        // can unload that outfit, including while own mode is switched off. Gear and the driver leave before boots
        // and body; never release a driver through a body already removed (issue #10).
        const bool bodyEvent=event||cache.gated;
        const unsigned settleTicks=std::max(mod::others::Bodies::QuietTicks,mod::puppet::OwnBody::RemakeSettleTicks);
        if(bodyEvent)ownQuietTicks=0;
        else if(anchor.entity&&anchor.pose.available&&ownQuietTicks<settleTicks)++ownQuietTicks;
#ifndef MOD_MUTANT_PARTNER_EVENT_BODY
        if(bodyEvent&&own&&own->body()){
#ifndef MOD_MUTANT_PARTNER_EVENT_GEAR
            if(gears)gears->remove(0,anchor.entity);
#endif
#ifndef MOD_MUTANT_PARTNER_EVENT_RELEASE
            if(ownTwin){ownTwin->mirror(nullptr,false);ownTwin->tick(true,nullptr);}
#endif
            if(!anchor.entity||anchor.entity!=ownWorld)own->forget();else own->remove();
            ownEntity=0;
        }
#endif
        bool mayMake=ownQuietTicks>=settleTicks;
#ifdef MOD_MUTANT_PARTNER_EVENT_SETTLE
        mayMake=true;
#endif
        if(useOwn){ownEntity=own->tick(anchor,bodyEvent,mayMake);if(anchor.entity&&anchor.pose.available)ownWorld=anchor.entity;}
        stages.enter("body drive",mod::nowUs());
        {double steer=partnerMode()&&cache.remote.visible?cache.remote.state.steer:0;twin->steering(steer);if(ownTwin)ownTwin->steering(steer);}
        // Continuous controls blended between the two samples around the shown time (controls.h).
        std::optional<ds::Animation> blended;if(mirrorOn&&controlsShown)blended=mod::controls::blend(*controlsShown);
        const ds::Animation* mirrorSample=blended?&*blended:nullptr;bool mirrorFresh=mirrorSample&&controlsShown->fresh;
        partnerHands.clear();if(blended)for(size_t i=0;i<blended->handCount;++i)partnerHands.push_back(mod::carryplace::fromHeld(blended->hands[i]));
        // The partner's wheels (wheels.h), blended towards the next sample when it is for the same model.
        partnerJoints.clear();partnerSkeleton=0;
        if(controlsShown&&controlsShown->animation.jointCount){const auto& a=controlsShown->animation;partnerSkeleton=a.skeleton;
            for(size_t i=0;i<a.jointCount;++i)partnerJoints.push_back(mod::wheels::fromWire(a.joints[i]));
            if(controlsShown->between&&controlsShown->next.jointCount&&controlsShown->next.skeleton==a.skeleton){std::vector<mod::wheels::Joint> next;
                for(size_t i=0;i<controlsShown->next.jointCount;++i)next.push_back(mod::wheels::fromWire(controlsShown->next.joints[i]));
                partnerJoints=mod::wheels::blend(partnerJoints,next,controlsShown->fraction);}}
        // The partner's floating carriers (carts.h): made here by the game's own creator and placed at his body.
        if(config.partnerCart){
#ifdef _WIN32
            if(!cartTried){cartTried=true;try{if(!cargoCreate||!cargoDelete)throw std::runtime_error("cargo create/delete unavailable");cartApi=mod::carts::nativeApi(*sampler,[this](uint32_t hash,const mod::carts::Place& p){mod::puppet::Transform t;t.position=p.position;t.rotation=p.rotation;cargoCreate(hash,t);},[this](uint32_t index){cargoDelete(index);});}catch(const std::exception& e){note((std::string("CART unavailable: ")+e.what()+"\n").c_str());}}
#endif
            // Not while a menu or the pause is up (carts.h frozen): the carts drawn here stay as they are.
            const bool cartsHeld=cartApi&&[&]{const auto u=mod::ui::read(*sampler,sampler->base,cache.available);return cartsHold.held(u.flagsKnown,u.flags|u.next,now);}();
            const bool partnerDrawn=goal&&controlsShown&&partnerMode()&&cache.remote.visible;
            // The partner hidden for a moment (carts.h Absence): his carts stay as they are.
            if(cartApi&&!cartsHeld&&!(partnerCartAbsent.keep(partnerDrawn,now)&&cartDisplay.count())){std::vector<mod::carts::Place> places;
                if(partnerDrawn)
                    for(size_t i=0;i<controlsShown->animation.cartCount;++i)places.push_back(mod::carts::place(controlsShown->animation.carts[i],goal->position));
                // A copy this porter attached is the partner's, not his: it goes, and a new one is made at the partner.
                if(cartDisplay.count()){auto shown=cartDisplay.ids();
                    for(auto& c:mod::carts::read(*sampler,sampler->base))if(c.attached&&shown.count(c.id)){cartApi->remove(c.id);note("CART this porter took the partner's cart: removed, made again at the partner\n");}}
                stages.enter("carts show",mod::nowUs());cartDisplay.show(places,*cartApi,now);
                if(cartDisplay.count()!=partnerCartsNoted){partnerCartsNoted=cartDisplay.count();note(("CART the partner's floating carriers here: "+std::to_string(partnerCartsNoted)+"\n").c_str());}}}
        if(mirrorSample&&!animationNoted){animationNoted=true;note("BODY moves with the partner's own animation controls\n");}
        if(mirrorSample)++animationShown;
        if(useOwn&&ownEntity){
            twin->mirror(nullptr,false);ownTwin->mirror(mirrorSample,mirrorFresh);
            twin->tick(true,nullptr);ownTwin->tick(true,goal,speed,actions,hold);
        }
        else{
            // The resident double is the game's own for the event, and the game is still putting it back when the event's
            // flag drops: shown at that moment, its next update crashed a host's game 20 ms after the scene that leaves the
            // private room before order 4 (2026-11-30). It stays with the game until play has settled.
            bool settled=mayMake;
#ifdef MOD_MUTANT_PARTNER_EVENT_STANDIN
            settled=true;
#endif
            twin->mirror(mirrorSample,mirrorFresh);if(ownTwin)ownTwin->mirror(nullptr,false);
            twin->tick(true,settled?goal:nullptr,speed,actions,hold&&settled);if(ownTwin)ownTwin->tick(true,nullptr);}
        stages.enter("crowd",mod::nowUs());
        if(crowdBodies)crowdBodies->event(event||cache.gated);
        tickCrowd(anchor,goal,mirrorSample,mirrorFresh,goal?speed:0,goal?actions:0,now);
        stages.enter("others",mod::nowUs());
        tickOthers(anchor,event,now);tickRepGuard(now);
        twin->mirror(nullptr,false);if(ownTwin)ownTwin->mirror(nullptr,false);   // the sample lives only for this tick
        stages.enter("gear",mod::nowUs());
        repWatch=useOwn?ownEntity:0;
        quietBodyInventory(useOwn?ownEntity:0,now);
        if(useOwn&&ownEntity)linkBodyUpdate(ownEntity,anchor.entity);
        tickGear(useOwn?ownEntity:0,anchor,now);
        stages.enter("stack",mod::nowUs());
        tickStack(useOwn?ownEntity:0,anchor);
        stages.enter("tag",mod::nowUs());
        signalBody=useOwn?ownEntity:0;
        tickTag(useOwn?ownEntity:0,anchor);
        stages.enter("ride",mod::nowUs());
        tickRide(anchor,now);
    }

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
