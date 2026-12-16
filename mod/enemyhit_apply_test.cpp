// Native hit apply for shared human enemies / MULEs (enemyhit_apply.h, Stranded Together plan D2): verifies strict authority, stale age,
// target/owner identity, synthetic-serial echo suppression, per-member 300 ms serial dedupe, DamageInfo -> OnHit delivery with MULE
// serial prefix 0x5C, hit-point proximity snapping, and group_enemy_restrain-guarded tie-gauge fill and continuous decay hold.
#include "enemyhit_apply.h"
#include "actor_layout.h"
#include "boss_layout.h"
#include "mulehit.h"
#include "spawners.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <vector>
#include "../common/test_support.h"

using namespace mod::enemyhitapply;
namespace eh=mod::enemyhit;
namespace er=mod::enemyrelay;
namespace da=mod::damageapply;
namespace mh=mod::mulehit;
namespace DamageApply=mod::game::DamageApply;

namespace {

struct FakeWorld {
    std::map<uint64_t,uint8_t> mem;
    std::vector<std::string> calls;
    uint64_t base=0x140000000ULL;
    uint64_t ctx=0x10000,params=0x10000+DamageApply::ParamsFromCtx,resource=0x30000,onHit=0x7000;
    uint64_t actor=0x40000,entity=0x50000,damageComp=0x58000,recvVt=0x60000;
    uint32_t credit=0x4321;
    uint8_t lastDi[DamageApply::DamageInfoBytes]{};
    uint64_t hitAt=0;
    er::Gauge gauge{20.f,100.f,false};
    int gaugeWrites=0;
    bool damageReady=true,recvOk=true;

    template<class T> void put(uint64_t a,T v){for(size_t i=0;i<sizeof v;++i)mem[a+i]=reinterpret_cast<const uint8_t*>(&v)[i];}
    template<class T> T get(uint64_t a) const {T v{};for(size_t i=0;i<sizeof v;++i){auto it=mem.find(a+i);if(it!=mem.end())reinterpret_cast<uint8_t*>(&v)[i]=it->second;}return v;}

    void setupTarget(double x=100.0,double y=200.0,double z=5.0){
        const uint64_t recv=entity+DamageApply::ReceiverOfEntity;
        put<uint64_t>(recv,recvVt);
        put<uint8_t>(recv+DamageApply::ReceiverTag,recvOk?1:0);
        put<uint64_t>(recvVt+DamageApply::ReceiverVt,onHit);
        // Actor -> entity weak pointer (actor+0x68 points to entity+0x20, actorEntity subtracts Bias=0x20).
        put<uint64_t>(actor+mod::game::GameActor::EntityWeak,entity+mod::game::WeakPtrRTTITarget::Bias);
        // Actor -> DSMuleDamageComponent (vtable + owner entity).
        put<uint64_t>(actor+mh::ActorDamage,damageComp);
        put<uint64_t>(damageComp,base+mh::DamageVtable);
        put<uint64_t>(damageComp+mh::DamageEntity,entity);
        double pos[3]={x,y,z};
        for(size_t i=0;i<sizeof pos;++i)mem[actor+mod::spawners::ActorPosition+i]=reinterpret_cast<const uint8_t*>(pos)[i];
    }

    mod::discovery::Sampler sampler() const {
        mod::discovery::Sampler s([this](uint64_t a,void* out,size_t n){
            for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}
            return true;},base);
        return s;
    }

    Ops ops(){
        Ops o;
        o.damageReady=damageReady;
        o.damage.read=[this](uint64_t a,void* out,size_t n){
            for(size_t i=0;i<n;++i){auto it=mem.find(a+i);reinterpret_cast<uint8_t*>(out)[i]=it!=mem.end()?it->second:0;}
            return true;};
        o.damage.write=[this](uint64_t a,const void* in,size_t n){
            for(size_t i=0;i<n;++i)mem[a+i]=reinterpret_cast<const uint8_t*>(in)[i];
            return true;};
        o.damage.ctxCreate=[this](uint64_t owner,uint16_t a){calls.push_back("ctx "+std::to_string(owner)+" "+std::to_string(a));return ctx;};
        o.damage.ctxParams=[this](uint64_t){calls.push_back("params");return params;};
        o.damage.attackEntry=[this](uint16_t){calls.push_back("entry");return resource;};
        o.damage.damageInfoInit=[this](void*,uint64_t,float,const float*,float,uint32_t){calls.push_back("init");};
        o.damage.onHit=[this](uint64_t r,void* di){calls.push_back("onhit");hitAt=r;std::memcpy(lastDi,di,sizeof lastDi);};
        o.damage.release=[this](void*){calls.push_back("release");};
        o.damage.onHitAddress=onHit;
        o.creditId=[this]{return credit;};
        o.readGauge=[this](uint64_t d,er::Gauge& out){if(d!=damageComp)return false;out=gauge;return true;};
        o.writeGauge=[this](uint64_t d,float v){if(d!=damageComp)return false;gauge.value=v;++gaugeWrites;return true;};
        return o;
    }

