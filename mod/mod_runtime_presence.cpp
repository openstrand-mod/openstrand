#include "runtime.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    void Runtime::othersStart(uint64_t self,mod::others::Link link){
        if(!config.others||!self)return;
        mod::others::Settings s;s.self=self;s.session=config.session;s.cap=config.others;s.build=mod::WireBuild;s.nickname=config.nickname;
        s.gear=config.othersGear;s.carry=config.othersCarry!=0;   // what is only shown; everything else of theirs is dropped
        auto made=std::make_unique<mod::others::Others>(s,std::move(link),[]{return nonce();},[this](const std::string& row){note(row.c_str());});
        pairs=made.get();others=std::move(made);
        note(("OTHERS ready: up to "+std::to_string(config.others)+" other players"+(otherBodies?"\n":" (no bodies in this build)\n")).c_str());
    }
    void Runtime::crowdStart(uint64_t self,ds::broadcast::Client::Send send){
        if(!config.others||!self)return;
        mod::others::Settings s;s.self=self;s.session=config.session;s.cap=config.others;s.build=mod::WireBuild;s.nickname=config.nickname;
        s.gear=config.othersGear;s.carry=config.othersCarry!=0;
        ds::broadcast::ClientConfig c;c.soloPresence=config.playerStats;c.token=config.relayKey;c.nickname=ds::relay::nicknameText(config.nickname)?config.nickname:std::string();
        c.helloMs=mod::activeTimers().relayHelloMs;c.silentMs=mod::activeTimers().relaySilentMs;
        c.show=config.showOthers=="nobody"?ds::broadcast::Show::Nobody:config.showOthers=="friends"?ds::broadcast::Show::Friends:ds::broadcast::Show::Everyone;
        auto made=std::make_unique<mod::crowd::Crowd>(s,c,std::move(send),[this](const std::string& row){note(row.c_str());});
        crowd=made.get();others=std::move(made);
        note(("OTHERS ready (broadcast): up to "+std::to_string(config.others)+" other players"+(otherBodies?"\n":" (no bodies in this build)\n")).c_str());
    }
    void Runtime::othersStop(){if(!others)return;others->clear(mod::nowMs());pairs=nullptr;crowd=nullptr;others.reset();fights.reset();storyBoss.reset();note("OTHERS stopped\n");}
    void Runtime::othersEntered(uint64_t id,uint64_t now){if(pairs)pairs->entered(id,now);}
    void Runtime::othersLeft(uint64_t id,uint64_t now){if(pairs)pairs->left(id,now);}
    void Runtime::othersReceived(uint64_t from,const uint8_t* data,size_t size,uint64_t now){
        if(pairs){auto e=pairs->received(from,data,size,now);if(e!=ds::Error::None)othersLastError=e;}
#ifdef MOD_MUTANT_OTHERS_TO_PARTNER
        if(size==ds::WireSize&&pending.size()<256)pending.push_back({mod::nowUs(),now,std::vector<uint8_t>(data,data+size),size});   // mutant: one route for everybody
#endif
    }
    bool Runtime::broadcastMode() const {
#ifndef MOD_MUTANT_RELAY_MODE
        return config.relayMode=="broadcast";
#else
        return false;
#endif
    }
    bool Runtime::relayWanted() const {
#ifndef MOD_MUTANT_OTHERS_NO_RELAY
        return !config.relay.empty()&&config.others;
#else
        return config.others!=0;
#endif
    }
    void Runtime::relayStart(){
        if(!relayWanted())return;
#ifdef MOD_FAKE_NETWORK
        if(broadcastMode()){crowdStart(config.playerId?config.playerId:1,[this](const uint8_t* d,size_t n){++relayOut;if(relayOutgoing.size()<4096)relayOutgoing.emplace_back(d,d+n);});return;}
        mod::others::Link link;link.send=[this](uint64_t to2,const uint8_t* d,size_t n){++relayOut;if(othersOutgoing.size()<4096)othersOutgoing.push_back({to2,std::vector<uint8_t>(d,d+n)});};
        othersStart(config.playerId?config.playerId:1,std::move(link));
#else
        relaySocket=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(relaySocket==INVALID_SOCKET)throw std::runtime_error("relay UDP socket failed");
        sockaddr_in to{};to.sin_family=AF_INET;to.sin_port=htons(config.relayPort);to.sin_addr.s_addr=htonl(config.relayAddress);
        // Connected: the socket takes datagrams from the relay's address and port only, and is bound to the route to it.
        if(connect(relaySocket,reinterpret_cast<sockaddr*>(&to),sizeof(to)))throw std::runtime_error("relay address unreachable");
#ifdef _WIN32
        u_long nonblock=1;if(ioctlsocket(relaySocket,FIONBIO,&nonblock))throw std::runtime_error("nonblocking relay UDP failed");
#else
        if(fcntl(relaySocket,F_SETFL,O_NONBLOCK)<0)throw std::runtime_error("nonblocking relay UDP failed");
#endif
        if(broadcastMode()){
            crowdStart(config.playerId,[this](const uint8_t* d,size_t n){++relayOut;::send(relaySocket,reinterpret_cast<const char*>(d),int(n),0);});
            note(("RELAY "+config.relay+" as player "+std::to_string(config.playerId)+" (broadcast)\n").c_str());return;}
        ds::relay::ClientConfig rc;rc.id=config.playerId;rc.token=config.relayKey;rc.nickname=ds::relay::nicknameText(config.nickname)?config.nickname:std::string();
        rc.helloMs=mod::activeTimers().relayHelloMs;rc.silentMs=mod::activeTimers().relaySilentMs;
        relayClient=std::make_unique<ds::relay::Client>(rc,[this](const uint8_t* d,size_t n){::send(relaySocket,reinterpret_cast<const char*>(d),int(n),0);});
        mod::others::Link link;link.send=[this](uint64_t to2,const uint8_t* d,size_t n){if(relayClient&&relayClient->sendTo(to2,d,n))++relayOut;};
        othersStart(config.playerId,std::move(link));
        note(("RELAY "+config.relay+" as player "+std::to_string(config.playerId)+"\n").c_str());
#endif
    }
    void Runtime::crowdPoll(uint64_t now){
#ifndef MOD_FAKE_NETWORK
        for(unsigned budget=0;budget<256;++budget){
            char raw[2048];int n=recv(relaySocket,raw,sizeof(raw),0);if(n<=0)break;
            ++relayIn;crowd->receive(reinterpret_cast<const uint8_t*>(raw),size_t(n),now);
        }
#endif
        auto& client=crowd->client();
        if(client.online()!=relayOnline){relayOnline=client.online();
            note(relayOnline?"RELAY online (broadcast)\n":client.refusal()==ds::broadcast::Refusal::Build?"RELAY refused this player: the server wants another build\n"
                :client.refusal()!=ds::broadcast::Refusal::None?"RELAY refused this player\n":"RELAY offline: everybody near has left\n");}
        if(now-relayNotedAt>=mod::activeTimers().relayStatusLogMs){relayNotedAt=now;auto& k=client.counters();std::ostringstream o;
            o<<"RELAY broadcast "<<(relayOnline?"online":"offline")<<" near "<<client.nearby().size()<<" taken "<<crowd->size()<<" in "<<k.received<<" ("<<k.receivedBytes<<" bytes) out "<<k.sent<<" ("<<k.sentBytes
             <<" bytes) frames "<<k.frames<<" accepted "<<k.accepted<<" refused "<<k.refused<<" unknown "<<k.unknown<<" malformed "<<crowd->counters().malformed<<" fetches "<<k.fetches
             <<" clock offset "<<std::llround(client.offsetMs())<<" ms rtt "<<std::llround(client.rttMs())<<" ms";   // llround: a 32-bit long (Windows) overflowed to its minimum
            if(client.welcome().otherBuild)o<<" near with another build "<<client.welcome().otherBuild;
            o<<"\n";note(o.str().c_str());}
    }
    void Runtime::relayPoll(uint64_t now){
        if(crowd){crowdPoll(now);return;}
#ifndef MOD_FAKE_NETWORK
        if(!relayClient)return;
        // Where this porter is: the relay decides from it who is near. No place while there is no pose (loading, cutscene).
        if(cache.available&&!cache.gated)relayClient->setPosition({{cache.local.position[0],cache.local.position[1],cache.local.position[2]}},gameArea);
        else relayClient->clearPosition();
        relayClient->tick(now);
        for(unsigned budget=0;budget<256;++budget){
            char raw[2048];int n=recv(relaySocket,raw,sizeof(raw),0);if(n<=0)break;
            uint64_t from=0;const uint8_t* payload=nullptr;size_t size=0;
            if(relayClient->receive(reinterpret_cast<const uint8_t*>(raw),size_t(n),now,from,payload,size)){++relayIn;othersReceived(from,payload,size,now);}
        }
        for(auto& e:relayClient->takeEvents()){if(e.enter)othersEntered(e.id,now);else othersLeft(e.id,now);}
        if(relayClient->online()!=relayOnline){relayOnline=relayClient->online();
            note(relayOnline?"RELAY online\n":relayClient->refusal()!=ds::relay::Refusal::None?"RELAY refused this player\n":"RELAY offline: everybody near has left\n");}
        if(now-relayNotedAt>=mod::activeTimers().relayStatusLogMs){relayNotedAt=now;std::ostringstream o;o<<"RELAY "<<(relayOnline?"online":"offline")<<" near "<<relayClient->nearby().size()<<" in "<<relayIn<<" out "<<relayOut;
            if(others){auto& k=others->counters();o<<" accepted "<<k.accepted<<" refused "<<k.refused<<" unknown "<<k.unknown<<" malformed "<<k.malformed<<" other build "<<k.foreignBuild<<" other kind "<<k.kind
                <<" last refusal \""<<ds::reason(othersLastError)<<"\"";}
            o<<"\n";note(o.str().c_str());}
#else
        (void)now;
#endif
    }
    void Runtime::relayStop(){
        if(crowd){try{crowd->bye();}catch(...){}}
#ifndef MOD_FAKE_NETWORK
        if(relayClient){try{relayClient->bye();}catch(...){}relayClient.reset();}
        if(relaySocket!=INVALID_SOCKET){closesocket(relaySocket);relaySocket=INVALID_SOCKET;}
#endif
    }
    bool Runtime::perfCallsUsable(){
        if(perfChecked)return perfUsable;perfChecked=true;
#ifdef _WIN32
        static const uint8_t rate[13]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x0f,0xb6,0xfa};
        static const uint8_t shadow[9]={0x48,0x85,0xc9,0x0f,0x84,0x91,0x00,0x00,0x00};
        static const uint8_t minLod[14]={0x3b,0x91,0xa0,0x01,0,0,0x74,0x10,0x89,0x91,0xa0,0x01,0,0};
        static const uint8_t pbd[9]={0x48,0x85,0xc9,0x74,0x10,0xc5,0xf8,0x57,0xc0};
        uint8_t a[13]{},b[9]{},c[14]{},d[9]{};
        perfUsable=sampler&&sampler->read(sampler->base+0x235f5a0,a,13)&&sampler->read(sampler->base+0x234cfa0,b,9)&&!std::memcmp(a,rate,13)&&!std::memcmp(b,shadow,9)
            &&sampler->read(sampler->base+0x237c930,c,14)&&sampler->read(sampler->base+0x239f5a0,d,9)&&!std::memcmp(c,minLod,14)&&!std::memcmp(d,pbd,9);
