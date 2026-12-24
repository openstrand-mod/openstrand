#include "shotsync.h"
#include "image.h"
#include "wrapguard.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#ifdef _WIN32
#include "codepatch.h"
#include "safecopy.h"
#endif
namespace mod::shotsync {
using shotrules::Shot;
// The Xbox app's build (docs/design/xbox.md): BulletDamageA and B open with the same bytes; the Enqueue saves rsi at another frame
// slot (and reads the bullet system from its global itself, enqueueSystem), the hit processor and the BT reaction save other registers.
const detour::Spec EnqueueSite{"bullet Enqueue",RvaEnqueue,codepatch::Jump::Rax12,{0x40,0x53,0x55,0x48,0x83,0xec,0x28,0x48,0x89,0x74,0x24,0x50},
    {{"xbox",{0x40,0x53,0x55,0x48,0x83,0xec,0x28,0x48,0x89,0x74,0x24,0x40}}}};
const detour::Spec BulletASite{"BulletDamageA",RvaBulletA,codepatch::Jump::Ind14,{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x81,0xec,0x30,0x01,0x00,0x00}};
const detour::Spec BulletBSite{"BulletDamageB",RvaBulletB,codepatch::Jump::Ind14,{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x81,0xec,0x30,0x01,0x00,0x00}};
const detour::Spec HitProcSite{"bullet hit processor",RvaHitProc,codepatch::Jump::R11_13,{0x4c,0x8b,0xdc,0x56,0x41,0x57,0x48,0x81,0xec,0x58,0x07,0x00,0x00},
    {{"xbox",{0x4c,0x8b,0xdc,0x57,0x41,0x55,0x48,0x81,0xec,0xf8,0x04,0x00,0x00}}}};
const detour::Spec BtSite{"BT reaction",RvaBtReact,codepatch::Jump::R11_13,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x41,0x54,0x41,0x56,0x41,0x57},
    {{"xbox",{0x40,0x53,0x55,0x56,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0x10,0x01,0x00,0x00}}}};
