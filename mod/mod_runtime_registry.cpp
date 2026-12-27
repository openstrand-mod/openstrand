#include "runtime.h"
#include "codepins.h"
#include "image.h"
#include "runtime_engage.h"
#include "runtime_hits.h"
#include "runtime_enemyanim.h"
#include "runtime_others.h"
#include "runtime_characters.h"
#include "runtime_worldbts.h"
#include "runtime_worldmules.h"
#include "runtime_trapsteer.h"
#include "runtime_spawners.h"
#include "runtime_spawnreg.h"
#include "runtime_arena.h"
#include "codepatch.h"
#include "animpose.h"
#include "charfit.h"
#include "gamelayout.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
#ifndef MOD_FAKE_NETWORK
    void Runtime::leashGroups(uint64_t now){
        namespace sr=mod::spawnreg;namespace sp=mod::spawners;namespace mg=mod::mulegoal;
        if(!sampler||now<regState->leashAt)return;regState->leashAt=now+sr::SteerEveryMs;
        ensureLeashApis();
        const auto anchor=anchorNow();if(!anchor.entity||!anchor.pose.available)return;
        const auto porterAt=mod::puppet::transform(anchor.pose).position;const mg::Vec3 porter{porterAt[0],porterAt[1],porterAt[2]};
        const auto writable=mg::nativeWritable();const auto poke=mg::nativePoke();
        for(auto it=walkers.begin();it!=walkers.end();){auto g=spawnReg.groups().find(it->first);
            if(g==spawnReg.groups().end()||(g->second.state!=sr::State::Alive&&!(syncAuthority(g->second)&&bodiesKept(g->second,now)))){regState->walkTold.erase(it->first);it=walkers.erase(it);}else ++it;}
        for(const auto& [key,g]:spawnReg.groups()){
            if(g.state!=sr::State::Alive)continue;
            const auto* k=mod::spawnkinds::find(g.p.kind);if(!k||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
            const std::string mode=g.p.options.get("move.mode");
            const std::string aware=g.p.options.get("target")=="none"?std::string("calm"):g.p.options.get("aware");   // target=none: asleep, as calm
            const bool hold=g.p.behaviour==sr::Behaviour::Hold,route=mode=="route",follow=mode=="follow";
            const int lifePct=g.p.options.number("life",100);
            const int speedPct=g.p.options.number("speed",100);
            const bool authority=syncAuthority(g);   // sync=authority: per member, this game's (its own AI) or a puppet
            const bool mirrored=!authority&&trapMirrored(g.p.owner);   // a convoy trap owned by another game: its places (trapsteer.h)
            if(!hold&&!route&&!follow&&aware=="normal"&&lifePct==100&&speedPct==100&&!mirrored&&!authority)continue;
            std::vector<std::pair<uint32_t,uint64_t>> actors;
            if(k->family==sr::Family::Mule){auto m=regState->spawnMules.find(key);if(m!=regState->spawnMules.end())for(const auto& b:m->second.batches)for(const auto& o:b.actors)actors.push_back({o.id,o.actor});}
            else for(auto id:g.members)for(const auto& o:warriorMade.owned)if(o.id==id)actors.push_back({o.id,o.actor});
            auto& ws=walkers[key];ws.resize(actors.size());
            auto& told=regState->walkTold[key];if(!told.since)told.since=now;
            auto say=[&](const std::string& t){note(("SPAWNREG group "+std::to_string(key)+" "+g.p.kind+": "+t+"\n").c_str());};
            const double radius=g.p.options.number("move.radius",int(sr::LeashRingM)),engage=g.p.options.number("move.engage",0);
            const auto routeMode=sr::routeModeNamed(g.p.routeMode).value_or(sr::RouteMode::Loop);
            for(size_t i=0;i<actors.size();++i){
                auto& w=ws[i];const uint32_t aid=actors[i].first;const uint64_t a=actors[i].second;sr::Vec3 at{};uint8_t live=0;
                w.steering=w.engaged=false;
                if(!a||!sampler->read(a+sp::ActorLive,&live,1)||!live||!sampler->read(a+sp::ActorPosition,at.data(),24)||!std::isfinite(at[0]))continue;
                if(w.actor!=a){w=Walker{};w.actor=a;
                    if(!regState->patrolPaths.forGroup(key)){
                        if(route)w.patrol=sr::routePatrol(g.p.route,routeMode,i,actors.size());
                        else if(hold)w.patrol=sr::holdLoop(sr::leashHome(g.p.at,i,actors.size()),radius);}}
                // life (%): the member's unit config swapped for the group's scaled copy (made from the first member's).
                if(lifePct!=100&&!w.life){w.life=true;uint64_t cfg=0;
                    if(sampler->read(a+sr::ActorUnitConfig,&cfg,8)&&cfg){
                        if(!told.config||told.from!=cfg){std::array<uint8_t,sr::UnitConfigSize> orig{};
                            if(sampler->read(cfg,orig.data(),orig.size())){regState->lifeConfigs.push_back(sr::scaledUnitConfig(orig,float(lifePct)/100.f));told.config=regState->lifeConfigs.back().data();told.from=cfg;}}
                        if(told.config){const uint64_t copy=uint64_t(told.config);float life=0,stamina=0;
                            std::memcpy(&life,told.config+sr::ConfigMaxLife,4);std::memcpy(&stamina,told.config+sr::ConfigMaxStamina,4);
                            poke(a+sr::ActorUnitConfig,&copy,8);poke(a+sr::ActorLife,&life,4);poke(a+sr::ActorStamina,&stamina,4);
                            ++told.life;say("life "+std::to_string(lifePct)+" %: "+std::to_string(told.life)+" of "+std::to_string(actors.size())+" member(s), life "+std::to_string(int(life))+", stamina "+std::to_string(int(stamina)));}}}
                // speed (%): the velocity multiplier of the member's ground movement component, once its entity exists.
                if(speedPct!=100&&!w.speed){uint64_t weak=0;int32_t n=0;uint64_t comps=0;
                    if(sampler->read(a+mg::ActorEntity,&weak,8)&&weak>mg::EntityBias){const uint64_t e=weak-mg::EntityBias;
                        if(sampler->read(e+mg::ComponentCount,&n,4)&&n>0&&n<=int32_t(mg::MaxComponents)&&sampler->read(e+mg::ComponentArray,&comps,8)&&comps)
                            for(int32_t c=0;c<n&&!w.speed;++c){uint64_t comp=0,vt=0;
                                if(!sampler->read(comps+8*uint64_t(c),&comp,8)||!comp||!sampler->read(comp,&vt,8)||vt!=sampler->base+sr::GroundMovementVtable)continue;
                                const float f=float(speedPct)/100.f;poke(comp+sr::MoveScale,&f,4);
                                w.speed=true;++told.speed;say("speed "+std::to_string(speedPct)+" %: "+std::to_string(told.speed)+" of "+std::to_string(actors.size())+" member(s)");}}}
                if(authority){const auto mk=trapMemberKey(key,i);
                    if(mk&&trapAuth.find(*mk)&&authorityAi(*mk,a,w,false,"SPAWNREG group "+std::to_string(key)+" "+g.p.kind+": authority: member "+std::to_string(i),now))continue;}   // a puppet: tickPuppets places it
                if(!hold&&!route&&!follow&&aware=="normal")continue;
                const auto chain=mg::read(*sampler,sampler->base,a);
                // Awareness, once per member (the chain's component and AI the classes read).
                if(!w.aware&&awareApi&&chain.agree()&&chain.component&&*chain.component){w.aware=true;
                    if(aware=="alert"){awareApi->alert(*chain.component,anchor.entity);++told.alerted;
                        say("aware=alert: alerted "+std::to_string(told.alerted)+" of "+std::to_string(actors.size())+" for the porter");}
                    else if(aware=="calm"){awareApi->sleep(*chain.ai);w.asleep=true;++told.asleep;   // engage below wakes it (target=none: never)
                        say("aware=calm: asleep "+std::to_string(told.asleep)+" of "+std::to_string(actors.size())+(engage>0?" (wakes inside "+std::to_string(int(engage))+" m)":" (never wakes: no move.engage)"));}}
                if(aware!="normal"&&!w.aware&&!told.late&&now-told.since>10000){told.late=true;
                    say("aware="+aware+": a member has no AI to reach after 10 s ("+(awareApi?(chain.component&&*chain.component?"its AI links disagree":"no body or AI component yet: it is far, or not realized"):"the AI calls are unavailable")+")");}
                if(w.asleep){
                    if(engage>0&&g.p.options.get("target")!="none"&&std::hypot(at[0]-porter[0],at[1]-porter[1])<=engage&&awareApi&&chain.agree()){awareApi->wake(*chain.ai);w.asleep=false;
                        note(("SPAWNREG group "+std::to_string(key)+" "+g.p.kind+": a calm member woke (the porter inside "+std::to_string(int(engage))+" m)\n").c_str());}
                    else continue;}
                w.engaged=engage>0&&(hold||route||follow)&&std::hypot(at[0]-porter[0],at[1]-porter[1])<=engage;
                if(w.engaged){w.nativeSince=0;w.movedAt=0;w.leashed=false;continue;}   // engaged: its own AI (a hold too: move.engage frees it; a follower fights from there on, and comes after him again when he gets away)
                if(!mirrored&&!follow&&(hold||route)){
                    if(auto* own=regState->patrolPaths.forGroupMut(key)){namespace pp=mod::patrolpath;
                        if(!told.mode){told.mode=true;
                            say(std::string("mod-owned patrol path ")+(route?"route of "+std::to_string(own->points.size())+" nodes ("+g.p.routeMode+")"
                                :"hold loop of "+std::to_string(own->points.size())+" nodes r "+std::to_string(int(radius))+" m, leashed past "+std::to_string(int(radius+pp::LeashMarginM))+" m"));}
                        const auto mp=pp::readMemberPatrol(*sampler,sampler->base,a);
                        auto plog=[this](const std::string& row){note(row.c_str());};
                        // The forced destination's patrol on the path's own nodes, from the native node (one visit counter).
                        auto steerOn=[&]{return pp::steerPatrol(own->points,hold?sr::RouteMode::Loop:routeMode,hold?0:i,hold?1:actors.size(),mp.node);};
                        if(!w.nativeStalled){
                            if(own->once&&mp.activePath==own->address&&mp.node&&size_t(*mp.node)+1>=own->points.size()
                               &&std::hypot(at[0]-own->points.back()[0],at[1]-own->points.back()[1])<=sr::ArriveM){
                                if(regState->patrolApi)regState->patrolPaths.finishOnce(*sampler,key,aid,patrolGate(true),*regState->patrolApi,plog);
                            }else if(mp.activePath!=own->address&&!own->onceFinished.count(aid)
                                     &&own->switchRetries[aid]<pp::MaxSwitchRetries&&regState->patrolApi){
                                ++own->switchRetries[aid];
                                regState->patrolPaths.assign(*sampler,key,aid,a,patrolGate(true),*regState->patrolApi,plog);
                            }
                            if(!w.nativeSince)w.nativeSince=now;
                            if(!w.movedAt||std::hypot(at[0]-w.movedFrom[0],at[1]-w.movedFrom[1])>=pp::MovedM){w.movedFrom=at;w.movedAt=now;}
                            // The stall check reads the game's patrol's own nodes: steering must not hide a dead patrol.
                            if(!own->onceFinished.count(aid)&&pp::nativeStalled(w.nativeSince,now,regState->patrolVisits.nativeVisited(a),w.movedAt)){
                                // Research unknown: a camp-less member may not enter the game's patrol at all. It keeps the
                                // path (torn down with the group) and walks by the forced destination from now on.
                                w.nativeStalled=true;w.leashed=false;++regState->patrolStalls;w.patrol=steerOn();
                                say("member "+std::to_string(i)+" reached no node of the mod-owned patrol path in "+std::to_string((now-w.nativeSince)/1000)
                                    +" s ("+(regState->patrolVisits.nativeVisited(a)?"no node transition":"no node read from the game's patrol")+", node "+(mp.node?std::to_string(*mp.node):std::string("unread"))+", path "+(regState->patrolPaths.ownerLabel(mp).value_or("unread"))
                                    +"): forced-destination steering from node "+std::to_string(w.patrol.next)+" from now on");}}
                        pp::DriveIn in;in.ownsPath=true;in.hold=hold;in.stalled=w.nativeStalled;in.leashed=w.leashed;in.radius=radius;
                        in.fromHold=std::hypot(at[0]-g.p.at[0],at[1]-g.p.at[1]);
                        const auto d=pp::drive(in);
                        if(d.leashed&&!w.leashed){w.patrol=steerOn();
                            if(++regState->leashPulls[key]%20==1)say("member "+std::to_string(i)+" "+std::to_string(int(in.fromHold))+" m from its hold point (past "
                                +std::to_string(int(radius+pp::LeashMarginM))+" m): steered back to node "+std::to_string(w.patrol.next)+" ("+std::to_string(regState->leashPulls[key])+" so far)");}
                        w.leashed=d.leashed;
                        if(w.leashed)w.nativeSince=0;   // the stall clock starts again when the game's patrol has it back
                        if(d.drive==pp::Drive::Native)continue;}}   // native patrol walks our DSPatrolPath; the forced destination below when refused, stalled or leashed
                std::optional<sr::Vec3> target;
                if(mirrored){const auto mk=trapMemberKey(key,i);if(!mk)continue;
                    const auto mv=steer->trapMirror.plan(*mk,at,now,mod::trapsteer::WalkM,mod::trapsteer::SnapM);
                    if(mv.what==mod::trapsteer::Do::None)continue;
                    if(mv.what==mod::trapsteer::Do::Snap&&leashTeleport){mod::enemyposes::Place p;p.position=mv.to;p.rotation={1,0,0,0,1,0,0,0,1};
                        if(leashTeleport(a,p)&&++steer->trapSnaps%20==1)note(("TRAPSTEER group "+std::to_string(key)+" "+g.p.kind+": a member "+std::to_string(int(mv.error))+" m off the owner's put there ("+std::to_string(steer->trapSnaps)+" so far)\n").c_str());
                        continue;}
                    target=mv.to;}
                else if(follow)target=sr::followTarget(porter,i,actors.size());
                else if(hold||route){const size_t before=w.patrol.next;target=w.patrol.target(at);w.steering=target.has_value();
                    if(w.patrol.next!=before)regState->patrolVisits.steered(a,int32_t(before));}   // a node reached by steering: the same counter
                if(!target)continue;
                if(!told.mode){told.mode=true;
                    say(follow?"following the porter (a "+std::to_string(int(sr::FollowRingM))+" m ring)":route?"route of "+std::to_string(g.p.route.size())+" points ("+g.p.routeMode+")"
                        :"hold loop of "+std::to_string(sr::HoldNodes)+" nodes r "+std::to_string(int(radius))+" m round each home");}
                const auto why=mg::steer(*sampler,sampler->base,chain,at,porter,*target,true,writable,poke);
                if(why.empty()){w.refusedSince=0;++w.forced;}
                else if(why!=mg::Pending&&why!=mg::NearPorter&&!w.refusedSince)w.refusedSince=now;
                const double off=std::hypot(at[0]-(*target)[0],at[1]-(*target)[1]);
                // Walk first (spawnreg::unstick): a member that stands is switched onto its group's own path so the game
                // starts a walk the forced destination can redirect; put there only as the last resort.
                sr::UnstickIn un;un.offM=off;un.refused=!why.empty()&&why!=mg::Pending;un.nearPorter=why==mg::NearPorter;un.nudged=w.nudged;un.ownPatrol=walksOwnPath(g);un.walkOnly=follow&&engage>0;if(const auto* have=follow?regState->patrolPaths.forGroup(key):nullptr)un.homeLoop=!have->once;
                if(un.walkOnly){if(!w.movedAt||std::hypot(at[0]-w.movedFrom[0],at[1]-w.movedFrom[1])>=sr::StoodM){w.movedFrom=at;w.movedAt=now;}un.stoodMs=now-w.movedAt;}
                un.refusedSince=w.refusedSince;un.lastNudgeMs=w.lastNudge;un.nowMs=now;
                un.canNudge=walkStart&&patrolGate(true).lab&&(regState->patrolPaths.forGroup(key)||regState->patrolPaths.fallbackReason(key).empty())&&(regState->patrolApi||ensurePatrolApi());
                const auto u=sr::unstick(un);
                if(u==sr::Unstick::Release){
                    if(regState->patrolApi&&regState->patrolPaths.release(*sampler,key,aid,patrolGate(true),*regState->patrolApi))w.nudged=false;}
                else if(u==sr::Unstick::Nudge){w.lastNudge=now;
                    const bool stood=un.stoodMs>=sr::StoodMs;const unsigned round=stood?w.rounds++:0;const double aside=stood?(round%2?-sr::AsideM:sr::AsideM)*double(1+round/2%3):0;   // left, right, then wider
                    if(stood)say("member "+std::to_string(i)+" has stood for "+std::to_string(un.stoodMs/1000)+" s "+std::to_string(int(off))+" m off its porter: sent round, "+std::to_string(int(aside))+" m aside");
                    const uint64_t own=ensureGroupPatrolPath(key,g,k->family!=sr::Family::Mule,*target,follow?std::optional<sr::Vec3>(at):std::nullopt,aside);   // a follower: a way laid from him to the porter; else a loop round this target
                    auto plog=[this](const std::string& row){note(row.c_str());};
                    if(own&&regState->patrolPaths.assign(*sampler,key,aid,a,patrolGate(true),*regState->patrolApi,plog)){++w.nudges;w.nudged=!walksOwnPath(g);   // the path is not its patrol: released on arrival
                        if(++regState->walkNudges[key]%20==1)say("member "+std::to_string(i)+" "+std::to_string(int(off))+" m off its "+(follow?"porter":route?"route":"hold loop")
                            +" and standing ("+why+"): switched onto the group's path to start a walk ("+std::to_string(regState->walkNudges[key])+" so far)");}}
                else if(u==sr::Unstick::PutThere&&leashTeleport){
                    mod::enemyposes::Place p;p.position=*target;p.rotation={1,0,0,0,1,0,0,0,1};
                    if(leashTeleport(a,p)){w.refusedSince=0;++w.puts;
                        if(++regState->leashMoves[key]%20==1)
                            note(("SPAWNREG group "+std::to_string(key)+" "+g.p.kind+": a member "+std::to_string(int(off))+" m off its "+(follow?"porter":route?"route":"hold loop")+" and not taking the forced destination ("+why+"): put there ("+std::to_string(regState->leashMoves[key])+" so far)\n").c_str());}}}}
    }
#endif
#ifndef MOD_FAKE_NETWORK
    void Runtime::tickSpawnMode(uint64_t now){
        bool job=false;const auto* r=jobGlue?jobGlue->runner():nullptr;
        if(r)job=r->state()==mod::jobs::State::Running||r->state()==mod::jobs::State::Suspended||r->state()==mod::jobs::State::Held||r->state()==mod::jobs::State::Ready;
        const auto l=spawnLook();const auto going=worldGoing();
        const bool world=l.loaded&&!going.first&&!going.second&&l.porter;
        // The Strandbox counts while it is shown or a draft is open (its key, F6 by default, is a keyboard key read with
        // the mod's key reader: it needs config strandbox, and a pad script's controller input does not press it), and
        // `spawnmode on` holds the mode without it (the lab's and the tests').
        const bool open=editor&&(editor->shown()||editor->active());
        // Whose files: every kind's for the Strandbox, where any may be placed next; for a job those of whom it places, and none where it places nobody.
        const bool every=open||spawnModeLab;std::vector<const mod::spawnkinds::Kind*> kinds;
        if(every&&!regState->spawnModeEvery){for(size_t i=0;i<mod::spawnkinds::count();++i)kinds.push_back(mod::spawnkinds::at(i));}
        else if(job&&!regState->spawnModeOn)for(auto& name:mod::jobs::kindsOf(r->job()))kinds.push_back(mod::spawnkinds::find(name=="ghost"?"octopus":name));   // the ghost comes from the octopus's arena
        const bool want=(config.spawnPreload||spawnModeLab)&&config.puppetProbe&&!cargoCommand.empty()&&(every||job)&&world&&(regState->spawnModeOn?l.porter==regState->spawnModePorter:!kinds.empty());
        const auto hold=[&]{size_t n=0;for(const auto* k:kinds){if(!k||!mod::spawnkinds::ready(*k)||std::find(regState->spawnModeKinds.begin(),regState->spawnModeKinds.end(),k->name)!=regState->spawnModeKinds.end())continue;
                if(const auto b=mod::bossapi::kindNamed(k->name)){if(*b==mod::bossapi::Kind::Ghost)continue;bossFront.hold(*b);regState->spawnModeKinds.push_back(k->name);++n;}
                else if(spawnFront.hold(k->name)){regState->spawnModeKinds.push_back(k->name);++n;}}
            regState->spawnModeEvery=every;return n;};
        if(want&&!regState->spawnModeOn){
            spawnRegSetup();regState->spawnModeOn=true;regState->spawnModeTold=false;regState->spawnModeAt=now;regState->spawnModePorter=l.porter;regState->spawnModeMb=processMb();regState->spawnModeKinds.clear();
            spawnFront.holdPool(config.spawnPool);bossFront.poolHeadroom(config.spawnBossPool);spawnerState->bossPoolAsk=std::max(spawnerState->bossPoolAsk,config.spawnBossPool);
            const size_t n=hold();
            std::ostringstream o;o<<std::fixed<<std::setprecision(0)<<"SPAWNMODE on ("<<(spawnModeLab?"spawnmode on":job?"a job":"the Strandbox")<<"): "<<n<<" kinds' files loading, pools "<<config.spawnPool<<" (humans) and "
                <<config.spawnBossPool<<" (catchers); MULEs, Demens and BTs are resident or stream with their group; memory "<<regState->spawnModeMb<<" MB\n";note(o.str().c_str());}
        else if(want&&every&&!regState->spawnModeEvery){   // the Strandbox opens over a job
            const size_t n=hold();regState->spawnModeTold=false;regState->spawnModeAt=now;regState->spawnModeMb=processMb();note(("SPAWNMODE the Strandbox too: "+std::to_string(n)+" more kinds' files loading\n").c_str());}
        else if(!want&&regState->spawnModeOn){
            regState->spawnModeEvery=false;
            spawnFront.releaseHolds();bossFront.releaseHolds();regState->spawnModeOn=false;regState->spawnModeFreeing=world;regState->spawnModeOffAt=now;regState->spawnModeOffMb=processMb();
            std::ostringstream o;o<<std::fixed<<std::setprecision(0)<<"SPAWNMODE off"<<(world?"":" (a world change)")<<": giving every idle load back (the sharers of a unit first); memory "<<processMb()<<" MB\n";note(o.str().c_str());}
        if(regState->spawnModeFreeing&&!regState->spawnModeOn){   // every load of the mode given back (the sharers first, then their owners)
            std::vector<std::string> left;
            for(const auto& name:regState->spawnModeKinds){if(const auto b=mod::bossapi::kindNamed(name)){if(bosses.hasLoad(*b))left.push_back(name);}else if(spawnReg.hasLoad(name))left.push_back(name);}
            if(left.empty()||now-regState->spawnModeOffAt>120000){regState->spawnModeFreeing=false;const double mb=processMb();std::ostringstream o;o<<std::fixed<<std::setprecision(0);
                if(left.empty())o<<"SPAWNMODE off: everything given back in "<<(now-regState->spawnModeOffAt)<<" ms, memory "<<regState->spawnModeOffMb<<" -> "<<mb<<" MB\n";
                else{o<<"SPAWNMODE off: "<<left.size()<<" load(s) still held after 120 s:";for(auto& n:left)o<<" "<<n;o<<"; memory "<<mb<<" MB\n";}
                note(o.str().c_str());}}
        if(regState->spawnModeOn&&!regState->spawnModeTold){
            size_t in=0;for(const auto& name:regState->spawnModeKinds){if(const auto b=mod::bossapi::kindNamed(name))in+=bosses.loaded(*b);else in+=spawnReg.loaded(name);}
            if(in==regState->spawnModeKinds.size()||now-regState->spawnModeAt>120000){regState->spawnModeTold=true;const double mb=processMb();
                std::ostringstream o;o<<std::fixed<<std::setprecision(0)<<"SPAWNMODE preloaded "<<in<<" of "<<regState->spawnModeKinds.size()<<" kinds in "<<(now-regState->spawnModeAt)<<" ms; memory "<<regState->spawnModeMb<<" -> "<<mb<<" MB (+"<<(mb-regState->spawnModeMb)<<")\n";note(o.str().c_str());}}
    }
#endif
#ifndef MOD_FAKE_NETWORK
    uint64_t Runtime::ensureGroupPatrolPath(uint32_t key,const mod::spawnreg::Group& g,bool forSoldier,std::optional<mod::spawnreg::Vec3> walkAt,std::optional<mod::spawnreg::Vec3> walkFrom,double aside){
        namespace pp=mod::patrolpath;namespace sr=mod::spawnreg;
        // A follower's way: a leg towards the porter. The one there is stays while it ends near him; else it is taken up and laid anew.
        if(walkFrom&&walkAt){const double dx=(*walkAt)[0]-(*walkFrom)[0],dy=(*walkAt)[1]-(*walkFrom)[1],far=std::hypot(dx,dy);
            if(far>sr::LegM){const double part=sr::LegM/far;walkAt=sr::Vec3{(*walkFrom)[0]+dx*part,(*walkFrom)[1]+dy*part,(*walkFrom)[2]+((*walkAt)[2]-(*walkFrom)[2])*part};}
            if(const auto* old=regState->patrolPaths.forGroup(key)){const auto& end=old->points.back();
                if(old->once&&!aside&&std::hypot(end[0]-(*walkAt)[0],end[1]-(*walkAt)[1])<=sr::LegOffM)return old->address;
                if(!regState->patrolApi||!regState->patrolPaths.teardownGroup(*sampler,sampler->base,key,patrolGate(true),*regState->patrolApi,[this](const std::string& row){note(row.c_str());}))return old->address;}}
        if(const auto* existing=regState->patrolPaths.forGroup(key))return existing->address;
        const std::string mode=g.p.options.get("move.mode");
        const bool route=mode=="route",follow=mode=="follow",hold=g.p.behaviour==sr::Behaviour::Hold;
        const double radius=g.p.options.number("move.radius",int(sr::LeashRingM));
        pp::Spec spec;spec.type=forSoldier?pp::PathType::Warrior:pp::PathType::Mule;
        if(route){spec.points=pp::preparePoints(g.p.route,groundFor(g.p));spec.backAndForth=g.p.routeMode=="pingpong";spec.once=g.p.routeMode=="once";}
        else if(hold&&!follow){spec.points=pp::preparePoints(pp::buildHoldPoints(g.p.at,radius),groundFor(g.p));}
        else if(walkFrom&&walkAt){spec.points=pp::preparePoints(sr::wayRound(*walkFrom,*walkAt,aside),groundFor(g.p));spec.once=true;}
        else if(forSoldier||walkAt){spec.points=pp::preparePoints(pp::buildHoldPoints(walkAt?*walkAt:g.p.at,sr::LeashRingM),groundFor(g.p));}
        else return 0;   // MULE roam/follow does not need a mod-owned patrol path
        auto log=[this](const std::string& row){note(row.c_str());};
        if(!ensurePatrolApi()){
            const std::string why=regState->patrolUnavailable.empty()?std::string("patrol path native API unavailable"):regState->patrolUnavailable;
            regState->patrolPaths.recordFallback(key,why);
            log("PATROLPATH group "+std::to_string(key)+" refused ("+why+"); falling back to forced-destination steering\n");
            return 0;}
        std::string why;
        if(regState->patrolPaths.count()==0)regState->patrolBase=pp::countRegisteredPaths(*sampler,sampler->base);   // none of ours registered: the base of paths_delta
        return regState->patrolPaths.create(*sampler,sampler->base,key,spec,patrolGate(true),*regState->patrolApi,log,why);}
#endif
    std::optional<std::vector<Runtime::LifeMember>> Runtime::lifeMembers(const mod::spawnreg::Group& g){
        namespace lf=mod::spawnreg::life;std::vector<LifeMember> v;
        const auto* k=mod::spawnkinds::find(g.p.kind);if(!k||!sampler)return std::nullopt;
#ifndef MOD_FAKE_NETWORK
        if(k->family==mod::spawnreg::Family::Mule){auto m=regState->spawnMules.find(g.key);if(m==regState->spawnMules.end())return std::nullopt;
            for(const auto& b:m->second.batches)for(const auto& o:b.actors)v.push_back({o.id,o.actor,lf::Body::MuleClass});return v;}
        if(k->family==mod::spawnreg::Family::Human){
            if(g.p.kind.rfind("soldier",0)!=0)return std::nullopt;   // soldiers are MULE-class actors (MULE units); the rest have no life read
            for(auto id:g.members)for(const auto& o:warriorMade.owned)if(uint64_t(o.id)==id)v.push_back({uint32_t(o.id),o.actor,lf::Body::MuleClass});
            return v;}
        if(k->family==mod::spawnreg::Family::Bt){
            if(g.p.kind=="hands")return std::nullopt;
            auto it=regState->spawnBts.find(g.key);if(it==regState->spawnBts.end())return std::nullopt;
            for(const auto& o:it->second.owned())v.push_back({o.id,o.actor,o.kind==mod::btareas::Kind::Gazer?lf::Body::Gazer:lf::Body::Other});
            if(v.empty())return std::nullopt;   // a BT area whose gazers have not come yet: the area alone is not beaten
            return v;}
#endif
        return std::nullopt;}
    mod::spawnreg::life::Read Runtime::lifeRead(const LifeMember& m,float* hp){
        namespace sp=mod::spawners;namespace lf=mod::spawnreg::life;lf::Read r;
        if(!sampler||!m.actor)return r;
        uint8_t on=0;uint32_t now=0;
        r.live=sampler->read(m.actor+sp::ActorLive,&on,1)&&on&&sampler->read(m.actor+8,&now,4)&&(now&sp::NoActor)==(m.id&sp::NoActor);
        if(!r.live)return r;
        if(m.body==lf::Body::MuleClass){r.read=sampler->read(m.actor+lf::MuleState,&r.state,4)&&sampler->read(m.actor+lf::MuleFlags,&r.flags,4);
            if(hp)sampler->read(m.actor+mod::spawnreg::ActorLife,hp,4);}   // the unit config's life (shown by lifestate only)
        else if(m.body==lf::Body::Gazer){r.read=sampler->read(m.actor+mod::spawnreg::GazerLife,&r.life,4)&&sampler->read(m.actor+lf::GazerFlags,&r.flags,4);if(hp)*hp=r.life;}
        return r;}
    std::optional<uint32_t> Runtime::standingOf(const mod::spawnreg::Group& g){
        namespace lf=mod::spawnreg::life;const auto ms=lifeMembers(g);if(!ms)return std::nullopt;
        if(lifeSeen.size()>64)for(auto it=lifeSeen.begin();it!=lifeSeen.end();){auto x=spawnReg.groups().find(it->first);
            if(x==spawnReg.groups().end()||x->second.state!=mod::spawnreg::State::Alive)it=lifeSeen.erase(it);else ++it;}
        auto& seen=lifeSeen[g.key];std::vector<lf::Life> lives;
        for(const auto& m:*ms){bool was=seen.count(m.id)!=0;lives.push_back(lf::seenFirst(lf::classify(m.body,lifeRead(m)),was));if(was)seen.insert(m.id);}
        return lf::standing(lives,lf::downCounts(g.p.options));}
    void Runtime::spawnRegSetup(){
        if(regState->spawnRegReady)return;
        regState->spawnRegReady=true;namespace sr=mod::spawnreg;using R=sr::Result;
        spawnReg.note=[this](const std::string& row){note(row.c_str());};
        spawnFront.note=spawnReg.note;
        spawnReg.slots=[this]()->int64_t{return sampler?mod::muleat::freeWeaponSlots(*sampler):-1;};
        spawnReg.slotsText=[this]()->std::string{if(!sampler)return "weapon slots unreadable";const auto room=mod::muleat::poolRoom(*sampler);
            return mod::weaponslots::text(mod::weaponslots::stats(*sampler))+"; MULE actor pool "+(room.free<0?std::string("unreadable"):std::to_string(room.free)+" free of "+std::to_string(room.count))+
                " (every MULE, Demens and soldier actor takes one); object registry "+std::to_string(mod::muleat::registryRoom(*sampler).used)+" of "+std::to_string(mod::muleat::RegistryCapacity);};
        using sr::releaseOnly;using sr::stillOwned;using sr::idsOf;using sr::newIds;
#ifdef MOD_FAKE_NETWORK
        // The fake world: every family places at once and keeps what it made until released.
        for(auto f:{sr::Family::Boss,sr::Family::Human,sr::Family::Mule,sr::Family::Bt}){sr::Backend b;
            b.place=[this](const sr::Group& g,std::vector<uint64_t>& m,std::string&){for(uint32_t i=0;i<g.p.count;++i)m.push_back(regState->fakeSpawnNext++);return R::Ok;};
            b.alive=[](const sr::Group& g){return uint32_t(g.members.size());};
            b.release=[](const sr::Group&,std::string&){return R::Ok;};
            spawnReg.backend(f,b);}
#else
        auto log=[this](const std::string& row){note(row.c_str());};
        {   // Titans, whales, octopuses, quads: bossapi's Director (tickBosses steps it; its arena loads are its own), through
            // its front door; the group's trap options as the Director's placement (bossplace.h, shared with the module).
            mod::bossplace::Director d;
            d.place=[this](const mod::bossapi::Placement& p,std::string& why){return bossFront.place(p,why);};
            d.present=[this](uint32_t key){return bosses.present(key);};d.coming=[this](uint32_t key){return bosses.coming(key);};
            d.release=[this](uint32_t key,std::string& why){return bossFront.release(key,why);};
            d.refusedWhy=[this](uint32_t key){return bosses.refusedWhy(key);};
            spawnReg.backend(sr::Family::Boss,mod::bossplace::backend(d));}
        {   // Soldiers, Higgs, guns, launchers, planes: humanload's stream (pool N), then warriorat / higgsat / humanat.
            namespace hl=mod::humanload;namespace sp=mod::spawners;sr::Backend b;b.pooled=true;
            auto line=[this](const std::string& text){runHumanLoad(*hl::parse(text+" "+mod::runStamp(),mod::runStamp()),true);};
            b.load=[this,line](const std::string& kind,uint32_t pool,std::string& why){
                const auto k=hl::kindNamed(kind);if(!k){why="not a humanload kind";return R::Refused;}
                if(humanLoads[humanIndex(*k)].active)return R::Ok;   // a load of the kind held already (the lab's): taken as it is
                line("humanload "+kind+" pool "+std::to_string(std::min<uint32_t>(std::max<uint32_t>(pool,1),hl::PoolCeiling)));
                if(!humanLoads[humanIndex(*k)].active){why="humanload refused (the mod log says why)";return R::Refused;}
                return R::Ok;};
            b.loaded=[this,line](const std::string& kind,std::string& why){
                const auto k=hl::kindNamed(kind);if(!k){why="not a humanload kind";return R::Refused;}
                const auto& st=humanLoads[humanIndex(*k)];
                if(!st.active){why="the load was given back";return R::Refused;}
                line("humanloaded "+kind);   // complete: handed to warriorat / higgsat (runHumanLoad)
                if(!st.active){why=hl::family(*k)==hl::Family::Cliff?"humanloaded refused (for Cliff: his locator or config not found in the area file? the mod log says)":"humanloaded refused (the mod log says why)";return R::Refused;}
                if(st.complete)return R::Ok;
                why="the unit's file is streaming";return R::Waiting;};
            b.unload=[this,line](const std::string& kind,std::string& why){
                const auto k=hl::kindNamed(kind);if(!k||!humanLoads[humanIndex(*k)].active)return R::Ok;
                for(const auto s:hl::sharersOf(humanLoads,*k))line(std::string("humanunload ")+hl::name(s));   // the loads sharing its unit first (live sm2)
                line("humanunload "+kind);
                if(humanLoads[humanIndex(*k)].active){why="humanunload refused (the mod log says why)";return R::Refused;}
                return R::Ok;};
            b.place=[this,log](const sr::Group& g,std::vector<uint64_t>& m,std::string& why){
                const auto k=hl::kindNamed(g.p.kind);if(!k){why="not a humanload kind";return R::Refused;}
                const auto f=hl::family(*k);
                // Every armed body takes weapon slots from the game's 288 (muleat.h): MULE/Cliff 2 slots, Higgs 3 slots
                // (DSHiggsWeaponComponent vt[+0x58] 0x1921ef0). Soldiers are paced in tickSpawnReg; Higgs and Cliff wait.
                if(sampler){
                    if(f==hl::Family::Higgs){
                        if(!mod::muleat::overflow()){const int64_t free=mod::muleat::freeWeaponSlots(*sampler);
                            const int64_t needSlots=int64_t(g.p.count)*sp::HiggsWeaponSlots;
                            if(free<int64_t(mod::muleat::SlotReserve)+needSlots){
                                why="weapon slots: "+std::to_string(free)+" free of 288, "+std::to_string(g.p.count)+" Higgs bodies need "+std::to_string(needSlots)+" beyond the 24 kept";
                                return R::Waiting;}}
                    }else{const uint32_t fit=mod::muleat::bodiesThatFit(*sampler);
                        const uint32_t need=f==hl::Family::Cliff?g.p.count:(f==hl::Family::Soldier?1u:0u);
                        if(fit<need){why="weapon slots: "+std::to_string(mod::muleat::freeWeaponSlots(*sampler))+" free of 288, "+std::to_string(need)+" bodies need "+std::to_string(need*mod::muleat::SlotsPerBody)+" beyond the 24 kept";return R::Waiting;}}}
                // Soldiers are MULE-family actors: each takes one of the MULE manager's 256 pool entries (muleat.h).
                if(f==hl::Family::Soldier&&sampler){const auto fit=mod::muleat::actorsThatFit(*sampler);
                    if(fit<int64_t(g.p.count)){why="the MULE actor pool has room for "+std::to_string(std::max<int64_t>(fit,0))+" more actors (256 shared by every MULE, Demens and soldier; "+std::to_string(g.p.count)+" asked)";return R::Waiting;}}
                // No body another actor of the unit had (bodypool.h; live mx1 Higgs, mx2 Cliff): those given back are
                // destroyed now, so this one gets a fresh body at once; one not given back yet is asked again next step.
                if(f!=hl::Family::Soldier&&sampler){
                    uint64_t resource=humanLoads[humanIndex(*k)].resource;
                    if(f==hl::Family::Higgs&&higgsMade.kept)resource=higgsMade.kept->refs.resource;
                    uint64_t unit=0;if(resource)for(const auto& u:sp::readUnits(*sampler,sampler->base))if(u.resource==resource)unit=u.address;
                    if(unit){const auto c=mod::bodypool::clear(*sampler,unit,mod::bodypool::nativeFind(*sampler),mod::bodypool::native(*sampler),
                            [this](const std::string& row){note(("SPAWNREG "+row).c_str());},"spawn "+g.p.kind);
                        if(c.room==mod::bodypool::Room::Coming){why=c.why;return R::Soon;}
                        if(c.room==mod::bodypool::Room::Refused){why=c.why;return R::Refused;}}}
                if(f==hl::Family::Soldier){const auto before=idsOf(warriorMade.owned);
                    // warriorat makes the kept unit's soldiers: this kind's load is handed to it for the call (WW1, WW2,
                    // Vietnam, warriors_afg and friendly MULEs are separate units), and what was kept before is put back.
                    auto kept=warriorMade.kept;
                    if(!(kept&&kept->streamed&&kept->resource==humanLoads[humanIndex(*k)].resource)){
                        if(kept&&!kept->streamed){why="a warriorkeep is held (warriordrop first)";return R::Refused;}
                        auto mine=hl::adoptWarrior(*sampler,humanLoads[humanIndex(*k)],why);if(!mine)return R::Refused;warriorMade.kept=std::move(*mine);}
                    // Mod-owned DSPatrolPath so soldiers create directly on their own path without borrowing a world path.
                    const uint64_t ownPath=ensureGroupPatrolPath(g.key,g,true);
                    if(!ownPath)++regState->patrolBorrowed;   // warriorat borrows the nearest loaded path's first nodes for the call
                    // This kind's own unit resource, never "the only one" (several eras may be out).
                    sp::Command c;c.verb=sp::Verb::WarriorAt;c.count=g.p.count;c.hasAt=true;c.at=g.p.at;c.yaw=g.p.yaw;c.spots=memberSpots(g.p);c.weapon=-1;c.address=humanLoads[humanIndex(*k)].resource;
                    c.patrolPath=ownPath;
                    if(g.p.options.has("weapon")){c.weapon=g.p.options.number("weapon",-1);   // warriorat checks the id is registered and complete
                        note(("SPAWNREG group "+std::to_string(g.key)+" "+g.p.kind+": weapon "+std::to_string(c.weapon)+" asked for every member (warriorat checks it)\n").c_str());}
                    runSpawner(c,anchorNow(),true,0,false);
                    warriorMade.kept=kept;
                    m=newIds(warriorMade.owned,before);
                    if(ownPath&&regState->patrolApi){
                        if(m.empty())regState->patrolPaths.teardownGroup(*sampler,sampler->base,g.key,patrolGate(true),*regState->patrolApi,log);
                        else if(walksOwnPath(g)){const auto pgate=patrolGate(true);
                            for(uint64_t id:m){uint64_t actor=0;for(const auto& o:warriorMade.owned)if(uint64_t(o.id)==id){actor=o.actor;break;}
                                regState->patrolPaths.assign(*sampler,g.key,uint32_t(id),actor,pgate,*regState->patrolApi,log);}}}}
                else if(f==hl::Family::Higgs){const auto before=idsOf(higgsMade.owned);
                    if(g.p.options.has("kind.ring")||g.p.options.has("kind.phase")||g.p.options.has("life"))
                        note(("SPAWNREG group "+std::to_string(g.key)+" higgs: ring "+(g.p.options.has("kind.ring")?g.p.options.get("kind.ring")+" m":std::string("default"))
                            +", phase "+std::to_string(g.p.options.number("kind.phase",0))+", life "+std::to_string(g.p.options.number("life",100))+" %\n").c_str());
                    for(const auto& at:sr::points(g.p)){sp::Command c;c.verb=sp::Verb::HiggsAt;c.hasAt=true;c.at=at;c.mode=0;
                        if(g.p.behaviour==sr::Behaviour::Hold)c.path=sp::PathMode::Hold;   // his battle ring close to the point
                        c.ring=float(g.p.options.number("kind.ring",0));c.mode=uint32_t(g.p.options.number("kind.phase",0));c.life=float(g.p.options.number("life",100))/100.f;
                        runSpawner(c,anchorNow(),true,0,false);}
                    m=newIds(higgsMade.owned,before);}
                else if(f>=hl::Family::Gun){const auto before=idsOf(actorMade.owned);
                    hl::Command c;c.verb=hl::Verb::At;c.kind=*k;c.count=g.p.count;c.at=g.p.at;c.spots=memberSpots(g.p);c.yaw=g.p.yaw;runHumanLoad(c,true);
                    m=newIds(actorMade.owned,before);}
                else{   // Cliff (WW1, WW2, Vietnam): cliffat with the locator his load found in its area file, one per point
                    const auto& load=humanLoads[humanIndex(*k)];
                    if(!load.active||!load.complete){why="no complete humanload "+g.p.kind;return R::Refused;}
                    if(!load.locator){note(("SPAWNREG "+g.p.kind+": no Cliff locator was found in its area file: nothing placed\n").c_str());
                        why="no Cliff locator in the "+g.p.kind+" area file";return R::Refused;}
                    const auto before=idsOf(cliffMade.owned);
                    try{const auto api=hl::nativeCliff(*sampler);uint64_t manager=0;sampler->read(sampler->base+sp::ActorManagerSlot,&manager,8);
                        cliffMade.world(anchorNow().entity,manager,true);
                        for(const auto& at:spotsFor(g.p,sr::onGround(sr::points(g.p),groundFor(g.p))))hl::cliffAt(*sampler,load,at,cliffMade,api,[this](const std::string& row){note(row.c_str());});}
                    catch(const std::exception& e){why=std::string("unavailable: ")+e.what();return R::Refused;}
                    m=newIds(cliffMade.owned,before);}
                if(m.empty())why="none made (the mod log says why)";
                return R::Ok;};
            b.alive=[this](const sr::Group& g){
                const auto k=hl::kindNamed(g.p.kind);if(!k)return uint32_t(0);
                const auto f=hl::family(*k);
                // Only an actor live in the world now counts (its live byte +0x20, its id at +8).
                auto live=[this](uint64_t actor,uint32_t id){uint8_t on=0;uint32_t now=0;
                    return actor&&sampler->read(actor+sp::ActorLive,&on,1)&&on&&sampler->read(actor+8,&now,4)&&(now&sp::NoActor)==(id&sp::NoActor);};
                return f==hl::Family::Soldier?stillOwned(warriorMade.owned,g.members,live):f==hl::Family::Higgs?stillOwned(higgsMade.owned,g.members,live)
                    :f==hl::Family::Cliff?stillOwned(cliffMade.owned,g.members,live):stillOwned(actorMade.owned,g.members,live);};
            b.release=[this,log](const sr::Group& g,std::string& why){
                const auto k=hl::kindNamed(g.p.kind);if(!k)return R::Ok;
                const auto f=hl::family(*k);bool done=true;
                if(f==hl::Family::Soldier){
                    if(regState->patrolApi&&regState->patrolPaths.forGroup(g.key))regState->patrolPaths.detachGroup(*sampler,g.key,patrolGate(true),*regState->patrolApi,log);
                    done=releaseOnly(warriorMade.owned,g.members,[&]{sp::Command c;c.verb=sp::Verb::WarriorRelease;runSpawner(c,anchorNow(),true,0,false);});
                    if(done&&regState->patrolApi&&regState->patrolPaths.forGroup(g.key)&&!regState->patrolPaths.teardownGroup(*sampler,sampler->base,g.key,patrolGate(true),*regState->patrolApi,log)){
                        why="mod-owned patrol path teardown deferred (actor still references path)";return R::Refused;}}
                else if(f==hl::Family::Higgs)done=releaseOnly(higgsMade.owned,g.members,[&]{sp::Command c;c.verb=sp::Verb::HiggsRelease;runSpawner(c,anchorNow(),true,0,false);});
                else if(f==hl::Family::Cliff)done=releaseOnly(cliffMade.owned,g.members,[&]{   // by id: cliffrelease releases the owned list it is given
                    try{const auto api=hl::nativeCliff(*sampler);hl::cliffRelease(*sampler,cliffMade,api,[this](const std::string& row){note(row.c_str());});}
                    catch(const std::exception& e){note((std::string("SPAWNREG Cliff release unavailable: ")+e.what()+"\n").c_str());}});
                else done=releaseOnly(actorMade.owned,g.members,[&]{hl::Command c;c.verb=hl::Verb::Release;c.kind=*k;runHumanLoad(c,true);});
                if(!done){why="some stay (the mod log says why)";return R::Refused;}
                return R::Ok;};
            b.standing=[this](const sr::Group& g){return standingOf(g);};   // soldiers: dead or down in a fight
            spawnReg.backend(sr::Family::Human,b);}
        {   // MULEs and Demens: muleat, one State per group (its own stream and actors; released and dropped alone).
            namespace ma=mod::muleat;sr::Backend b;
            b.place=[this,log](const sr::Group& g,std::vector<uint64_t>& m,std::string& why){
                auto gate=muleAtGate(true);gate.lab=false;
                try{if(!spawnerState->muleAtApi){spawnerState->muleAtApi=ma::native(*sampler);spawnerState->muleAtApi->ground=groundFn();}}catch(const std::exception& e){why=std::string("unavailable: ")+e.what();return R::Refused;}
                auto it=regState->spawnMules.find(g.key);
                if(it==regState->spawnMules.end()){
                    ma::Request r;r.kind=g.p.kind=="demens"?ma::Kind::Demens:g.p.kind=="mule_friendly"?ma::Kind::Friendly:ma::Kind::Mule;r.count=g.p.count;r.at=g.p.at;r.spots=memberSpots(g.p);r.yaw=g.p.yaw;
                    if(g.p.options.get("steal")=="false"){r.steal=false;note(("SPAWNREG group "+std::to_string(g.key)+" mule: steal=false: no cargo theft (MuleType 2 on its own unit resource)\n").c_str());}
                    if(g.p.options.has("weapon")){r.weapon=g.p.options.number("weapon",-1);
                        note(("SPAWNREG group "+std::to_string(g.key)+" "+g.p.kind+": weapon "+std::to_string(r.weapon)+" asked for every member (muleat checks it)\n").c_str());}
                    auto& st=regState->spawnMules[g.key];
                    if(!ma::spawn(*sampler,r,gate,*spawnerState->muleAtApi,st,log)){why=st.failure.empty()?"refused (the mod log says why)":st.failure;regState->spawnMules.erase(g.key);return R::Refused;}
                    why="streaming";return R::Soon;}   // its stream finishes in a few frames (live mx1: RetryMs made it 1057 ms)
                auto& st=it->second;
                if(st.pending){why="streaming";return R::Soon;}
                for(auto& x:st.batches)for(auto& a:x.actors)m.push_back(a.id);
                if(m.empty())why=st.failure;
                else{
                    const uint64_t ownPath=ensureGroupPatrolPath(g.key,g,false);
                    if(ownPath&&regState->patrolApi){const auto pgate=patrolGate(true);
                        for(auto& x:st.batches)for(auto& a:x.actors)regState->patrolPaths.assign(*sampler,g.key,a.id,a.actor,pgate,*regState->patrolApi,log);}}
                return R::Ok;};
            b.alive=[this](const sr::Group& g){auto it=regState->spawnMules.find(g.key);if(it==regState->spawnMules.end())return uint32_t(0);
                uint32_t n=0;for(auto& x:it->second.batches)n+=uint32_t(x.actors.size());return n;};
            b.release=[this,log](const sr::Group& g,std::string& why){
                auto it=regState->spawnMules.find(g.key);
                if(regState->patrolApi&&regState->patrolPaths.forGroup(g.key))regState->patrolPaths.detachGroup(*sampler,g.key,patrolGate(true),*regState->patrolApi,log);
                if(it!=regState->spawnMules.end()&&spawnerState->muleAtApi){
                    auto gate=muleAtGate(true);gate.lab=false;
                    if(!ma::release(*sampler,gate,*spawnerState->muleAtApi,it->second,log)||!ma::drop(*sampler,gate,*spawnerState->muleAtApi,it->second,log)){why=it->second.failure;return R::Refused;}
                    regState->spawnMules.erase(it);}
                if(regState->patrolApi&&regState->patrolPaths.forGroup(g.key)&&!regState->patrolPaths.teardownGroup(*sampler,sampler->base,g.key,patrolGate(true),*regState->patrolApi,log)){
                    why="mod-owned patrol path teardown deferred (actor still references path)";return R::Refused;}
                return R::Ok;};
            b.standing=[this](const sr::Group& g){return standingOf(g);};   // MULEs killed or knocked out stay in its batches
            spawnReg.backend(sr::Family::Mule,b);}
        {   // Gazers, jellyfish, BT areas: btareas, one Holder per group (resident units; the area's rain renewed by tick).
            namespace bt=mod::btareas;sr::Backend b;
            b.place=[this,log](const sr::Group& g,std::vector<uint64_t>& m,std::string& why){
                auto gate=btAreasGate(true);gate.lab=false;gate.job=true;
                if(g.p.kind=="hands"){
                    // Hands on demand (live hn1): inside a registered BT area the nearest gazer already hunting is brought to
                    // 2 m of the point and the game's own chain sends its hands (btareas.h handsByHunter). None hunting yet:
                    // Waiting (asked again until PlaceMs, then refused with that reason); outside an area: refused.
                    const auto r=bt::handsByHunter(*sampler,g.p.at,gate,[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);},log);
                    why=r.why;
                    if(r.call==bt::HandsCall::NoHunter)return R::Waiting;
                    if(r.call!=bt::HandsCall::Moved)return R::Refused;
                    m.push_back(r.actor);return R::Ok;}
                auto& h=regState->spawnBts[g.key];const uint64_t now=mod::nowMs(),porter=anchorNow().entity;
                if(g.p.kind=="btarea"){
                    if(!h.place(*sampler,porter,now,g.p.at,float(g.p.spread),g.p.count,gate,btAreasAdapter(),log)){why="btarea refused (the mod log says why)";regState->spawnBts.erase(g.key);return R::Refused;}
                    m.push_back(0);}   // the area itself
                else{const auto kind=g.p.kind=="jellyfish"?bt::Kind::Jellyfish:bt::Kind::Gazer;
                    for(const auto& at:spotsFor(g.p,sr::onGround(sr::points(g.p),groundFor(g.p))))h.spawn(*sampler,porter,now,kind,at,gate,btAreasAdapter(),log);
                    // life (%) for gazers: each new one's ten lives scaled (actor+0x180..+0x1a4).
                    if(const int pct=g.p.options.number("life",100);pct!=100&&kind==bt::Kind::Gazer){unsigned n=0;
                        for(const auto& o:h.owned()){std::array<float,sr::GazerLives> l{};
                            if(o.kind!=bt::Kind::Gazer||!o.actor||!sampler->read(o.actor+sr::GazerLife,l.data(),sizeof l))continue;
                            const auto x=sr::scaledGazerLives(l,float(pct)/100.f);std::memcpy(reinterpret_cast<void*>(o.actor+sr::GazerLife),x.data(),sizeof x);++n;}
                        note(("SPAWNREG group "+std::to_string(g.key)+" gazer: life "+std::to_string(pct)+" %: "+std::to_string(n)+" gazer(s)\n").c_str());}}
                for(const auto& o:h.owned())m.push_back(o.id);
                if(m.empty()){why="none made (the mod log says why)";regState->spawnBts.erase(g.key);}
                return R::Ok;};
            b.alive=[this](const sr::Group& g){
                if(g.p.kind=="hands")return uint32_t(!g.members.empty()&&bt::handsGoing(*sampler,g.members[0])?1:0);
                auto it=regState->spawnBts.find(g.key);if(it==regState->spawnBts.end())return uint32_t(0);
                return uint32_t(it->second.owned().size())+(it->second.areaActive()?1u:0u);};
            b.release=[this,log](const sr::Group& g,std::string& why){
                if(g.p.kind=="hands")return R::Ok;   // the game's own gazer and crowd: nothing of ours to take back
                auto it=regState->spawnBts.find(g.key);if(it==regState->spawnBts.end())return R::Ok;
                auto gate=btAreasGate(true);gate.lab=false;gate.job=true;const uint64_t now=mod::nowMs(),porter=anchorNow().entity;
                if(!it->second.releaseAll(*sampler,porter,now,gate,btAreasAdapter(),log)||!it->second.drop(*sampler,porter,now,gate,btAreasAdapter(),log)){why="the BTs stay (the mod log says why)";return R::Refused;}
                regState->spawnBts.erase(it);return R::Ok;};
            b.standing=[this](const sr::Group& g){return standingOf(g);};   // gazers at life 0 stay in owned()
            spawnReg.backend(sr::Family::Bt,b);}
#endif
    }
    mod::groundz::Ground Runtime::groundUnder(double x,double y,std::optional<double> hint){
        if(!regState->groundTried&&sampler){regState->groundTried=true;if(const auto r=rays())regState->groundCast=mod::groundz::placesOf(r,mod::groundz::MuleLayer);}
        return mod::groundz::groundAt(regState->groundCast,x,y,hint);}
    // Where the height is a guess: the floor there, else the ground from further up. Nothing: it is not loaded.
    std::optional<double> Runtime::groundFrom(double x,double y,double z){
        for(double up:{0.,100.,250.}){const auto g=up==0?floorSaid(x,y,z):groundUnder(x,y,z+up);if(g.found)return double(g.z);}return std::nullopt;}
    mod::groundz::Ground Runtime::floorUnder(double x,double y,double z){groundUnder(x,y,z);return mod::groundz::floorAt(regState->groundCast,x,y,z);}
    std::optional<mod::groundz::Vec3> Runtime::layPlace(const mod::groundz::Vec3& at,unsigned nth){
        groundUnder(at[0],at[1],at[2]);auto& l=regState->laid;const uint64_t now=mod::nowMs();
        if(!l.when||l.at!=at||now>l.when+5000)l={at,now,mod::groundz::layPlaces(regState->groundCast,at)};
        if(l.places.empty())return std::nullopt;
        return l.places[nth%l.places.size()];}
    bool Runtime::insideHill(){
        auto& s=*regState;const uint64_t now=mod::nowMs();if(now<s.hillAt+500)return s.inHill;
        s.hillAt=now;const auto& p=cache.local.position;const mod::groundz::Vec3 eye=flyEditing?mod::groundz::Vec3{flycamView.at[0],flycamView.at[1],flycamView.at[2]}:mod::groundz::Vec3{p[0],p[2],p[1]};
        return s.inHill=mod::groundz::inHill(rays(),mod::groundz::MuleLayer,eye);}
    mod::groundz::Ground Runtime::floorNear(double x,double y,double z){const auto r=rays();return !r||insideHill()?floorUnder(x,y,z):mod::groundz::floorOn(r,mod::groundz::MuleLayer,x,y,z);}
    mod::groundz::Ground Runtime::floorSaid(double x,double y,double z){const auto g=floorUnder(x,y,z);return g.found&&std::fabs(g.z-z)<.3?g:floorNear(x,y,z);}
    mod::groundz::RayCast Runtime::rays(){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(!regState->rayTried&&sampler){regState->rayTried=true;try{regState->rayCast=mod::groundz::nativeRay(*sampler);}catch(const std::exception& e){note((std::string("GROUNDZ unavailable: ")+e.what()+"\n").c_str());}}
#endif
        return regState->rayCast;}
    mod::groundz::Vec3 Runtime::spotNudged(const mod::groundz::Vec3& at,const std::string& what,bool keep){
        const auto r=rays();if(!r)return at;
        namespace sc=mod::spotcheck;
        sc::Nudge n;
        if(keep){n.at=at;n.spot=sc::classify(r,at,sc::SpotLayer);n.after=n.spot;}
        else n=sc::nudge(r,at,sc::SpotLayer);
        if(const auto w=sc::warning(at,n);!w.empty())note(("SPOTCHECK warning: "+what+" at "+w+(keep?" (ground=keep: not moved)":"")+"\n").c_str());
        return n.at;}
    std::function<std::optional<double>(double,double,double)> Runtime::groundFor(const mod::spawnreg::Placement& p){
        if(p.options.get("ground")=="keep")return {};
        return groundFn();}
    // Each member's own point; none when there is one member or no distance is given: the kind's own ring then.
    std::vector<mod::spawnreg::Vec3> Runtime::memberSpots(const mod::spawnreg::Placement& p){
        if(p.count<2||(p.spread<=0&&!p.options.has("formation")))return {};
        return mod::spawnreg::points(p);}
    std::vector<mod::spawnreg::Vec3> Runtime::spotsFor(const mod::spawnreg::Placement& p,std::vector<mod::spawnreg::Vec3> points){
        if(p.options.get("ground")=="keep")return points;   // the given heights, as groundFor
        for(auto& at:points)at=spotNudged(at,"spawn "+p.kind+" member");
        return points;}
    std::function<std::optional<double>(double,double,double)> Runtime::groundFn(){
        // At the height that is known: whoever is placed under a roof stands under it, not on it.
        return [this](double x,double y,double hint)->std::optional<double>{const auto g=std::isfinite(hint)?floorSaid(x,y,hint):groundUnder(x,y,std::nullopt);if(g.found)return g.z;return std::nullopt;};}
    std::optional<float> Runtime::bossLifeOf(uint32_t key){
#ifdef MOD_FAKE_NETWORK
        (void)key;return std::nullopt;
#else
        auto it=spawnMade.fights.find(key);if(!sampler||it==spawnMade.fights.end())return std::nullopt;
        try{const auto snap=mod::bossstate::read(censusNow().units(*sampler),anchorNow().entity);
            for(const auto& a:snap.actors)if((a.id&mod::bossstate::NoActor)==(it->second.fight.id&mod::spawners::NoActor)&&a.life&&a.life->full>0)return a.life->current/a.life->full*100.f;}
        catch(const std::exception& e){noteLimited("bossstate-life",30000,std::string("BOSSSTATE life read failed: ")+e.what());}
        return std::nullopt;
#endif
    }
    void Runtime::runTrapLife(const mod::spawnreg::TrapLife& t){
        const auto members=spawnReg.bossMembers(mod::spawnreg::ownerOfTag(t.tag));
        if(t.member>=members.size()){note(("TRAPSYNC traplife "+std::to_string(t.tag)+": no boss member "+std::to_string(t.member)+" here\n").c_str());return;}
#ifdef MOD_FAKE_NETWORK
        note(("TRAPSYNC traplife "+std::to_string(t.tag)+" member "+std::to_string(t.member)+" to "+std::to_string(t.percent)+"% (fake world: not written)\n").c_str());
#else
        const uint32_t key=uint32_t(members[t.member]);auto it=spawnMade.fights.find(key);
        const auto now=bossLifeOf(key);
        if(it==spawnMade.fights.end()||!now){note(("TRAPSYNC traplife "+std::to_string(t.tag)+" member "+std::to_string(t.member)+": its life is not read here\n").c_str());return;}
        if(*now<=float(t.percent)+0.5f)return;   // this game's copy is as low already
        mod::bossstate::Owned owned;owned.id=it->second.fight.id;owned.territory=it->second.fight.picked;owned.farFight=true;
        owned.porter=spawnMade.porter;owned.manager=farState.manager;
        try{auto h=mod::bossstate::hit(*sampler,anchorNow().entity,bossStateGate(true),owned,unsigned(std::floor(*now-float(t.percent))),[this](const mod::bossstate::Actor& a,float percent){
                mod::storyboss::Part p;p.address=a.lifeAddress;p.percent=a.life->current/a.life->full*100.f;p.catcherType=uint8_t(a.kind);
                if(a.kind==3){p.titanDamage=a.component;p.titanEntity=a.entity;}
                mod::storyboss::nativeHurt(*sampler)(p,percent);});
            note(("TRAPSYNC traplife "+std::to_string(t.tag)+" member "+std::to_string(t.member)+" "+std::to_string(int(*now))+"% -> "+std::to_string(t.percent)+"%: "+h.detail+"\n").c_str());}
        catch(const std::exception& e){note((std::string("TRAPSYNC traplife unavailable: ")+e.what()+"\n").c_str());}
#endif
    }
    bool Runtime::syncAuthority(const mod::spawnreg::Group& g){
        return mod::trapopts::syncOf(g.p.options,g.p.kind)=="authority"&&steer->trapSteerByOwner.count(g.p.owner)&&mod::trapopts::listed(mod::trapopts::Walking,g.p.kind);}
    std::set<uint64_t> Runtime::rosterIds(){
        std::set<uint64_t> r;for(const auto& o:othersShown)r.insert(o.id);
        if(crowd)for(const auto& [id,name]:crowd->client().nearby())r.insert(id);
        return r;}
    uint8_t Runtime::memberAttacking(uint64_t key,uint64_t now){
        const auto it=animState->animMine.find(key);
        const bool a=it!=animState->animMine.end()&&it->second.attack.locked(now);
        bool& was=memberAttackTold[key];
        if(a!=was){was=a;if(a)++memberAttacks;
            noteLimited("enemyattack-"+std::to_string(key),5000,"ENEMYATTACK "+mod::bosstrap::hexText(key)+(a?": attacks, it stays in this game":": the attack is over")+" ("+std::to_string(memberAttacks)+" attacks)\n");}
        return a?mod::trapsteer::Attacking:0;}
    bool Runtime::hitFromAuthority(uint64_t from,uint64_t key,uint64_t now){
        return from!=0&&(trapAuth.of(key)==from||trapAuth.justLeft(key,from,now,5000));}
    void Runtime::authorityHeard(const ds::broadcast::SteerNews& n,uint64_t now){
        if(!mod::authority::knownSource(n.source,config.playerId,rosterIds())){++hits->authRefused;
            if(hits->authRefused<=5||hits->authRefused%100==0)note(("AUTHORITY refused a claim from player "+std::to_string(n.source)+": not a player this game knows ("+std::to_string(hits->authRefused)+" so far)\n").c_str());
            return;}
        for(const auto& g:n.groups)for(const auto& p:g.poses){const uint64_t k=mod::authority::bare(p.key);
            if(!trapAuth.find(k)){   // a world MULE this game does not track (yet): its authority's last word, for worldmules::select
                if(config.groupEnemyAuthority&&mod::worldmules::isWorld(k))worldMules->worldHeard.note(k,n.source,mod::authority::epochOf(p.key),p.position,now);
                else if(config.groupGazerAuthority&&mod::trapsteer::isBtKey(k))wbt->wbtHeard.note(k,n.source,mod::authority::epochOf(p.key),p.position,now);   // a world gazer this game does not track (yet)
                continue;}
            const uint64_t was=trapAuth.of(k);
            if(mod::trapsteer::isBtKey(k))wbtAuth.heard(k,n.source,mod::authority::epochOf(p.key),now);   // a pinned grab keeps its victim's game
            else trapAuth.heard(k,n.source,mod::authority::epochOf(p.key),now,(p.flags&mod::trapsteer::Attacking)!=0);   // its attack ends there (enemyattack.h)
            steer->trapMirror.member(k,trapAuth.of(k));
            if(trapAuth.of(k)!=was){
                if(mod::trapsteer::isBtKey(k))note(("AUTHORITY world gazer "+mod::bosstrap::hexText(k)+": player "+std::to_string(trapAuth.of(k))+" took it (epoch "+std::to_string(trapAuth.find(k)->epoch)+", was "+std::to_string(was)+")\n").c_str());
                else if(mod::worldmules::isWorld(k))note(("AUTHORITY world MULE "+mod::bosstrap::hexText(k)+": player "+std::to_string(trapAuth.of(k))+" took it (epoch "+std::to_string(trapAuth.find(k)->epoch)+", was "+std::to_string(was)+")\n").c_str());
                else note(("AUTHORITY member "+std::to_string(mod::trapsteer::keyMember(k))+" of trap tag "+std::to_string(mod::trapsteer::keyTrigger(k))
                +": player "+std::to_string(trapAuth.of(k))+" took it (epoch "+std::to_string(trapAuth.find(k)->epoch)+", was "+std::to_string(was)+")\n").c_str());}}}
    std::vector<mod::authority::Sam> Runtime::liveSams(){
        std::vector<mod::authority::Sam> v;const auto anchor=anchorNow();
        if(anchor.entity&&anchor.pose.available){const auto p=mod::puppet::transform(anchor.pose).position;v.push_back({config.playerId,{p[0],p[1],p[2]},ownAble()});}
        // Every connected player at the last place heard, fresh or stale: a far player's state may go stale (not sent to
        // players not near), and leaving him out made his game's members look unowned-near (authority.cpp, live 2026-11-27).
        const uint64_t now=mod::nowMs();
        // A player's state goes stale for seconds while he stands still (live: `connected 0 ... shown 0`): he counts at his last place
        // for worldmules::GraceMs after the last sign of him (the relay's nearby roster, or connected and fresh); gone at once when he
        // left the roster or the relay is offline (worldmules.h Presence).
        {std::vector<mod::worldmules::Player> known;std::map<uint64_t,bool> ables;
         for(const auto& o:othersShown){const auto& q=o.render.state.position;
            mod::worldmules::Player pl;pl.id=o.id;if(std::isfinite(q[0]))pl.at={q[0],q[2],q[1]};   // the core's State: y up
            pl.evidence=(o.connected&&std::isfinite(q[0])&&(q[0]!=0||q[1]!=0||q[2]!=0))||(crowd&&crowd->client().nearby().count(o.id)!=0);
            known.push_back(pl);
            bool able=mod::authority::ableOfFlags(o.render.state.flags);   // down, caught, a private room or a cutscene: on his presence
            const auto h=steer->ableHeard.find(o.id);if(h!=steer->ableHeard.end()&&now>=h->second.second&&now-h->second.second<=AbleFreshMs)able=h->second.first;   // what he says himself
            ables[o.id]=able;}
         steer->nearSams.look(known,!crowd||crowd->client().online(),now);
         for(const auto& e:steer->nearSams.present(now))v.push_back({e.id,e.at,ables.count(e.id)?ables[e.id]:true});}
        return v;}
    std::string Runtime::authorityScores(uint64_t key,const std::vector<mod::authority::Sam>& sams,uint64_t now){
        std::ostringstream o;o<<std::fixed<<std::setprecision(2);
        for(const auto& s:sams)o<<", player "<<s.player<<" threat "<<trapAuth.threatOf(key,s.player,now)<<(s.able?"":" unable");
        return o.str();}
    bool Runtime::ownAble(){
        if(ableOverride>=0)return ableOverride==1;
        return mod::authority::ableOfFlags(cache.local.flags)&&!steer->ownLoading&&!inEvent;}
    void Runtime::runAble(const mod::authority::Ask& a){
        ableOverride=a.ableSet;steer->ableTailUntil=0;
        note(("AUTHORITY able "+std::string(a.ableSet<0?"auto":a.ableSet?"yes":"no")+": this game's Sam is "+(ownAble()?"able":"unable")+" to be fought\n").c_str());}
    void Runtime::takeSteerNews(uint64_t now){   // the members' poses (trap, and with group_enemy_authority the world's MULEs and BTs) to trapMirror
        if(!crowd)return;
        const std::function<bool(uint64_t)> world=config.groupEnemyAuthority?std::function<bool(uint64_t)>([](uint64_t k){return mod::worldmules::isWorld(k)||mod::trapsteer::isBtKey(k);}):std::function<bool(uint64_t)>();
        for(auto& n:crowd->client().takeSteers()){const auto t=mod::trapsteer::trapPart(n,world);if(!t.groups.empty()){authorityHeard(t,now);steer->trapMirror.heard(t,now);}}}
    std::optional<uint64_t> Runtime::trapMemberKey(uint32_t groupKey,size_t i){
        const auto& gs=spawnReg.groups();auto g=gs.find(groupKey);if(g==gs.end())return std::nullopt;
        auto t=steer->trapSteerByOwner.find(g->second.p.owner);if(t==steer->trapSteerByOwner.end())return std::nullopt;
        size_t before=0;for(const auto& [k,x]:gs){if(k>=groupKey)break;if(x.p.owner==g->second.p.owner)before+=x.p.count;}
        if(before+i>255)return std::nullopt;
        return mod::trapsteer::memberKey(t->second.team,t->second.trigger,unsigned(before+i));}
    bool Runtime::trapMirrored(const std::string& owner){auto t=steer->trapSteerByOwner.find(owner);return t!=steer->trapSteerByOwner.end()&&t->second.owner!=config.playerId;}
    std::optional<mod::authority::Vec3> Runtime::mirroredPlace(uint64_t key,uint64_t now){if(const auto m=steer->trapMirror.where(key,now))return m->at;return std::nullopt;}
    std::vector<std::pair<uint64_t,std::optional<mod::trapsteer::Vec3>>> Runtime::memberPlaces(uint32_t key,const mod::spawnreg::Group& g,const std::optional<mod::bossstate::Snapshot>& snap){
        std::vector<std::pair<uint64_t,std::optional<mod::trapsteer::Vec3>>> v;
        const auto* k=mod::spawnkinds::find(g.p.kind);if(!k||!sampler)return v;
        namespace sp=mod::spawners;
        auto actorAt=[&](uint64_t a)->std::optional<mod::trapsteer::Vec3>{mod::trapsteer::Vec3 p{};uint8_t live=0;
            if(a&&sampler->read(a+sp::ActorLive,&live,1)&&live&&sampler->read(a+sp::ActorPosition,p.data(),24)&&std::isfinite(p[0])&&std::isfinite(p[1]))return p;return std::nullopt;};
        if(k->family==mod::spawnreg::Family::Boss){
            for(auto m:g.members){std::optional<mod::trapsteer::Vec3> at;uint64_t actor=0;auto f=spawnMade.fights.find(uint32_t(m));
                if(f!=spawnMade.fights.end()&&snap)for(const auto& a:snap->actors)if((a.id&mod::bossstate::NoActor)==(f->second.fight.id&sp::NoActor)){actor=a.address;at=a.position;}
                v.push_back({actor,at});}
            return v;}
        if(k->family==mod::spawnreg::Family::Mule){auto m=regState->spawnMules.find(key);if(m!=regState->spawnMules.end())for(const auto& b:m->second.batches)for(const auto& o:b.actors)v.push_back({o.actor,actorAt(o.actor)});return v;}
        if(k->family==mod::spawnreg::Family::Human){
            auto take=[&](const auto& owned){for(auto id:g.members)for(const auto& o:owned)if(uint64_t(o.id)==id)v.push_back({o.actor,actorAt(o.actor)});};
            if(g.p.kind.rfind("soldier",0)==0)take(warriorMade.owned);else if(g.p.kind=="higgs")take(higgsMade.owned);
            else if(g.p.kind.rfind("cliff",0)==0)take(cliffMade.owned);else take(actorMade.owned);}
        return v;}
    void Runtime::tickTrapSteer(uint64_t now){
        namespace ts=mod::trapsteer;
        // The registry's traps (jobs) and the world's MULEs (group_enemy_authority) share the table, the mirror and the STEER.
        const bool traps=jobGlue&&crowd&&sampler&&regState->spawnRegReady;
        const bool world=crowd&&sampler&&(config.groupEnemyAuthority||!worldMules->worldWalkers.empty()||!worldMules->worldFollowed.empty()||!wbt->wbtWalkers.empty()||!wbt->wbtFollowed.empty());
        if(!traps&&!world){if(!steer->trapSteerByOwner.empty()){steer->trapSteerByOwner.clear();steer->trapMirror.forget();steer->trapOwner.forget();trapAuth.forget();}return;}
        if(now<steer->trapSteerAt)return;steer->trapSteerAt=now+200;
        steer->trapSteerByOwner.clear();
        if(traps)for(const auto& t:jobGlue->steerTraps()){steer->trapSteerByOwner[mod::spawnreg::ownerOfTag(t.key)]=t;steer->trapMirror.owner(ts::trapOf(ts::memberKey(t.team,t.trigger,0)),t.owner);}
        if(steer->trapSteerByOwner.empty()&&!world)return;
        takeSteerNews(now);
        std::optional<mod::bossstate::Snapshot> snap;
#ifndef MOD_FAKE_NETWORK
        if(!steer->trapSteerByOwner.empty())   // only the traps' members use it: world MULEs alone need no actor walk
        try{snap=mod::bossstate::read(censusNow().units(*sampler),anchorNow().entity);}catch(const std::exception& e){noteLimited("bossstate-read",30000,std::string("BOSSSTATE read failed (the actors are not seen this tick): ")+e.what());}
#endif
        std::vector<ts::Member> mine;std::set<uint64_t> authKeys;std::vector<mod::authority::Sam> sams;bool samsRead=false;
        for(const auto& [key,g]:spawnReg.groups()){
            const bool lying=syncAuthority(g)&&bodiesKept(g,now);   // beaten, its bodies still in the world: every game goes on showing them as the authority's lie
            if(g.state!=mod::spawnreg::State::Alive&&!lying)continue;
            if(g.p.options.has("lead"))continue;   // a player leads it: his game says where it is (beastSay), and nobody else puts it anywhere
            auto t=steer->trapSteerByOwner.find(g.p.owner);if(t==steer->trapSteerByOwner.end())continue;
            const auto places=memberPlaces(key,g,snap);
            const bool owned=t->second.owner==config.playerId;
            const auto* k=mod::spawnkinds::find(g.p.kind);
            const bool auth=syncAuthority(g);
            if(auth&&!samsRead){sams=liveSams();samsRead=true;}
            for(size_t i=0;i<places.size();++i){const auto mk=trapMemberKey(key,i);if(!mk)continue;
                if(auth){   // sync=authority: the engaged Sam's game says it (authority.h); puppets are placed by tickPuppets
                    trapAuth.track(*mk,t->second.owner,now,ts::trapOf(*mk),0,key);authKeys.insert(*mk);
                    std::optional<mod::authority::Vec3> place;
                    if(trapAuth.mine(*mk,config.playerId))place=places[i].second;else if(const auto w=steer->trapMirror.where(*mk,now))place=w->at;
                    std::optional<mod::authority::CampGate> gate;
                    if(!lying&&!fallenOrStruck(*mk,now)){std::vector<CampMember> camp;
                        for(size_t j=0;j<places.size();++j){const auto mj=trapMemberKey(key,j);if(!mj||!places[j].second)continue;
                            CampMember c;c.key=*mj;c.actor=places[j].first;c.at=*places[j].second;c.loaded=trapAuth.mine(*mj,config.playerId);camp.push_back(c);}
                        gate=campGate(ts::trapOf(*mk),camp,sams,now);}
                    if(gate&&gate->blockNearer&&gate->why&&*gate->why)
                        noteLimited("camp-gate-"+std::to_string(ts::trapOf(*mk)),10000,"AUTHORITY camp "+std::to_string(ts::trapOf(*mk))+": "+gate->why+": a nearer Sam was not given the camp\n");
                    const auto why=lying||fallenOrStruck(*mk,now)?mod::authority::Why::None:trapAuth.decide(*mk,place,sams,config.playerId,now,gate?&*gate:nullptr);
                    if(why!=mod::authority::Why::None&&why!=mod::authority::Why::First)campNoted(ts::trapOf(*mk),now);
                    if(why!=mod::authority::Why::None)note(("AUTHORITY group "+std::to_string(key)+" "+g.p.kind+" member "+std::to_string(i)+": this game takes it ("
                        +mod::authority::name(why)+", epoch "+std::to_string(trapAuth.find(*mk)->epoch)+authorityScores(*mk,sams,now)+")\n").c_str());
                    steer->trapMirror.member(*mk,trapAuth.of(*mk));
                    if(trapAuth.mine(*mk,config.playerId)&&places[i].second){ts::Member m;m.key=mod::authority::withEpoch(*mk,trapAuth.find(*mk)->epoch);m.at=*places[i].second;m.flags=ts::Alive|memberAttacking(*mk,now);mine.push_back(m);}
                    continue;}
                if(!places[i].second)continue;
                if(owned){ts::Member m;m.key=*mk;m.at=*places[i].second;m.flags=ts::Alive;mine.push_back(m);continue;}
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                // A mirrored boss: placed at the owner's place once it is SnapM off (its entity and catcher actor).
                if(k&&k->family==mod::spawnreg::Family::Boss&&snap){const auto mv=steer->trapMirror.plan(*mk,*places[i].second,now,ts::WalkM,ts::SnapM);
                    if(mv.what!=ts::Do::Snap)continue;
                    for(const auto& a:snap->actors)if(a.address==places[i].first&&a.entity){const mod::ImageBase B=sampler->base;
                        mod::bossapi::placeAt(*sampler,a.entity,mv.to,[B](uint64_t e,const mod::bossapi::Transform* x){reinterpret_cast<void(*)(uint64_t,const mod::bossapi::Transform*)>(B+mod::bossapi::SetTransform)(e,x);});
                        mod::bossapi::Transform x{};if(sampler->readStrict(a.address+mod::moverclamp::ActorPlace,x.position,24)&&sampler->readStrict(a.address+mod::moverclamp::ActorBasis,x.basis,36)){
                            for(int c=0;c<3;++c)x.position[c]=mv.to[size_t(c)];mod::moverclamp::setActor(a.address,reinterpret_cast<const uint8_t*>(&x));}
                        if(++steer->trapSnaps%20==1)note(("TRAPSTEER "+g.p.kind+": a boss "+std::to_string(int(mv.error))+" m off the owner's placed there ("+std::to_string(steer->trapSnaps)+" so far)\n").c_str());}}
#else
                (void)k;
#endif
            }}
        tickWorldMules(now,mine,authKeys,sams,samsRead);
        tickWorldBts(now,mine,authKeys,sams,samsRead);
        trapAuth.keep(authKeys);
        auto& client=crowd->client();
        if(!mine.empty()&&!client.nearby().empty()&&now>=steer->trapSteerSentAt+ds::broadcast::SteerEveryMs){
            auto groups=steer->trapOwner.say(mine,now);
            if(!groups.empty()&&now>=labMuteUntil&&client.steer(groups,now)){steer->trapSteerSentAt=now;if(++steer->trapSteerSent%50==1)note(("TRAPSTEER says "+std::to_string(mine.size())+" member(s) of its trap(s) ("+std::to_string(steer->trapSteerSent)+" STEERs so far)\n").c_str());}}
    }
    // ---- Enemy animation (enemyanim.h): the authority's copies' controls to the puppets --------------------------------
    bool Runtime::animBind(AnimBind& b,uint64_t actor){
        namespace mt=mod::actorlayout;
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        const uint64_t e=mt::actorEntity(*sampler,actor);if(!e||!animatorVtable)return false;
        if(b.actor==actor&&b.entity==e&&b.manager&&animStillBound(b)){b.checkedAt=mod::nowMs();return true;}   // the parts are the game's: kept only while they check
        b=AnimBind{};b.actor=actor;b.entity=e;
        uint32_t components=0;uint64_t list=0;
        if(!sampler->read(e+mod::game::Entity::ComponentCount,&components,4)||components>4096||!q(e+mod::game::Entity::Components,list))return false;
        for(uint32_t i=0;i<components&&!b.manager;++i){uint64_t m=0,v=0,owner=0;if(q(list+8*i,m)&&q(m,v)&&v==animatorVtable&&q(m+0x48,owner)&&owner==e)b.manager=m;}
        uint32_t n=0;uint64_t slots=0;
        if(!b.manager||!sampler->read(b.manager+0x50,&n,4)||!n||n>mod::enemyanim::RecordsMax||!q(b.manager+0x58,slots)){b.manager=0;return false;}
        std::vector<std::string> names(n);b.skip.assign(n,false);
        for(uint32_t i=0;i<n;++i){uint64_t nm=0;char t[48]{};if(q(slots+48ull*i,nm)&&sampler->read(nm,t,sizeof t-1))names[i]=t;
            b.skip[i]=names[i]=="Teleported"||(names[i]=="Distance_To_Camera"&&!animState->animCameraCopied);}   // each game's own teleports (and camera, unless `enemyanim camera on`)
        b.layout=mod::enemyanim::layoutHash(names);b.records=n;
        b.aimBody=animAimBody(actor);if(b.aimBody)q(b.aimBody-0x10,b.aimHead);   // its first word, for the frame's check
        b.checkedAt=mod::nowMs();
        for(uint32_t i=0;i<components&&!b.weapon;++i){uint64_t c=0,v=0;if(q(list+8*i,c)&&q(c,v)&&v==sampler->base+0x3dba588)b.weapon=c;}
        return true;}
    uint64_t Runtime::animAimBody(uint64_t actor){
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        if(const auto c=mod::mulegoal::read(*sampler,sampler->base,actor);c.ai&&*c.ai){uint64_t body=0;if(q(*c.ai+mod::mulegoal::AiRequests,body)&&body)return body+0x10;}
        return 0;}
    // The binding's parts are the game's and are freed or replaced with the world or the actor: read them again.
    bool Runtime::animStillBound(const AnimBind& b){
        namespace ea=mod::enemyanim;
        if(!sampler||!animatorVtable||!b.actor)return false;
        return ea::stillBound(*sampler,ea::Bound{b.actor,b.entity,b.manager,b.aimBody,b.weapon},mod::actorlayout::actorEntity(*sampler,b.actor),animAimBody(b.actor),
            ea::Parts{animatorVtable,sampler->base+0x3dba588});}
    // The frame's check (P1): a handful of reads per binding; the full walk only every FullCheckMs (and at each tick's bind).
    bool Runtime::animFrameBound(AnimBind& b,uint64_t now){
        namespace ea=mod::enemyanim;
        if(!sampler||!animatorVtable||!b.actor)return false;
        if(!ea::quickBound(*sampler,ea::Bound{b.actor,b.entity,b.manager,b.aimBody,b.weapon,b.aimHead},mod::actorlayout::actorEntity(*sampler,b.actor),
            ea::Parts{animatorVtable,sampler->base+0x3dba588}))return false;
        if(!ea::fullDue(now,b.checkedAt))return true;
        if(!animStillBound(b))return false;
        b.checkedAt=now;return true;}
    void Runtime::animDrop(){poseDrop();animState->animMine.clear();animState->animPuppets.clear();animState->animHeard.clear();animState->animShots.clear();mod::animmsg::watch({});
        // The hits, conditions and what was heard of who can be fought belong to the world's copies as well. A new sender starts at a
        // new seq: a receiver still remembers the old ones for a minute.
        hitSend=mod::enemyhit::Sender(uint16_t(mod::nowMs()));hits->hitRecv=mod::enemyhit::Receiver();hits->hitAdmit=mod::enemyhit::Admission();hits->hitSpeak=mod::enemyhit::Speaker();hits->hitConds=mod::enemyhit::Conditions();
        eng->engage.clear();hits->hitHold.clear();hits->hitActors.clear();hits->hitSeen.clear();hits->hitWasMine.clear();hits->hitDownAt.clear();hits->hitUpWarned.clear();hits->hitQueue.clear();hits->hitNative.clear();hits->hitApply.clear();steer->ableHeard.clear();
        mod::mulehit::watchSet({});}   // the wraps leave every entity alone until the next bindings
    bool Runtime::readJoints(uint64_t e,std::vector<float>& quats){
        uint64_t m=0,sk=0,b=0;int32_t k=0,n=0;
        if(!e||!sampler->read(e+mod::game::Entity::Model,&m,8)||!m||!sampler->read(m+mod::game::SkinnedModel::PoseIndex,&k,4)||k<0||k>1||!sampler->read(m+mod::game::SkinnedModel::skeletonOf(k),&sk,8)||!sk
           ||!sampler->read(sk+mod::game::Skeleton::JointCount,&n,4)||n<=0||n>512||!sampler->read(m+mod::game::SkinnedModel::jointsOf(k),&b,8)||!b)return false;
        std::vector<float> all(size_t(n)*12);if(!sampler->read(b,all.data(),all.size()*4))return false;
        quats.resize(size_t(n)*4);for(int32_t j=0;j<n;++j)std::memcpy(&quats[size_t(j)*4],&all[size_t(j)*12],16);return true;}
    uint64_t Runtime::lookAtOf(uint64_t e){
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        uint32_t n=0;uint64_t list=0;if(!e||!sampler->read(e+mod::game::Entity::ComponentCount,&n,4)||n>4096||!q(e+mod::game::Entity::Components,list))return 0;
        for(uint32_t i=0;i<n;++i){uint64_t c=0,v=0;if(q(list+8*i,c)&&q(c,v)&&v==sampler->base+0x3ef96d8)return c;}
        return 0;}
    void Runtime::enemyDescribe(uint64_t key,uint64_t e,const char* role){
        if(!e||animState->animDescribed.count(e))return;animState->animDescribed.insert(e);
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        std::ostringstream o;o<<"ENEMYBIND key 0x"<<std::hex<<key<<std::dec<<" "<<role<<" entity "<<mod::bosstrap::hexText(e);
        uint64_t m=0,sk=0,joints=0;int32_t k=0,n=0;
        if(q(e+mod::game::Entity::Model,m)&&sampler->read(m+mod::game::SkinnedModel::PoseIndex,&k,4)&&k>=0&&k<=1&&q(m+mod::game::SkinnedModel::skeletonOf(k),sk)&&sampler->read(sk+mod::game::Skeleton::JointCount,&n,4)&&q(sk+mod::game::Skeleton::Joints,joints)&&n>0&&n<=512){
            o<<" joints "<<n<<":";for(int32_t j=0;j<n;++j){uint64_t name=0;char t[48]{};if(q(joints+0x10ull*uint64_t(j),name)&&sampler->read(name,t,sizeof t-1))o<<" "<<j<<"="<<t;else o<<" "<<j<<"=?";}}
        {uint64_t man=0;for(const auto& [k2,m]:animState->animMine)if(m.b.entity==e)man=m.b.manager;for(const auto& [k2,p]:animState->animPuppets)if(p.entity==e)man=p.manager;
         uint32_t rn=0;uint64_t slots=0;
         if(man&&sampler->read(man+0x50,&rn,4)&&rn<=512&&q(man+0x58,slots)){o<<" | records "<<rn<<":";
            for(uint32_t i=0;i<rn;++i){uint64_t nm=0;char t[48]{};uint8_t k=0;sampler->read(slots+48ull*i+0xd,&k,1);
                if(q(slots+48ull*i,nm)&&sampler->read(nm,t,sizeof t-1))o<<" "<<i<<"="<<t<<"/"<<unsigned(k);}}}
        uint32_t c=0;uint64_t list=0;
        if(sampler->read(e+mod::game::Entity::ComponentCount,&c,4)&&c<=4096&&q(e+mod::game::Entity::Components,list)){o<<" | components "<<c<<":";
            for(uint32_t i=0;i<c;++i){uint64_t comp=0,v=0;if(q(list+8*i,comp)&&q(comp,v))o<<" image+"<<std::hex<<(v-sampler->base)<<std::dec;}}
        o<<"\n";note(o.str().c_str());}
    uint64_t Runtime::weaponState(uint64_t comp){
        uint64_t arr=0,w=0;uint8_t i=0;
        if(!comp||!sampler->read(comp+0x68,&arr,8)||!arr||!sampler->read(comp+0xa0,&i,1)||i>8||!sampler->read(arr+8ull*i,&w,8))return 0;
        return w;}
    bool Runtime::enemyAnimPlaces(uint64_t key,uint64_t now) const{
        if(!animState->animPuppets.count(key))return false;auto h=animState->animHeard.find(key);
        return h!=animState->animHeard.end()&&now<=h->second.at+AnimStaleMs;}
    // ---- Hits, conditions and threat on the copies (enemyhit.h) ------------------------------------------------------------
    std::optional<Runtime::Vitals> Runtime::readVitals(uint64_t actor){
        namespace sp=mod::spawners;namespace sr=mod::spawnreg;
        if(!sampler||!actor)return std::nullopt;
        uint8_t live=0;uint32_t state=0,flags=0;Vitals v;uint64_t cfg=0;
        if(!sampler->read(actor+sp::ActorLive,&live,1)||!live||!sampler->read(actor+sr::life::MuleState,&state,4)||!sampler->read(actor+sr::life::MuleFlags,&flags,4)||state==5)return std::nullopt;   // gone: removed, or the actor was freed
        if(!sampler->read(actor+sr::ActorLife,&v.life,4)||!sampler->read(actor+sr::ActorStamina,&v.stamina,4))return std::nullopt;
        if(sampler->read(actor+sr::ActorUnitConfig,&cfg,8)&&cfg){sampler->read(cfg+sr::ConfigMaxLife,&v.full,4);sampler->read(cfg+sr::ConfigMaxStamina,&v.fullStamina,4);}
        // A realized copy's pools are its damage component's (life +0x1ec of +0x1dc, conscious +0x1f0 of +0x1e0); the actor's are
        // those of a copy without a body.
        {uint64_t d=0,vt=0;float lim[2]{},now2[2]{};
         if(sampler->read(actor+0xe90,&d,8)&&d&&sampler->read(d,&vt,8)&&vt==sampler->base+mod::mulehit::DamageVtable&&sampler->read(d+0x1dc,lim,8)&&sampler->read(d+0x1ec,now2,8)
            &&std::isfinite(lim[0])&&std::isfinite(lim[1])&&lim[0]>0&&lim[1]>0&&std::isfinite(now2[0])&&std::isfinite(now2[1])){
            v.life=now2[0];v.full=lim[0];v.stamina=now2[1];v.fullStamina=lim[1];v.comp=d;}}
        if(!std::isfinite(v.full))v.full=0;
        if(!std::isfinite(v.fullStamina))v.fullStamina=0;
        v.cond=mod::enemies::condition(state,flags);
        return v;}
    void Runtime::defeatCopy(uint64_t key,uint64_t actor,uint8_t kind,uint64_t now){
        (void)now;
        if(!enemyTried){enemyTried=true;try{enemyDefeat=censusWriter(mod::enemies::nativeDefeat(*sampler));}catch(const std::exception& e){note((std::string("ENEMY unavailable: ")+e.what()+"\n").c_str());}}
        if(!enemyDefeat){note(("ENEMYHIT condition key "+mod::bosstrap::hexText(key)+" down "+mod::enemyhit::conditionName(kind)+": the game's defeat is unavailable\n").c_str());return;}
        if(mod::mulehit::installed())if(const uint64_t e=mod::actorlayout::actorEntity(*sampler,actor))mod::mulehit::allow(e,600);   // a puppet's own queue must take the authority's defeat
        enemyDefeat(actor,kind);
        // A world MULE: this is the authority's word, not a fall to tell the others of (group_enemies' down events would echo it).
        if(mod::worldmules::isWorld(key)){const auto i=worldMules->worldInfo.find(key);if(i!=worldMules->worldInfo.end())enemySync.applied(i->second.enemyKey);}
        note(("ENEMYHIT condition key "+mod::bosstrap::hexText(key)+" down "+mod::enemyhit::conditionName(kind)+"\n").c_str());}
    bool Runtime::fallenOrStruck(uint64_t key,uint64_t now){
        const auto* e=trapAuth.find(key);if(!e||e->player==config.playerId||now>e->heardAt+mod::authority::StaleMs)return false;   // its own, or its authority is silent: the usual rule
#ifndef MUTANT_ENEMYHIT_CLAIM_FALLEN
        const auto said=hits->hitConds.latest(key,now);
        if(said&&said->say.condition!=mod::enemies::Up)return true;
        if(auto it=hits->hitHold.find(key);it!=hits->hitHold.end()){
            if(now<it->second.first&&(hitSend.inFlight(key)||!said||said->say.rev==it->second.second))return true;
            if(now>=it->second.first)hits->hitHold.erase(it);}
        for(const auto& a:hits->hitQueue)if(a.hit.key==key)return true;
#endif
        return false;}
    // A copy that lies while its authority's stands: the damage component's own recovery (0x2afb950; research/mule-hits.md,
    // "Down, dead and recovery"): down flags cleared, the down animation ended, the conscious pool full. Not for the dead.
    bool Runtime::recoverCopy(uint64_t actor){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        static const std::array<uint8_t,13> want{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x81,0x78,0x06,0x00,0x00};
        uint64_t d=0,vt=0,owner=0;const auto v=readVitals(actor);
        if(!v||v->cond==mod::enemies::Dead||!mod::codepins::differs(*sampler,"recover",0x2afb950,want.data(),want.size()).empty())return false;
        if(!sampler->read(actor+0xe90,&d,8)||!d||!sampler->read(d,&vt,8)||vt!=sampler->base+mod::mulehit::DamageVtable||!sampler->read(d+0x48,&owner,8)||owner!=mod::actorlayout::actorEntity(*sampler,actor))return false;
        reinterpret_cast<void(*)(uint64_t)>(sampler->base+0x2afb950)(d);return true;
#else
        (void)actor;return false;
#endif
    }
    // The authority applies a hit to its awake copy: strict authority/stale/target checks first, then native record queue replay
    // (mulehit.h), then Stranded Together D2 DamageInfo -> OnHit apply (enemyhit_apply.h, guarded by group_enemy_native_damage), then
    // restrain tie-gauge fill/hold (guarded by group_enemy_restrain) and the pool-poke + defeat fallback.
    void Runtime::applyHit(uint64_t from,const mod::enemyhit::Hit& h,uint64_t actor,uint64_t now){
        namespace eh=mod::enemyhit;namespace sr=mod::spawnreg;namespace eha=mod::enemyhitapply;
        const bool mine=trapAuth.mine(h.key,config.playerId);
        if(!mine){++hitStat.dropped;note(("ENEMYHIT dropped key "+mod::bosstrap::hexText(h.key)+" from "+std::to_string(from)+" seq "+std::to_string(h.seq)+": no longer authority\n").c_str());return;}
        if(h.ageMs>mod::enemyrelay::StaleHitMaxMs){++hitStat.dropped;note(("ENEMYHIT dropped key "+mod::bosstrap::hexText(h.key)+" from "+std::to_string(from)+" seq "+std::to_string(h.seq)+": stale hit ("+std::to_string(h.ageMs)+" ms)\n").c_str());return;}
        const auto v=readVitals(actor);
        if(!v){++hitStat.dropped;note(("ENEMYHIT dropped key "+mod::bosstrap::hexText(h.key)+" from "+std::to_string(from)+" seq "+std::to_string(h.seq)+": the copy is gone or unreadable\n").c_str());return;}
        if(v->cond==mod::enemies::Dead){++hitStat.dropped;note(("ENEMYHIT dropped key "+mod::bosstrap::hexText(h.key)+" from "+std::to_string(from)+" seq "+std::to_string(h.seq)+": the copy is already dead\n").c_str());return;}
        if((h.flags&eh::FlagNative)&&nativeReplay(from,h,actor,*v,now))return;   // the game's own record: its update does the damage
        if(!hits->hitApplyBound&&sampler){
            hits->hitApplyBound=true;
            hits->hitApply.bind(eha::nativeOps(*sampler));
            if(!hits->hitApply.damageReady()&&!hits->hitApply.damageWhy().empty())
                note(("ENEMYHIT native DamageInfo apply unavailable ("+hits->hitApply.damageWhy()+"): using record queue or pools\n").c_str());
        }
        int joints=0;
        if(sampler){
            if(const uint64_t ent=mod::actorlayout::actorEntity(*sampler,actor)){
                std::vector<float> quats;
                if(readJoints(ent,quats))joints=int(quats.size()/4);
            }
        }
        const eha::Target target=sampler?eha::readTarget(*sampler,h.key,actor,mine,true,v->cond,joints):eha::Target{};
        const eha::Settings settings{config.groupEnemyNativeDamage,config.groupEnemyRestrain};
        // Sender attribution (eha::attribute): a hit this game's own player made keeps the local porter credit and no context owner. A
        // relayed hit is applied with the sender's body here as the context owner and its GameActor id as the credit, or the game's own
        // "no actor" id when the body has none (our bodies have none): never the authority's own Sam.
        uint64_t attackerBody=0;uint32_t remoteId=0;bool idRead=false;
        if(from!=config.playerId){
            attackerBody=otherBodies?otherBodies->entity(from):0;
            // A failed read must not leave an output-buffer value in the credit: only a successful read of a real actor id counts.
            idRead=attackerBody&&sampler&&sampler->read(attackerBody+mod::game::Entity::ActorId,&remoteId,4);
        }
        const auto who=eha::attribute(from,config.playerId,attackerBody,idRead,remoteId);
        const uint32_t attackerId=who.credit;
        if(settings.nativeDamageApply&&(h.flags&eh::FlagNative)&&mod::enemyrelay::damageApplyAttackOk(h.native.attackId)){
            {
            const auto out=hits->hitApply.applyDamage(from,h,target,settings,now,0,who.owner,attackerId);
            if(out.verdict==eha::Verdict::AppliedDamageInfo){
                ++hitStat.applied;
                hits->hitNative[h.key]={now,v->life,v->stamina};
                std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"ENEMYHIT damageapply key "<<mod::bosstrap::hexText(h.key)<<" from "<<from<<" seq "<<h.seq
                    <<" attack 0x"<<std::hex<<out.attack<<std::dec<<" amount "<<out.amount<<" serial 0x"<<std::hex<<out.serial<<std::dec;
                if(from!=config.playerId)o<<" attacker 0x"<<std::hex<<attackerId<<std::dec;
                o<<" local 0x"<<std::hex<<hits->hitApply.credit()<<std::dec;   // the authority's own porter: a relayed hit must never carry this credit
                if(from!=config.playerId)o<<(attackerId==mod::game::GameActor::NoActor?" (no actor id: the game's own none)":"")<<(who.owner?" owner body":" no owner");
                o<<"\n";note(o.str().c_str());
                return;
            }
            if(out.verdict==eha::Verdict::Duplicate||out.verdict==eha::Verdict::Echo||out.verdict==eha::Verdict::NotAuthority||out.verdict==eha::Verdict::Stale){
                ++hitStat.dropped;
                note(("ENEMYHIT dropped key "+mod::bosstrap::hexText(h.key)+" from "+std::to_string(from)+" seq "+std::to_string(h.seq)+": "+eha::text(out.verdict)+"\n").c_str());
                return;
            }
            if(out.verdict==eha::Verdict::Failed||out.verdict==eha::Verdict::Unattributed){
                note(("ENEMYHIT damageapply key "+mod::bosstrap::hexText(h.key)+" seq "+std::to_string(h.seq)+" not applied ("+eha::text(out.verdict)+"): the pools instead\n").c_str());
            }
            }
        }
        static const auto poke=mod::mulegoal::nativePoke();
        const auto p=eh::plan(v->life,v->stamina,h);
        if(p.life!=v->life)poke(actor+sr::ActorLife,&p.life,4);
        if(p.stamina!=v->stamina)poke(actor+sr::ActorStamina,&p.stamina,4);
        // The realized component's own pools (life +0x1ec, the conscious one +0x1f0; research/mule-hits.md): its update writes
        // them over the actor's (live 2026-12-02: 1500 -> 1200 was 1500 again at once). Verified owner match via target.damageComp.
        if(target.damageComp&&sampler){
            float pool[2]{};
            if(sampler->read(target.damageComp+mod::mulehit::DamageLifeNow,pool,8)&&std::isfinite(pool[0])&&std::isfinite(pool[1])){
                const float life=std::min(pool[0],std::max(pool[0]-h.life,eh::Epsilon)),con=std::min(pool[1],std::max(pool[1]-h.stamina,eh::Epsilon));
                if(life!=pool[0])poke(target.damageComp+mod::mulehit::DamageLifeNow,&life,4);
                if(con!=pool[1])poke(target.damageComp+mod::mulehit::DamageConsciousNow,&con,4);
            }
        }
        // A restrain (rope or bola) relayed from another game: the damage component's tie gauge is filled to its maximum and held while it
        // decays (enemyrelay_rules.h; static offsets, guarded off by default behind group_enemy_restrain).
        if((h.flags&eh::FlagTied)||((h.flags&eh::FlagNative)&&mod::enemyrelay::isRestrainAttack(h.native.attackId))){
            const auto rout=hits->hitApply.applyRestrain(h,target,settings,now);
            if(rout.verdict==eha::Verdict::AppliedRestrain){
                note(("ENEMYHIT restrain key "+mod::bosstrap::hexText(h.key)+": tie gauge "+std::to_string(rout.gaugeBefore)+" -> "+std::to_string(rout.gaugeAfter)+(rout.holding?" (holding)\n":"\n")).c_str());
            }else if(rout.verdict==eha::Verdict::GuardedOff&&(++hits->restrainGuardedLogged<=5||hits->restrainGuardedLogged%50==0)){
                note(("ENEMYHIT restrain key "+mod::bosstrap::hexText(h.key)+" skipped (group_enemy_restrain off; "+std::to_string(hits->restrainGuardedLogged)+" so far)\n").c_str());
            }
        }
        uint8_t cond=v->cond;
        if(p.defeat&&v->cond==mod::enemies::Up){defeatCopy(h.key,actor,p.kind,now);cond=p.kind;++hitStat.downs;}
        ++hitStat.applied;
        std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"ENEMYHIT applied key "<<mod::bosstrap::hexText(h.key)<<" from "<<from<<" seq "<<h.seq<<" life "<<v->life<<" -> "<<p.life
            <<" stamina "<<v->stamina<<" -> "<<p.stamina<<" cond "<<eh::conditionName(cond)<<"\n";note(o.str().c_str());
        // What was done here is not a hit by this game's porter: what was seen moves with it, and the copies hear the condition.
        auto& seen=hits->hitSeen[h.key];seen={true,p.life,p.stamina,cond};
        hits->hitSpeak.set(h.key,cond,eh::permille(p.life,v->full),eh::permille(p.stamina,v->fullStamina));}
    // A hand-over: the copy this game wakes was a puppet and took no blow, while the old authority's copy lost what the hits took.
    // It starts from what the old authority last said of the member (enemyhit::carried: lowered, never raised), written where
    // applyHit writes: the actor's pools and a realized copy's damage component's (its update writes them over the actor's).
    void Runtime::carryPools(uint64_t key,uint64_t actor,uint64_t now){
        namespace eh=mod::enemyhit;namespace sr=mod::spawnreg;
        const auto said=hits->hitConds.lastWord(key,now);if(!said)return;   // not latest(): the silent authority's word has just expired
        const auto v=readVitals(actor);if(!v)return;
        const auto c=eh::carried(v->life,v->full,v->stamina,v->fullStamina,said->say);if(!c.changed)return;
        static const auto poke=mod::mulegoal::nativePoke();
        poke(actor+sr::ActorLife,&c.life,4);poke(actor+sr::ActorStamina,&c.stamina,4);
        {uint64_t d=0,vt=0;
         if(sampler->read(actor+mod::mulehit::ActorDamage,&d,8)&&d&&sampler->read(d,&vt,8)&&vt==sampler->base+mod::mulehit::DamageVtable){
            poke(d+mod::mulehit::DamageLifeNow,&c.life,4);poke(d+mod::mulehit::DamageConsciousNow,&c.stamina,4);}}
        hits->hitSeen[key]={true,c.life,c.stamina,v->cond};   // not a hit by this game's player
        hits->hitSpeak.set(key,v->cond,eh::permille(c.life,v->full),eh::permille(c.stamina,v->fullStamina));
        std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"ENEMYHIT carried key "<<mod::bosstrap::hexText(key)<<" from "<<said->from<<" life "<<v->life<<" -> "<<c.life
            <<" stamina "<<v->stamina<<" -> "<<c.stamina<<" (the old authority's word at a hand-over)\n";note(o.str().c_str());}
    void Runtime::followVitals(uint64_t key,uint64_t actor,const Vitals& v,uint64_t now){
        namespace eh=mod::enemyhit;
        if(!config.groupEnemyVitals||!sampler||hits->followPin.off())return;
        if(!v.comp){++hitStat.followSkipped;return;}   // a soldier's warrior component, or a copy without a body: read only
        // Our own hit on the copy is not yet the authority's word: the restore in localHit puts back what that says, and this waits.
        if(hitSend.inFlight(key))return;
        if(const auto hold=hits->hitHold.find(key);hold!=hits->hitHold.end()&&now<hold->second.first)return;
        const auto said=hits->hitConds.latest(key,now);if(!said)return;
        const auto f=eh::follow(said->say,v.cond,v.life,v.full,v.stamina,v.fullStamina);if(!f.write)return;
        static const auto poke=mod::mulegoal::nativePoke();
        // Where applyHit and carryPools write: the actor's pools and the damage component's (its update writes them over the actor's).
        poke(actor+mod::spawnreg::ActorLife,&f.life,4);poke(actor+mod::spawnreg::ActorStamina,&f.stamina,4);
        poke(v.comp+mod::mulehit::DamageLifeNow,&f.life,4);poke(v.comp+mod::mulehit::DamageConsciousNow,&f.stamina,4);
        float back[2]{};const bool took=sampler->read(v.comp+mod::mulehit::DamageLifeNow,back,8)&&std::fabs(back[0]-f.life)<=eh::FollowTolerance&&std::fabs(back[1]-f.stamina)<=eh::FollowTolerance;
        hits->followPin.note(took);
        if(hits->followPin.off()){hits->followWhy="its writes did not read back in the damage component three times in a row";
            note(("ENEMYHIT vitals off: "+hits->followWhy+" (group_enemy_vitals; the rest of the enemy sync goes on)\n").c_str());return;}
        if(!took)return;
        auto& seen=hits->hitSeen[key];seen={true,f.life,f.stamina,v.cond};   // not a hit by this game's player
        ++hitStat.followed;
        if(++hits->followLogged<=8||hits->followLogged%200==0){std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"ENEMYHIT followed key "<<mod::bosstrap::hexText(key)<<" from "<<said->from<<" life "<<v.life<<" -> "<<f.life<<" of "<<v.full
            <<" stamina "<<v.stamina<<" -> "<<f.stamina<<" of "<<v.fullStamina<<" ("<<hits->followLogged<<" so far)\n";note(o.str().c_str());}}
    // A hit by this game's player on its copy of a member (detected, or the lab's): the threat is recorded here at once; on
    // the authority's own copy it is told to the others as threat only; on a puppet it is sent to the authority, and the
    // puppet gets back what only the authority decides.
    void Runtime::localHit(uint64_t key,mod::enemyhit::Hit h,bool mine,const Vitals& v,uint64_t actor,uint64_t now,bool restore){
        namespace eh=mod::enemyhit;namespace sr=mod::spawnreg;
        h.kind=0;   // the damage kind is not read (unknown)
        const bool touched=h.life<=0&&h.stamina<=0&&h.condition==mod::enemies::Up;   // a shove, a contact: no threat; its record still makes the authority's copy stagger
        // A zero-amount restrain (rope/bola) carries no life or stamina but must reach the authority, where it fills the tie gauge.
        const bool restrain=!mine&&(h.flags&eh::FlagTied)!=0;
        if(touched&&!restrain&&(mine||!(h.flags&eh::FlagNative)))return;
        if(!touched)trapAuth.threat(key,config.playerId,eh::points(h),now);
        if(mine){eh::Hit t=h;t.flags=uint8_t((t.flags|eh::FlagThreatOnly)&~eh::FlagNative);   // the threat only: no record
            if(hitSend.add(t,now)){++hitStat.threatSaid;
                std::ostringstream o;o<<"ENEMYHIT threat key "<<mod::bosstrap::hexText(key)<<" life "<<h.life<<" stamina "<<h.stamina<<" (the authority's own copy)\n";note(o.str().c_str());}
            return;}
        const auto seq=hitSend.add(h,now);if(!seq)return;
        ++hitStat.said;
        if(!touched){const auto said=hits->hitConds.latest(key,now);hits->hitHold[key]={now+HitHoldMs,said?said->say.rev:uint8_t(0)};}
        {std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"ENEMYHIT said key "<<mod::bosstrap::hexText(key)<<" seq "<<*seq<<" life "<<h.life<<" stamina "<<h.stamina<<" cond "<<eh::conditionName(h.condition)<<"\n";note(o.str().c_str());}
        if(!restore||!actor||!(v.full>0))return;
        float life=v.life+h.life,stamina=v.stamina+h.stamina;   // before the hit: the puppet must not die of it alone, its authority's word counts
        if(const auto said=hits->hitConds.latest(key,now)){life=float(said->say.life)/1000.f*v.full;stamina=float(said->say.stamina)/1000.f*v.fullStamina;}
        life=std::max(life,eh::Epsilon);stamina=std::max(stamina,eh::Epsilon);
        static const auto poke=mod::mulegoal::nativePoke();
        poke(actor+sr::ActorLife,&life,4);poke(actor+sr::ActorStamina,&stamina,4);
        auto& seen=hits->hitSeen[key];seen.life=life;seen.stamina=stamina;}
    void Runtime::runLabHit(const mod::enemyhit::Ask& a,uint64_t now){
        namespace eh=mod::enemyhit;
        const auto t=steer->trapSteerByOwner.find(mod::spawnreg::ownerOfTag(a.tag));
        if(t==steer->trapSteerByOwner.end()){note(("ENEMYHIT refused: no trap with tag "+std::to_string(a.tag)+" here\n").c_str());return;}
        const uint64_t mk=mod::trapsteer::memberKey(t->second.team,t->second.trigger,a.member);
        const auto it=hits->hitActors.find(mk);const auto v=it!=hits->hitActors.end()?readVitals(it->second.actor):std::nullopt;
        if(!v||!trapAuth.find(mk)){note(("ENEMYHIT refused: member "+std::to_string(a.member)+" of tag "+std::to_string(a.tag)+" has no readable copy here\n").c_str());return;}
        eh::Hit h;h.key=mk;h.seq=++hits->labHitSeq;h.life=a.life;h.stamina=a.stamina;h.kind=a.kind;h.condition=a.condition;++hitStat.lab;
        if(a.attack>=0){   // `attack HEX`: the game's own record of that attack, at the member, its impulse from this game's porter toward it
            namespace mh=mod::mulehit;mh::MuleHit m;m.attackId=uint16_t(a.attack);m.life=a.life;m.conscious=a.stamina;m.joint=-1;
            std::array<double,3> at{};double dir[3]{0,1,0};
            if(sampler->read(it->second.actor+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0])){
                for(int i=0;i<3;++i)m.pos[i]=at[i];
                if(const auto anchor=anchorNow();anchor.pose.available){double len=0;for(int i=0;i<3;++i){dir[i]=at[i]-anchor.pose.position[i];len+=dir[i]*dir[i];}
                    len=std::sqrt(len);if(len>1e-6)for(double& c:dir)c/=len;else{dir[0]=0;dir[1]=1;dir[2]=0;}}}
            m.normal[2]=1;for(int i=0;i<3;++i)m.impulse[i]=float(dir[i]*3);
            auto nh=mh::toHit(m,mk);nh.condition=a.condition;nh.kind=a.kind;h=nh;}
        const bool mine=trapAuth.mine(mk,config.playerId);
        if(mine)applyHit(config.playerId,h,it->second.actor,now);   // the blow's damage on its own copy
        localHit(mk,h,mine,*v,it->second.actor,now,false);}   // then the path of a detected hit; the lab's blow changed nothing on a puppet to give back
    // ---- Native hits (mulehit.h) ------------------------------------------------------------------------------------------------
    // Which entity is whose, for the wraps on the game's workers: this game's awake copies (record the threat only) and the puppets
    // (reject, copy the porter's blows, silence their swings). The first time there are members the wraps are installed (the pins
    // are checked first; without them the polling of life and stamina stays).
    void Runtime::muleWatch(const std::set<uint64_t>& mineKeys,const std::set<uint64_t>& puppetKeys){
        namespace mh=mod::mulehit;
        if(!sampler)return;
        if(!hits->muleTried&&(!mineKeys.empty()||!puppetKeys.empty()||hits->muleAsked)){hits->muleTried=true;
            mh::install(*sampler,hits->muleWhy);
            note(mh::installed()?"MULEHIT installed: the damage component's record builder and rejection and the attack modes are wrapped\n"
                :("MULEHIT unavailable ("+hits->muleWhy+"): hits on the copies are found by polling\n").c_str());}
        if(!mh::installed())return;
        std::vector<std::pair<uint64_t,mh::Role>> set;
        for(const auto& [mk,m]:animState->animMine)if(mineKeys.count(mk)&&m.b.entity)set.emplace_back(m.b.entity,mh::Role::Mine);
        for(const auto& [mk,p]:animState->animPuppets)if(puppetKeys.count(mk)&&p.entity)set.emplace_back(p.entity,mh::Role::Puppet);
        if(!mh::watchSet(set))note("MULEHIT the watch table is full: some copies are not watched\n");}
    // What the wraps copied since the last tick, as hits: the local porter's blows on a puppet go to its authority with the record;
    // on this game's awake copy they are threat only. A blow without a source counts when the porter stands within 60 m.
    void Runtime::drainMuleHits(uint64_t now){
        namespace mh=mod::mulehit;namespace eh=mod::enemyhit;
        if(!mh::installed()||!sampler)return;
        std::vector<mh::Captured> got;mh::gate().ring.drain(got);
        if(got.empty())return;
        std::map<uint64_t,uint64_t> keyOf;
        for(const auto& [mk,m]:animState->animMine)if(m.b.entity)keyOf[m.b.entity]=mk;
        for(const auto& [mk,p]:animState->animPuppets)if(p.entity)keyOf[p.entity]=mk;
        const auto anchor=anchorNow();
        for(const auto& c:got){
            const auto it=keyOf.find(c.entity);const auto ha=it!=keyOf.end()?hits->hitActors.find(it->second):hits->hitActors.end();
            if(ha==hits->hitActors.end()){++hitStat.ignored;continue;}
            double metres=-1;
            if(c.who==mh::Who::Unknown&&anchor.pose.available){std::array<double,3> at{};
                if(sampler->read(ha->second.actor+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0]))
                    metres=std::sqrt(std::pow(at[0]-anchor.pose.position[0],2)+std::pow(at[1]-anchor.pose.position[1],2)+std::pow(at[2]-anchor.pose.position[2],2));}
            if(!mh::takes(c.who,metres)){++hitStat.ignored;continue;}
            hits->muleLast.push_back(mh::describe(c)+" member 0x"+mod::bosstrap::hexText(it->second));if(hits->muleLast.size()>5)hits->muleLast.pop_front();
            eh::Hit h=mh::toHit(c.hit,it->second);
            if(!mh::replayable(c.hit.attackId))h.flags=uint8_t(h.flags&~eh::FlagNative);   // vehicle, bola, strand: the amounts and the condition only
            if(!eh::valid(h)){++hitStat.ignored;continue;}
            if(h.flags&eh::FlagNative)++hitStat.nativeSaid;
            localHit(it->second,h,c.role==mh::Role::Mine,Vitals{},ha->second.actor,now,false);}}
    // The authority appends the record to its awake copy's queue; the game's own update then does the damage, the reaction and the
    // down state. False: the path of the pools (the attack is state only, or the copy or the record does not read as expected).
    bool Runtime::nativeReplay(uint64_t from,const mod::enemyhit::Hit& h,uint64_t actor,const Vitals& v,uint64_t now){
        namespace mh=mod::mulehit;
        if(!mh::installed()||!sampler)return false;
        if(hits->muleReplayOff){   // lab: the D2 DamageInfo path is what is being proved; the queue must not take the hit first
            ++hitStat.replayFailed;
            if(hits->replayOffLogged++<5||hits->replayOffLogged%50==0)
                note(("ENEMYHIT replay key "+mod::bosstrap::hexText(h.key)+" seq "+std::to_string(h.seq)+" refused (mulehit replay off, lab): the DamageInfo path instead\n").c_str());
            return false;}
        const auto m=mh::fromHit(h);   // the native part and the life amount beside it (replay validates both)
        if(!mh::replayable(m.attackId))return false;
        const uint64_t entity=mod::actorlayout::actorEntity(*sampler,actor);
        const uint64_t body=from!=config.playerId&&otherBodies?otherBodies->entity(from):0;   // the sender's body here, when this game shows one
        std::vector<float> quats;int joints=0;if(entity&&readJoints(entity,quats))joints=int(quats.size()/4);
        std::string why;
        if(!entity||!mh::replay(sampler->base,actor,entity,body,m,joints,why)){++hitStat.replayFailed;
            note(("ENEMYHIT replay key "+mod::bosstrap::hexText(h.key)+" seq "+std::to_string(h.seq)+" refused ("+(entity?why:std::string("no entity"))+"): the pools instead\n").c_str());return false;}
        ++hitStat.replayed;++hitStat.applied;hits->hitNative[h.key]={now,v.life,v.stamina};
        std::ostringstream o;o<<"ENEMYHIT replayed key "<<mod::bosstrap::hexText(h.key)<<" from "<<from<<" seq "<<h.seq<<" attack 0x"<<std::hex<<m.attackId<<std::dec<<" joint "<<m.joint
            <<" life "<<v.life<<" stamina "<<v.stamina<<(body?" body":" no body")<<"\n";note(o.str().c_str());
        return true;}
    // The copy's condition is said after the game's update has run on a replayed record: 100 ms, or a change of its pools or state.
    bool Runtime::nativeSettled(uint64_t key,const Vitals& v,uint64_t now){
        const auto it=hits->hitNative.find(key);if(it==hits->hitNative.end())return true;
        if(now-it->second.at>=400||v.life!=it->second.life||v.stamina!=it->second.stamina||v.cond!=mod::enemies::Up){
            std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"ENEMYHIT settled key "<<mod::bosstrap::hexText(key)<<" after "<<(now-it->second.at)<<" ms life "<<it->second.life<<" -> "<<v.life<<" of "<<v.full
                <<" stamina "<<it->second.stamina<<" -> "<<v.stamina<<" of "<<v.fullStamina<<" cond "<<mod::enemyhit::conditionName(v.cond)<<"\n";note(o.str().c_str());
            // The applied hit's result is the new detection baseline: without the capture wraps, eh::detect must not report the game's
            // own application of our DamageInfo as a fresh local threat on the next tick (B6).
            auto& seen=hits->hitSeen[key];seen.primed=true;seen.life=v.life;seen.stamina=v.stamina;seen.condition=v.cond;
            hits->hitNative.erase(it);return true;}
        return false;}
    void Runtime::runMuleStats(){
        hits->muleAsked=true;if(!hits->muleTried)muleWatch({},{});   // the lab asks: installed now
        namespace mh=mod::mulehit;const auto& g=mh::gate();std::ostringstream o;
        o<<"MULEHIT installed "<<(mh::installed()?"yes":"no")<<(mh::installed()||hits->muleWhy.empty()?"":" why: "+hits->muleWhy)<<" watched "<<g.watch.used()
         <<" builds "<<g.stats.builds<<" captured "<<g.stats.captured<<" rejected "<<g.stats.rejected<<" passed "<<g.stats.passed<<" foreign "<<g.stats.foreign
         <<" duplicates "<<g.stats.duplicates<<" mine "<<g.stats.mine<<" swings_cut "<<g.stats.swings<<" replayed "<<g.stats.replayed<<" replay_failed "<<hitStat.replayFailed
         <<" said_native "<<hitStat.nativeSaid<<" ignored "<<hitStat.ignored<<" ring_pushed "<<g.ring.pushed()<<" ring_dropped "<<g.ring.dropped()
         <<" echoes "<<g.stats.echoes<<" "<<hits->hitApply.summary()<<"\n";
        note(o.str().c_str());
        for(const auto& l:hits->muleLast)note(("MULEHIT last "+l+"\n").c_str());}
    void Runtime::runMuleReplay(const std::string& text){
        const bool off=text.rfind("mulehit replay off ",0)==0,on=text.rfind("mulehit replay on ",0)==0;
        if(!off&&!on)return;
        hits->muleReplayOff=off;hits->replayOffLogged=0;
        note(off?"MULEHIT replay off (lab): a native hit on this game's awake copy takes the D2 DamageInfo path, not the record queue\n"
                 :"MULEHIT replay on (lab): the native record queue applies them as before\n");}
    // Who owns what, looked at before any hit of the tick is judged (the ACT payloads are read first): a member that became this game's
    // settles (Receiver::observe) before a retransmitted hit of it reaches the receiver, its condition is no longer heard; one that left says nothing more.
    void Runtime::hitOwnership(uint64_t now){
        const uint64_t self=config.playerId;
        for(const auto& [mk,m]:hits->hitActors){const bool mine=trapAuth.mine(mk,self);const auto it=hits->hitWasMine.find(mk);
            hits->hitRecv.observe(mk,mine,now);
            if(it!=hits->hitWasMine.end()&&!it->second&&mine){carryPools(mk,m.actor,now);hits->hitConds.forget(mk);}
            if(it!=hits->hitWasMine.end()&&it->second&&!mine){hits->hitSpeak.forget(mk);hits->hitApply.forget(mk);}
            hits->hitWasMine[mk]=mine;}}
    void Runtime::tickEnemyHits(uint64_t now,std::vector<mod::enemyhit::Hit>& out){
        namespace eh=mod::enemyhit;const uint64_t self=config.playerId;
        drainMuleHits(now);
        // A hand-over: a member that became this game's waits for the old authority's acks (Receiver::gained), its condition
        // is no longer heard; one that left says nothing more.
        hitOwnership(now);
        for(auto it=hits->hitWasMine.begin();it!=hits->hitWasMine.end();){
            if(hits->hitActors.count(it->first)){++it;continue;}
            const uint64_t k=it->first;hits->hitSpeak.forget(k);hits->hitConds.forget(k);hits->hitSeen.erase(k);hits->hitDownAt.erase(k);hits->hitUpWarned.erase(k);hits->hitNative.erase(k);hits->hitApply.forget(k);it=hits->hitWasMine.erase(it);}
        // The hits this game has to send; those on a member that is its own now are fed to its own receiver as if from itself.
        for(const auto& h:hitSend.pending(now)){
            if(!(h.flags&eh::FlagThreatOnly)&&trapAuth.mine(h.key,self)){
                for(auto& a:hits->hitRecv.take(self,{h},[this](uint64_t k){return trapAuth.mine(k,config.playerId);},now))hits->hitQueue.push_back(a);}
            else out.push_back(h);}
        for(const auto& a:hits->hitRecv.acks(now))if(a.toPlayer==self&&hitSend.ack(self,a.key,a.seq,[](uint64_t,uint64_t){return true;}))++hitStat.acked;   // this game's own receiver acking its own member's hit
        // The hits heard for members that are this game's.
        auto queued=std::move(hits->hitQueue);hits->hitQueue.clear();
        for(const auto& a:queued){
            if(hits->hitRecv.acknowledged(a.from,a.hit.key,a.hit.seq)){++hitStat.dropped;   // another game applied it (its ack came after this one was queued)
                note(("ENEMYHIT dropped key "+mod::bosstrap::hexText(a.hit.key)+" from "+std::to_string(a.from)+" seq "+std::to_string(a.hit.seq)+": acked by another game meanwhile\n").c_str());continue;}
            if(mod::trapsteer::isBtKey(a.hit.key)){wbtApplyHit(a);continue;}   // a world gazer: its life lowered, the game's destroy at 0
            const auto it=hits->hitActors.find(a.hit.key);
            if(it==hits->hitActors.end()||!trapAuth.mine(a.hit.key,self)){++hitStat.dropped;
                note(("ENEMYHIT dropped key "+mod::bosstrap::hexText(a.hit.key)+" from "+std::to_string(a.from)+" seq "+std::to_string(a.hit.seq)+": no copy of it here\n").c_str());continue;}
            applyHit(a.from,a.hit,it->second.actor,now);}
        auto lab=std::move(hits->labHitQueue);hits->labHitQueue.clear();
        for(const auto& a:lab)runLabHit(a,now);
        if(hits->hitApply.activeHolds()&&sampler){
            const mod::enemyhitapply::Settings hs{config.groupEnemyNativeDamage,config.groupEnemyRestrain};
            hits->hitApply.tickHolds(now,hs,[&](uint64_t key)->std::optional<mod::enemyhitapply::Target>{
                const auto it=hits->hitActors.find(key);
                if(it==hits->hitActors.end())return std::nullopt;
                const auto v=readVitals(it->second.actor);
                if(!v)return std::nullopt;
                return mod::enemyhitapply::readTarget(*sampler,key,it->second.actor,trapAuth.mine(key,self),true,v->cond,0);
            });
        }
        // Each copy: a hit by this game's player (detected), the authority's condition said, a puppet's followed.
        for(const auto& [mk,m]:hits->hitActors){
            const auto v=readVitals(m.actor);if(!v)continue;
            const bool mine=trapAuth.mine(mk,self);
            auto& seen=hits->hitSeen[mk];
            // The fallback: no wraps. A hit the DamageInfo path just injected is still settling; do not detect the game's application of it.
            if(!mod::mulehit::installed()&&!hits->hitNative.count(mk))if(const auto h=eh::detect(seen,mk,v->life,v->stamina,v->cond))localHit(mk,*h,mine,*v,m.actor,now,true);
            if(mine){if(!nativeSettled(mk,*v,now))continue;hits->hitSpeak.set(mk,v->cond,eh::permille(v->life,v->full),eh::permille(v->stamina,v->fullStamina));continue;}
            const auto act=hits->hitConds.decide(mk,v->cond,now,hitSend.inFlight(mk));
            if(act.kind==eh::Action::Down){
                const auto d=hits->hitDownAt.find(mk);   // the defeat is queued in the game: not asked again for a while
                if(v->cond==mod::enemies::Up&&(d==hits->hitDownAt.end()||now-d->second>=1500)){hits->hitDownAt[mk]=now;defeatCopy(mk,m.actor,act.down,now);hits->hitSeen[mk].condition=act.down;++hitStat.downs;}}
            else if(act.kind==eh::Action::Up){
                const auto d=hits->hitDownAt.find(mk);   // asked again after a while, as the defeat is
                if(d!=hits->hitDownAt.end()&&now-d->second<1500){}
                else if(recoverCopy(m.actor)){hits->hitDownAt[mk]=now;++hitStat.ups;hits->hitSeen[mk].condition=mod::enemies::Up;
                    note(("ENEMYHIT condition key "+mod::bosstrap::hexText(mk)+" up: the game's recovery\n").c_str());}
                else if(hits->hitUpWarned.insert(mk).second){++hitStat.upsUnsupported;
                    note(("ENEMYHIT condition key "+mod::bosstrap::hexText(mk)+" up: its authority says it stands, the game's recovery is unavailable here (ups_unsupported "+std::to_string(hitStat.upsUnsupported)+")\n").c_str());}}
            else hits->hitUpWarned.erase(mk);
            followVitals(mk,m.actor,*v,now);}
    }
    // ---- The final pose (enemypose.h): the authority's joints over a puppet's own -------------------------------------
    namespace {
    mod::enemypose::Board& poseBoard(){static mod::enemypose::Board b;return b;}
    mod::enemypose::Board& skeletonBoard(){static mod::enemypose::Board b;return b;}   // other players' bodies (skeleton.h)
    void poseApply(uint64_t entity,void* joints,uint32_t room){   // the game's animation workers (posehook.h)
        mod::btprobe::applyPose(entity,joints,room);   // the lab's probe (btprobe.h): a table lookup that finds nothing unless a lab command watches this entity
        thread_local mod::enemypose::Snapshot s;thread_local uint32_t have=0;   // one copy per worker, taken again only when the board's slot was published anew
        if(s.entity!=entity)have=0;
        if(poseBoard().lookup(entity,s,&have)==mod::enemypose::Board::Find::Yes){if(s.joints<=room)mod::enemypose::applyTo(static_cast<uint8_t*>(joints),s.joints,s);return;}
        thread_local mod::enemypose::Snapshot b;thread_local uint32_t haveB=0;   // a player's body
        if(b.entity!=entity)haveB=0;
        if(skeletonBoard().lookup(entity,b,&haveB)!=mod::enemypose::Board::Find::Yes||b.joints>room)return;
        mod::enemypose::applyTo(static_cast<uint8_t*>(joints),b.joints,b);}
    }
    const Runtime::PoseShape* Runtime::poseShape(uint64_t e){
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        uint64_t m=0,sk=0,joints=0;int32_t k=0,n=0;
        if(!e||!q(e+mod::game::Entity::Model,m)||!m||!sampler->read(m+mod::game::SkinnedModel::PoseIndex,&k,4)||k<0||k>1||!q(m+mod::game::SkinnedModel::skeletonOf(k),sk)||!sk)return nullptr;
        if(auto it=animState->poseShapes.find(sk);it!=animState->poseShapes.end())return it->second.joints?&it->second:nullptr;
        auto& shape=animState->poseShapes[sk];
        if(!sampler->read(sk+mod::game::Skeleton::JointCount,&n,4)||n<2||n>int32_t(mod::enemypose::JointsMax)||!q(sk+mod::game::Skeleton::Joints,joints)||!joints)return nullptr;
        std::vector<std::string> names(static_cast<size_t>(n));shape.importance.assign(size_t(n),0);shape.importance[0]=2;   // the root is each game's own
        for(int32_t j=0;j<n;++j){uint64_t at=0;char t[64]{};if(q(joints+0x10ull*uint64_t(j),at)&&sampler->read(at,t,sizeof t-1))names[size_t(j)]=t;
            const auto& x=names[size_t(j)];
            if(x.rfind("MTP_",0)==0)shape.importance[size_t(j)]=2;           // a mount point: no mesh
            else if(x.find("_H_")!=std::string::npos)shape.importance[size_t(j)]=1;   // a finger: when there is room
            if(x.find("Hips")!=std::string::npos&&!shape.hips&&j<256)shape.hips=uint8_t(j);}
        if(!shape.hips)shape.hips=1;
        shape.layout=mod::enemyanim::layoutHash(names);shape.joints=uint16_t(n);
        // Beyond one entry (the story catcher's 342 joints) the skeleton goes as parts, each its own member of the stream.
        for(unsigned i=0;i<shape.parts();++i){const size_t from=size_t(i)*mod::enemypose::EntryJointsMax,to=std::min(size_t(n),from+mod::enemypose::EntryJointsMax);
            animState->poseEnc.setImportance(mod::enemypose::partLayout(shape.layout,i),std::vector<uint8_t>(shape.importance.begin()+std::ptrdiff_t(from),shape.importance.begin()+std::ptrdiff_t(to)));}
        return &shape;}
    void Runtime::posePartsOf(uint64_t key,const PoseShape& shape){for(unsigned i=1;i<shape.parts();++i)animState->posePartBase[mod::enemypose::partKey(key,i)]=key;}
    uint64_t Runtime::poseBaseOf(uint64_t key) const{const auto b=animState->posePartBase.find(key);return b==animState->posePartBase.end()?key:b->second;}
    void Runtime::poseHear(uint64_t from,const std::vector<uint8_t>& bytes,uint64_t now){
        auto v=mod::enemypose::decodeEntries(bytes.data(),bytes.size());
        if(!v){++animState->poseRefused;return;}
        std::vector<mod::enemypose::Entry> mine;
        for(auto& e:*v){const uint64_t base=poseBaseOf(e.key);const auto c=catcherPoseFrom(base,from);   // a part is its member's
            if(c?!*c:trapAuth.of(base)!=from){++animState->poseRefused;continue;}animState->poseHeardLayout[e.key]=e.layout;mine.push_back(std::move(e));}
        animState->poseHeardN+=mine.size();if(!mine.empty())animState->posePlay.hear(from,mine,now);}
    // Member -> entity of the copies the pose stream concerns: this game's awake ones (said) or its puppets (written), the MULEs' and
    // the world gazers'.
    std::map<uint64_t,uint64_t> Runtime::poseEntities(bool mine) const{
        std::map<uint64_t,uint64_t> v;
        if(mine){for(const auto& [k,m]:animState->animMine)if(m.b.entity)v[k]=m.b.entity;v.insert(wbt->wbtMineEntity.begin(),wbt->wbtMineEntity.end());}
        else{for(const auto& [k,p]:animState->animPuppets)if(p.entity)v[k]=p.entity;v.insert(wbt->wbtPuppetEntity.begin(),wbt->wbtPuppetEntity.end());}
        // The shared catchers' (one catcher entity): the owner's said, a visitor's asleep copies shown.
        for(const auto* c:{&catcherPosesFights,&catcherPosesStory}){const auto& m=mine?c->mine:c->puppets;v.insert(m.begin(),m.end());}
        return v;}
    std::optional<bool> Runtime::catcherPoseFrom(uint64_t key,uint64_t from) const{
        for(const auto* c:{&catcherPosesFights,&catcherPosesStory}){const auto a=c->authority.find(key);if(a!=c->authority.end())return a->second==from;}
        return std::nullopt;}
    void Runtime::poseSay(mod::enemyact::Payload& pl,uint64_t now){
        if(!animState->poseOn)return;
        const auto mines=poseEntities(true);if(mines.empty())return;
        std::vector<float> rec;
        for(const auto& [mk,entity]:mines){const auto* shape=poseShape(entity);if(!shape)continue;
            uint64_t md=0,b=0;int32_t k=0;
            if(!sampler->read(entity+mod::game::Entity::Model,&md,8)||!sampler->read(md+mod::game::SkinnedModel::PoseIndex,&k,4)||k<0||k>1||!sampler->read(md+mod::game::SkinnedModel::jointsOf(k),&b,8)||!b)continue;
            rec.resize(size_t(shape->joints)*12);if(!sampler->read(b,rec.data(),rec.size()*4))continue;
            std::vector<mod::enemypose::Quat> whole(shape->joints);mod::enemypose::Vec3f hips{};
            for(size_t j=0;j<whole.size();++j)std::memcpy(whole[j].data(),&rec[12*j],16);
            std::memcpy(hips.data(),&rec[12*size_t(shape->hips)+4],12);
            posePartsOf(mk,*shape);
            for(unsigned part=0;part<shape->parts();++part)if(auto p=mod::enemypose::partOf(mk,shape->layout,whole,hips,shape->hips,uint32_t(now),part)){
                animState->poseEnc.offer(*p,now);animState->poseEncKeys.insert(p->key);}}
        size_t n=0;pl.poses=animState->poseEnc.build(mod::enemyact::poseRoom(pl),now,&n);
        if(!pl.poses.empty()){++animState->poseSaid;animState->poseEntriesSaid+=n;}}
    bool Runtime::restoreHooks(std::string& why){
        bool ok=true;auto fail=[&](const std::string& w){ok=false;if(why.empty())why=w;};
        poseDrop();   // each wrapped entity proven first; one that is not the wrapped one is forgotten, not touched
        selfViewDrop("the mod's hooks are put back");   // Sam shown, the self body out of the hook before it goes
        skeletonDrop();
        for(int i=0;i<200&&(!animState->poseLeft.empty()||skeletonLeft());++i){poseRetry(mod::nowMs());skeletonRetry(mod::nowMs());if(!animState->poseLeft.empty()||skeletonLeft())std::this_thread::sleep_for(std::chrono::milliseconds(1));}   // a worker holds an entity's lock for the length of a dispatch
        if(!animState->poseLeft.empty()||skeletonLeft())fail("an entity's pose handlers are still wrapped (a worker holds its lock)");
        if(auto* h=mod::animpose::hook()){for(int i=0;i<50&&h->busy();++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));if(h->busy())fail("a worker is still inside the animate hook");}
        mod::animpose::uninstall();
        mod::posehook::callback(nullptr);
        mod::animmsg::watch({});
        // Every code patch and slot still in place (the MULE hit and animation message wraps, the knowledge pause, and
        // whatever a feature did not put back itself) goes back, newest first; one someone else wrote over stays.
        for(const auto& c:mod::codepatch::restoreAll().conflicts)fail("code patch left in place: "+c);
        if(!mod::wrapguard::drained(200))fail("a wrapped call is still running in this module");
        return ok;}
    bool Runtime::poseProven(const mod::posehook::Attachment& a){
        if(!sampler||!a.actor||!a.entity)return false;
        uint64_t vt=0;if(!sampler->read(a.entity,&vt,8))vt=0;
        return mod::posehook::alive(a,mod::actorlayout::actorEntity(*sampler,a.actor),vt);}
    uint64_t Runtime::poseActorOf(uint64_t key){
        if(const auto p=animState->animPuppets.find(key);p!=animState->animPuppets.end())return p->second.actor;
        if(const auto m=animState->animMine.find(key);m!=animState->animMine.end())return m->second.b.actor;
        if(const auto w=wbt->wbtInfo.find(key);w!=wbt->wbtInfo.end())return w->second.actor;
        for(const auto* c:{&catcherPosesFights,&catcherPosesStory})if(const auto a=c->actors.find(key);a!=c->actors.end())return a->second;
        return 0;}
    void Runtime::poseLetGo(const mod::posehook::Attachment& a,uint64_t now){
        poseBoard().clear(a.entity);
        if(!sampler)return;
        if(!mod::posehook::detach(sampler->base,a.entity,poseProven(a),uint32_t(now)))animState->poseLeft.push_back(a);}   // its lock was held: tried again
    void Runtime::poseRetry(uint64_t now){
        if(!sampler)return;
        if(!animState->poseLeft.empty())mod::posehook::retry(animState->poseLeft,[this](const mod::posehook::Attachment& a){return poseProven(a);},
            [this,now](const mod::posehook::Attachment& a,bool al){return mod::posehook::detach(sampler->base,a.entity,al,uint32_t(now));});
        mod::posehook::tick(uint32_t(now));}   // slots whose handlers are back for long enough are freed
    void Runtime::poseDrop(){
        const uint64_t now=mod::nowMs();
        for(const auto& [mk,a]:animState->poseAttached)poseLetGo(a,now);
        animState->poseAttached.clear();animState->posePlay.clear();animState->poseShapes.clear();animState->poseHeardLayout.clear();animState->poseEnc=mod::enemypose::Encoder();poseRetry(now);}
    // What the pose maps hold is the current members' only: a member that is gone (killed, released, another world) leaves no
    // encoder state to spend the payload on, no heard pose and no layout.
    void Runtime::poseForget(const std::map<uint64_t,uint64_t>& mines,const std::map<uint64_t,uint64_t>& puppets){
        auto current=[&](uint64_t k){const uint64_t b=poseBaseOf(k);return puppets.count(b)||mines.count(b);};   // a part lives with its member
        for(auto it=animState->poseHeardLayout.begin();it!=animState->poseHeardLayout.end();){if(current(it->first))++it;else{animState->posePlay.forget(it->first);it=animState->poseHeardLayout.erase(it);}}
        std::vector<uint64_t> stale;
        for(const auto& k:animState->poseEncKeys)if(!mines.count(poseBaseOf(k)))stale.push_back(k);
        for(uint64_t k:stale){animState->poseEnc.forget(k);animState->poseEncKeys.erase(k);}
        for(auto it=animState->posePartBase.begin();it!=animState->posePartBase.end();)if(puppets.count(it->second)||mines.count(it->second))++it;else it=animState->posePartBase.erase(it);}
    void Runtime::poseTick(uint64_t now){
        const auto puppets=poseEntities(false),mines=poseEntities(true);
        for(auto it=animState->poseAttached.begin();it!=animState->poseAttached.end();){auto p=puppets.find(it->first);
            if(animState->poseOn&&p!=puppets.end()&&p->second==it->second.entity){++it;continue;}
            poseLetGo(it->second,now);it=animState->poseAttached.erase(it);}
        poseRetry(now);
        for(const auto& [mk,e]:mines)animState->posePlay.forget(mk);   // this game's again: what was heard is over
        poseForget(mines,puppets);
        if(!animState->poseOn)return;
        if(!animState->poseTold)mod::posehook::callback(&poseApply);
        for(const auto& [mk,entity]:puppets){if(!entity)continue;
            // An entity whose actor is not known could not be proven when its handlers are given back: it would be taken for
            // gone, its originals forgotten while the engine still calls the wraps (posehook::detach), and its pose would stop.
            const uint64_t actor=poseActorOf(mk);
            if(!mod::posehook::provable(entity,actor,actor?mod::actorlayout::actorEntity(*sampler,actor):0)){const std::string why="its actor does not prove the entity";
                if(why!=animState->poseWhy){animState->poseWhy=why;note(("ENEMYPOSE stream: a puppet's pose is left to its records: "+why+"\n").c_str());}continue;}
            if(const auto* shape=poseShape(entity))posePartsOf(mk,*shape);   // its parts' entries are taken as its own
            std::string why;const size_t n=mod::posehook::attach(sampler->base,entity,why);   // each tick: handlers come and go
            if(n){if(!animState->poseTold){animState->poseTold=true;note(("ENEMYPOSE stream: "+std::to_string(n)+" pose handler(s) of a puppet wrapped\n").c_str());}
                auto& at=animState->poseAttached[mk];
                if(at.entity!=entity){at=mod::posehook::Attachment{};at.entity=entity;at.actor=actor;uint64_t vt=0;if(sampler->read(entity,&vt,8))at.vtable=vt;}}
            else if(why!=animState->poseWhy&&why!="Windows only"){animState->poseWhy=why;note(("ENEMYPOSE stream: a puppet's pose is left to its records: "+why+"\n").c_str());}}}
    void Runtime::poseFrame(uint64_t now){
        if(animState->poseAttached.empty())return;
        // Written through entities the tick bound: nothing while neither the tick nor the gazers' look has seen them lately.
        if(!mod::enemyanim::fresh(now,animState->animTickedAt)&&!mod::enemyanim::fresh(now,wbt->wbtTickedAt)){for(const auto& [mk,at]:animState->poseAttached)poseBoard().clear(at.entity);return;}
        std::vector<mod::enemypose::Quat> q;mod::enemypose::Vec3f hips{};float weight=0;std::vector<bool> known;uint8_t hipsJoint=0;
        // The board holds BoardSlots poses: the nearest puppets first, the ones beyond its room are taken off it before the rest publish.
        std::vector<std::pair<double,uint64_t>> order;
        {const auto anchor=anchorNow();
         for(const auto& [mk,at]:animState->poseAttached){double d=1e18;
            if(anchor.pose.available)if(const auto h=animState->animHeard.find(mk);h!=animState->animHeard.end())
                d=std::sqrt(std::pow(h->second.s.at[0]-anchor.pose.position[0],2)+std::pow(h->second.s.at[1]-anchor.pose.position[1],2)+std::pow(h->second.s.at[2]-anchor.pose.position[2],2));
            order.emplace_back(std::isfinite(d)?d:1e18,mk);}
         std::sort(order.begin(),order.end());
         for(size_t i=mod::enemypose::BoardSlots;i<order.size();++i)poseBoard().clear(animState->poseAttached[order[i].second].entity);
         if(order.size()>mod::enemypose::BoardSlots)order.resize(mod::enemypose::BoardSlots);}
        for(const auto& [dist,mk]:order){const uint64_t e=animState->poseAttached[mk].entity;(void)dist;
            // Each part of the skeleton as heard (one for most): part 0 carries the hips and must be there; a later part not
            // heard yet leaves its joints to the local animation. The weight is the least of the parts' (they fade in together).
            const auto* shape=poseShape(e);
            static mod::enemypose::Snapshot s;bool ok=shape!=nullptr;float w=1;
            if(ok){s=mod::enemypose::Snapshot{};s.entity=e;s.joints=shape->joints;}
            for(unsigned part=0;ok&&part<shape->parts();++part){const uint64_t key=mod::enemypose::partKey(mk,part);
                const size_t size=std::min<size_t>(shape->joints-size_t(part)*mod::enemypose::EntryJointsMax,mod::enemypose::EntryJointsMax);
                const auto l=animState->poseHeardLayout.find(key);
                const bool layoutOk=l!=animState->poseHeardLayout.end()&&l->second==mod::enemypose::partLayout(shape->layout,part);
                if(l!=animState->poseHeardLayout.end()&&!layoutOk)++animState->poseMismatch;
                const bool got=layoutOk&&animState->posePlay.sample(key,now,q,hips,weight,&known,&hipsJoint)&&q.size()==size&&weight>0&&mod::enemypose::mergePart(s,part,q,known);
                if(!got){if(part==0)ok=false;continue;}
                w=std::min(w,weight);if(part==0){s.hips=hips;s.hipsJoint=hipsJoint;}}
            if(!ok){poseBoard().clear(e);continue;}
            s.weight=w;
            if(poseBoard().publish(e,s))++animState->poseShownN;}}
    // ---- Other players' skeletons (skeleton.h) ---------------------------------------------------------------------------------
    namespace {
    // The joint records of an entity's model's current pose (12 floats a joint), as poseSay reads them.
    bool skeletonRecords(mod::discovery::Sampler& m,uint64_t entity,uint16_t joints,std::vector<float>& rec){
        uint64_t md=0,b=0;int32_t k=0;
        if(!entity||!m.read(entity+mod::game::Entity::Model,&md,8)||!md||!m.read(md+mod::game::SkinnedModel::PoseIndex,&k,4)||k<0||k>1||!m.read(md+mod::game::SkinnedModel::jointsOf(k),&b,8)||!b)return false;
        rec.resize(size_t(joints)*12);return m.read(b,rec.data(),rec.size()*4);}
    // The lab's line of a pose (kit skeleton comparison, the ENEMYPOSE format under another name).
    std::string skeletonLine(uint64_t key,const char* role,uint64_t now,const std::vector<float>& rec,uint16_t joints){
        std::ostringstream o;o<<"SKELPOSE key 0x"<<std::hex<<key<<std::dec<<" "<<role<<" t "<<now<<" joints "<<joints<<" q";o.precision(5);
        for(size_t j=0;j<joints;++j)o<<" "<<rec[12*j]<<" "<<rec[12*j+1]<<" "<<rec[12*j+2]<<" "<<rec[12*j+3];
        o<<"\n";return o.str();}
    }
    void Runtime::skeletonSay(uint64_t porter,ds::Animation& mine,uint64_t now){
        auto& st=*animState;
        if(!config.partnerSkeleton||!sampler||!porter)return;
        const auto* shape=poseShape(porter);
        if(!shape){int32_t n=0;uint64_t m=0,sk=0;int32_t k=0;
            std::string why="its skeleton does not read";
            if(sampler->read(porter+mod::game::Entity::Model,&m,8)&&m&&sampler->read(m+mod::game::SkinnedModel::PoseIndex,&k,4)&&k>=0&&k<=1&&sampler->read(m+mod::game::SkinnedModel::skeletonOf(k),&sk,8)&&sk&&sampler->read(sk+mod::game::Skeleton::JointCount,&n,4))
                why="its skeleton has "+std::to_string(n)+" joints (at most "+std::to_string(mod::enemypose::JointsMax)+")";
            if(why!=st.skelPorterWhy){st.skelPorterWhy=why;note(("SKELETON this porter's pose is not sent: "+why+"\n").c_str());}
            ++st.skelUnreadable;return;}
        std::vector<float> rec;
        if(!skeletonRecords(*sampler,porter,shape->joints,rec)){++st.skelUnreadable;return;}
        if(shape->layout!=st.skelPorterLayout){st.skelPorterLayout=shape->layout;st.skelPorterWhy.clear();
            unsigned never=0,room=0;for(auto v:shape->importance){never+=v==mod::skeleton::Never;room+=v==mod::skeleton::Room;}
            std::ostringstream o;o<<"SKELETON this porter's pose goes out: "<<shape->joints<<" joints (layout 0x"<<std::hex<<shape->layout<<std::dec<<", hips joint "<<unsigned(shape->hips)
             <<"), "<<never<<" never sent (root and mount points), "<<room<<" fingers when there is room\n";note(o.str().c_str());}
        const size_t base=ds::encodeAnimationPayload(mine).size()+2;
        const size_t budget=base<ds::broadcast::AnimationMax?std::min(ds::broadcast::AnimationMax-base,ds::AnimationPoseMax):0;
        auto p=mod::skeleton::fromRecords(rec.data(),shape->joints,shape->layout,shape->hips,shape->importance,budget);
        if(!p){++st.skelNoRoom;mine.pose.clear();return;}
        try{mine.pose=mod::skeleton::encode(*p);++st.skelSaid;}catch(const std::exception&){mine.pose.clear();++st.skelUnreadable;}
        if(config.skeletonLog&&crowdSelf&&now>=st.skelLogAt+200){st.skelLogAt=now;
            if(st.skelDescribed.insert(porter).second)enemyDescribe(crowdSelf,porter,"mine");
            note(skeletonLine(crowdSelf,"mine",now,rec,shape->joints).c_str());}}
    bool Runtime::skeletonLeft() const {return !animState->skelLeft.empty();}
    void Runtime::skeletonRetry(uint64_t now){
        auto& st=*animState;
        for(auto it=st.skelLeft.begin();it!=st.skelLeft.end();){
            const auto& a=it->second;uint64_t vt=0;
            const bool alive=sampler&&otherBodies&&otherBodies->entity(it->first)==a.entity&&sampler->read(a.entity,&vt,8)&&vt==a.vtable;
            if(!sampler||mod::posehook::detach(sampler->base,a.entity,alive,uint32_t(now)))it=st.skelLeft.erase(it);else ++it;}
        mod::posehook::tick(uint32_t(now));}
    void Runtime::skeletonDrop(){
        characterPoseDrop();
        auto& st=*animState;const uint64_t now=mod::nowMs();
        for(auto& [id,b]:st.skelBodies){
            if(b.at.entity){skeletonBoard().clear(b.at.entity);st.skelLeft.push_back({id,b.at});}
            if(b.animModel){if(b.animEntity)skeletonBoard().clear(b.animEntity);skeletonAnimDrop(b.animModel);}}
        st.skelBodies.clear();skeletonRetry(now);}
    void Runtime::skeletonAnimDrop(uint64_t model){
        auto* h=mod::animpose::hook();if(!model||!h)return;
        if(!h->remove(model))animState->animLeft.insert(model);}   // a detour is inside: its entity must not go yet (asked again each tick)
    // The animate hook (animpose.h), once, at start-up: the detour is never put in mid-game. Its first caller installs it: the other
    // players' bodies (skeletonShow) or the self view (tickSelfView), whichever runs first. True while it is up.
    bool Runtime::animHookUp(){
        auto& st=*animState;
        if(config.partnerSkeleton&&sampler&&!st.animTried&&config.skeletonBackend!="handlers"){
            st.animTried=true;
            mod::animpose::configure(config.animposeSlots,&skeletonBoard());
            const auto why=mod::animpose::install(*sampler);
            if(why.empty()){st.animUp=true;note(("SKELETON animate hook installed (table of "+std::to_string(config.animposeSlots)+" bodies, forced update after "+std::to_string(config.characterForceMs)+" ms)\n").c_str());}
            else if(why!="Windows only")note(("SKELETON animate hook not installed: "+why+"; bodies without pose handlers keep their controls\n").c_str());}
        return st.animUp&&config.skeletonBackend!="handlers";}
    mod::enemypose::Board& Runtime::characterPoseBoard(){return skeletonBoard();}
    void Runtime::skeletonShow(uint64_t now){
        auto& st=*animState;
        animHookUp();
        if(!config.partnerSkeleton||!sampler||!otherBodies){if(!st.skelBodies.empty())skeletonDrop();else if(!st.skelLeft.empty())skeletonRetry(now);return;}
        // Lab: `puppet.skeleton off|on` (this run's stamp): the bodies fade back to their controls alone, or show the poses again.
        if(!modFolder.empty()&&now>=st.skelCommandAt+250){st.skelCommandAt=now;const auto command=modFolder/"puppet.skeleton";
            if(commandWaiting(command)){const auto words=takeCommand(command,"skeleton");
                if(words.find(mod::runStamp())==std::string::npos)note("SKELETON ignored command for another process\n");
                else if(words.rfind("off",0)==0){st.skelLabOff=true;note("SKELETON lab: bodies show their controls alone\n");}
                else if(words.rfind("on",0)==0){st.skelLabOff=false;note("SKELETON lab: bodies show their players' poses\n");}
                else note(("SKELETON lab: unknown command "+words+"\n").c_str());}}
        std::map<uint64_t,const mod::others::Shown*> by;for(const auto& s:othersShown)by[s.id]=&s;
        std::set<uint64_t> wanted;
        for(const auto& w:othersState->othersPlan.wants){
            const uint64_t e=otherBodies->entity(w.key);if(!e)continue;
            auto& b=st.skelBodies[w.key];
            if((b.at.entity&&b.at.entity!=e)||(b.animModel&&b.animEntity!=e)){   // another body for this player
                if(b.at.entity){skeletonBoard().clear(b.at.entity);st.skelLeft.push_back({w.key,b.at});}
                if(b.animModel){skeletonBoard().clear(b.animEntity);skeletonAnimDrop(b.animModel);}
                b=Runtime::EnemyAnimState::SkelBody{};}
            wanted.insert(w.key);
            if(w.freeze)continue;   // Photo Mode: the body keeps the pose it shows
            if(!w.goal){skeletonBoard().clear(e);b.fade.reset();b.last.reset();continue;}   // hidden
            mod::posehook::callback(&poseApply);
            std::string why;const size_t n=config.skeletonBackend=="animate"?0:mod::posehook::attach(sampler->base,e,why);   // each tick: handlers come and go
            // No pose handlers (the resident double, a cutscene actor): the animate hook poses it when it is installed (animpose.h).
            bool viaAnimate=false;
            if(!n&&st.animUp&&config.skeletonBackend!="handlers")viaAnimate=skeletonAnimRegister(w.key,e,b.animModel,b.animEntity,b.animTryAt,now);
            if(!n&&!viaAnimate){if(why!=st.skelWhy&&why!="Windows only"){st.skelWhy=why;note(("SKELETON a body's pose is left to its controls: "+why+"\n").c_str());}
                skeletonBoard().clear(e);continue;}
            if(n&&!b.at.entity){b.at.entity=e;uint64_t vt=0;if(sampler->read(e,&vt,8))b.at.vtable=vt;}
            bool have=false;
            const auto s=by.find(w.key);
            if(!st.skelLabOff&&s!=by.end()&&s->second->animation&&!s->second->animation->animation.pose.empty()){
                const auto& shown=*s->second->animation;
                auto a=mod::skeleton::decode(shown.animation.pose.data(),shown.animation.pose.size());
                if(!a)++st.skelRefused;
                else{
                    const auto* shape=poseShape(e);
                    if(shape&&shape->layout==a->layout&&shape->joints==a->joints){
                        std::optional<mod::skeleton::Pose> next;
                        if(shown.between&&!shown.next.pose.empty())next=mod::skeleton::decode(shown.next.pose.data(),shown.next.pose.size());
                        b.last=mod::skeleton::blend(*a,next?&*next:nullptr,shown.fraction);have=true;}
                    else{++st.skelMismatch;
                        if(!b.mismatchTold){b.mismatchTold=true;std::ostringstream o;o<<"SKELETON player "<<w.key<<"'s pose does not fit their body here (sent layout 0x"<<std::hex<<a->layout<<std::dec<<" of "<<a->joints<<" joints, the body's "
                            <<(shape?std::to_string(shape->joints):std::string("unreadable"))<<"): their controls alone move it\n";note(o.str().c_str());}}}}
            const float weight=b.fade.step(have,now);
            mod::enemypose::Snapshot snap;
            if(weight>0&&b.last&&mod::skeleton::toSnapshot(*b.last,e,weight,snap)&&skeletonBoard().publish(e,snap))++st.skelShown;
            else skeletonBoard().clear(e);
            if(config.skeletonLog&&now>=st.skelLogAt+200){
                if(const auto* shape=poseShape(e)){std::vector<float> rec;
                    if(st.skelDescribed.insert(e).second)enemyDescribe(w.key,e,"puppet");
                    if(skeletonRecords(*sampler,e,shape->joints,rec))note(skeletonLine(w.key,"puppet",now,rec,shape->joints).c_str());}}}
        if(config.skeletonLog&&now>=st.skelLogAt+200)st.skelLogAt=now;
        for(auto it=st.skelBodies.begin();it!=st.skelBodies.end();){
            if(wanted.count(it->first)){++it;continue;}
            if(it->second.at.entity){skeletonBoard().clear(it->second.at.entity);st.skelLeft.push_back({it->first,it->second.at});}
            if(it->second.animModel){skeletonBoard().clear(it->second.animEntity);skeletonAnimDrop(it->second.animModel);}
            it=st.skelBodies.erase(it);}
        tickCharacterPoses(now);   // the character bodies (stage 4b): published and put in the hook before the forced updates
        if(auto* h=mod::animpose::hook()){
            if(!st.animLeft.empty()&&h->busy()==0)st.animLeft.clear();   // every detour that was inside has left
            if(st.animUp)h->tick(now,skelAwake,config.characterForceMs);}   // the game stopped animating a body: update it ourselves (only while the porter is awake)
        skeletonRetry(now);
        if(now>=st.skelNoteAt+30000&&(st.skelSaid||st.skelShown||st.skelMismatch||st.skelRefused)){st.skelNoteAt=now;std::ostringstream o;
            o<<"SKELETON poses sent "<<st.skelSaid<<" (no room "<<st.skelNoRoom<<", unreadable "<<st.skelUnreadable<<"), shown "<<st.skelShown<<", bodies "<<st.skelBodies.size()
             <<", mismatched "<<st.skelMismatch<<", refused "<<st.skelRefused<<", pose calls "<<mod::posehook::stats().calls.load();
            if(const auto* h=mod::animpose::hook();h&&st.animUp){const auto c=h->counters();
                o<<", animate: bodies "<<c.registered<<", writes "<<c.writes<<", refused by check "<<c.refusedCheck<<" (no whole pose "<<c.refusedPose<<", unreadable "<<c.unreadable<<"), forced "<<c.forced
                 <<", game updates "<<c.gameUpdates<<", table full "<<c.overflow<<", drain timeouts "<<c.drainTimeouts;}
            o<<"\n";note(o.str().c_str());}}
    // Registers a body without pose handlers with the animate hook (animpose.h); true when it is in the table. Its own skeleton is
    // the pose's (the resident double runs on Sam's), so the rig is the identity and the fit ratio 1 (charfit.h).
    bool Runtime::skeletonAnimRegister(uint64_t player,uint64_t entity,uint64_t& animModel,uint64_t& animEntity,uint64_t& tryAt,uint64_t now){
        auto* h=mod::animpose::hook();if(!h||!sampler)return false;
        uint64_t model=0,sk=0;int32_t k=0;
        const auto* shape=poseShape(entity);
        if(!shape||!sampler->read(entity+mod::game::Entity::Model,&model,8)||!model||!sampler->read(model+mod::game::SkinnedModel::PoseIndex,&k,4)||k<0||k>1||!sampler->read(model+mod::game::SkinnedModel::skeletonOf(k),&sk,8)||!sk)return false;
        if(animModel==model&&animEntity==entity&&h->has(model))return true;
        if(now<tryAt)return false;
        if(animModel&&animModel!=model){skeletonAnimDrop(animModel);animModel=0;}
        mod::animpose::Registration r;r.entity=entity;r.model=model;r.skeleton=sk;r.joints=shape->joints;
        r.rig=mod::animpose::identityRig(shape->joints);r.fit=mod::charfit::computeFit({},r.rig,mod::charfit::Params{},true);
        if(!h->add(r)){tryAt=now+1000;
            if(!animState->animOverflowTold){animState->animOverflowTold=true;std::ostringstream o;o<<"SKELETON player "<<player<<"'s body could not be put in the animate hook's table (it holds "<<h->slots()<<"): their controls alone move it\n";note(o.str().c_str());}
            return false;}
        animModel=model;animEntity=entity;return true;}
    // ---- Poses on the character bodies (charpose.h, docs/design/character-choice.md 3.5, 3.6; stage 4b) --------------------------
    // After skeletonShow. For every player whose character body is shown, the received pose is decoded, blended and faded like
    // the double's and published on the board under the BODY's entity; the Poser (charpose.h) puts the body in the animate hook
    // (identity for a body on Sam's own Skeleton, else latch then fit). The player's Sam double is not given it meanwhile (its
    // Want's goal is cleared: skeletonShow clears its board entry) and has it again the tick the body is gone. A game that runs
    // skeleton_backend "handlers" (or without the hook) leaves the bodies unposed, said once.
    namespace {
    bool charReadPtr(mod::discovery::Sampler& s,uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&s.read(at,&v,8);}
    // The skeleton of an entity's SkinnedModel, its model and pose index (false: it does not read as one).
    bool charModelOf(mod::discovery::Sampler& s,uint64_t entity,uint64_t& model,uint64_t& skeleton){
        int32_t k=0;model=skeleton=0;
        return entity&&charReadPtr(s,entity+mod::game::Entity::Model,model)&&model&&s.read(model+mod::game::SkinnedModel::PoseIndex,&k,4)&&k>=0&&k<=1&&charReadPtr(s,model+mod::game::SkinnedModel::skeletonOf(k),skeleton)&&skeleton;}
    bool charJointNames(mod::discovery::Sampler& s,uint64_t skeleton,uint16_t joints,std::vector<std::string>& names){
        uint64_t list=0;names.clear();
        if(!charReadPtr(s,skeleton+mod::game::Skeleton::Joints,list)||!list)return false;
        for(uint16_t j=0;j<joints;++j){uint64_t at=0;char text[mod::charbody::MaxName+1]{};
            if(!charReadPtr(s,list+mod::charbody::JointStride*j,at)||!s.read(at,text,mod::charbody::MaxName))return false;
            names.push_back(text);}
        return true;}
    }
    void Runtime::charBoardClear(uint64_t entity){if(entity)skeletonBoard().clear(entity);}
    void Runtime::characterPoseDrop(){
        auto& st=*charState;
        if(st.poser)st.poser->forget();
        for(auto& [player,b]:st.poseBody)if(b.entity)skeletonBoard().clear(b.entity);
        st.poseBody.clear();}
    void Runtime::tickCharacterPoses(uint64_t now){
        auto& st=*charState;
        auto* h=mod::animpose::hook();
        if(!sampler||!st.bodies||!otherBodies||!config.partnerSkeleton)return;
        const bool via=h&&animState->animUp&&config.skeletonBackend!="handlers";
        std::map<uint64_t,const mod::others::Shown*> by;for(const auto& s:othersShown)by[s.id]=&s;
        std::vector<mod::charpose::Player> players;std::set<uint64_t> live;
        uint64_t porterModel=0,porterSkeleton=0;
        for(const auto& w:othersState->othersPlan.wants){
            const uint64_t e=st.bodies->samHidden(w.key)?st.bodies->entity(w.key):0;
            if(!e)continue;
            if(!via){if(!st.poseOffTold){st.poseOffTold=true;note("CHARACTER bodies stay unposed: the animate hook is not installed or skeleton_backend is handlers\n");}return;}
            const bool shown=st.bodies->shownEntity(w.key)==e;
            const auto* shape=poseShape(e);
            mod::charpose::Player p;p.player=w.key;p.shown=shown;p.armSpreadDeg=characters::fitFor(st.bodies->id(w.key)).arm_spread_deg;
            uint64_t model=0,sk=0;
            if(shape&&charModelOf(*sampler,e,model,sk)){
                if(!porterSkeleton)charModelOf(*sampler,st.porter,porterModel,porterSkeleton);
                p.body.entity=e;p.body.model=model;p.body.skeleton=sk;p.body.joints=shape->joints;
                p.sameSkeleton=porterSkeleton&&sk==porterSkeleton;
                if(const uint64_t d=otherBodies->entity(w.key)){uint64_t dm=0,ds=0;if(charModelOf(*sampler,d,dm,ds)){p.other.entity=d;p.other.model=dm;p.other.skeleton=ds;}}}
            live.insert(w.key);
            auto& pb=st.poseBody[w.key];
            if(pb.entity!=e){if(pb.entity)skeletonBoard().clear(pb.entity);pb=CharactersState::PoseBody{};pb.entity=e;}
            if(!shown||!p.body.entity){skeletonBoard().clear(e);pb.fade.reset();pb.last.reset();players.push_back(p);continue;}   // hidden: no pose, no write
            if(w.freeze){players.push_back(p);continue;}   // Photo Mode: the body keeps the pose it shows
            bool have=false;
            const auto s=by.find(w.key);
            if(!animState->skelLabOff&&s!=by.end()&&s->second->animation&&!s->second->animation->animation.pose.empty()){
                const auto& sh=*s->second->animation;
                auto a=mod::skeleton::decode(sh.animation.pose.data(),sh.animation.pose.size());
                if(a&&shape->layout==a->layout&&shape->joints==a->joints){
                    std::optional<mod::skeleton::Pose> next;
                    if(sh.between&&!sh.next.pose.empty())next=mod::skeleton::decode(sh.next.pose.data(),sh.next.pose.size());
                    pb.last=mod::skeleton::blend(*a,next?&*next:nullptr,sh.fraction);have=true;}
                else if(a){++st.poseMismatch;
                    if(!pb.mismatchTold){pb.mismatchTold=true;std::ostringstream o;o<<"CHARACTER pose: player "<<w.key<<"'s pose does not fit the body (sent layout 0x"<<std::hex<<a->layout<<std::dec<<" of "<<a->joints<<" joints, the body's "<<shape->joints<<"): it stays unposed\n";note(o.str().c_str());}}}
            const float weight=pb.fade.step(have,now);
            mod::enemypose::Snapshot snap;
            auto drawn=pb.last;
            if(auto g=st.glides.find(w.key);g!=st.glides.end()){   // between the ticks (charactersFrame): the pose of the time the body is shown at
                g->second.weight=weight;
                if(have&&pb.last){const double t=double(mod::nowUs())/1000;g->second.pose.push(t,*pb.last);
                    if(const auto p=g->second.pose.at(st.delay.shown(t));p.a)drawn=mod::skeleton::blend(*p.a,p.b,p.fraction);}}
            if(weight>0&&drawn&&mod::skeleton::toSnapshot(*drawn,e,weight,snap)&&skeletonBoard().publish(e,snap)){p.posed=true;++st.posePublished;}
            else skeletonBoard().clear(e);
            // The body's exo carrier (charlooks.h) stands in the same pose: the same snapshot under its own entity.
            if(const uint64_t carrier=charCarrierOf(w.key)){if(p.posed){auto c=snap;c.entity=carrier;skeletonBoard().publish(carrier,c);}else skeletonBoard().clear(carrier);}
            players.push_back(p);}
        for(auto it=st.poseBody.begin();it!=st.poseBody.end();){
            if(live.count(it->first)){++it;continue;}
            if(it->second.entity)skeletonBoard().clear(it->second.entity);
            it=st.poseBody.erase(it);}
        // At a menu or in a short scene nobody is listed: the bodies that wait, hidden, keep their latch (charpose.h), so they stand
        // in their pose again in the tick they are shown.
        for(const uint64_t key:st.waiting)if(const uint64_t e=st.bodies->entity(key);e&&!live.count(key)){
            mod::charpose::Player p;p.player=key;p.shown=false;p.armSpreadDeg=characters::fitFor(st.bodies->id(key)).arm_spread_deg;
            const auto* shape=poseShape(e);uint64_t model=0,sk=0;
            if(shape&&charModelOf(*sampler,e,model,sk)){p.body.entity=e;p.body.model=model;p.body.skeleton=sk;p.body.joints=shape->joints;p.sameSkeleton=sk==st.samSkeleton;}
            players.push_back(p);}
        if(!via&&!st.poser)return;
        if(!st.poser){
            mod::charpose::Settings cs;cs.poseWaitMs=config.characterPoseWaitMs;cs.params.latchFrames=config.characterLatchFrames;
            mod::charpose::Api api;
            api.add=[](const mod::animpose::Registration& r){auto* hk=mod::animpose::hook();return hk&&hk->add(r);};
            api.remove=[this](uint64_t model){auto* hk=mod::animpose::hook();if(!hk)return true;const bool ok=hk->remove(model);if(!ok)animState->animLeft.insert(model);return ok;};
            api.counts=[](uint64_t model,uint64_t& w,uint64_t& r){if(auto* hk=mod::animpose::hook())hk->bodyCounters(model,w,r);};
            api.names=[this](const mod::charpose::Target& t,std::vector<std::string>& n){return sampler&&charJointNames(*sampler,t.skeleton,t.joints,n);};
            api.readLocal=[this](const mod::charpose::Target& t,mod::charfit::Frame& f){
                uint64_t b=0;int32_t k=0;
                if(!sampler||!t.model||!sampler->read(t.model+mod::game::SkinnedModel::PoseIndex,&k,4)||k<0||k>1||!charReadPtr(*sampler,t.model+mod::game::SkinnedModel::jointsOf(k),b)||!b)return false;
                std::vector<float> rec(size_t(t.joints)*12);
                if(!sampler->read(b,rec.data(),rec.size()*sizeof(float)))return false;
                f.assign(t.joints,mod::charfit::Joint{});
                for(size_t j=0;j<t.joints;++j){const float* r=&rec[12*j];f[j].q={r[0],r[1],r[2],r[3]};f[j].t={r[4],r[5],r[6]};f[j].s={r[8],r[9],r[10]};}
                return true;};
            api.log=[this](const std::string& s){note(s.c_str());};
            st.poser=std::make_unique<mod::charpose::Poser>(std::move(api),cs);}
        // Sam's joint names, read again only when the porter's skeleton is another one (a new world).
        if(porterSkeleton&&porterSkeleton!=st.samSkeleton){
            std::vector<std::string> names;
            if(charJointNames(*sampler,porterSkeleton,mod::charbody::JointCount,names)){st.samNames=std::move(names);st.samSkeleton=porterSkeleton;}}
        st.poser->tick(now,players,st.samNames);
        if(now>=st.poseNoteAt+30000&&!players.empty()){st.poseNoteAt=now;std::ostringstream o;
            o<<"CHARACTER poses: "<<st.poser->status()<<"; published "<<st.posePublished<<", mismatched "<<st.poseMismatch<<"\n";note(o.str().c_str());}}
    // ---- The BT probe (btprobe.h; lab) -----------------------------------------------------------------------------------------
    void Runtime::tickBtProbe(bool gameContext){
        if(!gameContext||!sampler||!config.puppetProbe)return;
        if(!btProbe.active()&&!btProbeBound){btProbeWorld=0;return;}
        const auto a=anchorNow();btProbeInWorld=inWorldNow();btProbeWorld=a.pose.available?a.entity:0;btProbePorterKnown=a.pose.available;
        if(a.pose.available)btProbePorter={a.pose.position[0],a.pose.position[1],a.pose.position[2]};}
    void Runtime::runBtProbe(const mod::btprobe::Command& c,bool gameContext){
        namespace bp=mod::btprobe;
        bp::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();
#ifdef COOP_RELEASE
        g.release=true;
#endif
        if(const char* why=bp::refusal(g);*why){note((std::string("BTPROBE refused: ")+why+"\n").c_str());return;}
        if(!gameContext||!sampler){note("BTPROBE refused: not on the game thread\n");return;}
        if(!btProbeBound){
            try{bp::Native n=bp::native(*sampler);
                n.poseAttach=[this](uint64_t e,std::string& why){mod::posehook::callback(&poseApply);return mod::posehook::attach(sampler->base,e,why);};
                n.poseDetach=[this](uint64_t e,bool alive){if(sampler)mod::posehook::detach(sampler->base,e,alive,uint32_t(mod::nowMs()));};
                n.catcherActor=[this](uint32_t id,uint8_t type){return sampler?mod::bossapi::catcherActor(*sampler,id,type):uint64_t(0);};
                btProbe.bind(n);btProbeBound=true;}
            catch(const std::exception& e){note((std::string("BTPROBE refused: ")+e.what()+"\n").c_str());return;}}
        const auto a=anchorNow();btProbeInWorld=inWorldNow();btProbeWorld=a.pose.available?a.entity:0;btProbePorterKnown=a.pose.available;
        if(a.pose.available)btProbePorter={a.pose.position[0],a.pose.position[1],a.pose.position[2]};
        bp::Frame f;f.s=sampler.get();f.base=sampler->base;f.world=btProbeWorld;f.nowMs=mod::nowMs();f.porter=btProbePorter;f.porterKnown=btProbePorterKnown;f.inWorld=btProbeInWorld;
        for(const auto& line:btProbe.run(c,g,f))note((line+"\n").c_str());}
    // Every game frame on the game thread (mod_game_thread_frame): holds, the copy, the watch and the status lines.
    void Runtime::btProbeFrame(){
        if(!btProbeBound||!sampler||!btProbe.active())return;
        mod::btprobe::Frame f;f.s=sampler.get();f.base=sampler->base;f.world=btProbeWorld;f.nowMs=mod::nowMs();f.porter=btProbePorter;f.porterKnown=btProbePorterKnown;f.inWorld=btProbeInWorld;
        for(const auto& line:btProbe.frame(f))note((line+"\n").c_str());}
    // ---- The interaction-prompt lab (promptlab.h) -------------------------------------------------------------------------------
    // The frame as the verb sees it: the porter entity as the world's identity, the drawn other players' feet in game axes.
    mod::promptlab::Frame Runtime::promptFrame(bool& ok){
        mod::promptlab::Frame f;ok=false;if(!sampler)return f;
        const auto a=anchorNow();f.s=sampler.get();f.base=sampler->base;f.inWorld=inWorldNow()&&a.pose.available;f.world=a.pose.available?a.entity:0;f.porter=a.entity;
        for(const auto& o:othersShown)if(o.visible)f.bodies.push_back({o.render.state.position[0],o.render.state.position[2],o.render.state.position[1]});   // the core's State axes -> game axes (z up)
        ok=true;return f;}
    void Runtime::runPromptLab(const mod::promptlab::Command& c,bool gameContext){
        namespace pl=mod::promptlab;
        pl::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();
#ifdef COOP_RELEASE
        g.release=true;
#endif
        if(const char* why=pl::refusal(g);*why){note((std::string("PROMPT refused: ")+why+"\n").c_str());return;}
        if(!gameContext||!sampler){note("PROMPT refused: not on the game thread\n");return;}
        if(c.verb==pl::Verb::Row){
            stopHandPrompt("prompt lab",mod::nowMs()); // the lab owns the shared hook until its rows are off
            if(!promptRow.bound()){
                try{promptRow.bind(pl::rowHook(*sampler));}
                catch(const std::exception& e){note((std::string("PROMPT refused: ")+e.what()+"\n").c_str());return;}}
            bool ok=false;const auto f=promptFrame(ok);if(!ok){note("PROMPT refused: no game memory reader\n");return;}
            for(const auto& line:promptRow.run(c,f))note((line+"\n").c_str());
            if(c.row==pl::RowMode::Off){
                for(const auto& line:mod::hudrow::rowShutdown())note((line+"\n").c_str());
                promptRow.release();
            }
            return;}
        if(!promptLab.bound()){
            try{promptLab.bind(pl::native(*sampler));}
            catch(const std::exception& e){note((std::string("PROMPT refused: ")+e.what()+"\n").c_str());return;}}
        bool ok=false;const auto f=promptFrame(ok);if(!ok){note("PROMPT refused: no game memory reader\n");return;}
        for(const auto& line:promptLab.run(c,f))note((line+"\n").c_str());}
    // Every tick on the game thread: the follows, and a changed world drops the records.
    void Runtime::tickPromptLab(bool gameContext){
        if(!gameContext||!sampler||!config.puppetProbe||(!promptLab.active()&&!promptRow.active()))return;
        bool ok=false;const auto f=promptFrame(ok);if(!ok)return;
        if(promptLab.active())for(const auto& line:promptLab.frame(f))note((line+"\n").c_str());
        if(promptRow.active())for(const auto& line:promptRow.frame(f))note((line+"\n").c_str());}