    Target target(bool mine=true,bool live=true,uint8_t cond=mod::enemies::Up){
        return readTarget(sampler(),0x11,actor,mine,live,cond,40);
    }
};

eh::Hit nativeHit(uint16_t attack=0x117,float life=25.f,float conscious=30.f,double px=101.0,double py=200.5,double pz=5.0,uint16_t seq=1){
    mh::MuleHit m;
    m.attackId=attack;m.life=life;m.conscious=conscious;m.reaction=1.f;m.joint=5;
    m.pos[0]=px;m.pos[1]=py;m.pos[2]=pz;
    m.normal[2]=1.f;m.impulse[0]=3.f;m.impulse[1]=4.f;
    auto h=mh::toHit(m,0x11);
    h.seq=seq;
    return h;
}

void requestBuilding(){
    FakeWorld w;w.setupTarget(100,200,5);
    const Target t=w.target();
    CHECK(t.entity==w.entity&&t.damageComp==w.damageComp&&t.posKnown&&t.pos[0]==100.0);

    da::Request r;
    CHECK(buildRequest(nativeHit(0x117,25.f,30.f,101.0,200.5,5.0),t,r));
    CHECK(r.attack==0x117&&r.amount==25.f&&r.part==5&&r.noOwner&&r.serialPrefix==er::SerialPrefixMule);
    CHECK(std::fabs(r.point[0]-101.0)<0.02&&std::fabs(r.point[1]-200.5)<0.02);

    // Zero or far (>25 m) hit points snap to the target's live position.
    CHECK(buildRequest(nativeHit(0x117,15.f,0.f,500.0,200.0,5.0),t,r));
    CHECK(r.point[0]==100.0&&r.point[1]==200.0&&r.point[2]==5.0);
    CHECK(buildRequest(nativeHit(0x117,15.f,0.f,0.0,0.0,0.0),t,r));
    CHECK(r.point[0]==100.0&&r.point[1]==200.0&&r.point[2]==5.0);

    // Out-of-range joint falls back to 0xffffffff; huge damage clamps to 1000.
    auto big=nativeHit(0x01,2500.f,0.f);big.native.joint=99;
    CHECK(buildRequest(big,t,r)&&r.part==0xffffffffu&&r.amount==AmountApplyMax);

    // An unknown skeleton never accepts a remote joint as a part index.
    Target unknownJoint=t;unknownJoint.jointCount=0;
    auto jointed=nativeHit(0x117,25.f,0.f);jointed.native.joint=5;
    CHECK(buildRequest(jointed,unknownJoint,r)&&r.part==0xffffffffu);
    CHECK(buildRequest(jointed,t,r)&&r.part==5);

    // Only life damage becomes the DamageInfo amount; conscious-only (knockout) damage is not reinterpreted as life.
    CHECK(!buildRequest(nativeHit(0x117,0.f,30.f),t,r));
    CHECK(!buildRequest(nativeHit(0x10b,0.f,30.f),t,r));                 // a conscious-only shove takes the pool path for its stamina
    CHECK(buildRequest(nativeHit(0x10b,0.f,0.f),t,r)&&r.amount==0.f);    // a zero/zero shove is applied for its stagger only

    // Shove/tackle may carry zero damage; ordinary weapon with zero damage is rejected.
    CHECK(buildRequest(nativeHit(0x10b,0.f,0.f),t,r)&&r.amount==0.f);
    CHECK(!buildRequest(nativeHit(0x117,0.f,0.f),t,r));

    // Plain hit (no FlagNative) or unsafe attacks (0x180, vehicle, bola, strand) are rejected.
    eh::Hit plain=nativeHit();plain.flags=0;CHECK(!buildRequest(plain,t,r));
    for(uint16_t bad:{uint16_t(0),uint16_t(0x180),uint16_t(0x18d),uint16_t(0x1e),uint16_t(0x1f),uint16_t(0x102),uint16_t(0x103),
                      uint16_t(0x157),uint16_t(0x158),uint16_t(0x15b),uint16_t(0x15c),uint16_t(0x15d),uint16_t(0x17d)}){
        CHECK(!buildRequest(nativeHit(bad,20.f,20.f),t,r));
    }
}