const codepins::Table Pins={
    {"the Enqueue's slots",0x2916886,{0x4c,0x63,0x46,0x0c,0x41,0x83,0xf8,0x10,0x7c,0x0a,0xbd,0xff,0xff,0x00,0x00,0xe9,0x41,0x01,0x00,0x00,0x8b,0x6e,0x08,0x49,0x8b,0xd6,0x48,0x89,0x7c,0x24,0x58,0x49,0x69,0xf8,0xf0,0x00,0x00,0x00},
        {{"xbox",{0x48,0x63,0x56,0x0c,0x83,0xfa,0x10,0x7c,0x0a,0xbd,0xff,0xff,0x00,0x00,0xe9,0xfa,0x00,0x00,0x00,0x8b,0x6e,0x08,0x48,0x89,0x7c,0x24,0x50,0x48,0x69,0xfa,0xf0,0x00,0x00,0x00}}}},
    // the Enqueue's bullet system: rcx on the pinned build, its global (RvaSysGlobal) read by the Enqueue itself on the Xbox's
    {"the Enqueue's bullet system",0x2916873,{0x48,0x8b,0xf1},{{"xbox",{0x48,0x8b,0x35,0x25,0x5d,0xa7,0x02}}}},
    {"the Enqueue's record copy and serial",0x29168bc,{0x48,0x8d,0x4f,0x10,0xe8,0x7b,0x80,0xff,0xff,0x89,0xaf,0xec,0x00,0x00,0x00,0x48,0x8b,0x4f,0x30}},
    {"CreateBullet (the thunk's argument layout)",0x294ad40,{0x0f,0xb6,0x44,0x24,0x70,0x88,0x44,0x24,0x70,0x0f,0xb6,0x44,0x24,0x68,0x88,0x44,0x24,0x68,0x0f,0xb6,0x44,0x24,0x60,0x88,0x44,0x24,0x60,0x0f,0xb6,0x44,0x24,0x58,0x88,0x44,0x24,0x58,0x0f,0xb6,0x44,0x24,0x50,0x88,0x44,0x24,0x50,0x0f,0xb6,0x44,0x24,0x48,0x88,0x44,0x24,0x48,0x0f,0xb6,0x44,0x24,0x40,0x88,0x44,0x24,0x40,0x0f,0xb6,0x44,0x24,0x38,0x88,0x44,0x24,0x38,0x0f,0xb7,0x44,0x24,0x30,0x66,0x89,0x44,0x24,0x30,0xe9,0xa9,0x25,0x00,0x00}},
    {"CreateBullet's body",0x294d340,{0x40,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x57,0x48,0x81,0xec,0xe0,0x03,0x00,0x00,0xc5,0x78,0x29,0x94,0x24,0x90,0x03,0x00},
        {{"xbox",{0x4c,0x8b,0xdc,0x56,0x48,0x81,0xec,0x10,0x03,0x00,0x00,0x48,0x8b,0x05,0x6e,0x9e,0xea,0x01,0x48,0x33,0xc4}}}},
    {"the registry global in CreateBullet",0x294d3fd,{0x48,0x8b,0x3d,0xf4,0xdc,0x29,0x05},{{"xbox",{0x48,0x8b,0x05,0x97,0x69,0xa7,0x02}}}},   // Xbox: then +0x5d718 (the dummy)
    {"the bullet system global and CreateBullet's Enqueue call",0x294dba9,{0x48,0x8b,0x0d,0x58,0xd5,0x29,0x05,0x48,0x8d,0x94,0x24,0x40,0x02,0x00,0x00,0xe8,0xa3,0x8c,0xfc,0xff},
        {{"xbox",{0x48,0x8d,0x94,0x24,0x10,0x01,0x00,0x00,0xe8,0x9b,0x03,0x00,0x00}}}},   // Xbox: no rcx, the Enqueue reads the global
    {"WeaponById (+0x10 / +0x18, key +0x20)",0x29252e0,{0x48,0x89,0x5c,0x24,0x08,0x48,0x63,0x41,0x10,0x45,0x33,0xd2,0x48,0x8b,0xd9,0x85,0xc0,0x7e,0x24,0x4c,0x8b,0x49,0x18,0x4c,0x8b,0xd8,0x45,0x8b,0xc2,0x0f,0x1f,0x00,0x49,0x8b,0x01,0x3a,0x50,0x20}},
    {"MagazineById (+0x20 / +0x28, key +0x20)",0x2923e60,{0x48,0x89,0x5c,0x24,0x08,0x48,0x63,0x41,0x20,0x45,0x33,0xd2,0x48,0x8b,0xd9,0x85,0xc0,0x7e,0x24,0x4c,0x8b,0x49,0x28,0x4c,0x8b,0xd8,0x45,0x8b,0xc2,0x0f,0x1f,0x00,0x49,0x8b,0x01,0x3a,0x50,0x20},
        {{"xbox",{0x4c,0x8b,0x1d,0x39,0x39,0xa9,0x02,0x45,0x33,0xc9,0x49,0x63,0x43,0x20,0x85,0xc0,0x7e,0x25,0x4d,0x8b,0x43,0x28,0x4c,0x8b,0xd0,0x41,0x8b,0xc9,0x0f,0x1f,0x40,0x00,0x49,0x8b,0x00,0x3a,0x50,0x20}}}},   // Xbox: the registry from its global
    {"the current-weapon getter",0x27a4390,{0x0f,0xb6,0x81,0x78,0x1c,0x00,0x00,0x48,0x6b,0xd0,0x70,0x48,0x8b,0x84,0x0a,0xd0,0x00,0x00,0x00,0x33,0xc9,0x80,0x78,0x12},
        {{"xbox",{0x0f,0xb6,0x82,0x78,0x1c,0x00,0x00,0x48,0x6b,0xc8,0x70,0x33,0xc0,0x4c,0x8b,0x84,0x11,0xd0,0x00,0x00,0x00,0x41,0x80,0x78,0x12,0x5d}}}},   // Xbox: inlined in a wrapper, the inventory in rdx
    {"BulletDamageA's reference read (bullet + 0x38)",0x2912168,{0x48,0x8b,0x47,0x38}},
    {"BulletDamageB's reference read (bullet + 0x38)",0x29123c8,{0x48,0x8b,0x47,0x38}},
    {"the hit processor's first BulletDamageA call",0x291d10a,{0xc5,0xfa,0x10,0x59,0x24,0x48,0x8b,0xce,0x48,0x89,0x44,0x24,0x20,0xe8,0x04,0x50,0xff,0xff},
        {{"xbox",{0xc5,0xfa,0x10,0x58,0x24,0xe8,0x7a,0xf2,0xff,0xff}}}},   // Xbox: the bullet in rcx before, no fifth argument
    {"the hit processor's second BulletDamageA call",0x291d68c,{0xc5,0xfa,0x10,0x59,0x24,0x48,0x8b,0xce,0x48,0x89,0x44,0x24,0x20,0xe8,0x82,0x4a,0xff,0xff},
        {{"xbox",{0xc5,0xfa,0x10,0x58,0x24,0xe8,0xf0,0xec,0xff,0xff}}}},
    {"the BulletDamageB call",0x294172a,{0xc5,0xfa,0x10,0x59,0x24,0x48,0x8b,0xcf,0x48,0x89,0x44,0x24,0x20,0xe8,0x44,0x0c,0xfd,0xff},
        {{"xbox",{0xc5,0xfa,0x10,0x58,0x24,0xe8,0xd0,0xf6,0xff,0xff}}}},
    {"the receiver -> entity cast (- 0x38)",0x23816e0,{0x33,0xd2,0x48,0x8d,0x41,0xc8,0x48,0x85,0xc9,0x48,0x0f,0x44,0xc2,0xc3}},
    {"the BT reaction's call (attack 0x182)",0x291d637,{0x44,0x0f,0xb6,0x46,0x58,0x48,0x8d,0x50,0xe0,0xb8,0x82,0x01,0x00,0x00,0x48,0x0f,0x44,0xd3,0x66,0x89,0x44,0x24,0x20,0xe8,0x2d,0x57,0x07,0x00},
        {{"xbox",{0x44,0x0f,0xb6,0x47,0x58,0x48,0x8d,0x50,0xe0,0x66,0xc7,0x44,0x24,0x20,0x82,0x01,0x49,0x0f,0x44,0xd4,0xe8,0xef,0xaa,0x05,0x00}}}},};   // its return: RvaBtReturn
uint64_t enqueueSystem(const Reader& r,mod::ImageBase base,uint64_t rcx){
#ifndef MUTANT_SHOTSYNC_XBOX_SYSTEM
    if(buildsel::xbox(base)){uint64_t v=0;return r&&r(base+RvaSysGlobal,&v,8)?v:0;}
#endif
    return rcx;}