#ifndef COOP_RELEASE
    // ---- The native-UI lab (uiprobe.h) ---------------------------------------------------------------------------------------
    // The frame as the probe sees it: the porter entity as the world's identity, and the input device byte the action HUD's
    // producer reads (*(*(P+0x1158)+0x3d10)+5, P the porter's pad operator), when it reads.
    mod::uiprobe::Frame Runtime::uiProbeFrame(){
        mod::uiprobe::Frame f;if(!sampler)return f;
        const auto a=anchorNow();f.s=sampler.get();f.base=sampler->base;f.inWorld=inWorldNow()&&a.pose.available;f.world=a.pose.available?a.entity:0;
        if(a.pose.available)f.position=std::array<double,3>{double(a.pose.position[0]),double(a.pose.position[1]),double(a.pose.position[2])};
        f.now=double(mod::nowMs())/1000.0;
        if(a.entity){std::string why;
            if(const auto A=mod::promptlab::actionObject(*sampler,sampler->base,a.entity,why)){
                uint64_t P=0,D=0,dev=0;uint8_t src=0;namespace hr=mod::hudrow;
                if(sampler->read(*A+mod::promptlab::ActPad,&P,8)&&P&&sampler->read(P+hr::PadInput,&D,8)&&D&&sampler->read(D+hr::InputDevice,&dev,8)&&dev&&
                   sampler->read(dev+hr::InputSourceAt,&src,1))f.device=src;}}
        return f;}
    void Runtime::runUiProbe(const mod::uiprobe::Command& c,bool gameContext){
        namespace up=mod::uiprobe;
        up::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();
#ifdef COOP_RELEASE
        g.release=true;
#endif
        if(const char* why=up::refusal(g);*why){note((std::string("UIPROBE refused: ")+why+"\n").c_str());return;}
        if(!gameContext||!sampler){note("UIPROBE refused: not on the game thread\n");return;}
        if(!uiProbe.bound()){
            try{uiProbe.bind(up::native(*sampler));}
            catch(const std::exception& e){note((std::string("UIPROBE refused: ")+e.what()+"\n").c_str());return;}}
        for(const auto& line:uiProbe.run(c,uiProbeFrame()))note((line+"\n").c_str());}
    // Every tick on the game thread: the timer's seconds, the watches and the scan.
    void Runtime::tickUiProbe(bool gameContext){
        if(!gameContext||!sampler||!config.puppetProbe||!uiProbe.active())return;
        for(const auto& line:uiProbe.frame(uiProbeFrame()))note((line+"\n").c_str());}