#endif
        if(!perfUsable)note("PERF body rate, shadow and cloth calls unavailable: the functions differ (far bodies keep their shadows and cloth)\n");
        return perfUsable;}
    void Runtime::bodyLodTick(const mod::puppet::Anchor& anchor){
        std::vector<mod::bodylod::Body> bodies;bodies.reserve(othersPlan.wants.size());
        for(auto& w:othersPlan.wants){mod::bodylod::Body b;b.key=w.key;if(w.goal)b.at=w.goal->position;bodies.push_back(b);}
        std::optional<std::array<double,3>> here;if(anchor.pose.available)here=mod::puppet::transform(anchor.pose).position;
        mod::bodylod::Settings s;s.detailMetres=config.bodyDetailMetres;s.hideMetres=perfHideMetres>0?perfHideMetres:double(config.bodyHideMetres);
        bodyLod.tick(bodies,here?&*here:nullptr,s);
        perfHidden=0;
        const uint64_t keepWatched=spectator&&spectator->active()?spectator->target():0;
        for(auto& w:othersPlan.wants)if(w.goal&&!w.freeze&&w.key!=keepWatched&&bodyLod.hidden(w.key)){w.goal=nullptr;w.sample=nullptr;++perfHidden;}
    }
    void Runtime::perfBodies(const mod::puppet::Anchor& anchor,uint64_t now){
        const bool lab=perfRate!=9||perfShadow!=9||perfMinLod!=99||perfPbd!=999;
        if((!lab&&!config.bodyDetailMetres&&perfApplied.empty())||!otherBodies||!perfCallsUsable())return;
#ifdef _WIN32
        std::optional<std::array<double,3>> here;if(anchor.pose.available)here=mod::puppet::transform(anchor.pose).position;
        std::set<uint64_t> seen;size_t slowed=0;
        for(auto& w:othersPlan.wants){
            const uint64_t e=otherBodies->entity(w.key);if(!e)continue;seen.insert(e);if(!w.goal)continue;   // hidden: kept as it is, own values remembered
            bool distant=perfFarMetres<=0;if(!distant&&here){double dx=w.goal->position[0]-(*here)[0],dy=w.goal->position[1]-(*here)[1],dz=w.goal->position[2]-(*here)[2];distant=dx*dx+dy*dy+dz*dz>perfFarMetres*perfFarMetres;}
            auto [it,fresh]=perfApplied.try_emplace(e);auto& a=it->second;
            if(fresh){uint8_t r=0;if(!sampler->read(e+0x204,&r,1)||r>6){perfApplied.erase(it);continue;}a.ownRate=r;}
            const uint8_t rate=distant&&perfRate<=6?perfRate:a.ownRate;
            if(rate!=a.rate){reinterpret_cast<void(*)(uint64_t,uint8_t)>(sampler->base+0x235f5a0)(e,rate);a.rate=rate;}
            if(rate!=a.ownRate)++slowed;
            {const uint32_t want=distant&&perfMinLod<99?perfMinLod:0;uint64_t r=0,back=0;
             if(want!=a.minLod&&sampler->read(e+0x60,&r,8)&&r&&sampler->read(r+0x80,&back,8)&&back==e){reinterpret_cast<void(*)(uint64_t,uint32_t)>(sampler->base+0x237c930)(r,want);a.minLod=want;}}
            // Shadow and cloth: the policy's, the lab's switches over it.
            const auto look=mod::bodylod::look(bodyLod.state(w.key),mod::bodylod::Lab{perfShadow,perfPbd},distant);
            uint64_t m=0;std::optional<float> cloth;
            if(sampler->read(e+0xb8,&m,8)&&m){float v=0;if(sampler->read(m+0x384,&v,4))cloth=v;}
            const auto change=a.look.step(look,cloth);
            if(change.shadow)reinterpret_cast<void(*)(uint64_t,bool,bool)>(sampler->base+0x234cfa0)(e,*change.shadow,true);
            if(change.cloth&&m)reinterpret_cast<void(*)(uint64_t,float)>(sampler->base+0x239f5a0)(m,*change.cloth);
        }
        for(auto it=perfApplied.begin();it!=perfApplied.end();)if(seen.count(it->first))++it;else it=perfApplied.erase(it);
        const std::array<size_t,3> counts{{seen.size(),bodyLod.reduced(),perfHidden}};
        if(lab?now-perfNotedAt>=10000:(counts!=perfNoted&&now-perfNotedAt>=10000)){perfNotedAt=now;perfNoted=counts;std::ostringstream o;
            o<<"BODIES "<<counts[0]<<", beyond "<<config.bodyDetailMetres<<" m without shadow and cloth "<<counts[1]<<", hidden beyond "<<(perfHideMetres>0?perfHideMetres:double(config.bodyHideMetres))<<" m "<<counts[2];
            if(lab){o<<"; lab: slowed "<<slowed<<" rate "<<int(perfRate)<<" shadow "<<int(perfShadow)<<" far "<<perfFarMetres<<" m min lod "<<perfMinLod<<" cloth "<<perfPbd<<"%";
                if(!perfApplied.empty()&&perfApplied.begin()->second.look.ownCloth())o<<" (first body's cloth multiplier was "<<*perfApplied.begin()->second.look.ownCloth()<<")";}
            o<<"\n";note(o.str().c_str());}
#else
        (void)anchor;(void)now;
#endif
    }
    void Runtime::tickRepTrace(const mod::puppet::Anchor& anchor,uint64_t now){
        if(!reptraceWanted||!sampler)return;
        if(!mod::reptrace::installed()){try{mod::reptrace::install(*sampler);note("REPTRACE on\n");}catch(const std::exception& e){note((std::string("REPTRACE unavailable: ")+e.what()+"\n").c_str());reptraceWanted=false;return;}}
        std::vector<uint64_t> es;if(otherBodies)for(auto& w:othersPlan.wants)if(auto e=otherBodies->entity(w.key))es.push_back(e);
        if(ownEntity)es.push_back(ownEntity);   // the partner's body
        uint64_t r=0;if(anchor.entity)sampler->read(anchor.entity+0x60,&r,8);
        mod::reptrace::watch(es,r);
        if(now<reptraceNotedAt+10000)return;reptraceNotedAt=now;
        auto all=mod::reptrace::stacks();uint64_t sum=0;for(auto& s:all)sum+=s.count;
        note(("REPTRACE body updates seen "+std::to_string(mod::reptrace::bodyUpdateCalls())+", appends during them "+std::to_string(mod::reptrace::appendsFromBodies())+"; appends "+std::to_string(mod::reptrace::appends())+", from bodies into others' queues "+std::to_string(sum)+" ("+std::to_string(all.size())+" stacks, "+std::to_string(es.size())+" bodies)\n").c_str());
        for(auto& s:all){uint64_t key=0;for(auto a:s.at)key=key*31+a;auto& seen=reptraceSeen[key];if(seen==s.count)continue;seen=s.count;
            std::ostringstream o;o<<"REPTRACE stack x"<<s.count<<(s.porter?" into THIS PORTER's queue":" into another entity's queue")<<":";
            for(auto a:s.at)if(a)o<<" 0x"<<std::hex<<a<<std::dec;o<<"\n";note(o.str().c_str());}
    }
    void Runtime::tickRepGuard(uint64_t now){
        if(!config.bodyRepGuard||!sampler)return;
        std::vector<uint64_t> es;
        if(otherBodies)for(auto& w:othersPlan.wants)if(auto e=otherBodies->entity(w.key))es.push_back(e);
        if(crowdBodies)for(size_t i=0;i<crowdBodies->size()&&i<64;++i)if(auto e=crowdBodies->entity(i))es.push_back(e);
        if(ownEntity)es.push_back(ownEntity);
        mod::repguard::bodies(es);
        if(!repGuardTried){repGuardTried=true;   // before any body's first update
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
            try{mod::repguard::install(*sampler);note("BODY guard on: bodies never run the inventory display for this porter's cargo\n");}catch(const std::exception& e){note((std::string("BODY guard unavailable: ")+e.what()+"\n").c_str());}
#endif
        }
        if(mod::repguard::installed()&&now>=repGuardNotedAt+60000){repGuardNotedAt=now;note(("BODY guard: "+std::to_string(mod::repguard::skipped())+" cargo display updates skipped on "+std::to_string(es.size())+" bodies\n").c_str());}
    }
    void Runtime::tickOthers(const mod::puppet::Anchor& anchor,bool event,uint64_t now){
        tickRepTrace(anchor,now);
        othersShown.clear();
        if(!otherBodies||(!others&&!otherBodies->size()))return;
        if(others)othersShown=others->frame(now);
        carryPlaceBody();   // group_carry: the carried player's body at this porter's back
        // A game event (a delivery, a cutscene, the story's private room) can swap this porter's outfit, and the game then
        // unloads the old set under the bodies made from it: every game crashed at the end of order 2's delivery
        // (2026-11-30). So nobody has a body while one is on: they leave as a player who left does (gear first), and are
        // made again once play has settled (others.cpp).
        static const std::vector<mod::others::Shown> nobody;
#ifndef MOD_MUTANT_OTHERS_EVENT_BODIES
        othersAway=event&&!photoGuard.paused();
        const auto& shown=othersAway?nobody:othersShown;
#else
        const auto& shown=othersShown;
#endif
#ifndef MOD_MUTANT_PHOTO_HIDES
        const bool show=!event||photoGuard.paused();
#else
        const bool show=!event;
#endif
        mod::others::plan(shown,show,config.partnerPoses,config.partnerAnimation,othersPlan);
#ifndef MOD_MUTANT_DEATH_POSE_OFF
        // Not while this game loads or plays a cutscene: nobody is shown then, not even a player dying in his own event.
        if(config.othersDeathPose&&!photoGuard.paused())
            deathPose.apply(othersShown,show&&!cache.gated,config.partnerPoses,now,othersPlan,[this](uint64_t id,mod::deathpose::Stage st){
                note(("DEATH player "+std::to_string(id)+" "+mod::deathpose::stageName(st)+"\n").c_str());});
#endif
        // A player who left while the body wears gear copies: the copies' removal is queued now, the body's next tick.
#ifndef MOD_MUTANT_OTHERS_UNDRESSED
        if(gears){auto gone=mod::others::undress(shown,gears->keys(),othersPlan);
#ifndef MOD_MUTANT_PHOTO_HIDES
            photoGuard.protectUndress(gone,now);
#endif
            for(auto key:gone)gears->remove(key,anchor.entity);}
#endif
#ifndef MOD_MUTANT_PHOTO_HIDES
        photoGuard.apply(shown,now,othersPlan);
#endif
        bodyLodTick(anchor);
#ifndef MOD_MUTANT_SPECTATE_GONE
        if(spectator&&spectator->active()){
            std::vector<uint64_t> liveKeys;liveKeys.reserve(othersPlan.wants.size());
            for(auto& w:othersPlan.wants)if(w.goal)liveKeys.push_back(w.key);
            spectator->beforeRemove(liveKeys);
            spectatingNow.store(spectator->active(),std::memory_order_relaxed);
        }
#endif
        // Photo Mode sets the game's event flag too, and the menu makes the porter unreadable (gated), but it keeps the
        // bodies (frozen, as above): they leave for an event or a load only when it is not the pause of Photo Mode (the
        // freeze would otherwise take them away at once).
        otherBodies->drive(othersPlan.wants,anchor,now,(event||cache.gated)&&!photoGuard.paused());
        perfBodies(anchor,now);
        if(!photoGuard.paused()){
            tickOtherVehicles(anchor,event,now);
            tickOtherCarts(event,now);
        }
        std::array<size_t,4> state{{othersShown.size(),others?others->connected():0,otherBodies->made(),otherBodies->driving()}};
        if(state!=othersNoted&&now-othersNotedAt>=2000){othersNoted=state;othersNotedAt=now;std::ostringstream o;
            o<<"OTHERS near "<<state[0]<<" connected "<<state[1]<<" bodies made "<<state[2]<<" shown "<<state[3]<<"\n";note(o.str().c_str());}
    }
    std::vector<mod::gear::Node> Runtime::gearNodes(uint64_t porter) {
#ifdef MOD_FAKE_NETWORK
        std::vector<mod::gear::Node> out;if(!porter)return out;unsigned worn=fakeGear.load();
        auto piece=[&](uint64_t entity,uint64_t vtable,uint64_t mover,const char* helper,bool visible){
            mod::gear::Node n;n.entity=entity;n.vtable=sampler->base+vtable;n.moverVtable=sampler->base+mover;n.helper=helper;n.flags=visible?mod::gear::FlagVisible:0;out.push_back(n);};
        piece(0x7001,mod::gear::BackpackVtable,mod::gear::BackpackMoverVtable,"HLP_Backpack",worn&1);
        piece(0x7002,mod::gear::EntityVtable,mod::gear::HelperMoverVtable,"HLP_Hcuf",worn&2);
        piece(0x7003,mod::gear::WeaponVtable,mod::gear::HelperMoverVtable,"HLP_WeaponHolster",worn&4);   // a weapon (others_weapon), shown with bit 2
        return out;
#else
        return mod::gear::snapshot(*sampler,porter);
#endif
    }
    std::optional<mod::gear::Site> Runtime::gearSite(uint64_t body) {
        auto pose=mod::puppet::readEntityPose(*sampler,body);if(!(pose.available&&pose.coherent))return std::nullopt;
        mod::gear::Site site;uint64_t flags=0;site.shown=sampler->read(body+mod::gear::Flags,&flags,8)&&(flags&mod::gear::FlagVisible);
        site.at=mod::puppet::transform(pose);return site;
    }
    void Runtime::makeGears(mod::gear::Api api) {
        gears=std::make_unique<mod::gear::Mirrors>(std::move(api),[this](uint64_t body){return gearSite(body);},[this]{return gearNodes(gearPorter);},
            sampler->base,[this](const std::string& row){note(row.c_str());});
        gears->weaponAt(config.othersWeapon);   // lab others_weapon: where a weapon a player's set names hangs ("" off)
    }
    mod::Pose Runtime::packPose(uint64_t pack,uint64_t body) {
#ifdef MOD_FAKE_NETWORK
        (void)pack;return mod::puppet::readEntityPose(*sampler,body);
#else
        (void)body;return mod::puppet::readEntityPose(*sampler,pack);
#endif
    }
    void Runtime::needOrderCaseCreate(){
        if(orderCaseTried||!sampler)return;
        orderCaseTried=true;try{orderCaseCreate=mod::orderload::nativeCreate(*sampler);}catch(const std::exception& e){note((std::string("ORDERLOAD unavailable: ")+e.what()+"\n").c_str());}}
    void Runtime::tickCargo(uint64_t now) {
        // Watch the world even while the partner is away: what is placed or taken meanwhile is queued by the core and
        // sent when the partner connects (the core keeps undelivered events across reconnects).
        if(!core)return;
        // Shared ids below 2^53 (a wire t-field): 32 random bits above a 20-bit counter.
        if(!cargoIdsSet){cargoSync.setIdBase((nonce()>>32)<<20);cargoIdsSet=true;}
        auto incoming=core->takeCargo();
        bool coop=partnerMode()&&cargoCreate&&cargoManagerSlot;
        for(auto& e:incoming) {
            if(e.type==mod::carry::WireType){if(config.carryVisual)carry.incoming(e,carrySink);continue;}
            if(e.type==mod::carryplace::WireType){                                       // where the partner's cases sit (tickStack)
                if(config.carryVisual)if(auto list=placeRx.feed(e)){placeShown=std::move(*list);note(("CARRY the partner's "+std::to_string(placeShown->size())+" cases have their places\n").c_str());}
                continue;}   // ds3: tickCarry
            if(e.type==mod::carryplace::CartWireType){                                   // the cases on the partner's cart (tickStack)
                if(config.partnerCart)if(auto list=cartPlaceRx.feed(e)){cartPlaceShown=std::move(*list);note(("CART the partner's cart carries "+std::to_string(cartPlaceShown->size())+" cases\n").c_str());}
                continue;}
            if(e.type==3){structIn.push_back(e);continue;}   // a structure (tickStructures)
            if(e.type==mod::enemies::WireType){enemyIn.push_back(e);continue;}
            if(e.type==mod::bts::WireType){btIn.push_back(e);continue;}
            if(e.type==mod::roads::WireType){roadIn.push_back(e);continue;}
            if(e.type==mod::voidout::WireType){voidIn.push_back(e);continue;}            // a voidout crater (tickVoidouts)
            if(e.type==LevelWire){levelIn.push_back(e);continue;}                      // a structure reached a level (tickStructures)             // road news (tickRoads)                // BT news (tickBts)   // a MULE went down (tickEnemies)
            if(e.type==mod::orders::WireType){orderIn.push_back(e);continue;}    // an order changed (tickOrders)
            if(e.type==mod::orderload::WireType){                                // the next placement is an order's case
                loadTag.reset();
                if(config.shareOrderLoad){loadTag=mod::orderload::decode({e.item,e.ref,e.position});if(!loadTag)note("ORDERLOAD a case's tag was refused (not a standard order's case)\n");}
                continue;}
            if(e.type==mod::rewards::WireType){rewardIn.push_back(e);continue;}  // a facility's connection total (tickRewards)
            if(e.type==mod::story::WireType){storyIn.push_back(e);continue;}     // story resync news (tickStory)
            if(e.type==5){pingIn.push_back(e);continue;}     // a ping (tickMarkers, marker.h)
            if(e.type==mod::signals::EventWireType){signalIn.push_back(e);continue;}   // a shout or a scan (tickSignals)
            if(e.type==mod::signals::VitalsWireType){if(!vitalsRx.feed(e))note("SIGNAL vitals refused: malformed\n");continue;}
            if(e.type==mod::likes::WireType){likeIn.push_back(e);continue;}   // a like (tickLikes, likes.h)
            if(e.type==mod::nametag::WireType){if(auto n=nameRx.feed(e)){partnerName=*n;note(("TAG partner name "+std::to_string(n->size())+" bytes\n").c_str());}continue;}   // nametag.h
            if(e.type==mod::outfit::WireType){               // the partner's art parts (tickGear, outfit.h)
                if(auto p=mod::outfit::decode(e)){if(!partnerParts||*partnerParts!=*p)note(("OUTFIT the partner wears "+std::to_string(__builtin_popcountll(p->enabled))+" of "+std::to_string(p->count)+" parts\n").c_str());partnerParts=*p;}
                continue;
            }
            if(e.type==mod::gear::GearWireType){             // the gear the partner shows (tickGear, gear.h)
                if(auto s=wornRx.feed(e)){bool changed=!partnerWorn||*partnerWorn!=*s;partnerWorn=*s;
                    if(changed)note(("GEAR the partner shows "+std::to_string(s->size())+" pieces\n").c_str());}
                continue;
            }
            if(!coop){note("CARGO partner event ignored (not in peer mode)\n");continue;}
            if(e.type==4) {   // the partner dismantled a structure: by ref, or by type and place when the ref is unknown here
                if(netCopies.known(e.ref))netCopies.dismantled(e.ref,now);
                else if(auto net=mod::structures::netVariant(uint8_t(e.item)))netCopies.dismantledAt(*net,{e.position[0],e.position[2],e.position[1]},now);
                continue;
            }
            if(e.type==2) {
                // The partner picked up (or used) a shared item: remove our copy if it lies in the world here.
                std::array<double,3> at{e.position[0],e.position[2],e.position[1]};   // adapter -> game axes
                if(orderLoads.cancel(e.ref)){note(("ORDERLOAD the partner took case "+std::to_string(e.ref)+" back before it was made here\n").c_str());continue;}
                auto index=cargoSync.partnerTook(e.ref,e.item,at);std::ostringstream o;
                if(index&&cargoDelete){cargoDelete(*index);++cargoRemoved;o<<"CARGO partner took "<<e.ref<<": removed record "<<*index<<"\n";}
                else o<<"CARGO partner took "<<e.ref<<": nothing to remove here\n";
                note(o.str().c_str());continue;
            }
            if(e.type!=1){note("CARGO unknown partner event type ignored\n");continue;}
            auto t=mod::puppet::fromState(e.position,e.yaw);
            if(auto tag=std::exchange(loadTag,std::nullopt);tag&&mod::orderload::belongs(*tag,e.ref)){
                // An order's case: made by tickCargo's look below once this game holds no record of that unit.
                mod::orderload::Case c;c.tag=*tag;c.name=e.item;c.id=e.ref;c.position=t.position;c.rotation=t.rotation;orderLoads.want(c,now);
                std::ostringstream o;o<<"ORDERLOAD partner put down unit "<<int(tag->unit)<<" of "<<std::hex<<tag->mission<<std::dec<<" ref "<<e.ref<<" at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<"\n";note(o.str().c_str());
                continue;}
            cargoSync.expect({e.item,t.position,e.ref},now);cargoCreate(e.item,t);++cargoMade;
            std::ostringstream o;o<<"CARGO created partner item "<<e.item<<" ref "<<e.ref<<" at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<"\n";note(o.str().c_str());
        }
        if(!coop||now-cargoReadAt<250)return;
        cargoReadAt=now;uint64_t manager=0;if(!sampler->read(cargoManagerSlot,&manager,8))return;
        auto anchor=anchorNow();if(!anchor.entity||!anchor.pose.available)return;
        bool full=!cargoFullAt||now-cargoFullAt>=mod::activeTimers().cargoFullScanMs;auto scanStart=mod::nowUs();
        auto records=mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,full?mod::cargo::MaxRecords:cargoLimit);if(records.empty())return;
        if(full){auto limit=mod::cargo::scanLimit(records);
            if(!cargoFullAt||limit!=cargoLimit){std::ostringstream o;o<<"CARGO full scan: "<<records.size()<<" records in use, quick scans to "<<limit
                <<", took "<<(mod::nowUs()-scanStart)/1000.<<" ms\n";note(o.str().c_str());}
            cargoFullAt=now;cargoLimit=limit;}
        std::set<uint64_t> deliveredUnits;   // share_order_load: the units this game counts as delivered (their handles)
        if(config.shareOrderLoad){
            for(auto& u:mod::orders::readUnits(*sampler,sampler->base))if(u.state==mod::orders::Delivered)deliveredUnits.insert(mod::orderload::handle(u.mission,u.unit));
            // The cargo this game made for an order it took on for the partner goes (never from the porter) ...
            unsigned left=0;
            for(auto index:orderLoads.strip(records,now,&left))if(cargoDelete){cargoDelete(index);++loadStripped;
                note(("ORDERLOAD removed this game's own case of the partner's order (record "+std::to_string(index)+")\n").c_str());}
            if(left!=loadLeftNoted){loadLeftNoted=left;if(left)note(("ORDERLOAD "+std::to_string(left)+" own case(s) of the partner's order are not in the world here: left alone\n").c_str());}
            // ... and the cases the partner put down are made, each once no record of its unit is left here.
            for(auto& c:orderLoads.due(records,now,deliveredUnits)){
                needOrderCaseCreate();bool ok=false;
                if(orderCaseCreate){cargoSync.expect({c.name,c.position,c.id},now);ok=orderCaseCreate(c);}
                orderLoads.tried(c.id,ok,now);if(ok)++loadMade;
                std::ostringstream o;o<<"ORDERLOAD unit "<<int(c.tag.unit)<<" of "<<std::hex<<c.tag.mission<<std::dec<<" ref "<<c.id<<(ok?" made here as order cargo":" refused by the game (tried again)")<<"\n";note(o.str().c_str());
            }
            for(auto& c:orderLoads.takeDelivered()){std::ostringstream o;o<<"ORDERLOAD unit "<<int(c.tag.unit)<<" of "<<std::hex<<c.tag.mission<<std::dec<<" not made: it is delivered here\n";note(o.str().c_str());}
            for(auto& c:orderLoads.takeGivenUp()){std::ostringstream o;o<<"ORDERLOAD unit "<<int(c.tag.unit)<<" of "<<std::hex<<c.tag.mission<<std::dec<<" not made: this game still holds that unit\n";note(o.str().c_str());}
            // This game's own cases of a mirrored order are never shared cargo.
            records.erase(std::remove_if(records.begin(),records.end(),[&](auto& r){return orderLoads.own(r);}),records.end());
        }
        for(auto& p:cargoSync.observe(records,anchor.pose.position,now)) {
            ds::CargoEvent e;e.type=1;e.item=p.hash;e.ref=p.id;e.position={p.position[0],p.position[2],p.position[1]};   // game -> adapter axes
            if(config.shareOrderLoad&&mod::orderload::handedIn(p,deliveredUnits)){
                // Handed in at a terminal, not put down: the unit's delivery is what the partner is told (orders.h).
                std::ostringstream o;o<<"ORDERLOAD unit "<<int(p.unit)<<" of "<<std::hex<<p.mission<<std::dec<<" was handed in here: its case is not sent as cargo\n";note(o.str().c_str());continue;}
            if(p.mission&&config.shareOrderLoad){
                std::ostringstream o;o<<"ORDERLOAD unit "<<int(p.unit)<<" of "<<std::hex<<p.mission<<" put down here: name 0x"<<p.hash<<" item 0x"<<p.item<<" type "<<std::dec<<int(p.type)<<std::hex<<" flags 0x"<<p.flags<<" 0x"<<p.flags2<<std::dec<<" life "<<p.life[0]<<" "<<p.life[1];
                if(auto tag=mod::orderload::tagOf(p)){auto w=mod::orderload::encode(*tag);
                    ds::CargoEvent te;te.type=mod::orderload::WireType;te.item=w.item;te.ref=w.ref;te.position=w.position;core->queueCargo(te);++loadSent;o<<" -> partner as order cargo\n";}
                else o<<" -> partner as plain cargo (not a standard order's case)\n";
                note(o.str().c_str());}
            core->queueCargo(e);++cargoSent;
            std::ostringstream o;o<<"CARGO placed item "<<p.hash<<" ref "<<p.id<<" at "<<p.position[0]<<","<<p.position[1]<<","<<p.position[2]<<" -> partner\n";note(o.str().c_str());
        }
        for(auto index:cargoSync.takeDoomed()) {
            // The partner took this item before our copy of it appeared: remove the copy now.
            if(cargoDelete){cargoDelete(index);++cargoRemoved;note(("CARGO removed a copy taken before it appeared (record "+std::to_string(index)+")\n").c_str());}
        }
        for(auto& k:cargoSync.takeKept()) {
            std::ostringstream o;o<<"CARGO not shared: item "<<k.hash<<" kind "<<unsigned(k.kind)<<(k.pickedUp?" picked up":" put down")<<"\n";note(o.str().c_str());
        }
        for(auto& tk:cargoSync.takeTaken()) {
            ds::CargoEvent e;e.type=2;e.ref=cargoSync.wireRef(tk);e.item=tk.hash;e.position={tk.position[0],tk.position[2],tk.position[1]};   // game -> adapter axes
            core->queueCargo(e);++cargoTaken;
            note(("CARGO took item "+std::to_string(tk.hash)+(tk.id?" shared "+std::to_string(tk.id):std::string(" (no shared id)"))+" -> partner\n").c_str());
        }
    }
    void Runtime::makeRide() {
#ifdef MOD_FAKE_NETWORK
        note("RIDE unavailable: the fake world has no vehicles\n");
#else
        try{ride=std::make_unique<mod::ride::PartnerVehicle>(mod::ride::nativeApi(*sampler),[this](const std::string& row){note(row.c_str());});}
        catch(const std::exception& e){note((std::string("RIDE unavailable: ")+e.what()+"\n").c_str());}
#ifdef _WIN32
        try{rideTeleport=mod::join::nativeTeleport(*sampler);}catch(const std::exception& e){note((std::string("RIDE goto unavailable: ")+e.what()+"\n").c_str());}
#endif
#endif
    }
    bool Runtime::sampleControls(){
        ++gameFrames;   // every game frame (the frame rate, logged each minute: FRAMES)
        if(!controlsWanted.load(std::memory_order_acquire)||!sampler)return false;
        std::unique_lock<std::mutex> g(controlsLock,std::try_to_lock);if(!g||!controlEntity)return false;
        std::array<uint8_t,ds::AnimationBoolBytes> held{};std::array<float,ds::AnimationFloats> floats{};
        if(!mod::controls::readPorter(*sampler,controlEntity,animatorVtable,controlBinding,held,floats))return false;
        controlGather.add(held,floats);if(othersControls.load(std::memory_order_relaxed))othersGather.add(held,floats);++frameSamples;return true;}
    void Runtime::movePassenger(){
        if(!heldSeat||!rider.riding()||!heldPorter||!passengerApi.move||!sampler)return;
        // Where the ridden thing is now: a cart by its carrier record, another player's vehicle by where the mod last
        // put it (the entities' own poses lag both: live), else the entity's pose.
        std::optional<mod::puppet::Transform> at;
        if(fleet)for(auto& v:fleet->vehicles())if(v.entity==rider.truck()){mod::puppet::Transform t;t.position=v.at.position;t.rotation=v.at.rotation;at=t;}
        if(!at&&!otherCarts.empty())for(auto& c:mod::carts::read(*sampler,sampler->base))if(c.entity==rider.truck()){mod::puppet::Transform t;t.position=c.position;t.rotation=c.rotation;
            for(auto& d:otherCarts)if(auto p=d.second.placed(c.id)){t.position=p->position;t.rotation=p->rotation;}   // where the mod put it last (the pose lags)
            at=t;}
        if(!at){auto p=mod::puppet::readEntityPose(*sampler,rider.truck());if(p.available)at=mod::puppet::transform(p);}
        if(at){const auto seat=mod::passenger::seatPlace(*at,*heldSeat);seatTarget=seat.position;seatMoved=passengerApi.move(heldPorter,seat);}
    }
    void Runtime::seatRider(uint64_t porter,uint8_t kind){
        if(!config.riderPose||!passengerApi.seated)return;
        auto p=mod::passenger::pose(kind);if(!p)return;
#ifndef MOD_MUTANT_RIDER_STANDS
        if(!passengerApi.seated(porter,p))return;
#endif
        riderSeated=true;riderType=p->vehicleType;++rideCount.seated;
        std::ostringstream o;o<<"PASSENGER seated: the game's riding pose (Is_Vehicle, Vehicle_Type "<<p->vehicleType<<")\n";note(o.str().c_str());
    }
    void Runtime::standRider(uint64_t porter){
        if(!riderSeated)return;
        riderSeated=false;
        if(porter&&passengerApi.seated&&passengerApi.seated(porter,std::nullopt)){++rideCount.stood;note("PASSENGER stands again (Is_Vehicle cleared)\n");}
    }
    bool Runtime::movePorter(const mod::puppet::Transform& t,bool ground){
#ifdef MOD_FAKE_NETWORK
        fakePlace(t,ground);return true;
#elif defined(_WIN32)
        if(!sampler)return false;
        auto porter=mod::join::readPorter(*sampler);if(!porter.readable)return false;
        try{
            if(ground){if(!rideTeleport)return false;rideTeleport(porter.player,t);}
            else{if(!keepOut)keepOut=mod::join::nativeTeleportExact(*sampler);keepOut(porter.player,t);}
            return true;}
        catch(const std::exception& e){note((std::string("PASSENGER move failed: ")+e.what()+"\n").c_str());return false;}
#else
        (void)t;(void)ground;return false;
#endif
    }
    void Runtime::setDownBeside(const std::optional<mod::puppet::Transform>& vehicle,uint8_t kind,const std::optional<mod::puppet::Transform>& here,uint64_t porterEntity){
        if(!vehicle){note("PASSENGER set-down: no place of the vehicle known\n");return;}
        const auto places=mod::passenger::setDownPlaces(*vehicle,kind,here);
        for(size_t i=0;i<places.size();++i){
            ++rideCount.setDownTries;
            if(!movePorter(places[i],true)){note("PASSENGER set-down unavailable: no teleport\n");return;}
            auto p=mod::puppet::readEntityPose(*sampler,porterEntity);
            const double z=p.available?mod::puppet::transform(p).position[2]:std::nan("");
            std::ostringstream o;o<<std::fixed<<std::setprecision(2);
            if(mod::passenger::landed(places[i],z,vehicle->position[2])){
                ++rideCount.setDowns;rideCount.setDownAt={places[i].position[0],places[i].position[1],z};
                o<<"PASSENGER set down beside the vehicle (place "<<i+1<<" of "<<places.size()<<") at "<<places[i].position[0]<<","<<places[i].position[1]<<","<<z<<" on the ground";
                if(here)o<<" (he was at "<<here->position[2]<<")";
                o<<"\n";note(o.str().c_str());return;}
            o<<"PASSENGER set-down place "<<i+1<<": no ground near the vehicle's height (read back "<<z<<", asked "<<places[i].position[2]<<")\n";note(o.str().c_str());
        }
        auto t=mod::passenger::lastResort(*vehicle,kind,here);
        if(movePorter(t,false)){++rideCount.lastResorts;rideCount.setDownAt=t.position;
            std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"PASSENGER set down beside the vehicle at its own height (no ground found) at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<"\n";note(o.str().c_str());}
    }
    void Runtime::keepSeatHeight(const mod::puppet::Anchor& anchor,const std::optional<mod::puppet::Transform>& here,const std::optional<mod::puppet::Transform>& at,uint8_t kind,uint8_t mover,uint64_t now){
        if(!rider.riding()||!heldSeat||!here||!at){riderHeight.reset();return;}
        const auto seat=mod::passenger::seatPlace(*at,*heldSeat);
        switch(riderHeight.tick(mover==mod::passenger::Held,here->position[2],seat.position[2],now)){
            case mod::passenger::Height::Do::Reseat:{
                const auto to=mod::passenger::boardPlace(*at,kind,*heldSeat,here);
                const bool moved=movePorter(to,false);
                const bool held=moved&&passengerApi.hold&&passengerApi.hold(anchor.entity,seat);
                if(held)++rideCount.reseats;
                std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"PASSENGER back on the seat: "<<here->position[2]-seat.position[2]<<" m off its height, moved "<<(moved?"":"(failed) ")<<"and held "<<(held?"":"(refused) ")<<"at "<<seat.position[2]<<"\n";note(o.str().c_str());
                break;}
            case mod::passenger::Height::Do::GiveUp:
                note("PASSENGER kept off the seat's height after five moves back: left as he is until he gets off\n");break;
            default:break;
        }
    }
    void Runtime::tickPassenger(const mod::puppet::Anchor& anchor,bool connected,uint64_t now){
        // In group play the rider is tickGroupPassenger's: this partner path, with no partner, would let him go.
        if(config.othersVehicles&&!partnerMode())return;
        heldPorter=anchor.entity;
        if(!config.passengerKey||!ride||!anchor.entity)return;
        if(!passengerTried){passengerTried=true;try{passengerApi=mod::passenger::nativeApi(*sampler);note("PASSENGER ready: the passenger key gets on and off the partner's truck or bike\n");}catch(const std::exception& e){note((std::string("PASSENGER unavailable: ")+e.what()+"\n").c_str());}}
        if(!passengerApi.attach)return;
        const auto& r=cache.remote;mod::passenger::Look l;
        l.permitted=connected&&partnerMode()&&!inEvent&&(rider.riding()||!cache.local.vehicle);
        uint64_t truck=ride->entity();
        auto seat=mod::passenger::seat(r.state.vehicle,config.riderPose);   // a truck's side (its cab with rider_pose), or behind the driver of a bike
        if(seat&&seatTest){seat->right=(*seatTest)[0];seat->forward=(*seatTest)[1];seat->up=(*seatTest)[2];}
        l.partnerInTruck=r.visible&&seat&&truck&&ride->kind()==r.state.vehicle;
        l.truck=l.partnerInTruck?truck:0;
        auto here=anchor.pose.available?std::optional<mod::puppet::Transform>(mod::puppet::transform(anchor.pose)):std::nullopt;
        std::optional<mod::puppet::Transform> at;
        if(truck){auto p=mod::puppet::readEntityPose(*sampler,truck);if(p.available)at=mod::puppet::transform(p);}
        if(here&&at){double dx=here->position[0]-at->position[0],dy=here->position[1]-at->position[1],dz=here->position[2]-at->position[2];l.distance=std::sqrt(dx*dx+dy*dy+dz*dz);}
        l.key=passengerEdge.pressed(modKey(config.passengerKey),now);
        if(l.key&&localVehicle.riding)l.key=false;   // driving: the key tows (tickTow)
        l.mover=passengerApi.state(anchor.entity);
        if(l.key&&!rider.riding()&&!(l.permitted&&l.partnerInTruck&&l.distance<=mod::passenger::Reach&&l.mover==mod::passenger::Free)){
            std::ostringstream o;o<<"PASSENGER key: not now (permitted "<<l.permitted<<", partner in a truck or on a bike "<<l.partnerInTruck<<", distance "<<l.distance<<" m, mover "<<int(l.mover)<<")\n";note(o.str().c_str());}
        switch(rider.tick(l)){
            case mod::passenger::Do::GetOn:
                if(seat&&(seat->place?(at&&passengerApi.hold(anchor.entity,mod::passenger::seatPlace(*at,*seat))):passengerApi.attach(anchor.entity,rider.truck(),*seat))){if(seat->place)heldSeat=*seat;}
                if(seat&&passengerApi.state(anchor.entity)!=mod::passenger::Free){seatedAt=now;if(at)ridden.see(*at,r.state.vehicle);riderHeight.reset();note(r.state.vehicle==ds::Truck?"PASSENGER on the partner's truck\n":"PASSENGER on the partner's bike\n");seatRider(anchor.entity,r.state.vehicle);}
                else{rider.forget();note("PASSENGER refused by the game\n");}
                break;
            case mod::passenger::Do::GetOff:{
                heldSeat.reset();passengerApi.release(anchor.entity);standRider(anchor.entity);
                // Set down beside the truck on the ground (passenger.h setDownPlaces), never at the height he hung.
                setDownBeside(ridden.vehicle(at),ridden.kind()?ridden.kind():r.state.vehicle,here,anchor.entity);ridden.clear();
                note(("PASSENGER off: "+rider.why()+"\n").c_str());break;}
            default:break;
        }
        if(rider.riding()&&seatedAt&&now-seatedAt>=2000&&here&&at){seatedAt=0;   // where he ended up, in the vehicle's own axes (and from its driver)
            double d[3]={here->position[0]-at->position[0],here->position[1]-at->position[1],here->position[2]-at->position[2]};auto dot=[&](int row){return d[0]*at->rotation[size_t(3*row)]+d[1]*at->rotation[size_t(3*row+1)]+d[2]*at->rotation[size_t(3*row+2)];};
            auto driver=mod::puppet::fromState(r.state.position,r.state.yaw);double e[3]={here->position[0]-driver.position[0],here->position[1]-driver.position[1],here->position[2]-driver.position[2]};
            auto dotE=[&](int row){return e[0]*at->rotation[size_t(3*row)]+e[1]*at->rotation[size_t(3*row+1)]+e[2]*at->rotation[size_t(3*row+2)];};
            std::ostringstream o;o<<"PASSENGER held at right "<<dot(0)<<" forward "<<dot(1)<<" up "<<dot(2)<<" of the vehicle; right "<<dotE(0)<<" forward "<<dotE(1)<<" up "<<dotE(2)<<" of its driver\n";note(o.str().c_str());}
        if(rider.riding()&&at)ridden.see(*at,ride->kind());
        if(!rider.riding()){heldSeat.reset();standRider(anchor.entity);}
        movePassenger();
        keepSeatHeight(anchor,here,at,ride->kind(),l.mover,now);
        if(!rider.riding()&&!rider.why().empty()&&rider.why()=="the game let go"){note("PASSENGER off: the game let go\n");rider.forget();ridden.clear();}
        // Not riding: kept out of the partner's truck, which has no collision of its own.
        auto keepBox=truck?mod::passenger::box(ride->kind()):std::nullopt;
        auto now_=here;if(here){auto p=mod::puppet::readEntityPose(*sampler,anchor.entity);if(p.available)now_=mod::puppet::transform(p);}   // after a set-down this tick
        if(!rider.riding()&&keepBox&&now_&&at&&connected&&!inEvent&&!cache.local.vehicle){
            if(auto out=mod::passenger::pushOut(*at,now_->position,*keepBox)){
#ifdef _WIN32
                try{auto porter=mod::join::readPorter(*sampler);
                    if(porter.readable){if(!keepOut)keepOut=mod::join::nativeTeleportExact(*sampler);mod::puppet::Transform t=*now_;t.position=*out;keepOut(porter.player,t);
                        if(now-keptOutNoted>=10000){keptOutNoted=now;note(ride->kind()==ds::Truck?"PASSENGER kept out of the partner's truck\n":"PASSENGER kept out of the partner's bike\n");}}}
                catch(const std::exception& e){if(now-keptOutNoted>=10000){keptOutNoted=now;note((std::string("PASSENGER keep-out failed: ")+e.what()+"\n").c_str());}}
#endif
            }
        }
    }
    std::string Runtime::passengerTest(const std::string& args,const mod::puppet::Anchor& anchor){
#ifdef _WIN32
        if(!sampler||!anchor.entity)return "PASSENGER refused: no porter\n";
        auto same=[&](uint64_t rva,std::initializer_list<uint8_t> want){std::vector<uint8_t> got(want.size());return sampler->read(sampler->base+rva,got.data(),got.size())&&std::equal(want.begin(),want.end(),got.begin());};
        if(!same(0x26bcfa0,{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x20})||!same(0x2696c50,{0xc5,0xfa,0x11,0x89,0x30,0x07,0x00,0x00})
           ||!same(0x190aa00,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9})||!same(0x190ad20,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x19})
           ||!same(0x191c790,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09}))return "PASSENGER refused: the functions differ\n";
        uint64_t mover=0,vtable=0;
        if(!sampler->read(anchor.entity+0xb0,&mover,8)||!mover||!sampler->read(mover,&vtable,8)||vtable!=sampler->base+0x3d6f018)return "PASSENGER refused: no player mover\n";
        uint8_t state=0;sampler->read(mover+0x720,&state,1);
        auto parent=reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t)>(sampler->base+0x235e990);
        if(args=="off"){
            reinterpret_cast<void(*)(uint64_t,float)>(sampler->base+0x2696c50)(mover,0.0f);
            if(passengerParent){parent(anchor.entity,0,0);passengerParent=0;}
            return "PASSENGER released (state was "+std::to_string(state)+")\n";
        }
        char helper[64]{};char extra[16]{};int n=std::sscanf(args.c_str(),"on %63s %15s",helper,extra);
        uint64_t vehicle=ride?ride->entity():0;
        if(n<1||!vehicle)return "PASSENGER refused: say on HELPER, with the mod's vehicle made (lead 2, park)\n";
        alignas(16) uint8_t name[32]{};alignas(16) uint64_t slot[4]{vehicle+0x20,0,0,0};
        alignas(16) float local[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
        uint32_t joint=0;sampler->read(anchor.entity+0x934,&joint,4);
        if(n>=2&&std::string(extra)=="parent"){parent(anchor.entity,vehicle,0);passengerParent=vehicle;}
        reinterpret_cast<void(*)(void*,const char*)>(sampler->base+0x190aa00)(name,helper);
        reinterpret_cast<void(*)(void*)>(sampler->base+0x191c790)(slot);
        reinterpret_cast<void(*)(uint64_t,uint32_t,void*,void*,float*,float)>(sampler->base+0x26bcfa0)(mover,joint,slot,name,local,0.0f);
        reinterpret_cast<void(*)(void*)>(sampler->base+0x190ad20)(name);
        uint8_t after=0;sampler->read(mover+0x720,&after,1);passengerSeen=0xff;
        std::ostringstream o;o<<"PASSENGER on "<<helper<<(passengerParent?" (parented)":"")<<" joint "<<joint<<": state "<<int(state)<<" -> "<<int(after)<<"\n";return o.str();
#else
        (void)args;(void)anchor;return "PASSENGER needs the game\n";
#endif
    }
    void Runtime::watchPassenger(const mod::puppet::Anchor& anchor){
        uint64_t mover=0;uint8_t state=0;
        if(!sampler||!anchor.entity||!sampler->read(anchor.entity+0xb0,&mover,8)||!mover||!sampler->read(mover+0x720,&state,1))return;
        if(state!=passengerSeen&&passengerSeen!=0xfe){
            if(passengerSeen!=0xff||state)note(("PASSENGER mover state "+std::to_string(state)+"\n").c_str());
            passengerSeen=state;}
    }
    void Runtime::watchGoto(uint64_t now){
        if(!gotoUntil)return;
        if(now>=gotoUntil||inEvent){gotoUntil=0;return;}
        auto porter=mod::join::readPorter(*sampler);if(!porter.readable)return;
        if(!mod::join::liftedOff(gotoAsked.position,porter.position))return;
        gotoUntil=0;
        std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);o<<"RIDE goto: lifted "<<porter.position[2]-gotoAsked.position[2]<<" m above the asked height";
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        try{if(!gotoExact)gotoExact=mod::join::nativeTeleportExact(*sampler);gotoExact(porter.player,gotoAsked);o<<"; put at the asked height\n";}
        catch(const std::exception& e){o<<"; left there ("<<e.what()<<")\n";}
