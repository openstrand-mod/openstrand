#include "enemypuppet.h"
#include "image.h"
#include "boss_layout.h"
#include "codepins.h"
#include "enemy_poses.h"
#include "enemypuppet_layout.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace mod::enemypuppet {
namespace {
double dist3(const Vec3& a,const Vec3& b){double d=0;for(unsigned i=0;i<3;++i)d+=(a[i]-b[i])*(a[i]-b[i]);return std::sqrt(d);}
double yawErrDeg(float a,float b){
    double d=std::fabs(double(a)-double(b));const double tau=2.0*3.14159265358979323846;
    d=std::fmod(d,tau);if(d>tau/2)d=tau-d;return d*180.0/3.14159265358979323846;}
}
Puppet::Puppet(Ops o,std::function<void(const std::string&)> log,std::string name):ops_(std::move(o)),log_(log?std::move(log):[](const std::string&){}),name_(std::move(name)){}
void Puppet::restoreWeapon(){
    if(!ops_.view||!ops_.writeWeapon)return;
    const View now=ops_.view();
    if(enemypuppet::restoreWeapon(weaponPre_,now.weapon,now.state,now.flags88)&&ops_.writeWeapon(0))++counters_.weaponRestores;
}
void Puppet::release(const Frame& f,const Env& env,Lease why){
    // Only a hold we set is ours to end: a game sequence that took the copy is forgotten by the lease before it gets here.
    if(v_.occupied){
        if(ops_.postOccupied)ops_.postOccupied(false);
#ifndef MUTANT_PUPPET_ENGINE_REQUIRED
        if(!bit13Pre_&&ops_.postRequired)ops_.postRequired(false);   // a bit 13 the game set is never cleared by us
#else
        if(ops_.postRequired)ops_.postRequired(false);
#endif
        restoreWeapon();
        // Occupied{0} runs the actor's cutscene hold (vt+0x138), which hides and sleeps it: a copy that was shown and awake is shown and awake again.
#ifndef MUTANT_PUPPET_ENGINE_NO_UNHIDE
        if(ops_.view){const View now=ops_.view();
            if(now.realized&&!now.dead&&(now.hidden||now.asleep)&&!(f.have&&f.dead)){
                if(now.hidden&&ops_.setHidden)ops_.setHidden(false);
                if(now.asleep&&ops_.setAsleep)ops_.setAsleep(false);}}
#endif
    }
    // The authority's copy is dead (or hidden, when asked): ours is not given back alive.
    if(releaseAs(f.have&&f.dead)==ReleaseAs::HideSleep||(why==Lease::ReleaseOwnerHidden&&env.hideWhenOwnerHidden)){
        if(ops_.setHidden)ops_.setHidden(true);
        if(ops_.setAsleep)ops_.setAsleep(true);
    }
    frozen_=false;weHid_=false;++counters_.releases;
    if(why==Lease::ReleaseNotHolding)retryUntil_=env.now+bossmirror::NotHoldRetryMs;
    log_("PUPPET "+name_+" released: "+text(why)+"\n");
}
void Puppet::forget(const char* why){
    if(frozen_){++counters_.forgotten;log_("PUPPET "+name_+" let go: "+why+"\n");}
    frozen_=false;weHid_=false;farOriginal_.reset();
}
Out Puppet::step(const Frame& f,const Env& env){
    Out out;
    v_=ops_.view?ops_.view():View{};
    const View& v=v_;
    const double frameAge=f.have?f.ageMs:-1;
    // ---- An unloaded copy: parked at its authority's place, put back when the frames stop.
    if(!frozen_&&!v.realized){
        if(farRestore(false,farOriginal_.has_value(),frameAge,env.off)){
            if(ops_.farPlace&&ops_.farPlace(*farOriginal_,farOriginalYaw_)){++counters_.farRestores;out.act=Act::FarRestored;}
            farOriginal_.reset();
            return out;
        }
        out.refusal=Refusal::NotRealized;
        if(!env.hold&&!env.mine&&!env.off&&ops_.farPlace&&f.have&&f.realized&&!f.hidden&&!f.dead&&
           farDue(false,frameAge,dist3(v.pos,f.pos),env.now-lastFar_)){
#ifndef MUTANT_PUPPET_ENGINE_ORIGINAL
            if(!farOriginal_){farOriginal_=v.pos;farOriginalYaw_=v.yaw;}
#else
            farOriginal_=v.pos;farOriginalYaw_=v.yaw;
#endif
            if(ops_.farPlace(f.pos,f.yaw)){lastFar_=env.now;++counters_.farPlaces;out.act=Act::FarPlaced;}
            else ++counters_.failed;
        }
        return out;
    }
    if(v.realized&&farOriginal_)farOriginal_.reset();   // it realized: the game's own placement has it now
    if(!frozen_){
        if(env.farOnly)return out;
        EligibleIn e;
        e.mine=env.mine;e.cutscene=env.hold;e.ownerDown=env.ownerDown;
        e.fresh=f.have&&frameAge>=0&&frameAge<FreshMs;
        e.realized=v.realized;e.dead=v.dead;e.hiddenOrAsleep=v.hidden||v.asleep;
        e.heldHere=v.occupied;   // not ours: this puppet is not frozen
        e.inVehicle=v.inVehicle;
        e.ownerRealized=f.realized;e.ownerHidden=f.hidden;
        e.entryErrM=f.have?dist3(v.pos,f.pos):1e9;
        e.ownerSamM=env.ownerSamM;e.ownerFarM=env.ownerFarM;
        e.interested=env.interested;e.slotFree=env.slotFree;
        e.retryWait=env.now<retryUntil_;
        const Refusal r=eligible(e);out.refusal=r;
        if(r!=Refusal::Ok){++counters_.refusals;return out;}
        bit13Pre_=v.required;weaponPre_=v.weapon;
        if(!ops_.postOccupied||!ops_.postOccupied(true)){++counters_.failed;return out;}
        // The message took when the sequence bit is set: a copy without a handler, or one the game changed meanwhile, is left alone.
#ifndef MUTANT_PUPPET_ENGINE_NO_VERIFY
        if(!ops_.view||!ops_.view().occupied){
            ++counters_.failed;log_("PUPPET "+name_+": the Occupied message did not set the sequence bit; left as it is\n");return out;}
#endif
        frozen_=true;weHid_=false;++counters_.freezes;
        for(double& t:teleports_)t=-1e18;
        log_("PUPPET "+name_+" frozen\n");
        out.act=Act::Froze;return out;
    }
    // ---- Frozen: the lease, then the place.
    LeaseIn l;
    l.frozenByUs=true;l.hold=env.hold;l.off=env.off;l.mine=env.mine;l.bit14Now=v.occupied;l.realized=v.realized;
    l.ownerGuard=f.have;l.ownerRealized=f.realized;l.ownerHidden=f.hidden;l.inVehicle=v.inVehicle;
    l.ownerSamM=env.ownerSamM;l.ownerFarM=env.ownerFarM;l.frameAgeMs=f.have?f.ageMs:1e9;l.distM=env.distM;
    out.lease=lease(l);
    if(out.lease==Lease::Hold){++counters_.holds;out.act=Act::Held;return out;}
    if(out.lease==Lease::ForgetTaken){
        frozen_=false;weHid_=false;++counters_.forgotten;out.act=Act::Forgot;
        log_("PUPPET "+name_+" taken by a game sequence: forgotten, nothing posted\n");return out;}
    if(releases(out.lease)){release(f,env,out.lease);out.act=Act::Released;return out;}
    if(!f.have||frameAge<0||frameAge>=FreshMs){++counters_.holds;out.act=Act::Held;return out;}   // late frames: held where it is
    const double err=dist3(v.pos,f.pos),yawErr=yawErrDeg(v.yaw,f.yaw);
    unsigned recent=0;for(double t:teleports_)if(env.now-t<bossmirror::NotHoldWindowMs)++recent;
    if(notHolding(err,recent)){release(f,env,Lease::ReleaseNotHolding);out.lease=Lease::ReleaseNotHolding;out.act=Act::Released;return out;}
    const Drive d=band(err,yawErr,env.now,lastTeleport_);
    if(d!=Drive::None&&!env.noPlace&&ops_.place&&ops_.place(f.pos,f.yaw,d==Drive::Teleport)){
        ++counters_.places;out.act=Act::Placed;
        if(d==Drive::Teleport){lastTeleport_=env.now;teleports_[tHead_]=env.now;tHead_=(tHead_+1)%bossmirror::NotHoldTeleports;++counters_.teleports;}
    }
    return out;
}
// ---- The fleet ----------------------------------------------------------------------------------------------------------------------
Fleet::Fleet(OpsFor o,std::function<void(const std::string&)> log):opsFor_(std::move(o)),log_(log?std::move(log):[](const std::string&){}){}
void Fleet::add(const Counters& c){
    total_.freezes+=c.freezes;total_.releases+=c.releases;total_.forgotten+=c.forgotten;total_.places+=c.places;total_.teleports+=c.teleports;total_.holds+=c.holds;
    total_.refusals+=c.refusals;total_.farPlaces+=c.farPlaces;total_.farRestores+=c.farRestores;total_.weaponRestores+=c.weaponRestores;total_.failed+=c.failed;
}
unsigned Fleet::frozen() const {unsigned n=0;for(const auto& kv:p_)if(kv.second.puppet.frozen())++n;return n;}
bool Fleet::frozen(uint64_t key) const {auto it=p_.find(key);return it!=p_.end()&&it->second.puppet.frozen();}
void Fleet::tick(const std::vector<Member>& members,const FleetEnv& fe){
    hold_=hold_state_.step(fe.cutscene,fe.now);
    // A member that is not listed any more: forgotten (nothing posted: the actor may be gone).
    for(auto it=p_.begin();it!=p_.end();){
        bool listed=false;for(const auto& m:members)if(m.key==it->first){listed=true;break;}
        if(listed){++it;continue;}
        // A copy this game stopped following is given back when it can still be read (a freed actor reads as not ours: nothing is posted).
        if(it->second.puppet.frozen()){
            auto ops=opsFor_?opsFor_(it->first):std::nullopt;
            if(ops){it->second.puppet.bind(*ops);Env env;env.now=fe.now;env.off=true;Frame f;it->second.puppet.step(f,env);}
        }
        it->second.puppet.forget("no longer followed");add(it->second.puppet.counters());it=p_.erase(it);
    }
    // The slot book: the nearest loaded members of members this game does not hold.
    std::vector<SlotCand> cand;
    for(const auto& m:members)if(!m.mine&&m.loaded)cand.push_back({m.key,m.distM,true});
    slots_.update(cand,fe.cap);
    unsigned far=0;
    for(const auto& m:members){
        auto ops=opsFor_?opsFor_(m.key):std::nullopt;
        auto it=p_.find(m.key);
        if(!ops){if(it!=p_.end()){it->second.puppet.forget("the actor is not known");add(it->second.puppet.counters());p_.erase(it);}continue;}
        const bool slotted=slots_.has(m.key);
        const bool parked=!m.loaded&&!m.mine&&m.distM>=0&&m.distM<=fe.farReachM&&far<fe.farCap;
        // A frozen puppet is stepped even when it left the book (its lease says whether it goes).
        if(it==p_.end()){
            if(!slotted&&!parked&&!m.mine)continue;
            it=p_.emplace(m.key,Entry{Puppet(*ops,log_,std::to_string(m.key))}).first;
        }else it->second.puppet.bind(*ops);
        Env env;env.now=fe.now;env.hold=hold_==1;env.off=fe.off;env.mine=m.mine;env.ownerDown=m.ownerDown;env.distM=m.distM<0?1e9:m.distM;
        env.ownerSamM=m.ownerSamM;env.ownerFarM=fe.ownerFarM;env.interested=slotted;env.slotFree=slotted;env.hideWhenOwnerHidden=fe.hideWhenOwnerHidden;
        env.noPlace=m.noPlace;env.farOnly=!slotted&&!it->second.puppet.frozen();
        if(parked)++far;
        const Counters before=it->second.puppet.counters();
        it->second.puppet.step(m.frame,env);
        (void)before;
    }
    // Totals: the sum of the live puppets' counters and what the forgotten ones left.
}
void Fleet::releaseAll(double now,const char* why){
    for(auto& kv:p_){
        if(!kv.second.puppet.frozen())continue;
        auto ops=opsFor_?opsFor_(kv.first):std::nullopt;
        if(!ops){kv.second.puppet.forget(why);continue;}
        kv.second.puppet.bind(*ops);
        Env env;env.now=now;env.off=true;env.hold=hold_==1;
        Frame f;
        kv.second.puppet.step(f,env);
    }
    log_(std::string("PUPPET every copy released (")+why+")\n");
}
// ---- The native calls ---------------------------------------------------------------------------------------------------------------
View nativeView(discovery::Sampler& s,uint64_t actor,uint64_t entity){
    View v;
#ifdef _WIN32
    using namespace mod::game;
    uint64_t vt=0;
    if(!actor||!s.read(actor,&vt,8)||vt!=s.base+DSMuleGameActor::Vtable)return v;
    uint8_t live=0;if(!s.read(actor+GameActor::Live,&live,1)||!live)return v;
    uint32_t state=0,seq=0,f88=0;
    if(!s.read(actor+DSMuleGameActor::LifeState,&state,4)||!s.read(actor+DSMuleGameActor::LifeFlags,&seq,4))return v;
    s.read(actor+PuppetMule::Flags,&f88,4);
    v.state=state;v.flags88=f88;v.dead=state==3||state==5;
    v.hidden=(f88&PuppetMule::HiddenBit)!=0;v.asleep=(f88&PuppetMule::AsleepBit)!=0;
    v.occupied=(seq&PuppetMule::SeqOccupied)!=0;v.required=(seq&PuppetMule::SeqRequired)!=0;
    double p[3]{};float rot[9]{};
    if(entity&&s.read(entity+Entity::Position,p,24)&&s.read(entity+Entity::Rotation,rot,36)){
        v.realized=true;v.yaw=float(enemyposes::heading(std::array<float,9>{rot[0],rot[1],rot[2],rot[3],rot[4],rot[5],rot[6],rot[7],rot[8]}));
    }else{
        // No entity: the actor's own place (a WorldTransform at +0x28).
        if(!s.read(actor+PuppetMule::PlaceAt,p,24))return v;
    }
    if(!std::isfinite(p[0])||!std::isfinite(p[1])||!std::isfinite(p[2]))return View{};
    v.pos={p[0],p[1],p[2]};
    if(entity&&v.realized){
        // The weapon component's flag, found by the component's vtable in the entity's list.
        int32_t n=0;uint64_t list=0;
        if(s.read(entity+Entity::ComponentCount,&n,4)&&n>0&&n<=96&&s.read(entity+Entity::Components,&list,8)&&list)
            for(int32_t i=0;i<n;++i){
                uint64_t c=0,cv=0;
                if(!s.read(list+8ull*unsigned(i),&c,8)||!c||!s.read(c,&cv,8)||cv!=s.base+PuppetMule::WeaponComponentVtable)continue;
                s.read(c+PuppetMule::WeaponFlag,&v.weapon,1);break;}
    }
#else
    (void)s;(void)actor;(void)entity;
#endif
    return v;
}
// The calls nativeOps makes and the handler that proves the weapon flag, each pinned with its entry. The Xbox app's build
// (docs/design/xbox.md) compiles four of them otherwise: PostToActor keeps the message in rsi (no stack cookie), the MULE teleport
// inlines the actor teleport (its unused third argument is gone), the hidden setter saves rsi in the home slot, and the weapon's
// Occupied handler (a jump to this body in the pinned build) sets the flag +0x268 itself.
const codepins::Table& nativePins(){
    using namespace mod::game;
    static const codepins::Table pins={
        {"post to actor",BossCalls::PostToActor,{0x40,0x55,0x57,0x48,0x83,0xec,0x48,0x48,0x8b,0x05},
            {{"xbox",{0x40,0x55,0x56,0x57,0x48,0x83,0xec,0x40,0x49,0x8b,0xf0,0x8b,0xfa,0x48,0x8b,0xe9}}}},
        {"occupied message",BossCalls::OccupiedCtor,{0x48,0x85,0xd2,0x74,0x12,0x48,0x8d,0x05,-1,-1,-1,-1,0xc6,0x42,0x08,0x00,0x48,0x89,0x02,0xc6,0x42,0x10,0x00,0xc3}},
        {"mule teleport",PuppetMule::FnTeleport,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x81,0xec,0xa0,0x00,0x00,0x00,0x48,0x8b,0x05},
            {{"xbox",{0x40,0x53,0x48,0x81,0xec,0xa0,0x00,0x00,0x00,0x48,0x8b,0x05}}}},
        {"actor teleport",BossCalls::Teleport,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0x48,0x8b,0xd9,0xff,0x50,0x10,0x83,0x7b,0x24,0x02}},
        {"set world transform",BossCalls::SetWorldTransform,{0x48,0x85,0xc9,0x74,0x1c,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,-1,-1,-1,-1,0x33,0xd2,0x48,0x8b,0xcb,0xe8}},
        {"mule set place",PuppetMule::FnSetPlace,{0xc5,0xf8,0x10,0x02,0xc5,0xf8,0x11,0x41,0x28,0xc5,0xfb,0x10,0x4a,0x10,0x4c,0x8d,0x42,0x18}},
        {"mule hidden",PuppetMule::FnHidden,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05}}}},
        {"actor sleep",PuppetMule::FnSleep,{0x44,0x8b,0x81,0x88,0x00,0x00,0x00,0x41,0x8b,0xc0,0xd1,0xe8,0x24,0x01,0x3a,0xc2,0x74,0x45}},
        {"mule weapon occupied",PuppetMule::FnWeaponOccupied,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xda,0x48,0x8b,0xf9,0xe8},
            // push rbx ; sub rsp,0x20 ; cmp byte [rdx+0x10],0 ; mov rbx,rcx ; setne al ; mov [rcx+0x268],al
            {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x80,0x7a,0x10,0x00,0x48,0x8b,0xd9,0x0f,0x95,0xc0,0x88,0x81,0x68,0x02,0x00,0x00}}}}};
    return pins;
}
Ops nativeOps(discovery::Sampler& s,uint64_t actor,uint64_t entity){
#ifdef _WIN32
    using namespace mod::game;
    static codepins::Once checked;checked.require(s,nativePins(),"enemy puppet functions");
    uint64_t vt=0,slot=0;
    // The actor is a MULE's, and the slots we call are read from its vtable, never guessed.
    if(!s.read(actor,&vt,8)||vt!=s.base+DSMuleGameActor::Vtable)throw std::runtime_error("the puppet is not a MULE actor");
    const struct {uint64_t at,fn;const char* what;} slots[]={{PuppetMule::SlotSetPlace,PuppetMule::FnSetPlace,"set place"},{PuppetMule::SlotTeleport,PuppetMule::FnTeleport,"teleport"},
        {PuppetMule::SlotHidden,PuppetMule::FnHidden,"hidden"},{PuppetMule::SlotSleep,PuppetMule::FnSleep,"sleep"}};
    for(const auto& sl:slots)if(!s.read(vt+sl.at,&slot,8)||slot!=s.base+sl.fn)throw std::runtime_error(std::string("the MULE actor's ")+sl.what+" slot differs");
    uint32_t id=0;if(!s.read(actor+GameActor::Id,&id,4)||id==GameActor::NoActor)throw std::runtime_error("the puppet has no actor id");
    Ops o;
    o.view=[&s,actor,entity]{return nativeView(s,actor,entity);};
    auto post=[&s,id](uint64_t msgVtable,bool on){
        uint64_t reg=0;if(!s.read(s.base+GameActorManager::Slot,&reg,8)||!reg)return false;
        alignas(16) uint8_t msg[0x40]={};
        const uint64_t mvt=s.base+msgVtable;std::memcpy(msg,&mvt,8);msg[BossCalls::MessageFlag]=on?1:0;
        reinterpret_cast<void(*)(uint64_t,uint32_t,void*,uint8_t)>(s.base+BossCalls::PostToActor)(reg,id,msg,1);
        return true;};
    o.postOccupied=[post](bool on){return post(BossCalls::OccupiedVtable,on);};
    o.postRequired=[post](bool on){return post(PuppetMule::RequiredVtable,on);};
    o.place=[&s,actor,entity](const Vec3& at,float yaw,bool teleport){
        uint8_t cur[Entity::TransformSize]{};
        if(!s.read(entity+Entity::Position,cur,24)||!s.read(entity+Entity::Rotation,cur+24,36))return false;
        float rot[9];std::memcpy(rot,cur+24,36);
        const double now=std::atan2(double(rot[3]),double(rot[0])),d=double(yaw)-now,c=std::cos(d),sn=std::sin(d);
        // The current rotation turned about the up axis to the wanted heading (the game's rows: forward is row 1).
        for(int r=0;r<3;++r){const double rx=rot[3*r],ry=rot[3*r+1];rot[3*r]=float(rx*c-ry*sn);rot[3*r+1]=float(rx*sn+ry*c);}
        std::memcpy(cur,at.data(),24);std::memcpy(cur+24,rot,36);
        if(teleport){reinterpret_cast<void(*)(uint64_t,const void*,uint8_t)>(s.base+PuppetMule::FnTeleport)(actor,cur,1);return true;}
        reinterpret_cast<void(*)(uint64_t,const void*)>(s.base+PuppetMule::FnSetPlace)(actor,cur);
        reinterpret_cast<void(*)(uint64_t,const void*)>(s.base+BossCalls::SetWorldTransform)(entity,cur);
        return true;};
    o.setHidden=[&s,actor](bool hidden){
        uint32_t f88=0;if(!s.read(actor+PuppetMule::Flags,&f88,4))return false;
        if(((f88&PuppetMule::HiddenBit)!=0)==hidden)return true;
        reinterpret_cast<void(*)(uint64_t,uint8_t)>(s.base+PuppetMule::FnHidden)(actor,hidden?1:0);return true;};
    o.setAsleep=[&s,actor](bool asleep){
        uint32_t f88=0;if(!s.read(actor+PuppetMule::Flags,&f88,4))return false;
        if(((f88&PuppetMule::AsleepBit)!=0)==asleep)return true;
        reinterpret_cast<void(*)(uint64_t,uint8_t)>(s.base+PuppetMule::FnSleep)(actor,asleep?1:0);return true;};
    o.writeWeapon=[&s,entity](uint8_t v){
        int32_t n=0;uint64_t list=0;
        if(!entity||!s.read(entity+Entity::ComponentCount,&n,4)||n<=0||n>96||!s.read(entity+Entity::Components,&list,8)||!list)return false;
        for(int32_t i=0;i<n;++i){
            uint64_t c=0,cv=0;
            if(!s.read(list+8ull*unsigned(i),&c,8)||!c||!s.read(c,&cv,8)||cv!=s.base+PuppetMule::WeaponComponentVtable)continue;
            uint8_t chk=0;if(!s.read(c+PuppetMule::WeaponFlag,&chk,1))return false;
            *reinterpret_cast<volatile uint8_t*>(c+PuppetMule::WeaponFlag)=v;return true;}
        return false;};
    o.farPlace=[&s,actor](const Vec3& at,float yaw){
        // The game's own far placement: the actor teleport (vt+0x40) with the bytes +0xd0..+0x10b of the actor put back afterwards.
        uint8_t save[PuppetMule::FarSaveBytes];
        if(!s.read(actor+PuppetMule::FarSave,save,sizeof save))return false;
        enemyposes::Place p;p.position=at;p.rotation=enemyposes::upright(yaw);
        alignas(16) uint8_t transform[0x40]{};std::memcpy(transform,p.position.data(),24);std::memcpy(transform+PuppetMule::TransformRotation,p.rotation.data(),36);
        reinterpret_cast<void(*)(uint64_t,const void*,uint8_t)>(s.base+PuppetMule::FnTeleport)(actor,transform,1);
        std::memcpy(reinterpret_cast<void*>(actor+PuppetMule::FarSave),save,sizeof save);
        return true;};
    return o;
#else
    (void)s;(void)actor;(void)entity;throw std::runtime_error("the native enemy puppet needs the game");
#endif
}
}