#endif
    // A member this game stops following: its entity is live (the caller checked), so the pose handlers get their originals back.
    void Runtime::poseRelease(uint64_t key){
        auto it=animState->poseAttached.find(key);if(it==animState->poseAttached.end())return;
        poseLetGo(it->second,mod::nowMs());animState->poseAttached.erase(it);}
    // ---- A MULE that notices a Sam (muleengage.h) ----------------------------------------------------------------------------
    mod::muleengage::State Runtime::engageRead(Engage& e,uint64_t actor){
        namespace me=mod::muleengage;namespace sr=mod::spawnreg;
        me::Fields f;int32_t phase=0;uint32_t life=0;
        if(sampler->read(actor+me::ActorPhase,&phase,4))f.phase=phase;
        if(sampler->read(actor+sr::life::MuleState,&life,4))f.life=int32_t(life);
        if(animBind(e.bind,actor)&&e.bind.manager){
            auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
            uint64_t slots=0;
            if(q(e.bind.manager+0x58,slots)&&slots){
                if(e.manager!=e.bind.manager||e.records!=e.bind.records){   // the indices of the three records, by name, once per manager
                    e.manager=e.bind.manager;e.records=e.bind.records;e.idx[0]=e.idx[1]=e.idx[2]=-1;
                    for(uint32_t i=0;i<e.records;++i){uint64_t nm=0;char t[24]{};if(!q(slots+48ull*i,nm)||!sampler->read(nm,t,sizeof t-1))continue;
                        const std::string s=t;if(s=="Combat")e.idx[0]=int(i);else if(s=="CombatID")e.idx[1]=int(i);else if(s=="Posture_Alert")e.idx[2]=int(i);}}
                auto value=[&](int i)->std::optional<float>{if(i<0)return std::nullopt;uint8_t k=0;uint32_t w=0;
                    if(!sampler->read(slots+48ull*uint64_t(i)+0xd,&k,1)||!sampler->read(slots+48ull*uint64_t(i)+0x20,&w,4))return std::nullopt;
                    if(k==0)return float(w&0xff?1:0);float x=0;std::memcpy(&x,&w,4);return x;};
                f.combat=value(e.idx[0]);f.combatId=value(e.idx[1]);f.postureAlert=value(e.idx[2]);}}
        return me::stateOf(f);}
    std::optional<uint64_t> Runtime::hitActorOf(uint64_t key) const{const auto h=hits->hitActors.find(key);if(h==hits->hitActors.end())return std::nullopt;return h->second.actor;}
    void Runtime::queueLabHit(const mod::enemyhit::Ask& a){hits->labHitQueue.push_back(a);}
    const Runtime::AnimHeard* Runtime::animHeardOf(uint64_t key) const{const auto h=animState->animHeard.find(key);return h==animState->animHeard.end()?nullptr:&h->second;}
    void Runtime::runEnemyAnimLab(const std::string& text){
                {const std::string stamp=mod::runStamp();const std::string head="enemyanim write ";
                 if(config.puppetProbe&&!cargoCommand.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    animState->animWrites=text.compare(head.size(),2,"on")==0;
                    note(animState->animWrites?"ENEMYANIM writes on: puppets get their authority's controls\n":"ENEMYANIM writes off: puppets are placed only (the control)\n");}}
                {const std::string stamp=mod::runStamp();const std::string head="enemyanim pose ";
                 if(config.puppetProbe&&!cargoCommand.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    animState->poseOn=text.compare(head.size(),2,"on")==0;
                    note(animState->poseOn?"ENEMYPOSE stream on\n":"ENEMYPOSE stream off: puppets by their records only (the control)\n");}}
                {const std::string stamp=mod::runStamp();const std::string head="enemyanim dump ";
                 if(config.puppetProbe&&!cargoCommand.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    animState->animDumpAll=text.compare(head.size(),3,"all")==0;
                    note(animState->animDumpAll?"ENEMYPOSE dumps for every copy\n":"ENEMYPOSE dumps for the two copies nearest this porter\n");}}
                {const std::string stamp=mod::runStamp();const std::string head="enemyanim camera ";
                 if(config.puppetProbe&&!cargoCommand.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    animState->animCameraCopied=text.compare(head.size(),2,"on")==0;for(auto& [k,p]:animState->animPuppets)p.manager=0;for(auto& [k,m]:animState->animMine)m.b.manager=0;   // rebind: the skip list again
                    note(animState->animCameraCopied?"ENEMYANIM camera on: puppets get the authority's Distance_To_Camera\n":"ENEMYANIM camera off: each game's own Distance_To_Camera\n");}}
    }
    void Runtime::queueLabEngage(const mod::muleengage::Ask& a){eng->labEngageQueue.push_back(a);}
    std::optional<Runtime::EngageView> Runtime::engageView(uint64_t key) const{
        const auto it=eng->engage.find(key);if(it==eng->engage.end())return std::nullopt;
        const auto& e=it->second;EngageView v;
        const bool live=e.ai!=0&&trapAuth.mine(key,config.playerId);
        v.engaged=mod::muleengage::name(live?e.told:e.said.value_or(mod::muleengage::State::Calm));
        v.noticed=live&&e.sight.noticed()?"yes":"no";v.suspicion=live?e.sight.suspicion():0;
        return v;}
    void Runtime::runLabEngage(const mod::muleengage::Ask& a,uint64_t now){
        namespace me=mod::muleengage;
        if(a.verb==me::Ask::Off||a.verb==me::Ask::On){eng->engageOn=a.verb==me::Ask::On;++eng->engageStat.lab;note(eng->engageOn?"MULEENGAGE sight rule on\n":"MULEENGAGE sight rule off: hits, hand-overs and the lab verbs only\n");return;}
        const auto t=steer->trapSteerByOwner.find(mod::spawnreg::ownerOfTag(a.tag));
        if(t==steer->trapSteerByOwner.end()){note(("MULEENGAGE refused: no trap with tag "+std::to_string(a.tag)+" here\n").c_str());return;}
        const uint64_t mk=mod::trapsteer::memberKey(t->second.team,t->second.trigger,a.member);
        const auto it=eng->engage.find(mk);
        if(it==eng->engage.end()||!it->second.ai||!trapAuth.mine(mk,config.playerId)||!eng->engageApi){
            note(("MULEENGAGE refused: member "+std::to_string(a.member)+" of tag "+std::to_string(a.tag)+" is not awake and this game's"+(eng->engageApi?"":" (the AI calls are unavailable)")+"\n").c_str());return;}
        auto& e=it->second;++eng->engageStat.lab;
        if(a.verb==me::Ask::Calm){const auto why=eng->engageApi->calm(e.ai,e.actor);e.sight.calm();e.keeper.reset();++eng->engageStat.wakeCalm;
            note(("MULEENGAGE lab calm member "+std::to_string(a.member)+" of tag "+std::to_string(a.tag)+(why.empty()?": calm reset":": refused: "+why)+"\n").c_str());return;}
        const auto anchor=anchorNow();
        if(!anchor.entity||!anchor.pose.available){note("MULEENGAGE refused: the porter's place is not read\n");return;}
        const auto p=mod::puppet::transform(anchor.pose).position;
        const auto why=eng->engageApi->inject(e.ai,{p[0],p[1],p[2]});
        if(why.empty()){e.sight.notice(now);e.keeper.kick(now);++eng->engageStat.injected;}else ++eng->engageStat.refused;
        note(("MULEENGAGE lab notice member "+std::to_string(a.member)+" of tag "+std::to_string(a.tag)+(why.empty()?": injected":": refused: "+why)+"\n").c_str());}
    void Runtime::tickEngage(uint64_t now){
        namespace me=mod::muleengage;namespace sp=mod::spawners;namespace mg=mod::mulegoal;
        if(!sampler||(!regState->spawnRegReady&&!config.groupEnemyAuthority)||now<eng->engageAt)return;eng->engageAt=now+EngageState::EngageEveryMs;
        if(!eng->engageTried){eng->engageTried=true;try{eng->engageApi=me::native(*sampler);}catch(const std::exception& x){note((std::string("MULEENGAGE unavailable: ")+x.what()+"\n").c_str());}}
        auto lab=std::move(eng->labEngageQueue);eng->labEngageQueue.clear();
        for(const auto& a:lab)runLabEngage(a,now);
        const auto anchor=anchorNow();const bool porterOk=anchor.entity&&anchor.pose.available;
        me::Vec3 porter{};if(porterOk){const auto p=mod::puppet::transform(anchor.pose).position;porter={p[0],p[1],p[2]};}
        me::PorterState ps;
        {const auto& l=cache.local;const double speed=std::hypot(l.velocity[0],l.velocity[2]);
         ps.crouching=(l.flags&ds::Crouch)!=0;ps.inVehicle=(l.flags&ds::Vehicle)!=0;ps.moving=speed>0.3;ps.fast=(l.flags&ds::Sprint)!=0||speed>3.5;ps.down=!ownAble();}
        const uint64_t self=config.playerId;std::set<uint64_t> seen;
        const auto ground=groundFn();const bool leftAlone=calmRun();
        eachAuthMember(now,false,[&](const AuthMember& am){
                auto& w=*am.w;const std::optional<uint64_t> mk=am.key;
                const std::string aware=am.g?am.g->p.options.get("aware"):std::string("normal"),target=am.g?am.g->p.options.get("target"):std::string();
                seen.insert(*mk);
                auto& e=eng->engage[*mk];
                if(e.actor!=w.actor){e=Engage{};e.actor=w.actor;e.wakes=w.wakes;}
                const bool calm=am.world&&leftAlone;     // a job whose players the enemies of the world leave alone: no notice of this porter is given to one
                if(!trapAuth.mine(*mk,self)||w.puppet){   // another game's: remember what its authority says of it
                    if(const auto h=hits->hitConds.latest(*mk,now)){e.said=me::fromByte(h->say.engaged);e.saidAt=now;}
                    e.sight.calm();e.keeper.reset();e.native=e.told=me::State::Calm;e.ai=0;return;}
                if(w.slept)return;   // leashGroups wakes it
                if(w.asleep){e.wasAsleep=true;return;}   // aware=calm until woken, target=none always
                const auto v=readVitals(w.actor);
                if(!v||v->cond!=mod::enemies::Up){e.sight.calm();e.keeper.reset();e.native=e.told=me::State::Calm;hits->hitSpeak.engaged(*mk,uint8_t(me::State::Calm));return;}   // down: nothing to eng->engage
                const auto chain=mg::read(*sampler,sampler->base,w.actor);
                if(!chain.agree()||!chain.ai||!*chain.ai||!chain.aiVtable||*chain.aiVtable!=sampler->base+mg::AiVtable){++eng->engageStat.skipped;e.ai=0;return;}
                e.ai=*chain.ai;
                me::Options o;o.sees=eng->engageOn&&aware!="calm"&&target!="none"&&!am.world;   // a world MULE perceives natively: only hits, hand-overs and the lab notice
                o.alert=aware=="alert";e.sight.options(o);
                auto tell=[&](const char* what){note(("MULEENGAGE "+am.tag+": "+what+"\n").c_str());};
                const double threat=trapAuth.threatOf(*mk,self,now);
                // A hand-over (leashGroups woke it): fight on when its old authority fought or the claim came by a hit of this Sam;
                // else a calm start (what survived the sleep is removed).
                if(w.wakes!=e.wakes){e.wakes=w.wakes;
                    const bool byThreat=threat>=mod::authority::ThreatMin;
                    const auto said=e.said&&now>=e.saidAt&&now-e.saidAt<=10000?e.said:std::nullopt;
                    if(!calm&&me::atWake(said,byThreat)==me::AtWake::Noticed){e.sight.notice(now);e.keeper.kick(now);++eng->engageStat.wakeNoticed;++e.noticed;
                        tell((std::string("woken, noticed at once (")+(byThreat?"a hit by this Sam":said?me::name(*said):"")+(byThreat&&said?std::string(", it was ")+me::name(*said):std::string())+")").c_str());}
                    else{if(eng->engageApi&&!am.world){const auto why=eng->engageApi->calm(e.ai,w.actor);if(!why.empty())tell(("calm reset refused: "+why).c_str());}   // a world MULE keeps what its camp made of it
                        e.sight.calm();e.keeper.reset();++eng->engageStat.wakeCalm;tell(am.world?"woken calm (its old authority said calm or nothing): its camp's own state kept":"woken calm (its old authority said calm or nothing): the notice store cleared");}
                    e.said.reset();e.threat=threat;e.threatAt=now;e.wasAsleep=false;}
                // A hit by this porter: his threat against it rose beyond what the old score had decayed to.
                const double expected=e.threat*std::pow(0.5,double(now>=e.threatAt?now-e.threatAt:0)/double(mod::authority::ThreatHalfMs));
                const bool hit=threat>expected+0.05;e.threat=threat;e.threatAt=now;if(hit)++eng->engageStat.hits;
                // An aware=calm member woken by a hit or the porter inside move.engage has noticed him.
                if(e.wasAsleep){e.wasAsleep=false;if(e.sight.notice(now)==me::Event::Noticed){++e.noticed;++eng->engageStat.noticed;tell("woken by a hit or the porter: noticed");}}
                me::Event ev=me::Event::None;
                if(porterOk){
                    me::Input in;std::array<double,3> at{};std::array<float,9> rot{};
                    if(sampler->read(w.actor+sp::ActorPosition,at.data(),24)&&sampler->read(w.actor+sp::ActorPosition+0x18,rot.data(),36)&&std::isfinite(at[0])){
                        in.member={at[0],at[1],at[2]};in.porter=porter;in.heading=mod::enemyposes::heading(rot);in.porterState=ps;in.hit=hit;
                        if(o.sees&&me::stimulus(in).seen){const auto blocked=me::terrainBlocks(ground,in.member,in.porter);if(blocked)in.lineOfSight=!*blocked;}   // terrain only; unknown: clear
                        ev=e.sight.step(in,now);}}
                if(ev==me::Event::Noticed){++e.noticed;++eng->engageStat.noticed;
                    std::ostringstream x;x<<std::fixed<<std::setprecision(2)<<"noticed the porter ("<<(hit?"a hit":o.alert?"aware=alert":"seen or heard")<<", suspicion "<<e.sight.suspicion()<<")";tell(x.str().c_str());}
                else if(ev==me::Event::Lost){++eng->engageStat.lost;tell("lost the porter (not seen or heard beyond 60 m for 20 s)");}
                e.native=engageRead(e,w.actor);
                if(calm){e.sight.calm();e.keeper.reset();}
                else if(eng->engageApi&&e.keeper.due(e.sight.noticed(),e.native,now)){
                    const auto why=eng->engageApi->inject(e.ai,porter);
                    if(why.empty()){++e.injected;++eng->engageStat.injected;}
                    else if(eng->engageStat.refused++%50==0)tell(("notice refused: "+why).c_str());}
                e.told=e.native!=me::State::Calm?e.native:e.sight.noticed()?me::State::Suspicious:me::State::Calm;
                hits->hitSpeak.engaged(*mk,uint8_t(e.told));});
        for(auto it=eng->engage.begin();it!=eng->engage.end();)if(!seen.count(it->first))it=eng->engage.erase(it);else ++it;
        if((eng->engageStat.noticed||eng->engageStat.injected||eng->engageStat.wakeNoticed||eng->engageStat.wakeCalm||eng->engageStat.lab)&&now>=eng->engageNoteAt){eng->engageNoteAt=now+10000;
            note(("MULEENGAGE members "+std::to_string(eng->engage.size())+" noticed "+std::to_string(eng->engageStat.noticed)+" lost "+std::to_string(eng->engageStat.lost)+" injected "+std::to_string(eng->engageStat.injected)
                +" refused "+std::to_string(eng->engageStat.refused)+" hits "+std::to_string(eng->engageStat.hits)+" wake_noticed "+std::to_string(eng->engageStat.wakeNoticed)+" wake_calm "+std::to_string(eng->engageStat.wakeCalm)
                +" skipped "+std::to_string(eng->engageStat.skipped)+" sight "+(eng->engageOn?"on":"off")+"\n").c_str());}
    }
    void Runtime::tickEnemyAnim(uint64_t now){
        namespace ea=mod::enemyanim;namespace bc=ds::broadcast;namespace sp=mod::spawners;
        // (a shared catcher's skeleton rides the same stream: on with group_boss_mirror whatever the enemies' settings)
        if(!crowd||!sampler||(!regState->spawnRegReady&&!config.groupEnemyAuthority&&catcherPosesFights.empty()&&catcherPosesStory.empty())){animDrop();animState->animWorld=0;animState->animTickedAt=0;return;}
        auto& client=crowd->client();
        // What was heard: a member's sample is taken from its authority only.
        hitOwnership(now);   // before any hit of the payloads below is judged
        std::vector<mod::authority::Sam> hitSams;bool hitSamsRead=false;
        for(auto& n:client.takeActs()){
            std::optional<mod::enemyact::Payload> d;try{d=mod::enemyact::decodeAct(n.payload.data(),n.payload.size());}catch(const std::exception&){}   // the container, or a legacy plain animation payload
            if(!d){++animState->animRefused;continue;}
            if(d->able>=0)steer->ableHeard[n.player]={d->able==1,now};
            const auto fromAuthority=[this,now](uint64_t from,uint64_t key){return hitFromAuthority(from,key,now);};
            if(!d->hits.empty()){
                hitStat.heard+=d->hits.size();
                // The sender, the member and the place of each hit (enemyhit.h Admission); a hit of a stranger or one beyond reach is neither applied nor counted as a threat.
                const auto originOf=[&](uint64_t key){mod::enemyhit::Origin o;
                    if(crowd)o.nearby=crowd->client().nearby().count(n.player)!=0;
                    const auto roster=rosterIds();o.known=roster.count(n.player)!=0||o.nearby;
                    if(!hitSamsRead){hitSams=liveSams();hitSamsRead=true;}
                    std::array<double,3> from{};bool placed=false;
                    for(const auto& s:hitSams)if(s.player==n.player&&(s.at[0]!=0||s.at[1]!=0||s.at[2]!=0)&&std::isfinite(s.at[0])){from={s.at[0],s.at[1],s.at[2]};placed=true;o.known=true;}
                    std::array<double,3> at{};bool where=false;
                    if(const auto ha=hits->hitActors.find(key);ha!=hits->hitActors.end())where=sampler&&sampler->read(ha->second.actor+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0]);
                    else if(const auto wi=wbt->wbtInfo.find(key);wi!=wbt->wbtInfo.end()){at=wi->second.at;where=std::isfinite(at[0]);}
                    if(placed&&where){o.placeKnown=true;o.metres=std::sqrt(std::pow(at[0]-from[0],2)+std::pow(at[1]-from[1],2)+std::pow(at[2]-from[2],2));}
                    return o;};
                std::vector<mod::enemyhit::Hit> screened;
                for(const auto& h:d->hits){if(hits->hitAdmit.screen(h,originOf(h.key))==mod::enemyhit::Refused::None)screened.push_back(h);else ++hits->hitScreened;}
                for(const auto& w:hits->hitRecv.witness(n.player,screened,now)){   // the threat is every game's, whether or not the member is its own
                    ++hitStat.witnessed;if(w.hit.life>0||w.hit.stamina>0||w.hit.condition!=mod::enemies::Up)trapAuth.threat(w.hit.key,n.player,mod::enemyhit::points(w.hit),now);}
                const auto admit=[&](const mod::enemyhit::Hit& h){const auto r=hits->hitAdmit.admit(n.player,h,originOf(h.key),now);
                    if(r==mod::enemyhit::Refused::None)return true;
                    if(++hits->hitRefusedLogged<=10||hits->hitRefusedLogged%100==0)note(("ENEMYHIT refused key "+mod::bosstrap::hexText(h.key)+" from "+std::to_string(n.player)+" seq "+std::to_string(h.seq)+": "+mod::enemyhit::name(r)+" ("+std::to_string(hits->hitRefusedLogged)+" so far)\n").c_str());
                    return false;};
                for(auto& a:hits->hitRecv.take(n.player,d->hits,[this](uint64_t k){return trapAuth.mine(k,config.playerId);},now,admit))hits->hitQueue.push_back(a);}
            if(!d->acks.empty()){hits->hitRecv.heard(n.player,d->acks,fromAuthority,[this,rosterNow=rosterIds()](uint64_t id){return id==config.playerId||rosterNow.count(id)!=0;},now);
                for(const auto& a:d->acks)if(a.toPlayer==config.playerId&&hitSend.ack(n.player,a.key,a.seq,fromAuthority))++hitStat.acked;}
            if(!d->poses.empty())poseHear(n.player,d->poses,now);
            if(config.groupBtHunts&&!d->hunt.empty())if(const auto s=mod::hunts::decode(d->hunt))hunts.others.hear(n.player,*s,now);
            for(const auto& y:d->says)if(y.condition!=mod::enemies::Up&&trapAuth.mine(y.key,config.playerId)&&trapAuth.justLeft(y.key,n.player,now,LeftMs)){
                // It fell there as it changed hands: this game's copy falls too (its own word from now on).
                if(const auto m=hits->hitActors.find(y.key);m!=hits->hitActors.end())if(const auto v=readVitals(m->second.actor);v&&v->cond==mod::enemies::Up){
                    const auto dn=hits->hitDownAt.find(y.key);if(dn==hits->hitDownAt.end()||now-dn->second>=1500){hits->hitDownAt[y.key]=now;defeatCopy(y.key,m->second.actor,y.condition,now);++hitStat.downs;}}}
            if(!d->says.empty())hits->hitConds.hear(n.player,d->says,[this](uint64_t k){return trapAuth.of(k);},now);
            for(const auto& s:d->anim){const uint64_t bare=s.key&~mod::authority::EpochMask;
                if(beastHear(n.player,s,now))continue;   // a monster that a player leads (docs/design/wild.md)
                if(trapAuth.of(bare)!=n.player){++animState->animRefused;continue;}
                auto& h=animState->animHeard[bare];
                h.two=h.from==n.player&&h.at&&now-h.at<=AnimStaleMs;if(h.two){h.prev=h.s;h.prevAt=h.at;}
                h.s=s;h.from=n.player;h.at=now;h.pulsed=false;h.shotsTaken=false;++animState->animHeardN;}}
        for(auto it=animState->animHeard.begin();it!=animState->animHeard.end();)if(now>it->second.at+10*AnimStaleMs)it=animState->animHeard.erase(it);else ++it;
        if(now<animState->animTickAt)return;animState->animTickAt=now+bc::ActEveryMs;
        // A new world (the porter is another entity, or none is readable) frees every actor, entity and manager the bindings
        // keep: they are dropped, not read, and made again from the registry.
        {const auto porter=anchorNow();const uint64_t world=porter.pose.available?porter.entity:0;
         if(world!=animState->animWorld){if(animState->animWorld&&(!animState->animMine.empty()||!animState->animPuppets.empty()))note("ENEMYANIM the world changed: bindings dropped\n");animDrop();animState->animWorld=world;}
         if(!world){animState->animTickedAt=0;return;}}
        animState->animTickedAt=now;
        // Whose is each member: this game's awake copies are said, the others are puppets.
        std::set<uint64_t> mineKeys,puppetKeys;hits->hitActors.clear();
        eachAuthMember(now,true,[&](const AuthMember& a){const auto& w=*a.w;
            const uint64_t holder=trapAuth.of(a.key);
            if(a.world&&!holder)return;   // a world MULE no Sam is near: native in every game, nothing of it is shared
            hits->hitActors[a.key]={w.actor,w.puppet};
            if(trapAuth.mine(a.key,config.playerId)){if(w.slept||w.puppet)return;
                auto& m=animState->animMine[a.key];const uint64_t was=m.b.manager;
                if(!animBind(m.b,w.actor))return;
                if(m.b.manager!=was)m.gather.reset();
                mineKeys.insert(a.key);}
            else if(w.puppet){if(animBind(animState->animPuppets[a.key],w.actor))puppetKeys.insert(a.key);}});
        for(auto it=animState->animMine.begin();it!=animState->animMine.end();)if(!mineKeys.count(it->first))it=animState->animMine.erase(it);else ++it;
        // The network events (messages, forced states) of this game's awake copies are recorded by the vtable wraps.
        if(!animState->animMsgTried&&!animState->animMine.empty()){animState->animMsgTried=true;std::string why;
            note(mod::animmsg::install(sampler->base,why)?"ENEMYANIM network events: the animation manager's message and state slots wrapped\n":("ENEMYANIM network events unavailable: "+why+"\n").c_str());}
        {std::set<uint64_t> managers;for(const auto& [mk,m]:animState->animMine)if(m.b.manager)managers.insert(m.b.manager);mod::animmsg::watch(managers);}
        for(auto it=animState->animPuppets.begin();it!=animState->animPuppets.end();)if(!puppetKeys.count(it->first))it=animState->animPuppets.erase(it);else ++it;
        poseTick(now);
        muleWatch(mineKeys,puppetKeys);
        // Hits on the copies (applied, detected, conditions followed): the hits to send now.
        wbtHits(now);
        std::vector<mod::enemyhit::Hit> hitsOut;tickEnemyHits(now,hitsOut);
        tickEngage(now);
        // Said: every awake copy's latest controls, its place and heading, and the hits, acks, conditions and able of this game.
        if(!client.nearby().empty()){
            std::vector<ea::Sample> out;
            for(auto& [mk,m]:animState->animMine){if(!m.gather.ready())continue;
                std::array<double,3> at{};std::array<float,9> rot{};
                if(!sampler->read(m.b.actor+sp::ActorPosition,at.data(),24)||!sampler->read(m.b.actor+sp::ActorPosition+0x18,rot.data(),36)||!std::isfinite(at[0]))continue;
                const auto* e=trapAuth.find(mk);
                auto sample=m.gather.take(mod::authority::withEpoch(mk,e?e->epoch:0),at,mod::enemyposes::heading(rot),m.b.layout);
                // The aim and weapon state outside the records (blocks, raw bytes; world points are the same in every game).
                auto block=[&](uint8_t id,uint64_t at,size_t n)->std::vector<uint8_t>*{std::vector<uint8_t> v(n);if(!at||!sampler->read(at,v.data(),n))return nullptr;
                    sample.blocks.push_back({id,std::move(v)});return &sample.blocks.back().bytes;};
                if(m.b.aimBody){block(BlockAim,m.b.aimBody+AimBlock,AimBlockBytes);block(BlockAimType,m.b.aimBody+AimType,8);block(BlockAimFlags,m.b.aimBody+AimFlags,1);}
                if(m.b.weapon)if(auto* w=block(BlockWeapon,m.b.weapon+WeaponTarget,WeaponTargetBytes)){
                    uint32_t id=0,none=0;std::memcpy(&id,w->data()+(WeaponTargetId-WeaponTarget),4);
                    if(sampler->read(sampler->base+0x4af1150,&none,4)&&id!=none&&m.b.aimBody){   // an entity: its id means nothing elsewhere; the AI's aim point instead
                        sampler->read(m.b.aimBody+AimBlock,w->data(),24);std::memcpy(w->data()+(WeaponTargetId-WeaponTarget),&none,4);}}
                if(m.shots){std::vector<uint8_t> v(19);v[0]=m.shotAimed?1:0;const uint16_t n=uint16_t(std::min<uint32_t>(m.shots,0xffff));std::memcpy(v.data()+1,&n,2);
                    std::memcpy(v.data()+3,m.shotAim.data(),16);sample.blocks.push_back({BlockShots,std::move(v)});animState->animShotsSaid+=m.shots;m.shots=0;}
                if(auto ev=mod::animmsg::take(m.b.manager);!ev.empty()){animState->animEventsSaid+=ev.size();sample.blocks.push_back({BlockEvents,mod::animmsg::encode(ev)});}
                animState->animBlocksSaid+=sample.blocks.size();out.push_back(std::move(sample));}
            wbtSay(out);beastSay(out);
            mod::enemyact::Payload pl;pl.anim=std::move(out);pl.hits=std::move(hitsOut);pl.acks=hits->hitRecv.acks(now);
            pl.says=hits->hitSpeak.due(now);
            {const bool flagsAble=mod::authority::ableOfFlags(cache.local.flags),own=ownAble();
             if(own!=flagsAble)steer->ableTailUntil=now+1500;   // what the flags do not say (a lab override, loading): said, and for a while after it ends
             if(own!=flagsAble||now<steer->ableTailUntil)pl.able=own?1:0;}
            if(config.groupBtHunts)if(const auto snap=hunterSnapshot())if(const auto at=anchorNow();at.pose.available)if(const auto s=mod::hunts::own(*snap,at.pose.position))pl.hunt=mod::hunts::encode(*s);
            poseSay(pl,now);
            if(!pl.anim.empty()||!pl.hits.empty()||!pl.acks.empty()||!pl.says.empty()||pl.able>=0||!pl.poses.empty()||!pl.hunt.empty()){std::vector<uint8_t> payload;
                try{payload=mod::enemyact::encodeAct(pl);}catch(const std::exception& x){note((std::string("ENEMYANIM not said: ")+x.what()+"\n").c_str());}
                if(!payload.empty()&&now>=labMuteUntil&&client.act(payload.data(),payload.size(),now))++animState->animSent;}}
        if(config.puppetProbe&&!cargoCommand.empty()&&now>=animState->animDumpAt&&(!animState->animMine.empty()||!animState->animPuppets.empty())){animState->animDumpAt=now+200;
            // With 9 members these lines were 200 KB/s: the two copies nearest this porter, unless `enemyanim dump all`.
            std::set<uint64_t> dumpKeys;
            {std::vector<std::pair<double,uint64_t>> byDistance;const auto at0=anchorNow();
             auto add=[&](uint64_t mk,uint64_t actor){double d=0;if(at0.pose.available)if(const auto a=actorAt(actor)){const auto p0=mod::puppet::transform(at0.pose).position;d=std::hypot((*a)[0]-p0[0],(*a)[1]-p0[1],(*a)[2]-p0[2]);}byDistance.push_back({d,mk});};
             for(const auto& [mk,m]:animState->animMine)add(mk,m.b.actor);for(const auto& [mk,p]:animState->animPuppets)add(mk,p.actor);
             std::sort(byDistance.begin(),byDistance.end());
             for(size_t i=0;i<byDistance.size()&&(animState->animDumpAll||i<2);++i)dumpKeys.insert(byDistance[i].second);}
            std::vector<float> qs;
            auto dump=[&](uint64_t mk,uint64_t e,const char* role){if(!readJoints(e,qs))return;std::ostringstream o;o<<std::fixed<<std::setprecision(3)
                <<"ENEMYPOSE key 0x"<<std::hex<<mk<<std::dec<<" "<<role<<" t "<<now<<" joints "<<qs.size()/4<<" q";for(float f:qs)o<<" "<<f;o<<"\n";note(o.str().c_str());};
            for(const auto& [mk,m]:animState->animMine)if(dumpKeys.count(mk))dump(mk,m.b.entity,"mine");
            for(const auto& [mk,p]:animState->animPuppets)if(dumpKeys.count(mk))dump(mk,p.entity,"puppet");
            // ENEMYREC: each copy's nonzero records (index:kind:value words), to diff the games record by record.
            auto recs=[&](uint64_t mk,const AnimBind& b,const char* role){uint64_t slots=0;uint32_t n=0;
                if(!b.manager||!sampler->read(b.manager+0x50,&n,4)||n!=b.records||!sampler->read(b.manager+0x58,&slots,8)||!slots)return;
                std::vector<uint8_t> blk(size_t(n)*48);if(!sampler->read(slots,blk.data(),blk.size()))return;
                std::ostringstream o;o<<"ENEMYREC key 0x"<<std::hex<<mk<<" "<<role<<" t "<<std::dec<<now<<" r";
                for(uint32_t i=0;i<n;++i){const uint8_t k=blk[48*size_t(i)+0xd];uint32_t w[4];std::memcpy(w,blk.data()+48*size_t(i)+0x20,16);
                    const unsigned nw=k==3?4:k==2?3:1;bool z=true;for(unsigned j=0;j<nw;++j)if(k==0?(w[0]&0xff)!=0:w[j]!=0)z=false;if(z)continue;
                    o<<" "<<i<<":"<<unsigned(k);for(unsigned j=0;j<nw;++j)o<<":"<<std::hex<<(k==0?(w[0]&0xff):w[j])<<std::dec;}
                o<<"\n";note(o.str().c_str());};
            for(const auto& [mk,m]:animState->animMine)if(dumpKeys.count(mk))recs(mk,m.b,"mine");
            for(const auto& [mk,p]:animState->animPuppets)if(dumpKeys.count(mk))recs(mk,p,"puppet");
            auto look=[&](uint64_t mk,uint64_t e,const char* role){enemyDescribe(mk,e,role);const uint64_t c=lookAtOf(e);if(!c)return;
                std::array<uint8_t,0x318> bytes{};if(!sampler->read(c,bytes.data(),bytes.size()))return;
                std::ostringstream o;o<<"ENEMYLOOK key 0x"<<std::hex<<mk<<" "<<role<<" comp "<<c<<" bytes ";
                for(size_t i=0x50;i<bytes.size();++i)o<<std::setw(2)<<std::setfill('0')<<unsigned(bytes[i]);o<<std::dec<<"\n";note(o.str().c_str());};
            for(const auto& [mk,m]:animState->animMine)if(dumpKeys.count(mk))look(mk,m.b.entity,"mine");
            for(const auto& [mk,p]:animState->animPuppets)if(dumpKeys.count(mk))look(mk,p.entity,"puppet");
            // ENEMYWPN: the weapon's active handler (comp+0x270, as an offset into comp), the weapon state's flags W+0x450, and
            // the IK component's (vtable image+0x3dc97f8) right-arm mode +0x4d0, enables +0x664..+0x66b, +0xd68, quat +0x530.
            auto wpn=[&](uint64_t mk,const AnimBind& b,const char* role){if(!b.weapon)return;
                uint64_t h=0;uint32_t f=0;const uint64_t W=weaponState(b.weapon);sampler->read(b.weapon+0x270,&h,8);if(W)sampler->read(W+0x450,&f,4);
                uint64_t ik=0;{uint32_t n=0;uint64_t list=0;if(sampler->read(b.entity+mod::game::Entity::ComponentCount,&n,4)&&n<=4096&&sampler->read(b.entity+mod::game::Entity::Components,&list,8))
                    for(uint32_t i=0;i<n&&!ik;++i){uint64_t c=0,v=0;if(sampler->read(list+8*i,&c,8)&&c&&sampler->read(c,&v,8)&&v==sampler->base+0x3dc97f8)ik=c;}}
                std::ostringstream o;o<<"ENEMYWPN key 0x"<<std::hex<<mk<<" "<<role<<" handler "<<(h?h-b.weapon:0)<<" wflags "<<f;
                if(ik){uint32_t mode=0;uint8_t en[8]{};uint32_t d68=0;float qt[4]{};sampler->read(ik+0x4d0,&mode,4);sampler->read(ik+0x664,en,8);sampler->read(ik+0xd68,&d68,4);sampler->read(ik+0x530,qt,16);
                    o<<" ik_mode "<<mode<<" ik_en";for(auto e:en)o<<" "<<unsigned(e);o<<" ik_d68 "<<d68<<std::dec<<std::setprecision(3)<<" ik_q "<<qt[0]<<" "<<qt[1]<<" "<<qt[2]<<" "<<qt[3];}
                o<<"\n";note(o.str().c_str());};
            for(const auto& [mk,m]:animState->animMine)if(dumpKeys.count(mk))wpn(mk,m.b,"mine");
            for(const auto& [mk,p]:animState->animPuppets)if(dumpKeys.count(mk))wpn(mk,p,"puppet");}
        if((animState->animSent||animState->animHeardN||hitStat.said||hitStat.heard||hitStat.threatSaid)&&now>=animState->animNoteAt){animState->animNoteAt=now+10000;std::ostringstream o;
            o<<"ENEMYANIM mine "<<animState->animMine.size()<<" puppets "<<animState->animPuppets.size()<<" said "<<animState->animSent<<" heard "<<animState->animHeardN<<" refused "<<animState->animRefused
             <<" writes "<<animState->animOps<<" places "<<animState->animPlaces<<" layout_mismatch "<<animState->animMismatch<<" stale "<<animState->animStale<<" revoked "<<animState->animRevoked<<" blocks_said "<<animState->animBlocksSaid<<" blocks_written "<<animState->animBlocksWritten<<" shots_said "<<animState->animShotsSaid<<" shots_fired "<<animState->animShotsFired<<" shots_refused "<<animState->animShotsRefused<<" events_said "<<animState->animEventsSaid<<" events_replayed "<<animState->animEventsReplayed<<" events_recorded "<<mod::animmsg::recorded()<<" poses_said "<<animState->poseEntriesSaid<<" poses_heard "<<animState->poseHeardN<<" poses_published "<<animState->poseShownN<<" poses_refused "<<animState->poseRefused<<" poses_mismatch "<<animState->poseMismatch<<" pose_puppets "<<animState->poseAttached.size()<<" pose_calls "<<mod::posehook::stats().calls.load()<<" pose_given "<<mod::posehook::stats().given.load()<<" pose_bad "<<mod::posehook::stats().bad.load()<<" pose_lost "<<mod::posehook::stats().lost.load()<<"\n";note(o.str().c_str());
            std::ostringstream h;h<<"ENEMYHIT said "<<hitStat.said<<" heard "<<hitStat.heard<<" applied "<<hitStat.applied<<" acked "<<hitStat.acked<<" dropped "<<hitStat.dropped
             <<" threat_said "<<hitStat.threatSaid<<" witnessed "<<hitStat.witnessed<<" downs "<<hitStat.downs<<" ups "<<hitStat.ups<<" ups_unsupported "<<hitStat.upsUnsupported<<" lab "<<hitStat.lab
             <<" replayed "<<hitStat.replayed<<" replay_failed "<<hitStat.replayFailed<<" native_said "<<hitStat.nativeSaid<<" pending "<<hitSend.size()<<" refused "<<hits->hitAdmit.counters().refused()<<" screened "<<hits->hitScreened<<" auth_refused "<<hits->authRefused<<" settling "<<hits->hitRecv.counters().settling<<" not_mine "<<hits->hitRecv.counters().notMine<<" duplicates "<<hits->hitRecv.counters().duplicates<<" "<<hits->hitApply.summary()<<"\n";note(h.str().c_str());}
    }
    // Where a copy goes: between the last two samples of its authority, one sample interval behind the newest.
    void Runtime::animPlaceAt(const AnimHeard& H,uint64_t now,std::array<double,3>& at,double& heading){
        heading=H.s.heading;at=H.s.at;
        if(H.two&&H.at>H.prevAt){const double t=std::clamp(double(now-H.at)/double(H.at-H.prevAt),0.0,1.0);
            for(int c=0;c<3;++c)at[size_t(c)]=H.prev.at[size_t(c)]+(H.s.at[size_t(c)]-H.prev.at[size_t(c)])*t;
            double d=std::remainder(H.s.heading-H.prev.heading,2*3.14159265358979);heading=H.prev.heading+d*t;}}
    void Runtime::enemyAnimFrame(){
        namespace ea=mod::enemyanim;
        if(sampler&&!wbt->wbtPuppetEntity.empty())wbtFrame(mod::nowMs());   // the world gazers' puppets: placed every frame
        if(!sampler)return;
        if(animState->animMine.empty()&&animState->animPuppets.empty()){if(!animState->poseAttached.empty())poseFrame(mod::nowMs());return;}   // only world gazers: their final poses still go out
        const uint64_t now=mod::nowMs();
        // Everything below writes through pointers the tick bound: nothing while the tick has not seen them lately (a
        // world that went), and each binding is read again below before it is used.
        if(!ea::fresh(now,animState->animTickedAt))return;
        for(auto& [mk,m]:animState->animMine)if(!animFrameBound(m.b,now)){m.b=AnimBind{};++animState->animRevoked;}
        // A record (48 bytes): its type at +0xd (0 bool, 1 float, 2 vec3, 3 vec4), its value at +0x20 (16 bytes).
        std::vector<ea::Record> raw;std::vector<uint8_t> block;
        auto readRaw=[&](const AnimBind& b)->bool{uint64_t slots=0;uint32_t n=0;
            if(!b.manager||!sampler->read(b.manager+0x50,&n,4)||n!=b.records||!sampler->read(b.manager+0x58,&slots,8)||!slots)return false;
            block.resize(size_t(n)*48);if(!sampler->read(slots,block.data(),block.size()))return false;
            raw.resize(n);for(uint32_t i=0;i<n;++i){raw[i].kind=ea::Kind(block[48*size_t(i)+0xd]);std::memcpy(raw[i].raw.data(),block.data()+48*size_t(i)+0x20,16);}
            return true;};
        for(auto& [mk,m]:animState->animMine)if(readRaw(m.b)){
            // Its attack (enemyattack.h): a Combat pulse this frame (the records found once per manager).
            if(m.attackManager!=m.b.manager){m.attackManager=m.b.manager;uint64_t slots=0;std::vector<std::string> names(raw.size());
                if(sampler->read(m.b.manager+0x58,&slots,8))for(size_t i=0;i<raw.size();++i){uint64_t p=0;char t[48]{};if(sampler->read(slots+48*i,&p,8)&&p&&sampler->read(p,t,sizeof t-1))names[i]=t;}
                m.attackAt=mod::enemyattack::attackRecords(names,mod::enemyattack::Set::Human);}
            {bool a=false;for(size_t i:m.attackAt)if(i<raw.size()){const auto& r=raw[i];
                if(r.kind==ea::Kind(0)&&r.raw[0])a=true;else if(r.kind==ea::Kind(1)){float f;std::memcpy(&f,r.raw.data(),4);if(std::isfinite(f)&&f!=0)a=true;}}
             m.attack.see(a,now);}
            for(size_t i=0;i<raw.size()&&i<m.b.skip.size();++i)if(m.b.skip[i])raw[i].raw={};m.gather.add(raw);}
        // The authority's shots this frame (the weapon update counts them, 0x2940a60) and the aim they flew at.
        for(auto& [mk,m]:animState->animMine)if(const uint64_t W=weaponState(m.b.weapon)){int32_t n=0;
            if(sampler->read(W+0x45c,&n,4)&&n>0&&n<64){m.shots+=uint32_t(n);uint32_t f=0;m.attack.see(true,now);   // a shot is an attack (enemyattack.h)
                m.shotAimed=sampler->read(W+0x450,&f,4)&&(f&0x40)&&sampler->read(W+0x390,m.shotAim.data(),16);}}
        poseFrame(now);
        if(animState->animPuppets.empty())return;
        // The setters AnimationManager_ExportedSet{Bool,Float,Vec3,Vec4}AnimationVariable (0x23971e0, 0x2397220, 0x2397260,
        // 0x23972c0): each starts `test rcx,rcx; je ..; movsxd rax,edx; lea rdx,[rax+rax*2]; shl rdx,4` (the je's offset aside).
        static constexpr std::array<uint64_t,4> Setters{mod::game::AnimationVariables::SetBool,mod::game::AnimationVariables::SetFloat,mod::game::AnimationVariables::SetVec3,mod::game::AnimationVariables::SetVec4};
        if(!animState->animSettersTried){animState->animSettersTried=true;animState->animSettersOk=true;
            animState->animSettersOk=mod::animpose::settersOk(*sampler);
            if(!animState->animSettersOk)note("ENEMYANIM the animation setters are not the pinned build's: puppets are placed, not animated\n");}
        using SetFloatFn=void(*)(uint64_t,int,float);using SetBoolFn=void(*)(uint64_t,int,bool);using SetVecFn=void(*)(uint64_t,int,const float*);
        auto setB=reinterpret_cast<SetBoolFn>(sampler->base+Setters[0]);auto setF=reinterpret_cast<SetFloatFn>(sampler->base+Setters[1]);
        auto setV3=reinterpret_cast<SetVecFn>(sampler->base+Setters[2]);auto setV4=reinterpret_cast<SetVecFn>(sampler->base+Setters[3]);
        for(auto& [mk,p]:animState->animPuppets){if(!animFrameBound(p,now)){p=AnimBind{};++animState->animRevoked;continue;}
            auto h=animState->animHeard.find(mk);if(h==animState->animHeard.end())continue;
            auto& H=h->second;if(now>H.at+AnimStaleMs){++animState->animStale;continue;}
            if(H.s.layout!=p.layout||H.s.records!=p.records){++animState->animMismatch;continue;}
#ifndef MUTANT_ENEMYANIM_NO_WRITE
            if(animState->animSettersOk&&animState->animWrites&&readRaw(p)){
                const auto ops=ea::plan(H.s,raw,!H.pulsed,&p.skip);H.pulsed=true;
                for(const auto& o:ops){if(!mod::puppet::liveAnimationControl(*sampler,p.manager,o.index))continue;
                    alignas(16) float v[4];std::memcpy(v,o.raw.data(),16);
                    if(o.op==ea::OpKind::Pulse)setB(p.manager,o.index,true);   // set now; the next frame's plan puts it back
                    else switch(o.kind){
                        case ea::Kind::Bool:setB(p.manager,o.index,uint8_t(o.raw[0])!=0);break;
                        case ea::Kind::Float:setF(p.manager,o.index,v[0]);break;
                        case ea::Kind::Vec3:setV3(p.manager,o.index,v);break;
                        case ea::Kind::Vec4:setV4(p.manager,o.index,v);break;}
                    ++animState->animOps;}}
#endif
            // The aim (a soldier's arms and gun): the authority's aim block into the puppet's asleep AI body, its weapon's target.
            if(animState->animWrites){static const auto poke=mod::mulegoal::nativePoke();
                for(const auto& b:H.s.blocks){
                    if(b.id==BlockAim&&p.aimBody&&b.bytes.size()==AimBlockBytes)poke(p.aimBody+AimBlock,b.bytes.data(),b.bytes.size());
                    else if(b.id==BlockAimType&&p.aimBody&&b.bytes.size()==8)poke(p.aimBody+AimType,b.bytes.data(),8);
                    else if(b.id==BlockAimFlags&&p.aimBody&&b.bytes.size()==1){uint8_t f=0;
                        if(sampler->read(p.aimBody+AimFlags,&f,1)){const uint8_t n=uint8_t((f&~AimFlagMask)|(b.bytes[0]&AimFlagMask));if(n!=f)poke(p.aimBody+AimFlags,&n,1);}}
                    else if(b.id==BlockWeapon&&p.weapon&&b.bytes.size()==WeaponTargetBytes)poke(p.weapon+WeaponTarget,b.bytes.data(),b.bytes.size());
                    else if(b.id==BlockEvents&&!H.shotsTaken)animState->animEventsReplayed+=mod::animmsg::replay(p.manager,mod::animmsg::decode(b.bytes));
                    else if(b.id==BlockShots&&b.bytes.size()==19&&!H.shotsTaken){auto& q=animState->animShots[mk];uint16_t n=0;std::memcpy(&n,b.bytes.data()+1,2);
                        q.pending=std::min<uint32_t>(q.pending+n,8);q.aimed=b.bytes[0]!=0;std::memcpy(q.aim.data(),b.bytes.data()+3,16);}
                    else continue;
                    ++animState->animBlocksWritten;}
                H.shotsTaken=true;
                // Fire: aim (vt+0x110 0x2bbef60), press (vt+0xf0 0x2bacf40) this frame, release (vt+0xf8 0x2bacf70) the next;
                // the component's own update fires (bullets, effects, recoil). Only while its weapon is equipped and loaded.
                auto sh=animState->animShots.find(mk);
                if(sh!=animState->animShots.end()&&p.weapon){auto& q=sh->second;uint64_t vt=0;
                    if(sampler->read(p.weapon,&vt,8)&&vt==sampler->base+0x3dba588){
                        using AimFn=void(*)(uint64_t,const float*);using PressFn=void(*)(uint64_t);
                        auto slot=[&](uint64_t off)->uint64_t{uint64_t f=0;return sampler->read(vt+off,&f,8)?f-sampler->base:0;};
                        const bool calls=slot(0x110)==0x2bbef60&&slot(0xf0)==0x2bacf40&&slot(0xf8)==0x2bacf70;
                        if(calls&&q.held){reinterpret_cast<PressFn>(sampler->base+0x2bacf70)(p.weapon);q.held=false;}
                        else if(calls&&q.pending){const uint64_t W=weaponState(p.weapon);uint32_t f=0;uint16_t kind=0;uint64_t ent=0;
                            const bool ready=W&&sampler->read(W+0x450,&f,4)&&(f&0x2)&&(f&0x8000000)&&sampler->read(W+0x12,&kind,2)&&kind!=0&&kind!=0x5d&&sampler->read(W+0x308,&ent,8)&&ent;
                            if(ready){alignas(16) float a[4];std::memcpy(a,q.aim.data(),16);a[3]=0;
                                if(q.aimed&&!(f&0x8))reinterpret_cast<AimFn>(sampler->base+0x2bbef60)(p.weapon,a);
                                reinterpret_cast<PressFn>(sampler->base+0x2bacf40)(p.weapon);q.held=true;--q.pending;++q.fired;++animState->animShotsFired;}
                            else{q.pending=0;++q.refused;++animState->animShotsRefused;}}}}}
            // The place: between the last two samples, one sample interval behind the newest.
            mod::enemyposes::Place place;double heading=0;animPlaceAt(H,now,place.position,heading);sepCopy(p.actor,place.position);   // enemy_separate: off the local Sam's body
            place.rotation=mod::enemyposes::upright(heading);
            if(leashTeleport&&leashTeleport(p.actor,place))++animState->animPlaces;}
    }
    void Runtime::runSpawnLine(const mod::spawnreg::Command& c){
        namespace sr=mod::spawnreg;
        auto news=[&](const std::string& refused){if(c.tag&&spawnNews.size()<16)spawnNews.push_back({"spawn",refused,*c.tag});};   // a job's spawn trap (tickJobs)
        if(!(config.puppetProbe&&!cargoCommand.empty())){note("SPAWNREG refused: needs puppet_probe (the lab's command files)\n");news("off here (the spawn registry needs puppet_probe)");return;}
        spawnRegSetup();
        if(c.verb==sr::Verb::Census){note(spawnFront.census().c_str());note(bossFront.census().c_str());return;}
        if(c.verb==sr::Verb::Despawn){
            std::string why;
            if(c.all)note(("SPAWNREG "+std::to_string(spawnFront.releaseAll())+" group(s) to release\n").c_str());
            else if(c.tag)note(("SPAWNREG "+std::to_string(spawnFront.releaseOwner(sr::ownerOfTag(*c.tag)))+" group(s) of tag "+std::to_string(*c.tag)+" to release\n").c_str());
            else note(spawnFront.release(*c.key,why)?"SPAWNREG release asked\n":("SPAWNREG release refused: "+why+"\n").c_str());
            tickSpawnReg(mod::nowMs());   // released in this frame, not the next tick's
            return;}
        // The point on the ground under it (groundz.h): the given height is only the hint, kept when nothing was hit.
        sr::Placement p=c.placement;
        if(p.options.get("ground")=="keep"){   // a trap's ground=keep: the given height, no ground cast
            if(!p.zGiven){note(("SPAWNREG spawn "+p.kind+" refused: ground=keep needs a height\n").c_str());news("ground=keep needs a height");return;}
            note(("SPAWNREG "+p.kind+" at "+std::to_string(p.at[0])+" "+std::to_string(p.at[1])+": the given height "+std::to_string(p.at[2])+" kept (ground=keep)\n").c_str());
            spotNudged({p.at[0],p.at[1],p.at[2]},"spawn "+p.kind,true);}
        else{const auto g=p.zGiven&&std::isfinite(p.at[2])?floorUnder(p.at[0],p.at[1],p.at[2]):groundUnder(p.at[0],p.at[1],std::nullopt);   // under a roof: its floor
         if(g.found){note(("SPAWNREG "+p.kind+" at "+std::to_string(p.at[0])+" "+std::to_string(p.at[1])+": ground "+std::to_string(g.z)+(p.zGiven?" (given "+std::to_string(p.at[2])+")":std::string())+", "+g.source+"\n").c_str());p.at[2]=g.z;}
         else if(!p.zGiven){note(("SPAWNREG spawn "+p.kind+" refused: no height given and "+g.source+"\n").c_str());news("no ground under the point");return;}
         else note(("SPAWNREG "+p.kind+" at "+std::to_string(p.at[0])+" "+std::to_string(p.at[1])+": the given height "+std::to_string(p.at[2])+" kept, "+g.source+"\n").c_str());
         // Under the ground, inside a rock or a wall (spotcheck.h): the nearest clear point near it, with a warning; never refused.
         const auto spot=spotNudged({p.at[0],p.at[1],p.at[2]},"spawn "+p.kind);p.at={spot[0],spot[1],spot[2]};}
        std::string why;const uint32_t key=spawnFront.place(p,why);
        if(!key){note(("SPAWNREG spawn "+p.kind+" refused: "+why+"\n").c_str());news(why);return;}
        news("");
        ++achPlaced;   // a boss or enemy placed by Strandbox, a job's trap or a lab command: the achievements rule taints the session
        if(p.kind=="hands"){regState->handsManagerBytes.reset();regState->handsCrowdBytes.reset();regState->handsWatchLines=0;}   // a fresh watch for its evidence
        std::ostringstream o;o<<"SPAWNREG queued group "<<key<<": "<<p.count<<" "<<p.kind<<" ("<<mod::spawnkinds::behaviourName(p.behaviour)
            <<", owner "<<p.owner<<"); `spawned` reads its progress, `despawn "<<key<<"` gives it back\n";note(o.str().c_str());
        tickSpawnReg(mod::nowMs());}
    void Runtime::paceSoldiers(const std::function<void(const std::string&)>& log){
        namespace hl=mod::humanload;
        try{if(!spawnerState->muleAtApi){spawnerState->muleAtApi=mod::muleat::native(*sampler);spawnerState->muleAtApi->ground=groundFn();}}catch(const std::exception& e){noteLimited("muleat-native",60000,std::string("MULEAT soldier pacing unavailable: ")+e.what());return;}
        for(const auto& load:humanLoads){
            if(!load.active||!load.complete||!load.resource||hl::family(load.kind)!=hl::Family::Soldier)continue;
            std::vector<uint64_t> actors;for(const auto& o:warriorMade.owned)if(o.resource==load.resource)actors.push_back(o.actor);
            if(actors.empty())continue;
            auto& p=regState->soldierPace[load.resource];
            try{p.first=mod::muleat::paceUnit(*sampler,load.resource,actors,spawnerState->muleAtApi->poke,p.first,p.second,log);}
            catch(const std::exception& e){log(std::string("SPAWNREG soldier pacing: ")+e.what()+"\n");}}
    }
    std::vector<std::pair<std::string,uint64_t>> Runtime::playerBodies(){
        std::vector<std::pair<std::string,uint64_t>> out;
        if(otherBodies)for(auto k:otherBodies->keys())if(auto e=otherBodies->entity(k)){std::ostringstream o;o<<"other "<<std::hex<<k;out.emplace_back(o.str(),e);}
        if(crowdBodies)for(auto k:crowdBodies->keys())if(auto e=crowdBodies->entity(k))out.emplace_back("crowd "+std::to_string(k),e);
        return out;}
    std::vector<uint64_t> Runtime::groupActors(uint32_t key,const mod::spawnreg::Group& g){
        std::vector<uint64_t> actors;const auto* k=mod::spawnkinds::find(g.p.kind);if(!k)return actors;
        if(k->family==mod::spawnreg::Family::Mule){auto m=regState->spawnMules.find(key);if(m!=regState->spawnMules.end())for(const auto& b:m->second.batches)for(const auto& o:b.actors)actors.push_back(o.actor);}
        else for(auto id:g.members)for(const auto& o:warriorMade.owned)if(o.id==id)actors.push_back(o.actor);
        return actors;}
    void Runtime::runAnimVars(){
        namespace mt=mod::actorlayout;namespace sr=mod::spawnreg;
        const auto anchor=anchorNow();
        if(!sampler||!anchor.entity||!anchor.pose.available){note("ANIMVARS refused: no porter\n");return;}
        const auto porter=anchor.pose.position;
        uint32_t best=0;double bestD=1e18;std::vector<uint64_t> actors;
        for(const auto& [key,g]:spawnReg.groups()){
            if(g.state!=sr::State::Alive||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
            auto as=groupActors(key,g);
            for(auto a:as){std::array<double,3> at{};if(a&&sampler->read(a+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0])){
                const double d=std::hypot(at[0]-porter[0],at[1]-porter[1]);if(d<bestD){bestD=d;best=key;actors=as;}break;}}}
        if(!best){note("ANIMVARS no live group of a walking kind\n");return;}
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        size_t lines=0;
        for(size_t j=0;j<actors.size()&&j<4;++j){
            const uint64_t e=mt::actorEntity(*sampler,actors[j]);if(!e)continue;
            uint32_t components=0;uint64_t list=0,manager=0;
            if(!sampler->read(e+mod::game::Entity::ComponentCount,&components,4)||components>4096||!q(e+mod::game::Entity::Components,list))continue;
            for(uint32_t i=0;i<components&&!manager;++i){uint64_t m=0,v=0,owner=0;if(q(list+8*i,m)&&q(m,v)&&v==animatorVtable&&q(m+0x48,owner)&&owner==e)manager=m;}
            uint32_t count=0;uint64_t slots=0;
            if(!manager||!sampler->read(manager+0x50,&count,4)||!count||count>4096||!q(manager+0x58,slots)){note(("ANIMVARS group "+std::to_string(best)+" member "+std::to_string(j)+" no animation manager\n").c_str());continue;}
            std::ostringstream o;o<<"ANIMVARS group "<<best<<" member "<<j<<" entity "<<mod::bosstrap::hexText(e)<<" manager "<<mod::bosstrap::hexText(manager)<<" vars "<<count<<"\n";
            for(uint32_t i=0;i<count;++i){uint64_t name=0;char text[48]{};float f=0;uint8_t b=0;
                if(!q(slots+48ull*i,name)||!sampler->read(name,text,sizeof text-1))continue;
                sampler->read(slots+48ull*i+0x20,&f,4);sampler->read(slots+48ull*i+0x20,&b,1);
                o<<"ANIMVARS m"<<j<<" "<<i<<" "<<text<<" f="<<f<<" b="<<unsigned(b)<<"\n";++lines;}
            note(o.str().c_str());}
        note(("ANIMVARS row=end group "+std::to_string(best)+" lines "+std::to_string(lines)+"\n").c_str());}
    void Runtime::runAnimSet(const std::string& name,char kind,float value,bool gameContext){
        namespace mt=mod::actorlayout;namespace sr=mod::spawnreg;
        const auto anchor=anchorNow();
        if(!gameContext){note("ANIMSET refused: not on the game thread\n");return;}
        if(!sampler||!anchor.entity||!anchor.pose.available){note("ANIMSET refused: no porter\n");return;}
        const auto porter=anchor.pose.position;uint32_t best=0;double bestD=1e18;std::vector<uint64_t> actors;
        for(const auto& [key,g]:spawnReg.groups()){
            if(g.state!=sr::State::Alive||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
            auto as=groupActors(key,g);
            for(auto a:as){std::array<double,3> at{};if(a&&sampler->read(a+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0])){
                const double d=std::hypot(at[0]-porter[0],at[1]-porter[1]);if(d<bestD){bestD=d;best=key;actors=as;}break;}}}
        if(!best){note("ANIMSET no live group of a walking kind\n");return;}
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        using SetFloatFn=void(*)(uint64_t,int,float);using SetBoolFn=void(*)(uint64_t,int,bool);
        auto setF=reinterpret_cast<SetFloatFn>(sampler->base+mod::game::AnimationVariables::SetFloat);auto setB=reinterpret_cast<SetBoolFn>(sampler->base+mod::game::AnimationVariables::SetBool);
        size_t done=0;
        for(auto a:actors){const uint64_t e=mt::actorEntity(*sampler,a);if(!e)continue;
            uint32_t components=0;uint64_t list=0,manager=0;
            if(!sampler->read(e+mod::game::Entity::ComponentCount,&components,4)||components>4096||!q(e+mod::game::Entity::Components,list))continue;
            for(uint32_t i=0;i<components&&!manager;++i){uint64_t m=0,v=0,owner=0;if(q(list+8*i,m)&&q(m,v)&&v==animatorVtable&&q(m+0x48,owner)&&owner==e)manager=m;}
            uint32_t count=0;uint64_t slots=0;if(!manager||!sampler->read(manager+0x50,&count,4)||!count||count>4096||!q(manager+0x58,slots))continue;
            int handle=-1;for(uint32_t i=0;i<count&&handle<0;++i){uint64_t nm=0;char text[48]{};if(q(slots+48ull*i,nm)&&sampler->read(nm,text,sizeof text-1)&&name==text)handle=int(i);}
            if(handle<0||!mod::puppet::liveAnimationControl(*sampler,manager,handle))continue;
            if(kind=='b')setB(manager,handle,value!=0);else setF(manager,handle,value);++done;}
        note(("ANIMSET "+name+" "+kind+" "+std::to_string(value)+" on "+std::to_string(done)+" of "+std::to_string(actors.size())+" member(s) of group "+std::to_string(best)+"\n").c_str());}
    // animcopy: the members' entities and animation managers (as animvars finds them), the name map, the per-frame copy.
    void Runtime::runAnimCopy(const std::string& args,bool gameContext){
        std::istringstream in(args);std::string a,b,c;in>>a>>b>>c;
        auto say=[this](const std::string& t){note(("ANIMCOPY "+t+"\n").c_str());};
        if(a=="off"||a.empty()){animCopy.on=false;std::ostringstream o;o<<"off after "<<animCopy.frames<<" frames, "<<animCopy.sets<<" sets, "<<animCopy.places<<" places, "<<animCopy.misses<<" misses";say(o.str());return;}
        if(!gameContext){say("refused: not on the game thread");return;}
        // a negative key counts back from the newest live group (-1 the newest, -2 the one before)
        std::vector<uint32_t> live;for(const auto& [key,g]:spawnReg.groups())if(g.state==mod::spawnreg::State::Alive)live.push_back(key);
        std::sort(live.begin(),live.end());
        auto keyOf=[&](const std::string& t)->uint32_t{const long v=std::strtol(t.c_str(),nullptr,10);
            if(v<0){const size_t back=size_t(-v);return back<=live.size()?live[live.size()-back]:0;}return uint32_t(v);};
        AnimCopy n;n.src=keyOf(a);n.dst=keyOf(b);
        if(!c.empty()&&c.find_first_not_of("-.0123456789")==std::string::npos)n.offset=std::strtod(c.c_str(),nullptr);
        {std::string d;in>>d;n.placeOnly=(d=="place"||c=="place");}
        if(!n.src||!n.dst||n.src==n.dst){say("usage: animcopy SRC DST [OFFSET_M] | animcopy off (registry group keys; -1 the newest live group, -2 the one before)");return;}
        n.on=true;animCopy=n;say("on: group "+std::to_string(n.src)+" -> group "+std::to_string(n.dst)+" offset "+std::to_string(n.offset)+" m"+(n.placeOnly?" (place only: no controls copied)":""));}
    std::optional<std::pair<double,double>> Runtime::poseDiff(uint64_t e1,uint64_t e2){
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        struct P{uint64_t joints=0;int32_t n=0;};
        auto rec=[&](uint64_t e)->std::optional<P>{uint64_t m=0,sk=0,b=0;int32_t k=0,n=0;
            if(!q(e+mod::game::Entity::Model,m)||!sampler->read(m+mod::game::SkinnedModel::PoseIndex,&k,4)||k<0||k>1||!q(m+mod::game::SkinnedModel::skeletonOf(k),sk)||!sampler->read(sk+mod::game::Skeleton::JointCount,&n,4)||n<=0||n>512||!q(m+mod::game::SkinnedModel::jointsOf(k),b))return std::nullopt;
            return P{b,n};};
        const auto a=rec(e1),b=rec(e2);if(!a||!b||a->n!=b->n)return std::nullopt;
        std::vector<float> x(size_t(a->n)*12),y(size_t(b->n)*12);
        if(!sampler->read(a->joints,x.data(),x.size()*4)||!sampler->read(b->joints,y.data(),y.size()*4))return std::nullopt;
        double sum=0,mx=0;unsigned used=0;
        for(int32_t j=0;j<a->n;++j){const float* u=&x[size_t(j)*12];const float* v=&y[size_t(j)*12];
            const double nu=std::sqrt(double(u[0])*u[0]+double(u[1])*u[1]+double(u[2])*u[2]+double(u[3])*u[3]),nv=std::sqrt(double(v[0])*v[0]+double(v[1])*v[1]+double(v[2])*v[2]+double(v[3])*v[3]);
            if(!(nu>0.5&&nu<1.5&&nv>0.5&&nv<1.5))continue;
            const double d=std::min(1.0,std::fabs((double(u[0])*v[0]+double(u[1])*v[1]+double(u[2])*v[2]+double(u[3])*v[3])/(nu*nv)));
            const double ang=2*std::acos(d)*180/3.14159265358979;sum+=ang;mx=std::max(mx,ang);++used;}
        if(!used)return std::nullopt;
        return std::make_pair(sum/used,mx);}
    void Runtime::tickAnimCopy(uint64_t now,bool gameContext){
        auto& k=animCopy;if(!k.on||!gameContext||!sampler)return;
        if(!k.srcE||!k.dstE)return;
        if(const auto d=poseDiff(k.srcE,k.dstE)){k.diffSum+=d->first;k.diffMaxSum+=d->second;++k.diffN;}
        if(now>=k.lastNote+1000){k.lastNote=now;std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"ANIMCOPY "<<k.frames<<" frames, "<<k.sets<<" sets, "<<k.places<<" places, "<<k.misses<<" misses";
            if(k.diffN)o<<", pose diff mean "<<k.diffSum/k.diffN<<" deg, max "<<k.diffMaxSum/k.diffN<<" deg over "<<k.diffN<<" samples";else o<<", pose diff unread";
            o<<(k.placeOnly?" (place only)":"")<<"\n";note(o.str().c_str());k.diffSum=k.diffMaxSum=0;k.diffN=0;}}
    // Every game frame on the game thread (mod_game_thread_frame): the copy and the placement.
    void Runtime::animCopyFrame(){
        namespace mt=mod::actorlayout;namespace sr=mod::spawnreg;namespace sp=mod::spawners;
        auto& k=animCopy;if(!k.on||!sampler)return;
        const uint64_t now=mod::nowMs();
        auto q=[&](uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&sampler->read(at,&v,8);};
        auto first=[&](uint32_t key)->uint64_t{auto g=spawnReg.groups().find(key);if(g==spawnReg.groups().end()||g->second.state!=sr::State::Alive)return 0;
            const auto as=groupActors(key,g->second);return as.empty()?0:as[0];};
        auto managerOf=[&](uint64_t e)->uint64_t{uint32_t components=0;uint64_t list=0;
            if(!e||!sampler->read(e+mod::game::Entity::ComponentCount,&components,4)||components>4096||!q(e+mod::game::Entity::Components,list))return 0;
            for(uint32_t i=0;i<components;++i){uint64_t m=0,v=0,owner=0;if(q(list+8*i,m)&&q(m,v)&&v==animatorVtable&&q(m+0x48,owner)&&owner==e)return m;}
            return 0;};
        auto stop=[&](const std::string& why){k.on=false;k.why=why;note(("ANIMCOPY stopped: "+why+"\n").c_str());};
        const uint64_t sa=first(k.src),da=first(k.dst);if(!sa||!da){stop("a group is not alive");return;}
        const uint64_t se=mt::actorEntity(*sampler,sa),de=mt::actorEntity(*sampler,da);
        if(!se||!de){++k.misses;return;}
        if(se!=k.srcE||de!=k.dstE){   // (re)bind: the managers and the name map
            k.srcE=se;k.dstE=de;k.srcM=managerOf(se);k.dstM=managerOf(de);k.map.clear();k.type.clear();
            uint32_t ns=0,nd=0;uint64_t ss=0,ds=0;
            if(!k.srcM||!k.dstM||!sampler->read(k.srcM+0x50,&ns,4)||!sampler->read(k.dstM+0x50,&nd,4)||!ns||!nd||ns>4096||nd>4096||!q(k.srcM+0x58,ss)||!q(k.dstM+0x58,ds)){stop("no animation manager");return;}
            auto names=[&](uint64_t slots,uint32_t n){std::vector<std::string> v(n);for(uint32_t i=0;i<n;++i){uint64_t nm=0;char t[48]{};if(q(slots+48ull*i,nm)&&sampler->read(nm,t,sizeof t-1))v[i]=t;}return v;};
            const auto sn=names(ss,ns),dn=names(ds,nd);std::map<std::string,int> at;for(uint32_t j=0;j<nd;++j)if(!dn[j].empty())at[dn[j]]=int(j);
            k.map.assign(ns,-1);k.type.assign(ns,0);unsigned matched=0;
            for(uint32_t i=0;i<ns;++i){auto f=at.find(sn[i]);if(f!=at.end()&&sn[i]!="Distance_To_Camera"&&sn[i]!="Teleported"){k.map[i]=f->second;++matched;}}
            note(("ANIMCOPY bound: src entity "+mod::bosstrap::hexText(se)+" "+std::to_string(ns)+" records, dst entity "+mod::bosstrap::hexText(de)+" "+std::to_string(nd)+", "+std::to_string(matched)+" matched\n").c_str());}
        uint64_t ss=0,ds=0;if(!q(k.srcM+0x58,ss)||!q(k.dstM+0x58,ds)){++k.misses;return;}
        using SetFloatFn=void(*)(uint64_t,int,float);using SetBoolFn=void(*)(uint64_t,int,bool);
        auto setF=reinterpret_cast<SetFloatFn>(sampler->base+mod::game::AnimationVariables::SetFloat);auto setB=reinterpret_cast<SetBoolFn>(sampler->base+mod::game::AnimationVariables::SetBool);
        for(size_t i=0;i<k.map.size()&&!k.placeOnly;++i){const int j=k.map[i];if(j<0)continue;
            uint32_t sv=0,dv=0;if(!sampler->read(ss+48ull*i+0x20,&sv,4)||!sampler->read(ds+48ull*uint64_t(j)+0x20,&dv,4))continue;
            // the type, learnt: raw 1 is a bool (a float 1.0 is 0x3f800000), any value other than 0/1 a float
            for(uint32_t v:{sv,dv}){if(v==1)k.type[i]=1;else if(v>1&&(v&0xffffff00u))k.type[i]=2;}
            const int8_t t=k.type[i];if(!t)continue;
            if(t==1){if(uint8_t(sv)==uint8_t(dv))continue;if(!mod::puppet::liveAnimationControl(*sampler,k.dstM,j))continue;setB(k.dstM,j,uint8_t(sv)!=0);}
            else{if(sv==dv)continue;if(!mod::puppet::liveAnimationControl(*sampler,k.dstM,j))continue;float f=0;std::memcpy(&f,&sv,4);setF(k.dstM,j,f);}
            ++k.sets;}
        // the place: SRC's, moved along x; SRC's rotation
        mod::enemyposes::Place p;uint8_t live=0;
        if(leashTeleport&&sampler->read(sa+sp::ActorLive,&live,1)&&live&&sampler->read(sa+sp::ActorPosition,p.position.data(),24)&&sampler->read(sa+0x40,p.rotation.data(),36)&&std::isfinite(p.position[0])){
            p.position[0]+=k.offset;if(leashTeleport(da,p))++k.places;else ++k.misses;}
        ++k.frames;(void)now;}
    mod::writewatch::Format Runtime::writeWatchFormat(){
        mod::writewatch::Format f;f.module=mod::writewatch::engine::module;
        if(!sampler)return f;
        if(!writeWatchImageSize){uint32_t pe=0,size=0;   // SizeOfImage from the image's own PE header
            if(sampler->read(sampler->base+0x3c,&pe,4)&&pe<0x1000&&sampler->read(sampler->base+pe+0x50,&size,4))writeWatchImageSize=size;}
        f.image=sampler->base.address();f.imageSize=writeWatchImageSize;return f;}
    std::optional<uint64_t> Runtime::writeWatchAddress(const mod::writewatch::Where& w,std::string& why){
        namespace ww=mod::writewatch;namespace sr=mod::spawnreg;namespace mt=mod::actorlayout;
        uint64_t start=0;
        switch(w.base){
        case ww::Base::Raw:start=w.value;break;
        case ww::Base::Image:start=sampler->base+w.value;break;
        case ww::Base::Porter:start=anchorNow().entity;if(!start){why="no porter";return std::nullopt;}break;
        case ww::Base::Member:{
            const auto& gs=spawnReg.groups();uint32_t key=w.group;
            if(w.last){key=ww::newestLive(gs,[](const sr::Group& x){return x.state==sr::State::Alive;});
                if(!key){why="no live registry group";return std::nullopt;}}
            auto g=gs.find(key);
            if(g==gs.end()||g->second.state!=sr::State::Alive){why="group "+std::to_string(key)+" is not a live registry group";return std::nullopt;}
            std::optional<mod::bossstate::Snapshot> snap;
#ifndef MOD_FAKE_NETWORK
            try{snap=mod::bossstate::read(*sampler,anchorNow().entity);}catch(const std::exception& e){noteLimited("bossstate-read",30000,std::string("BOSSSTATE read failed (the actors are not seen this tick): ")+e.what());}
#endif
            const auto places=memberPlaces(key,g->second,snap);
            if(w.member>=places.size()||!places[w.member].first){why="group "+std::to_string(key)+" "+g->second.p.kind+" has no member "+std::to_string(w.member)+" with an actor ("+std::to_string(places.size())+" listed)";return std::nullopt;}
            const uint64_t actor=places[w.member].first;
            if(!w.entity){start=actor;break;}
            const auto* k=mod::spawnkinds::find(g->second.p.kind);
            if(k&&k->family==sr::Family::Boss){if(snap)for(const auto& a:snap->actors)if(a.address==actor)start=a.entity;}
            else start=mt::actorEntity(*sampler,actor);
            if(!start){why="member "+std::to_string(w.member)+" of group "+std::to_string(key)+" has no entity (not realized)";return std::nullopt;}
            break;}
        case ww::Base::Body:{
            const auto anchor=anchorNow();
            if(w.index==0){start=anchor.entity;if(!start){why="no porter";return std::nullopt;}break;}
            // The other-player bodies, nearest the porter first (a body whose place does not read last).
            std::array<double,3> porter{0,0,0};if(anchor.pose.available)porter={anchor.pose.position[0],anchor.pose.position[1],anchor.pose.position[2]};
            std::vector<std::pair<double,uint64_t>> bodies;
            for(const auto& body:playerBodies()){const uint64_t e=body.second;std::array<double,3> at{};
                const bool known=sampler->read(e+mod::game::Entity::Position,at.data(),24)&&std::isfinite(at[0])&&std::isfinite(at[1])&&std::isfinite(at[2]);
                bodies.push_back({known?std::hypot(at[0]-porter[0],at[1]-porter[1],at[2]-porter[2]):1e18,e});}
            std::stable_sort(bodies.begin(),bodies.end(),[](const auto& a,const auto& b){return a.first<b.first;});
            if(w.index>bodies.size()){why="no body "+std::to_string(w.index)+" ("+std::to_string(bodies.size())+" other-player bodies)";return std::nullopt;}
            start=bodies[w.index-1].second;break;}
        case ww::Base::Gazer:case ww::Base::Hunter:{
            if(!cache.available){why="the porter's place is unknown";return std::nullopt;}
            const std::array<double,3> porter{cache.local.position[0],cache.local.position[2],cache.local.position[1]};   // presence axes to the game's
            const auto v=ww::gazers(*sampler,porter,w.base==ww::Base::Hunter);
            if(w.index>=v.size()){why="no "+std::string(w.base==ww::Base::Hunter?"hunting":"resting")+" gazer "+std::to_string(w.index)+" ("+std::to_string(v.size())+" live)";return std::nullopt;}
            start=v[w.index].actor;
            note(("WATCH "+std::string(w.base==ww::Base::Hunter?"hunter ":"gazer ")+std::to_string(w.index)+": actor "+mod::bosstrap::hexText(start)+" state "+std::to_string(v[w.index].state)+" at "+std::to_string(int(v[w.index].distance))+" m\n").c_str());
            break;}
        case ww::Base::Hit:{
            const auto r=writeWatch.reg(w.index,w.reg,&why);
            if(!r)return std::nullopt;
            start=*r;break;}
        }
        return ww::follow(start,w.steps,[this](uint64_t at,uint64_t& v){return sampler->read(at,&v,8);},why);
    }
    void Runtime::writeWatchCleared(unsigned slot,const std::string& why){
        note(("WATCH slot "+std::to_string(slot)+" cleared ("+why+"): its table follows\n").c_str());
        for(const auto& l:writeWatch.report(slot,writeWatchFormat()))note((l+"\n").c_str());}
    void Runtime::runWriteWatch(const mod::writewatch::Command& c){
        namespace ww=mod::writewatch;
        if(!c.error.empty()){note(("WATCH refused: "+c.error+"\n").c_str());return;}
        if(c.verb==ww::Verb::Report){for(const auto& l:writeWatch.report(c.slot,writeWatchFormat()))note((l+"\n").c_str());return;}
        if(c.verb==ww::Verb::List){for(const auto& l:writeWatch.list(mod::nowMs(),ww::engine::status()))note((l+"\n").c_str());return;}
        if(c.verb==ww::Verb::Off){const auto v=writeWatch.off(c.slot);
            if(v.empty()){note("WATCH off: nothing armed\n");return;}
            ww::engine::want(writeWatch.desired());for(auto i:v)writeWatchCleared(i,"off");return;}
        ww::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();
#ifdef COOP_RELEASE
        g.release=true;
#endif
        g.engine=ww::engine::available(g.engineWhy);
        if(auto why=ww::refusal(g);!why.empty()){note(("WATCH refused: "+why+"\n").c_str());return;}
        if(!sampler){note("WATCH refused: no reader\n");return;}
        std::string why;const auto at=writeWatchAddress(c.arm.where,why);
        if(!at){note(("WATCH refused: "+c.arm.where.text+": "+why+"\n").c_str());return;}
        if(auto bad=ww::check(*at,c.arm.len,c.arm.type);!bad.empty()){note(("WATCH refused: "+c.arm.where.text+" = "+mod::bosstrap::hexText(*at)+": "+bad+"\n").c_str());return;}
        uint64_t value=0;
        if(!sampler->read(*at,&value,c.arm.len)){note(("WATCH refused: "+c.arm.where.text+" = "+mod::bosstrap::hexText(*at)+" is unreadable\n").c_str());return;}
        const auto r=writeWatch.arm(c.arm,*at,value,mod::nowMs(),c.arm.where.text);
        if(!r.slot){note(("WATCH refused: "+r.why+"\n").c_str());return;}
        ww::engine::want(writeWatch.desired());
        std::ostringstream o;o<<"WATCH slot "<<*r.slot<<" armed: "<<c.arm.where.text<<" = "<<ww::where(*at,writeWatchFormat())<<" ("<<mod::bosstrap::hexText(*at)<<") len "<<c.arm.len
            <<" "<<ww::typeName(c.arm.type)<<" value "<<mod::bosstrap::hexText(value)<<" for "<<c.arm.secs<<" s or "<<c.arm.hits<<" hits; every thread within "<<ww::SweepMs<<" ms\n";
        note(o.str().c_str());
    }
    void Runtime::tickWriteWatch(uint64_t now){
        namespace ww=mod::writewatch;
        if(now<writeWatchAt)return;writeWatchAt=now+ww::NewLinesEveryMs;
        for(const auto& l:writeWatch.fresh(writeWatchFormat()))note((l+"\n").c_str());
        const auto gone=writeWatch.expire(now);
        if(!gone.empty()){ww::engine::want(writeWatch.desired());for(const auto& [slot,why]:gone)writeWatchCleared(slot,why);}
        const auto s=ww::engine::status();
        if(s.applied&&s.applied!=writeWatchTold&&s.applied==writeWatch.desired().generation){writeWatchTold=s.applied;
            std::ostringstream o;o<<"WATCH registers "<<(writeWatch.any()?"set":"cleared")<<" on "<<s.threads<<" threads (generation "<<s.applied<<", failed "<<s.failed<<", foreign "<<s.foreign<<")\n";note(o.str().c_str());}
        if(writeWatchRunning&&!s.running)note("WATCH handler removed: no debug register of ours is left on any thread\n");
        writeWatchRunning=s.running;
    }
    double Runtime::processMb(){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        PROCESS_MEMORY_COUNTERS_EX m{};if(K32GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),sizeof m))return double(m.PrivateUsage)/1048576.0;
