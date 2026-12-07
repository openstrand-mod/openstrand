#include "runtime.h"
#include "gamelayout.h"
#include "codepins.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    void Runtime::crowdStart(uint64_t self,ds::broadcast::Client::Send send){
        if(!config.others||!self)return;
        mod::others::Settings s;s.self=self;s.cap=config.others;s.build=mod::WireBuild;s.nickname=config.nickname;
        s.gear=config.othersGear;s.carry=config.othersCarry!=0;
        ds::broadcast::ClientConfig c;c.soloPresence=config.playerStats;c.token=config.relayKey;c.nickname=ds::relay::nicknameText(config.nickname)?config.nickname:std::string();
        c.helloMs=mod::activeTimers().relayHelloMs;c.silentMs=mod::activeTimers().relaySilentMs;
        c.show=config.showOthers=="nobody"?ds::broadcast::Show::Nobody:config.showOthers=="friends"?ds::broadcast::Show::Friends:ds::broadcast::Show::Everyone;
        auto made=std::make_unique<mod::crowd::Crowd>(s,c,std::move(send),[this](const std::string& row){note(row.c_str());});
        crowd=made.get();others=std::move(made);
        note(("OTHERS ready (broadcast): up to "+std::to_string(config.others)+" other players"+(otherBodies?"\n":" (no bodies in this build)\n")).c_str());
    }
    void Runtime::othersStop(){if(!others)return;others->clear(mod::nowMs());crowd=nullptr;others.reset();fights.reset();storyBoss.reset();note("OTHERS stopped\n");}
    bool Runtime::relayWanted() const {
        return !config.relay.empty()&&config.others;
    }
    void Runtime::relayStart(){
        if(!relayWanted())return;
#ifdef MOD_FAKE_NETWORK
        crowdStart(config.playerId?config.playerId:1,[this](const uint8_t* d,size_t n){++relayOut;if(relayOutgoing.size()<4096)relayOutgoing.emplace_back(d,d+n);});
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
        crowdStart(config.playerId,[this](const uint8_t* d,size_t n){++relayOut;::send(relaySocket,reinterpret_cast<const char*>(d),int(n),0);});
        note(("RELAY "+config.relay+" as player "+std::to_string(config.playerId)+" (broadcast)\n").c_str());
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
    void Runtime::relayPoll(uint64_t now){if(crowd)crowdPoll(now);}
    void Runtime::relayStop(){
        if(crowd){try{crowd->bye();}catch(...){}}
#ifndef MOD_FAKE_NETWORK
        if(relaySocket!=INVALID_SOCKET){closesocket(relaySocket);relaySocket=INVALID_SOCKET;}
#endif
    }
    bool Runtime::perfCallsUsable(){
        if(perfChecked)return perfUsable;perfChecked=true;
#ifdef _WIN32
        static const mod::codepins::Table perfPins={
            {"PERF body rate",0x235f5a0,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x0f,0xb6,0xfa}},
            {"PERF body shadow",0x234cfa0,{0x48,0x85,0xc9,0x0f,0x84,0x91,0x00,0x00,0x00}},
            {"PERF min LOD",0x237c930,{0x3b,0x91,0xa0,0x01,0x00,0x00,0x74,0x10,0x89,0x91,0xa0,0x01,0x00,0x00}},
            {"PERF cloth",0x239f5a0,{0x48,0x85,0xc9,0x74,0x10,0xc5,0xf8,0x57,0xc0}}};
        const std::string why=sampler?mod::codepins::check(*sampler,perfPins):"no sampler";perfUsable=why.empty();
#else
        const std::string why="not the game";
#endif
        if(!perfUsable)note(("PERF body rate, shadow and cloth calls unavailable: "+why+" (far bodies keep their shadows and cloth)\n").c_str());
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
            if(sampler->read(e+mod::game::Entity::Model,&m,8)&&m){float v=0;if(sampler->read(m+0x384,&v,4))cloth=v;}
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
        orderCaseTried=true;try{orderCaseCreate=mod::orderload::nativeCreate(*sampler);}catch(const std::exception& e){note((std::string("ORDERLOAD unavailable: ")+e.what()+"\n").c_str());
            health.unavailable("order_cargo","cannot make a friend's dropped case here (the game's cargo function differs); cases still reach you when you take them",mod::nowMs());}}
    bool Runtime::sampleControls(){
        ++gameFrames;   // every game frame (the frame rate, logged each minute: FRAMES)
        if(!controlsWanted.load(std::memory_order_acquire)||!sampler)return false;
        std::unique_lock<std::mutex> g(controlsLock,std::try_to_lock);if(!g||!controlEntity)return false;
        std::array<uint8_t,ds::AnimationBoolBytes> held{};std::array<float,ds::AnimationFloats> floats{};
        if(!mod::controls::readPorter(*sampler,controlEntity,animatorVtable,controlBinding,held,floats))return false;
        if(othersControls.load(std::memory_order_relaxed))othersGather.add(held,floats);++frameSamples;return true;}
    void Runtime::movePassenger(){
        if(!heldSeat||!rider.riding()||!heldPorter||!passengerApi.move||!sampler)return;
        // Where the ridden thing is now: a cart by its carrier record, another player's vehicle by where the mod last
        // put it (the entities' own poses lag both: live), else the entity's pose.
        std::optional<mod::puppet::Transform> at;
        if(fleet)for(auto& v:fleet->vehicles())if(v.entity==rider.truck()){mod::puppet::Transform t;t.position=v.at.position;t.rotation=v.at.rotation;at=t;}
        // A cart: where the mod put it last (the pose lags), by the cart id the tick found for the ridden entity
        // (tickGroupPassenger); no walk of the game's carriers per frame. Otherwise its entity's pose, below.
        if(!at&&!otherCarts.empty()&&riddenCartEntity&&riddenCartEntity==rider.truck())
            for(auto& d:otherCarts)if(auto p=d.second.placed(riddenCartId)){mod::puppet::Transform t;t.position=p->position;t.rotation=p->rotation;at=t;}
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
        auto porter=mod::join::readPorter(*sampler,localNow());if(!porter.readable)return false;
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
    void Runtime::watchPassenger(const mod::puppet::Anchor& anchor){
        uint64_t mover=0;uint8_t state=0;
        if(!sampler||!anchor.entity||!sampler->read(anchor.entity+mod::game::Entity::Mover,&mover,8)||!mover||!sampler->read(mover+0x720,&state,1))return;
        if(state!=passengerSeen&&passengerSeen!=0xfe){
            if(passengerSeen!=0xff||state)note(("PASSENGER mover state "+std::to_string(state)+"\n").c_str());
            passengerSeen=state;}
    }
    void Runtime::watchGoto(uint64_t now){
        if(!gotoUntil)return;
        if(now>=gotoUntil||inEvent){gotoUntil=0;return;}
        auto porter=mod::join::readPorter(*sampler,localNow());if(!porter.readable)return;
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
        if(commandWaiting(rideCommand)) {
            auto text=takeCommand(rideCommand,"ride");
            if(text=="notice"+stamp){noticeTest=true;}           // test: one line in the game's info log
            else if(text=="continue"+stamp){continueAgain=true;}      // test: load the last save again (from the title screen)
            else if(text=="tag on"+stamp){tagTest=true;}              // test: names over the other players' bodies
            else if(text=="tag off"+stamp){tagTest=false;}
            else if(text=="tag all"+stamp){tagLimit=0;note("TAG test: a label for every shown body (no limit)\n");}   // lab: not run live
            else if(text=="tag near"+stamp){tagLimit=mod::nametag::LabelsAtOnce;note("TAG test: labels for the nearest others only\n");}
            else if(text.rfind("stack ",0)==0&&text.size()>stamp.size()&&text.compare(text.size()-stamp.size(),stamp.size(),stamp)==0){
                // Lab test: `stack at ox oy oz ux uy uz` moves the cases drawn on the other players' backpacks and sets the
                // stacking direction (anchor axes right, forward, up; metres); `stack across AX AY AZ COLUMNS` their columns.
                mod::stack::Layout l;
                if(std::sscanf(text.c_str()+6,"at %lf %lf %lf %lf %lf %lf",&l.offset[0],&l.offset[1],&l.offset[2],&l.up[0],&l.up[1],&l.up[2])==6){
                    auto now=stackLayout.value_or(mod::stack::Layout{});now.offset=l.offset;now.up=l.up;stackLayout=now;if(stacks)stacks->layout=now;}
                else if(unsigned cols=0;std::sscanf(text.c_str()+6,"across %lf %lf %lf %u",&l.across[0],&l.across[1],&l.across[2],&cols)==4&&cols>=1&&cols<=4){
                    auto now=stackLayout.value_or(mod::stack::Layout{});now.across=l.across;now.columns=cols;stackLayout=now;if(stacks)stacks->layout=now;}
                else {note("RIDE stack refused\n");return;}}
            else if(text.rfind("place ",0)==0&&text.size()>stamp.size()&&text.compare(text.size()-stamp.size(),stamp.size(),stamp)==0){
                // Lab test: put this porter exactly at X Y Z (game axes) facing HEADING degrees (0 = +x, 90 = +y), no ground placement.
#ifdef _WIN32
                double x=0,y=0,z=0,h=0;auto porter=mod::join::readPorter(*sampler,localNow());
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
                // teleport is checked here when nothing made it yet.
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                if(!rideTeleport){try{rideTeleport=mod::join::nativeTeleport(*sampler);}catch(const std::exception& e){note((std::string("RIDE goto unavailable: ")+e.what()+"\n").c_str());}}
#endif
                double x=0,y=0,z=0;auto porter=mod::join::readPorter(*sampler,localNow());
                if(rideTeleport&&std::sscanf(text.c_str()+5,"%lf %lf %lf",&x,&y,&z)==3&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)
                   &&porter.readable&&!inEvent){mod::puppet::Transform t;t.position={x,y,z};t.rotation=porter.rotation;rideTeleport(porter.player,t);
                    gotoAsked=t;gotoUntil=now+mod::join::GotoWatchMs;note("RIDE goto done\n");}
                else note("RIDE goto refused\n");
                return;}
            else {note("RIDE ignored command for another process\n");return;}
            note(("RIDE command "+text.substr(0,text.find(' '))+"\n").c_str());
        }
    }
    std::vector<mod::stack::Item> Runtime::backpackItems(const std::optional<mod::carry::Summary>& s){
        std::vector<mod::stack::Item> out;if(s)for(auto& e:*s)if(e.slot==1)for(unsigned i=0;i<e.count;++i)out.push_back({e.hash,e.variant});   // 1: BackPack
        return out;}
    void Runtime::tickStack(const mod::puppet::Anchor& anchor) {
        bool forOthers=config.othersCarry&&others&&otherBodies&&gears;
        // Off: every other player's stack goes.
        if(!forOthers){if(stacks)stacks->tick({});return;}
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
        // The other players': the nearest few carriers, each on the copy of the backpack that player's body wears.
        {
            auto viewer=others->here();
            for(auto& c:mod::others::carriers(othersShown,*otherBodies,[this](uint64_t id){return gears->copyAt(id,"HLP_Backpack");},!(inEvent&&!photoGuard.paused()),viewer?&*viewer:nullptr,config.othersCarry,othersNearest)){
                // A hidden body or an unreadable backpack copy has no cases this tick (its stack stays).
                mod::stack::Load l;l.key=c.key;
                uint64_t flags=0;bool shown=sampler->read(c.body+mod::gear::Flags,&flags,8)&&(flags&mod::gear::FlagVisible);
                auto pose=packPose(c.pack,c.body);
                if(shown&&pose.available&&pose.coherent){l.permitted=true;l.anchor=mod::puppet::transform(pose);l.items=std::move(c.items);l.placed=std::move(c.placed);}
                loads.push_back(std::move(l));
            }
        }
        stacks->tick(loads);
    }

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