namespace {
template<class T> bool rd(const Reader& r,uint64_t at,T& v){return r&&r(at,&v,sizeof v);}
uint64_t q(const Reader& r,uint64_t at){uint64_t v=0;return rd(r,at,v)?v:0;}
uint64_t regFind(const Reader& r,uint64_t reg,uint64_t cnt,uint64_t lst,uint8_t id){
    int32_t n=0;
    if(!id||!reg||!rd(r,reg+cnt,n)||n<=0||n>4096)return 0;
    const uint64_t list=q(r,reg+lst);
    if(!list)return 0;
    for(int32_t i=0;i<n;++i){
        const uint64_t e=q(r,list+8ull*unsigned(i));uint8_t k=0;
        if(e&&rd(r,e+EntryKey,k)&&k==id)return e;}
    return 0;}
}
uint64_t registryOf(const Reader& r,mod::ImageBase base){return q(r,base+RvaRegGlobal);}
uint64_t dummyOf(const Reader& r,uint64_t reg){const uint64_t d=reg?q(r,reg+RegDummy):0;return d?d-RefDelta:0;}
bool category(const Reader& r,uint64_t reg,uint8_t cat,uint16_t& a38,uint16_t& a3A){
    a38=a3A=0;
    const uint64_t e=regFind(r,reg,RegCatCount,RegCatList,cat);
    return e&&rd(r,e+CatAttack,a38)&&rd(r,e+CatAttackAlt,a3A);}
bool attackListed(const Reader& r,uint64_t reg,uint16_t attack){
#ifdef MUTANT_SHOTSYNC_ATTACK_LISTED
    (void)r;(void)reg;return attack!=0;
#else
    int32_t n=0;
    if(!attack||!reg||!rd(r,reg+RegAttackCount,n)||n<=0||n>4096)return false;
    const uint64_t list=q(r,reg+RegAttackList);
    if(!list)return false;
    for(int32_t i=0;i<n;++i){
        const uint64_t e=q(r,list+8ull*unsigned(i));uint16_t k=0;
        if(e&&rd(r,e+EntryKey,k)&&k==attack)return true;}
    return false;
#endif
}
shotrules::IdCheck weaponCheck(const Reader& r,uint64_t reg,uint8_t id){
    shotrules::IdCheck c;const uint64_t w=regFind(r,reg,RegWeaponCount,RegWeaponList,id);
    c.listed=w!=0;
    if(w){const uint64_t ch=q(r,w+WeaponChild);int32_t n=-1;
        c.childOk=ch&&rd(r,ch+ChildCount,n)&&n>=0&&n<=64&&(n==0||q(r,ch+ChildList)!=0);}
    return c;}
shotrules::IdCheck magazineCheck(const Reader& r,uint64_t reg,uint8_t id){
    shotrules::IdCheck c;c.listed=regFind(r,reg,RegMagCount,RegMagList,id)!=0;return c;}
int ownedBySam(const Reader& r,uint64_t owner,uint64_t sam){
    if(!owner||!sam)return 0;
    if(owner==sam)return 1;
#ifndef MUTANT_SHOTSYNC_OWNER_ADDRESS
    // Projectiles can carry non-player owner records. Reject sentinel pointers before reading their fields.
    constexpr uint64_t userEnd=0x0000800000000000ull;
    if(owner>userEnd-OwnerInstance-sizeof(uint64_t))return 0;
#endif
    if(q(r,owner+OwnerSam)==sam)return 2;
    const uint64_t inst=q(r,owner+OwnerInstance);
#ifndef MUTANT_SHOTSYNC_OWNER_ADDRESS
    if(inst>userEnd-OwnerSam-sizeof(uint64_t))return 0;
#endif
    return inst&&q(r,inst+OwnerSam)==sam?3:0;}
void currentWeapon(const Reader& r,mod::ImageBase base,uint64_t sam,uint8_t& weapon,uint8_t& mag){
    weapon=mag=0;
    if(!sam||q(r,sam)!=base+RvaPlayerVtable)return;
    const uint64_t inv=q(r,sam+PlayerInventory);
    if(!inv||q(r,inv+InvOwner)!=sam)return;
    uint8_t slot=0xFF;
    if(!rd(r,inv+InvSlot,slot)||slot>=64)return;
    const uint64_t inst=q(r,inv+InvInstances+InvSlotSize*slot);uint8_t id=0x5D;
    if(!inst||!rd(r,inst+InstId,id)||id>=0x5D)return;
    const uint64_t prm=q(r,inst+InstParam);uint8_t key=0;
    weapon=prm&&rd(r,prm+EntryKey,key)&&key?key:id;
    uint8_t mi=0xFF;
    if(rd(r,inst+InstMagIndex,mi)&&mi<8){
        const uint64_t mp=q(r,inst+InstMagSize*mi+InstMagParam);uint8_t mk=0;
        if(mp&&rd(r,mp+EntryKey,mk))mag=mk;}}
