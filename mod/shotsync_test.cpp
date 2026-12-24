// Shots in group play, the game side's pure part (shotsync.h) on a fake game: the registry reads, a captured record as a shot, the
// replay's arguments and every refusal, the bullet judge (a replay is the dummy's bullet with a reference in the set, never a
// game's own), the hit processor's and the Sam filter's decisions, and the pinned sites. Mutants in the Makefile's SHOTSYNC list.
#include "shotsync.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include "../common/test_support.h"
using namespace mod;using namespace mod::shotsync;using mod::shotrules::Shot;
namespace {
using testsup::Memory;
constexpr uint64_t Base=0x140000000,Reg=0x50000;
// The registry: weapon 7 (child list of 2), magazine 3, category 71 (attack 0x2A, alt 0x30), what those two attacks do, the dummy entity 0x90000.
void registry(Memory& g,bool category=true){
    g.put<uint64_t>(Base+RvaRegGlobal,Reg);
    g.put<int32_t>(Reg+RegWeaponCount,1);g.put<uint64_t>(Reg+RegWeaponList,0x51000);g.put<uint64_t>(0x51000,0x52000);g.put<uint8_t>(0x52000+EntryKey,7);
    g.put<uint64_t>(0x52000+WeaponChild,0x53000);g.put<int32_t>(0x53000+ChildCount,2);g.put<uint64_t>(0x53000+ChildList,0x54000);
    g.put<int32_t>(Reg+RegMagCount,1);g.put<uint64_t>(Reg+RegMagList,0x55000);g.put<uint64_t>(0x55000,0x56000);g.put<uint8_t>(0x56000+EntryKey,3);
    g.put<int32_t>(Reg+RegCatCount,category?1:0);g.put<uint64_t>(Reg+RegCatList,0x57000);g.put<uint64_t>(0x57000,0x58000);
    g.put<uint8_t>(0x58000+EntryKey,71);g.put<uint16_t>(0x58000+CatAttack,0x2A);g.put<uint16_t>(0x58000+CatAttackAlt,0x30);
    g.put<int32_t>(Reg+RegAttackCount,3);g.put<uint64_t>(Reg+RegAttackList,0x59000);g.put<uint64_t>(0x59000,0x5A000);g.put<uint64_t>(0x59008,0);g.put<uint64_t>(0x59010,0x5B000);
    g.put<uint16_t>(0x5A000+EntryKey,0x2A);g.put<uint16_t>(0x5B000+EntryKey,0x30);
    g.put<uint64_t>(Reg+RegDummy,0x90020);
}
void reads(){
    Memory g;registry(g);auto r=g.reader();
    CHECK(registryOf(r,Base)==Reg&&dummyOf(r,Reg)==0x90000&&dummyOf(r,0)==0);
    uint16_t a=0,b=0;CHECK(category(r,Reg,71,a,b)&&a==0x2A&&b==0x30&&!category(r,Reg,72,a,b)&&a==0&&!category(r,Reg,0,a,b));
    CHECK(attackListed(r,Reg,0x2A)&&attackListed(r,Reg,0x30)&&!attackListed(r,Reg,0x31)&&!attackListed(r,Reg,0)&&!attackListed(r,0,0x2A));
    {Memory odd;registry(odd);odd.put<int32_t>(Reg+RegAttackCount,5000);CHECK(!attackListed(odd.reader(),Reg,0x2A));odd.put<int32_t>(Reg+RegAttackCount,3);odd.put<uint64_t>(Reg+RegAttackList,0);CHECK(!attackListed(odd.reader(),Reg,0x2A));}
    CHECK(weaponCheck(r,Reg,7).listed&&weaponCheck(r,Reg,7).childOk&&!weaponCheck(r,Reg,8).listed&&magazineCheck(r,Reg,3).listed&&!magazineCheck(r,Reg,4).listed);
    g.put<int32_t>(0x53000+ChildCount,65);CHECK(weaponCheck(g.reader(),Reg,7).listed&&!weaponCheck(g.reader(),Reg,7).childOk);   // a child list the game would walk too far
    g.put<int32_t>(0x53000+ChildCount,2);g.put<uint64_t>(0x53000+ChildList,0);CHECK(!weaponCheck(g.reader(),Reg,7).childOk);
    g.put<int32_t>(Reg+RegCatCount,5000);CHECK(!category(g.reader(),Reg,71,a,b));                                              // an implausible count
    Memory none;CHECK(registryOf(none.reader(),Base)==0&&!category(none.reader(),Reg,71,a,b));
    // whose round
    Memory o;const uint64_t sam=0x1000;o.put<uint64_t>(0x2000+0x300,sam);o.put<uint64_t>(0x3000+0x338,0x4000);o.put<uint64_t>(0x4000+0x300,sam);
    CHECK(ownedBySam(o.reader(),sam,sam)==1&&ownedBySam(o.reader(),0x2000,sam)==2&&ownedBySam(o.reader(),0x3000,sam)==3&&ownedBySam(o.reader(),0x5000,sam)==0&&ownedBySam(o.reader(),0,sam)==0&&ownedBySam(o.reader(),sam,0)==0);
    constexpr uint64_t badInstance=UINT64_MAX-OwnerSam;
    o.put<uint64_t>(0x5000+OwnerInstance,badInstance);
    unsigned refusedReads=0;
    Reader checked=[&](uint64_t address,void* result,size_t size){
        if(address>=0x0000800000000000ull){++refusedReads;return false;}
        return o.reader()(address,result,size);
    };
    CHECK(ownedBySam(checked,badInstance,sam)==0&&ownedBySam(checked,0x5000,sam)==0&&refusedReads==0);
    // the inventory
    Memory w;w.put<uint64_t>(sam,Base+RvaPlayerVtable);w.put<uint64_t>(sam+PlayerInventory,0x6000);w.put<uint64_t>(0x6000+InvOwner,sam);w.put<uint8_t>(0x6000+InvSlot,2);
    w.put<uint64_t>(0x6000+InvInstances+0x70*2,0x7000);w.put<uint8_t>(0x7000+0x12,9);w.put<uint64_t>(0x7000+0x18,0x7100);w.put<uint8_t>(0x7100+EntryKey,7);
    w.put<uint8_t>(0x7000+0x2F8,1);w.put<uint64_t>(0x7000+0x40+0x38,0x7200);w.put<uint8_t>(0x7200+EntryKey,3);
    uint8_t wid=0,mid=0;currentWeapon(w.reader(),Base,sam,wid,mid);CHECK(wid==7&&mid==3);
    w.put<uint64_t>(sam,0);currentWeapon(w.reader(),Base,sam,wid,mid);CHECK(wid==0&&mid==0);
}
void record(uint8_t (&rec)[0xF0]){
    std::memset(rec,0,sizeof rec);
    const float o[3]={100,200,50},v[3]={600,800,0};std::memcpy(rec+0x60,o,12);std::memcpy(rec+0x70,v,12);
    rec[0x04]=1;rec[0x05]=2;rec[0x58]=4;rec[0x5A]=71;rec[0xD0]=0x21;rec[0xD1]=1;const uint32_t r84=0xCAFE;std::memcpy(rec+0x84,&r84,4);const float r94=2.5f;std::memcpy(rec+0x94,&r94,4);}
void shots(){
    Memory g;registry(g);uint8_t rec[0xF0];record(rec);Shot s;auto r=g.reader();
    CHECK(makeShot(r,Reg,rec,s)&&s.attack==0x30&&std::fabs(s.speed-1000)<0.01&&std::fabs(s.dir[0]-0.6f)<1e-5&&s.origin[0]==100&&s.rec5A==71&&s.recD1==1&&s.rec84==0xCAFE&&s.rec94==2.5f);
    rec[0xD1]=0;CHECK(makeShot(r,Reg,rec,s)&&s.attack==0x2A);                                  // bit 0 picks the category's other attack word
    rec[0xD1]=3;CHECK(makeShot(r,Reg,rec,s)&&s.recD1==1);                                      // the context bit never travels
    const uint16_t own=0x44;std::memcpy(rec+0x5C,&own,2);CHECK(makeShot(r,Reg,rec,s)&&s.attack==0x44);
    const uint16_t entity=0x5F;std::memcpy(rec+0x5C,&entity,2);CHECK(!makeShot(r,Reg,rec,s));  // the projectile-entity path
    std::memset(rec+0x5C,0,2);rec[0x5A]=72;CHECK(!makeShot(r,Reg,rec,s));                       // a category the registry does not list: attack 0
    record(rec);const float slow[3]={1,0,0};std::memcpy(rec+0x70,slow,12);CHECK(!makeShot(r,Reg,rec,s));
    record(rec);const float bad[3]={NAN,0,0};std::memcpy(rec+0x60,bad,12);CHECK(!makeShot(r,Reg,rec,s));
    record(rec);std::memset(rec+0x70,0,12);CHECK(!makeShot(r,Reg,rec,s));
    record(rec);makeShot(r,Reg,rec,s);const double root[3]={100,199,49},rootFar[3]={0,0,0};Shot a=s,b=s;
    anchorShot(a,root,0.0f);CHECK((a.flags&shotrules::Anchored)&&std::fabs(a.anchor[0]-0)<1e-5&&std::fabs(a.anchor[1]-1)<1e-5&&std::fabs(a.anchor[2]-1)<1e-5);
    anchorShot(b,rootFar,0.0f);CHECK(!(b.flags&shotrules::Anchored));
}
Shot rifle(){Memory g;registry(g);uint8_t rec[0xF0];record(rec);Shot s;makeShot(g.reader(),Reg,rec,s);s.id=1;s.weapon=7;s.magazine=3;s.flags|=shotrules::Muzzle;return s;}
void preparing(){
    Memory g;registry(g);auto r=g.reader();Shot s=rifle();const double o[3]={100,200,50};
    PrepareIn in;in.registry=Reg;in.dummy=0x90000;
    Prepared p=prepare(r,s,o,in);
    CHECK(p.ok&&p.why==shotrules::Admit::yes&&p.attack==0x30&&p.weapon==7&&p.magazine==3&&p.a5==0xCAFE&&p.a7==1&&p.r05==2&&p.r58==4&&p.r5A==71&&p.rD1==1&&p.rD0==0x21&&p.r94==2.5f);
    CHECK(p.actor==0xFFFFFFFFu&&std::fabs(p.target[0]-(100+0.6*150))<1e-3&&std::fabs(p.target[1]-(200+0.8*150))<1e-3&&p.d0.p8==1&&p.ttlMs>=shotrules::TtlMinMs&&p.speed==s.speed);
    auto with=[&](auto f){PrepareIn x=in;Shot t=s;f(x,t);return prepare(r,t,o,x);};
    CHECK(with([](PrepareIn& x,Shot&){x.dummy=0;}).why==shotrules::Admit::dummyUnknown&&!with([](PrepareIn& x,Shot&){x.dummy=0;}).ok);
    CHECK(with([](PrepareIn& x,Shot&){x.on=false;}).why==shotrules::Admit::off);
    CHECK(with([](PrepareIn& x,Shot&){x.haveBody=false;}).why==shotrules::Admit::noBody);
    CHECK(with([](PrepareIn& x,Shot&){x.bodyToUsM=300;}).why==shotrules::Admit::farFromUs);
    CHECK(with([](PrepareIn& x,Shot&){x.originToBodyM=31;}).why==shotrules::Admit::originFar);
    CHECK(with([](PrepareIn&,Shot& t){t.attack=0x18D;}).why==shotrules::Admit::attack&&with([](PrepareIn&,Shot& t){t.attack=0x191;}).why==shotrules::Admit::attack);   // above 0x18C
    CHECK(with([](PrepareIn&,Shot& t){t.attack=0x31;}).why==shotrules::Admit::attack&&with([](PrepareIn&,Shot& t){t.attack=0x2A;}).ok);   // the registry does not say what it does: such a bullet ends the game when it hits
    CHECK(with([](PrepareIn&,Shot& t){t.speed=5;}).why==shotrules::Admit::speed);
    CHECK(with([](PrepareIn&,Shot& t){t.rec5A=72;}).why==shotrules::Admit::category);                                   // the registry does not list it: the Enqueue would read list[-1]
    CHECK(with([](PrepareIn& x,Shot&){x.setRoom=false;}).why==shotrules::Admit::setFull&&with([](PrepareIn& x,Shot&){x.duplicate=true;}).why==shotrules::Admit::duplicate&&with([](PrepareIn& x,Shot&){x.ageMs=600;}).why==shotrules::Admit::stale);
    // ids the registry does not list fall back to none, the bullet still flies
    Prepared w=with([](PrepareIn&,Shot& t){t.weapon=8;t.magazine=9;});CHECK(w.ok&&w.weapon==0&&w.magazine==0&&w.weaponDropped&&w.magazineDropped);
    w=with([](PrepareIn&,Shot& t){t.flags=0;});CHECK(w.ok&&w.weapon==0&&w.magazine==0&&!w.weaponDropped);                    // not the first of a pull: no muzzle
    w=with([](PrepareIn& x,Shot&){x.muzzle=false;});CHECK(w.ok&&w.weapon==0&&w.magazine==3);
    w=with([](PrepareIn& x,Shot&){x.sound=false;});CHECK(w.ok&&w.weapon==7&&w.magazine==0);
    Memory noCat;registry(noCat,false);Prepared n=prepare(noCat.reader(),s,o,in);CHECK(!n.ok&&n.why==shotrules::Admit::category);
    s.rec5A=0;s.recD1=0;CHECK(prepare(noCat.reader(),s,o,in).ok);                                                              // category 0 and no context path is the plain record
}
void judging(){
    Memory g;const uint64_t dummy=0x90000,sam=0x1000,bullet=0x8000,recv=sam+EntityReceiver;shotrules::ReplaySet set;
    const uint64_t refs[2]={0xAAA0,0xBBB0};set.add(refs,2,100,42,shotrules::KindPeer,5000);
    g.put<uint64_t>(bullet+BulletOwner,dummy+0x20);g.put<uint64_t>(bullet+BulletRef,0xAAA0);
    auto r=g.reader();BulletFacts f=judgeBullet(r,bullet,recv,dummy,sam,set,200);
    CHECK(f.replay&&f.ownerDummy&&f.ourSam&&f.who==42&&f.kind==shotrules::KindPeer&&f.owner==dummy);
    f=judgeBullet(r,bullet,0x7000,dummy,sam,set,200);CHECK(f.replay&&!f.ourSam);
    CHECK(!judgeBullet(r,bullet,recv,dummy,sam,set,6000).replay);                              // the entry expired
    CHECK(!judgeBullet(r,bullet,recv,0,sam,set,200).replay&&!judgeBullet(r,bullet,0,dummy,sam,set,200).replay&&!judgeBullet(r,0,recv,dummy,sam,set,200).replay);   // dummy unknown, no receiver, no bullet
    g.put<uint64_t>(bullet+BulletOwner,0x61020);f=judgeBullet(g.reader(),bullet,recv,dummy,sam,set,200);CHECK(!f.replay&&!f.ownerDummy);   // the game's own bullet whose freed reference was reused
    g.put<uint64_t>(bullet+BulletOwner,0);CHECK(!judgeBullet(g.reader(),bullet,recv,dummy,sam,set,200).replay);
    g.put<uint64_t>(bullet+BulletOwner,dummy+0x20);g.put<uint64_t>(bullet+BulletRef,0xCCC0);CHECK(!judgeBullet(g.reader(),bullet,recv,dummy,sam,set,200).replay);   // the dummy's, not ours
    g.put<uint64_t>(bullet+BulletRef,0xAAC0);                                                   // 0x20 apart is the same bullet
    g.put<uint64_t>(bullet+BulletRef,0xAAA0+0x20);CHECK(judgeBullet(g.reader(),bullet,recv,dummy,sam,set,200).replay);
    // the hit processor
    g.put<uint64_t>(bullet+BulletRef,0xAAA0);g.put<uint8_t>(bullet+BulletHitFlag,1);g.put<int32_t>(bullet+BulletState,2);
    CHECK(hitProcReplay(g.reader(),bullet,dummy,set,200));
    g.put<int32_t>(bullet+BulletState,1);CHECK(!hitProcReplay(g.reader(),bullet,dummy,set,200));
    g.put<int32_t>(bullet+BulletState,2);g.put<uint8_t>(bullet+BulletHitFlag,0);CHECK(!hitProcReplay(g.reader(),bullet,dummy,set,200));
    g.put<uint8_t>(bullet+BulletHitFlag,1);CHECK(!hitProcReplay(g.reader(),bullet,0,set,200)&&!hitProcReplay(g.reader(),bullet,0x91000,set,200));
}
void filtering(){
    shotrules::ReplaySet set;const uint64_t refs[1]={0xAAA0};set.add(refs,1,100,42,shotrules::KindPeer,5000);
    hostiledmg::Budget b;SamIn in;in.dummy=0x90000;in.now=200;in.haveSam=true;in.samRoot[0]=10;in.samRoot[1]=20;in.samRoot[2]=30;
    samdamage::View v;v.readable=true;v.ref=0xAAA0;v.attacker=0x90000;v.amount=500;v.hit[0]=10.5;v.hit[1]=20;v.hit[2]=31;
    using samdamage::Verdict;
    // not a replay: the game's own damage is never touched, whatever else holds
    samdamage::View own=v;own.ref=0x1234;CHECK(samDecision(own,set,in,b).verdict==Verdict::keep&&samDecision(own,set,in,b).amount<0);
    own=v;own.attacker=0x70000;CHECK(samDecision(own,set,in,b).verdict==Verdict::keep);        // the reference was reused by the game's own damage
    SamIn noDummy=in;noDummy.dummy=0;CHECK(samDecision(v,set,noDummy,b).verdict==Verdict::keep);
    // a replay with hostile mode off: dropped
    CHECK(samDecision(v,set,in,b).verdict==Verdict::drop);
    in.hostileOn=true;in.facts.optedIn=in.facts.hostileRun=in.facts.running=in.facts.inWorld=true;in.facts.level=hostiledmg::Level::Full;
    auto k=samDecision(v,set,in,b);CHECK(k.verdict==Verdict::keep&&k.amount==hostiledmg::AmountCap);                    // lands, capped
    samdamage::View ctx=v;ctx.ref=0;ctx.ctx=0xAAA0;CHECK(samDecision(ctx,set,in,b).verdict==Verdict::keep);               // matched by its context
    hostiledmg::Budget b2;samdamage::View far=v;far.hit[0]=40;CHECK(samDecision(far,set,in,b2).verdict==Verdict::drop);  // not at our Sam
    SamIn noSam=in;noSam.haveSam=false;CHECK(samDecision(v,set,noSam,b2).verdict==Verdict::drop);
    samdamage::View unread=v;unread.readable=false;CHECK(samDecision(unread,set,in,b2).verdict==Verdict::drop);
    SamIn safe=in;safe.facts.safeZone=true;CHECK(samDecision(v,set,safe,b2).verdict==Verdict::drop);
    SamIn down=in;down.facts.down=true;CHECK(samDecision(v,set,down,b2).verdict==Verdict::drop);
    {   // hostile_round_blood reaches the game thread through samDecision's blood out: only for a round whose own amount is 0, never untouched by default
        samdamage::View z=v;z.amount=0;hostiledmg::Budget bz;float blood=-1;
        samDecision(z,set,in,bz,nullptr,nullptr,&blood);CHECK(blood==0);
        SamIn rb=in;rb.facts.roundBlood=30;samDecision(z,set,rb,bz,nullptr,nullptr,&blood);CHECK(blood==30);
        samDecision(v,set,rb,bz,nullptr,nullptr,&blood);CHECK(blood==0);}
    {   // the reason a replay on our Sam did not land (the SHOTS line counts them) and how far the hit was from him
        uint8_t why=99;double miss=-5;hostiledmg::Budget b3;
        samDecision(v,set,in,b3,&why,&miss);CHECK(why==hostiledmg::ReasonLanded&&miss>0&&miss<1.5);
        samDecision(far,set,in,b3,&why,&miss);CHECK(why==hostiledmg::ReasonNotSam&&miss>20);
        samDecision(v,set,noSam,b3,&why,&miss);CHECK(why==hostiledmg::ReasonNoSam&&miss<0);
        samDecision(unread,set,in,b3,&why,&miss);CHECK(why==hostiledmg::ReasonUnread);
        samDecision(v,set,safe,b3,&why,&miss);CHECK(why==hostiledmg::ReasonRun);
        SamIn stam=in;stam.facts.level=hostiledmg::Level::Stamina;samDecision(v,set,stam,b3,&why,&miss);CHECK(why==hostiledmg::ReasonLevel);
        // a message with no amount (0, negative, NaN): the game's own amount stands, a tenth of the cap each from the budget: 15 a window at the defaults
        {samdamage::View z=v;hostiledmg::Budget bz;int landed=0,dropped=0;
         for(float a:{0.f,-1.f,std::nanf("")}){z.amount=a;for(int i=0;i<6;++i){auto r=samDecision(z,set,in,bz,&why,&miss);if(r.verdict==Verdict::keep&&r.amount<0&&why==hostiledmg::ReasonNoAmount)++landed;else ++dropped;}}
         CHECK(landed==15&&dropped==3);}
        {hostiledmg::Budget fresh;samdamage::View w=v;w.amount=4.4f;auto r=samDecision(w,set,in,fresh,&why,&miss);CHECK(r.verdict==Verdict::keep&&r.amount>0&&r.amount<=hostiledmg::AmountCap&&why==hostiledmg::ReasonLanded);}   // a fresh victim at full takes a first hit under the cap
        SamIn off=in;off.facts.optedIn=false;samDecision(v,set,off,b3,&why,&miss);CHECK(why==hostiledmg::ReasonOff);}
    SamIn late=in;late.now=9000;CHECK(samDecision(v,set,late,b2).verdict==Verdict::keep);                                // the set entry is gone: not a replay
}
void sites(){
    for(const auto* sp:{&EnqueueSite,&BulletASite,&BulletBSite,&HitProcSite,&BtSite})
        CHECK(sp->expect.size()>=codepatch::size(sp->form)&&!detour::trampoline(*sp,0x140000000+sp->rva).empty());
    CHECK(EnqueueSite.rva==0x2916860&&EnqueueSite.expect.size()==12&&BulletASite.expect.size()==14&&BulletBSite.rva==0x2912380&&HitProcSite.expect.size()==13&&BtSite.rva==0x2992d80&&BtSite.expect.size()==13);
    CHECK(Pins.size()==17);
    for(const auto& p:Pins)CHECK(p.name&&*p.name&&!p.bytes.empty()&&p.bytes.size()<=100&&p.rva>0x1000&&p.rva<0x5000000);
    bool create=false;for(const auto& p:Pins)create|=p.rva==RvaCreate&&p.bytes[0]==0x0f&&p.bytes[1]==0xb6;
    CHECK(create);
    // no hooked function is also pinned by something that a hook would change
    for(const auto& p:Pins)for(const auto* sp:{&EnqueueSite,&BulletASite,&BulletBSite,&HitProcSite,&BtSite})CHECK(!(p.rva>=sp->rva&&p.rva<sp->rva+sp->expect.size()));
}
// Our own round's record against the published camera and bodies (shotaim.h): a fresh view re-aims it keeping its speed, a stale or empty one leaves it.
void aiming(){
    AimView v;v.t=1000;v.cam.at[2]=1.7;v.cam.fwd[1]=1;
    shotaim::Body b;b.id=4;b.base[1]=b.top[1]=10;b.base[2]=0.1;b.top[2]=1.75;v.bodies.push_back(b);
    // origin (-0.4,-0.5,1.3) toward (0,30,1.7), 600 m/s
    float ov[8]={-0.4f,-0.5f,1.3f,0, 0,0,0,0};{double n=std::sqrt(0.4*0.4+30.5*30.5+0.4*0.4);ov[4]=float(0.4/n*600);ov[5]=float(30.5/n*600);ov[6]=float(0.4/n*600);}
    auto r=reaim(ov,v,1050);
    CHECK(r.used&&r.wrote&&r.out.verdict==shotaim::Verdict::fixed&&r.out.target==4&&r.degrees>0.5&&r.degrees<5);
    CHECK(std::fabs(std::sqrt(double(r.velocity[0])*r.velocity[0]+double(r.velocity[1])*r.velocity[1]+double(r.velocity[2])*r.velocity[2])-600)<0.01);   // the speed is the game's
    CHECK(r.velocity[0]>ov[4]&&r.velocity[1]<ov[5]);                                                                                                     // turned toward the body at 10 m, not past it at 30 m
    CHECK(!reaim(ov,v,1000+shotaim::FreshMs+1).wrote&&reaim(ov,v,1000+shotaim::FreshMs+1).stale&&!reaim(ov,v,900).wrote);                                // an old (or future) camera is not used
    {AimView none=v;none.bodies.clear();auto e=reaim(ov,none,1050);CHECK(!e.used&&!e.wrote&&!e.stale);AimView off;CHECK(!reaim(ov,off,0).used);}       // withdrawn: nothing
    {float still[8]={};still[0]=1;CHECK(!reaim(still,v,1050).used);float nan[8]={};std::memcpy(nan,ov,sizeof nan);nan[5]=NAN;CHECK(!reaim(nan,v,1050).used);}   // no speed, no aim
    {AimView rock=v;rock.bodies[0].base[1]=rock.bodies[0].top[1]=40;auto e=reaim(ov,rock,1050);CHECK(e.used&&!e.wrote&&e.out.verdict==shotaim::Verdict::nearer);}   // the game's round met the ray in front of that body
}
}
// The Xbox app's build: the Enqueue takes no bullet system in rcx (it reads the global itself), so the hook reads the global; three
// detours steal the Xbox's own first bytes (whole instructions, long enough for their jump).
void xbox(){
    static const mod::image::Run runs[]={{0x1000,0x1000,0x7ff0000}};
    static const mod::image::Map xmap{"xbox","00",runs,1},other{"epic","00",runs,1};
    const uint64_t B=0x140000000;std::map<uint64_t,uint8_t> mem;
    const uint64_t sys=0x2222333344445555ull;for(int i=0;i<8;++i)mem[B+RvaSysGlobal+i]=uint8_t(sys>>(8*i));
    Reader r=[&](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;};
    CHECK(enqueueSystem(r,mod::ImageBase(B,&xmap),0x77)==sys);
    CHECK(enqueueSystem(r,mod::ImageBase(B,&other),0x77)==0x77&&enqueueSystem(r,mod::ImageBase(B),0x77)==0x77);
    for(const auto* sp:{&EnqueueSite,&BulletASite,&BulletBSite,&HitProcSite,&BtSite}){
        const auto x=detour::forBuild(*sp,&xmap);
        CHECK(x.expect.size()>=codepatch::size(x.form)&&!detour::trampoline(x,B+x.rva).empty());}
    CHECK(detour::forBuild(EnqueueSite,&xmap).expect[11]==0x40&&detour::forBuild(BtSite,&xmap).expect.size()==15&&detour::forBuild(BulletASite,&xmap).expect==BulletASite.expect);
}
int main(){
    reads();shots();preparing();judging();filtering();aiming();sites();xbox();
    if(failures){std::fprintf(stderr,"shotsync test: %u failure(s)\n",failures);return 1;}
    std::puts("shotsync: all checks passed");return 0;
}
