#include "runtime.h"
#include "othervehicles.h"
#include "gamelayout.h"
#include "drivewire.h"
#include "crowd.h"
#include "vehiclebody.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <sstream>
// The driven follower's glue (drivefollow.h rules, drivenative.h game calls, drivewire.h payload; docs/reference/features/vehicle-drive.md).
// vehicle_drive: a porter driving a truck or bike says his input bytes and chassis velocities (DRIVE, core/broadcast.h 122) and the
// other players' followers track what they hear and count what a follower would do (a dry run: no game call to drive, no vehicle made).
// vehicle_drive_apply, off by default until a live run proves the calls, makes a real vehicle for the driver (parked.h's request, id
// "ydrive-<player>"), promotes its body when puppet_probe is on, attaches the follower while his inputs arrive and applies its steps.
namespace mod_runtime {
    namespace {
        constexpr uint64_t SpawnRetryMs=8000;
        constexpr uint64_t SpawnRefusedRetryMs=2000;
        const char* kindLabel(uint8_t k){return k==1?"bike":k==2?"truck":"unknown";}
    }
    bool Runtime::driveReady(){
        if(driveTried)return bool(driveApi);
        driveTried=true;
#ifdef MOD_FAKE_NETWORK
        driveApi=fakeDriveApi();
#else
        try{driveApi=mod::drivenative::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("VEHICLE-DRIVE unavailable: ")+e.what()+"\n").c_str());health.refuse("vehicle_drive_apply","other players' vehicles are not driven here (the game's vehicle code differs)",mod::nowMs());}