#endif
        return 0;}
    bool Runtime::bodiesKept(const mod::spawnreg::Group& g,uint64_t now){
        return g.state==mod::spawnreg::State::Gone&&g.byLife&&g.fellAt&&now<g.fellAt+mod::spawnreg::BodyMs;}
    void Runtime::tickSpawnReg(uint64_t now){
#ifndef MOD_FAKE_NETWORK
        if(sampler)tickSpawnMode(now);
#endif
        if(!regState->spawnRegReady)return;
        mod::spawnreg::Look look;
#ifdef MOD_FAKE_NETWORK
        look={true,1,1};
#else
        if(!sampler)return;
        const auto l=spawnLook();look.loaded=l.loaded&&l.inWorld;look.porter=l.porter;
        {const auto going=worldGoing();look.gameOver=going.first;look.loading=going.second;}
        sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&look.manager,8);
        {const auto anchor=anchorNow();if(anchor.pose.available){look.porterKnown=true;look.porterAt=mod::puppet::transform(anchor.pose).position;}}   // until.far
        auto log=[this](const std::string& row){note(row.c_str());};
        {uint64_t worldReg=0;sampler->read(sampler->base+mod::patrolpath::WorldRegistrySlot,&worldReg,8);
         if(regState->patrolPaths.world(worldReg,look.manager,look.porter,look.loaded&&!look.gameOver&&!look.loading,log))regState->patrolVisits.clear();}
        // One weapon slot round for every paced pool this tick: the registry's MULE groups and its soldiers.
        if(spawnReg.busy()||!regState->spawnMules.empty())ensureWeaponSlots();
        trimWeaponSlots(now);
        mod::muleat::slotRound(*sampler);
        struct RoundEnd{~RoundEnd(){mod::muleat::slotRoundEnd();}} roundEnd;
        paceSoldiers(log);
        // The groups' own spawners: each MULE group's stream finished, each BT group's rain renewed; a group the registry
        // no longer holds (another world, refused) has what is left given back by its own State or Holder.
        if(spawnerState->muleAtApi)for(auto it=regState->spawnMules.begin();it!=regState->spawnMules.end();){
            auto gate=muleAtGate(true);gate.lab=false;
            try{mod::muleat::tick(*sampler,gate,*spawnerState->muleAtApi,it->second,log);}catch(const std::exception& e){note((std::string("SPAWNREG MULEs: ")+e.what()+"\n").c_str());}
            const auto g=spawnReg.groups().find(it->first);
            const bool held=g!=spawnReg.groups().end()&&(g->second.state==mod::spawnreg::State::Placing||g->second.state==mod::spawnreg::State::Alive||g->second.state==mod::spawnreg::State::Releasing
                ||bodiesKept(g->second,now));
            const auto asked=regState->muleAsked.find(it->first);
            if(!held&&!it->second.pending&&gate.loaded&&(asked==regState->muleAsked.end()||now>=asked->second.first)){
                if(regState->patrolApi&&regState->patrolPaths.forGroup(it->first))regState->patrolPaths.detachGroup(*sampler,it->first,patrolGate(true),*regState->patrolApi,log);
                if(mod::muleat::release(*sampler,gate,*spawnerState->muleAtApi,it->second,log)&&mod::muleat::drop(*sampler,gate,*spawnerState->muleAtApi,it->second,log)){
                    if(regState->patrolApi&&regState->patrolPaths.forGroup(it->first))regState->patrolPaths.teardownGroup(*sampler,sampler->base,it->first,patrolGate(true),*regState->patrolApi,log);
                    regState->muleAsked.erase(it->first);it=regState->spawnMules.erase(it);continue;}
                auto& again=regState->muleAsked[it->first];again.second=std::min<uint64_t>(again.second?again.second*2:250,30000);again.first=now+again.second;}   // refused: asked again, ever more seldom
            ++it;}
        for(auto it=regState->spawnBts.begin();it!=regState->spawnBts.end();){
            auto gate=btAreasGate(true);gate.lab=false;gate.job=true;const uint64_t porter=anchorNow().entity;
            it->second.tick(*sampler,porter,now,gate,btAreasAdapter(),log);
            const auto g=spawnReg.groups().find(it->first);
            const bool held=g!=spawnReg.groups().end()&&(g->second.state==mod::spawnreg::State::Placing||g->second.state==mod::spawnreg::State::Alive||g->second.state==mod::spawnreg::State::Releasing
                ||bodiesKept(g->second,now));
            if(!held&&it->second.releaseAll(*sampler,porter,now,gate,btAreasAdapter(),log)&&it->second.drop(*sampler,porter,now,gate,btAreasAdapter(),log)){it=regState->spawnBts.erase(it);continue;}
            ++it;}