#else
        o<<"; left there (no game)\n";
#endif
        note(o.str().c_str());
    }
    void Runtime::tickRide(const mod::puppet::Anchor& anchor,uint64_t now) {
        watchPassenger(anchor);watchGoto(now);
        auto stamp=" "+mod::runStamp()+"\n";
        if(config.partnerVehicle&&!rideConfigDone){rideConfigDone=true;if(!ride)makeRide();rideOn=ride!=nullptr;if(rideOn)note("RIDE partner vehicle on (config)\n");}
        if(commandWaiting(rideCommand)) {
            auto text=takeCommand(rideCommand,"ride");
            if(text=="on"+stamp){if(!ride)makeRide();rideOn=ride!=nullptr;rideLead=0;}
            else if(text=="off"+stamp){rideOn=false;rideLead=0;}
            else if(text=="park"+stamp){rideLead=0xff;}   // test: the lead vehicle stops where it is
            else if(text=="rider"+stamp){rideHideRider=!rideHideRider;}
            else if(float r=0,f=0,u=0;text.size()>stamp.size()&&text.compare(text.size()-stamp.size(),stamp.size(),stamp)==0&&std::sscanf(text.c_str(),"seat %f %f %f",&r,&f,&u)==3){
                seatTest=std::array<float,3>{r,f,u};note("RIDE seat offset set for the next ride along\n");}   // lab: where the rider is held, from the helper
            else if(text=="notice"+stamp){noticeTest=true;}           // test: one line in the game's info log
            else if(text=="continue"+stamp){continueAgain=true;}      // test: load the last save again (from the title screen)
            else if(text=="tag on"+stamp){tagTest=true;}              // test: a name over the partner body
            else if(text=="tag off"+stamp){tagTest=false;}
            else if(text=="tag all"+stamp){tagLimit=0;note("TAG test: a label for every shown body (no limit)\n");}   // lab: not run live
            else if(text=="tag near"+stamp){tagLimit=mod::nametag::LabelsAtOnce;note("TAG test: labels for the partner and the nearest others only\n");}
            else if(unsigned v=0;text.size()>stamp.size()&&text.compare(text.size()-stamp.size(),stamp.size(),stamp)==0&&std::sscanf(text.c_str(),"voice %u",&v)==1){voiceTest=int(v);}   // lab: one sentence container on the partner body
            else if(text=="pulse"+stamp){pulseTest=true;}             // lab: the scanner pulse variables at the partner body
            else if(text=="vitals"+stamp){vitalsTest=true;}           // lab: this porter's scan counter and status pairs, logged once
            else if(text=="stack off"+stamp){stackTest=-2;}            // test: no cases drawn
            else if(text=="stack auto"+stamp){stackTest=-1;}           // the partner's summary (the default)
            else if(text.rfind("stack ",0)==0&&text.size()>stamp.size()&&text.compare(text.size()-stamp.size(),stamp.size(),stamp)==0){
                // Lab test: `stack N` draws N plain cases on the body whatever the partner carries; `stack at ox oy oz ux uy uz`
                // moves them and sets the stacking direction (anchor axes right, forward, up; metres).
                mod::stack::Layout l;int n=0;
                if(std::sscanf(text.c_str()+6,"at %lf %lf %lf %lf %lf %lf",&l.offset[0],&l.offset[1],&l.offset[2],&l.up[0],&l.up[1],&l.up[2])==6){
                    auto now=stackLayout.value_or(mod::stack::Layout{});now.offset=l.offset;now.up=l.up;stackLayout=now;if(stacks)stacks->layout=now;}
                else if(unsigned cols=0;std::sscanf(text.c_str()+6,"across %lf %lf %lf %u",&l.across[0],&l.across[1],&l.across[2],&cols)==4&&cols>=1&&cols<=4){
                    auto now=stackLayout.value_or(mod::stack::Layout{});now.across=l.across;now.columns=cols;stackLayout=now;if(stacks)stacks->layout=now;}
                else if(std::sscanf(text.c_str()+6,"%d",&n)==1&&n>=0&&n<=int(mod::stack::Stack::MaxCases))stackTest=n;
                else {note("RIDE stack refused\n");return;}}
            else if(text.rfind("place ",0)==0&&text.size()>stamp.size()&&text.compare(text.size()-stamp.size(),stamp.size(),stamp)==0){
                // Lab test: put this porter exactly at X Y Z (game axes) facing HEADING degrees (0 = +x, 90 = +y), no ground placement.
#ifdef _WIN32
                double x=0,y=0,z=0,h=0;auto porter=mod::join::readPorter(*sampler);
                try{
                    if(std::sscanf(text.c_str()+6,"%lf %lf %lf %lf",&x,&y,&z,&h)==4&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)&&std::isfinite(h)&&porter.readable&&!inEvent){
                        auto exact=mod::join::nativeTeleportExact(*sampler);double r=h*3.14159265358979323846/180.0;float c=float(std::cos(r)),sn=float(std::sin(r));
                        mod::puppet::Transform t;t.position={x,y,z};t.rotation={sn,-c,0, c,sn,0, 0,0,1};   // rows: right, forward, up
                        exact(porter.player,t);note("RIDE place done\n");}
                    else note("RIDE place refused\n");
                }catch(const std::exception& e){note((std::string("RIDE place unavailable: ")+e.what()+"\n").c_str());}
#endif
                return;}
            else if(text.rfind("goto ",0)==0&&text.size()>stamp.size()&&text.compare(text.size()-stamp.size(),stamp.size(),stamp)==0){
                // Lab test: move this porter with the game's own player teleport (join.h), once, in normal gameplay. The
                // teleport is checked here when nothing made it yet (it came only with `on` or the passenger key before;
                // live gn164: the debug menu's goto without `on` did nothing).
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                if(!rideTeleport){try{rideTeleport=mod::join::nativeTeleport(*sampler);}catch(const std::exception& e){note((std::string("RIDE goto unavailable: ")+e.what()+"\n").c_str());}}
#endif
                double x=0,y=0,z=0;auto porter=mod::join::readPorter(*sampler);
                if(rideTeleport&&std::sscanf(text.c_str()+5,"%lf %lf %lf",&x,&y,&z)==3&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)
                   &&porter.readable&&!inEvent){mod::puppet::Transform t;t.position={x,y,z};t.rotation=porter.rotation;rideTeleport(porter.player,t);
                    gotoAsked=t;gotoUntil=now+mod::join::GotoWatchMs;note("RIDE goto done\n");}
                else note("RIDE goto refused\n");
                return;}
            else if(text.rfind("passenger ",0)==0&&text.size()>stamp.size()&&text.compare(text.size()-stamp.size(),stamp.size(),stamp)==0){
                // Lab test (research-passenger): "passenger on HELPER [parent]" holds this porter at HELPER of the mod's
                // vehicle with the game's own follow-a-helper mode of the player mover (0x26bcfa0); "passenger off"
                // releases him (0x2696c50). The mover's state (+0x720: 0 off, 1 blending in, 2 attached) is logged.
                std::string rest=text.substr(10,text.size()-10-stamp.size());note(passengerTest(rest,anchor).c_str());
                return;}
            else if(auto k=mod::puppet::parseCargoCommand(text,mod::runStamp(),"lead");k&&*k<=3){if(!ride)makeRide();rideOn=ride!=nullptr;rideLead=uint8_t(*k);}
            else {note("RIDE ignored command for another process\n");return;}
            note(("RIDE command "+text.substr(0,text.find(' '))+(rideLead?" "+std::to_string(rideLead):std::string())+"\n").c_str());
        }
        if(!ride)return;
        if(anchor.entity!=ridePorter){if(ridePorter)ride->forget("world changed");ridePorter=anchor.entity;rider.forget();}
        if(!rideOn){ride->tick(now,false,0,nullptr);return;}
        if(rideLead==0xff){ride->tick(now,true,0,nullptr);return;}
        if(rideLead){
            bool ok=anchor.entity&&anchor.pose.available&&anchor.pose.coherent&&!inEvent;
            if(!ok){ride->tick(now,true,0,nullptr);return;}
            auto t=mod::puppet::transform(anchor.pose);
            // Forward is the rotation's second row (game axes, z up).
            for(int i=0;i<3;++i)t.position[i]+=8*double(t.rotation[3+i]);
            ride->tick(now,true,rideLead,&t);return;
        }
        bool connected=core&&core->connected();
        const auto& r=cache.remote;
        tickPassenger(anchor,connected,now);
        if(!connected||inEvent){ride->tick(now,false,0,nullptr);return;}
        if(!r.visible||!r.state.vehicle){ride->tick(now,true,0,nullptr);return;}
        auto t=mod::ride::vehicleTransform(r.state.position,r.state.vehicleOffset,r.state.vehicleAngles);
        ride->tick(now,true,r.state.vehicle,&t,{r.state.vehicleVariant,r.state.vehicleLook});
