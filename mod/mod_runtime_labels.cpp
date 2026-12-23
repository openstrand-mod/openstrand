// Fewer labels over loaded cargo (cargolabels.h), and the lab's line that fills a truck to see it.
#include "runtime.h"
#include "runtime_headers.h"
#include "cargokinds.h"
#include "cargolabels.h"
#include "gamelayout.h"
#include "hudmarkers.h"
#include "vehicleload.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    mod::cargolabels::Board& Runtime::labelBoard(){static mod::cargolabels::Board b;return b;}   // the HUD's job reads it for as long as the game runs
    void Runtime::tickLabels(uint64_t now){
        if(now<labelsAt+200||!sampler)return;
        labelsAt=now;labelsPace(now);
        const auto show=mod::cargolabels::showOf(config.cargoLabels).value_or(mod::cargolabels::Show::All);
        if(show==mod::cargolabels::Show::All&&!labelsLab){labelBoard().publish({});return;}
        uint64_t manager=0;if(!inWorldNow()||!cargoManagerSlot||!sampler->read(cargoManagerSlot,&manager,8)||!manager)return;
        std::vector<mod::cargolabels::Case> cases;
        for(auto& r:cargoSnap.take(*sampler,manager,cargoManagerVtable,now,mod::activeTimers().cargoFullScanMs)){
            if(r.carrier!=mod::cargolabels::Cart&&r.carrier!=mod::cargolabels::Truck&&r.carrier!=mod::cargolabels::Bike)continue;
            uint64_t handle=0;if(!sampler->read(mod::vehicleload::recordAddress(manager,r.index)+mod::game::DSBaggage2::Handle,&handle,8))continue;
            cases.push_back({handle,r.carrier,r.carrierId,r.hash,r.mission});}
        labelBoard().publish(mod::cargolabels::hidden(cases,show));
        if(labelsLab&&now>=labelsNoted+5000){labelsNoted=now;const auto c=mod::hudmarkers::labelCounts();
            note(("LABELS "+config.cargoLabels+": "+std::to_string(cases.size())+" on vehicles, the HUD has "+std::to_string(c.records)+" records, "+std::to_string(c.cargo)+" of cargo, "+std::to_string(c.hidden)+" left out\n").c_str());}
    }
    // The lab's `labels pace TIMES`: all and none in turn, 3 s each, what a picture takes in each, and the difference pair by pair (the rate drifts
    // by more over a minute than the labels cost).
    void Runtime::labelsPace(uint64_t now){
        auto& p=pace;if(!p.left)return;
        const auto clock=std::chrono::steady_clock::now();
        if(!p.counting){if(now<p.at+1000)return;p.counting=true;p.from=clock;paceFrames=0;return;}   // the labels fade out first
        const double ms=std::chrono::duration<double,std::milli>(clock-p.from).count();if(ms<3000)return;
        const uint64_t frames=paceFrames.exchange(0);p.taken[p.none]=frames?ms/double(frames):0;p.counting=false;p.at=now;
        if(++p.half==2){p.half=0;p.all+=p.taken[0];p.without+=p.taken[1];const double d=p.taken[0]-p.taken[1];p.sum+=d;p.squares+=d*d;++p.pairs;
            if(!--p.left){const double n=p.pairs,mean=p.sum/n,spread=n>1?std::sqrt(std::max(0.0,(p.squares-n*mean*mean)/(n-1))/n):0;char line[200];
                std::snprintf(line,sizeof line,"LABELS pace: all %.3f ms, none %.3f ms, the labels cost %.3f +- %.3f ms a picture over %u pairs\n",p.all/n,p.without/n,mean,spread,p.pairs);note(line);
                config.cargoLabels="all";return;}}
        else p.none=!p.none;   // a pair is all, none; the next one none, all: a steady drift falls out
        config.cargoLabels=p.none?"none":"all";
    }
    // The lab's line (puppet.environment): `labels all|few|none` (and a count every 5 s), `labels crates N` (made around Sam), `labels load`
    // (what lies within 12 m goes onto the nearest truck, as cargo he has carried).
    void Runtime::labelsLine(const std::string& text){
        std::istringstream in(text);std::string verb;in>>verb;labelsLab=true;
        if(mod::cargolabels::showOf(verb)){config.cargoLabels=verb;note(("LABELS "+verb+"\n").c_str());return;}
        if(verb=="pace"){pace={};in>>pace.left;pace.left=std::min(pace.left,200u);pace.at=mod::nowMs();config.cargoLabels="all";note(("LABELS pace begun: "+std::to_string(pace.left)+" pairs\n").c_str());return;}
        const auto here=anchorNow();uint64_t manager=0;if(!here.entity||!cargoManagerSlot||!sampler->read(cargoManagerSlot,&manager,8)||!manager){note("LABELS not in the world\n");return;}
        if(verb=="crates"&&cargoCreate){unsigned n=0;in>>n;n=std::min(n,60u);
            for(unsigned i=0;i<n;++i){mod::puppet::Transform t;const double a=i*0.6,d=2.5+i*0.08;t.position={here.pose.position[0]+d*std::cos(a),here.pose.position[1]+d*std::sin(a),here.pose.position[2]+0.8};t.rotation={1,0,0,0,1,0,0,0,1};
                cargoCreate(mod::cargokinds::Kinds[i%3?0:1].hash,t);}
            note(("LABELS crates asked for: "+std::to_string(n)+"\n").c_str());return;}
#ifndef MOD_FAKE_NETWORK
        if(verb=="load"&&liveWriteReady())try{
            const auto native=mod::vehicleload::nativeLoad(*sampler);const mod::vehicleload::Carrier* truck=nullptr;double best=1e9;const auto all=mod::vehicleload::readCarriers(*sampler,sampler->base);
            for(auto& c:all)if(c.type==mod::vehicleload::TruckCarrier&&c.placed&&c.slot!=mod::vehicleload::NoSlot){const double d=std::hypot(c.at[0]-here.pose.position[0],c.at[1]-here.pose.position[1]);if(d<best){best=d;truck=&c;}}
            if(!truck||best>40){note("LABELS no truck near\n");return;}
            const uint64_t slot=mod::vehicleload::slotOf(*sampler,*truck,truck->slot);unsigned asked=0,full=0;
            for(auto& r:cargoSnap.take(*sampler,manager,cargoManagerVtable,mod::nowMs(),0)){
                if(mod::cargo::location(r)!=mod::cargo::InWorld||std::hypot(r.position[0]-here.pose.position[0],r.position[1]-here.pose.position[1])>12)continue;
                const uint64_t record=mod::vehicleload::recordAddress(manager,r.index);uint32_t flags=0;
                if(sampler->read(record+mod::game::DSBaggage2::Flags,&flags,4)){flags|=0x300;liveWrite(record+mod::game::DSBaggage2::Flags,&flags,4);}   // as if he had carried it
                if(!native.fits(record,slot)){++full;continue;}
                native.queue(mod::vehicleload::request(r.index,truck->id,truck->slot));++asked;}
            note(("LABELS load: "+std::to_string(asked)+" onto the truck "+std::to_string(int(best))+" m away, "+std::to_string(full)+" did not fit\n").c_str());return;
        }catch(const std::exception& e){note((std::string("LABELS load: ")+e.what()+"\n").c_str());return;}
#endif
        note("LABELS unknown line\n");
    }
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
