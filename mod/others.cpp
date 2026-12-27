#include "others.h"
#include "controls.h"
#include "providers.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace mod::others {
namespace {
puppet::DoubleApi drivesOnly(puppet::DoubleApi api,const uint64_t* entity){api.find=[entity](uint64_t){return *entity;};return api;}
}

// ---- Bodies ---------------------------------------------------------------------------------------------------------
Body::Body(BodyParts parts,std::function<void(const std::string&)> log)
    :settle_(std::move(parts.settle)),own_(std::move(parts.own),log),drive_(drivesOnly(std::move(parts.drive),&entity_),[](const std::string&){}){
    drive_.say(std::move(log));   // the drive's own rows stay quiet (many bodies); a failed placement and its recovery are said
    drive_.walk(true);drive_.enable();   // the porter's animation network, so the body walks (double.h)
}
void Body::world(const puppet::Anchor& porter){
#ifndef MUTANT_BODIES_WORLD_REMOVE
    if(porter_&&porter.entity&&porter.entity!=porter_){   // an unreadable porter (a torn read, the menu) says nothing about the world
        entity_=0;own_.forget();drive_.mirror(nullptr,false);drive_.tick(true,nullptr);porter_=0;
    }
#endif
}
uint64_t Body::tick(const puppet::Anchor& porter,const puppet::Transform* goal,const ds::Animation* sample,bool fresh,double speed,uint32_t actions,uint64_t now,bool mayMake,bool freeze,bool grace,bool event,bool budget){
    heavy_=false;
    world(porter);
    if(freeze){if(event)entity_=own_.tick(porter,true,false,false);return entity_;}
    // Observe events and count settled ticks even while another body's creation has priority.
    const uint64_t before=own_.made();
#ifdef MUTANT_BODIES_EVENT
    event=false;
#endif
    entity_=own_.tick(porter,event,mayMake,budget);if(porter.entity&&porter.pose.available)porter_=porter.entity;
    heavy_=own_.heavy();
    if(own_.made()!=before)++creations_;
    if(event)goal=nullptr;
    if(!entity_){drive_.mirror(nullptr,false);drive_.resumeGrace(false);drive_.tick(true,nullptr);return 0;}
    drive_.resumeGrace(grace);
    // A parked body's acquire builds its animation network (the Double's upgrade, a heavy call): it waits for a tick in
    // which nothing else heavy ran, hidden as it is.
    const bool acquire=goal&&drive_.stage()==puppet::Double::Stage::Parked;
#ifndef MUTANT_BODIES_ACQUIRE_BUDGET
    if(acquire&&(heavy_||!budget))goal=nullptr;
    else
#endif
    if(acquire)heavy_=true;
    if(goal){drive_.mirror(sample,fresh);drive_.tick(true,goal,speed,actions,false);}
    else{
#ifndef MUTANT_BODIES_HIDE
        // Hidden, not handed back: every new acquire builds an animation-network instance the game never frees.
        drive_.mirror(nullptr,false);drive_.tick(true,nullptr,0,0,true);
#endif
    }
    drive_.mirror(nullptr,false);   // the sample lives only for this tick
    if(settle_)settle_(entity_,porter.entity,now);
    return entity_;
}
void Body::remove(){drive_.mirror(nullptr,false);drive_.tick(true,nullptr);own_.remove();entity_=0;}

void Bodies::drive(const std::vector<Want>& wants,const puppet::Anchor& porter,uint64_t now,bool event){
#ifndef MUTANT_BODIES_CROWD_EVENT
    event=event||event_;
#endif
    for(auto& [key,body]:bodies_)body->world(porter);
#ifndef MUTANT_BODIES_EVENT_QUIET
    // The bodies of before an event were removed when it started: none is made until play has settled after it.
    if(event)quiet_=0;else if(quiet_<QuietTicks)++quiet_;
#endif
#ifndef MUTANT_BODIES_REMOVE
    for(auto it=bodies_.begin();it!=bodies_.end();){
        bool wanted=std::any_of(wants.begin(),wants.end(),[&](const Want& w){return w.key==it->first;});
        if(wanted||!porter.entity){++it;continue;}   // no porter: it cannot be told whether the body's world still stands; asked again
        it->second->remove();++removes_;it=bodies_.erase(it);
    }
#endif
    made_=driving_=givenUp_=troubled_=0;
    if(!make_)return;
    bool newThisCall=false,spent=false;
    for(const auto& w:wants){
        auto it=bodies_.find(w.key);
#ifdef MUTANT_BODIES_ONCE
        it=bodies_.end();
#endif
        if(it==bodies_.end()){
            if(w.freeze)continue;   // never make a brand-new body while paused/frozen
            if(quiet_<QuietTicks)continue;
            // One new body object per call: building one looks the game's routines up again, and thirty players
            // arriving in one tick held the game thread for over 5 s (live 2026-11-16).
#ifndef MUTANT_BODIES_ONE_NEW
            if(newThisCall)continue;
#endif
            newThisCall=true;
            auto body=make_(w.key);if(!body)continue;
            if(forcePlace_||forceCreate_){body->force(forcePlace_,forceCreate_);forcePlace_=forceCreate_=0;}
            bodies_[w.key]=std::move(body);it=bodies_.find(w.key);
        }
        auto& body=*it->second;
        bool mayMake=!madeOnce_||now-madeAt_>=MakeEveryMs;
#ifdef MUTANT_BODIES_RATE
        mayMake=true;
#endif
        uint64_t before=body.creations();
#ifndef MUTANT_BODIES_MIX
        const Want& use=w;
#else
        const Want& use=wants.front();
#endif
        if(body.tick(porter,use.goal,use.sample,use.fresh,use.speed,use.actions,now,mayMake,use.freeze,use.grace,event,!spent))++made_;
#ifndef MUTANT_BODIES_BUDGET
        spent=spent||body.heavy();
#endif
        if(body.creations()!=before){madeAt_=now;madeOnce_=true;++makes_;}
        if(body.givenUp())++givenUp_;
        if(body.troubled())++troubled_;
        failures_+=body.takeFailures();
        if(body.driving())++driving_;
    }
}
void Bodies::loaded(std::optional<uint64_t> world){
    if(!world)return;   // unreadable: says nothing
    if(!*world){gap_=true;return;}
#ifndef MUTANT_BODIES_RELOAD
    if(gap_||(world_&&world_!=*world))for(auto& [key,body]:bodies_)body->retryNow();
#endif
    gap_=false;world_=*world;
}
void Bodies::force(unsigned place,unsigned create){
    forcePlace_=place;forceCreate_=create;
    for(auto& [key,body]:bodies_)body->force(place,create);
}

