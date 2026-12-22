#include "bossmirror_glue.h"
#include "boss_layout.h"
#include "btareas.h"
#include "codepatch.h"
#include <chrono>
#include <mutex>
#include "bossapi.h"
#include "btprobe.h"
#include "mule_goal.h"
#include "bt_layout.h"
#include "gamelayout.h"
#include "cutfollow.h"
#include "providers.h"
#include <algorithm>
#include <optional>
#include <utility>
#include <cmath>
#include <cstdio>
#include <cstring>
namespace mod::bossmirror {
namespace {
bool human(uint8_t kind){return kind==ds::broadcast::StoryBossHiggs||kind==ds::broadcast::StoryBossCliff;}
Kind kindOf(uint8_t kind){return kind==ds::broadcast::StoryBossHiggs?Kind::Higgs:Kind::Cliff;}
Kind otherKind(Kind k){return k==Kind::Cliff?Kind::Higgs:Kind::Cliff;}
constexpr unsigned DefeatTries=CopyDefeatTries;
constexpr uint64_t DefeatWaitMs=1000;
#ifdef _WIN32
std::mutex damageLock;
titanfight::DamageStream damage;
codepatch::Group damagePatch("titan damage");
using AppendDamage=void(*)(uint64_t,uint64_t,uint8_t);
AppendDamage appendDamage=nullptr;
uint64_t stamp();
void titanAppend(uint64_t comp,uint64_t info,uint8_t part){
    appendDamage(comp,info,part);
    std::lock_guard<std::mutex> hold(damageLock);
    damage.appendedRow(comp,stamp());
}
std::string installTitanDamage(discovery::Sampler& s){
    if(damagePatch.live())return {};
    const auto call=s.base+titanfight::AppendCall,fn=s.base+titanfight::Append;
    if(image::unmapped(call)||image::unmapped(fn))return "damage call site unavailable";
    static auto* thunk=codepatch::arena().put(codepatch::jump(codepatch::Jump::Ind14,0,reinterpret_cast<uint64_t>(&titanAppend)));
    if(!thunk)return "damage thunk unavailable";
    appendDamage=reinterpret_cast<AppendDamage>(fn);
    std::string why;
    if(!damagePatch.apply({codepatch::code("titan damage append",call,
        codepatch::jump(codepatch::Jump::Call5,call,reinterpret_cast<uint64_t>(thunk)),
        codepatch::jump(codepatch::Jump::Call5,call,fn))},why))return why;
    return {};
}
#endif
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
    humanHits_.clear();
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
bool Glue::titanStrike(const storyboss::Part& p,uint64_t porter,float amount,bool percent){
#ifdef _WIN32
    if(percent){
        std::lock_guard<std::mutex> hold(damageLock);
        if(!damagePatch.live()||damage.component!=p.titanDamage||damage.visitor||stamp()>=damage.until)return false;
    }
#endif
    return ready_&&deliverTitan(s_,ops_,serial_,p,porter,amount,percent,log_);
}
bool deliverTitan(const discovery::Sampler& s,const damageapply::Ops& ops,uint32_t& serial,
                  const storyboss::Part& p,uint64_t porter,float amount,bool percent,const std::function<void(const std::string&)>& log){
    if(!p.titanEntity||!storyboss::titanLifeFor(s,p,storyboss::Floor))return false;
    uint32_t credit=0;if(!s.read(s.base+game::PorterActor::IdSlot,&credit,4))return false;
    const auto part=titanfight::hitPart(s,p.titanEntity,porter,credit);
    if(!part)return false;
    damageapply::Request r;r.attack=damageapply::FinishAttack;r.part=*part;
    if(!s.read(p.titanEntity+game::Entity::Position,r.point,24))return false;
    if(percent){
        float full=0;
        if(!s.read(p.address+storyboss::titan::Full-storyboss::titan::Life,&full,4))return false;
        amount=amount*.01f*full;
    }
    if(!(amount>0&&amount<=1000))return false;
    r.amount=amount;
#ifdef MUTANT_TITAN_NULL_CONTEXT
    porter=0;
#endif
#ifdef MUTANT_TITAN_UNSET_PART
    r.part=0xffffffffu;
#endif
    auto delivery=ops;
#ifdef _WIN32
    delivery.noteSynthetic=[&](uint32_t id){
        std::lock_guard<std::mutex> hold(damageLock);
        if(damage.component==p.titanDamage&&(percent||damage.visitor))damage.expect(id,amount,stamp());
    };
#endif
    const auto result=damageapply::apply(delivery,p.titanEntity,porter,credit,r,serial);
    log("BOSSMIRROR titan part "+std::to_string(*part)+" porter "+std::to_string(credit)
        +" amount "+std::to_string(amount)+" "+damageapply::text(result.step)+"\n");
    return result.delivered;
}
#ifdef _WIN32
namespace {
// Only wrap the catcher request from DSWhaleBombComponent impact. Direct calls from
// other features and the manager's ordinary gazer hunts are untouched.
using HunterCall=void(*)(uint64_t,const double*,float,bool);
HunterCall request=nullptr;
std::mutex hunterLock;
titanfight::Stream hunters;
codepatch::Group hunterPatch("titan hunters");
uint64_t stamp(){
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
void hunterCall(uint64_t manager,const double* at,float radius,bool flag){
    {
        std::lock_guard<std::mutex> hold(hunterLock);
        if(!hunters.native({at[0],at[1],at[2]},flag,stamp()))return;
    }
    request(manager,at,radius,flag);
}
std::string installHunters(discovery::Sampler& s){
    if(hunterPatch.live())return {};
    auto why=btareas::handsPins(s);if(!why.empty())return why;
    const auto call=s.base+titanfight::HunterCallSite,fn=s.base+btareas::HuntersRequest;
    if(image::unmapped(call)||image::unmapped(fn))return "hunter call site unavailable";
    static auto* thunk=codepatch::arena().put(codepatch::jump(codepatch::Jump::Ind14,0,reinterpret_cast<uint64_t>(&hunterCall)));
    if(!thunk)return "hunter thunk unavailable";
    request=reinterpret_cast<HunterCall>(fn);
    const auto item=codepatch::code("catcher request",call,
        codepatch::jump(codepatch::Jump::Call5,call,reinterpret_cast<uint64_t>(thunk)),
        codepatch::jump(codepatch::Jump::Call5,call,fn));
    if(!hunterPatch.apply({item},why))return why;
    return {};
}
}
#endif
bool Glue::stopArena(){
#ifdef _WIN32
    {std::lock_guard<std::mutex> hold(damageLock);damage={};}
    const bool patched=damagePatch.live();
    if(patched)damagePatch.restore();
    {std::lock_guard<std::mutex> hold(hunterLock);hunters={};}
    if(hunterPatch.live()){hunterPatch.restore();return true;}
    return patched;
#endif
    return false;
}
void Glue::arenaTick(storyboss::Local& l,const storyboss::StoryBoss& sb,uint64_t now){
#ifdef _WIN32
    const auto& frame=sb.ownerFrame();
    const bool active=settings_.mirror&&l.available&&!l.settling&&!l.dead&&!l.defeated
        &&l.kind==ds::broadcast::StoryBossTitan&&sb.kind()==l.kind&&storyCopyEntity(l);
    if(!active&&!arenaTried_)return;
    if(active&&!arenaTried_){
        arenaTried_=true;
        std::string why;
        try{why=installHunters(s_);}catch(const std::exception& e){why=e.what();}
        log_(why.empty()?"BOSSMIRROR titan hunter request ready\n":"BOSSMIRROR local hunters: "+why+"\n");
    }
    uint64_t m=0,h=0;titanfight::Frame local;
    const bool pool=active&&s_.read(s_.base+titanfight::Environment,&m,8)&&titanfight::read(s_,m,local);
    const bool mine=pool&&sb.role()==storyboss::Role::Owner;
    const bool copy=pool&&sb.joined()&&frame.have&&titanfight::fresh(now,frame.at)&&frame.arena;
    const bool hooked=pool&&hunterPatch.live()&&s_.read(s_.base+game::HunterManager::Slot,&h,8)&&h;
    bool applied=false;
    std::vector<titanfight::Request> spawn;
    {
        std::lock_guard<std::mutex> hold(hunterLock);
        hunters.select(sb.owner(),sb.fight(),mine&&hooked,false,stamp());
        if(mine){
            local.hunters=hooked;
            if(hooked)hunters.collect(local,stamp());
            l.arena=std::move(local);
        }else if(copy){
            applied=titanfight::follow(*frame.arena,{l.at[0],l.at[2],l.at[1]},hunters.last,
                [m](uint64_t offset,const void* data,size_t size){std::memcpy(reinterpret_cast<void*>(m+offset),data,size);},
                [&](const auto& r){if(hooked)spawn.push_back(r);});
            hunters.drop=applied&&hooked&&frame.arena->hunters;
        }
    }
    if(mine||applied){
        const auto& a=mine?*l.arena:*frame.arena;
        if(now>=arenaLogAt_){
            arenaLogAt_=now+5000;
            char line[224];
            std::snprintf(line,sizeof line,"BOSSMIRROR titan tar %s centre %.2f %.2f %.2f radius %.2f blend %.3f level %.3f hunters %u\n",
                mine?"owner":"copy",a.target.centre[0],a.target.centre[1],a.target.centre[2],a.target.radius,a.blend,a.level,unsigned(a.hunters&&hooked));
            log_(line);
            // The timed event's target can be empty throughout a fight.
            // Sample the local result separately from the frame being followed.
            double centre[3]{};float radius=0,height=0;uint64_t manager=0;
            int phase=-1,huntersUp=-1;
            if(s_.read(s_.base+game::DSCatcherManager::Slot,&manager,8)&&manager)
                s_.read(manager+game::DSCatcherManager::Running,&phase,4);
            if(h)s_.read(h+titanfight::HunterCount,&huntersUp,4);
            if(s_.read(m+titanfight::LocalCentre,centre,24)&&s_.read(m+titanfight::LocalRadius,&radius,4)&&s_.read(m+titanfight::LocalActivation,&height,4)){
                std::snprintf(line,sizeof line,"BOSSMIRROR titan local pool %.2f %.2f %.2f radius %.2f activation %.2f start radius %.2f manager phase %d hunter count %d\n",
                    centre[0],centre[1],centre[2],radius,height,a.start.radius,phase,huntersUp);
                log_(line);
            }
        }
        if(mine)for(auto& r:a.requests)if(r.seq>lastRequest_){
            lastRequest_=r.seq;
            log_("BOSSMIRROR titan hunter request "+std::to_string(r.seq)+" captured\n");
        }
    }
    for(auto& r:spawn){
        request(h,r.at.data(),btareas::HuntersRadius,r.flag);
        log_("BOSSMIRROR titan hunter request "+std::to_string(r.seq)+" replayed\n");
    }
#else
    (void)l;(void)sb;(void)now;
#endif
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
bool HumanHits::send(const damageapply::Ops& ops,uint32_t credit,uint32_t& serial,Hit h,uint64_t now,const Log& log,bool retry){
    const auto& p=h.part;
    if(!human(p.humanKind)||!p.humanActor||!p.humanEntity)return false;
    const Kind k=kindOf(p.humanKind);
    uint32_t flags=0;
    const bool immune=ops.read&&ops.read(p.humanEntity+game::Entity::Flags,&flags,4)&&(flags&0x100);
    auto delivery=ops;
    delivery.noteSynthetic=[&](uint32_t id){
        hook::expect(id,k,hook::scaleTargetOf(k,p.humanActor,p.humanEntity),h.finish,h.use==Use::Copy);
    };
    h.request.trackArrival=true;
    const auto res=damageapply::apply(delivery,p.humanEntity,0,credit,h.request,serial);
    if(!res.delivered){
        log(std::string("BOSSMIRROR human hit not sent: ")+damageapply::text(res.step)+"\n");
        return false;
    }
    pending_.push_back({h,res.serial,now+500,retry,k==Kind::Cliff&&res.mayMerge,immune});
    return true;
}
void HumanHits::clear(){
    for(const auto& job:pending_)hook::receipt(job.serial,true);
    pending_.clear();
}
namespace {
// Sample only the current body. A matching last serial proves the handler accepted this hit.
// Another serial is inconclusive when several visitors hit during the same update.
std::string missedStage(const damageapply::Ops& ops,mod::ImageBase base,const storyboss::Part& p,uint32_t serial){
    using namespace game;
    uint32_t flags=0;
    if(!ops.read||!ops.read(p.humanEntity+Entity::Flags,&flags,4))return "entity flags unavailable";
    if(flags&0x100)return "entity immune at timeout";
    if(!(flags&(1u<<29))||(flags&(1u<<31)))return "entity outside world damage dispatch at timeout";
    if(p.humanKind==ds::broadcast::StoryBossHiggs&&base){
        uint32_t n=0;uint64_t list=0;
        if(ops.read(p.humanEntity+Entity::ComponentCount,&n,4)&&n<=96&&ops.read(p.humanEntity+Entity::Components,&list,8)&&list)
            for(uint32_t i=0;i<n;++i){
                uint64_t comp=0,vt=0;uint32_t last=0,count=0;
                if(!ops.read(list+i*8,&comp,8)||!comp||!ops.read(comp,&vt,8)||vt!=base+DSHiggsDamageComponent::Vtable)continue;
                if(ops.read(comp+DSHiggsDamageComponent::LastSerial,&last,4)&&last==serial&&
                   ops.read(comp+DSHiggsDamageComponent::QueueCount,&count,4))
                    return count?"Higgs accepted hit, queue still busy":"Higgs consumed hit without applier";
            }
    }
    return "game gate or delay unknown";
}
}
void HumanHits::tick(const damageapply::Ops& ops,uint32_t credit,uint32_t& serial,const storyboss::Part* current,
                     Use use,uint64_t now,const Log& log,mod::ImageBase base,float guardedLife){
    if(pending_.empty())return;
    auto jobs=std::move(pending_);
    pending_.clear();
    for(const auto& job:jobs){
        const auto& h=job.hit;
        const auto& p=h.part;
        const auto state=hook::receipt(job.serial,now>=job.due);
        if(state==hook::Arrival::Waiting){pending_.push_back(job);continue;}
        const auto label=std::string("BOSSMIRROR ")+profile(kindOf(p.humanKind)).name+" serial "+std::to_string(job.serial);
        if(state==hook::Arrival::Arrived){log(label+" reached applier\n");continue;}
        const bool same=current&&current->humanActor==p.humanActor&&current->humanEntity==p.humanEntity
            &&current->humanKind==p.humanKind&&current->humanPhase==p.humanPhase&&use==h.use;
        // Defeat already has its own bounded loop, which rechecks the section/phase and life before each blow.
        const bool lethal=h.use==Use::Owner&&!h.finish&&guardedLife>=0&&
            lethalRefused(profile(kindOf(p.humanKind)),false,guardedLife,p.humanPhase);
        const std::string reason=lethal?"lethal guard now active":job.immune?"entity immune at send":job.merge?"Cliff entry may have merged":
            same?missedStage(ops,base,p,job.serial):"target, phase or role unavailable";
        bool again=same&&!lethal&&!job.retry&&!job.merge&&h.use!=Use::Defeat;
#ifdef MUTANT_APPLIER_LETHAL
        again=same&&!job.retry&&!job.merge&&h.use!=Use::Defeat;
#elif defined(MUTANT_APPLIER_STALE)
        again=!job.retry&&!job.merge;
#elif defined(MUTANT_APPLIER_MERGE)
        again=same&&!job.retry;
#elif defined(MUTANT_APPLIER_UNBOUNDED)
        again=same&&!job.merge;
#elif defined(MUTANT_APPLIER_RETRY)
        again=false;
#endif
        log(label+" missed applier after 500 ms: "+reason+(again?", retry once":", no retry")+"\n");
        if(again)send(ops,credit,serial,h,now,log,true);
    }
}
std::function<bool(const storyboss::Part&,const storyboss::Hit&,const std::array<double,3>&)> Glue::applyHit(){
    if(!ready_||!settings_.hits)return nullptr;
    return [this](const storyboss::Part& p,const storyboss::Hit& h,const std::array<double,3>& at){
        if(!p.humanEntity)return false;
        // Higgs's phase-2 scripted finish is not damage: the native applier would floor his life at 1 for a normal entry, so
        // the detour marks the entry kind 6 (only the applier hook can do that) and his game sets the life to 0 and ends him.
        const bool finish=h.kind==game::BossApplier::HiggsKindSpecial;
        if(finish){
            if(!hook::installed()){
                if(!finishNoHookTold_){finishNoHookTold_=true;log_("BOSSMIRROR a relayed finish was refused: the applier hook is not installed\n");}
                return false;
            }
        }
        damageapply::Request r;r.attack=finish?profile(Kind::Higgs).testAttack:h.attack;r.amount=h.amount;r.part=h.part;r.noOwner=false;
        // core axes (x, y up, z) to the game's (x, y flat, z up)
        r.point[0]=at[0];r.point[1]=at[2];r.point[2]=at[1];
        const bool sent=hook::installed()?humanHits_.send(ops_,damageapply::creditId(s_),serial_,
            {p,r,HumanHits::Use::Owner,finish},mod::nowMs(),log_):
            damageapply::apply(ops_,p.humanEntity,0,damageapply::creditId(s_),r,serial_).delivered;
        if(!sent)log_("BOSSMIRROR a relayed hit was not delivered\n");
        if(sent)log_("BOSSMIRROR relayed hit sent: attack "+std::to_string(h.attack)+" amount "+std::to_string(h.amount)+
            (finish?" as the phase-2 finish (kind 6)":"")+"\n");
        return sent;};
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
bool Glue::strikeHuman(const storyboss::Part& p,float amount,bool finish){
    if(!ready_||!p.humanEntity)return false;
    damageapply::Request r;r.attack=profile(kindOf(p.humanKind)).testAttack;r.amount=amount;r.noOwner=true;
    if(!hook::installed())return !finish&&hit(p.humanEntity,r.attack,amount);
    s_.read(p.humanEntity+game::Entity::Position,r.point,sizeof r.point);
    const auto use=defeat_.on&&defeat_.entity==p.humanEntity?HumanHits::Use::Defeat:
        engine_&&engine_->frozen()&&engineEntity_==p.humanEntity?HumanHits::Use::Copy:HumanHits::Use::Owner;
    return humanHits_.send(ops_,damageapply::creditId(s_),serial_,{p,r,use,finish},mod::nowMs(),log_);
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
    if(finishWorld_!=*world){humanHits_.clear();hook::worldChanged();defeat_=Defeat{};finishWorld_=*world;}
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
bool Glue::recordsAttack(AttackWatch& w,uint64_t entity,uint64_t now){
    if(!w.manager&&(!w.triedAt||now>=w.triedAt+1000)){w.triedAt=now;   // the manager and its attack records (a catcher just made may have none yet: again a second later)
        const auto a=btprobe::animationManagerOf(s_,s_.base,entity);
        if(a&&s_.read(a->first+enemyattack::ManagerSlotsAt,&w.slots,8)&&w.slots){
            w.manager=a->first;w.records=a->second;std::vector<std::string> names(w.records);
            for(uint32_t i=0;i<w.records;++i){uint64_t nm=0;char t[48]{};if(s_.read(w.slots+enemyattack::RecordBytes*i,&nm,8)&&nm&&s_.read(nm,t,sizeof t-1))names[i]=t;}
            w.at=enemyattack::attackRecords(names,w.set);w.atNames.clear();for(size_t i:w.at)w.atNames.push_back(names[i]);
            if(w.at.empty())log_("ENEMYATTACK the boss's animation has no attack records: only its distance holds its fight in this game\n");
            else log_("ENEMYATTACK watching "+std::to_string(w.at.size())+" attack records of "+std::to_string(w.records)+"\n");}
        else w.manager=0;}
    if(!w.manager||w.at.empty())return false;
    uint32_t n=0;uint64_t slots=0;   // the same records still (a catcher that grabs is another one after it)
    if(!s_.read(w.manager+enemyattack::ManagerRecordsAt,&n,4)||n!=w.records||!s_.read(w.manager+enemyattack::ManagerSlotsAt,&slots,8)||slots!=w.slots){++attackReads_.moved;return false;}
    attackRecords_.resize(size_t(n)*enemyattack::RecordBytes);
    if(!s_.read(slots,attackRecords_.data(),attackRecords_.size())){++attackReads_.unreadable;return false;}
    ++attackReads_.reads;const int by=enemyattack::attackingBy(attackRecords_.data(),n,w.at);
    if(by<0)return false;++attackReads_.seen;if(size_t(by)<w.atNames.size())attackBy_=w.atNames[size_t(by)];return true;
}
bool Glue::attackingNow(uint64_t entity,uint64_t now,const std::optional<std::array<double,3>>& sam,enemyattack::Set set,bool close){
    auto& w=attackWatch_[entity];w.set=set;w.close=close;
    double p[3]{};double d=-1;
    if(sam&&s_.read(entity+game::Entity::Position,p,24)&&std::isfinite(p[0])&&std::isfinite(p[1])&&std::isfinite(p[2]))
        d=std::sqrt((p[0]-(*sam)[0])*(p[0]-(*sam)[0])+(p[1]-(*sam)[1])*(p[1]-(*sam)[1])+(p[2]-(*sam)[2])*(p[2]-(*sam)[2]));
    w.engage.see(w.close?d:-1,now);if(w.engage.engaged())++attackReads_.engaged;
    const bool records=recordsAttack(w,entity,now);
    return w.engage.engaged()||records;
}
void Glue::storyBodies(bool owner,uint8_t kind,const std::vector<storyboss::Part>& parts){
    storyBodies_.clear();storyKind_=kind;if(!owner)return;
    for(const auto& p:parts){const uint64_t e=p.humanEntity?p.humanEntity:p.titanEntity?p.titanEntity:p.address?entityOfCatcher(p.address):0;
        if(e&&std::find(storyBodies_.begin(),storyBodies_.end(),e)==storyBodies_.end())storyBodies_.push_back(e);}
}
void Glue::attackTick(uint64_t now,const std::vector<uint64_t>& fightMine,const std::optional<std::array<double,3>>& sam){attackBy_.clear();
    std::map<uint64_t,bool> current;
    bool fight=false,story=false;
    for(uint64_t e:fightMine){current[e]=true;fight=attackingNow(e,now,sam,enemyattack::Set::BtCatcher,true)||fight;}
    // The story boss's set by its kind (enemyattack.h); a giant's (whale, titan) distance says nothing of an attack.
    const auto set=storyKind_==ds::broadcast::StoryBossCliff?enemyattack::Set::Cliff:storyKind_==ds::broadcast::StoryBossHiggs?enemyattack::Set::Higgs:storyKind_==ds::broadcast::StoryBossTitan?enemyattack::Set::Titan:enemyattack::Set::StoryCatcher;
    const bool close=storyKind_==ds::broadcast::StoryBossCatcher||storyKind_==ds::broadcast::StoryBossHiggs||storyKind_==ds::broadcast::StoryBossCliff;
    for(uint64_t e:storyBodies_){current[e]=true;story=attackingNow(e,now,sam,set,close)||story;}
    for(auto it=attackWatch_.begin();it!=attackWatch_.end();)if(current.count(it->first))++it;else it=attackWatch_.erase(it);
    storyLock_.setCapped(set!=enemyattack::Set::Titan);   // a titan's grab ends where it began (enemyattack.h)
    fightLock_.see(fight,now);storyLock_.see(story,now);
    auto tell=[&](bool locked,bool& was,const char* what){if(locked==was)return;was=locked;
        char t[160];std::snprintf(t,sizeof t," (looks engaged %llu, records read %llu, attacking %llu, moved %llu, unreadable %llu)\n",(unsigned long long)attackReads_.engaged,
            (unsigned long long)attackReads_.reads,(unsigned long long)attackReads_.seen,(unsigned long long)attackReads_.moved,(unsigned long long)attackReads_.unreadable);
        log_(std::string("ENEMYATTACK ")+what+(locked?" attacks"+(attackBy_.empty()?std::string():" (by "+attackBy_+")")+": the fight stays in this game":" attack is over: the fight may be handed over")+t);};
    tell(fightLock_.locked(now),fightLocked_,"the BT-area catcher");tell(storyLock_.locked(now),storyLocked_,"the story boss");
}
void Glue::finishTick(uint64_t now){
    if(!ready_)return;
    if(!finishWorld())return;
    if(finisher_.pending())finisher_.tick(now,
        [this](uint64_t life,float& out){return s_.read(life,&out,4);},
        [this](uint64_t entity,uint16_t attack){return hit(entity,attack,damageapply::FinishAmount);});
    // The real defeat of a visitor's copy: hits through the game's own path until its death runs (or the tries are spent).
    if(defeat_.on&&now>=defeat_.nextAt){
        // A long gap between looks can also span the receipt deadline. Close the previous blow before sending another.
        if(humanHits_.pending())humanHits_.tick(ops_,damageapply::creditId(s_),serial_,nullptr,HumanHits::Use::Defeat,now,log_,s_.base);
        View v=nativeView(s_,defeat_.kind,defeat_.actor,defeat_.entity);
        const bool done=copyDefeatDone(defeat_.kind,v.realized,v.dead,v.phase,beatenHere_);
        if(done||defeat_.tries>=DefeatTries){
            log_(std::string("BOSSMIRROR the copy's defeat ")+(done?"ran":"was not reached")+" after "+std::to_string(defeat_.tries)+" hit(s)"+
                 (!v.realized?" (the copy is gone)":beatenHere_?" (this game's boss is beaten)":"")+"\n");
            defeat_.on=false;
        }else{
            // its life the owner's beaten one first (the floor), so the game's own hit ends his section, phase or life
            // Cliff's sections: the copy's own count stayed at what its game saw (its life was the owner's), so its next section line
            // would catch the blow. The owner's Cliff has ended them all: the copy's count goes to his last section first.
            if(defeat_.kind==Kind::Cliff){
                uint64_t config=0;float share=0;uint32_t done=0;
                if(s_.read(defeat_.actor+game::DSCliffGameActor::Config,&config,8)&&config&&s_.read(config+game::DSCliffGameActor::ConfigSectionShare,&share,4)&&
                   s_.read(defeat_.actor+game::DSCliffGameActor::Sections,&done,4)){
                    const uint32_t last=cliffLastSection(share);
                    if(last&&done<last){*reinterpret_cast<volatile uint32_t*>(defeat_.actor+game::DSCliffGameActor::Sections)=last;
                        log_("BOSSMIRROR copy defeat: Cliff's sections "+std::to_string(done)+" -> "+std::to_string(last)+" (the owner's ended them all)\n");}
                }
            }
            if(copyDefeatLower(v.life,v.maxLife))try{auto o=nativeOps(s_,defeat_.kind,defeat_.actor,defeat_.entity);if(o.writeLife)o.writeLife(CopyDefeatLife);}catch(const std::exception&){}
            const float before=v.life;
            // Higgs's phase 2 (a multi-phase fight): a normal hit floors his life at 1; his own scripted finish (kind 6) sets
            // it to 0 and runs the game's death, as the owner's game's ending hit did.
            const uint8_t fin=copyDefeatKind(defeat_.kind,v.phase);
            bool finishMarked=false;
            if(fin==game::BossApplier::HiggsKindSpecial){
                if(hook::installed())finishMarked=true;
                else if(!finishNoHookTold_){finishNoHookTold_=true;log_("BOSSMIRROR the copy's finish was not marked: the applier hook is not installed\n");}
            }
            storyboss::Part part;part.humanActor=defeat_.actor;part.humanEntity=defeat_.entity;
            part.humanKind=defeat_.kind==Kind::Higgs?ds::broadcast::StoryBossHiggs:ds::broadcast::StoryBossCliff;
            part.humanPhase=uint8_t(v.phase);
            const bool landed=strikeHuman(part,HitAmountMax,finishMarked);
            const auto a=hook::lastApplier();
            // what the copy was and what its applier did (each try: the game decides; the record says why it did not die)
            char t[256];uint32_t sections=0;
            if(defeat_.kind==Kind::Cliff)s_.read(defeat_.actor+game::DSCliffGameActor::Sections,&sections,4);
            std::snprintf(t,sizeof t,"BOSSMIRROR copy defeat try %u: life %.1f of %.1f, state %u, flags 0x%x, phase %d, sections %u; hit %s%s; applier calls %llu raw %.1f out %.1f\n",
                defeat_.tries+1,double(before),double(v.maxLife),unsigned(v.state),unsigned(v.flags),v.phase,unsigned(sections),landed?"delivered":"not delivered",
                finishMarked?" as the phase-2 finish (kind 6)":"",
                (unsigned long long)a.calls,double(a.raw),double(a.out));
            log_(t);
            ++defeat_.tries;defeat_.nextAt=now+DefeatWaitMs;
        }
    }
}
const storyboss::Part* Glue::storyCopyPart(const storyboss::Local& l){
    // The story catcher alone; the whale's or titan's own part beside the hunters it calls.
    if(l.kind==ds::broadcast::StoryBossCatcher)return l.parts.size()==1&&l.parts[0].catcherId?&l.parts[0]:nullptr;
    const uint8_t type=l.kind==ds::broadcast::StoryBossWhale?2:l.kind==ds::broadcast::StoryBossTitan?3:0xff;
    for(const auto& p:l.parts)if(p.catcherId&&p.catcherType==type)return &p;
    return nullptr;
}
uint64_t Glue::storyCopyEntity(const storyboss::Local& l) const {
    const auto* p=storyCopyPart(l);if(!p)return 0;
    if(l.kind==ds::broadcast::StoryBossCatcher||l.kind==ds::broadcast::StoryBossWhale)return entityOfCatcher(p->address);
    if(l.kind==ds::broadcast::StoryBossTitan&&p->titanDamage&&p->titanEntity){uint64_t owner=0;
        return s_.read(p->titanDamage+game::EntityComponent::Owner,&owner,8)&&owner==p->titanEntity?owner:0;}
    return 0;
}
catchercopy::Ops Glue::catcherOps(uint64_t entity,uint64_t actor,uint64_t life,uint64_t titanDamage){
    catchercopy::Ops o;
#ifdef _WIN32
    discovery::Sampler& s=s_;
    // The AI and its state byte, read the way `btprobe sleep` reads them; nothing when the chain is not the classes read.
    auto ai=[&s,entity]()->std::optional<std::pair<uint64_t,uint8_t>>{
        const auto a=btprobe::aiOfEntity(s,s.base,entity);
        if(!a.why.empty()||!a.ai||!a.sleep)return std::nullopt;
        return std::make_pair(*a.ai,*a.sleep);};
    o.view=[this,&s,entity,life,titanDamage,ai]{
        catchercopy::View v;
        // This game's boss is still this entity (the titan has no catcher base component: its damage component's owner).
        if(titanDamage){uint64_t owner=0;if(!s.read(titanDamage+game::EntityComponent::Owner,&owner,8)||owner!=entity)return v;}
        else if(entityOfCatcher(life)!=entity)return v;
        double p[3];float rot[9];
        if(!s.read(entity+game::Entity::Position,p,24)||!s.read(entity+game::Entity::Rotation,rot,36))return v;
        if(!std::isfinite(p[0])||!std::isfinite(p[1])||!std::isfinite(p[2])||!std::isfinite(rot[3])||!std::isfinite(rot[4]))return v;
        v.pos={p[0],p[2],p[1]};v.yaw=float(std::atan2(double(rot[4]),double(rot[3])));v.realized=true;
        if(const auto a=ai()){v.aiKnown=true;v.aiState=a->second;}
        return v;};
    o.sleep=[this,ai]{const auto a=ai();if(!a||a->second!=0||!aiSleep_)return false;aiSleep_(a->first);return true;};
    o.wake=[this,ai]{const auto a=ai();if(!a||a->second==0||!aiWake_)return false;aiWake_(a->first);return true;};
    o.place=[&s,entity,actor](const std::array<double,3>& at,float yaw){
        bossapi::Transform t{};
        if(!s.read(entity+game::Entity::Position,t.position,24)||!s.read(entity+game::Entity::Rotation,t.basis,36))return false;
        // The current rotation turned about the up axis to the wanted yaw (the boss mirror's way: the game's row convention and any tilt kept).
        const double cur=std::atan2(double(t.basis[4]),double(t.basis[3])),d=double(yaw)-cur,c=std::cos(d),sn=std::sin(d);
        for(int r=0;r<3;++r){const double rx=t.basis[3*r],ry=t.basis[3*r+1];t.basis[3*r]=float(rx*c-ry*sn);t.basis[3*r+1]=float(rx*sn+ry*c);}
        t.position[0]=at[0];t.position[1]=at[2];t.position[2]=at[1];
        for(double v:t.position)if(!std::isfinite(v)||std::fabs(v)>storyboss::MirrorCoordMax)return false;
        // The entity first: the actor's update copies the entity's place into the actor (btprobe place).
        reinterpret_cast<void(*)(uint64_t,const bossapi::Transform*)>(s.base+bossapi::SetTransform)(entity,&t);
        reinterpret_cast<void(*)(uint64_t,const bossapi::Transform*)>(s.base+btprobe::FnActorPlace)(actor,&t);
        return true;};
#else
    (void)entity;(void)actor;(void)life;
#endif
    return o;
}
bool Glue::copyCalls(){
    if(!copyCallsTried_){
        copyCallsTried_=true;
        try{const auto a=mulegoal::nativeAware(s_);aiSleep_=a.sleep;aiWake_=a.wake;}catch(const std::exception& e){copyCallsWhy_=e.what();}
        if(copyCallsWhy_.empty()&&(!aiSleep_||!aiWake_))copyCallsWhy_="the AI's sleep and wake calls are missing";
        if(!copyCallsWhy_.empty())log_("CATCHERCOPY unavailable: "+copyCallsWhy_+": each game's catcher hunts its own Sam\n");
    }
    return copyCallsWhy_.empty()&&aiSleep_&&aiWake_;
}
std::vector<fights::Place> Glue::fightPlaces(const std::vector<bts::Catcher>& mine){
    std::vector<fights::Place> out;fightPoseMine_.clear();
    for(auto& c:mine){
        if(!c.life||out.size()>=fights::MaxCatchers)continue;
        const uint64_t entity=entityOfCatcher(c.life);if(!entity)continue;
        double p[3];float rot[9];
        if(!s_.read(entity+game::Entity::Position,p,24)||!s_.read(entity+game::Entity::Rotation,rot,36))continue;
        if(!std::isfinite(p[0])||!std::isfinite(p[1])||!std::isfinite(p[2])||!std::isfinite(rot[3])||!std::isfinite(rot[4]))continue;
        fights::Place q;q.key=c.key;q.pos={p[0],p[2],p[1]};q.yaw=float(std::atan2(double(rot[4]),double(rot[3])));out.push_back(q);
        fightPoseMine_.push_back({c.key,entity});
    }
    return out;
}
void Glue::fightUnfollow(const char* why){
    for(auto& [id,c]:fightCopies_)if(c.copy)c.copy->leave(why);
    fightCopies_.clear();
}
void Glue::fightCopies(const std::vector<bts::Catcher>& mine,const fights::OwnerPlaces* follow,uint64_t now){
    fightPoseCopies_.clear();
    if(!follow||!settings_.mirror){if(!fightCopies_.empty())fightUnfollow("the visit ended");return;}
    if(!copyCalls())return;
    std::map<uint32_t,bool> seen;
    for(auto& [i,p]:fights::matchPlaces(mine,follow->places)){
        const auto& c=mine[i];if(!c.id||!c.life)continue;
        const uint64_t entity=entityOfCatcher(c.life);if(!entity)continue;
        auto& fc=fightCopies_[c.id];
        if(!fc.copy||fc.entity!=entity){
            if(fc.copy)fc.copy->leave("another catcher");
            fc.copy.reset();fc.entity=fc.actor=0;
            const uint64_t actor=bossapi::catcherActor(s_,c.id,c.type);
            if(!actor)continue;   // looked for again next time
            const std::string why=btprobe::placeCheck(s_,s_.base,actor);
            if(!why.empty()){if(why!=fightCopyWhy_){fightCopyWhy_=why;log_("CATCHERCOPY a fight's catcher cannot follow: "+why+": it hunts this game's Sam\n");}continue;}
            fc.copy=std::make_unique<catchercopy::Copy>(catcherOps(entity,actor,c.life),log_);fc.entity=entity;fc.actor=actor;
        }
        catchercopy::Frame f;
        f.have=now>=follow->at;
        if(f.have){f.pos=p.pos;f.yaw=p.yaw;f.vel=p.vel;f.ageMs=double(now-follow->at);}
        fc.copy->step(f,double(now),true);seen[c.id]=true;
        if(fc.copy->asleep())fightPoseCopies_.push_back({p.key,entity,fc.actor});
    }
    for(auto it=fightCopies_.begin();it!=fightCopies_.end();){
        if(seen.count(it->first)){++it;continue;}
        if(it->second.copy)it->second.copy->leave("the owner's catcher is not followed here");
        it=fightCopies_.erase(it);}
}
void Glue::catcherTick(storyboss::Local& l,storyboss::StoryBoss& sb,uint64_t now,bool ownerDefeated){
    // One boss entity: the story catcher, the whale and the titan (Higgs and Cliff follow by bossmirror.h).
    const uint64_t entity=storyCopyEntity(l);const bool one=entity!=0;
    const bool visiting=sb.role()==storyboss::Role::Visitor&&sb.joined();
    // The owner's catcher place, for its frames (each game reads its own; only the owner's is sent).
    if(entity&&settings_.mirror){
        double p[3];float rot[9];
        if(s_.read(entity+game::Entity::Position,p,24)&&s_.read(entity+game::Entity::Rotation,rot,36)&&std::isfinite(p[0])&&std::isfinite(p[1])&&std::isfinite(p[2])
           &&std::isfinite(rot[3])&&std::isfinite(rot[4])){
            storyboss::Mirror m;m.poseKnown=true;m.pos={p[0],p[2],p[1]};m.yaw=float(std::atan2(double(rot[4]),double(rot[3])));l.mirror=m;
            l.copiesFollow=sb.role()==storyboss::Role::Owner;}
    }
    // The owner's catcher was defeated: this game's catcher is woken before its finishing hit.
    if(ownerDefeated&&copy_)copy_->leave("the owner's catcher was defeated");
    if(entity&&visiting&&settings_.mirror&&!ownerDefeated){
        copyCalls();
        if(copyCallsWhy_.empty()&&(!copy_||copyEntity_!=entity)){
            if(copy_)copy_->leave("another catcher");
            copy_.reset();copyEntity_=copyActor_=0;
            const auto& part=*storyCopyPart(l);   // (entity nonzero: the part is there)
            const uint64_t actor=bossapi::catcherActor(s_,part.catcherId,part.catcherType);
            if(actor){   // (an actor not found yet is looked for again next time)
                const std::string why=btprobe::placeCheck(s_,s_.base,actor);
                if(!why.empty()){copyCallsWhy_=why;log_("CATCHERCOPY unavailable: "+why+": each game's catcher hunts its own Sam\n");}
                else{copy_=std::make_unique<catchercopy::Copy>(catcherOps(entity,actor,part.address,l.kind==ds::broadcast::StoryBossTitan?part.titanDamage:0),log_);copyEntity_=entity;copyActor_=actor;}
            }
        }
        if(copy_){
            const auto& of=sb.ownerFrame();
            catchercopy::Frame f;
            f.have=of.placeAt!=0&&of.mirror.poseKnown&&now>=of.placeAt;
            if(f.have){f.pos=of.mirror.pos;f.yaw=of.mirror.yaw;f.vel=of.mirror.vel;f.ageMs=double(now-of.placeAt);}
            copy_->step(f,double(now),true);
        }
    }else if(copy_){
        copy_->leave(visiting?"the owner's catcher is not followed here":"the visit ended");
        if(!entity||!visiting){copy_.reset();copyEntity_=copyActor_=0;}
    }
    storyPoseMine_=entity&&settings_.mirror&&sb.role()==storyboss::Role::Owner?entity:0;
    storyPoseCopy_=copy_&&copy_->asleep()&&visiting?copyEntity_:0;storyPoseActor_=storyPoseCopy_?copyActor_:0;
    // A visitor's distance is the owner's to know only while its copy follows: else it is to this game's own catcher,
    // hunting this game's Sam, and says nothing about the one the owner runs.
    if(one&&visiting&&!(copy_&&copy_->asleep()))l.bossDistance=storyboss::UnknownDistance;
}
void Glue::tick(storyboss::Local& l,storyboss::StoryBoss& sb,uint64_t now,bool cutscene){
    // The owner's boss was defeated and this visitor's fight ended with it: the copy gets the real defeat so this game's own story credits it.
    const bool ownerDefeated=sb.takeOwnerDefeated();
    beatenHere_=l.defeated;
    if(defeat_.on)sb.holdDefeatQuiet(now);   // this game's boss still stands while it is given the defeat: not a new fight here
    catcherTick(l,sb,now,ownerDefeated);
#ifdef _WIN32
    const bool titan=settings_.hits&&l.available&&!l.settling&&!l.dead&&!l.defeated&&!cutscene
        &&l.kind==ds::broadcast::StoryBossTitan&&sb.kind()==l.kind&&l.parts.size()==1&&storyCopyEntity(l);
    if(titan&&!titanTried_){
        titanTried_=true;
        std::string why;
        try{why=installTitanDamage(s_);}catch(const std::exception& e){why=e.what();}
        log_(why.empty()?"BOSSMIRROR titan damage ready\n":"BOSSMIRROR titan damage unavailable: "+why+"\n");
    }
    if(damagePatch.live()){
        float full=0,total=0,missing=0;
        const bool readable=titan
            &&s_.read(l.parts.front().address+storyboss::titan::Full-storyboss::titan::Life,&full,4)
            &&full>0&&std::isfinite(full);
        const bool copy=readable&&sb.joined()&&storyPoseCopy_==l.parts.front().titanEntity;
        const bool owner=readable&&sb.role()==storyboss::Role::Owner;
        titanfight::DamageStream::Receipt receipt;
        {
            std::lock_guard<std::mutex> hold(damageLock);
            const auto at=stamp();
            damage.select(owner||copy?l.parts.front().titanDamage:0,sb.owner(),sb.fight(),copy,at);
            receipt=damage.last;damage.last={};
            missing=damage.missing(at);
            if(copy)total=damage.take();
        }
        if(receipt.serial)log_("BOSSMIRROR titan queued serial "+std::to_string(receipt.serial)
            +" native "+std::to_string(receipt.native)+" requested "+std::to_string(receipt.requested)
            +" flags "+std::to_string(receipt.flags)+"\n");
        if(missing>0){
            log_("BOSSMIRROR titan no queue entry for "+std::to_string(missing)+(owner?" (guarded writer)\n":" (lab strike)\n"));
            if(owner)sb.missingTitanDamage(l.parts.front(),100.f*missing/full);
            else if(copy)sb.noteTitanDamage(100.f*missing/full); // only an explicit lab strike has a pending serial here
        }
        if(total>0){
            sb.noteTitanDamage(100.f*total/full);
            log_("BOSSMIRROR titan hit captured on the copy: "+std::to_string(total)+" of "+std::to_string(full)+"\n");
        }
    }
#endif
    if(ownerDefeated&&settings_.mirror&&ready_&&engine_){
        // (Also when this game's own cutscene hid the copy: holdUnreadCopy kept it.)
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
        if(settings_.mirror&&sb.role()==storyboss::Role::Owner)storyPoseMine_=entity;   // his pose goes out on the story pose stream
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
                // His skeleton: the frozen copy shows the owner's Higgs's or Cliff's pose (the catcher's pose stream, enemypose.h).
                if(engine_->frozen()){storyPoseCopy_=entity;storyPoseActor_=actor;}
                sb.setLifeOwned(engine_->frozen());
                if(settings_.hits)for(auto& c:hook::take()){
                    storyboss::Hit h;h.attack=c.attack;h.amount=c.amount;h.kind=c.hitKind;
                    // Higgs's Tarry entry carries attack 0; the relay sends the profile's pinned attack so the owner's hit
                    // path can reach his damage component (the finish is kind 6, its damage is not used).
                    if(h.kind==game::BossApplier::HiggsKindSpecial&&!h.attack)h.attack=profile(Kind::Higgs).testAttack;
                    log_("BOSSMIRROR hit captured on the copy: attack "+std::to_string(c.attack)+" amount "+std::to_string(c.amount)+
                         (c.hitKind==game::BossApplier::HiggsKindSpecial?" as the phase-2 finish (kind 6)":"")+
                         (c.hasPoint?" point "+std::to_string(c.point[0])+" "+std::to_string(c.point[1])+" "+std::to_string(c.point[2])+" (boss at "+std::to_string(v.pos[0])+" "+std::to_string(v.pos[2])+" "+std::to_string(v.pos[1])+")":std::string(" no point"))+"\n");
                    if(c.hasPoint&&v.realized)for(unsigned i=0;i<3;++i){
                        // the offset from the boss's root, game axes to the core's (x, z, y)
                        const double root[3]={v.pos[0],v.pos[2],v.pos[1]};
                        h.offset[i]=float(std::clamp(double(c.point[i])-root[i],-300.0,300.0));}
                    sb.noteHit(h,now);
                }
            }
        }else if(engine_&&(engine_->frozen()||engine_->defeated())){engine_->leave("the fight is over");hook::watch(engineKind_,0);sb.setLifeOwned(false);}
    }else if(engine_){
        // The copy is not readable now. A joined visitor's own cutscene can hide it for a moment: let the engine go but keep
        // its actor for the owner's defeat, which may arrive meanwhile. Left the fight: forget it.
        const bool hold=holdUnreadCopy(visiting,human(sb.kind()));
        if(engine_->frozen()||engine_->defeated()||!hold)engine_->leave("no boss copy here");   // once, not every tick of a cutscene
        hook::watch(engineKind_,0);sb.setLifeOwned(false);
        if(!hold)engine_.reset();
    }
    if(humanHits_.pending()){
        const bool copy=visiting&&engine_&&engine_->frozen();
        const bool owner=sb.role()==storyboss::Role::Owner;
        const bool live=isHuman&&l.available&&!cutscene&&!l.dead&&!l.settling&&!l.defeated&&!ownerDefeated&&
            hitOwner_==sb.owner()&&hitFight_==sb.fight()&&(copy||owner)&&l.mirror&&!l.mirror->asleep&&
            !l.mirror->hidden&&l.mirror->state!=2&&l.bossLife>0;
        const auto* current=live?&l.parts.front():nullptr;
        humanHits_.tick(ops_,damageapply::creditId(s_),serial_,current,copy?HumanHits::Use::Copy:HumanHits::Use::Owner,
                        now,log_,s_.base,owner&&!settings_.lethal?l.bossLife:-1.f);
    }
    hitOwner_=sb.owner();hitFight_=sb.fight();
    syncScale(l,sb,now);
}
}
