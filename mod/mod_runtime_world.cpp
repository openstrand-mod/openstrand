#include "runtime.h"
#include "image.h"
#include "runtime_worldmules.h"
#include "baggagegate.h"
#include "runtime_trapsteer.h"
#include "enemypuppet_layout.h"

// The world's own camp MULEs and Demens under the authority and puppets scheme (worldmules.h; docs/reference/features/enemies.md
// "MULEs that react to every Sam"), and the parts of the trap members' code that both share: the iteration over every member
// with an authority, its AI's sleep and wake, a puppet's placing.
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    namespace {
    std::string hexKey(uint64_t k){std::ostringstream o;o<<"0x"<<std::hex<<k;return o.str();}
    std::string uuidText(const std::array<uint8_t,16>& u){std::ostringstream o;o<<std::hex<<std::setfill('0');for(uint8_t b:u)o<<std::setw(2)<<unsigned(b);return o.str();}
#ifdef MOD_FAKE_NETWORK
    uint64_t herdKey(uint64_t actor){return actor>=0x10000?(actor-0x10000)/0x1000:0;}   // worldmules.h Herd::mules: address 0x10000 + key * 0x1000
#endif
    }
#ifdef _WIN32
    namespace {
    // The world's listener (entity_listener; entityreg.h): the game calls slot 0 on every add (the game thread and its
    // workers) and slot 1 on every removal, inside the world's lock. Each only posts to the registry's queue; nothing in
    // it calls the game. Slots past 1 do nothing (the game is not known to call them). Static: as long as the module.
    struct WorldListener;
    void listenerAdded(WorldListener* self,uint64_t entity);
    void listenerRemoved(WorldListener* self,uint64_t entity);
    void listenerNothing(WorldListener*,uint64_t){}
    const void* const listenerSlots[8]={reinterpret_cast<const void*>(&listenerAdded),reinterpret_cast<const void*>(&listenerRemoved),
        reinterpret_cast<const void*>(&listenerNothing),reinterpret_cast<const void*>(&listenerNothing),reinterpret_cast<const void*>(&listenerNothing),
        reinterpret_cast<const void*>(&listenerNothing),reinterpret_cast<const void*>(&listenerNothing),reinterpret_cast<const void*>(&listenerNothing)};
    struct WorldListener { const void* const* vt=listenerSlots; std::atomic<mod::entityreg::Registry*> reg{nullptr}; std::atomic<uint32_t> game{0}; };
    WorldListener worldListener;
    void listenerAdded(WorldListener* self,uint64_t entity){
        try{auto* r=self->reg.load();if(!r||!entity)return;mod::entityreg::Uuid u{};std::memcpy(u.data(),reinterpret_cast<const void*>(entity+mod::game::Entity::UUID),16);
            r->added(entity,u,GetCurrentThreadId()==self->game.load());}catch(...){}}
    void listenerRemoved(WorldListener* self,uint64_t entity){
        try{auto* r=self->reg.load();if(r&&entity)r->removed(entity,GetCurrentThreadId()==self->game.load());}catch(...){}}
    // Whether the listener is in this world's list (read, not locked: the list changes only when a listener is added or
    // removed).
    bool listenerListed(const mod::discovery::Sampler& s,uint64_t w,uint64_t self){
        namespace W=mod::game::World;int32_t n=0;uint64_t data=0;
        if(!s.read(w+W::Listeners,&n,4)||n<0||n>64||!s.read(w+W::ListenerArray,&data,8)||(n&&!data))return false;
        std::vector<uint64_t> v(static_cast<size_t>(n));if(n&&!s.read(data,v.data(),8*v.size()))return false;
        return std::find(v.begin(),v.end(),self)!=v.end();}
    }