Drive drive(const Shown& shown,bool poses){
    Drive d;
#ifndef MUTANT_OTHERS_STALE
    if(!shown.visible)return d;
#else
    if(!shown.connected)return d;
#endif
    const auto& s=shown.render.state;
    d.shown=true;d.goal=puppet::fromState(s.position,s.yaw);d.speed=std::hypot(s.velocity[0],s.velocity[2]);
    d.actions=uint32_t(s.flags)|(uint32_t(s.action&31)<<16);
    // Riding: the game's riding pose with the vehicle's pitch and roll. No vehicle is drawn for others.
    if(s.vehicle){d.goal.rotation=mod::rotationFromAngles(s.vehicleAngles);d.actions|=uint32_t(s.vehicle)<<puppet::VehicleShift;return d;}
    bool down=(s.flags&ds::Down)!=0,caught=(s.flags&ds::Caught)!=0;
    d.mirror=shown.animation.has_value()&&!down&&!caught;
    if(down){d.speed=0;d.goal=puppet::laidDown(d.goal);d.actions=poses?puppet::DeadPoseBit:(d.actions&puppet::FlagCrouchBit);}
    else if(caught&&poses){d.speed=0;d.actions=puppet::DragPoseBit;}
    else if(poses&&(s.flags&ds::Rest)&&!d.mirror&&d.speed<0.3){d.speed=0;d.actions=puppet::RestPoseBit;}
    return d;
}
void plan(const std::vector<Shown>& shown,bool show,bool poses,bool animation,Plan& out){
    out.drives.clear();out.samples.clear();out.wants.clear();
    out.drives.reserve(shown.size());out.samples.resize(shown.size());out.wants.reserve(shown.size());
    for(size_t i=0;i<shown.size();++i){
        auto d=drive(shown[i],poses);
        if(!show)d.shown=false;
        if(d.shown&&d.mirror&&animation)out.samples[i]=controls::blend(*shown[i].animation);
        out.drives.push_back(d);
    }
    for(size_t i=0;i<shown.size();++i){
        Want w;w.key=shown[i].id;const auto& d=out.drives[i];
        if(d.shown){w.goal=&d.goal;w.speed=d.speed;w.actions=d.actions;
            if(out.samples[i]){w.sample=&*out.samples[i];w.fresh=shown[i].animation->fresh;}}
        out.wants.push_back(w);
    }
}
std::vector<nametag::Named> labels(const std::vector<Shown>& shown,const Bodies& bodies,const std::function<uint64_t(uint64_t)>& bodyFallback){
    std::vector<nametag::Named> out;out.reserve(shown.size());
    for(const auto& v:shown){
        nametag::Named n;n.key=v.id;n.body=bodies.entity(v.id);
#ifndef MUTANT_OTHERS_LABEL_CHARACTER
        if(!n.body&&bodyFallback)n.body=bodyFallback(v.id);
#endif
#ifndef MUTANT_OTHERS_LABEL_BODY
        if(!n.body)continue;   // no body yet (one is made every MakeEveryMs), or the game refused one
#endif
#ifndef MUTANT_OTHERS_LABEL_NAME
        n.name=nametag::fromUtf8(v.name);
#else
        n.name=nametag::fromUtf8(shown.front().name);
#endif
        if(n.name.empty())n.name=u"Porter";
        out.push_back(std::move(n));
    }
    return out;
}

