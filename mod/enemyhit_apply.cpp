#include "enemyhit_apply.h"
#include "actor_layout.h"
#include "mule_goal.h"
#include "mulehit.h"
#include "spawners.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <stdexcept>

namespace mod::enemyhitapply {

const char* text(Verdict v){
    static const char* const k[]={
        "applied via DamageInfo","applied restrain gauge","not authority","stale hit","bad target",
        "duplicate serial","synthetic echo","guarded off","not eligible","native ops unavailable","attacker unknown","damage apply failed"};
    return unsigned(v)<sizeof k/sizeof k[0]?k[unsigned(v)]:"?";
}

Attribution attribute(uint64_t from,uint64_t self,uint64_t body,bool idRead,uint32_t id){
    Attribution a;
    if(from==self)return a;   // this game's own player: no owner, the local porter's credit
    a.owner=body;
#ifndef MUTANT_HITAPPLY_LOCAL_CREDIT
    a.credit=(body&&idRead&&id!=0&&(id&game::GameActor::NoActor)!=game::GameActor::NoActor)?id:game::GameActor::NoActor;
#else
    a.credit=(body&&idRead&&id!=0&&(id&game::GameActor::NoActor)!=game::GameActor::NoActor)?id:0;
#endif
    return a;
}

uint32_t relayDedupeKey(uint64_t from,uint16_t seq,uint32_t eventSerial){
    if(eventSerial!=0)return eventSerial;
    uint64_t h=(from*0x9e3779b97f4a7c15ULL)^(uint64_t(seq)*0xbf58476d1ce4e5b9ULL);
    h^=h>>32;
    uint32_t k=uint32_t(h);
    // Avoid colliding with the synthetic 0x5A..0x5D prefix namespace when synthesizing a dedupe key from (from, seq).
    if(k==0||enemyrelay::isSyntheticPrefix(k))k=(k&((1u<<24)-1u))|(1u<<24);
    return k;
}

bool buildRequest(const enemyhit::Hit& h,const Target& target,damageapply::Request& out){
    if((h.flags&enemyhit::FlagNative)==0)return false;
    const auto& n=h.native;
    if(!enemyrelay::damageApplyAttackOk(n.attackId))return false;
    // The DamageInfo amount is life damage only. A hit that lost conscious/stamina and no life (a knockout) goes through the pool path,
    // where h.stamina stays conscious damage; it is never reinterpreted as life here.
    float amount=h.life;
    if(!std::isfinite(amount)||amount<0.f)return false;
    const bool shove=(n.attackId==0x10b||n.attackId==0x15e);
    // A zero-life shove is applied for its stagger only; if it carries conscious damage, the pools must apply that, not this path.
    if(amount<=0.f&&(!shove||h.stamina>0.f))return false;
    amount=std::min(amount,AmountApplyMax);

    damageapply::Request r;
    r.attack=n.attackId;
    r.amount=amount;
    r.mult=1.f;
    r.a20=1.f;
    // A part index is used only against a skeleton we have counted; with an unknown skeleton (jointCount<=0) any remote joint is
    // refused and the DamageInfo carries "no part" instead.
    r.part=(n.joint>=0&&target.jointCount>0&&n.joint<target.jointCount)?uint32_t(n.joint):0xffffffffu;
    r.noOwner=true;
#ifndef MUTANT_HITAPPLY_WRONG_PREFIX
    r.serialPrefix=enemyrelay::SerialPrefixMule;
#else
    r.serialPrefix=damageapply::SerialPrefix;
#endif

    double pt[3]={double(n.posCm[0])/100.0,double(n.posCm[1])/100.0,double(n.posCm[2])/100.0};
    bool ptOk=std::isfinite(pt[0])&&std::isfinite(pt[1])&&std::isfinite(pt[2])&&(pt[0]!=0.0||pt[1]!=0.0||pt[2]!=0.0);
#ifndef MUTANT_HITAPPLY_NO_SNAP
    if(target.posKnown&&std::isfinite(target.pos[0])&&std::isfinite(target.pos[1])&&std::isfinite(target.pos[2])){
        if(!ptOk){
            for(int i=0;i<3;++i)pt[i]=target.pos[i];
            ptOk=true;
        }else{
            const double dist=std::sqrt(std::pow(pt[0]-target.pos[0],2)+std::pow(pt[1]-target.pos[1],2)+std::pow(pt[2]-target.pos[2],2));
            if(dist>HitPointSnapM)for(int i=0;i<3;++i)pt[i]=target.pos[i];
        }
    }
#endif
    if(!ptOk){
        if(!target.posKnown)return false;
        for(int i=0;i<3;++i)pt[i]=target.pos[i];
    }
    for(int i=0;i<3;++i)r.point[i]=pt[i];

    float norm[3]={float(n.normal[0])/32767.f,float(n.normal[1])/32767.f,float(n.normal[2])/32767.f};
    const double nlen=std::sqrt(double(norm[0])*norm[0]+double(norm[1])*norm[1]+double(norm[2])*norm[2]);
    if(std::isfinite(nlen)&&nlen>1e-5){
        for(int i=0;i<3;++i)r.normal[i]=float(double(norm[i])/nlen);
    }else{
        r.normal[0]=0.f;r.normal[1]=0.f;r.normal[2]=1.f;
    }

    if(std::isfinite(n.impulseMag)&&n.impulseMag>0.f){
        const float mag=std::min(n.impulseMag,ImpulseApplyMax);
        for(int i=0;i<3;++i)r.impulse[i]=float(n.impulse[i])/32767.f*mag;
    }

    if(!damageapply::requestOk(r))return false;
    out=r;
    return true;
}

namespace {
bool targetOk(const Target& t){
    return t.key!=0&&t.actor!=0&&t.entity!=0&&t.damageComp!=0&&t.live&&t.condition!=enemies::Dead;
}
}

bool Engine::injectedSerial(uint32_t serial) const {
    return std::find(injected_.begin(),injected_.end(),serial)!=injected_.end();
}

Outcome Engine::applyDamage(uint64_t from,const enemyhit::Hit& h,const Target& target,const Settings& settings,uint64_t now,uint32_t eventSerial,
                            uint64_t attackerBody,uint32_t attackerId){
    Outcome out;
#ifndef MUTANT_HITAPPLY_NO_AUTH
    if(!target.mine){++c_.notAuthority;out.verdict=Verdict::NotAuthority;return out;}
#endif
#ifndef MUTANT_HITAPPLY_NO_STALE
    if(h.ageMs>enemyrelay::StaleHitMaxMs){++c_.stale;out.verdict=Verdict::Stale;return out;}
#endif
#ifndef MUTANT_HITAPPLY_NO_TARGET
    if(!targetOk(target)){++c_.badTarget;out.verdict=Verdict::BadTarget;return out;}
#endif
#ifndef MUTANT_HITAPPLY_NO_ECHO
    // An echo is one of OUR injected serials by exact value, not any serial that shares a synthetic prefix.
    if(eventSerial!=0&&injectedSerial(eventSerial)){++c_.echoes;out.verdict=Verdict::Echo;return out;}
#endif
#ifndef MUTANT_HITAPPLY_IGNORE_GUARD
    if(!settings.nativeDamageApply){++c_.guardedOff;out.verdict=Verdict::GuardedOff;return out;}
#endif
    damageapply::Request req;
    if(!buildRequest(h,target,req)){++c_.notEligible;out.verdict=Verdict::NotEligible;return out;}
    out.attack=req.attack;
    out.amount=req.amount;
#ifndef MUTANT_HITAPPLY_NO_DEDUPE
    if(from!=0||h.seq!=0||eventSerial!=0){
        if(!dedupe_.count(target.key)&&dedupe_.size()>=DedupeMembersMax)dedupe_.erase(dedupe_.begin());
        const uint32_t dk=relayDedupeKey(from,h.seq,eventSerial);
        if(!dedupe_[target.key].fresh(dk,now)){++c_.duplicates;out.verdict=Verdict::Duplicate;return out;}
    }
#else
    (void)from;(void)now;
#endif
    if(!ops_.damageReady){++c_.unavailable;out.verdict=Verdict::Unavailable;return out;}
    // The credited attacker: the sender's actor id when the caller resolved it (a relayed hit), else this game's own porter. Zero is
    // refused: the handler drops a hit with no credit while damageapply still reports "delivered", so the safe pool path handles it.
    const uint32_t credit=attackerId?attackerId:(ops_.creditId?ops_.creditId():0);
    if(!credit){++c_.unattributed;out.verdict=Verdict::Unattributed;return out;}
    // The context owner is the sender's body when there is one, so the game's damage attribution names the remote attacker; a local hit
    // keeps the previous no-owner context.
    req.noOwner=attackerBody==0;
    const auto res=damageapply::apply(ops_.damage,target.entity,attackerBody,credit,req,serial_);
    out.step=res.step;
    out.serial=res.serial;
    if(res.delivered){
        if(res.serial){injected_.push_back(res.serial);if(injected_.size()>DedupeMembersMax)injected_.pop_front();}
        ++c_.applied;
        out.verdict=Verdict::AppliedDamageInfo;
        return out;
    }
    ++c_.failed;
    out.verdict=Verdict::Failed;
    return out;
}

Outcome Engine::applyRestrain(const enemyhit::Hit& h,const Target& target,const Settings& settings,uint64_t now){
    Outcome out;
    const bool tied=(h.flags&enemyhit::FlagTied)!=0||((h.flags&enemyhit::FlagNative)!=0&&enemyrelay::isRestrainAttack(h.native.attackId));
    if(!tied){++c_.notEligible;out.verdict=Verdict::NotEligible;return out;}
#ifndef MUTANT_HITAPPLY_NO_AUTH
    if(!target.mine){++c_.notAuthority;out.verdict=Verdict::NotAuthority;return out;}
#endif
#ifndef MUTANT_HITAPPLY_NO_STALE
    if(h.ageMs>enemyrelay::StaleHitMaxMs){++c_.stale;out.verdict=Verdict::Stale;return out;}
#endif
#ifndef MUTANT_HITAPPLY_NO_TARGET
    if(!targetOk(target)){++c_.badTarget;out.verdict=Verdict::BadTarget;return out;}
#endif
#ifndef MUTANT_HITAPPLY_RESTRAIN_UNGUARDED
    if(!settings.restrainApply){++c_.restrainGuarded;out.verdict=Verdict::GuardedOff;return out;}
#endif
    if(!ops_.readGauge||!ops_.writeGauge){++c_.unavailable;out.verdict=Verdict::Unavailable;return out;}
    enemyrelay::Gauge g;
    if(!ops_.readGauge(target.damageComp,g)){++c_.restrainFailed;out.verdict=Verdict::Failed;return out;}
    const auto f=enemyrelay::fill(g,g.max);
    if(!f.ok||!ops_.writeGauge(target.damageComp,f.value)){++c_.restrainFailed;out.verdict=Verdict::Failed;return out;}
    out.gaugeBefore=g.value;
    out.gaugeAfter=f.value;
    out.holding=enemyrelay::holdFull(g,f);
    ++c_.restrainApplied;
#ifndef MUTANT_HITAPPLY_NO_HOLD_TRACK
    if(out.holding){
        if(!holds_.count(target.key)&&holds_.size()>=HoldsMax)holds_.erase(holds_.begin());
        holds_[target.key]={target.actor,target.entity,target.damageComp,now+enemyrelay::RestrainHoldMaxMs};
    }
#else
    (void)now;
#endif
    out.verdict=Verdict::AppliedRestrain;
    return out;
}

size_t Engine::tickHolds(uint64_t now,const Settings& settings,const std::function<std::optional<Target>(uint64_t)>& lookup){
    if(!settings.restrainApply||!ops_.readGauge||!ops_.writeGauge){holds_.clear();return 0;}
    size_t maintained=0;
    for(auto it=holds_.begin();it!=holds_.end();){
        const Hold& hold=it->second;
        if(now>=hold.untilMs){it=holds_.erase(it);continue;}
        const auto t=lookup?lookup(it->first):std::nullopt;
        if(!t||!t->mine||!targetOk(*t)||t->actor!=hold.actor||t->entity!=hold.entity||t->damageComp!=hold.damageComp){
            it=holds_.erase(it);continue;
        }
        enemyrelay::Gauge g;
        if(!ops_.readGauge(t->damageComp,g)||!g.decaysFull){it=holds_.erase(it);continue;}
        if(g.value<g.max){
            const auto f=enemyrelay::fill(g,g.max);
            if(f.ok&&ops_.writeGauge(t->damageComp,f.value)){++c_.restrainHeld;++maintained;}
            else{it=holds_.erase(it);continue;}
        }
        ++it;
    }
    return maintained;
}

void Engine::forget(uint64_t key){
    holds_.erase(key);
    dedupe_.erase(key);
}

void Engine::clear(){
    holds_.clear();
    dedupe_.clear();
}

std::string Engine::summary() const {
    std::ostringstream o;
    o<<"damage_applied "<<c_.applied<<" damage_failed "<<c_.failed<<" damage_unavail "<<c_.unavailable<<" unattributed "<<c_.unattributed
     <<" not_auth "<<c_.notAuthority<<" stale "<<c_.stale<<" bad_target "<<c_.badTarget
     <<" deduped "<<c_.duplicates<<" echoes "<<c_.echoes<<" guarded "<<c_.guardedOff
     <<" restrain_applied "<<c_.restrainApplied<<" restrain_guarded "<<c_.restrainGuarded
     <<" restrain_held "<<c_.restrainHeld<<" holds "<<holds_.size();
    return o.str();
}

Target readTarget(const discovery::Sampler& s,uint64_t key,uint64_t actor,bool mine,bool live,uint8_t condition,int jointCount){
    Target t;
    t.key=key;
    t.actor=actor;
    t.mine=mine;
    t.live=live;
    t.condition=condition;
    t.jointCount=jointCount;
    if(!actor||!live)return t;
    t.entity=actorlayout::actorEntity(s,actor);
    if(!t.entity)return t;
    uint64_t d=0,vt=0,owner=0;
    if(s.read(actor+mulehit::ActorDamage,&d,8)&&d&&s.read(d,&vt,8)&&vt==s.base+mulehit::DamageVtable
       &&s.read(d+mulehit::DamageEntity,&owner,8)&&owner==t.entity){
        t.damageComp=d;
    }
    double at[3]{};
    if(s.read(actor+spawners::ActorPosition,at,sizeof at)&&std::isfinite(at[0])&&std::isfinite(at[1])&&std::isfinite(at[2])){
        for(int i=0;i<3;++i)t.pos[i]=at[i];
        t.posKnown=true;
    }
    return t;
}

Ops nativeOps(discovery::Sampler& s){
    Ops o;
    try{
        o.damage=damageapply::nativeOps(s);
        o.damageReady=true;
    }catch(const std::exception& e){
        o.damageReady=false;
        o.damageWhy=e.what();
    }
    // Record the exact serial of every hit we inject before its OnHit, so the capture wraps can drop only the game's echo of it.
    o.damage.noteSynthetic=[](uint32_t serial){mulehit::gate().echo.note(serial);};
    o.creditId=[&s]{return damageapply::creditId(s);};
    o.readGauge=[&s](uint64_t d,enemyrelay::Gauge& g){
        uint64_t vt=0;uint8_t decays=0;
        if(!d||!s.read(d,&vt,8)||vt!=s.base+mulehit::DamageVtable)return false;
        if(!s.read(d+enemyrelay::GaugeMax,&g.max,4)||!s.read(d+enemyrelay::GaugeValue,&g.value,4)||!s.read(d+enemyrelay::GaugeDecaysFull,&decays,1))return false;
        g.decaysFull=decays!=0;
        return true;
    };
    const auto writable=mulegoal::nativeWritable();
    const auto poke=mulegoal::nativePoke();
    o.writeGauge=[&s,writable,poke](uint64_t d,float value){
        uint64_t vt=0;float cur=0;
        if(!d||!std::isfinite(value)||!s.read(d,&vt,8)||vt!=s.base+mulehit::DamageVtable||!s.read(d+enemyrelay::GaugeValue,&cur,4))return false;
        if(!writable(d+enemyrelay::GaugeValue,4))return false;
        poke(d+enemyrelay::GaugeValue,&value,4);
        return true;
    };
    return o;
}

}  // namespace mod::enemyhitapply