bool makeShot(const Reader& r,uint64_t reg,const uint8_t (&rec)[0xF0],Shot& out){
    float o[3],v[3];
    std::memcpy(o,rec+RecOrigin,sizeof o);std::memcpy(v,rec+RecVelocity,sizeof v);
    const double sp=std::sqrt(double(v[0])*v[0]+double(v[1])*v[1]+double(v[2])*v[2]);
    if(!(sp>0.1)||!std::isfinite(sp))return false;
    Shot s;
    for(int k=0;k<3;++k){if(!std::isfinite(o[k]))return false;s.origin[k]=o[k];s.dir[k]=float(v[k]/sp);}
    s.speed=float(sp);
    uint16_t rec5C=0,a38=0,a3A=0;std::memcpy(&rec5C,rec+RecAttack,2);
    const bool found=!rec5C&&rec[0x5A]&&category(r,reg,rec[0x5A],a38,a3A);
    s.attack=shotrules::recordAttack(rec5C,rec[0x5A],found,a38,a3A,rec[0xD1]);
    s.rec04=rec[0x04];s.rec05=rec[0x05];s.rec06=rec[0x06];s.rec58=rec[0x58];s.rec5A=rec[0x5A];s.recD0=rec[0xD0];s.recD1=shotrules::maskD1(rec[0xD1]);
    std::memcpy(&s.rec84,rec+Rec84,4);std::memcpy(&s.rec94,rec+Rec94,4);
    if(!std::isfinite(s.rec94))s.rec94=0;
#ifdef MUTANT_SHOTSYNC_ATTACK_ZERO
    if(!(s.speed>=shotrules::MinSpeed))return false;
#else
    if(!shotrules::attackAllowed(s.attack,nullptr)||!(s.speed>=shotrules::MinSpeed))return false;
#endif
    out=s;return true;}
void anchorShot(Shot& s,const double (&root)[3],float yaw){
    const double d[3]={s.origin[0]-root[0],s.origin[1]-root[1],s.origin[2]-root[2]};
    if(!(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]<9.0))return;
    shotrules::toYawFrame(d,yaw,s.anchor);s.yaw=yaw;s.flags|=shotrules::Anchored;}
Prepared prepare(const Reader& r,const Shot& s,const double (&origin)[3],const PrepareIn& in){
    Prepared p;
    shotrules::AdmitIn a;
    a.on=in.on;a.dummyKnown=in.dummy!=0;a.haveBody=in.haveBody;a.bodyToUsM=in.bodyToUsM;a.originToBodyM=in.originToBodyM;
    a.attackOk=shotrules::attackAllowed(s.attack,nullptr)&&attackListed(r,in.registry,s.attack);a.speed=s.speed;a.setRoom=in.setRoom;a.duplicate=in.duplicate;a.ageMs=in.ageMs;
    const uint8_t d1=shotrules::maskD1(s.recD1);
    uint16_t a38=0,a3A=0;
    const bool listed=s.rec5A&&category(r,in.registry,s.rec5A,a38,a3A);
#ifdef MUTANT_SHOTSYNC_CATEGORY
    a.categoryOk=true;(void)listed;(void)d1;
#else
    a.categoryOk=shotrules::categoryOk(s.rec5A,d1,listed);
#endif
    p.why=shotrules::admit(a);
    if(p.why!=shotrules::Admit::yes)return p;
    std::memcpy(p.origin,origin,sizeof p.origin);shotrules::targetOf(s,p.target);
    for(int k=0;k<3;++k)p.target[k]=origin[k]+double(s.dir[k])*shotrules::RangeM;
    p.speed=s.speed;p.a5=s.rec84;p.attack=s.attack;p.a7=s.rec04;p.d0=shotrules::unpackD0(s.recD0);
    const bool muzzle=(s.flags&shotrules::Muzzle)!=0;
    uint8_t w=muzzle&&in.muzzle?s.weapon:0,m=muzzle&&in.sound?s.magazine:0;
    if(w&&!shotrules::validId(w,weaponCheck(r,in.registry,w)))w=0,p.weaponDropped=true;
    if(m&&!shotrules::validId(m,magazineCheck(r,in.registry,m)))m=0,p.magazineDropped=true;
    p.weapon=w;p.magazine=m;
    p.r05=s.rec05;p.r58=s.rec58;p.r5A=s.rec5A;p.rD0=s.recD0;p.rD1=d1;p.r94=s.rec94;p.ttlMs=shotrules::ttlMs(s.speed);
    p.ok=true;return p;}
BulletFacts judgeBullet(const Reader& r,uint64_t bullet,uint64_t receiver,uint64_t dummy,uint64_t sam,const shotrules::ReplaySet& set,double now){
    BulletFacts f;
    if(!bullet||!receiver)return f;
    const uint64_t oref=q(r,bullet+BulletOwner);
    f.owner=oref?oref-RefDelta:0;
#ifdef MUTANT_SHOTSYNC_OWNER
    f.ownerDummy=true;
#else
    f.ownerDummy=shotrules::ownerIsDummy(f.owner,dummy);
#endif
    if(!f.ownerDummy)return f;
    f.ref=q(r,bullet+BulletRef);
#ifdef MUTANT_SHOTSYNC_REFS
    f.replay=f.ref!=0;
#else
    f.replay=f.ref&&set.find(f.ref,now,&f.who,&f.kind);
#endif
    f.ourSam=sam&&receiver==sam+EntityReceiver;
    return f;}
