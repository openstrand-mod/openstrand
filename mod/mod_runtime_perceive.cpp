#include "runtime.h"
#include "runtime_perceive.h"
#include "runtime_trapsteer.h"
#include "jobclient.h"
#include "poles.h"
#include "muleengage.h"
#include "muletold.h"
#include "mule_goal.h"
#include "runtime_spawnreg.h"

// Enemies that perceive every Sam (perceive.h; docs/reference/features/enemies.md "Enemies that perceive every Sam"): the glue of
// the pure rules to the runtime. Every tick it builds the players and what the pick needs from what the mod already knows
// (othersShown, the bodies, the awake members of the authority scheme, its threat table), asks the Tracker whose body gets a stimulus
// and, with group_enemy_perceive_apply, makes, moves and releases them (perceive_stim.h); the Sensor gets the players' views for the
// detour of the sensor results (group_enemy_perceive_pick_apply). Without the apply key it only plans and counts.
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    namespace pc=mod::perceive;
    namespace {
    constexpr uint64_t EveryMs=100,OwnMs=300;
    constexpr unsigned SettleCalls=6;          // three seconds of asking: a camp that stays as it is then is not moved by the call
    constexpr uint64_t SearchMs=60000;         // a MULE whose alarm was taken back is not asked again before that
    constexpr uint64_t AiNoticeStore=0x3ad8;   // an AI's DSAINoticeAndKnowledge: what the sensor detour is called with
    }
    void Runtime::stopPerceive(){
        auto& st=*perceive;
        if(st.stim)st.stim->releaseAll(tickId,true);   // now: the nodes are gone before the detours and the module are
        st.tracker.forget();st.motion.clear();
        if(st.hooked){try{pc::hook::uninstall();}catch(...){}st.hooked=false;st.sensorHooked=false;}
        if(st.sensor)st.sensor->clear();
        st.sensor.reset();st.stim.reset();st.bound=false;
        if(st.polesIn){mod::poles::uninstall();st.polesIn=false;}if(st.toldIn){mod::muletold::uninstall();st.toldIn=false;}st.calm.clear();st.own.clear();st.stays.clear();st.knew.clear();st.emptied.clear();}
    bool Runtime::calmRun()const{
        const auto* run=jobGlue?jobGlue->runner():nullptr;
        return run&&run->state()==mod::jobs::State::Running&&run->job().calm;}
    bool Runtime::calmTicks()const{return calmRun()||!perceive->calm.empty();}
    // Whoever begins such a job with a camp after him already: its alarm is taken back, the camp's own and what each of its MULEs near him knows.
    void Runtime::settle(uint64_t now){
        auto& st=*perceive;const auto anchor=anchorNow();if(!anchor.pose.available||!inWorldNow())return;
        if(!st.settleTried){st.settleTried=true;
            try{st.campSettle=censusWriter(mod::enemies::nativeSettle(*sampler));const auto api=mod::muleengage::native(*sampler);st.forget=api.calm;st.drop=api.drop;}
            catch(const std::exception& e){note(("CALM an alarm that is on already stays: "+std::string(e.what())+"\n").c_str());}}
        const auto me=mod::puppet::transform(anchor.pose).position;std::vector<pc::Bystander> near;
        for(const auto& o:othersShown)if(o.connected){const auto& q=o.render.state.position;near.push_back({std::hypot(q[0]-me[0],q[2]-me[1]),(o.render.state.flags&ds::Calm)!=0});}
        if(!pc::maySettle(near)){if(st.toldIn)mod::muletold::hold({});return;}   // somebody near is to be noticed: what they are told may be about the player they look for
        const auto mules=censusNow().mules(*sampler);std::unordered_set<uint64_t> alone;std::vector<std::pair<const mod::enemies::Mule*,uint64_t>> after;
        for(const auto& m:mules){
            const double away=std::hypot(m.position[0]-me[0],m.position[1]-me[1]);if(away>pc::BystanderM)continue;
            uint64_t n=0;const auto ops=aiOps(m.address);if(!ops.ai||(ops.state&&*ops.state!=mod::mulegoal::AiRunning)||!sampler->read(ops.ai+AiNoticeStore,&n,8)||!n||st.own.count(n))continue;   // asleep: another game runs it; a job's own: it is after him
            alone.insert(n);
            uint32_t phase=0;if(away<=pc::SettleM&&sampler->read(m.address+mod::muleengage::ActorPhase,&phase,4)&&phase>=mod::enemies::AlarmedFrom&&phase<=mod::enemies::AlertPhase)after.push_back({&m,ops.ai});}
        if(st.toldIn)mod::muletold::hold(alone);   // before their store is emptied: nothing comes back into it
        if(!st.campSettle||!st.forget||!st.drop)return;
        for(const auto& c:censusNow().camps(*sampler)){
            uint8_t flags=0;if(!sampler->read(c.address+mod::enemies::CampFlags,&flags,1))flags=0;
            if(!mod::enemies::upset(c.phase,flags)){st.stays.erase(c.address);continue;}   // a camp that is always wary rests in caution
            auto& stay=st.stays[c.address];if(stay.phase!=c.phase){stay.phase=c.phase;stay.calls=0;}
            if(stay.calls>=SettleCalls)continue;
            st.campSettle(c.uuid);++st.settled;
            if(++stay.calls<SettleCalls)continue;
            uint32_t wanted=0;const bool read=sampler->read(c.address+mod::enemies::CampWantedPhase,&wanted,4);char id[33]={};for(size_t i=0;i<c.uuid.size();++i)std::snprintf(id+2*i,3,"%02x",c.uuid[i]);
            note(("CALM a camp stays in phase "+std::to_string(c.phase)+" (wanted "+(read?std::to_string(wanted):std::string("?"))+") after "+std::to_string(SettleCalls)+" calls: "+id+"\n").c_str());}
        for(const auto& [m,ai]:after){
            uint32_t phase=0;uint64_t n=0;if(!sampler->read(m->address+mod::muleengage::ActorPhase,&phase,4)||!sampler->read(ai+AiNoticeStore,&n,8))continue;
            std::string what;for(const auto& k:mod::muleengage::known(*sampler,n)){char t[64];std::snprintf(t,sizeof t," %02x:%x@%.0f",k.kind,k.actor,std::hypot(k.at[0]-me[0],k.at[1]-me[1]));what+=t;}
            if(auto& was=st.knew[m->address];was!=what){was=what;note(("CALM a MULE in phase "+std::to_string(phase)+" "+std::to_string(int(std::hypot(m->position[0]-me[0],m->position[1]-me[1])))+" m away knows"+(what.empty()?" nothing":what)+"\n").c_str());}
            auto& last=st.emptied[m->address];if(last&&now<last+SearchMs)continue;last=now;   // from here on he looks for him where he lost him, finds nobody and goes home
            for(uint8_t k:mod::muletold::HeldKinds)st.drop(ai,k);
            for(uint8_t k:mod::muletold::OwnKinds)st.drop(ai,k);
            if(st.forget(ai,m->address).empty())++st.forgot;}}
    // The players the enemies of the world leave alone: this porter while his job says so, and every other who says it of himself (ds::Calm).
    // The job's own enemies, the ones the mod made here, notice everybody. Nobody left alone: the sensor and the poles do as the game does.
    void Runtime::leaveAlone(uint64_t now){
        auto& st=*perceive;const bool mine=calmRun();
        std::set<uint64_t> calm;if(mine)calm.insert(config.playerId);   // (0 for somebody who plays alone: the sensor knows him by that too)
        for(const auto& o:othersShown)if(o.connected&&(o.render.state.flags&ds::Calm))calm.insert(o.id);
        if(mine&&!st.polesTried&&sampler){st.polesTried=true;
            try{mod::poles::install(*sampler);st.polesIn=true;}
            catch(const std::exception& e){note(("CALM the scan poles still tell their camp: "+std::string(e.what())+"\n").c_str());}}
        if(mine&&!st.toldTried&&sampler){st.toldTried=true;
            try{mod::muletold::install(*sampler);st.toldIn=true;}
            catch(const std::exception& e){note(("CALM the MULEs are still told of the porter by their camp: "+std::string(e.what())+"\n").c_str());}}
        if(st.toldIn&&!mine)mod::muletold::hold({});
        if(st.polesIn)mod::poles::quiet(mine);   // the poles find this porter only
        if(!calm.empty()&&(now>=st.ownAt+OwnMs||calm!=st.calm)){st.ownAt=now;st.own.clear();
            auto add=[&](uint64_t actor){uint64_t n=0;if(const auto ops=aiOps(actor);ops.ai&&sampler&&sampler->read(ops.ai+AiNoticeStore,&n,8)&&n)st.own.insert(n);};
            for(const auto& [key,m]:regState->spawnMules)for(const auto& b:m.batches)for(const auto& o:b.actors)add(o.actor);
            for(const auto& o:warriorMade.owned)add(o.actor);}
        if(st.sensor)st.sensor->leaveAlone(calm,st.own);
        if(mine&&sampler&&now>=st.settleAt+500){st.settleAt=now;settle(now);}
        const uint64_t left=st.sensor?st.sensor->counters().leftAlone:0;
        if(calm!=st.calm||(left+st.settled+st.forgot!=st.leftNoted&&now>=st.calmNoteAt+10000)){st.calmNoteAt=now;st.leftNoted=left+st.settled+st.forgot;const auto p=mod::poles::counts();const auto t=mod::muletold::counts();
            std::string kinds;for(size_t k=0;k<t.kinds.size();++k)if(t.kinds[k]){char b[40];std::snprintf(b,sizeof b," %02x:%llu",unsigned(k),static_cast<unsigned long long>(t.kinds[k]));kinds+=b;}
            note(("CALM players left alone "+std::to_string(calm.size())+(mine?" (this one too)":"")+", enemies of jobs "+std::to_string(st.own.size())+", looks that found nobody "+std::to_string(left)
                +", alarms taken back "+std::to_string(st.settled)+" of camps, "+std::to_string(st.forgot)+" of MULEs, pole alarms "+std::to_string(p.calls)+" held "+std::to_string(p.held)+", notices "+std::to_string(t.calls)+" held "+std::to_string(t.held)+kinds+(st.sensorHooked?"":", no sensor: "+st.why)+"\n").c_str());}
        if(!mine){st.stays.clear();st.knew.clear();st.emptied.clear();}
        st.calm=std::move(calm);}
    void Runtime::tickPerceive(uint64_t now){
        auto& st=*perceive;
        if(now<st.at+EveryMs)return;st.at=now;
        const bool scheme=config.groupEnemyPerceive&&config.groupEnemyAuthority,apply=scheme&&config.groupEnemyPerceiveApply;   // without the scheme only a job's calm brings us here
        const bool calm=calmRun(),pick=config.groupEnemyPerceivePickApply||calm;
        // The calls are bound once (the pins are checked: this build or none); a refusal is told once and nothing is written.
        if((apply||calm)&&!st.tried&&sampler){st.tried=true;
#if defined(_WIN32)&&!defined(MOD_FAKE_NETWORK)
            try{const auto calls=pc::stim::bind(*sampler,pc::stim::native(*sampler));st.calls=calls;
                st.stim=std::make_unique<pc::stim::Stimuli>(calls,sampler->base);
                st.sensor=std::make_unique<pc::Sensor>(*st.stim,calls);
                pc::hook::install(*sampler,*st.stim,pick?st.sensor.get():nullptr);
                st.bound=true;st.hooked=true;st.sensorHooked=pick;
                note(("PERCEIVE ready: stimuli for the other players' bodies"+std::string(st.sensorHooked?", the pick in the sensor results":" (no pick: group_enemy_perceive_pick_apply is off)")+"\n").c_str());}
            catch(const std::exception& e){st.why=e.what();st.stim.reset();st.sensor.reset();note(("PERCEIVE off: "+st.why+"\n").c_str());}
#else
            st.why="no game in this build";
#endif
        }
#if defined(_WIN32)&&!defined(MOD_FAKE_NETWORK)
        if(calm&&st.bound&&!st.sensorHooked){   // bound without the pick, and now a job needs it
            try{pc::hook::uninstall();st.hooked=false;pc::hook::install(*sampler,*st.stim,st.sensor.get());st.hooked=st.sensorHooked=true;}
            catch(const std::exception& e){st.why=e.what();note(("PERCEIVE the sensor results: "+st.why+"\n").c_str());}}
#endif
        if((apply||calm)&&!st.bound&&!st.tried)return;   // no sampler yet: try again next tick
        leaveAlone(now);
        if(!scheme){if(st.sensor)st.sensor->publish(config.playerId,ownAble(),{});return;}
        const auto anchor=anchorNow();
        pc::Gate gate;gate.loading=steer->ownLoading||inEvent||!inWorldNow()||othersAway;gate.samReady=anchor.entity!=0;
        // The awake members this game runs (not puppets, not asleep), where they are, and what each player has done to them.
        std::vector<std::array<double,3>> enemies;std::map<uint64_t,std::pair<double,uint64_t>> blows;
        eachAuthMember(now,false,[&](const AuthMember& a){
            if(!a.w||a.w->puppet||a.w->slept||a.w->asleep)return;
            if(const auto at=actorAt(a.actor))enemies.push_back(*at);
            if(const auto* e=trapAuth.find(a.key))for(const auto& [p,th]:e->threats){const double t=trapAuth.threatOf(a.key,p,now);   // the table's hits (this game's own blows and the others' through the broadcast)
                if(t<=0.005)continue;auto& b=blows[p];b.first=std::max(b.first,t);b.second=std::max(b.second,th.second);}});
        st.enemiesSeen=enemies.size();
        struct Body {uint64_t id=0,entity=0;pc::Vec3 at{};bool crouched=false;};
        std::vector<pc::Player> players;std::vector<Body> bodies;std::vector<mod::perceive::View> views;
        for(const auto& o:othersShown){
            const auto& q=o.render.state.position;
            Body b;b.id=o.id;b.entity=otherBodies?otherBodies->entity(o.id):0;b.crouched=(o.render.state.flags&ds::Crouch)!=0;
            if(std::isfinite(q[0])&&std::isfinite(q[1])&&std::isfinite(q[2]))b.at={q[0],q[2],q[1]};   // the core's State: y up
            pc::Player p;p.id=o.id;p.shown=o.visible&&o.connected&&std::isfinite(q[0]);p.bodyLive=b.entity!=0;
            p.able=mod::authority::ableOfFlags(o.render.state.flags);
            const auto h=steer->ableHeard.find(o.id);if(h!=steer->ableHeard.end()&&now>=h->second.second&&now-h->second.second<=AbleFreshMs)p.able=h->second.first;   // what he says himself
            p.cutscene=!o.visible&&o.connected&&(o.render.state.flags&ds::PrivateRoom)==0&&!o.render.stale;   // visible is false in a cutscene or event (the core's rule) and a connected, fresh player has none
            // safeZone: no reader exists for another player's job zones (hostile.h's flag is the local porter's own and nothing sets it), so it stays false.
            p.poseAgeMs=o.render.stale?2*pc::PoseFreshMs:0;
            for(const auto& e:enemies){const double dx=e[0]-b.at[0],dy=e[1]-b.at[1],dz=e[2]-b.at[2];p.enemyM=std::min(p.enemyM,std::sqrt(dx*dx+dy*dy+dz*dz));}
            players.push_back(p);bodies.push_back(b);
            pc::View v;v.id=o.id;v.able=p.able;v.blocked=pc::hard(pc::eligible(p,gate,true));
            if(const auto bl=blows.find(o.id);bl!=blows.end()){v.threat=bl->second.first;v.hitAt=bl->second.second;}
            views.push_back(v);}
        const auto orders=st.tracker.tick(now,gate,players);
        st.planned+=orders.size();
        if(st.bound&&st.stim&&!apply&&st.sensor)st.sensor->publish(config.playerId,ownAble(),views);
        if(st.bound&&st.stim&&apply){
            const auto& calls=st.calls;   // for the resource's height offset only (reads)
            float height=0;
            const uint64_t res=calls.resource?calls.resource(anchor.entity):0;
            if(res&&sampler)sampler->read(res+pc::stim::ResourceHeight,&height,4);
            if(!st.resourceNoted&&anchor.entity){st.resourceNoted=true;float life=0;   // the live check of the resource: Sam+0x58 -> +0x3b0, its life (-1 for ever) and height offset
                if(res&&sampler)sampler->read(res+pc::stim::ResourceLife,&life,4);
                uint64_t mgr0=0;int32_t pool0=-1;if(sampler&&sampler->read(sampler->base+pc::stim::ManagerGlobal,&mgr0,8)&&mgr0)sampler->read(mgr0+pc::stim::PoolOff+pc::stim::PoolCountOff,&pool0,4);
                note(("PERCEIVE resource "+std::to_string(res)+" life "+std::to_string(life)+" pool count at start "+std::to_string(pool0)+" height offset "+std::to_string(height)+"\n").c_str());}
            for(const auto& o:orders)if(o.kind==pc::Order::Release)st.stim->release(o.player,tickId);
            for(size_t i=0;i<players.size();++i){
                const auto& p=players[i];const auto& b=bodies[i];
                if(!st.tracker.holds(p.id))continue;
                const auto at=pc::stimulusPlace(b.at,height);
                const auto v=pc::velocity(st.motion[p.id],at,now);
                const std::string refused=st.stim->place(p.id,b.entity,anchor.entity,at,v,b.crouched?0.6f:1.0f,tickId);
                if(!refused.empty()){st.tracker.failed(p.id,now);if(++st.refusedNoted<=5)note(("PERCEIVE the stimulus of player "+std::to_string(p.id)+" was refused: "+refused+"\n").c_str());}
                else ++st.placed;}
            st.stim->tick(tickId);
            if(st.sensor)st.sensor->publish(config.playerId,ownAble(),views);}
        for(auto it=st.motion.begin();it!=st.motion.end();)it=st.tracker.holds(it->first)?std::next(it):st.motion.erase(it);
        if(now>=st.noteAt+10000&&(st.planned||st.placed)){st.noteAt=now;
            note(("PERCEIVE enemies "+std::to_string(enemies.size())+" players "+std::to_string(players.size())+" held "+std::to_string(st.tracker.held())+" planned "+std::to_string(st.planned)
                +" placed "+std::to_string(st.placed)+(st.bound?"":(apply?" (not bound: "+st.why+")":" (group_enemy_perceive_apply is off: nothing is written)"))+"\n").c_str());
            if(st.bound&&st.stim){const auto& c=st.stim->counters();   // what the game took: the stimuli made and released, the guard's calls, the sensor's picks (the live checks read these)
                uint64_t mgr=0;int32_t pool=-1;if(sampler&&sampler->read(sampler->base+pc::stim::ManagerGlobal,&mgr,8)&&mgr)sampler->read(mgr+pc::stim::PoolOff+pc::stim::PoolCountOff,&pool,4);   // the visual pool's node count: back to its start once the stimuli are gone
                std::string t="PERCEIVE stimuli pool count "+std::to_string(pool)+" held "+std::to_string(st.stim->count())+" made "+std::to_string(c.made)+" updated "+std::to_string(c.updated)+" released "+std::to_string(c.released)+" removed "+std::to_string(c.removed)+" lost "+std::to_string(c.lost)+" refused "+std::to_string(c.refused)+" guarded "+std::to_string(c.guarded)+" faults "+std::to_string(c.faults)+" guard calls "+std::to_string(pc::hook::guardCalls());
                {const auto k=pc::hook::cost();t+=" guard ns "+std::to_string(k.guardNs)+" sensor detour calls "+std::to_string(k.sensorCalls)+" ns "+std::to_string(k.sensorNs)+" max ns "+std::to_string(k.sensorMaxNs);}
                if(st.sensor){const auto k=st.sensor->counters();t+=" sensor calls "+std::to_string(k.calls)+" skipped "+std::to_string(k.skipped)+" swapped "+std::to_string(k.swapped)+" cleared "+std::to_string(k.cleared)+" picks "+std::to_string(k.picks)+" changes "+std::to_string(k.changes)+" unknown records "+std::to_string(k.unknownRecords)+" no channels "+std::to_string(k.noChannels)+" no player channel "+std::to_string(k.noPlayerChannel)+" empty player channel "+std::to_string(k.emptyPlayerChannel)+" channel types seen "+std::to_string(k.typesSeen)+" faults "+std::to_string(k.faults)
                    +" bucket "+std::to_string(k.lastCount)+" self "+std::to_string(k.lastSelf);   // the player channel the last call read (bounded to 4): owner@decimetres:id
                    for(size_t i=0;i<k.lastCount&&i<4;++i)t+=" r"+std::to_string(i)+" p"+std::to_string(k.lastOwners[i])+"@"+std::to_string(int(k.lastMetres[i]*10.0f))+"dm id"+std::to_string(k.lastStimIds[i]);}
                note((t+"\n").c_str());}}
    }
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