#endif
        try{spawnFront.step(look,now);}catch(const std::exception& e){note((std::string("SPAWNREG step unavailable: ")+e.what()+"\n").c_str());}
#ifndef MOD_FAKE_NETWORK
        // Tear down any mod-owned patrol path whose group has ended (despawn, until.*, beaten, job end, refused).
        if(regState->patrolApi)for(uint32_t pk:regState->patrolPaths.groupKeys()){
            const auto g=spawnReg.groups().find(pk);
            const bool held=g!=spawnReg.groups().end()&&(g->second.state==mod::spawnreg::State::Placing||g->second.state==mod::spawnreg::State::Alive||g->second.state==mod::spawnreg::State::Releasing
                ||bodiesKept(g->second,now));   // its members still in the world: their path stays until they are given back
            if(!held)regState->patrolPaths.teardownGroup(*sampler,sampler->base,pk,patrolGate(true),*regState->patrolApi,log);}
#endif
        mstateTick(now);   // the live matrix's timings and mreset (mstate_glue.inc)
        tarStructsTick(now);   // structures spared in boss traps' tar (tarstructs_glue.inc)
        steer->ownLoading=!look.loaded||look.gameOver||look.loading;   // this game's Sam cannot be fought (ownAble)
#ifndef MOD_FAKE_NETWORK
        if(look.loaded&&!look.gameOver&&!look.loading){leashGroups(now);tickPuppets(now);}
        // The hands' evidence (live hd2/hg7: a crowd was kept at H+0x158 and never showed, H+0x140 stayed 0): while a hands
        // group lives, the hunter manager (0x200 bytes) and the object it keeps (0x200 bytes) read twice a second, what
        // changed logged, at most HandsWatchLines lines.
        if(now>=regState->handsWatchAt&&regState->handsWatchLines<HandsWatchLines){regState->handsWatchAt=now+500;bool live=false;
            for(const auto& [key,g]:spawnReg.groups())live=live||(g.p.kind=="hands"&&(g.state==mod::spawnreg::State::Alive||g.state==mod::spawnreg::State::Placing));
            uint64_t H=0;if(live&&sampler->read(sampler->base+mod::btareas::HunterManagerSlot,&H,8)&&H){
                auto watchBytes=[&](mod::spawnreg::ByteWatch& bw,uint64_t at,const char* what){
                    std::vector<uint8_t> bytes(0x200);if(!at||!sampler->read(at,bytes.data(),bytes.size()))return;
                    const auto d=bw.step(bytes);if(d.empty())return;++regState->handsWatchLines;note(("HANDS "+std::string(what)+" "+mod::bosstrap::hexText(at)+": "+d+"\n").c_str());};
                watchBytes(regState->handsManagerBytes,H,"hunter manager");
                watchBytes(regState->handsCrowdBytes,mod::btareas::huntersHeld(*sampler),"crowd object");}}
