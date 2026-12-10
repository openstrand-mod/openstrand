#include "runtime.h"
#include "othervehicles.h"
#include "gamelayout.h"
#include "drivewire.h"
#include "crowd.h"
#include <algorithm>
#include <cmath>
#include <sstream>
// The driven follower's glue (drivefollow.h rules, drivenative.h game calls, drivewire.h payload; docs/reference/features/vehicle-drive.md).
// vehicle_drive: a porter driving a truck or bike says his input bytes and chassis velocities (DRIVE, core/broadcast.h 122) and the
// other players' followers track what they hear and count what a follower would do (a dry run: no game call to drive, no vehicle made).
// vehicle_drive_apply, off by default until a live run proves the calls, makes a real vehicle for the driver (parked.h's request, id
// "ydrive-<player>"), attaches the follower while his inputs arrive and applies its steps.
namespace mod_runtime {
    namespace {
        constexpr uint64_t HeardFreshMs=300;   // a heard frame goes into the position frames this long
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
        auto own=driveApi->own(localVehicle.entity);
        if(!own){++driveUnread;return;}
        mod::drivewire::Frame f;f.kind=localVehicle.kind;f.clock=uint32_t(now);f.inputs=own->inputs;
        if(own->body){f.haveBody=true;f.vel=own->body->vel;f.ang=own->body->ang;}
        std::vector<uint8_t> b;try{b=mod::drivewire::encode(f);}catch(const std::exception&){return;}
        if(crowd->client().drive(b.data(),b.size(),now))++driveSaid;
    }
    void Runtime::tickVehicleDrive(const mod::puppet::Anchor& anchor,bool event,uint64_t now){
        using namespace mod::drivefollow;
        if(!config.vehicleDrive||!config.othersVehicles||!sampler)return;
        if(crowd)for(auto& n:crowd->client().takeDrives()){
            auto d=mod::drivewire::decode(n.payload.data(),n.payload.size());
            if(!d){++driveRefused;continue;}
            ++driveHeard;driveLast[n.player]={*d,now};}
        if(!anchor.entity||event)return;
        if(now-driveAt<50)return;
        driveAt=now;
        driveSay(now);
        if(anchor.entity!=drivePorter){drivePorter=anchor.entity;driveSlots.clear();driveLast.clear();vehicleTackleReset("world changed");}
        std::vector<Candidate> cands;
        for(auto& s:othersShown){
            const auto& st=s.render.state;
            if(!s.connected||!s.visible||!s.render.visible||(st.vehicle!=1&&st.vehicle!=2))continue;
            Candidate c;c.id=s.id;c.driving=true;c.kind=st.vehicle;
            const auto t=mod::ride::vehicleTransform(st.position,st.vehicleOffset,st.vehicleAngles);c.at=t.position;cands.push_back(c);}
        std::vector<uint64_t> current;for(auto& kv:driveSlots)current.push_back(kv.first);
        const auto here=mod::puppet::transform(anchor.pose).position;
        const auto chosen=chooseFollowers(cands,here,current);
        for(auto id:chosen)if(!driveSlots.count(id))driveSlots[id];
        std::map<std::string,mod::parked::Copy> copies;
        const bool applyReady=config.vehicleDriveApply&&parkedApi&&driveReady();
        if(applyReady)copies=parkedApi->copies();
        for(auto it=driveSlots.begin();it!=driveSlots.end();){
            auto& d=it->second;const Candidate* c=nullptr;for(auto& x:cands)if(x.id==it->first)c=&x;
            const bool kept=c&&std::find(chosen.begin(),chosen.end(),it->first)!=chosen.end();
            const auto cp=copies.find("ydrive-"+std::to_string(it->first));
            const uint64_t entity=cp!=copies.end()?cp->second.entity:0;
            Observation o;o.now=now;o.play=now>150?now-150:0;o.ownerPresent=kept;o.ownerDriving=kept;o.kind=c?c->kind:d.kind;
            o.local=rider.riding()?Seat::Passenger:Seat::None;
            o.vehicleLive=!config.vehicleDriveApply||(applyReady&&entity&&driveApi->alive(entity,o.kind));
            o.canSpawn=applyReady&&cp==copies.end();
            o.pos=c?c->at:Vec{};o.clear=true;
            if(config.vehicleDriveApply&&d.handle>0&&entity&&driveApi){   // ours: where the real vehicle is, how it moves, where its steering is
                if(auto p=driveApi->pose(entity)){o.pos=p->position;o.rows=p->rotation;}
                if(auto b=driveApi->body(d.handle)){o.bodyRead=true;for(size_t k=0;k<3;++k)o.vel[k]=b->vel[k];o.yawRate=b->ang[2];}
                o.steerNow=driveApi->steer(d.handle);}
            if(kept){
                for(auto& s:othersShown)if(s.id==it->first){
                    const auto& st=s.render.state;Frame f;f.t=now;
                    const auto t=mod::ride::vehicleTransform(st.position,st.vehicleOffset,st.vehicleAngles);
                    f.pos=t.position;f.rows=t.rotation;d.kind=st.vehicle;
                    const auto h=driveLast.find(it->first);   // the owner's own inputs and velocities, when heard lately and for this kind
                    if(h!=driveLast.end()&&now<h->second.at+HeardFreshMs&&h->second.frame.kind==st.vehicle){
                        f.inputs=h->second.frame.inputs;
                        if(h->second.frame.haveBody){f.vel={h->second.frame.vel[0],h->second.frame.vel[1],h->second.frame.vel[2]};f.haveVel=true;f.yawRate=h->second.frame.ang[2];f.haveYaw=true;}}
                    d.f.push(std::move(f));}
            }
            const Step s=d.f.step(o);
            if(s.attach){
                ++driveWouldAttach;
                if(!config.vehicleDriveApply&&now>=driveNotedAt+10000){driveNotedAt=now;note("VEHICLE-DRIVE dry run: a follower would attach to another player's vehicle (vehicle_drive_apply is off)\n");}
            }
            if(applyReady&&(s.spawn||s.attach||d.handle>0))driveApply(it->first,d,s,entity,now);
            if(!kept&&d.f.stage()==Stage::Idle&&d.handle<=0){vehicleTackleUntrack(it->first);it=driveSlots.erase(it);}else ++it;
        }
        if(now>=driveLogAt+10000&&(driveHeard||driveSaid||driveWouldAttach)){driveLogAt=now;
            std::ostringstream o;o<<"VEHICLE-DRIVE said "<<driveSaid<<" (unread "<<driveUnread<<"), heard "<<driveHeard<<" (refused "<<driveRefused<<"), followers "<<driveSlots.size()<<", would attach "<<driveWouldAttach<<", attached "<<driveAttaches<<", detached "<<driveDetaches<<", velocity sets "<<driveSets<<", teleports "<<driveTeleports<<"\n";note(o.str().c_str());}
    }
    // Apply a step: the real vehicle of this driver (asked for with the id "ydrive-<player>"), the controller, the inputs, the velocity, the placement.
    void Runtime::driveApply(uint64_t player,DriveSlot& d,const mod::drivefollow::Step& s,uint64_t entity,uint64_t now){
        if(!parkedApi||!driveReady())return;
        const std::string id="ydrive-"+std::to_string(player);
        if(s.detach||s.handOver){
            vehicleTackleUntrack(player);
            if(d.handle>0){driveApi->detach(d.handle,entity&&driveApi->alive(entity,d.kind));d.handle=0;++driveDetaches;}
            if(s.settle&&entity){mod::drivenative::Transform t;t.position=s.to;t.rotation=s.toRows;driveApi->teleport(entity,t);}
            if(s.detach&&entity)parkedApi->remove(id);
            d.asked=false;
            return;}
        if(s.spawn){
            if(!d.asked||now>d.askedAt+8000){
                mod::parked::Vehicle v;
                v.id=id;v.kind=d.kind;v.at.position=s.to;v.at.rotation=s.toRows;
                d.asked=true;d.askedAt=now;
                parkedApi->spawn(v);
            }
            return;
        }
        if(s.attach&&d.handle<=0){
            std::string why;const int h=driveApi->attach(entity,d.kind,why);
            d.f.attached(h>0,now);if(h>0){d.handle=h;++driveAttaches;note(("VEHICLE-DRIVE attached a follower to "+id+"\n").c_str());}
            else note(("VEHICLE-DRIVE attach refused: "+why+"\n").c_str());
            return;}
        if(d.handle<=0||!entity)return;
        if(s.feed)driveApi->feed(d.handle,s.inputs);
        if(s.setVelocity&&driveApi->setVelocity(d.handle,s.v,s.wz))++driveSets;
        if(s.teleport){mod::drivenative::Transform t;t.position=s.to;t.rotation=s.toRows;if(driveApi->teleport(entity,t))++driveTeleports;}
    }
}
