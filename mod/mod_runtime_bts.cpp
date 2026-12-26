#include "runtime.h"
#include "runtime_worldbts.h"
#include "runtime_trapsteer.h"

// The world's own gazers under the authority and puppets scheme (btworld.h; docs/reference/features/enemies.md "MULEs that react to every
// Sam"): the members' selection and authority each look, the AI's sleep and wake, the suppression of a puppet's detection, the puppets'
// placing every frame, the awake copies' places said, and the life a hit took on a puppet. The table, the STEER, the ACT samples, the
// pose stream and the hits are the MULEs' (mod_runtime_world.cpp, mod_runtime_registry.cpp); this file only adds the gazer's own parts.
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    namespace {
    namespace bp=mod::btprobe;
    std::string hexKey(uint64_t k){std::ostringstream o;o<<"0x"<<std::hex<<k;return o.str();}
    std::string uuidText(const std::array<uint8_t,16>& u){std::ostringstream o;o<<std::hex<<std::setfill('0');for(uint8_t b:u)o<<std::setw(2)<<unsigned(b);return o.str();}
    // A gazer's chain as btprobe.h validates it: the actor is live and a gazer actor, still owns its entity, the entity's DSAIIndividualComponent
    // has two agreeing AI pointers and its AI is a DSAIIndividual with a state byte; k: its knowledge component when that reads as the class.
    struct Chain {bool ok=false;uint64_t ai=0,k=0;uint8_t state=0;};
    Chain chainOf(const mod::discovery::Sampler& s,uint64_t actor,uint64_t entity){
        Chain c;uint8_t live=0;uint64_t vt=0;
        if(!actor||!entity||!s.read(actor+mod::game::GameActor::Live,&live,1)||!live||!s.read(actor,&vt,8)||vt!=s.base+mod::game::DSGazerGameActor::Vtable||mod::actorlayout::actorEntity(s,actor)!=entity)return c;
        bp::Ref r;r.kind=bp::Kind::Gazer;r.actor=actor;r.entity=entity;
        const bp::Bt b=bp::read(s,s.base,r,{},false);
        if(!b.ai.why.empty()||!b.ai.ai||!b.ai.sleep||!b.ai.classOk||!b.ai.agree)return c;
        c.ok=true;c.ai=*b.ai.ai;c.state=*b.ai.sleep;if(b.k&&b.kValid)c.k=*b.k;
        return c;}
    }
    bool Runtime::wbtApi(){
        if(wbt->wbtNativeTried)return wbt->wbtNative.has_value();
        wbt->wbtNativeTried=true;
        try{wbt->wbtNative=bp::native(*sampler);}catch(const std::exception& e){note((std::string("WORLDBT unavailable: ")+e.what()+"\n").c_str());health.refuse("group_gazer_authority","gazers do not react to every Sam here (the game's gazer calls differ); each game's own gazers act",mod::nowMs());return false;}
        if(!wbt->wbtNative->unavailable.empty()||!wbt->wbtNative->sleep||!wbt->wbtNative->wake||!wbt->wbtNative->setEntity||!wbt->wbtNative->setActor||!wbt->wbtNative->pauseInstall||!wbt->wbtNative->pauseSet){
            note(("WORLDBT unavailable: "+(wbt->wbtNative->unavailable.empty()?std::string("a native call is missing"):wbt->wbtNative->unavailable)+"\n").c_str());health.refuse("group_gazer_authority","gazers do not react to every Sam here (the game's gazer calls differ); each game's own gazers act",mod::nowMs());wbt->wbtNative.reset();return false;}
        // The suppression levers are pinned by bytes (btprobe.h "Pause"): without them no gazer is put to sleep, every one stays native.
        if(const auto why=wbt->wbtNative->pauseInstall();!why.empty()){note(("WORLDBT unavailable: the knowledge wrap is refused ("+why+"): gazers stay native\n").c_str());health.refuse("group_gazer_authority","gazers do not react to every Sam here (the game's gazer calls differ); each game's own gazers act",mod::nowMs());wbt->wbtNative.reset();return false;}
        return true;}
    // The knowledge components whose update is skipped: those of the slept puppets, nothing else.
    void Runtime::wbtSuppress(){
        if(!wbt->wbtNative||!wbt->wbtNative->pauseSet)return;
        std::vector<uint64_t> ks;
        for(const auto& [key,w]:wbt->wbtWalkers){const auto i=wbt->wbtInfo.find(key);if(w.puppet&&w.slept&&i!=wbt->wbtInfo.end()&&i->second.k&&i->second.wrapped)ks.push_back(i->second.k);}
        wbt->wbtNative->pauseSet(ks);}
    // The world went: every actor, AI and entity the records name is the old world's; nothing is called.
    void Runtime::wbtForget(const char* why){
        if(!wbt->wbtWalkers.empty()||!wbt->wbtInfo.empty()||!wbt->wbtFollowed.empty())note(("WORLDBT the world changed ("+std::string(why)+"): "+std::to_string(wbt->wbtWalkers.size())+" member(s) forgotten, nothing woken\n").c_str());
        wbt->wbtStat.forgotten+=wbt->wbtWalkers.size();
        wbt->wbtWalkers.clear();wbt->wbtInfo.clear();wbt->wbtFollowed.clear();wbt->wbtMineEntity.clear();wbt->wbtPuppetEntity.clear();wbt->wbtSpeeds.clear();
        if(wbt->wbtNative&&wbt->wbtNative->pauseSet)wbt->wbtNative->pauseSet({});}
    void Runtime::wbtWake(const std::vector<uint64_t>& keys,const char* why){
        for(auto key:keys){auto w=wbt->wbtWalkers.find(key);auto i=wbt->wbtInfo.find(key);
            if(w==wbt->wbtWalkers.end()||i==wbt->wbtInfo.end()){wbt->wbtWalkers.erase(key);wbt->wbtInfo.erase(key);continue;}
            if(w->second.slept&&wbt->wbtNative&&sampler){
                const auto c=chainOf(*sampler,i->second.actor,i->second.entity);float life=1;sampler->read(i->second.actor+mod::btprobe::ActorLife,&life,4);
                if(c.ok&&life>0&&c.state!=mod::mulegoal::AiRunning){wbt->wbtNative->wake(c.ai);++w->second.wakes;++wbt->wbtStat.wakes;
                    note(("WORLDBT "+hexKey(key)+" "+uuidText(i->second.uuid)+" is not followed any more ("+why+"): woken\n").c_str());}
                else note(("WORLDBT "+hexKey(key)+" "+uuidText(i->second.uuid)+" is not followed any more ("+why+"): its AI is not asleep any more or it is destroyed, nothing to wake\n").c_str());}
            poseRelease(key);
            wbt->wbtWalkers.erase(w);wbt->wbtInfo.erase(i);wbt->wbtMineEntity.erase(key);wbt->wbtPuppetEntity.erase(key);}
        wbtSuppress();}
    void Runtime::wbtRestore(){
        if(wbt->wbtWalkers.empty()||!sampler)return;
        std::vector<uint64_t> keys;for(const auto& [k,w]:wbt->wbtWalkers)keys.push_back(k);
        wbtWake(keys,"the feature module is reloaded");}
    // A member's AI by this game's rule: this game's (or nobody's) awake and native, another game's asleep with its detection suppressed.
    // True: a slept puppet (placed every frame from the authority's samples).
    bool Runtime::wbtAi(uint64_t key,Walker& w,WbtInfo& info,const std::string& head,uint64_t now){
        const auto* e=trapAuth.find(key);if(!e||!sampler)return false;
        const bool mine=e->player==config.playerId,nobody=e->player==0;
        if(mine||nobody){w.puppet=false;info.lifeKnown=false;
            if(w.slept){
                const auto c=chainOf(*sampler,info.actor,info.entity);
                if(wbt->wbtNative&&c.ok&&c.state!=mod::mulegoal::AiRunning){wbt->wbtNative->wake(c.ai);++w.wakes;++wbt->wbtStat.wakes;
                    note((head+(nobody?" is nobody's: woken, native\n":" is this game's (epoch "+std::to_string(e->epoch)+"): woken, its own AI\n")).c_str());}
                w.slept=false;info.wrapped=false;wbtSuppress();}
            return false;}
        if(!w.slept||now>=info.chainAt+1000){
            info.chainAt=now;const auto c=chainOf(*sampler,info.actor,info.entity);
            if(!c.ok&&!w.slept&&!info.noChainAt){info.noChainAt=now;   // once until it sleeps

                note((head+" is player "+std::to_string(e->player)+"'s but its AI cannot be read here (entity "+std::to_string(info.entity)+"): not a puppet yet, asked again\n").c_str());}
            if(c.ok){info.ai=c.ai;info.k=c.k;
                if(w.slept&&c.state==mod::mulegoal::AiRunning){w.slept=false;info.wrapped=false;}   // its AI came back awake by itself (the body was made again): asleep again
                if(!w.slept&&wbtApi()){wbt->wbtNative->sleep(c.ai);w.slept=true;info.wrapped=c.k!=0;   // live 2026-12-02: a gazer's entity lists no knowledge component: its asleep AI alone then
                    ++w.sleeps;++wbt->wbtStat.sleeps;wbtSuppress();info.noChainAt=0;
                    note((head+" is player "+std::to_string(e->player)+"'s (epoch "+std::to_string(e->epoch)+"): asleep, a puppet"+(c.k?" (detection skipped)":"")+"\n").c_str());}}}
        // A puppet only once its AI is asleep (live 2026-12-06: copies recorded as puppets with their AI awake were never placed
        // and wandered on their own): until then it is this game's native copy, asked again every second.
        if(w.slept&&!w.puppet){w.puppet=true;w.puppetAt=0;}else if(!w.slept)w.puppet=false;
        info.placeOk=w.slept&&wbt->wbtNative&&bp::placeCheck(*sampler,sampler->base,info.actor).empty();
        return w.slept;}
    void Runtime::tickWorldBts(uint64_t now,std::vector<mod::trapsteer::Member>& mine,std::set<uint64_t>& authKeys,std::vector<mod::authority::Sam>& sams,bool& samsRead){
        namespace bw=mod::btworld;namespace au=mod::authority;namespace ts=mod::trapsteer;namespace bi=mod::bt_identity;
        const bool want=config.groupGazerAuthority&&crowd&&sampler;
        if(!want&&wbt->wbtWalkers.empty()&&wbt->wbtInfo.empty()&&wbt->wbtFollowed.empty())return;
        authKeys.insert(wbt->wbtFollowed.begin(),wbt->wbtFollowed.end());   // what stays tracked while this look reads nothing
        if(!sampler)return;
        const auto anchor=anchorNow();const uint64_t world=anchor.pose.available?anchor.entity:0;
        bool going=false;
#ifndef MOD_FAKE_NETWORK
        {const auto g=worldGoing();going=g.first||g.second;}
        going=going||(cache.local.flags&ds::PrivateRoom)!=0;
#endif
        // No porter, loading, Game Over or a private room: nothing is read or written (the world frees its actors). What was put to
        // sleep stays recorded: woken once the same world is back and its actors are in the list, forgotten when it is another.
        if(!world||going){wbt->wbtPaused=true;return;}
        if(wbt->wbtPorter&&world!=wbt->wbtPorter)wbtForget("another porter");
        wbt->wbtPorter=world;wbt->wbtPaused=false;
        ++wbt->wbtStat.looks;
        // A BT area is active here (the rain): the gazer manager's active-area count [rec: btareas.h GazerActiveAreas].
        bool areaActive=false;
        {uint64_t g=0;int32_t n=0;areaActive=sampler->read(sampler->base+mod::btareas::GazerManagerSlot,&g,8)&&g&&sampler->read(g+mod::btareas::GazerActiveAreas,&n,4)&&n>0&&n<=64;}
        std::vector<bw::Look> looks;
        if(areaActive||!wbt->wbtWalkers.empty()||!wbt->wbtHeard.fresh(now).empty()){
            for(const auto& g:censusNow().gazers(*sampler)){bw::Look l;l.g=g;
                std::array<double,3> at{};if(sampler->read(g.address+mod::game::GameActor::Place,at.data(),24))l.at=at;else l.at={NAN,NAN,NAN};
                l.entity=entityOfActor(g.address)!=0;looks.push_back(l);}}
        // An empty list is taken as unread for a moment; with no area active for 3 s the game has unloaded them: what slept is
        // dropped without a call.
        if(!looks.empty()||areaActive)wbt->wbtEmptySince=0;else if(!wbt->wbtEmptySince)wbt->wbtEmptySince=now;
        const bool readable=!looks.empty()||(wbt->wbtEmptySince&&now>=wbt->wbtEmptySince+3000);
        const bool following=want&&cache.available&&!cache.gated;
        const auto p=mod::puppet::transform(anchor.pose).position;const bw::Vec3 here{p[0],p[1],p[2]};
        if(!samsRead){sams=liveSams();samsRead=true;}
        std::optional<double> otherM;
        for(const auto& s:sams)if(s.player!=config.playerId){const double d=std::hypot(s.at[0]-here[0],s.at[1]-here[1]);if(!otherM||d<*otherM)otherM=d;}
        for(const auto& s:sams)wbt->wbtSpeeds.note(s.player,s.at,now);
        // What each Sam does, as far as this game knows (btworld.h): speed from his places, crouch, vehicle and caught from his presence flags.
        std::vector<mod::bt_authority::Observation> obs;mod::bt_authority::Observation own;
        for(const auto& s:sams){uint16_t flags=0;
            if(s.player==config.playerId)flags=cache.local.flags;else for(const auto& o:othersShown)if(o.id==s.player){flags=o.render.state.flags;break;}
            obs.push_back(bw::observationOf(s.player,s.at,wbt->wbtSpeeds.of(s.player,now),flags,s.able));
            if(s.player==config.playerId)own=obs.back();}
        auto remote=wbt->wbtHeard.fresh(now);   // what others say of gazers not followed here, and of those that are (a copy without a body here is kept by it)
        for(auto key:wbt->wbtFollowed){const auto* e=trapAuth.find(key);if(!e||!e->player||e->player==config.playerId)continue;
            if(const auto at=steer->trapMirror.where(key,now)){mod::worldmules::Heard h;h.key=key;h.player=e->player;h.epoch=e->epoch;h.at=at->at;remote.push_back(h);}}
        const auto picks=bw::select(looks,here,wbt->wbtFollowed,following,areaActive,otherM,remote,config.playerId);
        std::set<uint64_t> now_;wbt->wbtMineEntity.clear();wbt->wbtPuppetEntity.clear();
        for(const auto& pk:picks){const auto& l=looks[pk.index];
            now_.insert(pk.key);
            auto& info=wbt->wbtInfo[pk.key];auto& w=wbt->wbtWalkers[pk.key];
            if(w.actor!=l.g.address){const bool was=w.actor!=0;w=Walker{};w.actor=l.g.address;if(was)info=WbtInfo{};}
            info.actor=l.g.address;info.entity=entityOfActor(l.g.address);info.uuid=l.g.uuid;info.at=l.at;info.metres=pk.metres;info.seenAt=now;info.life=l.g.life;
            const std::string head="WORLDBT "+hexKey(pk.key)+" "+uuidText(l.g.uuid);
            wbtAuth.track(pk.key,0,now);
            if(pk.remote&&trapAuth.of(pk.key)==0){   // another game's gazer said near this porter: its authority is taken as heard, its place goes to the mirror
                wbtAuth.heard(pk.key,pk.player,pk.epoch,now);steer->trapMirror.member(pk.key,trapAuth.of(pk.key));
                ds::broadcast::SteerNews n;n.source=pk.player;ds::broadcast::SteerGroup g;ds::broadcast::SteerPose sp;sp.key=pk.key;sp.position=pk.at;sp.flags=ts::Alive;g.poses.push_back(sp);n.groups.push_back(g);
                steer->trapMirror.heard(n,now);
                note((head+": followed for the place player "+std::to_string(pk.player)+" says ("+std::to_string(int(std::hypot(pk.at[0]-l.at[0],pk.at[1]-l.at[1])))+" m from this game's copy)\n").c_str());}
            wbt->wbtHeard.forget(pk.key);
            au::Vec3 place=l.at;   // this game's own copy, when it runs it (or nobody does)
            if(!trapAuth.mine(pk.key,config.playerId)){if(const auto at=steer->trapMirror.where(pk.key,now))place=at->at;}
            if(own.player)info.interest=mod::bt_authority::interest(bi::Kind::Gazer,place,own);
            // The nearer Sam's game may not have it (its body is only near him, or beyond its twelve): nobody having claimed it
            // for UnheldMs, a game that follows it does.
            if(trapAuth.of(pk.key)!=0)info.unheldSince=0;else if(!info.unheldSince)info.unheldSince=now;
            const bool alone=info.unheldSince&&now>=info.unheldSince+2000&&own.player;
            // A game without a body for it cannot run it: it never claims one, and one it holds without a body it stops saying (the
            // others take it as silent).
            const auto why=!info.entity?au::Why::None:wbtAuth.decide(pk.key,bi::Kind::Gazer,place,alone?std::vector<mod::bt_authority::Observation>{own}:obs,config.playerId,now);
            if(why!=au::Why::None){++wbt->wbtStat.claims;
                note((head+": this game takes it ("+au::name(why)+", epoch "+std::to_string(trapAuth.find(pk.key)->epoch)+", interest "+std::to_string(int(info.interest))+")\n").c_str());}
            steer->trapMirror.member(pk.key,trapAuth.of(pk.key));
            const auto* e=trapAuth.find(pk.key);
            const bool asleep=wbtAi(pk.key,w,info,head,now);
            if(e&&e->player==config.playerId&&info.entity){
                ts::Member s;s.key=au::withEpoch(pk.key,e->epoch);s.at=l.at;s.flags=ts::Alive;
                std::array<float,9> m{};if(sampler->read(l.g.address+bp::ActorBasis,m.data(),36))s.heading=bp::yawOf(m.data())*3.14159265358979323846/180.0;
                mine.push_back(s);
                if(!w.slept&&info.entity)wbt->wbtMineEntity[pk.key]=info.entity;}
            else if(asleep&&info.placeOk&&info.entity)wbt->wbtPuppetEntity[pk.key]=info.entity;}
        // What stopped being followed: slept copies woken (when their actor is in this look), the rest dropped.
        std::vector<mod::worldmules::Kept> kept;
        for(const auto& [key,w]:wbt->wbtWalkers){const auto i=wbt->wbtInfo.find(key);if(i==wbt->wbtInfo.end())continue;
            mod::worldmules::Kept k;k.key=key;k.address=w.actor;k.id=0;k.uuid=i->second.uuid;k.slept=w.slept;kept.push_back(k);}
        const auto rel=bw::release(kept,now_,looks,readable,!following);
        if(!rel.wake.empty())wbtWake(rel.wake,following?"out of reach, no BT area, or no other player near":"the option is off or this game is not in play");
        for(auto key:rel.forget){auto w=wbt->wbtWalkers.find(key);
            if(w!=wbt->wbtWalkers.end()&&w->second.slept)note(("WORLDBT "+hexKey(key)+": a slept copy is not in the list any more: dropped without a call\n").c_str());
            ++wbt->wbtStat.forgotten;wbt->wbtWalkers.erase(key);wbt->wbtInfo.erase(key);wbt->wbtMineEntity.erase(key);wbt->wbtPuppetEntity.erase(key);}
        wbtSuppress();
        wbt->wbtFollowed=now_;authKeys.insert(now_.begin(),now_.end());wbt->wbtTickedAt=now;
        if(now>=wbt->wbtNoteAt&&(!now_.empty()||wbt->wbtStat.sleeps||wbt->wbtStat.wakes)){wbt->wbtNoteAt=now+10000;
            size_t mineN=0,puppetN=0;for(auto key:now_){const auto* e=trapAuth.find(key);if(e&&e->player==config.playerId)++mineN;else if(e&&e->player)++puppetN;}
            note(("WORLDBT followed "+std::to_string(now_.size())+" mine "+std::to_string(mineN)+" puppets "+std::to_string(puppetN)+" claims "+std::to_string(wbt->wbtStat.claims)+" sleeps "+std::to_string(wbt->wbtStat.sleeps)
                +" wakes "+std::to_string(wbt->wbtStat.wakes)+" forgotten "+std::to_string(wbt->wbtStat.forgotten)+" placed "+std::to_string(wbt->wbtStat.placed)+" hits_said "+std::to_string(wbt->wbtStat.hitsSaid)
                +" hits_applied "+std::to_string(wbt->wbtStat.hitsApplied)+" looks "+std::to_string(wbt->wbtStat.looks)+"\n").c_str());}
    }
    // Each game frame: every slept puppet, entity then actor (the actor update copies the entity's place into the actor), at the place
    // between the last two samples its authority said (the pose stream carries the joints). Nothing unless the last look is recent and
    // the actor still reads as the gazer that owns the entity.
    void Runtime::wbtFrame(uint64_t now){
        if(!wbt->wbtNative||!sampler||!mod::enemyanim::fresh(now,wbt->wbtTickedAt))return;
        for(const auto& [key,entity]:wbt->wbtPuppetEntity){
            const auto i=wbt->wbtInfo.find(key);if(i==wbt->wbtInfo.end()||!i->second.placeOk||i->second.entity!=entity)continue;
            const uint64_t actor=i->second.actor;uint8_t live=0;uint64_t vt=0;
            if(!sampler->read(actor+mod::game::GameActor::Live,&live,1)||!live||!sampler->read(actor,&vt,8)||vt!=sampler->base+mod::game::DSGazerGameActor::Vtable||mod::actorlayout::actorEntity(*sampler,actor)!=entity)continue;
            std::array<double,3> at{};double heading=0;
            const auto* h=animHeardOf(key);
            if(h&&now<=h->at+AnimStaleMs)animPlaceAt(*h,now,at,heading);
            else if(const auto m=steer->trapMirror.where(key,now)){at=m->at;if(h)heading=h->s.heading;}   // no sample lately: where the STEER says
            else continue;
            if(!std::isfinite(at[0])||!std::isfinite(at[1])||!std::isfinite(at[2])||std::fabs(at[0])>bp::PlaceMaxM||std::fabs(at[1])>bp::PlaceMaxM||std::fabs(at[2])>bp::PlaceMaxM)continue;
            mod::bossapi::Transform t{};for(int c=0;c<3;++c)t.position[c]=at[size_t(c)];
            const auto b=bp::basisOf(heading*180.0/3.14159265358979323846);for(int c=0;c<9;++c)t.basis[c]=b[size_t(c)];
            wbt->wbtNative->setEntity(entity,&t);wbt->wbtNative->setActor(actor,&t);++wbt->wbtStat.placed;}}
    // This game's awake gazers, said as animation samples without records (a gazer has no animation controls to copy): place and heading.
    void Runtime::wbtSay(std::vector<mod::enemyanim::Sample>& out){
        const uint64_t now=mod::nowMs();
        for(const auto& [key,entity]:wbt->wbtMineEntity){
            const auto i=wbt->wbtInfo.find(key);const auto* e=trapAuth.find(key);
            if(i==wbt->wbtInfo.end()||!e||e->player!=config.playerId||now>i->second.seenAt+WorldFreshMs)continue;
            std::array<double,3> at{};std::array<float,9> m{};
            if(!sampler->read(i->second.actor+mod::game::GameActor::Place,at.data(),24)||!sampler->read(i->second.actor+bp::ActorBasis,m.data(),36))continue;
            if(!std::isfinite(at[0])||!std::isfinite(at[1])||!std::isfinite(at[2])||std::fabs(at[0])>mod::enemyanim::PositionMax||std::fabs(at[1])>mod::enemyanim::PositionMax||std::fabs(at[2])>mod::enemyanim::PositionMax)continue;
            mod::enemyanim::Sample s;s.key=mod::authority::withEpoch(key,e->epoch);s.at=at;s.heading=std::remainder(bp::yawOf(m.data())*3.14159265358979323846/180.0,2*3.14159265358979323846);
            s.layout=0;s.records=0;   // [inf] a sample with no records carries the place and the heading alone
            out.push_back(std::move(s));}}
    // The life a slept puppet lost since the last poll (only this game's porter's blows can lower it: its own AI is asleep) goes to its
    // authority as a hit (no native record), which lowers the awake gazer's life; the threat is recorded here at once.
    void Runtime::wbtHits(uint64_t now){
        namespace eh=mod::enemyhit;
        if(!sampler)return;
        for(auto& [key,w]:wbt->wbtWalkers){auto i=wbt->wbtInfo.find(key);if(i==wbt->wbtInfo.end())continue;auto& info=i->second;
            if(!w.puppet||!w.slept){info.lifeKnown=false;continue;}
            // Only a blow on a copy that is really here: the game unloading it resets its life and place (live 2026-12-02: 300 -> 100
            // at 0,0,0 as the porter left the area was said as a hit).
            uint8_t live=0;std::array<double,3> at{};
            if(now>info.seenAt+WorldFreshMs||!info.entity||!sampler->read(info.actor+mod::game::GameActor::Live,&live,1)||!live||mod::actorlayout::actorEntity(*sampler,info.actor)!=info.entity
               ||!sampler->read(info.actor+mod::game::GameActor::Place,at.data(),24)||!std::isfinite(at[0])||(at[0]==0&&at[1]==0)){info.lifeKnown=false;continue;}
            float life=0;if(!sampler->read(info.actor+bp::ActorLife,&life,4)||!std::isfinite(life)){info.lifeKnown=false;continue;}
            if(info.lifeKnown){const float d=mod::btworld::drop(info.lifeSeen,life);
                if(d>0){eh::Hit h;h.key=key;h.life=d;h.condition=mod::enemies::Up;
                    if(hitSend.add(h,now)){++wbt->wbtStat.hitsSaid;trapAuth.threat(key,config.playerId,eh::points(h),now);
                        note(("WORLDBT "+hexKey(key)+" hit said: life "+std::to_string(int(info.lifeSeen))+" -> "+std::to_string(int(life))+"\n").c_str());}}}
            info.lifeSeen=life;info.lifeKnown=true;}}
    // The authority's gazer takes a heard hit: its life lowered by what the puppet lost; at zero the game's own destroy (the BT events then tell the others).
    void Runtime::wbtApplyHit(const mod::enemyhit::Applied& a){
        const auto i=wbt->wbtInfo.find(a.hit.key);
        if(!sampler||i==wbt->wbtInfo.end()||!trapAuth.mine(a.hit.key,config.playerId)||mod::nowMs()>i->second.seenAt+WorldFreshMs||i->second.actor==0){++hitStat.dropped;
            note(("WORLDBT hit for "+hexKey(a.hit.key)+" from "+std::to_string(a.from)+" dropped: no awake copy of it here\n").c_str());return;}
        const uint64_t actor=i->second.actor;float life=0;
        if(!sampler->read(actor+bp::ActorLife,&life,4)||!std::isfinite(life)||life<=0){++hitStat.dropped;return;}
        const float now=mod::btworld::lowered(life,a.hit.life);
        if(now<=0){
            if(!btTried){btTried=true;try{btDestroy=censusWriter(mod::bts::nativeDestroy(*sampler));btHurt=mod::bts::nativeHurt(*sampler);btCatcher=mod::bts::nativeCatcher(*sampler);}catch(const std::exception& e){note((std::string("BT unavailable: ")+e.what()+"\n").c_str());}}
            if(btDestroy)btDestroy(actor);}
        else{static const auto poke=mod::mulegoal::nativePoke();poke(actor+bp::ActorLife,&now,4);}
        ++wbt->wbtStat.hitsApplied;++hitStat.applied;
        note(("WORLDBT "+hexKey(a.hit.key)+" hit from "+std::to_string(a.from)+": life "+std::to_string(int(life))+" -> "+std::to_string(int(now))+(now<=0?" (destroyed)":"")+"\n").c_str());}
    bool Runtime::wbtTracks(uint64_t memberKey) const{return config.groupGazerAuthority&&wbt->wbtInfo.count(memberKey)!=0;}
    bool Runtime::wbtOwns(uint64_t memberKey,uint64_t self) const{return trapAuth.mine(memberKey,self);}
    // The gazers the authority scheme follows (group_gazer_authority), split by who runs them here. A puppet's lost life goes to its authority as a
    // hit (wbtHits), which is additive: the puppet says no share (`mute`) and takes the authority's. The authority's game takes no share
    // from anyone (`skip` when applying: the hit already lowered it, and a share on top would count the blow twice) and says its own.
    namespace {
    struct Followed {std::set<uint64_t> puppets,owners;std::map<uint64_t,uint64_t> member;};   // keyed by the share key; member: the authority table's key
    Followed followedGazers(const Runtime& r,uint64_t self,const std::vector<mod::bts::Gazer>& gazers){
        Followed f;
        for(const auto& g:gazers){const uint64_t m=mod::btworld::gazerKey(g.uuid);if(!r.wbtTracks(m))continue;
            const uint64_t k=mod::bts::key(g.uuid);f.member[k]=m;(r.wbtOwns(m,self)?f.owners:f.puppets).insert(k);}
        return f;}
    }
    // The lives other players said (`bosslife` with the gazer bit): this game's copies are lowered to the same share, never raised, never to 0.
    void Runtime::gazerHpHear(const std::vector<mod::groupevents::Answer>& reads,const std::vector<mod::bts::Gazer>& gazers,uint64_t now){
        if(!config.groupGazerHealth||!sampler)return;
        for(const auto& a:reads)for(const auto& e:a.events){
            if(e.kind=="bosslife"){++gazerHpSeen;if(e.key>=0&&(uint64_t(e.key)&mod::bts::HpKeyBit))++gazerHpSeenGazer;}
            if(e.kind=="bosslife"&&e.key>=0&&(uint64_t(e.key)&mod::bts::HpKeyBit)&&e.value>=1&&e.value<=1000)gazerHp.heard(uint64_t(e.key)&~mod::bts::HpKeyBit,uint16_t(e.value),now);}
        const auto fol=followedGazers(*this,config.playerId,gazers);
        // The game that runs a gazer takes what the others took of it as well: only games that run it say a share, so nothing of its own comes back to it.
        for(const auto& w:gazerHp.apply(gazers,now,{},[&](uint64_t k){return fol.puppets.count(k)!=0;})){
            static const auto poke=mod::mulegoal::nativePoke();
            poke(w.address+bp::ActorLife,&w.life,4);
            // A puppet's life written here is not a blow of this game's player: wbtHits must not say it to the authority as one.
            if(const auto m=fol.member.find(w.key);m!=fol.member.end())if(const auto i=wbt->wbtInfo.find(m->second);i!=wbt->wbtInfo.end()){i->second.lifeSeen=w.life;i->second.lifeKnown=true;}
            if(++gazerHpLogged<=20||gazerHpLogged%20==0)note(("BTHP another player hurt a gazer: key "+hexKey(w.key)+" life "+std::to_string(int(w.was))+" -> "+std::to_string(int(w.life))+" ("+std::to_string(gazerHpLogged)+" so far)\n").c_str());}}
    // This game's own drops: said to the others, only while a player is near (the relay's roster says; without a relay client always).
    void Runtime::gazerHpSay(const std::vector<mod::bts::Gazer>& gazers,uint64_t now,std::vector<mod::groupevents::Event>& out){
        if(!config.groupGazerHealth)return;
        const bool near=!crowd||!crowd->client().nearby().empty();
        const auto fol=followedGazers(*this,config.playerId,gazers);
        for(const auto& s:gazerHp.observe(gazers,now,near,{},[&](uint64_t k){return fol.puppets.count(k)!=0;})){
            mod::groupevents::Event e;e.kind="bosslife";e.key=int64_t(s.key|mod::bts::HpKeyBit);e.value=s.permille;e.dealt=s.dealt;out.push_back(std::move(e));
            if(gazerHp.counters().said<=20||gazerHp.counters().said%20==0)note(("BTHP a gazer was hurt here: key "+hexKey(s.key)+" at "+std::to_string(s.permille)+" permille, "+std::to_string(s.dealt)+" of them his -> server ("+std::to_string(gazerHp.counters().said)+" so far)\n").c_str());}}
    // Lab: `gazerhp read STAMP`: one `GAZERHP row key K life L full F permille P lod D m M` per living gazer within 150 m of this porter, the nearest first
    // (at most 8), then `GAZERHP row=end`; `gazerhp hurt PERCENT STAMP`: the nearest gazer with a body loses that share (1..90) of its life, as a blow of this
    // game's player would take it (the scan then says it), `GAZERHP hurt key K life A -> B` or `GAZERHP hurt none`.
    void Runtime::runGazerHp(const std::string& text){
        std::istringstream in(text);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);
        if(!sampler||w.size()<3)return;
        const bool hurt=w[1]=="hurt";const unsigned pct=hurt&&w.size()>=4?unsigned(std::min<unsigned long>(std::strtoul(w[2].c_str(),nullptr,10),90)):0;
        if(hurt&&!pct){note("GAZERHP hurt: a percent 1..90 is needed\n");return;}
        const auto anchor=anchorNow();if(!anchor.pose.available){note("GAZERHP no porter\n");return;}
        const auto me=mod::puppet::transform(anchor.pose).position;
        struct R{double m;mod::bts::Gazer g;};std::vector<R> near;
        for(const auto& g:censusNow().gazers(*sampler)){double p[3]{};
            if(!(g.life>0)||mod::bts::dynamic(g.flags)||!sampler->read(g.address+mod::game::GameActor::Place,p,24))continue;
            const double d=std::hypot(p[0]-me[0],p[1]-me[1]);if(d<=150)near.push_back({d,g});}
        std::sort(near.begin(),near.end(),[](const R& a,const R& b){return a.m<b.m;});
        if(hurt){
            for(const auto& r:near)if(r.g.lod==2){
                {auto& lf=gazerHpLabFull[mod::bts::key(r.g.uuid)];lf=std::max(lf,r.g.life);}
                const float now=std::max(r.g.life*(1.f-float(pct)/100.f),r.g.life*0.01f);static const auto poke=mod::mulegoal::nativePoke();poke(r.g.address+bp::ActorLife,&now,4);
                note(("GAZERHP hurt key "+hexKey(mod::bts::key(r.g.uuid))+" life "+std::to_string(r.g.life)+" -> "+std::to_string(now)+" "+std::to_string(int(r.m))+" m\n").c_str());return;}
            note("GAZERHP hurt none\n");return;}
        for(size_t i=0;i<near.size()&&i<8;++i){const auto& g=near[i].g;const uint64_t k=mod::bts::key(g.uuid);float full=gazerHp.fullOf(k);
            if(!(full>0)){auto& lf=gazerHpLabFull[k];lf=std::max(lf,g.life);full=lf;}   // the option off, or the gazer one the authority follows: the lab keeps its own reference
            std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"GAZERHP row key "<<hexKey(k)<<" life "<<g.life<<" full "<<full<<" permille "<<(full>0?int(g.life/full*1000):-1)
               <<" lod "<<g.lod<<" m "<<near[i].m<<"\n";note(o.str().c_str());}
        note("GAZERHP row=end\n");}
    void Runtime::runWorldBts(){
        const uint64_t now=mod::nowMs();size_t n=0;
        for(const auto& [key,i]:wbt->wbtInfo){
            const auto* e=trapAuth.find(key);const auto w=wbt->wbtWalkers.find(key);
            const bool puppet=w!=wbt->wbtWalkers.end()&&w->second.puppet,asleep=w!=wbt->wbtWalkers.end()&&w->second.slept;
            std::ostringstream o;o<<"WORLDBT key "<<hexKey(key)<<" uuid "<<uuidText(i.uuid)<<" actor "<<hexKey(i.actor)
               <<" player "<<(e&&e->player?std::to_string(e->player):std::string("-"))<<" epoch "<<(e?std::to_string(int(e->epoch)):std::string("-"))
               <<" mine "<<(e&&e->player==config.playerId?"yes":"no")<<" puppet "<<(puppet?"yes":"no")<<" asleep "<<(asleep?"yes":"no")<<" wrapped "<<(i.wrapped?"yes":"no");
            float life=0;if(sampler&&sampler->read(i.actor+bp::ActorLife,&life,4)&&std::isfinite(life))o<<" life "<<int(life);else o<<" life -";
            o<<" interest_self "<<int(i.interest)<<" porter_m "<<int(i.metres);
            {std::array<double,3> at{};if(sampler&&sampler->read(i.actor+mod::game::GameActor::Place,at.data(),24)&&std::isfinite(at[0]))o<<std::fixed<<std::setprecision(2)<<" at "<<at[0]<<" "<<at[1]<<" "<<at[2];}
            o<<"\n";note(o.str().c_str());++n;}
        note(("WORLDBT "+std::to_string(n)+" member(s), this game player "+std::to_string(config.playerId)+", followed "+std::to_string(wbt->wbtFollowed.size())+", claims "+std::to_string(wbt->wbtStat.claims)
            +" sleeps "+std::to_string(wbt->wbtStat.sleeps)+" wakes "+std::to_string(wbt->wbtStat.wakes)+" forgotten "+std::to_string(wbt->wbtStat.forgotten)+" placed "+std::to_string(wbt->wbtStat.placed)
            +" hits_said "+std::to_string(wbt->wbtStat.hitsSaid)+" hits_applied "+std::to_string(wbt->wbtStat.hitsApplied)+", knowledge skipped "+std::to_string(bp::knowledgeSkipped())
            +(wbt->wbtPaused?" (paused: loading)":"")+(config.groupGazerAuthority?"":" (option off)")+" (now "+std::to_string(now)+")\n").c_str());
        {const auto& c=gazerHp.counters();note(("GAZERHP said "+std::to_string(c.said)+" heard "+std::to_string(c.heard)+" written "+std::to_string(c.written)+" pending "+std::to_string(gazerHp.pending())+" held "+std::to_string(c.held)+" seen "+std::to_string(gazerHpSeen)+" seen_gazer "+std::to_string(gazerHpSeenGazer)+(config.groupGazerHealth?"":" (option off)")+"\n").c_str());}}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