bool hitProcReplay(const Reader& r,uint64_t bullet,uint64_t dummy,const shotrules::ReplaySet& set,double now){
    uint8_t flag=0;int32_t state=0;
    if(!bullet||!rd(r,bullet+BulletHitFlag,flag)||!flag||!rd(r,bullet+BulletState,state)||state!=2)return false;
    const uint64_t oref=q(r,bullet+BulletOwner),ref=q(r,bullet+BulletRef);
    return ref&&shotrules::ownerIsDummy(oref?oref-RefDelta:0,dummy)&&set.find(ref,now);}
AimResult reaim(const float (&ov)[8],const AimView& view,double nowMs){
    AimResult r;
    if(!(view.t>=0)||view.bodies.empty())return r;
#ifndef MUTANT_SHOTSYNC_AIM_STALE
    if(!(nowMs-view.t<=shotaim::FreshMs)||nowMs<view.t){r.stale=true;return r;}
#endif
    const double sp=std::sqrt(double(ov[4])*ov[4]+double(ov[5])*ov[5]+double(ov[6])*ov[6]);
    if(!(sp>0.1)||!std::isfinite(sp))return r;
    shotaim::Round round;
    for(int k=0;k<3;++k){round.o[k]=ov[k];round.d[k]=float(ov[4+k]/sp);}
    r.used=true;r.out=shotaim::aim(round,view.cam,view.bodies,shotaim::RadiusM,view.maxDegrees);
    if(r.out.verdict!=shotaim::Verdict::fixed)return r;
    double c=0;
    for(int k=0;k<3;++k){r.velocity[k]=float(double(r.out.dir[k])*sp);c+=double(r.out.dir[k])*double(round.d[k]);}
    r.degrees=std::acos(c>1?1:c<-1?-1:c)*57.29577951308232;
#ifndef MUTANT_SHOTSYNC_AIM_UNWRITTEN
    r.wrote=true;
#endif
    return r;}
samdamage::Result samDecision(const samdamage::View& v,const shotrules::ReplaySet& set,const SamIn& in,hostiledmg::Budget& budget,uint8_t* reason,double* missM,float* blood){
    samdamage::Result keep;
    const bool refMatch=set.find(v.ref,in.now)||set.find(v.ctx,in.now);
#ifdef MUTANT_SHOTSYNC_SAM_REPLAY
    if(!refMatch)return keep;
#else
    if(!shotrules::replayHit(refMatch,v.attacker,in.dummy))return keep;
#endif
    samdamage::Result drop;drop.verdict=samdamage::Verdict::drop;
#ifndef MUTANT_SHOTSYNC_UNREAD
    if(!v.readable){if(reason)*reason=hostiledmg::ReasonUnread;return drop;}
#endif
    hostiledmg::In h;h.replay=true;h.hostileOn=in.hostileOn;h.facts=in.facts;h.amount=v.amount;
    double c[3]={};
    if(in.haveSam)hostiledmg::samCentre(in.samRoot,c);
    h.onSam=in.haveSam&&hostiledmg::hitIsSams(v.hit,c);
    if(missM)*missM=in.haveSam?std::sqrt((v.hit[0]-c[0])*(v.hit[0]-c[0])+(v.hit[1]-c[1])*(v.hit[1]-c[1])+(v.hit[2]-c[2])*(v.hit[2]-c[2])):-1;
    const auto o=hostiledmg::decide(h,budget,in.now);
    if(blood)*blood=o.blood;
    if(reason)*reason=(!in.haveSam&&o.reason==hostiledmg::ReasonNotSam)?uint8_t(hostiledmg::ReasonNoSam):o.reason;
    if(o.verdict==hostiledmg::Verdict::cap){samdamage::Result k;k.amount=o.amount;return k;}
    return o.verdict==hostiledmg::Verdict::keep?keep:drop;}