#endif
        return bool(driveApi);
    }
    // What this porter feeds his own vehicle, said to the players near (at most one every DriveEveryMs).
    void Runtime::driveSay(uint64_t now){
        if(!crowd||!localVehicle.riding||!localVehicle.entity||localVehicle.at+1500<=now||(localVehicle.kind!=1&&localVehicle.kind!=2))return;
        if(!driveReady()||!driveApi->own)return;
        auto own=driveApi->own(localVehicle.entity,localVehicle.kind);
        if(!own){++driveUnread;return;}
        if(own->odd&&driveOddNoted<8){++driveOddNoted;std::ostringstream o;o<<"VEHICLE-DRIVE odd inputs:";for(size_t i=0;i<44;i+=4){float v;std::memcpy(&v,own->given.data()+i,4);o<<" "<<v;}o<<" |";for(size_t i=44;i<48;++i)o<<" "<<int(own->given[i]);o<<"\n";note(o.str().c_str());}
        mod::drivewire::Frame f;f.kind=localVehicle.kind;f.clock=uint32_t(now);f.inputs=own->inputs;
        if(own->body){f.haveBody=true;f.vel=own->body->vel;f.ang=own->body->ang;}
        f.extra=wildExtra();
        std::vector<uint8_t> b;try{b=mod::drivewire::encode(f);}catch(const std::exception&){return;}
        if(crowd->client().drive(b.data(),b.size(),now))++driveSaid;
    }
    void Runtime::tickVehicleDrive(const mod::puppet::Anchor& anchor,bool event,uint64_t now){
        using namespace mod::drivefollow;
        if(!config.vehicleDrive||!config.othersVehicles||!sampler)return;
        if(crowd)for(auto& n:crowd->client().takeDrives()){
            auto d=mod::drivewire::decode(n.payload.data(),n.payload.size());
            if(!d){++driveRefused;continue;}
            ++driveHeard;
            auto& h=driveLast[n.player];
            mod::drivefollow::Heard hd;hd.kind=d->kind;hd.inputs=d->inputs;
            if(d->haveBody){hd.haveBody=true;hd.vel={d->vel[0],d->vel[1],d->vel[2]};hd.yawRate=d->ang[2];}
            h.stream.add(d->clock,now,hd);h.at=now;h.extra=d->extra;
        }
        if(!anchor.entity||event){driveEntities.clear();return;}
        if(now-driveAt<50)return;
        driveAt=now;driveEntities.clear();   // the followers that follow now, for the riders' seats (rideseat.h)
        driveSay(now);
        if(anchor.entity!=drivePorter){drivePorter=anchor.entity;driveSlots.clear();driveLast.clear();vehicleTackleReset("world changed");}
        std::vector<Candidate> cands;
        for(auto& s:othersShown){
            const auto& st=s.render.state;
            if(!s.connected||!s.visible||!s.render.visible||(st.vehicle!=1&&st.vehicle!=2))continue;
            if(const auto h=driveLast.find(s.id);h!=driveLast.end()&&h->second.extra.parts)continue;   // jets, wings, a cushion of air: no vehicle of the game's follows that; the shown one is put where he is
            Candidate c;c.id=s.id;c.driving=true;c.kind=st.vehicle;
            const auto t=mod::ride::vehicleTransform(st.position,st.vehicleOffset,st.vehicleAngles);c.at=t.position;cands.push_back(c);}
        std::vector<uint64_t> current;for(auto& kv:driveSlots)current.push_back(kv.first);
        const auto here=mod::puppet::transform(anchor.pose).position;
        const auto chosen=chooseFollowers(cands,here,current);
        for(auto id:chosen)if(!driveSlots.count(id))driveSlots[id];
        std::map<std::string,mod::parked::Copy> copies;
        const bool parkedOk=config.vehicleDriveApply&&parkedReady();
        const bool driveOk=config.vehicleDriveApply&&driveReady();
        const bool applyReady=config.vehicleDriveApply&&parkedOk&&driveOk;
        if(applyReady)copies=parkedApi->copies();
        for(auto it=driveSlots.begin();it!=driveSlots.end();){
            auto& d=it->second;const Candidate* c=nullptr;for(auto& x:cands)if(x.id==it->first)c=&x;
            const bool kept=c&&std::find(chosen.begin(),chosen.end(),it->first)!=chosen.end();
            const std::string id="ydrive-"+std::to_string(it->first);
            auto cp=copies.find(id);
            uint64_t actor=cp!=copies.end()?cp->second.actor:0;
            uint64_t entity=cp!=copies.end()?cp->second.entity:0;
            const uint8_t kind=c?c->kind:d.kind;
#ifndef MOD_MUTANT_DRIVE_KEEP_MISMATCH
            if(applyReady&&d.handle<=0&&cp!=copies.end()&&entity&&kind&&!driveApi->alive(entity,kind)){
                if(parkedApi->remove(id)){
                    note(("VEHICLE-DRIVE removed mismatched follower copy "+id+" (wanted "+kindLabel(kind)+")\n").c_str());
                    copies.erase(cp);cp=copies.end();actor=0;entity=0;d.asked=false;d.askedAt=0;d.probeAt=0;d.promotedActor=0;
                }
            }
#endif
#ifndef MOD_MUTANT_DRIVE_NO_BODY_PROBE
            if(applyReady&&d.handle<=0&&actor&&!entity&&kind&&config.puppetProbe&&parkedApi->unitActors
               &&d.promotedActor!=actor&&(!d.probeAt||now>=d.probeAt+mod::vehiclebody::DurationMs)){
                std::set<uint64_t> before;const mod::parked::UnitActor* found=nullptr;
                auto list=parkedApi->unitActors(kind);
                for(auto& a:list){if(a.actor==actor)found=&a;else before.insert(a.actor);}
                if(found&&!found->entity){
                    mod::parked::Vehicle v;v.id=id;v.kind=kind;v.at.position=found->at;v.area=gameArea;
                    if(vehicleBodyPorter!=drivePorter)vehicleBodyRequests.clear();
                    vehicleBodyPorter=drivePorter;
                    vehicleBodyRequests.push_back({mod::vehiclebody::Probe(v,std::move(before),now),false});
                    d.probeAt=now;d.promotedActor=actor;
                    std::ostringstream o;o<<"VEHICLE-DRIVE queued body probe for existing follower "<<id<<" actor 0x"<<std::hex<<actor<<std::dec<<"\n";note(o.str().c_str());
                }
            }
#endif
            Observation o;o.now=now;o.kind=kind;
            bool seen=false;uint32_t shownDelay=0;   // the owner's shown position is the core's sample of this many ms ago (Render::delayMs)
            for(auto& x:othersShown)if(x.id==it->first){seen=x.connected&&x.visible&&x.render.visible;shownDelay=x.render.delayMs;}
            o.play=playAt(now,shownDelay);
            const Owner owner=ownerOf(seen,c!=nullptr,kept);o.ownerPresent=owner.present;o.ownerDriving=owner.driving;
            o.local=(localVehicle.riding&&entity&&localVehicle.entity==entity)?Seat::Driver:rider.riding()?Seat::Passenger:Seat::None;
            const bool alive=applyReady&&entity&&driveApi->alive(entity,o.kind);
            o.vehicleLive=!config.vehicleDriveApply||alive;
            o.canSpawn=applyReady&&cp==copies.end();
            o.pos=c?c->at:Vec{};o.clear=true;
            if(config.vehicleDriveApply&&d.handle>0&&entity&&driveApi){   // ours: where the real vehicle is, how it moves, where its steering is
                if(auto p=driveApi->pose(entity)){o.pos=p->position;o.rows=p->rotation;}
                if(auto b=driveApi->body(d.handle)){o.bodyRead=true;for(size_t k=0;k<3;++k)o.vel[k]=b->vel[k];o.yawRate=b->ang[2];}
                o.steerNow=driveApi->steer(d.handle);}
            const char* inputState="missing";
            if(kept){
                for(auto& s:othersShown)if(s.id==it->first){
                    const auto& st=s.render.state;Frame f;f.t=shownAt(now,s.render.delayMs);   // the position is of that time, not of now
                    const auto t=mod::ride::vehicleTransform(st.position,st.vehicleOffset,st.vehicleAngles);
                    f.pos=t.position;f.rows=t.rotation;d.kind=st.vehicle;
                    const auto h=driveLast.find(it->first);   // the owner's own inputs and velocities as SENT at that time (his clock put on ours)
                    if(h!=driveLast.end()){
                        const auto hd=h->second.stream.at(f.t);
                        if(!hd||hd->kind!=st.vehicle)inputState="kind_mismatch";
                        else if(!hd->inputs.valid)inputState=hd->haveBody||now<h->second.at+300?"stale":"invalid";
                        else{
#ifndef MOD_MUTANT_DRIVE_DROP_INPUTS
                            f.inputs=hd->inputs;
#endif
                            inputState="valid";
                        }
                        if(hd&&hd->kind==st.vehicle&&hd->haveBody){
                            f.vel=hd->vel;f.haveVel=true;f.yawRate=hd->yawRate;f.haveYaw=true;}}
                    if(!d.f.push(std::move(f)))++d.pushRejected;}
            }
            const Step s=d.f.step(o);
            if(s.attach){
                ++driveWouldAttach;
                if(!config.vehicleDriveApply&&now>=driveNotedAt+10000){driveNotedAt=now;note("VEHICLE-DRIVE dry run: a follower would attach to another player's vehicle (vehicle_drive_apply is off)\n");}
            }
            if(applyReady&&(s.spawn||s.attach||d.handle>0))driveApply(it->first,d,s,entity,now);
            if(applyReady&&d.handle>0&&entity&&alive)driveEntities[it->first]=entity;
            const char* copyState=cp==copies.end()?"none":!entity?"actor_no_entity":alive?"entity_live":"entity_wrong_kind";
            const char* detail=!config.vehicleDriveApply?"dry_run":!parkedOk?"parked_api_unavailable":!driveOk?"drive_api_unavailable":
                d.handle>0?"following":s.attach?"attach_refused":s.spawn?(d.asked?"spawn_asked":"spawn_refused"):
                (actor&&!entity)?(config.puppetProbe?"waiting_entity_promote":"waiting_entity_no_probe"):readyName(s.ready);
            std::ostringstream st;
            st<<detail<<" ready="<<readyName(s.ready)<<" apply="<<(config.vehicleDriveApply?1:0)
              <<" parked="<<(parkedOk?1:0)<<" drive="<<(driveOk?1:0)<<" copy="<<copyState
              <<" kind="<<int(o.kind)<<" inputs="<<inputState<<" no_inputs="<<d.f.counts.noInputs
              <<" push_rej="<<d.pushRejected;
            if(actor&&!entity)st<<" actor=0x"<<std::hex<<actor<<std::dec;
            if(!d.lastAttachWhy.empty()&&d.handle<=0)st<<" attach_why=\""<<d.lastAttachWhy<<"\"";
            const std::string stageLine=st.str();
            if(stageLine!=d.stageNote||(d.handle<=0&&now>=d.stageAt+10000)){
                d.stageNote=stageLine;d.stageAt=now;
                note(("VEHICLE-DRIVE stage "+id+": "+stageLine+"\n").c_str());
            }
            if(!kept&&d.f.stage()==Stage::Idle&&d.handle<=0){vehicleTackleUntrack(it->first);it=driveSlots.erase(it);}else ++it;
        }
        if(now>=driveLogAt+10000&&(driveHeard||driveSaid||driveWouldAttach||!driveSlots.empty())){driveLogAt=now;
            std::ostringstream o;o<<"VEHICLE-DRIVE said "<<driveSaid<<" (unread "<<driveUnread<<"), heard "<<driveHeard<<" (refused "<<driveRefused<<"), followers "<<driveSlots.size()<<", would attach "<<driveWouldAttach<<", attached "<<driveAttaches<<", detached "<<driveDetaches<<", velocity sets "<<driveSets<<", teleports "<<driveTeleports<<"\n";note(o.str().c_str());}
    }
    // Apply a step: the real vehicle of this driver (asked for with the id "ydrive-<player>"), the controller, the inputs, the velocity, the placement.
    void Runtime::driveApply(uint64_t player,DriveSlot& d,const mod::drivefollow::Step& s,uint64_t entity,uint64_t now){
        if(!parkedReady()||!driveReady())return;
        const std::string id="ydrive-"+std::to_string(player);
        if(s.detach||s.handOver){
            vehicleTackleUntrack(player);
            if(d.handle>0){driveApi->detach(d.handle,entity&&driveApi->alive(entity,d.kind));d.handle=0;++driveDetaches;}
            if(s.settle&&entity){mod::drivenative::Transform t;t.position=s.to;t.rotation=s.toRows;driveApi->teleport(entity,t);}
            if(s.detach&&entity)parkedApi->remove(id);
            d.asked=false;d.askedAt=0;d.probeAt=0;d.promotedActor=0;
            return;}
        if(s.spawn){
            const uint64_t waitMs=d.asked?SpawnRetryMs:SpawnRefusedRetryMs;
            if(!d.askedAt||now>=d.askedAt+waitMs){
                mod::parked::Vehicle v;
                v.id=id;v.kind=d.kind;v.at.position=s.to;v.at.rotation=s.toRows;v.area=gameArea;
                std::set<uint64_t> before;
                if(config.puppetProbe&&parkedApi->unitActors)for(auto& a:parkedApi->unitActors(v.kind))before.insert(a.actor);
                const bool asked=parkedApi->spawn(v);
                d.asked=asked;d.askedAt=now;
                if(asked){
                    ++driveSpawns;
#ifndef MOD_MUTANT_DRIVE_NO_BODY_PROBE
                    if(config.puppetProbe){
                        if(vehicleBodyPorter!=drivePorter)vehicleBodyRequests.clear();
                        vehicleBodyPorter=drivePorter;
                        vehicleBodyRequests.push_back({mod::vehiclebody::Probe(v,std::move(before),now),false});
                        d.probeAt=now;
                    }
#endif
                    std::ostringstream o;o<<"VEHICLE-DRIVE asked for follower "<<kindLabel(v.kind)<<" "<<id<<" at "<<v.at.position[0]<<","<<v.at.position[1]<<","<<v.at.position[2]<<(config.puppetProbe?" (body probe queued)":"")<<"\n";note(o.str().c_str());
                }else{
                    ++driveSpawnRefusals;
                    note(("VEHICLE-DRIVE spawn refused for follower "+std::string(kindLabel(v.kind))+" "+id+" (unit or resource unavailable)\n").c_str());
                }
            }
            return;
        }
        if(s.attach&&d.handle<=0){
            std::string why;const int h=driveApi->attach(entity,d.kind,why);
            d.f.attached(h>0,now);if(h>0){d.handle=h;d.lastAttachWhy.clear();++driveAttaches;note(("VEHICLE-DRIVE attached a follower to "+id+"\n").c_str());}
            else{d.lastAttachWhy=why;note(("VEHICLE-DRIVE attach refused: "+why+"\n").c_str());}
            return;}
        if(d.handle<=0||!entity)return;
        if(s.feed)driveApi->feed(d.handle,s.inputs);
        if(s.setVelocity&&driveApi->setVelocity(d.handle,s.v,s.wz))++driveSets;
        if(s.teleport){
            mod::drivenative::Transform t;t.position=s.to;t.rotation=s.toRows;const bool done=driveApi->teleport(entity,t);
            if(done)++driveTeleports;
            // one line per teleport (at most one every GapMs per follower): why it jumped, and what it could see
            std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
            o<<"VEHICLE-DRIVE teleport "<<id<<": snap="<<mod::drivefollow::snapName(s.snap)<<" err="<<s.errM<<" m angle="<<s.angDeg<<" deg body_read="<<(s.bodyRead?1:0)
             <<" carried="<<(s.carried?1:0)<<" speed ours="<<s.ourSpeed<<" owner="<<s.ownerSpeed<<" m/s done="<<(done?1:0)<<"\n";
            note(o.str().c_str());
        }
    }
}