#endif
    void Runtime::tickEntityListener(uint64_t now){
#ifdef _WIN32
        if(!config.entityListener||!sampler)return;
        namespace W=mod::game::World;const mod::ImageBase base=sampler->base;const uint64_t self=reinterpret_cast<uint64_t>(&worldListener);
        mod::entityreg::WorldOps ops;
        ops.listed=[this,self](uint64_t w){return listenerListed(*sampler,w,self);};
        ops.add=[this,base,self](uint64_t w){uint64_t vt=0;int32_t n=0;
            if(!sampler->read(w,&vt,8)||vt!=base+mod::bosstrap::leave::WorldClass||!sampler->read(w+W::Listeners,&n,4)||n<0||n>64)return false;   // only the world class this build has
            auto* cs=reinterpret_cast<CRITICAL_SECTION*>(w+W::Lock);EnterCriticalSection(cs);
            reinterpret_cast<int32_t(*)(uint64_t,uint64_t)>(base+W::ArrayAppend)(w+W::Listeners,self);LeaveCriticalSection(cs);return true;};
        ops.remove=[base,self](uint64_t w){reinterpret_cast<void(*)(uint64_t,uint64_t)>(base+W::RemoveListener)(w,self);return true;};
        worldListener.game.store(gameGate.thread());worldListener.reg.store(&entityReg);
        uint64_t world=0;if(!sampler->read(base+W::Slot,&world,8))world=0;
        const bool wasFailed=entityPlace.failed();
        if(entityPlace.step(world,ops)){entityReg.clear();if(entityPlace.on())note("ENTITYREG listening to the world's adds and removals\n");}
        if(entityPlace.failed()&&!wasFailed)note("ENTITYREG the world is not of the class this build knows: not listening\n");
        entityReg.drain();
        if(now>=entityNoteAt){entityNoteAt=now+60000;const auto c=entityReg.counts();
            note(("ENTITYREG "+std::to_string(entityReg.size())+" entities; adds "+std::to_string(c.gameAdds)+" on the game thread, "+std::to_string(c.workerAdds)
                +" on others; removals "+std::to_string(c.removes)+"; dropped "+std::to_string(c.dropped)+"\n").c_str());}
#else
        (void)now;
#endif
    }
    void Runtime::stopEntityListener(){
#ifdef _WIN32
        if(!sampler||!entityPlace.on())return;
        namespace W=mod::game::World;const mod::ImageBase base=sampler->base;const uint64_t self=reinterpret_cast<uint64_t>(&worldListener);
        mod::entityreg::WorldOps ops;
        ops.listed=[this,self](uint64_t w){return listenerListed(*sampler,w,self);};
        ops.remove=[base,self](uint64_t w){reinterpret_cast<void(*)(uint64_t,uint64_t)>(base+W::RemoveListener)(w,self);return true;};
        uint64_t world=0;if(!sampler->read(base+W::Slot,&world,8))world=0;
        entityPlace.stop(world,ops);worldListener.reg.store(nullptr);
#endif
    }
    void Runtime::eachAuthMember(uint64_t now,bool bodies,const std::function<void(const AuthMember&)>& f){
        for(const auto& [key,g]:spawnReg.groups()){
            if((g.state!=mod::spawnreg::State::Alive&&!(bodies&&bodiesKept(g,now)))||!syncAuthority(g))continue;
            auto ws=walkers.find(key);if(ws==walkers.end())continue;
            for(size_t i=0;i<ws->second.size();++i){auto& w=ws->second[i];if(!w.actor)continue;
                const auto mk=trapMemberKey(key,i);if(!mk||!trapAuth.find(*mk))continue;
                AuthMember a;a.key=*mk;a.actor=w.actor;a.w=&w;a.groupKey=key;a.index=i;a.g=&g;
                a.tag="group "+std::to_string(key)+" "+g.p.kind+" member "+std::to_string(i);
                f(a);}}
        for(auto& [key,w]:worldMules->worldWalkers){
            if(!w.actor||!trapAuth.find(key))continue;
            const auto it=worldMules->worldInfo.find(key);   // an actor no look has seen lately may be freed: never read
            if(it==worldMules->worldInfo.end()||now>it->second.seenAt+WorldFreshMs)continue;
            AuthMember a;a.key=key;a.actor=w.actor;a.w=&w;a.world=true;a.tag="world "+hexKey(key);
            f(a);}}
    // ---- The game's AI and actor, or the fake world's herd ---------------------------------------------------------------------
    Runtime::AiOps Runtime::aiOps(uint64_t actor){
        AiOps o;
#ifdef MOD_FAKE_NETWORK
        const uint64_t k=herdKey(actor);if(!k||!fakeHerd.at(k))return o;
        o.reach=true;o.ai=actor;o.state=fakeHerd.asleep(k)?uint8_t(2):uint8_t(0);
#else
        if(!sampler||!awareApi)return o;
        const auto c=mod::mulegoal::read(*sampler,sampler->base,actor);
        if(c.agree()&&c.ai&&*c.ai){o.reach=true;o.ai=*c.ai;o.state=c.state;}
#endif
        return o;}
    void Runtime::aiSleep(const AiOps& o,uint64_t actor){
#ifdef MOD_FAKE_NETWORK
        (void)o;fakeHerd.sleep(herdKey(actor),true);
#else
        (void)actor;if(awareApi&&o.reach)awareApi->sleep(o.ai);
#endif
    }
    void Runtime::aiWake(const AiOps& o,uint64_t actor){
#ifdef MOD_FAKE_NETWORK
        (void)o;fakeHerd.sleep(herdKey(actor),false);
#else
        (void)actor;if(awareApi&&o.reach)awareApi->wake(o.ai);
#endif
    }
    std::optional<std::array<double,3>> Runtime::actorAt(uint64_t actor){
#ifdef MOD_FAKE_NETWORK
        return fakeHerd.at(herdKey(actor));
#else
        std::array<double,3> at{};uint8_t live=0;
        if(!sampler||!actor||!sampler->read(actor+mod::spawners::ActorLive,&live,1)||!live||!sampler->read(actor+mod::spawners::ActorPosition,at.data(),24)||!std::isfinite(at[0])||!std::isfinite(at[1]))return std::nullopt;
        return at;
#endif
    }
    bool Runtime::puppetTeleport(uint64_t actor,const mod::enemyposes::Place& p){
#ifdef MOD_FAKE_NETWORK
        return fakeHerd.teleport(herdKey(actor),p.position);
#else
        return leashTeleport&&leashTeleport(actor,p);
#endif
    }
    void Runtime::ensureLeashApis(){
#ifndef MOD_FAKE_NETWORK
        if(leashTried||!sampler)return;
        leashTried=true;
        try{leashTeleport=mod::enemyposes::nativeTeleport(*sampler);}catch(const std::exception& e){note((std::string("SPAWNREG walking kinds: no teleport: ")+e.what()+"\n").c_str());}
        try{awareApi=mod::mulegoal::nativeAware(*sampler);}catch(const std::exception& e){note((std::string("SPAWNREG walking kinds: no AI calls: ")+e.what()+"\n").c_str());}
#endif
    }
    // ---- A member's AI by this game's rule ---------------------------------------------------------------------------------------
    bool Runtime::authorityAi(uint64_t key,uint64_t actor,Walker& w,bool world,const std::string& head,uint64_t now){
        (void)now;
        const auto* e=trapAuth.find(key);if(!e)return false;
        const bool mine=e->player==config.playerId,nobody=world&&e->player==0;   // nobody: no Sam is near the MULE, it stays native in every game
        const auto ops=aiOps(actor);
        auto info=world?worldMules->worldInfo.find(key):worldMules->worldInfo.end();
        if(mine||nobody){w.puppet=false;
            if(w.slept){
                if(ops.reach){aiWake(ops,actor);w.slept=false;++w.wakes;if(world)++worldMules->worldStat.wakes;
                    note((head+(nobody?" is nobody's (no Sam near it): woken, native\n":" is this game's (epoch "+std::to_string(e->epoch)+"): woken, its own AI\n")).c_str());}
                else if(world)w.slept=false;}   // its AI is gone (the body left): nothing to wake
            return false;}
        if(!w.puppet){w.puppet=true;w.puppetAt=0;}
        // A world copy's AI can come back awake by itself (its body was made again, the camp woke it): asleep again.
        if(world&&w.slept&&ops.reach&&info!=worldMules->worldInfo.end()&&(ops.ai!=info->second.ai||(ops.state&&*ops.state==mod::mulegoal::AiRunning)))w.slept=false;
        if(!w.slept&&ops.reach){aiSleep(ops,actor);w.slept=true;++w.sleeps;if(world){++worldMules->worldStat.sleeps;if(info!=worldMules->worldInfo.end())info->second.ai=ops.ai;}
            note((head+" is player "+std::to_string(e->player)+"'s (epoch "+std::to_string(e->epoch)+"): asleep, a puppet\n").c_str());}
        return true;}
    // A copy about to be put at `at` (its authority's place): off the local Sam's body when enemy_separate says so (enemysep.h). A standing, conscious copy only.
    void Runtime::sepCopy(uint64_t actor,std::array<double,3>& at){
#ifndef MOD_FAKE_NETWORK
        namespace es=mod::enemysep;
        if(!config.enemySeparate||!sampler||!actor)return;
        const auto anchor=anchorNow();if(!anchor.pose.available)return;
        const auto tr=mod::puppet::transform(anchor.pose);
        const es::At sam{tr.position[0],tr.position[1],tr.position[2]};
        uint32_t state=0,seq=0,f88=0;
        if(!sampler->read(actor+mod::game::DSMuleGameActor::LifeState,&state,4)||!sampler->read(actor+mod::game::DSMuleGameActor::LifeFlags,&seq,4)||!sampler->read(actor+mod::game::PuppetMule::Flags,&f88,4))return;
        if(!es::applies(true,true,state,f88,seq))return;
        const double moved=es::separate(sam,mod::enemyposes::heading(tr.rotation),at);
        if(moved>0)sepClosest.pushed(moved);
#else
        (void)actor;(void)at;
#endif
    }
    void Runtime::placePuppet(uint64_t key,uint64_t actor,Walker& w,const std::string& tag,uint64_t now){
        namespace au=mod::authority;
        if(!w.puppet||!w.actor||trapAuth.mine(key,config.playerId))return;   // authorityAi wakes it
        if(enemyAnimPlaces(key,now))return;   // its authority's animation samples place it, every frame
        const auto m=steer->trapMirror.where(key,now);if(!m)return;
        const auto at=actorAt(actor);if(!at)return;
        // Seen by this porter (either end in his view): a long move slides; not seen: put there at once. No camera read: the old rule.
        int seen=-1;
        if(worldMules->puppetViewKnown&&worldMules->puppetView){   // beyond SeenMaxM a jump is not noticed, a slide of 12 m/s is (live: 25 m at 110 m, first met)
            constexpr double SeenMaxM=60;
            auto near=[&](const auto& x){return std::hypot(x[0]-worldMules->puppetView->at[0],x[1]-worldMules->puppetView->at[1])<=SeenMaxM&&mod::authority::seen(*worldMules->puppetView,x);};
            seen=(near(*at)||near(m->at))?1:0;}
        auto target=m->at;sepCopy(actor,target);
        const auto st=au::puppetStep(*at,target,w.puppetAt?now-w.puppetAt:au::PuppetEveryMs,w.puppetYaw,seen);w.puppetAt=now;
        if(!st.move)return;
        mod::enemyposes::Place p;p.position=st.to;p.rotation=mod::enemyposes::upright(st.yaw);   // the mulemove placement (double.h fromState's basis)
        if(puppetTeleport(actor,p)){w.puppetYaw=st.yaw;++w.puppetSteps;
            if(st.snapped&&++w.puppetSnaps%20==1)note(("AUTHORITY "+tag+": puppet "+std::to_string(int(std::hypot(m->at[0]-(*at)[0],m->at[1]-(*at)[1])))+" m off, put there ("+std::to_string(w.puppetSnaps)+" so far)\n").c_str());}}
    // ---- Frozen puppets (enemypuppet.h) ------------------------------------------------------------------------------------------
    mod::enemypuppet::Glue* Runtime::puppetGlueGet(bool world){
#ifdef MOD_FAKE_NETWORK
        (void)world;return nullptr;
#else
        const int i=world?1:0;
        if(!puppetGlue[i]&&!puppetGlueTried[i]&&sampler&&config.groupEnemyPuppets&&config.groupEnemyAuthority){
            puppetGlueTried[i]=true;
            puppetGlue[i]=std::make_unique<mod::enemypuppet::Glue>(*sampler,mod::enemypuppet::GlueSettings{},[this](const std::string& row){note(row.c_str());});
        }
        return puppetGlue[i].get();
#endif
    }
    // The frozen state of one copy, for the lab rows (AUTHORITY, WORLDMULE): a read that never creates the glue.
    bool Runtime::puppetFrozen(uint64_t key,bool world){
        auto* g=puppetGlueGet(world);return g&&g->frozen(key);}
    // The members this game does not hold are frozen with the game's own Occupied message and given back by the lease rules; the pose stream
    // (enemyAnimPlaces) keeps placing them where it does, tickPuppets' slide elsewhere.
    void Runtime::tickPuppetFreeze(uint64_t now,bool world){
        auto* g=puppetGlueGet(world);if(!g)return;
        const bool off=!config.groupEnemyPuppets||!config.groupEnemyAuthority;
        const auto anchor=anchorNow();
        std::array<double,3> porter{};bool porterKnown=false;
        if(anchor.pose.available){const auto p=mod::puppet::transform(anchor.pose).position;porter={p[0],p[1],p[2]};porterKnown=true;}
        std::vector<mod::enemypuppet::GlueMember> list;
        eachAuthMember(now,false,[&](const AuthMember& a){
            if(a.world!=world||!a.w)return;
            mod::enemypuppet::GlueMember m;m.key=a.key;m.actor=a.actor;m.entity=entityOfActor(a.actor);
            m.mine=trapAuth.mine(a.key,config.playerId);
            m.noPlace=enemyAnimPlaces(a.key,now);
            if(const auto w=steer->trapMirror.where(a.key,now)){m.heard=true;m.at=w->at;m.yaw=float(w->heading);sepCopy(a.actor,m.at);}
            const auto at=actorAt(a.actor);
            if(porterKnown&&at)m.distM=std::hypot((*at)[0]-porter[0],(*at)[1]-porter[1]);
            list.push_back(m);});
        const bool cutscene=cache.gated;
        g->tick(list,now,cutscene,off);
    }
    // Where eachAuthMember loses members, counted (said only when no copy is measured): groups listed, alive, with an authority, their walkers, the walkers
    // with an actor, those with an authority entry; the world's walkers, with an actor, with an entry, and fresh.
    std::string Runtime::sepWhyCounts(){
        size_t groups=0,alive=0,synced=0,walks=0,actors=0,entries=0;
        for(const auto& [key,g]:spawnReg.groups()){++groups;if(g.state!=mod::spawnreg::State::Alive)continue;++alive;if(!syncAuthority(g))continue;++synced;
            auto ws=walkers.find(key);if(ws==walkers.end())continue;
            for(size_t i=0;i<ws->second.size();++i){++walks;if(!ws->second[i].actor)continue;++actors;const auto mk=trapMemberKey(key,i);if(mk&&trapAuth.find(*mk))++entries;}}
        size_t world=0,wActors=0,wEntries=0,wFresh=0;
        for(auto& [key,w]:worldMules->worldWalkers){++world;if(!w.actor)continue;++wActors;if(!trapAuth.find(key))continue;++wEntries;
            const auto it=worldMules->worldInfo.find(key);if(it!=worldMules->worldInfo.end()&&mod::nowMs()<=it->second.seenAt+WorldFreshMs)++wFresh;}
        return std::to_string(groups)+" group(s), "+std::to_string(alive)+" alive, "+std::to_string(synced)+" with an authority; walkers "+std::to_string(walks)+", with an actor "+std::to_string(actors)
            +", with an authority entry "+std::to_string(entries)+"; world walkers "+std::to_string(world)+", with an actor "+std::to_string(wActors)+", with an entry "+std::to_string(wEntries)+", fresh "+std::to_string(wFresh);
    }
    // The closest a copy of another game's member (a trap member or a world MULE this game does not hold) comes to the local Sam: a look every 200 ms at
    // every such copy, whatever the puppets do (no glue, no leash call and no slot is needed), and the ENEMYSEP line (enemysep.h Closest).
    void Runtime::tickEnemySep(uint64_t now){
        // Not gated on group_enemy_authority: a trap's own sync=authority option (the default trap MULEs) follows its members without
        // that key, and the first live runs measured nothing because of it (2026-12-13).
        if(!sampler||now<sepAt)return;
        sepAt=now+200;
        // Why nothing is measured, said when it changes and again every minute while it holds (a silent run said nothing before).
        auto why=[&](const std::string& t){if(t==sepWhy&&now<sepWhyAt)return;sepWhy=t;sepWhyAt=now+60000;note(("ENEMYSEP "+t+"\n").c_str());};
        if(!sepRan){sepRan=true;note("ENEMYSEP tick running (followed copies are measured every 200 ms)\n");}
        const auto anchor=anchorNow();if(!anchor.pose.available){why("no porter pose yet, nothing measured");return;}
        const auto p=mod::puppet::transform(anchor.pose).position;
        const mod::enemysep::At sam{p[0],p[1],p[2]};
        size_t seen=0,mine=0,noPlace=0,looked=0;
        eachAuthMember(now,false,[&](const AuthMember& a){
            ++seen;
            if(trapAuth.mine(a.key,config.playerId)){++mine;return;}
            if(const auto at=actorAt(a.actor)){sepClosest.look(a.key,sam,*at,now);++looked;}else ++noPlace;});
        if(!looked)why(seen?"no followed copy to measure: "+std::to_string(seen)+" member(s) known, "+std::to_string(mine)+" run by this game, "+std::to_string(noPlace)+" without a place"
                           :"no members known: "+sepWhyCounts());
        else sepWhy.clear();
        if(const auto row=sepClosest.line(now);!row.empty())note(row.c_str());
    }
    // ---- A camp's say (authority_camp.h) --------------------------------------------------------------------------------------------
    std::optional<mod::authority::CampGate> Runtime::campGate(uint64_t group,const std::vector<CampMember>& members,const std::vector<mod::authority::Sam>& sams,uint64_t now){
        (void)sams;
        if(!config.groupEnemyCampGate||members.empty())return std::nullopt;
        namespace ac=mod::authority::camp;
        ac::Env e;
        for(const auto& m:members){
            ac::Member x;x.at=m.at;
#ifdef MOD_FAKE_NETWORK
            x.phase=0;
#else
            int32_t ph=-1;
            // The phase of a member's own AI is live only in the game that runs it (a puppet's is asleep: stale); a camp this game runs none of is "unloaded".
            if(m.loaded&&sampler&&sampler->read(m.actor+mod::muleengage::ActorPhase,&ph,4)&&ph>=0&&ph<=int(ac::PhaseMax))x.phase=uint8_t(ph);
#endif
            e.members.push_back(x);
            if(m.loaded)e.loaded=true;
        }
#ifdef MOD_FAKE_NETWORK
        e.loaded=true;
#else
        e.loaded=false;for(const auto& m:members)if(m.loaded)e.loaded=true;
#endif
        const uint64_t last=trapAuth.lastChange(group);
        e.sinceChangeMs=last&&now>=last?now-last:~uint64_t(0);
        e.flips=campFlips[group].within(now);
        return ac::gateFor(e);
    }
    // sync=authority's puppets (authority.h): each copy of another game's member placed toward the authority's place
    // (trapsteer::Mirror::where, carried forward by its speed) in small steps every PuppetEveryMs, its AI asleep.
    void Runtime::tickPuppets(uint64_t now,bool worldOnly){
        uint64_t& gate=worldOnly?worldMules->worldPuppetAt:steer->puppetTickAt;
        if(!sampler||now<gate)return;
        ensureLeashApis();
#ifndef MOD_FAKE_NETWORK
        if(!leashTeleport)return;
#endif
        gate=now+mod::authority::PuppetEveryMs;
        worldMules->puppetViewKnown=false;worldMules->puppetView.reset();
        if(worldOnly){   // the camera the HUD draws with, while a world copy may have to move far
            puppetWantCamera=!worldMules->worldWalkers.empty();
            mod::hudmarkers::wantCamera(puppetWantCamera||groupPingPress.holding()||shotAimWantCamera||selfViewWantCamera);
            const auto anchor=anchorNow();
            if(puppetWantCamera&&anchor.pose.available){const auto p=mod::puppet::transform(anchor.pose).position;
                mod::hudmarkers::Camera cam;bool got=false;
#ifndef MOD_FAKE_NETWORK
                got=mod::hudmarkers::camera(cam);
#else
                if(fakeCamera){cam=*fakeCamera;got=true;}
#endif
                if(got){worldMules->puppetView=mod::authority::view(cam.at,cam.rot,{p[0],p[1],p[2]});worldMules->puppetViewKnown=worldMules->puppetView.has_value();}}}
        eachAuthMember(now,false,[&](const AuthMember& a){if(a.world==worldOnly)placePuppet(a.key,a.actor,*a.w,a.tag,now);});
        tickPuppetFreeze(now,worldOnly);}
    // ---- The world's MULEs ---------------------------------------------------------------------------------------------------------
    bool Runtime::worldPuppetsHeld(){for(const auto& [key,w]:worldMules->worldWalkers)if(w.puppet||w.slept)return true;return false;}
    // The baggage gate's view (baggagegate.h): the carrier component (actor+0xe58) of each MULE followed here for another game, read only
    // through an actor a fresh look saw; whether this game runs a MULE itself (a walker neither a puppet nor asleep by the rule).
    Runtime::GateView Runtime::worldPuppetCarriers(uint64_t now){
        GateView v;
        for(const auto& [key,w]:worldMules->worldWalkers){
            if(!(w.puppet||w.slept)){v.runs=true;continue;}
            v.held=true;
            const auto it=worldMules->worldInfo.find(key);
            if(it==worldMules->worldInfo.end()||now>it->second.seenAt+WorldFreshMs||!it->second.actor||!sampler)continue;
            uint64_t c=0;
            if(sampler->read(it->second.actor+mod::baggagegate::ActorCarrierPtr,&c,8)&&c&&v.carriers.size()<mod::baggagegate::PuppetsMax)v.carriers.push_back(c);}
        return v;}
    // The world went (another porter entity): every actor, AI and entity the records name is the old world's; nothing is called.
    void Runtime::worldForget(const char* why){
        puppetGlue[1].reset();puppetGlueTried[1]=false;   // the old world's actors: nothing is posted
        if(!worldMules->worldWalkers.empty()||!worldMules->worldInfo.empty()||!worldMules->worldFollowed.empty())note(("WORLDMULE the world changed ("+std::string(why)+"): "+std::to_string(worldMules->worldWalkers.size())+" member(s) forgotten, nothing woken\n").c_str());
        worldMules->worldStat.forgotten+=worldMules->worldWalkers.size();
        worldMules->worldWalkers.clear();worldMules->worldInfo.clear();worldMules->worldFollowed.clear();worldHandled.clear();}
    // Copies this game stopped following (or must give back): woken when asleep, their wraps undone, their records dropped.
    void Runtime::worldWake(const std::vector<uint64_t>& keys,const char* why,uint64_t now){
        (void)now;
        for(auto key:keys){auto w=worldMules->worldWalkers.find(key);auto i=worldMules->worldInfo.find(key);
            if(w==worldMules->worldWalkers.end()||i==worldMules->worldInfo.end()){worldMules->worldWalkers.erase(key);worldMules->worldInfo.erase(key);continue;}
            const auto ops=aiOps(w->second.actor);
            const bool asleep=ops.reach&&ops.state&&*ops.state!=mod::mulegoal::AiRunning;   // a new AI (the body came back) runs: nothing to wake
            if(w->second.slept&&asleep){aiWake(ops,w->second.actor);++w->second.wakes;++worldMules->worldStat.wakes;
                note(("WORLDMULE "+hexKey(key)+" "+uuidText(i->second.uuid)+" is not followed any more ("+why+"): woken\n").c_str());}
            else if(w->second.slept)note(("WORLDMULE "+hexKey(key)+" "+uuidText(i->second.uuid)+" is not followed any more ("+why+"): its AI is not asleep any more, nothing to wake\n").c_str());
            poseRelease(key);
            worldMules->worldWalkers.erase(w);worldMules->worldInfo.erase(i);}}
    void Runtime::worldRestore(uint64_t now){
        if(worldMules->worldWalkers.empty()||!sampler||worldMules->worldPaused)return;
        const auto anchor=anchorNow();if(!anchor.pose.available||anchor.entity!=worldMules->worldPorter)return;
#ifdef MOD_FAKE_NETWORK
        const auto mules=fakeHerd.mules();
#else
        const auto mules=censusNow().mules(*sampler);
#endif
        std::vector<mod::worldmules::Kept> kept;
        for(const auto& [key,w]:worldMules->worldWalkers){const auto i=worldMules->worldInfo.find(key);if(i==worldMules->worldInfo.end())continue;
            mod::worldmules::Kept k;k.key=key;k.address=w.actor;k.id=i->second.id;k.uuid=i->second.uuid;k.slept=w.slept;kept.push_back(k);}
        const auto rel=mod::worldmules::release(kept,{},mules,!mules.empty(),true);
        worldWake(rel.wake,"the feature module is reloaded",now);
        for(auto key:rel.forget){worldMules->worldWalkers.erase(key);worldMules->worldInfo.erase(key);}}
    void Runtime::tickWorldMules(uint64_t now,std::vector<mod::trapsteer::Member>& mine,std::set<uint64_t>& authKeys,std::vector<mod::authority::Sam>& sams,bool& samsRead){
        namespace wm=mod::worldmules;namespace au=mod::authority;namespace ts=mod::trapsteer;
        const bool want=config.groupEnemyAuthority&&crowd&&sampler;
        if(!want&&worldMules->worldWalkers.empty()&&worldMules->worldInfo.empty()&&worldMules->worldFollowed.empty()){worldHandled.clear();return;}
        authKeys.insert(worldMules->worldFollowed.begin(),worldMules->worldFollowed.end());   // what stays tracked while this look reads nothing
        if(!sampler)return;
        ensureLeashApis();
        const auto anchor=anchorNow();const uint64_t world=anchor.pose.available?anchor.entity:0;
        bool going=false;
#ifndef MOD_FAKE_NETWORK
        {const auto g=worldGoing();going=g.first||g.second;}
        going=going||(cache.local.flags&ds::PrivateRoom)!=0;
#endif
        // No porter, loading, Game Over or a private room: nothing is read or written (the world frees its actors). What was put to
        // sleep stays recorded: it is woken once the same world is back and its actors are in the list, forgotten when it is another.
        if(!world||going){worldMules->worldPaused=true;return;}
        if(worldMules->worldPorter&&world!=worldMules->worldPorter)worldForget("another porter");
        worldMules->worldPorter=world;worldMules->worldPaused=false;
        ++worldMules->worldStat.looks;
#ifdef MOD_FAKE_NETWORK
        const auto mules=fakeHerd.mules();
#else
        const auto mules=censusNow().mules(*sampler);
#endif
        const bool readable=!mules.empty();
        const bool following=want&&cache.available&&!cache.gated;
        const auto p=mod::puppet::transform(anchor.pose).position;const wm::Vec3 here{p[0],p[1],p[2]};
        if(!samsRead){sams=liveSams();samsRead=true;}
        std::optional<double> otherM;
        for(const auto& s:sams)if(s.player!=config.playerId){const double d=std::hypot(s.at[0]-here[0],s.at[1]-here[1]);if(!otherM||d<*otherM)otherM=d;}
        const auto picks=wm::select(mules,here,worldMules->worldFollowed,following,otherM,worldMules->worldHeard.fresh(now),config.playerId);
        std::set<uint64_t> now_;
        for(const auto& pk:picks){const auto& m=mules[pk.index];
            now_.insert(pk.key);
            auto& info=worldMules->worldInfo[pk.key];auto& w=worldMules->worldWalkers[pk.key];
            if(w.actor!=m.address){const bool was=w.actor!=0;w=Walker{};w.actor=m.address;if(was)info.ai=0;}
            info.actor=m.address;info.id=m.id;info.uuid=m.uuid;info.enemyKey=mod::enemies::key(m.uuid);info.group=pk.group;info.at=m.position;info.metres=pk.metres;info.seenAt=now;
#ifdef MOD_FAKE_NETWORK
            info.body=true;   // the fake world's actors have no memory to read
#else
            info.body=wm::canRun(entityOfActor(m.address));   // the census's read of its body (entityreg.h)
#endif
            trapAuth.track(pk.key,0,now,pk.group,au::WorldFirstM);
            if(pk.remote&&trapAuth.of(pk.key)==0){   // another game's MULE said near this porter: its authority is taken as heard, its place goes to the mirror
                trapAuth.heard(pk.key,pk.player,pk.epoch,now);steer->trapMirror.member(pk.key,trapAuth.of(pk.key));
                ds::broadcast::SteerNews n;n.source=pk.player;ds::broadcast::SteerGroup g;ds::broadcast::SteerPose sp;sp.key=pk.key;sp.position=pk.at;sp.flags=ts::Alive;g.poses.push_back(sp);n.groups.push_back(g);
                steer->trapMirror.heard(n,now);
                note(("WORLDMULE "+hexKey(pk.key)+" "+uuidText(m.uuid)+": followed for the place player "+std::to_string(pk.player)+" says ("+std::to_string(int(std::hypot(pk.at[0]-m.position[0],pk.at[1]-m.position[1])))+" m from this game's copy)\n").c_str());}
            worldMules->worldHeard.forget(pk.key);
            std::optional<au::Vec3> place=m.position;   // this game's own copy, when its authority is silent or nobody's
            if(!trapAuth.mine(pk.key,config.playerId)){if(const auto at=steer->trapMirror.where(pk.key,now))place=at->at;}
            std::optional<au::CampGate> gate;
            if(info.body){std::vector<CampMember> camp;
                for(const auto& q:picks)if(q.group==pk.group){const auto& qm=mules[q.index];CampMember c;c.key=q.key;c.actor=qm.address;c.at=qm.position;
                    c.loaded=trapAuth.mine(q.key,config.playerId)&&worldMules->worldInfo[q.key].body;camp.push_back(c);}
                gate=campGate(pk.group,camp,sams,now);}
            const auto why=info.body?trapAuth.decide(pk.key,place,sams,config.playerId,now,gate?&*gate:nullptr):au::Why::None;   // no body here: followed, never claimed
            if(why!=au::Why::None&&why!=au::Why::First)campNoted(pk.group,now);   // a first claim is not a hand-over
            if(why!=au::Why::None){++worldMules->worldStat.claims;
                note(("WORLDMULE "+hexKey(pk.key)+" "+uuidText(m.uuid)+": this game takes it ("+au::name(why)+", epoch "+std::to_string(trapAuth.find(pk.key)->epoch)+authorityScores(pk.key,sams,now)+")\n").c_str());}
            steer->trapMirror.member(pk.key,trapAuth.of(pk.key));
            const auto* e=trapAuth.find(pk.key);
            if(e&&e->player==config.playerId&&info.body){ts::Member s;s.key=au::withEpoch(pk.key,e->epoch);s.at=m.position;s.flags=ts::Alive|memberAttacking(pk.key,now);mine.push_back(s);}
            authorityAi(pk.key,m.address,w,true,"WORLDMULE "+hexKey(pk.key)+" "+uuidText(m.uuid),now);}
        // What stopped being followed: slept copies woken (when their actor is in this look), the rest dropped.
        std::vector<mod::worldmules::Kept> kept;
        for(const auto& [key,w]:worldMules->worldWalkers){const auto i=worldMules->worldInfo.find(key);if(i==worldMules->worldInfo.end())continue;
            mod::worldmules::Kept k;k.key=key;k.address=w.actor;k.id=i->second.id;k.uuid=i->second.uuid;k.slept=w.slept;kept.push_back(k);}
        const auto rel=wm::release(kept,now_,mules,readable,!following);
        if(!rel.wake.empty())worldWake(rel.wake,following?"out of reach, or no other player near":"the option is off or this game is not in play",now);
        for(auto key:rel.forget){auto w=worldMules->worldWalkers.find(key);
            if(w!=worldMules->worldWalkers.end()&&w->second.slept)note(("WORLDMULE "+hexKey(key)+": a slept copy is not in the list any more: dropped without a call\n").c_str());
            ++worldMules->worldStat.forgotten;worldMules->worldWalkers.erase(key);worldMules->worldInfo.erase(key);}
        worldMules->worldFollowed=now_;authKeys.insert(now_.begin(),now_.end());
        worldHandled.clear();
        for(const auto& key:now_)if(const auto* e=trapAuth.find(key);e&&e->player!=0){const auto i=worldMules->worldInfo.find(key);if(i!=worldMules->worldInfo.end())worldHandled.insert(i->second.enemyKey);}
        if(now>=worldMules->worldNoteAt&&(!now_.empty()||worldMules->worldStat.sleeps||worldMules->worldStat.wakes)){worldMules->worldNoteAt=now+10000;
            size_t mineN=0,puppetN=0;for(auto key:now_){const auto* e=trapAuth.find(key);if(e&&e->player==config.playerId)++mineN;else if(e&&e->player)++puppetN;}
            note(("WORLDMULE followed "+std::to_string(now_.size())+" mine "+std::to_string(mineN)+" puppets "+std::to_string(puppetN)+" claims "+std::to_string(worldMules->worldStat.claims)+" sleeps "+std::to_string(worldMules->worldStat.sleeps)
                +" wakes "+std::to_string(worldMules->worldStat.wakes)+" forgotten "+std::to_string(worldMules->worldStat.forgotten)+" looks "+std::to_string(worldMules->worldStat.looks)+"\n").c_str());}
    }
    void Runtime::runWorldMules(){
        const uint64_t now=mod::nowMs();size_t n=0;
        for(const auto& [key,i]:worldMules->worldInfo){
            const auto* e=trapAuth.find(key);const auto w=worldMules->worldWalkers.find(key);
            std::ostringstream o;o<<"WORLDMULE key "<<hexKey(key)<<" uuid "<<uuidText(i.uuid)<<" actor "<<hexKey(i.actor);
            if(!e){o<<" player - epoch - mine no native yes puppet no asleep "<<(w!=worldMules->worldWalkers.end()&&w->second.slept?"yes":"no")<<" frozen no cond - engaged - porter_m "<<int(i.metres)<<" untracked";}
            else{o<<" player "<<(e->player?std::to_string(e->player):std::string("-"))<<" native "<<(e->player?"no":"yes")<<" epoch "<<int(e->epoch)<<" mine "<<(e->player==config.playerId?"yes":"no")<<" puppet "<<(w!=worldMules->worldWalkers.end()&&w->second.puppet?"yes":"no")
                <<" asleep "<<(w!=worldMules->worldWalkers.end()&&w->second.slept?"yes":"no")<<" frozen "<<(puppetFrozen(key,true)?"yes":"no");
                std::string cond="-";if(const auto h=hitActorOf(key))if(const auto v=readVitals(*h))cond=mod::enemyhit::conditionName(v->cond);
                const auto eng=engageView(key);
                o<<" cond "<<cond<<" engaged "<<(eng?eng->engaged:std::string("-"))<<" porter_m "<<int(i.metres)<<" heard_ms "<<(now-e->heardAt);}
            {std::array<double,3> at{};if(sampler->read(i.actor+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0]))o<<std::fixed<<std::setprecision(2)<<" at "<<at[0]<<" "<<at[1]<<" "<<at[2];}
            o<<"\n";note(o.str().c_str());++n;}
        note(("WORLDMULE "+std::to_string(n)+" member(s), this game player "+std::to_string(config.playerId)+", followed "+std::to_string(worldMules->worldFollowed.size())+", handled "+std::to_string(worldHandled.size())
            +", claims "+std::to_string(worldMules->worldStat.claims)+" sleeps "+std::to_string(worldMules->worldStat.sleeps)+" wakes "+std::to_string(worldMules->worldStat.wakes)+" forgotten "+std::to_string(worldMules->worldStat.forgotten)
            +", down events ignored "+std::to_string(enemyWorldIgnored)+(worldMules->worldPaused?" (paused: loading)":"")+(config.groupEnemyAuthority?"":" (option off)")+"\n").c_str());}
#ifdef MOD_FAKE_NETWORK
    void Runtime::testWorldMule(uint64_t key,uint64_t* out){
        for(const auto& [k,i]:worldMules->worldInfo)if(i.enemyKey==key){const auto* e=trapAuth.find(k);const auto w=worldMules->worldWalkers.find(k);
            out[0]=worldMules->worldFollowed.count(k)?1:0;out[1]=e?e->player:0;out[2]=e?e->epoch:0;out[4]=worldHandled.count(key)?1:0;out[5]=w!=worldMules->worldWalkers.end()?w->second.puppetSteps:0;}
    }
#endif
#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