#ifdef _WIN32
namespace {
double clockMs(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}
bool readSafe(uint64_t a,void* p,size_t n){return safecopy::copy(p,reinterpret_cast<const void*>(a),n);}
using FnEnqueue=int(*)(uint64_t,uint64_t);
using FnCreate=void(*)(const double*,const double*,uint32_t,float,uint32_t,uint16_t,uint8_t,uint8_t,uint8_t,uint8_t,uint8_t,uint8_t,uint8_t,uint8_t);
using FnBullet=void(*)(uint64_t,uint64_t,uint64_t,float,uint64_t);
using FnHitProc=void(*)(uint64_t,uint64_t,float);
using FnBt=uint64_t(*)(uint64_t,uint64_t,uint8_t,uint32_t,uint16_t);
FnEnqueue oEnqueue=nullptr;FnBullet oA=nullptr,oB=nullptr;FnHitProc oHit=nullptr;FnBt oBt=nullptr;
codepatch::Group group("shotsync");
bool gIn=false;mod::ImageBase imageBase={};
std::atomic<uint64_t> gDummy{0},gSam{0},gReg{0};std::atomic<bool> gCapture{false},gCanReplay{false};std::atomic<double> gLastReplay{-1e18};
std::mutex setLock;shotrules::ReplaySet* gSet=nullptr;
std::mutex capLock;std::vector<Captured> gCaps;constexpr size_t CapMax=64;
std::mutex samLock;hostiledmg::Budget gBudget;
std::atomic<uint32_t> gFacts{0};std::atomic<float> gHitCap{hostiledmg::AmountCap},gBudgetCap{hostiledmg::BudgetPerWindow},gRoundBlood{0};float gPendingBlood=0;   // gPendingBlood: under samLock
std::mutex aimLock;AimView gAim;std::vector<AimLine> gAimLines;constexpr size_t AimLinesMax=12;unsigned gAimLogged[5]={},gNoneLogged=0;uint64_t gNoneSeen=0;
std::atomic<uint64_t> nAim[5]={},nAimStale{0};std::atomic<uint64_t> nSamWhy[hostiledmg::ReasonCount]={};std::atomic<double> gMiss{-1};std::atomic<float> gAmount{0};std::atomic<bool> gMissKnown{false};
std::atomic<uint64_t> nCaptured{0},nFull{0},nOthers{0},nReplayed{0},nRefused{0},nNoEnq{0},nDropped{0},nBt{0};
thread_local bool tReplaying=false,tHitReplay=false,tEnqueued=false;
thread_local Prepared tPrep;thread_local uint64_t tRefs[shotrules::SetRefs]={};thread_local unsigned tN=0;
bool replaysLive(double now){return now-gLastReplay.load(std::memory_order_relaxed)<shotrules::TtlMaxMs+1000.0;}
void keepRef(uint64_t v){if(v&&tN<shotrules::SetRefs)tRefs[tN++]=v;}

// One of our Sam's records (any thread): re-aimed at the body the camera ray passes, when the rule says so. Whose body it runs into, 0 nobody's.
uint64_t aimRecord(uint64_t rec){
    AimView view;
    {std::lock_guard<std::mutex> l(aimLock);if(!(gAim.t>=0))return 0;view=gAim;}
    float ov[8]={};
    if(!readSafe(rec+RecOrigin,ov,sizeof ov))return 0;
    const AimResult r=reaim(ov,view,clockMs());
    if(r.stale){nAimStale.fetch_add(1,std::memory_order_relaxed);return 0;}
    if(!r.used)return 0;
    nAim[unsigned(r.out.verdict)].fetch_add(1,std::memory_order_relaxed);
    if(r.wrote)std::memcpy(reinterpret_cast<void*>(rec+RecVelocity),r.velocity,sizeof r.velocity);
    std::lock_guard<std::mutex> l(aimLock);
    if(r.out.verdict!=shotaim::Verdict::none){
        if(gAimLogged[unsigned(r.out.verdict)%5]<AimLinesMax){++gAimLogged[unsigned(r.out.verdict)%5];gAimLines.push_back({r.out.verdict,r.out.target,r.out.along,r.out.meet,r.out.gap,r.degrees,r.out.degrees,r.out.limit,-1,-1,0,r.out.hits});}}
    else if((gNoneSeen++%5)==0&&gNoneLogged<AimLinesMax){   // no body on the camera ray: every fifth round, the first twelve, with the nearest miss
        ++gNoneLogged;gAimLines.push_back({r.out.verdict,0,r.out.along,r.out.meet,r.out.gap,r.degrees,-1,0,r.out.miss,r.out.missAlong,r.out.missId,r.out.hits});}
    return r.out.hits;}
int hookEnqueue(uint64_t sys,uint64_t rec){
    wrapguard::Scope scope;
    sys=enqueueSystem(readSafe,imageBase,sys);   // the Xbox's Enqueue takes no system in rcx
    if(tReplaying){
        // our replay: CreateBullet built the record on its stack; make it the original field for field but its owner, then keep the attack references the bullet carries
        tN=0;
        uint8_t* r=reinterpret_cast<uint8_t*>(rec);
        r[0x05]=tPrep.r05;r[0x58]=tPrep.r58;r[0x5A]=tPrep.r5A;r[0xD0]=tPrep.rD0;r[0xD1]=tPrep.rD1;std::memcpy(r+Rec94,&tPrep.r94,4);
        const uint64_t pre=q(readSafe,rec+RecRef),pre18=q(readSafe,rec+RecRef+RefSecond);
        const int serial=oEnqueue(sys,rec);
        tEnqueued=serial!=0xFFFF;
        if(tEnqueued)
            for(unsigned i=0;i<Slots;++i){
                const uint64_t slot=sys+RecSize*i;int32_t sn=-1;
                if(readSafe(slot+SlotSerial,&sn,4)&&sn==serial){keepRef(q(readSafe,slot+SlotRefs));keepRef(q(readSafe,slot+SlotRefs+RefSecond));break;}}
        keepRef(pre);keepRef(pre18);
        return serial;}
    const uint64_t sam=gSam.load(std::memory_order_relaxed);
    if(gCapture.load(std::memory_order_relaxed)&&sam){
        const uint64_t oref=q(readSafe,rec+RecOwner),owner=oref?oref-RefDelta:0;
        if(owner&&ownedBySam(readSafe,owner,sam)){
            Captured c;c.target=aimRecord(rec);   // before the capture and the game's own copy, so our round and the one we send fly the same line
            if(readSafe(rec,c.rec,RecSize)){
                c.owner=owner;c.ms=clockMs();
                std::lock_guard<std::mutex> l(capLock);
                if(gCaps.size()<CapMax){gCaps.push_back(c);nCaptured.fetch_add(1,std::memory_order_relaxed);}else nFull.fetch_add(1,std::memory_order_relaxed);}
        }else nOthers.fetch_add(1,std::memory_order_relaxed);}
    return oEnqueue(sys,rec);}

bool dropBullet(uint64_t bullet,uint64_t receiver){
    const double now=clockMs();
    const uint64_t dummy=gDummy.load(std::memory_order_relaxed);
    if(!dummy||!replaysLive(now))return false;
    BulletFacts f;
    {std::lock_guard<std::mutex> l(setLock);if(!gSet)return false;f=judgeBullet(readSafe,bullet,receiver,dummy,gSam.load(std::memory_order_relaxed),*gSet,now);}
    if(!f.replay)return false;
    if(shotrules::bulletRule(true,f.ownerDummy,f.ourSam,false)!=shotrules::BulletVerdict::drop)return false;
    nDropped.fetch_add(1,std::memory_order_relaxed);return true;}
void hookA(uint64_t bullet,uint64_t receiver,uint64_t hit,float amount,uint64_t w){wrapguard::Scope s;if(dropBullet(bullet,receiver))return;oA(bullet,receiver,hit,amount,w);}
void hookB(uint64_t bullet,uint64_t receiver,uint64_t hit,float amount,uint64_t w){wrapguard::Scope s;if(dropBullet(bullet,receiver))return;oB(bullet,receiver,hit,amount,w);}
void hookHitProc(uint64_t bullet,uint64_t sys,float dt){
    wrapguard::Scope scope;
    const bool prev=tHitReplay;
    const double now=clockMs();bool rep=false;
    if(replaysLive(now)){std::lock_guard<std::mutex> l(setLock);rep=gSet&&hitProcReplay(readSafe,bullet,gDummy.load(std::memory_order_relaxed),*gSet,now);}
    tHitReplay=rep;oHit(bullet,sys,dt);tHitReplay=prev;}
// The skipped call returns 0: its only caller (0x14291D64E) jumps on to 0x14291D5CA and never reads rax before writing it (partner's check in ds.exe).
uint64_t hookBt(uint64_t hit,uint64_t owner,uint8_t b58,uint32_t e0,uint16_t attack){
    wrapguard::Scope scope;
    const uint64_t ret=reinterpret_cast<uint64_t>(__builtin_return_address(0));
    if(tHitReplay&&ret==imageBase+RvaBtReturn){nBt.fetch_add(1,std::memory_order_relaxed);return 0;}
    return oBt(hit,owner,b58,e0,attack);}

samdamage::Result samFilter(const samdamage::View& v){
    const double now=clockMs();
    if(!replaysLive(now))return {};
    const uint32_t bits=gFacts.load(std::memory_order_relaxed);
    SamIn in;in.dummy=gDummy.load(std::memory_order_relaxed);in.now=now;in.hostileOn=bits&1;
    in.facts.optedIn=bits&2;in.facts.hostileRun=bits&4;in.facts.running=bits&8;in.facts.inWorld=bits&16;in.facts.down=bits&32;in.facts.safeZone=bits&64;
    in.facts.level=(bits&128)?hostiledmg::Level::Full:hostiledmg::Level::Stamina;in.facts.hitCap=gHitCap.load(std::memory_order_relaxed);in.facts.budget=gBudgetCap.load(std::memory_order_relaxed);in.facts.roundBlood=gRoundBlood.load(std::memory_order_relaxed);
    const uint64_t sam=gSam.load(std::memory_order_relaxed);
    if(sam&&readSafe(sam+EntityRoot,in.samRoot,sizeof in.samRoot)&&std::isfinite(in.samRoot[0])&&std::isfinite(in.samRoot[1])&&std::isfinite(in.samRoot[2]))in.haveSam=true;
    samdamage::Result r;
    {std::lock_guard<std::mutex> l(setLock);std::lock_guard<std::mutex> b(samLock);if(!gSet)return {};uint8_t why=0;double miss=-2;float blood=0;r=samDecision(v,*gSet,in,gBudget,&why,&miss,&blood);if(blood>0&&gPendingBlood<1e6f)gPendingBlood+=blood;if(r.verdict==samdamage::Verdict::drop||why||r.amount>=0){nSamWhy[why<hostiledmg::ReasonCount?why:0].fetch_add(1,std::memory_order_relaxed);}gAmount.store(v.amount,std::memory_order_relaxed);if(miss>-2){gMiss.store(miss,std::memory_order_relaxed);gMissKnown.store(true,std::memory_order_relaxed);}}
    return r;}
}
Reader liveReader(){return readSafe;}
double clock(){return clockMs();}
bool install(discovery::Sampler& s,std::string& why){
    if(gIn)return true;
    if(!safecopy::install()){why="no fault-safe reads";return false;}
    if(auto bad=codepins::check(s,Pins);!bad.empty()){why=bad;return false;}
    imageBase=s.base;
    if(!gSet)gSet=new shotrules::ReplaySet();   // before the first hook; never freed: a worker may still be inside one after the patches went back
    codepatch::Memory& m=codepatch::process();codepatch::Arena& a=codepatch::arena();
    if(!detour::install(group,m,a,s.base,EnqueueSite,reinterpret_cast<uint64_t>(&hookEnqueue),oEnqueue,why)||
       !detour::install(group,m,a,s.base,BulletASite,reinterpret_cast<uint64_t>(&hookA),oA,why)||
       !detour::install(group,m,a,s.base,BulletBSite,reinterpret_cast<uint64_t>(&hookB),oB,why)||
       !detour::install(group,m,a,s.base,HitProcSite,reinterpret_cast<uint64_t>(&hookHitProc),oHit,why)||
       !detour::install(group,m,a,s.base,BtSite,reinterpret_cast<uint64_t>(&hookBt),oBt,why)){std::string ignore;group.restore(ignore);return false;}
    if(!samdamage::install(s.base,why)||!samdamage::filter(&samFilter,"shots")){std::string ignore;group.restore(ignore);return false;}
    gIn=true;gCanReplay.store(true);return true;}