#ifdef _WIN32
        // His wheels, as his game posed them (wheels.h): only on the vehicle of his kind.
        if(ride->entity()&&ride->kind()==r.state.vehicle&&!partnerJoints.empty()){
            bool done=mod::wheels::write(*sampler,ride->entity(),partnerSkeleton,partnerJoints);
            if(!wheelsWriteNoted){wheelsWriteNoted=true;note(done?"WHEELS the partner's wheels turn on his vehicle\n":"WHEELS refused: the partner's vehicle has another model or no pose\n");}}
#endif
    }
    std::vector<mod::stack::Item> Runtime::backpackItems(const std::optional<mod::carry::Summary>& s){
        std::vector<mod::stack::Item> out;if(s)for(auto& e:*s)if(e.slot==1)for(unsigned i=0;i<e.count;++i)out.push_back({e.hash,e.variant});   // 1: BackPack
        return out;}
    void Runtime::tickStack(uint64_t body,const mod::puppet::Anchor& anchor) {
        bool on=(config.carryVisual&&stackTest!=-2)||stackTest>=0;
        bool forOthers=config.othersCarry&&others&&otherBodies&&gears;
        // Off: the partner's stack keeps itself (and its count of refusals) with no cases, as the single stack did;
        // any other player's goes.
        if(!on&&!forOthers){if(stacks)stacks->tick({mod::stack::Load{}});return;}
#ifndef MOD_FAKE_NETWORK
        if(!stacks&&!stackTried){
            auto* sp=&*sampler;if(!stackJob.ready([sp]{return mod::stack::nativeApi(*sp);}))return;   // checked beside the game
            stackTried=true;
            try{auto api=stackJob.job.get();
                // Slow native calls are logged (a case's first mesh can stall a tick while the game sets it up).
                auto slow=[this](const char* what,uint64_t us){if(us>=10000)note((std::string("STACK slow ")+what+" "+std::to_string(us/1000)+" ms\n").c_str());};
                api.caseFor=[f=api.caseFor,slow](uint32_t item,bool variant){auto t=mod::nowUs();auto r=f(item,variant);slow("case lookup",mod::nowUs()-t);return r;};
                api.create=[f=api.create,slow](const mod::stack::Case& c,const mod::puppet::Transform& at){auto t=mod::nowUs();auto r=f(c,at);slow("mesh create",mod::nowUs()-t);return r;};
                stacks=std::make_unique<mod::stack::Stacks>(std::move(api),[this](const std::string& row){note(row.c_str());});
                if(stackLayout)stacks->layout=*stackLayout;}
            catch(const std::exception& e){note((std::string("STACK unavailable: ")+e.what()+"\n").c_str());}}
#else
        // The fake world's case meshes: a table of what the mod made and where it last put each.
        if(!stacks){mod::stack::Api api;
            api.caseFor=[](uint32_t item,bool)->std::optional<mod::stack::Case>{mod::stack::Case c;c.model=0x1000+item;return c;};
            api.create=[this](const mod::stack::Case& c,const mod::puppet::Transform& at)->uint64_t{fakeCases[fakeCaseNext+=0x40]={uint32_t(c.model-0x1000),at.position};return fakeCaseNext;};
            api.place=[this](uint64_t m,const mod::puppet::Transform& at){auto it=fakeCases.find(m);if(it==fakeCases.end())return false;it->second.at=at.position;return true;};
            api.release=[this](uint64_t m){fakeCases.erase(m);};
            stacks=std::make_unique<mod::stack::Stacks>(std::move(api),[this](const std::string& row){note(row.c_str());});}
#endif
        if(!stacks)return;
#ifndef MOD_MUTANT_PHOTO_HIDES
        if(photoGuard.paused())return;
#endif
        if(anchor.entity!=stackPorter){if(stackPorter)stacks->forget("world changed");stackPorter=anchor.entity;}
        std::vector<mod::stack::Load> loads;
        // The partner's (key 0), listed first: not permitted means his cases go.
        {mod::stack::Load partner;if(on)partnerLoad(body,partner);loads.push_back(std::move(partner));}
        // The other players': the nearest few carriers, each on the copy of the backpack that player's body wears.
        if(forOthers){
            auto viewer=others->here();
            for(auto& c:mod::others::carriers(othersShown,*otherBodies,[this](uint64_t id){return gears->copyAt(id,"HLP_Backpack");},!inEvent,viewer?&*viewer:nullptr,config.othersCarry,othersNearest)){
                // As the partner's: a hidden body or an unreadable backpack copy has no cases this tick (its stack stays).
                mod::stack::Load l;l.key=c.key;
                uint64_t flags=0;bool shown=sampler->read(c.body+mod::gear::Flags,&flags,8)&&(flags&mod::gear::FlagVisible);
                auto pose=packPose(c.pack,c.body);
                if(shown&&pose.available&&pose.coherent){l.permitted=true;l.anchor=mod::puppet::transform(pose);l.items=std::move(c.items);l.placed=std::move(c.placed);}
                loads.push_back(std::move(l));
            }
        }
        stacks->tick(loads);
    }
    void Runtime::partnerLoad(uint64_t body,mod::stack::Load& load) {
        auto wanted=stackTest>=0?std::vector<mod::stack::Item>(size_t(stackTest)):backpackItems(carrySink.shown);
        if(!(core&&core->connected())){placeShown.reset();placeRx.reset();cartPlaceShown.reset();cartPlaceRx.reset();}
        uint64_t flags=0;bool shown=body&&sampler->read(body+mod::gear::Flags,&flags,8)&&(flags&mod::gear::FlagVisible);
        bool permitted=shown&&!inEvent&&(stackTest>=0||(partnerMode()&&core&&core->connected()));
        // On the copy of the backpack the body wears when there is one (it moves with the body's back), else the body.
        uint64_t on_=gears?gears->copyAt(0,"HLP_Backpack"):0;
        auto pose=on_?packPose(on_,body):mod::puppet::readEntityPose(*sampler,body);
        if(!permitted||!(pose.available&&pose.coherent))return;
        auto t=mod::puppet::transform(pose);load.permitted=true;load.anchor=t;
        // With the partner's measured places and a backpack copy to hang them on: every case exactly there. The cases in
        // his hands follow (relative to his root, as his mirrored arms hold them), after the others so the stack stays.
        bool cartCases=config.partnerCart&&cartPlaceShown&&!cartPlaceShown->empty()&&cartDisplay.idAt(0);
        if(stackTest<0&&(placeShown||!partnerHands.empty()||cartCases)&&on_){
            std::vector<mod::stack::Item> items;std::vector<mod::puppet::Transform> places;
            if(placeShown)for(auto& c:*placeShown){items.push_back({c.item,c.variant});places.push_back(c.rel);}
            auto root=mod::puppet::readEntityPose(*sampler,body);
            if(root.available&&root.coherent)for(auto& h:partnerHands){
                auto world=mod::carryplace::compose(mod::puppet::transform(root),h.rel);
                items.push_back({h.item,h.variant});places.push_back(mod::carryplace::relative(t,world));}
            // The cases on his cart, on the cart drawn here for it (carts.h), as many as the stack still draws.
            if(cartCases)for(auto& c:mod::carts::read(*sampler,sampler->base))if(c.id==cartDisplay.idAt(0)){
                mod::puppet::Transform cart;cart.position=c.position;cart.rotation=c.rotation;
                for(auto& p:*cartPlaceShown){if(items.size()>=mod::stack::Stack::MaxPlaced)break;
                    items.push_back({p.item,p.variant});places.push_back(mod::carryplace::relative(t,mod::carryplace::compose(cart,p.rel)));}
                break;}
            load.items=std::move(items);load.placed=std::move(places);return;
        }
        load.items=std::move(wanted);
    }
    void Runtime::tickLikes(uint64_t now) {
        if(!config.partnerLikes||!core){likeIn.clear();return;}
#ifndef MOD_FAKE_NETWORK
        if(!likesTried){
            auto* sp=&*sampler;if(!likesJob.ready([sp]{return mod::likes::nativeApi(*sp);})){likeIn.clear();return;}
            likesTried=true;
            try{likesApi=likesJob.job.get();note("LIKE on (config), key L\n");}
            catch(const std::exception& e){note((std::string("LIKE unavailable: ")+e.what()+"\n").c_str());}}
#endif
        bool coop=partnerMode()&&core->connected()&&!inEvent;
        if(likeEdge.pressed(coop&&modKey(0x4c),now))
            if(auto e=likeTx.press(now,coop)){core->queueCargo(*e);++likesSent;note("LIKE sent to the partner\n");}
        for(auto& e:likeIn){
            auto n=mod::likes::decode(e);if(!n){note("LIKE refused: malformed\n");continue;}
            if(!coop||!likesApi){note("LIKE dropped: not in play\n");continue;}
            if(!likeRx.accept(now)){note("LIKE dropped: too many\n");continue;}
            if(likesApi->give(*n)){++likesGiven;note("LIKE received from the partner\n");if(notices)notices->event(mod::notice::Kind::Liked,partnerName,now);}
            else note("LIKE dropped: no likes state\n");
        }
        likeIn.clear();
    }

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
