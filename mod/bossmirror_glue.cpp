#include "bossmirror_glue.h"
#include "bt_layout.h"
#include "gamelayout.h"
#include "cutfollow.h"
#include "providers.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
namespace mod::bossmirror {
namespace {
bool human(uint8_t kind){return kind==ds::broadcast::StoryBossHiggs||kind==ds::broadcast::StoryBossCliff;}
Kind kindOf(uint8_t kind){return kind==ds::broadcast::StoryBossHiggs?Kind::Higgs:Kind::Cliff;}
Kind otherKind(Kind k){return k==Kind::Cliff?Kind::Higgs:Kind::Cliff;}
constexpr unsigned DefeatTries=5;
constexpr uint64_t DefeatWaitMs=1000;
}
bool catcherStillLive(const discovery::Sampler& s,uint64_t entity,uint64_t life,uint64_t vtable,uint32_t actor){
#ifndef MUTANT_FINISH_CATCHER_IDENTITY
    if(!entity||!vtable||life<game::DSCatcherBaseComponent::Life)return false;
    const uint64_t component=life-game::DSCatcherBaseComponent::Life;
    uint64_t vt=0,owner=0;uint32_t id=0;
    return s.read(component,&vt,8)&&vt==s.base+game::DSCatcherBaseComponent::Vtable
        &&s.read(component+game::EntityComponent::Owner,&owner,8)&&owner==entity
        &&s.read(entity,&vt,8)&&vt==vtable&&s.read(entity+game::Entity::ActorId,&id,4)&&id==actor;
#else
    (void)s;(void)entity;(void)life;(void)vtable;(void)actor;return true;
#endif
}
ScalePlan scalePlanFor(bool scaleEnabled,bool hookInstalled,storyboss::Role role,const storyboss::Local& l,unsigned players,float factor){
    ScalePlan plan;
    if(!scaleEnabled||!hookInstalled||role!=storyboss::Role::Owner||!human(l.kind)||l.parts.empty())return plan;
    const auto& p=l.parts[0];
    if(!p.humanActor||!p.humanEntity)return plan;
    const float s=sanitizeScale(factor);
    if(players<=1||!(s<1.f))return plan;
    plan.active=true;
    plan.kind=kindOf(l.kind);
    plan.target=hook::scaleTargetOf(plan.kind,p.humanActor,p.humanEntity);
    plan.factor=s;
    plan.players=players;
    return plan;
}
Glue::Glue(discovery::Sampler& s,GlueSettings g,std::function<void(const std::string&)> log):s_(s),settings_(g),log_(log?std::move(log):[](const std::string&){}){
    try{ops_=damageapply::nativeOps(s_);ready_=true;}
    catch(const std::exception& e){log_(std::string("BOSSMIRROR the game's hit path is not available: ")+e.what()+"\n");}
}
Glue::~Glue(){
    hook::scale(Kind::Cliff,0,1.f);hook::scale(Kind::Higgs,0,1.f);
    if(engine_)hook::watch(engineKind_,0);
}
void Glue::syncScale(const storyboss::Local& l,const storyboss::StoryBoss& sb,uint64_t now){
    const ScalePlan plan=scalePlanFor(settings_.scale,hook::installed(),sb.role(),l,sb.activePlayers(now),sb.activeDamageScale(now));
    if(plan.active){
        hook::scale(otherKind(plan.kind),0,1.f);
        hook::scale(plan.kind,plan.target,plan.factor);
        if(!scaleLast_.active||scaleLast_.kind!=plan.kind||scaleLast_.target!=plan.target||scaleLast_.players!=plan.players||std::fabs(scaleLast_.factor-plan.factor)>1e-4f){
            char pct[32];std::snprintf(pct,sizeof pct,"%.2f",double(plan.factor));
            log_(std::string("BOSSMIRROR ")+profile(plan.kind).name+" damage scale: "+pct+" ("+std::to_string(plan.players)+" players)\n");
        }
        scaleLast_=plan;
    }else{
        hook::scale(Kind::Cliff,0,1.f);hook::scale(Kind::Higgs,0,1.f);
        if(scaleLast_.active)log_(std::string("BOSSMIRROR ")+profile(scaleLast_.kind).name+" damage scale: off\n");
        scaleLast_=ScalePlan{};
    }
}
uint64_t Glue::entityOfCatcher(uint64_t lifeAddress) const {
    uint64_t vt=0,entity=0;
    const uint64_t component=lifeAddress-game::DSCatcherBaseComponent::Life;
    if(!s_.read(component,&vt,8)||vt!=s_.base+game::DSCatcherBaseComponent::Vtable||!s_.read(component+game::EntityComponent::Owner,&entity,8))return 0;
    return entity;
}
bool Glue::hit(uint64_t entity,uint16_t attack,float amount){
    if(!ready_||!entity)return false;
    double at[3]={0,0,0};s_.read(entity+game::Entity::Position,at,24);
    damageapply::Request r;r.attack=attack;r.amount=amount;r.noOwner=true;
    for(unsigned i=0;i<3;++i)r.point[i]=std::isfinite(at[i])?at[i]:0.0;
    auto res=damageapply::apply(ops_,entity,0,damageapply::creditId(s_),r,serial_);
    if(!res.delivered)log_(std::string("BOSSMIRROR a hit was not delivered: ")+damageapply::text(res.step)+"\n");
    return res.delivered;
}
std::function<bool(const storyboss::Part&,const storyboss::Hit&,const std::array<double,3>&)> Glue::applyHit(){
    if(!ready_||!settings_.hits)return nullptr;
    return [this](const storyboss::Part& p,const storyboss::Hit& h,const std::array<double,3>& at){
        if(!p.humanEntity)return false;
        damageapply::Request r;r.attack=h.attack;r.amount=h.amount;r.part=h.part;r.noOwner=false;
        // core axes (x, y up, z) to the game's (x, y flat, z up)
        r.point[0]=at[0];r.point[1]=at[2];r.point[2]=at[1];
        auto res=damageapply::apply(ops_,p.humanEntity,0,damageapply::creditId(s_),r,serial_);
        if(!res.delivered&&!applyTold_){applyTold_=true;log_(std::string("BOSSMIRROR a relayed hit was not delivered: ")+damageapply::text(res.step)+"\n");}
        if(res.delivered)log_("BOSSMIRROR relayed hit applied: attack "+std::to_string(h.attack)+" amount "+std::to_string(h.amount)+"\n");
        return res.delivered;};
}
std::function<bool(const bts::Catcher&)> Glue::finishCatcher(){
    if(!ready_||!settings_.finish)return nullptr;
    return [this](const bts::Catcher& c){
        const uint64_t entity=entityOfCatcher(c.life);if(!entity)return false;
        const bool ok=startFinish(entity,c.life);
        return ok;};
}
std::function<bool(const storyboss::Part&)> Glue::finishPart(){
    if(!ready_||!settings_.finish)return nullptr;
    return [this](const storyboss::Part& p){return finishNow(p);};
}
bool Glue::finishNow(const storyboss::Part& p){
    // The titan has its own damage component (no catcher base component): not through here.
    if(p.titanDamage||!p.address)return false;
    const uint64_t entity=entityOfCatcher(p.address);
    if(!entity){log_("BOSSMIRROR finish: the part's life is not a catcher component's (no entity)\n");return false;}
    const bool ok=startFinish(entity,p.address);
    log_(std::string("BOSSMIRROR finish: the finishing hit ")+(ok?"was delivered":"was not delivered")+"\n");
    return ok;
}
bool Glue::finishWorld(){
    const auto world=cutfollow::nativeWorld(s_);
    if(!world)return false; // No sample: do not retry a native hit.
    finisher_.world(*world);
    if(finishWorld_!=*world){defeat_=Defeat{};finishWorld_=*world;}
    return *world!=0;
}
bool Glue::startFinish(uint64_t entity,uint64_t life){
    if(!finishWorld())return false;
    uint64_t vt=0;uint32_t actor=0;
    if(!s_.read(entity,&vt,8)||!vt||!s_.read(entity+game::Entity::ActorId,&actor,4))return false;
    return finisher_.start(entity,life,mod::nowMs(),
        [this](uint64_t e,uint16_t a){return hit(e,a,damageapply::FinishAmount);},
        [this,entity,life,vt,actor]{
            return catcherStillLive(s_,entity,life,vt,actor);
        });
}
void Glue::finishTick(uint64_t now){
    if(!ready_)return;
    if(!finishWorld())return;
    if(finisher_.pending())finisher_.tick(now,
        [this](uint64_t life,float& out){return s_.read(life,&out,4);},
        [this](uint64_t entity,uint16_t attack){return hit(entity,attack,damageapply::FinishAmount);});
    // The real defeat of a visitor's copy: hits through the game's own path until its death runs (or the tries are spent).
    if(defeat_.on&&now>=defeat_.nextAt){
        View v=nativeView(s_,defeat_.kind,defeat_.actor,defeat_.entity);
        if(!v.realized||v.dead||v.life<=0.f||defeat_.tries>=DefeatTries){
            log_(std::string("BOSSMIRROR the copy's defeat ")+(v.realized&&!v.dead&&v.life>0.f?"was not reached":"ran")+" after "+std::to_string(defeat_.tries)+" hit(s)\n");
            defeat_.on=false;
        }else{
            hit(defeat_.entity,profile(defeat_.kind).testAttack,HitAmountMax);
            ++defeat_.tries;defeat_.nextAt=now+DefeatWaitMs;
        }
    }
}
void Glue::tick(storyboss::Local& l,storyboss::StoryBoss& sb,uint64_t now,bool cutscene){
    // The owner's boss was defeated and this visitor's fight ended with it: the copy gets the real defeat so this game's own story credits it.
    const bool ownerDefeated=sb.takeOwnerDefeated();
    if(ownerDefeated&&settings_.mirror&&ready_&&engine_){
        engine_->leave("the owner's boss was defeated");hook::watch(engineKind_,0);sb.setLifeOwned(false);
        defeat_=Defeat{engineKind_,engineActor_,engineEntity_,now,0,true};
        log_("BOSSMIRROR the owner's boss was defeated: the copy gets the real defeat\n");
    }else if(ownerDefeated&&settings_.finish&&ready_&&!human(l.kind)){
        // A catcher the owner's game ended: this game's own catcher is ended the same way (the owner's fight left it at the floor), so this
        // game's story credits the defeat too.
        for(const auto& p:l.parts)if(finishNow(p))log_("BOSSMIRROR the owner's catcher was defeated: this game's catcher gets the finishing hit\n");
    }
    const bool isHuman=human(l.kind)&&!l.parts.empty()&&l.parts[0].humanActor&&l.parts[0].humanEntity;
    const bool visiting=sb.role()==storyboss::Role::Visitor&&sb.joined();
    if(isHuman&&(l.kind==ds::broadcast::StoryBossHiggs||l.kind==ds::broadcast::StoryBossCliff)){
        const Kind k=kindOf(l.kind);const uint64_t actor=l.parts[0].humanActor,entity=l.parts[0].humanEntity;
        // The owner's boss, read for the frame it posts and for the lethal guard.
        View v=nativeView(s_,k,actor,entity);
        if(v.realized){l.mirror=mirrorOf(v);l.bossLife=v.life;}
        if((settings_.hits||settings_.scale)&&!hookTried_){
            hookTried_=true;
            try{hook::install(s_);}catch(const std::exception& e){log_(std::string("BOSSMIRROR the damage hooks are not installed: ")+e.what()+"\n");}
        }
        if(visiting&&settings_.mirror){
            if(!engine_||engineActor_!=actor||engineKind_!=k){
                if(engine_)engine_->leave("another boss copy");
                hook::watch(engineKind_,0);
                try{engine_=std::make_unique<Engine>(k,nativeOps(s_,k,actor,entity),log_);engineKind_=k;engineActor_=actor;engineEntity_=entity;}
                catch(const std::exception& e){log_(std::string("BOSSMIRROR the boss copy cannot be followed: ")+e.what()+"\n");engine_.reset();}
            }
            if(engine_){
                const auto& of=sb.ownerFrame();
                Frame f;
                f.have=of.have&&of.mirror.poseKnown;
                if(f.have){f.m=of.mirror;f.lifePercent=of.lifePercent;f.bossPhaseKnown=k==Kind::Higgs;f.bossPhase=of.bossPhase?int(of.bossPhase)-1:-1;f.ageMs=double(now-of.at);}
                engine_->step(f,double(now),true,cutscene,true);
                hook::watch(k,engine_->frozen()?actor:0);
                sb.setLifeOwned(engine_->frozen());
                if(settings_.hits)for(auto& c:hook::take()){
                    storyboss::Hit h;h.attack=c.attack;h.amount=c.amount;
                    log_("BOSSMIRROR hit captured on the copy: attack "+std::to_string(c.attack)+" amount "+std::to_string(c.amount)+
                         (c.hasPoint?" point "+std::to_string(c.point[0])+" "+std::to_string(c.point[1])+" "+std::to_string(c.point[2])+" (boss at "+std::to_string(v.pos[0])+" "+std::to_string(v.pos[2])+" "+std::to_string(v.pos[1])+")":std::string(" no point"))+"\n");
                    if(c.hasPoint&&v.realized)for(unsigned i=0;i<3;++i){
                        // the offset from the boss's root, game axes to the core's (x, z, y)
                        const double root[3]={v.pos[0],v.pos[2],v.pos[1]};
                        h.offset[i]=float(std::clamp(double(c.point[i])-root[i],-300.0,300.0));}
                    sb.noteHit(h,now);
                }
            }
        }else if(engine_&&(engine_->frozen()||engine_->defeated())){engine_->leave("the fight is over");hook::watch(engineKind_,0);sb.setLifeOwned(false);}
    }else if(engine_){engine_->leave("no boss copy here");hook::watch(engineKind_,0);sb.setLifeOwned(false);engine_.reset();}
    syncScale(l,sb,now);
}
}