namespace {
uint64_t bodyOf(uint64_t id,const Bodies& bodies,const std::function<uint64_t(uint64_t)>& drawnAs){
    if(const uint64_t e=bodies.entity(id))return e;
#ifndef MUTANT_OTHERS_NO_CHARACTER
    return drawnAs?drawnAs(id):0;
#else
    (void)drawnAs;return 0;
#endif
}
}
std::vector<gear::Wearer> wearers(const std::vector<Shown>& shown,const Bodies& bodies,const std::function<uint64_t(uint64_t)>& drawnAs){
    std::vector<gear::Wearer> out;out.reserve(shown.size());
    for(const auto& v:shown){
        gear::Wearer w;w.key=v.id;w.body=bodyOf(v.id,bodies,drawnAs);
#ifndef MUTANT_OTHERS_WEAR_BODY
        if(!w.body)continue;   // no body yet, or the game refused one
#else
        if(!w.body)w.body=bodies.entity(shown.front().id);
#endif
#ifndef MUTANT_OTHERS_WEAR_MIX
        w.worn=v.worn;
#else
        w.worn=shown.front().worn;
#endif
        out.push_back(std::move(w));
    }
    return out;
}
std::vector<uint64_t> undress(const std::vector<Shown>& shown,const std::vector<uint64_t>& dressed,Plan& plan){
    std::vector<uint64_t> gone;
    for(auto key:dressed){
        if(!key||std::any_of(shown.begin(),shown.end(),[&](const Shown& v){return v.id==key;}))continue;
        gone.push_back(key);
#ifndef MUTANT_OTHERS_UNDRESS
        Want w;w.key=key;plan.wants.push_back(w);
#endif
    }
    return gone;
}
std::vector<bool> Nearest::choose(const std::vector<std::pair<uint64_t,double>>& candidates,size_t limit){
    std::vector<std::pair<double,size_t>> order;order.reserve(candidates.size());
    for(size_t i=0;i<candidates.size();++i){
        double d=candidates[i].second;if(!std::isfinite(d))d=1e300;
#ifndef MUTANT_OTHERS_CARRY_FLAP
        if(held_.count(candidates[i].first))d-=nametag::KeepMetres;
#endif
        order.push_back({d,i});
    }
    std::stable_sort(order.begin(),order.end(),[](const auto& a,const auto& b){return a.first<b.first;});
    std::vector<bool> chosen(candidates.size(),false);held_.clear();
#ifdef MUTANT_OTHERS_CARRY_LIMIT
    limit=candidates.size();
#endif
    for(size_t k=0;k<order.size()&&k<limit;++k){chosen[order[k].second]=true;held_.insert(candidates[order[k].second].first);}
    return chosen;
}
std::vector<Carrier> carriers(const std::vector<Shown>& shown,const Bodies& bodies,const std::function<uint64_t(uint64_t)>& pack,bool show,
                              const std::array<double,3>* viewer,size_t limit,Nearest& nearest,const std::function<uint64_t(uint64_t)>& drawnAs){
    std::vector<Carrier> all;std::vector<std::pair<uint64_t,double>> candidates;
    for(const auto& v:shown){
#ifndef MUTANT_OTHERS_CARRY_HIDDEN
        if(!show||!v.visible)continue;
#else
        (void)show;
#endif
        Carrier c;c.key=v.id;c.body=bodyOf(v.id,bodies,drawnAs);if(!c.body)continue;
        c.pack=pack?pack(v.id):0;
#ifndef MUTANT_OTHERS_CARRY_PACK
        if(!c.pack)continue;
#endif
#ifndef MUTANT_OTHERS_CARRY_MIX
        const Shown& from=v;
#else
        const Shown& from=shown.front();
#endif
        if(from.places){
            c.placed.emplace();
            for(auto& p:*from.places){c.items.push_back({p.item,p.variant});c.placed->push_back(p.rel);}
        }else if(from.carried){
            for(auto& e:*from.carried)if(e.slot==1)for(unsigned i=0;i<e.count&&c.items.size()<stack::Stack::MaxCases;++i)c.items.push_back({e.hash,e.variant});   // 1: BackPack
        }
        if(c.items.empty())continue;
        double d=double(candidates.size());   // without a viewer: as listed
#ifndef MUTANT_OTHERS_CARRY_NEAREST
        if(viewer){const auto& at=v.render.state.position;d=std::sqrt((at[0]-(*viewer)[0])*(at[0]-(*viewer)[0])+(at[1]-(*viewer)[1])*(at[1]-(*viewer)[1])+(at[2]-(*viewer)[2])*(at[2]-(*viewer)[2]));}
#else
        (void)viewer;
#endif
        candidates.push_back({c.key,d});all.push_back(std::move(c));
    }
    auto chosen=nearest.choose(candidates,std::min(limit,MaxCarriers));
    std::vector<Carrier> out;for(size_t i=0;i<all.size();++i)if(chosen[i])out.push_back(std::move(all[i]));
    return out;
}
}