void damageApplyAndProtections(){
    FakeWorld w;w.setupTarget(100,200,5);
    Engine e(w.ops());
    const Target t=w.target();
    Settings on{true,false};

    // Valid hit on owned live MULE delivers with MULE serial prefix 0x5C and local credit id.
    auto out=e.applyDamage(2,nativeHit(0x117,25.f,30.f,101.0,200.5,5.0,10),t,on,1000);
    CHECK(out.verdict==Verdict::AppliedDamageInfo&&out.applied());
    CHECK((out.serial&0xff000000u)==er::SerialPrefixMule&&(out.serial&0x00ffffffu)==1);
    CHECK(w.get<uint32_t>(w.params+DamageApply::ParamSerial)==out.serial);
    CHECK(w.get<uint32_t>(w.params+DamageApply::ParamCredit)==w.credit);
    CHECK(w.hitAt==w.entity+DamageApply::ReceiverOfEntity);
    CHECK(w.calls==std::vector<std::string>({"ctx 0 279","params","entry","init","onhit","release"}));

    // Duplicate (from, seq) within 300 ms is refused without calling into the game.
    w.calls.clear();
    auto dup=e.applyDamage(2,nativeHit(0x117,25.f,30.f,101.0,200.5,5.0,10),t,on,1200);
    CHECK(dup.verdict==Verdict::Duplicate&&w.calls.empty()&&e.counters().duplicates==1);

    // Same (from, seq) on a DIFFERENT target key succeeds (e.g. cleave/blast hitting two MULEs), and past 300 ms on the same target succeeds.
    Target t2=t;t2.key=0x22;
    auto h2=nativeHit(0x117,25.f,30.f,101.0,200.5,5.0,10);h2.key=0x22;
    CHECK(e.applyDamage(2,h2,t2,on,1200).verdict==Verdict::AppliedDamageInfo);
    CHECK(e.applyDamage(2,nativeHit(0x117,25.f,30.f,101.0,200.5,5.0,10),t,on,1350).verdict==Verdict::AppliedDamageInfo);

    // Authority guard: puppet / non-owned member is refused.
    w.calls.clear();
    CHECK(e.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,11),w.target(false),on,2000).verdict==Verdict::NotAuthority&&w.calls.empty());

    // Stale hit guard: age > StaleHitMaxMs is refused.
    auto stale=nativeHit(0x117,25.f,30.f,101,200,5,12);stale.ageMs=er::StaleHitMaxMs+1;
    CHECK(e.applyDamage(2,stale,t,on,2000).verdict==Verdict::Stale&&w.calls.empty());

    // Target guards: dead, not live, missing entity/damage component, or wrong component owner.
    CHECK(e.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,13),w.target(true,true,mod::enemies::Dead),on,2000).verdict==Verdict::BadTarget&&w.calls.empty());
    CHECK(e.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,14),w.target(true,false,mod::enemies::Up),on,2000).verdict==Verdict::BadTarget&&w.calls.empty());
    {
        FakeWorld badOwner=w;
        badOwner.put<uint64_t>(badOwner.damageComp+mh::DamageEntity,badOwner.entity+0x100);
        const Target bt=badOwner.target();
        CHECK(bt.damageComp==0);
        CHECK(e.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,15),bt,on,2000).verdict==Verdict::BadTarget&&w.calls.empty());
    }

    // Sender attribution: a relayed hit is applied with the sender's body as the context owner and its GameActor id as the credit;
    // it is never silently credited to this game's own porter.
    w.calls.clear();
    auto remote=e.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,41),t,on,2000,0,uint64_t(0x90000),0x777u);
    CHECK(remote.verdict==Verdict::AppliedDamageInfo);
    CHECK(w.calls==std::vector<std::string>({"ctx "+std::to_string(uint64_t(0x90000))+" 279","params","entry","init","onhit","release"}));
    CHECK(w.get<uint32_t>(w.params+DamageApply::ParamCredit)==0x777u);

    // An unreadable credit (0) is refused before the game call so the safe pool path handles it instead of a delivered-but-dropped hit.
    FakeWorld noCredit=w;noCredit.credit=0;noCredit.calls.clear();
    Engine enc(noCredit.ops());
    CHECK(enc.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,42),noCredit.target(),on,2000).verdict==Verdict::Unattributed
          &&noCredit.calls.empty()&&enc.counters().unattributed==1);

    // attribute(): a relayed hit is credited to the sender's own actor id when its body here reads one, else to the game's "no actor"
    // id (our bodies have no GameActor, live 2026-12-13), never to this game's own porter (credit 0 = the local porter). A local hit
    // keeps the local porter and no owner.
    {
        constexpr uint32_t No=mod::game::GameActor::NoActor;
        auto a=attribute(7,7,0x90000,true,0x777u);CHECK(a.owner==0&&a.credit==0);                                // our own hit
        a=attribute(2,7,0x90000,true,0x777u);CHECK(a.owner==0x90000&&a.credit==0x777u);                         // a body with an actor id
        a=attribute(2,7,0x90000,true,No);CHECK(a.owner==0x90000&&a.credit==No);                                  // a body without one
        a=attribute(2,7,0x90000,false,0x777u);CHECK(a.owner==0x90000&&a.credit==No);                             // an unread id is no id
        a=attribute(2,7,0,false,0);CHECK(a.owner==0&&a.credit==No);                                              // no body shown here
        a=attribute(2,7,0x90000,true,0);CHECK(a.credit==No);
        // Through the engine: the no-actor credit is written and the game is called; the local porter's id never is.
        FakeWorld nb=w;nb.calls.clear();Engine en(nb.ops());
        a=attribute(2,7,0x90000,true,No);
        CHECK(en.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,46),nb.target(),on,2000,0,a.owner,a.credit).verdict==Verdict::AppliedDamageInfo);
        CHECK(nb.get<uint32_t>(nb.params+DamageApply::ParamCredit)==No&&nb.get<uint32_t>(nb.params+DamageApply::ParamCredit)!=nb.credit);
        a=attribute(2,7,0,false,0);nb.calls.clear();
        CHECK(en.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,47),nb.target(),on,2100,0,a.owner,a.credit).verdict==Verdict::AppliedDamageInfo);
        CHECK(nb.calls.size()>0&&nb.calls[0]=="ctx 0 279"&&nb.get<uint32_t>(nb.params+DamageApply::ParamCredit)==No);
    }

    // Echo guard: only the exact serials this engine already injected are echoes. A genuine native event id that merely shares a
    // synthetic prefix is not.
    FakeWorld echoWorld=w;echoWorld.calls.clear();
    Engine ee(echoWorld.ops());
    const auto firstEcho=ee.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,43),echoWorld.target(),on,3000);
    CHECK(firstEcho.verdict==Verdict::AppliedDamageInfo);
    echoWorld.calls.clear();
    CHECK(ee.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,44),echoWorld.target(),on,3100,firstEcho.serial).verdict==Verdict::Echo
          &&echoWorld.calls.empty()&&ee.counters().echoes==1);
    CHECK(ee.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,45),echoWorld.target(),on,3200,er::SerialPrefixMule|0x123456u).verdict==Verdict::AppliedDamageInfo);

    // The fallback is opt-in: a default Settings (group_enemy_native_damage off) refuses before any game call, so the record queue
    // and the pools apply the hit as before.
    Settings dflt;
    CHECK(!dflt.nativeDamageApply&&!dflt.restrainApply);
    w.calls.clear();
    CHECK(e.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,16),t,dflt,2000).verdict==Verdict::GuardedOff&&w.calls.empty());
    Settings off{false,false};
    CHECK(e.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,17),t,off,2000).verdict==Verdict::GuardedOff&&w.calls.empty());

    // Unavailable native ops fails closed cleanly.
    FakeWorld unavail=w;unavail.damageReady=false;
    Engine eu(unavail.ops());
    CHECK(eu.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,18),t,on,2000).verdict==Verdict::Unavailable);

    // Receiver mismatch returns Failed with Step::NoReceiver.
    FakeWorld badRecv=w;badRecv.recvOk=false;badRecv.setupTarget(100,200,5);
    Engine erEngine(badRecv.ops());
    auto fail=erEngine.applyDamage(2,nativeHit(0x117,25.f,30.f,101,200,5,19),badRecv.target(),on,2000);
    CHECK(fail.verdict==Verdict::Failed&&fail.step==da::Step::NoReceiver);
}