bool installed(){return gIn;}
bool uninstall(std::string& why){
    if(!gIn)return true;
    gCanReplay.store(false);gCapture.store(false);
    if(!group.restore(why))return false;
    gIn=false;return true;}
void setCapture(bool on){gCapture.store(on&&gIn,std::memory_order_relaxed);}
void setHostile(bool on,const hostiledmg::Facts& f){
    gHitCap.store(f.hitCap,std::memory_order_relaxed);gBudgetCap.store(f.budget,std::memory_order_relaxed);gRoundBlood.store(f.roundBlood,std::memory_order_relaxed);
    gFacts.store((on?1u:0u)|(f.optedIn?2u:0u)|(f.hostileRun?4u:0u)|(f.running?8u:0u)|(f.inWorld?16u:0u)|(f.down?32u:0u)|(f.safeZone?64u:0u)|(f.level==hostiledmg::Level::Full?128u:0u),std::memory_order_relaxed);}
float takePendingBlood(){std::lock_guard<std::mutex> b(samLock);const float v=gPendingBlood;gPendingBlood=0;return v;}
void setAim(const AimView& v){std::lock_guard<std::mutex> l(aimLock);gAim=v;}
std::vector<AimLine> takeAimLines(){std::lock_guard<std::mutex> l(aimLock);std::vector<AimLine> out;out.swap(gAimLines);return out;}
void tick(mod::ImageBase base,uint64_t samEntity){
    gSam.store(samEntity,std::memory_order_relaxed);
    const uint64_t reg=registryOf(readSafe,base),d=reg?dummyOf(readSafe,reg):0;
    gReg.store(reg,std::memory_order_relaxed);
    if(gDummy.exchange(d,std::memory_order_relaxed)!=d&&gSet){
        // a load (a new bullet system): the old replays' references can be reused by the new world's bullets
        std::lock_guard<std::mutex> l(setLock);gSet->clear();gLastReplay.store(-1e18);}}
