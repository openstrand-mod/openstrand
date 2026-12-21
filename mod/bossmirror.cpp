#include "bossmirror.h"
#include "image.h"
#include "boss_layout.h"
#include "codepins.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace mod::bossmirror {
namespace {
double dist3(const std::array<double,3>& a,const std::array<double,3>& b){double d=0;for(unsigned i=0;i<3;++i)d+=(a[i]-b[i])*(a[i]-b[i]);return std::sqrt(d);}
double yawErrDeg(float a,float b){
    double d=std::fabs(double(a)-double(b));const double tau=2.0*3.14159265358979323846;
    d=std::fmod(d,tau);if(d>tau/2)d=tau-d;return d*180.0/3.14159265358979323846;}
}
Engine::Engine(Kind k,Ops o,std::function<void(const std::string&)> log):kind_(k),ops_(std::move(o)),log_(log?std::move(log):[](const std::string&){}){}

void Engine::release(const Frame& f,double now,Why why){
    const Profile& p=profile(kind_);
    if(ops_.postOccupied)ops_.postOccupied(false);
    frozen_=false;++counters_.releases;
    if(why==Why::NotHolding)retryUntil_=now+NotHoldRetryMs;
    // Occupied{0} can leave the copy hidden (Higgs in phases 0 and 1): shown once when the owner's boss is visible.
    if(ops_.view&&ops_.setHidden){
        View v=ops_.view();
        if(showAfterRelease(p,v.hidden,f.have,f.have&&f.m.hidden)){ops_.setHidden(false);++counters_.shows;}
    }
    weHid_=false;defeated_=false;defeatAt_=0;phaseBadSince_=-1;lastGauge_=-1;
    log_(std::string("BOSSMIRROR ")+p.name+" copy released: "+text(why)+"\n");
}
void Engine::leave(const char* why){
    if(frozen_&&ops_.postOccupied)ops_.postOccupied(false);
    if(frozen_)++counters_.releases;
    frozen_=false;defeated_=false;weHid_=false;lastGauge_=-1;phaseBadSince_=-1;gate_.reset();
    log_(std::string("BOSSMIRROR copy let go: ")+why+"\n");
}
GuestOut Engine::step(const Frame& f,double now,bool shared,bool cutscene,bool connected){
    const Profile& p=profile(kind_);
    View v=ops_.view?ops_.view():View{};
    GuestIn in;
    in.frozen=frozen_;in.shared=shared;in.realized=v.realized;in.dead=v.dead;in.cutscene=cutscene;in.connected=connected;
    in.frameAgeMs=f.have?f.ageMs:-1;
    if(f.have&&v.realized)in.ownerDistM=dist3(v.pos,f.m.pos);
    // The owner's Higgs has a phase of his own (0..2); his copy in this game follows it (the game changes the phase by its
    // script, never from a written life): set the copy's phase to the owner's, as the game's phase setter does.
    if(kind_==Kind::Higgs&&frozen_&&f.have&&f.bossPhaseKnown&&ops_.setPhase){
        const int want=phaseToSet(kind_,f.bossPhase,v.phase);
        if(want>=0&&ops_.setPhase(want)){
            ++counters_.phases;
            if(ops_.view)v=ops_.view();
            log_(std::string("BOSSMIRROR higgs copy phase -> ")+std::to_string(want)+" (the owner's)\n");
        }
    }
    in.occupied=v.occupied;
    in.retryWait=now<retryUntil_;
    in.refreezeOk=gate_.ok(now);
    in.hidden=v.hidden||v.asleep||(f.have&&(f.m.hidden||f.m.asleep));
    in.gameOccupied=!frozen_&&v.occupied;
    const int ownerPhase=f.bossPhaseKnown?f.bossPhase:-1;
    in.phaseOk=phaseOk(p,ownerPhase)&&phaseOk(p,v.phase);
    if(frozen_&&!in.phaseOk){if(phaseBadSince_<0)phaseBadSince_=now;in.phaseBadMs=now-phaseBadSince_;}else phaseBadSince_=-1;
    // The copy not holding where it is put: 10 m off after 3 teleports in 2 s.
    unsigned recent=0;for(double t:teleports_)if(now-t<NotHoldWindowMs)++recent;
    in.notHolding=frozen_&&f.have&&notHolding(dist3(v.pos,f.m.pos),recent);
    // The defeat hold latches once.
    if(defeatLatch(p,frozen_,defeated_,f.have,f.have&&f.m.defeated,f.have?f.m.state:0)){
        defeated_=true;defeatAt_=now;++counters_.defeats;
        log_(std::string("BOSSMIRROR ")+p.name+" owner's boss defeated: the copy is held\n");
    }
    in.defeated=defeated_;in.defeatMs=defeated_?now-defeatAt_:0;
    const GuestOut out=guestStep(in);
    switch(out.v){
    case Verdict::Freeze:
        if(ops_.postOccupied&&ops_.postOccupied(true)){
            frozen_=true;frozenAt_=now;gate_.reset();gate_.note(now);++counters_.freezes;
            log_(std::string("BOSSMIRROR ")+p.name+" copy frozen\n");
        }
        break;
    case Verdict::Refreeze:
        if(ops_.postOccupied)ops_.postOccupied(true);
        gate_.note(now);++counters_.refreezes;break;
    case Verdict::Release:release(f,now,out.why);break;
    case Verdict::Hold:++counters_.holds;break;
    case Verdict::Place:{
        const double err=dist3(v.pos,f.m.pos);
        const double yawErr=yawErrDeg(v.yaw,f.m.yaw);
        Drive d=band(err,yawErr,now,lastTeleport_);
        if(d!=Drive::None&&ops_.place&&ops_.place(f.m.pos,f.m.yaw,d==Drive::Teleport)){
            ++counters_.places;
            if(d==Drive::Teleport){lastTeleport_=now;teleports_[tHead_]=now;tHead_=(tHead_+1)%NotHoldTeleports;++counters_.teleports;}
        }
        // The hidden follow: not in the defeat hold (the owner's last frame may still say visible).
        #ifndef MUTANT_MIRROR_ENGINE_HIDE_ALWAYS
        if(p.hiddenFollow&&!defeated_&&ops_.setHidden){
#else
        if(ops_.setHidden){
#endif
            const Hide h=hiddenFollow(f.m.hidden,v.hidden,weHid_);
            if(h==Hide::Hide&&ops_.setHidden(true)){weHid_=true;++counters_.hides;}
            else if(h==Hide::Show&&ops_.setHidden(false)){weHid_=false;++counters_.shows;}
        }
        break;}
    case Verdict::None:break;
    }
    #ifdef MUTANT_MIRROR_ENGINE_NO_FREEZE_CHECK
    if(out.v!=Verdict::Release){
#else
    if(frozen_&&out.v!=Verdict::Release){
#endif
        // The life the owner's boss has, on the copy: never below 1 (its own death never runs here).
        if(defeatHide(defeated_,f.have?f.ageMs:-1,v.hidden)&&ops_.setHidden&&ops_.setHidden(true)){weHid_=true;++counters_.hides;}
        if(f.have&&f.lifePercent>=0&&v.maxLife>0&&ops_.writeLife&&!defeated_){
            #ifndef MUTANT_MIRROR_ENGINE_LIFE_ZERO
            const float want=clampLife(f.lifePercent/100.f*v.maxLife,v.maxLife);
#else
            const float want=f.lifePercent/100.f*v.maxLife;
#endif
            if(want>=0&&std::fabs(want-v.life)>=0.5f&&ops_.writeLife(want))++counters_.lifeWrites;
        }
        if(p.gauge&&ops_.postGauge&&f.have&&f.lifePercent>=0&&v.maxLife>0){
            const float own=clampLife(f.lifePercent/100.f*v.maxLife,v.maxLife);
            #ifndef MUTANT_MIRROR_ENGINE_DEFEAT_LIFE
            const float shown=gaugeValue(defeated_,own);
#else
            const float shown=own;
#endif
            #ifdef MUTANT_MIRROR_ENGINE_GAUGE_REPEAT
            lastGauge_=-1;
#endif
            if(gaugeDue(lastGauge_,shown)&&ops_.postGauge(int(shown),int(v.maxLife))){lastGauge_=int(shown);++counters_.gauges;}
        }
    }
    return out;
}
View nativeView(discovery::Sampler& s,Kind kind,uint64_t actor,uint64_t entity){
#ifdef _WIN32
    using namespace mod::game;
    const bool cliff=kind==Kind::Cliff;
        View v;uint64_t vt2=0;
        if(!s.read(actor,&vt2,8)||vt2!=s.base+(cliff?DSCliffGameActor::Vtable:DSHiggsGameActor::Vtable))return v;
        uint32_t f88=0;s.read(actor+BossActor::Flags,&f88,4);
        v.hidden=f88&BossActor::Hidden;v.asleep=f88&BossActor::Asleep;
        uint8_t xf[Entity::TransformSize]{};
        if(!s.read(entity+Entity::Position,xf,24)||!s.read(entity+Entity::Rotation,xf+24,36))return v;
        double p[3];float rot[9];std::memcpy(p,xf,24);std::memcpy(rot,xf+24,36);
        if(!std::isfinite(p[0])||!std::isfinite(p[1])||!std::isfinite(p[2]))return v;
        v.pos={p[0],p[2],p[1]};v.yaw=float(std::atan2(double(rot[4]),double(rot[3])));
        if(cliff){
            uint32_t state=0,flags=0;uint64_t cfg=0;float max=0;
            if(!s.read(actor+DSCliffGameActor::Life,&v.life,4)||!s.read(actor+DSCliffGameActor::Config,&cfg,8)||!cfg||
               !s.read(cfg+DSCliffGameActor::ConfigMaxLife,&max,4))return v;
            s.read(actor+DSCliffGameActor::State,&state,4);s.read(actor+DSCliffGameActor::Flags,&flags,4);
            uint32_t ph=0;s.read(actor+DSCliffGameActor::Phase,&ph,4);
            v.maxLife=max;v.state=uint8_t(state&0xff);v.flags=flags;v.dead=v.state==DSCliffGameActor::StateDead;v.occupied=flags&DSCliffGameActor::Occupied;v.phase=int(ph);
        }else{
            uint8_t ph=0;uint32_t flags=0;
            if(!s.read(actor+DSHiggsGameActor::Phase,&ph,1)||!s.read(actor+DSHiggsGameActor::Life,&v.life,4))return v;
            s.read(actor+DSHiggsGameActor::Flags,&flags,4);
            v.phase=ph;v.flags=flags;v.occupied=flags&DSHiggsGameActor::Occupied;
            // the full life of this phase (phase 3, the ending, has none)
            if(ph<=2)s.read(actor+DSHiggsGameActor::PhaseFull+4ull*ph,&v.maxLife,4);
        }
        uint32_t ef=0;if(s.read(entity+Entity::Flags,&ef,4))v.immune=(ef&(1u<<8))!=0;   // his hit handler drops a hit while this is set
        v.realized=std::isfinite(v.life)&&std::isfinite(v.maxLife);
        return v;
#else
    (void)s;(void)kind;(void)actor;(void)entity;return View{};
#endif
}
storyboss::Mirror mirrorOf(const View& v){
    storyboss::Mirror m;
    m.defeated=v.state==2;m.asleep=v.asleep;m.hidden=v.hidden;m.immune=v.immune;m.poseKnown=v.realized;m.state=v.state;m.flags=v.flags;
    m.pos=v.pos;m.yaw=v.yaw;return m;
}
// The native calls' pins (checked once per image by nativeOps). The Xbox build's own first bytes where its compile differs.
const codepins::Table& pinTable(){
    using namespace mod::game;
    static const codepins::Table pins=[]{
    codepins::Table t={
        {"post to actor",BossCalls::PostToActor,{0x40,0x55,0x57,0x48,0x83,0xec,0x48,0x48,0x8b,0x05},
            {{"xbox",{0x40,0x55,0x56,0x57,0x48,0x83,0xec,0x40,0x49,0x8b,0xf0,0x8b,0xfa,0x48,0x8b,0xe9}}}},
        {"actor teleport",BossCalls::Teleport,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0x48,0x8b,0xd9,0xff,0x50,0x10,0x83,0x7b,0x24,0x02}},
        {"set world transform",BossCalls::SetWorldTransform,{0x48,0x85,0xc9,0x74,0x1c,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xce,0xe0,0xf7,0xff,0x33,0xd2,0x48,0x8b,0xcb,0xe8,0xa4,0xa0,0xff,0xff}},
        {"cliff hidden",DSCliffGameActor::Hidden,{0x40,0x53,0x48,0x83,0xec,0x20,0x0f,0xb6,0xda,0xe8,0xf2,0x23,0x33,0xff,0x80,0xf3,0x01}},
        {"higgs hidden",DSHiggsGameActor::Hidden,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xe8,0xc2,0x23,0x33,0xff,0x48,0x8b,0x57,0x68},
            {{"xbox",{0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xe8,-1,-1,-1,-1,0x48,0x8b,0x57,0x68}}}},
        // The gauge message's constructor and release: the pinned build's own copies take the message in rcx, the Xbox build's
        // RTTI-registered MsgScene constructor and RTTIObject destructor (the build map's hints) take it in rdx.
        {"gauge message",BossGauge::Ctor,{0x48,0x8d,0x05,-1,-1,-1,-1,0xc6,0x41,0x08,0x00,0x48,0x89,0x01},
            {{"xbox",{0x48,0x85,0xd2,0x74,0x12,0x48,0x8d,0x05,-1,-1,-1,-1,0xc6,0x42,0x08,0x00,0x48,0x89,0x02,0xc6,0x42,0x10,0x01,0xc3}}}},
        {"gauge post",BossGauge::Post,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x41,0x56,0x48,0x83,0xec,0x40,0x48,0x8b,0x05},
            {{"xbox",{0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x05}}}},
        {"gauge release",BossGauge::Dtor,{0x48,0x8d,0x05,-1,-1,-1,-1,0x48,0x89,0x01,0xc3},
            {{"xbox",{0x48,0x8d,0x05,-1,-1,-1,-1,0x48,0x89,0x02,0xc3}}}}};
#ifdef MUTANT_BOSSMIRROR_XBOX_BYTES
    for(auto& p:t)p.builds.clear();   // the mutant: the Xbox build is held to the pinned bytes
#endif
    return t;}();
    return pins;
}
// ---- The native calls --------------------------------------------------------------------------------------------------------
Ops nativeOps(discovery::Sampler& s,Kind kind,uint64_t actor,uint64_t entity){
#ifdef _WIN32
    using namespace mod::game;
    static codepins::Once checked;checked.require(s,pinTable(),"boss copy functions");
    const bool cliff=kind==Kind::Cliff;
    const uint64_t vtable=s.base+(cliff?DSCliffGameActor::Vtable:DSHiggsGameActor::Vtable);
    const uint64_t setPlace=s.base+(cliff?DSCliffGameActor::SetPlace:DSHiggsGameActor::SetPlace);
    const uint64_t hiddenFn=s.base+(cliff?DSCliffGameActor::Hidden:DSHiggsGameActor::Hidden);
    uint64_t vt=0,slot=0,hid=0;
    // The actor is the boss's, and its vtable is the pinned one (the calls below are read from it, never guessed).
    if(!s.read(actor,&vt,8)||vt!=vtable||!s.read(vt+BossActor::SlotSetPlace,&slot,8)||slot!=setPlace||
       !s.read(vt+BossActor::SlotHidden,&hid,8)||hid!=hiddenFn)throw std::runtime_error("the boss copy is not the pinned actor");
    uint32_t id=0;if(!s.read(actor+GameActor::Id,&id,4)||id==GameActor::NoActor)throw std::runtime_error("the boss copy has no actor id");
    Ops o;
    auto rd32=[&s](uint64_t a){uint32_t v=0;s.read(a,&v,4);return v;};
    o.view=[&s,kind,actor,entity]{return nativeView(s,kind,actor,entity);};
    o.postOccupied=[&s,id](bool on){
        uint64_t reg=0;if(!s.read(s.base+GameActorManager::Slot,&reg,8)||!reg)return false;
        alignas(16) uint8_t msg[0x40]={};
        const uint64_t mvt=s.base+BossCalls::OccupiedVtable;std::memcpy(msg,&mvt,8);msg[BossCalls::MessageFlag]=on?1:0;
        reinterpret_cast<void(*)(uint64_t,uint32_t,void*,uint8_t)>(s.base+BossCalls::PostToActor)(reg,id,msg,1);
        return true;};
    o.place=[&s,actor,entity,setPlace](const std::array<double,3>& at,float yaw,bool teleport){
        uint8_t cur[Entity::TransformSize]{};
        if(!s.read(entity+Entity::Position,cur,24)||!s.read(entity+Entity::Rotation,cur+24,36))return false;
        double p[3]={at[0],at[2],at[1]};float rot[9];std::memcpy(rot,cur+24,36);
        // The current rotation turned about the up axis to the wanted yaw (keeps the game's own row convention and any tilt).
        const double now=std::atan2(double(rot[4]),double(rot[3])),d=double(yaw)-now,c=std::cos(d),sn=std::sin(d);
        for(int r=0;r<3;++r){const double rx=rot[3*r],ry=rot[3*r+1];rot[3*r]=float(rx*c-ry*sn);rot[3*r+1]=float(rx*sn+ry*c);}
        std::memcpy(cur,p,24);std::memcpy(cur+24,rot,36);
        if(teleport){reinterpret_cast<void(*)(uint64_t,const void*)>(s.base+BossCalls::Teleport)(actor,cur);return true;}
        reinterpret_cast<void(*)(uint64_t,const void*)>(setPlace)(actor,cur);
        reinterpret_cast<void(*)(uint64_t,const void*)>(s.base+BossCalls::SetWorldTransform)(entity,cur);
        return true;};
    o.setHidden=[&s,actor,hiddenFn](bool hidden){
        uint32_t f88=0;if(!s.read(actor+BossActor::Flags,&f88,4))return false;
        if(((f88&BossActor::Hidden)!=0)==hidden)return true;
        reinterpret_cast<void(*)(uint64_t,uint8_t)>(hiddenFn)(actor,hidden?1:0);return true;};
    o.writeLife=[&s,actor,cliff](float life){
        uint32_t chk=0;const uint64_t at=actor+(cliff?DSCliffGameActor::Life:DSHiggsGameActor::Life);
        if(!s.read(at,&chk,4)||!std::isfinite(life))return false;
        *reinterpret_cast<volatile float*>(at)=life;return true;};
    if(!cliff)o.setPhase=[&s,actor](int ph){
        // The game's phase setter 0x2fe3320 for phases 0..2: the same stores (it touches no other component there).
        if(ph<0||ph>2)return false;
        float full=0;if(!s.read(actor+DSHiggsGameActor::PhaseFull+4ull*unsigned(ph),&full,4)||!std::isfinite(full)||!(full>0.f))return false;
        *reinterpret_cast<volatile uint8_t*>(actor+DSHiggsGameActor::Phase)=uint8_t(ph);
        *reinterpret_cast<volatile uint8_t*>(actor+DSHiggsGameActor::PhaseRelease)=0;
        if(ph==0){uint32_t at15c=0;if(s.read(actor+DSHiggsGameActor::PhaseDifficulty,&at15c,4))*reinterpret_cast<volatile uint32_t*>(actor+DSHiggsGameActor::PhaseDifficultyOut)=at15c;}
        *reinterpret_cast<volatile float*>(actor+DSHiggsGameActor::Life)=full;
        return true;};
    // The message's constructor and release take it in rcx on the pinned build and in rdx on the Xbox build (bossmirror.h).
    const bool inRdx=msgInRdx(codepins::buildName(s));
    auto callMsg=[inRdx](uint64_t fn,void* msg){
        if(inRdx)reinterpret_cast<void(*)(void*,void*)>(fn)(nullptr,msg);
        else reinterpret_cast<void(*)(void*)>(fn)(msg);};
    if(cliff)o.postGauge=[&s,entity,callMsg](int life,int max){
        uint64_t mgr=0;if(!s.read(s.base+BossGauge::Manager,&mgr,8)||!mgr)return false;
        // The HUD id: the damage component's HUD object (+0x58) id (+0x314), 0x1fffff when none.
        uint32_t hud=BossGauge::NoId;
        int32_t n=0;uint64_t list=0;
        if(s.read(entity+Entity::ComponentCount,&n,4)&&n>0&&n<=96&&s.read(entity+Entity::Components,&list,8)&&list)
            for(int32_t i=0;i<n;++i){
                uint64_t c=0,cv=0;
                if(!s.read(list+8ull*unsigned(i),&c,8)||!c||!s.read(c,&cv,8)||cv!=s.base+DSCliffDamageComponent::Vtable)continue;
                uint64_t h=0;uint32_t hv=0;
                if(s.read(c+DSCliffDamageComponent::Hud,&h,8)&&h&&s.read(h+DSCliffDamageComponent::HudId,&hv,4))hud=hv;
                break;}
        alignas(16) uint8_t msg[BossGauge::MessageBytes]={};
        callMsg(s.base+BossGauge::Ctor,msg);
        const uint64_t mvt=s.base+BossGauge::Vtable;std::memcpy(msg,&mvt,8);
        const uint32_t type=BossGauge::Type,hash=BossGauge::Hash;
        std::memcpy(msg+BossGauge::SenderType,&type,4);std::memcpy(msg+BossGauge::SenderId,&hud,4);std::memcpy(msg+BossGauge::Identifier,&hash,4);
        std::memcpy(msg+BossGauge::Life,&life,4);std::memcpy(msg+BossGauge::MaxLife,&max,4);std::memset(msg+BossGauge::Tail,0,8);
        reinterpret_cast<void(*)(uint64_t,void*,uint32_t,uint8_t)>(s.base+BossGauge::Post)(mgr,msg,0,0);
        callMsg(s.base+BossGauge::Dtor,msg);
        return true;};
    (void)rd32;
    return o;
#else
    (void)s;(void)kind;(void)actor;(void)entity;throw std::runtime_error("the native boss copy needs the game");
#endif
}
}