#endif
    }
    mod::mstate::Member Runtime::mstateMember(uint32_t key,const mod::spawnreg::Group& g,size_t i,const std::optional<mod::spawnreg::Vec3>& porter,uint64_t porterObject,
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
            auto st=spawnerState->optStates.find(uint32_t(id));
            if(st!=spawnerState->optStates.end()){m.aware=st->second.asleep?(st->second.woken?"woken":"calm"):"normal";}else m.aware="normal";
            if(boss.entity){std::string why;
                if(boss.kind==ba::Kind::Titan){const uint64_t c=ba::componentOf(*sampler,boss.entity,ba::TitanDamageType,why);const auto now=c?f32(c+ba::TitanScale):std::nullopt;
                    const bool changed=st!=spawnerState->optStates.end()&&st->second.scale0>0;m.lifePct=ms::ratioPct(changed?std::optional<double>(st->second.scale0):now,now);}
                else{const uint64_t c=ba::componentOf(*sampler,boss.entity,ba::BaseComponentType,why);uint64_t P=0;
                    if(c&&sampler->read(c+ba::CompParam,&P,8)&&P){
                        const uint64_t from=st!=spawnerState->optStates.end()&&st->second.param==P&&st->second.from?st->second.from:P;
                        m.lifePct=ms::ratioPct(f32(P+ba::ParamMaxLife),f32(from+ba::ParamMaxLife));
                        uint8_t off=0;if(sampler->read(P+ba::ParamWeatherOff,&off,1))m.weatherOff=double(off);
                        m.encounter=f32(P+ba::ParamActive);}}
                if(boss.kind==ba::Kind::Whale){const uint64_t W=ba::whaleComponent(*sampler,boss.entity,why);uint8_t dv=0,fl=0;
                    if(W&&sampler->read(W+0x154,&dv,1))m.dive=double(dv);
                    if(W&&sampler->read(W+0x157,&fl,1))m.fly=double(fl);}}
            return m;}
        uint64_t resource=0;   // a MULE-class member's unit resource (its MuleType at +0x58, GetMuleType 0x2aac870)
        if(k->family==sr::Family::Mule){auto s=regState->spawnMules.find(key);if(s!=regState->spawnMules.end())for(const auto& b:s->second.batches)for(const auto& o:b.actors)if(uint64_t(o.id)==id){actor=o.actor;resource=b.resource;}}
        else if(k->family==sr::Family::Human){
            auto take=[&](const auto& owned){for(const auto& o:owned)if(uint64_t(o.id)==id)actor=o.actor;};
            if(g.p.kind.rfind("soldier",0)==0){for(const auto& o:warriorMade.owned)if(uint64_t(o.id)==id){actor=o.actor;resource=o.resource;}}else if(g.p.kind=="higgs")take(higgsMade.owned);
            else if(g.p.kind.rfind("cliff",0)==0)take(cliffMade.owned);else take(actorMade.owned);}
        else if(g.p.kind=="hands")actor=id;
        else if(g.p.kind=="btarea"){auto s=regState->spawnBts.find(key);m.alive=s!=regState->spawnBts.end()&&s->second.areaActive();m.at=g.p.at;m.state=m.alive?"alive":"gone";return m;}
        else{auto s=regState->spawnBts.find(key);if(s!=regState->spawnBts.end())for(const auto& o:s->second.owned())if(uint64_t(o.id)==id)actor=o.actor;}
        m.at=actorAt(actor);m.alive=m.at.has_value();m.state=m.alive?"alive":actor?"not_live":"released";
        if(!actor)return m;
        if(g.p.kind=="gazer"||g.p.kind=="jellyfish"){m.life=f32(actor+sr::GazerLife);return m;}
        if(!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))return m;
        // The walking kinds (MULE-class): life from the unit config, speed from the ground movement, native patrol path + node, the mod's walker state.
        {uint8_t t=0;if(resource&&sampler->read(resource+sp::ResourceCatcherType,&t,1))m.muleType=int64_t(t);}
        {const auto mp=mod::patrolpath::readMemberPatrol(*sampler,sampler->base,actor);
         if(const auto lbl=regState->patrolPaths.ownerLabel(mp))m.path=*lbl;
         if(mp.node)m.node=int64_t(*mp.node);}
        if(const auto v=regState->patrolVisits.visited(actor))m.visited=*v;   // the game's patrol and the steering, each node once
        uint64_t cfg=0;
        {uint32_t st=0,fl=0;if(sampler->read(actor+sr::life::MuleState,&st,4)&&sampler->read(actor+sr::life::MuleFlags,&fl,4))m.cond=st==5?"gone":mod::enemyhit::conditionName(mod::enemies::condition(st,fl));}
        if(sampler->read(actor+sr::ActorUnitConfig,&cfg,8)&&cfg){m.life=f32(actor+sr::ActorLife);m.lifeFull=f32(cfg+sr::ConfigMaxLife);
            auto t=regState->walkTold.find(key);const uint64_t from=t!=regState->walkTold.end()&&t->second.config&&uint64_t(t->second.config)==cfg&&t->second.from?t->second.from:cfg;
            m.lifePct=ms::ratioPct(m.lifeFull,f32(from+sr::ConfigMaxLife));}
        {uint64_t weak=0;int32_t n=0;uint64_t comps=0;
         if(sampler->read(actor+mg::ActorEntity,&weak,8)&&weak>mg::EntityBias){const uint64_t e=weak-mg::EntityBias;
             if(sampler->read(e+mg::ComponentCount,&n,4)&&n>0&&n<=int32_t(mg::MaxComponents)&&sampler->read(e+mg::ComponentArray,&comps,8)&&comps)
                 for(int32_t c=0;c<n;++c){uint64_t comp=0,vt=0;
                     if(!sampler->read(comps+8*uint64_t(c),&comp,8)||!comp||!sampler->read(comp,&vt,8)||vt!=sampler->base+sr::GroundMovementVtable)continue;
                     if(const auto s=f32(comp+sr::MoveScale))m.speedPct=*s*100.0;
                     break;}}}
        {const auto mind=mod::actorlayout::aiState(*sampler,sampler->base,mod::actorlayout::actorEntity(*sampler,actor));
         if(mind.alert)m.aiAlert=*mind.alert;
         if(mind.wanted)m.aiWanted=*mind.wanted;
         if(mind.target)m.aiTarget=!*mind.target?"none":porterObject&&*mind.target==porterObject?"porter":"other";}
        const bool ownsPath=regState->patrolPaths.forGroup(key)!=nullptr;
        auto w=walkers.find(key);
        if(w!=walkers.end()){for(const auto& x:w->second)if(x.actor==actor){
                const std::string aware=g.p.options.get("target")=="none"?std::string("calm"):g.p.options.get("aware");
                m.aware=x.asleep?"calm":x.aware&&aware=="alert"?"alert":x.aware&&aware=="calm"?"woken":"normal";
                if(x.steering&&!x.patrol.nodes.empty())m.steer=int64_t(x.patrol.next);   // only while the forced destination drives it
                m.patrol=ms::patrolOf(ownsPath,x.nativeStalled,!regState->patrolPaths.fallbackReason(key).empty(),x.leashed,x.engaged);
                m.held=g.p.behaviour==sr::Behaviour::Hold&&!x.engaged&&(ownsPath||!x.patrol.nodes.empty())?1:0;
                m.walks=int64_t(x.nudges);m.forced=int64_t(x.forced);m.puts=int64_t(x.puts);
                if(syncAuthority(g)){m.puppet=x.puppet?1:0;m.puppetSteps=int64_t(x.puppetSteps);
                    for(size_t i=0;i<w->second.size();++i)if(&w->second[i]==&x)if(const auto mk=trapMemberKey(key,i))if(const auto* e=trapAuth.find(*mk)){
                        m.auth=int64_t(e->player);m.authEpoch=e->epoch;m.authMine=e->player==config.playerId?1:0;
                        if(const auto v=engageView(*mk)){m.engaged=v->engaged;m.noticed=v->noticed;m.suspicion=v->suspicion;}}}}}
        else{m.aware="normal";if(ownsPath&&g.p.behaviour==sr::Behaviour::Hold)m.held=1;
            m.patrol=ms::patrolOf(ownsPath,false,!regState->patrolPaths.fallbackReason(key).empty());}
