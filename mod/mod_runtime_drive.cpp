#include "runtime.h"
#include "othervehicles.h"
#include "gamelayout.h"
#include <algorithm>
#include <cmath>
#include <sstream>
// The driven follower's glue (drivefollow.h rules, drivenative.h game calls; docs/reference/features/vehicle-drive.md).
// vehicle_drive tracks the other players' vehicles and counts what a follower would do (a dry run: no game call, no
// vehicle). vehicle_drive_apply, off by default until a live run proves the calls, makes a real vehicle for the driver
// (parked.h's request, id "ydrive-<player>"), attaches the follower and applies its steps. A follower attaches only
// while the owner's input bytes arrive (the wire for them is not built: none yet, so the display vehicle stays).
namespace mod_runtime {
    void Runtime::tickVehicleDrive(const mod::puppet::Anchor& anchor,bool event,uint64_t now){
        using namespace mod::drivefollow;
        if(!config.vehicleDrive||!config.othersVehicles||!sampler||!anchor.entity||event)return;
        if(now-driveAt<50)return;
        driveAt=now;
        if(anchor.entity!=drivePorter){drivePorter=anchor.entity;driveSlots.clear();}
        std::vector<Candidate> cands;
        for(auto& s:othersShown){
            const auto& st=s.render.state;
            if(!s.connected||!s.visible||!s.render.visible||(st.vehicle!=1&&st.vehicle!=2))continue;
            Candidate c;c.id=s.id;c.driving=true;c.kind=st.vehicle;
            const auto t=mod::ride::vehicleTransform(st.position,st.vehicleOffset,st.vehicleAngles);c.at=t.position;cands.push_back(c);}
        std::vector<uint64_t> current;for(auto& kv:driveSlots)current.push_back(kv.first);
        const auto here=mod::puppet::transform(anchor.pose).position;
        for(auto id:chooseFollowers(cands,here,current))if(!driveSlots.count(id))driveSlots[id];
        const auto chosen=chooseFollowers(cands,here,current);
        for(auto it=driveSlots.begin();it!=driveSlots.end();){
            auto& d=it->second;const Candidate* c=nullptr;for(auto& x:cands)if(x.id==it->first)c=&x;
            const bool kept=c&&std::find(chosen.begin(),chosen.end(),it->first)!=chosen.end();
            Observation o;o.now=now;o.play=now>150?now-150:0;o.ownerPresent=kept;o.ownerDriving=kept;o.kind=c?c->kind:d.kind;
            o.local=rider.riding()?Seat::Passenger:Seat::None;o.vehicleLive=!config.vehicleDriveApply||d.handle>0;
            o.pos=c?c->at:Vec{};o.clear=true;
            if(kept){
                for(auto& s:othersShown)if(s.id==it->first){
                    const auto& st=s.render.state;Frame f;f.t=now;
                    const auto t=mod::ride::vehicleTransform(st.position,st.vehicleOffset,st.vehicleAngles);
                    f.pos=t.position;f.rows=t.rotation;d.kind=st.vehicle;d.f.push(std::move(f));}
            }
            const Step s=d.f.step(o);
            if(s.attach){
                ++driveWouldAttach;
                if(!config.vehicleDriveApply&&now>=driveNotedAt+10000){driveNotedAt=now;note("VEHICLE-DRIVE dry run: a follower would attach to another player's vehicle (vehicle_drive_apply is off)\n");}
                if(config.vehicleDriveApply)driveApply(it->first,d,s,now);
            }
            else if(d.handle>0&&config.vehicleDriveApply)driveApply(it->first,d,s,now);
            if(!kept&&d.f.stage()==Stage::Idle&&d.handle<=0)it=driveSlots.erase(it);else ++it;
        }
    }
    // Apply a step: the real vehicle of this driver (asked for with the id "ydrive-<player>"), the controller, the velocity, the placement.
    void Runtime::driveApply(uint64_t player,DriveSlot& d,const mod::drivefollow::Step& s,uint64_t now){
        using namespace mod::drivefollow;
        if(!parkedApi)return;
        if(!driveTried){driveTried=true;
#ifdef MOD_FAKE_NETWORK
            driveApi=fakeDriveApi();
#else
            try{driveApi=mod::drivenative::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("VEHICLE-DRIVE unavailable: ")+e.what()+"\n").c_str());health.refuse("vehicle_drive_apply","other players' vehicles are not driven here (the game's vehicle code differs)",mod::nowMs());}
#endif
        }
        if(!driveApi)return;
        const std::string id="ydrive-"+std::to_string(player);
        const auto copies=parkedApi->copies();const auto it=copies.find(id);
        const uint64_t entity=it!=copies.end()?it->second.entity:0;
        if(s.detach||s.handOver){
            if(d.handle>0){driveApi->detach(d.handle,entity&&driveApi->alive(entity,d.kind));d.handle=0;++driveDetaches;}
            if(s.settle&&entity){mod::drivenative::Transform t;t.position=s.to;t.rotation=s.toRows;driveApi->teleport(entity,t);}
            if(s.detach&&entity)parkedApi->remove(id);
            return;}
        if(s.attach&&d.handle<=0){
            if(!entity){   // asked for once: the game makes the copy where the owner is
                if(!d.asked||now>d.askedAt+8000){mod::parked::Vehicle v;v.id=id;v.kind=d.kind;v.at.position=s.to;v.at.rotation=s.toRows;d.asked=true;d.askedAt=now;parkedApi->spawn(v);}
                return;}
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