std::vector<Captured> takeCaptured(){std::lock_guard<std::mutex> l(capLock);std::vector<Captured> out;out.swap(gCaps);return out;}
uint64_t registry(){return gReg.load(std::memory_order_relaxed);}
uint64_t dummy(){return gDummy.load(std::memory_order_relaxed);}
bool setHasRoom(){std::lock_guard<std::mutex> l(setLock);return !gSet||gSet->hasRoom(clockMs());}
bool replay(const Prepared& p,uint64_t who,std::string& why){
    if(!gIn||!gCanReplay.load()){why="shot replay is not installed";return false;}
    if(!p.ok||!gDummy.load()){why="nothing to replay";return false;}
    tReplaying=true;tPrep=p;tEnqueued=false;tN=0;
    reinterpret_cast<FnCreate>(imageBase+RvaCreate)(p.origin,p.target,p.actor,p.speed,p.a5,p.attack,p.a7,p.d0.p8,p.d0.p9,p.d0.p10,p.d0.p11,p.d0.p12,p.weapon,p.magazine);
    tReplaying=false;
    if(!tEnqueued||!tN){nNoEnq.fetch_add(1,std::memory_order_relaxed);why="the bullet system took no bullet";return false;}
    const double t=clockMs();
    {std::lock_guard<std::mutex> l(setLock);gSet->add(tRefs,tN,t,who,shotrules::KindPeer,p.ttlMs);}
    gLastReplay.store(t,std::memory_order_relaxed);nReplayed.fetch_add(1,std::memory_order_relaxed);return true;}
Stats stats(){
    Stats s;s.captured=nCaptured;s.captureFull=nFull;s.others=nOthers;s.replayed=nReplayed;s.replayRefused=nRefused;s.noEnqueue=nNoEnq;s.droppedHits=nDropped;
    s.samDropped=samdamage::dropped(0);s.btDropped=nBt;for(int i=0;i<5;++i)s.aim[i]=nAim[i];s.aimStale=nAimStale;for(int i=0;i<hostiledmg::ReasonCount;++i)s.samWhy[i]=nSamWhy[i];s.samMissM=gMiss.load(std::memory_order_relaxed);s.samKnown=gMissKnown.load(std::memory_order_relaxed);s.samAmount=gAmount.load(std::memory_order_relaxed);return s;}
#else
Reader liveReader(){return {};}
double clock(){return 0;}
bool install(discovery::Sampler&,std::string& why){why="shot replay needs the game";return false;}
bool installed(){return false;}
bool uninstall(std::string&){return true;}
void setCapture(bool){}
void setHostile(bool,const hostiledmg::Facts&){}
void setAim(const AimView&){}
float takePendingBlood(){return 0;}
std::vector<AimLine> takeAimLines(){return {};}
void tick(mod::ImageBase,uint64_t){}
std::vector<Captured> takeCaptured(){return {};}
uint64_t registry(){return 0;}
uint64_t dummy(){return 0;}
bool setHasRoom(){return true;}
bool replay(const Prepared&,uint64_t,std::string& why){why="shot replay needs the game";return false;}
Stats stats(){return {};}
#endif
}