#else
        (void)snap;(void)porter;
#endif
        return m;}
#ifndef MOD_FAKE_NETWORK
    bool Runtime::ensurePatrolApi(){
        if(regState->patrolApi)return true;
        if(regState->patrolTried||!sampler)return false;
        regState->patrolTried=true;
        try{regState->patrolApi=mod::patrolpath::native(*sampler);return true;}
        catch(const std::exception& e){regState->patrolUnavailable=e.what();note(("PATROLPATH unavailable: "+regState->patrolUnavailable+"\n").c_str());return false;}}
#endif
    bool Runtime::arenaAnyFight() const {for(auto& t:arena->arenaTraps)if(t.phase()==mod::bosstrap::Phase::Fighting||t.fightMine())return true;return false;}
    uint32_t Runtime::arenaFightId(size_t i) const {
        if(arena->arenaKey[i]){auto it=spawnMade.fights.find(*arena->arenaKey[i]);return it==spawnMade.fights.end()?mod::spawners::NoActor:it->second.fight.id&mod::spawners::NoActor;}
        return spawnMade.fight?spawnMade.fight->id&mod::spawners::NoActor:mod::spawners::NoActor;}
    std::string Runtime::arenaStatusJson(){
        std::ostringstream o;
        const size_t shown=arena->arenaTraps[0].active()||!arena->arenaTraps[1].active()?0:1;   // the active driver (the titan's first)
        o<<",\"arena_trap\":"<<arena->arenaTraps[shown].statusJson()<<",\"arena_traps\":["<<arena->arenaTraps[0].statusJson()<<","<<arena->arenaTraps[1].statusJson()<<"]";
#ifdef MOD_FAKE_NETWORK
        o<<",\"fake_arena\":"<<arena->fakeArenas[shown].json()<<",\"fake_arenas\":["<<arena->fakeArenas[0].json()<<","<<arena->fakeArenas[1].json()<<"]";
#endif
        return o.str();}