void restrainAndHold(){
    FakeWorld w;w.setupTarget(100,200,5);
    w.gauge={15.f,100.f,true};
    Engine e(w.ops());
    const Target t=w.target();
    auto rope=nativeHit(0x15c,0.f,20.f,100,200,5,30);
    CHECK((rope.flags&eh::FlagTied)!=0);

    // Default settings (group_enemy_restrain=false): guarded off, ZERO writes to the tie gauge.
    Settings guarded{true,false};
    auto gOut=e.applyRestrain(rope,t,guarded,1000);
    CHECK(gOut.verdict==Verdict::GuardedOff&&w.gaugeWrites==0&&w.gauge.value==15.f&&e.activeHolds()==0&&e.counters().restrainGuarded==1);

    // Non-authority, stale, dead or bad target refused even when enabled.
    Settings enabled{true,true};
    CHECK(e.applyRestrain(rope,w.target(false),enabled,1000).verdict==Verdict::NotAuthority&&w.gaugeWrites==0);
    auto staleRope=rope;staleRope.ageMs=er::StaleHitMaxMs+10;
    CHECK(e.applyRestrain(staleRope,t,enabled,1000).verdict==Verdict::Stale&&w.gaugeWrites==0);
    CHECK(e.applyRestrain(rope,w.target(true,true,mod::enemies::Dead),enabled,1000).verdict==Verdict::BadTarget&&w.gaugeWrites==0);

    // Enabled (group_enemy_restrain=true): fills tie gauge to max and registers decay hold.
    auto rOut=e.applyRestrain(rope,t,enabled,1000);
    CHECK(rOut.verdict==Verdict::AppliedRestrain&&rOut.applied()&&rOut.holding&&w.gauge.value==100.f&&w.gaugeWrites==1&&e.activeHolds()==1);

    // Subsequent tick after game decay tops the gauge back up while owned and live.
    w.gauge.value=80.f;
    CHECK(e.tickHolds(1500,enabled,[&](uint64_t k)->std::optional<Target>{return k==t.key?std::optional<Target>(t):std::nullopt;})==1);
    CHECK(w.gauge.value==100.f&&w.gaugeWrites==2&&e.counters().restrainHeld==1);

    // Authority lost: hold is dropped immediately and no write occurs.
    w.gauge.value=75.f;
    CHECK(e.tickHolds(2000,enabled,[&](uint64_t k)->std::optional<Target>{return k==t.key?std::optional<Target>(w.target(false)):std::nullopt;})==0);
    CHECK(e.activeHolds()==0&&w.gauge.value==75.f&&w.gaugeWrites==2);

    // Hold expires after RestrainHoldMaxMs and also clears immediately if group_enemy_restrain turns off.
    CHECK(e.applyRestrain(rope,t,enabled,3000).verdict==Verdict::AppliedRestrain&&e.activeHolds()==1);
    CHECK(e.tickHolds(3000+er::RestrainHoldMaxMs,enabled,[&](uint64_t){return std::optional<Target>(t);})==0&&e.activeHolds()==0);

    CHECK(e.applyRestrain(rope,t,enabled,4000).verdict==Verdict::AppliedRestrain&&e.activeHolds()==1);
    CHECK(e.tickHolds(4100,guarded,[&](uint64_t){return std::optional<Target>(t);})==0&&e.activeHolds()==0);

    CHECK(e.summary().find("damage_applied ")!=std::string::npos&&e.summary().find("restrain_held ")!=std::string::npos);
}

}  // namespace

int main(){
    requestBuilding();
    damageApplyAndProtections();
    restrainAndHold();
    if(failures){std::fprintf(stderr,"enemyhit_apply: %d failure(s)\n",failures);return 1;}
    std::puts("enemyhit_apply: all checks passed");
    return 0;
}