#ifdef MOD_FAKE_NETWORK
    mod::bosstrap::Sandbox& Runtime::fakeArena(size_t i){return arena->fakeArenas[i];}
#endif
    uint32_t Runtime::mstatePresent(const mod::spawnreg::Group& g){
        const auto* k=mod::spawnkinds::find(g.p.kind);if(!k||k->family!=mod::spawnreg::Family::Boss)return 0;
        uint32_t n=0;namespace ba=mod::bossapi;
        for(auto m:g.members){auto b=bosses.bosses().find(uint32_t(m));if(b!=bosses.bosses().end()&&b->second.state!=ba::State::Gone&&b->second.state!=ba::State::Refused)++n;}
        return n;}
    size_t Runtime::mstateLoaded(){
        size_t in=0;for(const auto& name:regState->spawnModeKinds){if(const auto b=mod::bossapi::kindNamed(name))in+=bosses.loaded(*b);else in+=spawnReg.loaded(name);}return in;}
    uint32_t Runtime::mstateHumans(const mod::spawnreg::Group& g){
        const auto k=mod::humanload::kindNamed(g.p.kind);if(!k)return 0;namespace hl=mod::humanload;using mod::spawnreg::stillOwned;
        const auto f=hl::family(*k);
        return f==hl::Family::Soldier?stillOwned(warriorMade.owned,g.members):f==hl::Family::Higgs?stillOwned(higgsMade.owned,g.members)
            :f==hl::Family::Cliff?stillOwned(cliffMade.owned,g.members):stillOwned(actorMade.owned,g.members);}
    std::vector<mod::bossapi::Vec3> Runtime::mstatePoints(){
        std::vector<mod::bossapi::Vec3> v;
        for(const auto& [k,g]:spawnReg.groups()){if(k<regState->mstateRowFrom)continue;v.push_back(g.p.at);
            for(size_t i=0;i<g.p.count&&i<64;++i)v.push_back(mod::mstate::homeOf(g.p,i));}
        return v;}
    mod::mstate::Census Runtime::mstateCensus(uint64_t now){
        namespace sr=mod::spawnreg;mod::mstate::Census c;
        for(const auto& [k,g]:spawnReg.groups()){
            if(g.state==sr::State::Queued||g.state==sr::State::Placing||g.state==sr::State::Alive||g.state==sr::State::Releasing)++c.groups;
            c.bosses+=mstatePresent(g);
            if(k>=regState->mstateRowFrom)c.humans+=mstateHumans(g);}
        c.mules=regState->spawnMules.size();c.bts=regState->spawnBts.size();c.drops=spawnerState->pendingDrops.size();c.paths=regState->patrolPaths.count();
#ifndef MOD_FAKE_NETWORK
        if(!sampler){c.world=false;return c;}
        {const auto l=spawnLook();const auto going=worldGoing();c.world=l.loaded&&l.inWorld&&l.porter&&!going.first&&!going.second;}
        if(c.world){auto centres=spawnerState->placedSpheres.centres(now);for(const auto& p:mstatePoints())centres.push_back(p);
            if(const size_t k=mod::bossapi::removeSpheresAt(*sampler,centres,[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);}))
                note(("MRESET took out "+std::to_string(k)+" cleared sphere(s) at the row's points\n").c_str());
            for(const auto& s:mod::spawners::clearedSpheres(*sampler,sampler->base))
                for(const auto& p:centres)if(std::hypot(double(s[0])-p[0],double(s[1])-p[1])<=mod::bossapi::SphereNear){++c.spheres;break;}}
#else
        (void)now;
#endif
        return c;}
    void Runtime::mstateTick(uint64_t now){
#ifndef MOD_FAKE_NETWORK
        if(sampler){const uint64_t porter=anchorNow().entity;std::optional<bool> caught;
            if(porter){const auto v=mod::vitals::read(*sampler,porter);if(v.known)caught=v.caught;}
            regState->porterWatch.observe(caught,worldGoing().first,now);
            for(const auto& [key,g]:spawnReg.groups()){
                if(g.state!=mod::spawnreg::State::Alive||!mod::trapopts::listed(mod::trapopts::Walking,g.p.kind))continue;
                for(uint64_t a:groupActors(key,g)){
                    const auto mp=mod::patrolpath::readMemberPatrol(*sampler,sampler->base,a);
                    if(mp.activePath&&mp.node&&regState->patrolPaths.isOurs(mp.activePath))regState->patrolVisits.observe(a,*mp.node);}}}
#endif
        // Nodes reached by the forced-destination steering are counted where it advances (leashGroups, patrolVisits.steered).
        regState->mstateTimes.observe(spawnReg.groups(),now,[this](const mod::spawnreg::Group& g){return mstatePresent(g);});
        regState->mstateTimes.mode(regState->spawnModeOn,regState->spawnModeAt,mstateLoaded(),regState->spawnModeKinds.size(),now);
        if(!regState->mstateReset.active()||now<regState->mstateAt)return;
        regState->mstateAt=now+250;
        if(auto line=regState->mstateReset.step(mstateCensus(now),now))note((*line+"\n").c_str());}
    void Runtime::runMReset(uint64_t timeoutMs){
        if(!(config.puppetProbe&&!cargoCommand.empty())){note("MRESET refused: needs puppet_probe (the lab's command files)\n");return;}
        spawnRegSetup();const uint64_t now=mod::nowMs();
        regState->mstateRowFrom=regState->mstateReset.firstKey();   // the last row's groups: their spheres and actors are what is checked
        const uint32_t first=mod::mstate::nextKey(spawnReg.groups());const size_t n=spawnFront.releaseAll();
        regState->mstateReset.ask(now,first,timeoutMs);regState->mstateAt=0;regState->patrolVisits.clear();
        regState->patrolPaths.resetCounts();regState->patrolBorrowed=0;regState->patrolStalls=0;if(!regState->patrolPaths.count())regState->patrolBase.reset();
        note(("MRESET row=asked released="+std::to_string(n)+" first_key="+std::to_string(first)+" timeout_ms="+std::to_string(timeoutMs)+"\n").c_str());
        tickSpawnReg(now);}
    Runtime::MstateLook Runtime::mstateLook(){
        MstateLook l;
#ifndef MOD_FAKE_NETWORK
        if(sampler){const auto a=anchorNow();
            if(a.entity&&a.pose.available)l.porter=mod::puppet::transform(a.pose).position;
            if(a.entity)sampler->read(a.entity+mod::actorlayout::EntityAiObject,&l.porterObject,8);
            try{l.snap=mod::bossstate::read(*sampler,a.entity);}catch(const std::exception& e){noteLimited("bossstate-read",30000,std::string("BOSSSTATE read failed (the actors are not seen this tick): ")+e.what());}}
#endif
        return l;}
    bool Runtime::mstateAllowed(const char* what){
        if(config.puppetProbe&&!cargoCommand.empty()){spawnRegSetup();return true;}
        note((std::string(what)+" refused: needs puppet_probe (the lab's command files)\n").c_str());return false;}
    void Runtime::runSpawnMembers(const mod::mstate::MembersAsk& ask){
        namespace ms=mod::mstate;if(!mstateAllowed("SPAWNMEMBERS"))return;
        const auto l=mstateLook();const auto keys=ms::selected(spawnReg.groups(),ask,regState->mstateReset.firstKey());std::vector<ms::Member> all;
        for(const uint32_t key:keys){const auto& g=spawnReg.groups().at(key);
            for(size_t i=0;i<g.members.size()&&i<256;++i)all.push_back(mstateMember(key,g,i,l.porter,l.porterObject,l.snap));}
        const std::string what=ask.by==ms::MembersAsk::All?"all":ask.by==ms::MembersAsk::Key?std::to_string(ask.n):"tag "+std::to_string(ask.n);
        note((ms::membersLine(what,keys,all,regState->mstateTimes)+"\n").c_str());}
    void Runtime::runPorterState(){
        namespace ms=mod::mstate;if(!mstateAllowed("PORTER"))return;
        const uint64_t now=mod::nowMs();mstateTick(now);   // the watch read once more now
        const auto l=mstateLook();ms::Porter p;p.at=l.porter;
#ifndef MOD_FAKE_NETWORK
        if(l.snap&&l.snap->porter.blood){p.blood=l.snap->porter.blood->current;p.bloodFull=l.snap->porter.blood->full;}
        if(sampler)if(const uint64_t e=anchorNow().entity){const auto v=mod::vitals::read(*sampler,e);if(v.known){p.dead=v.dead;p.caught=v.caught;}}
#endif
        note((ms::porterLine(p,regState->porterWatch,now)+"\n").c_str());regState->porterWatch.read();}
    void Runtime::runMState(const mod::mstate::Ask& ask){
        namespace ms=mod::mstate;
        if(!mstateAllowed("MSTATE"))return;
        const auto look=mstateLook();const auto& porter=look.porter;const uint64_t porterObject=look.porterObject;const auto& snap=look.snap;
        ms::World w;w.porter=porter;w.spawnMode=regState->spawnModeOn;w.kinds=regState->spawnModeKinds.size();w.loaded=mstateLoaded();w.firstKey=regState->mstateReset.firstKey();w.reset=regState->mstateReset.state();
        for(const auto& [k,g]:spawnReg.groups())w.groupsLive+=g.state==mod::spawnreg::State::Queued||g.state==mod::spawnreg::State::Placing||g.state==mod::spawnreg::State::Alive||g.state==mod::spawnreg::State::Releasing;
        w.godmode=godmode.isOn();w.mercy=spawnerState->mercyOurs;
#ifndef MOD_FAKE_NETWORK
        if(sampler)w.patrolPaths=mod::patrolpath::countRegisteredPaths(*sampler,sampler->base);
#endif
        w.modPaths=regState->patrolPaths.count();w.pathsMade=regState->patrolPaths.made();w.pathsTorn=regState->patrolPaths.torn();w.pathsBorrowed=regState->patrolBorrowed;w.pathsBase=regState->patrolBase;
        note((ms::worldLine(w,regState->mstateTimes)+"\n").c_str());
        size_t groups=0,members=0;
        for(const uint32_t key:ms::selected(spawnReg.groups(),ask,regState->mstateReset.firstKey())){
            const auto& g=spawnReg.groups().at(key);++groups;
            note((ms::groupLine(g,regState->mstateTimes,mstatePresent(g))+"\n").c_str());
            for(size_t i=0;i<g.members.size()&&i<256;++i){++members;note((ms::memberLine(mstateMember(key,g,i,porter,porterObject,snap),regState->mstateTimes)+"\n").c_str());}}
        note((ms::endLine(groups,members)+"\n").c_str());}
    void Runtime::tarStructsTick(uint64_t now){
        namespace ts=mod::tarstructs;
        const auto c=tarTracker.step(spawnReg.groups(),now);
        if(c==tarCircles)return;
        if(!c.empty()&&tarHook=="off"){
#ifndef MOD_FAKE_NETWORK
            try{if(!sampler)throw std::runtime_error("no sampler");ts::install(*sampler);tarHook="on";note("TARSTRUCTS hook on: the structure tick's tar call (0x2cc4eea) asks the mod\n");}
            catch(const std::exception& e){tarHook="failed";note((std::string("TARSTRUCTS refused: tar.structures=spare not built in this build: ")+e.what()+" (structures sink)\n").c_str());}
#else
            tarHook="failed";note("TARSTRUCTS refused: tar.structures=spare needs the game (structures sink)\n");
#endif
        }
        std::ostringstream o;o<<"TARSTRUCTS spared circles "<<c.size();for(const auto& k:c)o<<" ("<<k.x<<","<<k.y<<" r "<<k.r<<")";o<<" hook "<<tarHook<<"\n";note(o.str().c_str());
        tarCircles=c;ts::publish(c);
    }
    void Runtime::runStructState(const mod::tarstructs::Ask& a){
        namespace ts=mod::tarstructs;if(!mstateAllowed("STRUCTSTATE"))return;
        std::vector<ts::Row> rows;
#ifndef MOD_FAKE_NETWORK
        uint64_t manager=0;
        if(sampler&&sampler->read(sampler->base+mod::game::DSConstructionPointManager::Slot,&manager,8)&&manager){
            if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sampler->base.offset(sec.address+sec.size));
            for(const auto& r:mod::structures::readTable(*sampler,manager,sampler->base,imageSize)){
                ts::Row w;w.id=r.id;w.type=r.type;w.category=r.category;w.state=r.state;w.level=r.level;w.recordAt=r.at.position;w.recordRot=r.at.rotation;
                uint8_t owner=0,flags=0;float durability=0;uint64_t entity=0;
                if(r.object&&sampler->read(r.object+0xb2,&owner,1))w.owner=owner;
                if(r.object&&sampler->read(r.object+0xaa,&flags,1))w.inTar=(flags&4)!=0;
                if(r.object&&sampler->read(r.object+0xd8,&durability,4))w.durability=durability;
                std::array<double,3> at{};ts::Rotation rot{};
                if(r.object&&sampler->read(r.object+0x88,&entity,8)&&entity&&sampler->read(entity+mod::game::Entity::Position,at.data(),24)&&sampler->read(entity+mod::game::Entity::Rotation,rot.data(),36)
                   &&std::isfinite(at[0])&&std::isfinite(at[1])&&std::isfinite(at[2])){w.shownAt=at;w.shownRot=rot;}
                rows.push_back(w);}}
#endif
        rows=ts::select(rows,a);
        if(a.mark)for(const auto& r:rows)tarMarks[r.id]=ts::markOf(r);
        note((ts::askLine(a,tarHook,ts::sparedCount(),tarCircles.size(),tarMarks.size())+"\n").c_str());
        for(const auto& r:rows)note((ts::rowLine(r,a,tarMarks)+"\n").c_str());
        note((ts::endLine(rows,tarMarks)+"\n").c_str());
    }
    mod::labreads::Gate Runtime::labReadsGate(){
        mod::labreads::Gate g;g.lab=config.puppetProbe&&!cargoCommand.empty();
#ifdef COOP_RELEASE
        g.release=true;
#endif
        return g;}
    bool Runtime::labReadsAllowed(const char* what){
        const char* why=mod::labreads::refusal(labReadsGate());
        if(!*why)return true;
        note((std::string(what)+" refused: "+why+"\n").c_str());return false;}
    void Runtime::runKillGroup(const mod::labreads::KillAsk& a){
        namespace lr=mod::labreads;
        if(!labReadsAllowed("KILLGROUP"))return;
        spawnRegSetup();uint32_t tag=a.n;
        if(a.by==lr::KillAsk::Trap){
            const auto* r=jobGlue?jobGlue->runner():nullptr;std::optional<uint32_t> t;
            if(r)t=lr::trapTag(r->job(),jobGlue->spawnTraps(),a.trap);
            if(!t){note(("KILLGROUP refused: the loaded job has no open spawn trap of trigger "+a.trap+"\n").c_str());return;}
            tag=*t;}
        const auto v=lr::kill(spawnReg,lr::killKeys(spawnReg.groups(),a,tag));
        for(const auto& l:lr::killLines(lr::askText(a),v))note((l+"\n").c_str());
        tickSpawnReg(mod::nowMs());}
    void Runtime::runLifeState(const mod::labreads::KillAsk& a){
        namespace lr=mod::labreads;
        if(!labReadsAllowed("LIFESTATE"))return;
        spawnRegSetup();uint32_t tag=a.n;
        if(a.by==lr::KillAsk::Trap){
            const auto* r=jobGlue?jobGlue->runner():nullptr;std::optional<uint32_t> t;
            if(r)t=lr::trapTag(r->job(),jobGlue->spawnTraps(),a.trap);
            if(!t){note(("LIFESTATE refused: the loaded job has no open spawn trap of trigger "+a.trap+"\n").c_str());return;}
            tag=*t;}
        std::vector<lr::LifeGroup> v;
        for(const uint32_t key:lr::killKeys(spawnReg.groups(),a,tag)){
            const auto& g=spawnReg.groups().at(key);lr::LifeGroup lg;lg.group=&g;
            auto faces=[&](uint64_t actor)->std::optional<double>{std::array<float,9> r{};   // degrees from +y to +x
                if(!sampler->read(actor+mod::game::GameActor::Place+sizeof(mod::spawners::Vec3),r.data(),sizeof r))return std::nullopt;
                const double d=std::atan2(double(r[3]),double(r[4]))*57.29577951308232;return d<0?d+360:d;};
            if(const auto ms=lifeMembers(g)){lg.lives=true;
                for(const auto& m:*ms){lr::LifeSeen x;x.id=m.id;x.actor=m.actor;x.body=m.body;float hp=0;x.read=lifeRead(m,&hp);if(x.read.live&&m.body!=mod::spawnreg::life::Body::Other)x.hp=hp;x.yaw=faces(m.actor);lg.members.push_back(x);}}
            else for(auto id:g.members)for(const auto& o:actorMade.owned)if(uint64_t(o.id)==id){   // guns, tanks and planes: no life of their own, a way they point
                LifeMember m{uint32_t(o.id),o.actor,mod::spawnreg::life::Body::Other};lr::LifeSeen x;x.id=m.id;x.actor=m.actor;x.body=m.body;x.read=lifeRead(m);x.yaw=faces(m.actor);lg.members.push_back(x);}
            v.push_back(lg);}
        for(const auto& l:lr::lifeLines(lr::askText(a),v))note((l+"\n").c_str());}
    void Runtime::runLastRun(){
        if(!labReadsAllowed("LASTRUN"))return;
        note(("LASTRUN "+(jobGlue?jobGlue->lastRunJson(mod::nowMs()):std::string("{\"run\":false,\"outcome\":\"none\",\"jobs\":false}"))+"\n").c_str());}
    void Runtime::runJobDoc(){
        if(!labReadsAllowed("JOBDOC"))return;
        note(("JOBDOC "+mod::labreads::jobdocJson(editor.get())+"\n").c_str());}
    void Runtime::runBoardState(){
        if(!labReadsAllowed("BOARDSTATE"))return;
        note(("BOARDSTATE "+mod::labreads::boardJson(jobBoard.get(),boardUp)+"\n").c_str());}
    void Runtime::runMemState(bool mark){
        if(!labReadsAllowed("MEMSTATE"))return;
        mod::labreads::Memory m;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        PROCESS_MEMORY_COUNTERS_EX c{};
        if(K32GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&c),sizeof c)){
            m.workingSet=uint64_t(c.WorkingSetSize);m.privateBytes=uint64_t(c.PrivateUsage);m.peak=uint64_t(c.PeakWorkingSetSize);}
#endif
        const uint64_t now=mod::nowMs();
        if(mark)memMark.mark(m,now);
        note(("MEMSTATE "+memMark.json(m,now,regState->spawnModeOn?regState->spawnModeMb:0)+"\n").c_str());}
    bool Runtime::arenaKept(uint8_t type){
        for(const auto& k:farState.kept)if(k.type==int(type)&&mod::spawners::intact(*sampler,sampler->base,k).empty())return true;
        return false;}
    mod::bosstrap::Result Runtime::arenaStep(size_t i,mod::bosstrap::Step step,const mod::bosstrap::Want& w,std::string& why){
        namespace bt=mod::bosstrap;
#ifdef MOD_FAKE_NETWORK
        return arena->fakeArenas[i].run(step,w.at,arena->arenaTraps[i].boss(),why);
#else
        using R=bt::Result;namespace al=mod::arenaload;namespace sp=mod::spawners;using P=al::Progress;
        const al::Boss boss=arena->arenaTraps[i].boss()==bt::Boss::Titan?al::Boss::Titan:al::Boss::Whale;const uint8_t type=bt::catcherType(arena->arenaTraps[i].boss());
        try{
            switch(step){
            case bt::Step::Load:{al::Command c;c.verb=al::Verb::Load;c.boss=boss;c.templateRoute=true;c.uuid=al::sceneUuid(boss);
                if(runArenaLoad(c,true,&why)!=P::Complete)return R::Refused;regState->arenaLoadMine[arenaIndex(boss)]=true;return R::Ok;}
            case bt::Step::Poll:{al::Command c;c.verb=al::Verb::Loaded;c.boss=boss;
                const auto p=runArenaLoad(c,true,&why);if(p==P::Refused)return R::Refused;if(p==P::Waiting)return R::Waiting;
                if(arenaKept(type))return R::Ok;
                sp::Command keep;keep.verb=sp::Verb::CatcherKeep;keep.type=type;runSpawner(keep,anchorNow(),true,0,false);   // again (refused while riding, say)
                if(arenaKept(type))return R::Ok;
                why="the arena's territory is not kept yet (catcherkeep "+std::to_string(type)+": the mod log says why)";return R::Waiting;}
            case bt::Step::Spawn:{sp::Command c;c.verb=sp::Verb::CatcherFar;c.at=w.at;c.hasAt=true;c.type=type;c.mode=0;
                c.path=sp::JobPath;   // a titan's path laid towards the porter: the titan starts only when his nearest path point is >15 m away
                // Beside another fight of ours: keyed, with the census's rules (two fights at most for a job).
                const bool beside=spawnMade.fight||farState.borrowed.active||!spawnMade.fights.empty()||!farState.keyed.empty();
                if(beside){c.keyed=true;c.trap=ArenaKeyBase+uint32_t(i);c.fights=JobFights;}
                if(!runSpawner(c,anchorNow(),true,0,false)){why=spawnerState->spawnWhy;return R::Refused;}
                if(beside)arena->arenaKey[i]=c.trap;
                return R::Ok;}
            case bt::Step::End:{
                const uint32_t id=arenaFightId(i);
                if(id==sp::NoActor){why.clear();return R::Ok;}   // forgotten at a load (spawners.h Made::world), or ended
                // A titan's entity, read before its actor goes: runSpawner takes it out of the world after the release
                // (bosstrap.h); here only when the fight was over already.
                uint64_t entity=0;
                if(boss==al::Boss::Titan){std::vector<mod::bosstrap::SeenRecord> records;
                    for(const auto& f:mod::multiboss::read(*sampler).fights)records.push_back({f.id,f.type,f.active,f.entity});
                    entity=mod::bosstrap::entityToTake(records,id);}
                sp::Command c;c.verb=sp::Verb::CatcherAtEnd;c.mode=sp::NoSphere+sp::EndRelease;if(arena->arenaKey[i])c.id=id;   // this fight only
                if(runSpawner(c,anchorNow(),true,0,false))return R::Ok;
                why=spawnerState->spawnWhy;bool running=false;
                for(uint32_t x:sp::readFight(*sampler,sampler->base).ids)running=running||(x&sp::NoActor)==id;
                if(!running){note("ARENATRAP the trap's fight is over already: nothing to end\n");titanLeave(entity);
                    if(arena->arenaKey[i])spawnMade.forget(id);else{spawnMade.fight.reset();spawnMade.point.reset();}return R::Ok;}
                return R::Refused;}
            case bt::Step::DropFar:{sp::Command c;c.verb=sp::Verb::CatcherFarDrop;c.mode=0;
                if(arena->arenaKey[i]){c.keyed=true;c.trap=*arena->arenaKey[i];}
                if(runSpawner(c,anchorNow(),true,0,false)){arena->arenaKey[i].reset();return R::Ok;}why=spawnerState->spawnWhy;return R::Refused;}
            case bt::Step::DropKept:{
                sp::Gate g;g.puppetProbe=config.puppetProbe&&!cargoCommand.empty();g.gameThread=true;g.inWorld=true;g.loaded=cache.available&&!cache.gated;
                if(auto no=sp::gate(g);!no.empty()){why=no;return R::Refused;}
                if(!farState.restored.empty()){why="arenarestore has a territory listed (arenadrop first)";return R::Refused;}
                auto farApi=sp::nativeFar(*sampler);size_t held=0;sp::giveBack(*sampler,sampler->base,farState,farApi,type,[this](const std::string& row){note(row.c_str());},&held);
                if(held){why=std::to_string(held)+" kept territory(ies) stay held: another fight runs on it, or C+0xc0 still names its data";return R::Refused;}
                return R::Ok;}
            case bt::Step::Unload:{
                bool& mine=regState->arenaLoadMine[arenaIndex(boss)];
                if(!spawnerState->arenaLoads[arenaIndex(boss)].active||!mine){mine=false;why.clear();return R::Ok;}   // nothing of the driver's
                al::Command c;c.verb=al::Verb::Unload;c.boss=boss;
                if(runArenaLoad(c,true,&why)!=P::Complete)return R::Refused;mine=false;return R::Ok;}
            default:return R::Ok;}
        }catch(const std::exception& e){why=std::string("unavailable: ")+e.what();return R::Refused;}
#endif
    }
    mod::bosstrap::Look Runtime::arenaLook(){
        mod::bosstrap::Look look;
        const auto l=spawnLook();look.loaded=l.loaded;look.inWorld=l.inWorld;look.porter=l.porter;look.manager=l.manager;
        // The Game Over's other signs: its menu open, Annihilation, PlayerDied (ui.h names) count as no world as well.
        const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        if(u.pageId==1||(u.flagsKnown&&(u.flags&(mod::ui::bit(17)|mod::ui::bit(31+12)))))look.loaded=false;
        // For a titan's fight ended before the load (bosstrap.h): the Game Over shows, and whether a load runs (or the
        // flags are unread: then the world may be going away and nothing is ended in it).
        look.gameOver=u.pageId==1||(u.flagsKnown&&(u.flags&mod::ui::bit(13)));
        look.loading=!cache.available||!u.flagsKnown||(u.flags&mod::ui::LoadingMask)!=0;
        return look;}
    void Runtime::tickLabTitans(uint64_t now){
        namespace sp=mod::spawners;namespace bt=mod::bosstrap;
        if(!sampler||(spawnMade.fights.empty()&&!spawnMade.fight))return;
        if(!labOver.step(arenaLook(),now))return;
        std::vector<bt::MadeFight> made;
        for(const auto& [key,k]:spawnMade.fights)made.push_back({k.fight.id&sp::NoActor,key==ArenaKeyBase||key==ArenaKeyBase+1});
        if(spawnMade.fight){bool driver=false;for(size_t i=0;i<arena->arenaTraps.size();++i)driver=driver||(arena->arenaTraps[i].fightMine()&&!arena->arenaKey[i]);
            made.push_back({spawnMade.fight->id&sp::NoActor,driver});}
        std::vector<bt::SeenRecord> records;
        try{for(const auto& f:mod::multiboss::read(*sampler).fights)records.push_back({f.id,f.type,f.active,f.entity});}catch(const std::exception& e){noteLimited("multiboss-read",30000,std::string("BOSS fight list unreadable: ")+e.what());return;}
        const auto ids=bt::labTitansToEnd(made,records);
        if(ids.empty())return;
        labOver.tried(now);
        note(("SPAWN Game Over with "+std::to_string(ids.size())+" lab titan fight(s): each ended and its entity taken out before the load\n").c_str());
        for(uint32_t id:ids){sp::Command c;c.verb=sp::Verb::CatcherAtEnd;c.mode=sp::NoSphere+sp::EndRelease;c.id=id;runSpawner(c,anchorNow(),true,0,false);}
    }
    void Runtime::tickArenaTrap(uint64_t now){
        namespace bt=mod::bosstrap;
        for(size_t i=0;i<arena->arenaTraps.size();++i){
        auto& driver=arena->arenaTraps[i];const auto& wanted=arena->arenaWanted[i];
        bt::Want w;
        if(wanted.on)if(auto b=bt::of(wanted.boss)){w.on=true;w.boss=*b;w.fight=wanted.fight;w.serial=wanted.serial;
            w.at={wanted.at.x,wanted.at.z,wanted.at.y};}   // presence axes (y up) to the game's (z up)
        w.lost=arena->arenaLost[i];arena->arenaLost[i]=false;
        if(!w.on&&!driver.active())continue;
        bt::Look look;
#ifdef MOD_FAKE_NETWORK
        look=arena->fakeArenas[i].look();if(!arena->fakeArenas[i].late&&fakeJobFlagsKnown&&(fakeJobFlags&mod::jobs::FlagGameOver)){look.loaded=false;look.gameOver=!look.loading;}
#else
        if(!sampler)return;
        look=arenaLook();
#endif
        // Another world: a keyed fight's id was the old world's (Made::world forgot it); its territory is still dropped.
        const auto step=driver.next(w,look,now);
        auto tell=[&]{for(auto& n:driver.take()){   // the news before the step's line: "another world" precedes its release
            static const char* const kinds[]={"loaded","load refused","fighting","fight refused","another world","released","ended before the load"};
            note(("ARENATRAP "+std::string(kinds[size_t(n.kind)])+" ("+bt::name(driver.boss())+(n.serial?", fight "+std::to_string(n.serial):std::string())+")"+(n.why.empty()?"":": "+n.why)+"\n").c_str());
            if(!n.serial&&wanted.fight)n.serial=wanted.serial;   // a load refused for a fight wanted: that fight's news
            if(arena->arenaNews.size()<32)arena->arenaNews.push_back(n);}};
        tell();
        if(step!=bt::Step::None){
            std::string why;const auto r=arenaStep(i,step,w,why);driver.done(step,r,why,now);
            const std::string row=std::string("ARENATRAP ")+bt::name(driver.boss())+" "+bt::stepName(step)+": "+(r==bt::Result::Ok?"ok":r==bt::Result::Waiting?"waiting":"refused")+(why.empty()?"":" ("+why+")");
            if(step!=bt::Step::Poll||r!=bt::Result::Waiting||why!=regState->arenaWhyNoted[i]){note((row+"\n").c_str());regState->arenaWhyNoted[i]=step==bt::Step::Poll&&r==bt::Result::Waiting?why:std::string();}}
        tell();}
    }

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
