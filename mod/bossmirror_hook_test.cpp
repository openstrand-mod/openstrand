// A4 native boss damage scaling fake oracle (bossmirror_hook.h, bossmirror_glue.h, storyboss.h):
// Models the live-proven native Cliff (0x2fb6fb0) and Higgs (0x2fea2e0) damage pipelines where OnMsgDamage ignores
// DamageInfo.amount and derives the queued entry's life damage from the attack id (505 for Cliff 0x47, 1190 for Higgs 0x104;
// mod/game_offsets.md). Proves that applier-level scaling reduces owner boss damage by damageScale(players) for 2+ players,
// preserves visitor watch/drop ownership, Higgs phase-2 special finish (kind 6), solo/disabled/unrelated-actor passthrough,
// scale sanitization bounds, and unknown-build prologue pin refusal.
#include "bossmirror_glue.h"
#include "bossmirror_hook.h"
#include "boss_layout.h"
#include "damageapply.h"
#include "storyboss.h"
#include "xboxpins_test.h"
#include "bt_layout.h"
#include "../world/relay.h"
#include "../common/test_support.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <vector>

using namespace mod;
namespace bc=ds::broadcast;
namespace mb=mod::bossmirror;
namespace da=mod::damageapply;
using namespace mod::game;

namespace {
const std::array<uint8_t,16> Build{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
bool near(float a,float b,float tol=0.05f){return std::fabs(a-b)<=tol;}

// Fake native boss instance matching the verified layouts in mod/boss_layout.h and mod/game_offsets.md:
// OnHit -> OnMsgDamage ignores DamageInfo.amount and queues an applier entry whose damage is derived solely from attack id;
// drainUpdate() models OnMsgEntityUpdate calling the detoured applier (dispatchCliff / dispatchHiggs) and then the native body.
struct FakeNativeBoss {
    mb::Kind kind=mb::Kind::Cliff;
    uint64_t actor=0,entity=0,onHit=0x7000,ctx=0x10000,params=0x10000+DamageApply::ParamsFromCtx,resource=0x30000;
    float life=3000.f,maxLife=3000.f,stamina=500.f;
    uint8_t phase=0,downLatch=0;
    bool watched=false;
    uint32_t serial=0;
    std::map<uint64_t,uint8_t> mem;
    std::vector<std::array<uint8_t,BossApplier::EntryBytes>> queue;
    std::vector<mb::hook::Action> actions;

    FakeNativeBoss(mb::Kind k,uint64_t a,uint64_t e,float hp):kind(k),actor(a),entity(e),life(hp),maxLife(hp){
        const uint64_t recv=entity+DamageApply::ReceiverOfEntity,vt=entity+0x400;
        put<uint64_t>(recv,vt);
        put<uint8_t>(recv+DamageApply::ReceiverTag,1);
        put<uint64_t>(vt+DamageApply::ReceiverVt,onHit);
    }
    template<class T> void put(uint64_t at,T v){
        for(size_t i=0;i<sizeof v;++i)mem[at+i]=reinterpret_cast<const uint8_t*>(&v)[i];
    }
    template<class T> T get(uint64_t at) const {
        T v{};for(size_t i=0;i<sizeof v;++i){auto it=mem.find(at+i);reinterpret_cast<uint8_t*>(&v)[i]=it!=mem.end()?it->second:0;}
        return v;
    }
    // Native attack-id-derived damage matching the 2026-12-10 live measurements (DamageInfo.amount is deliberately ignored).
    static float nativeDamageFor(mb::Kind k,uint16_t attack){
        if(k==mb::Kind::Cliff)return attack==0x47?505.f:200.f;
        return attack==0x104?1190.f:300.f;
    }
    void enqueueFromAttack(uint16_t attack,uint32_t higgsKind=0){
        std::array<uint8_t,BossApplier::EntryBytes> entry{};
        const float dmg=nativeDamageFor(kind,attack);
        if(kind==mb::Kind::Cliff){
            const float stam=80.f;
            std::memcpy(entry.data()+BossApplier::CliffDamage,&dmg,4);
            std::memcpy(entry.data()+BossApplier::CliffStamina,&stam,4);
            std::memcpy(entry.data()+BossApplier::CliffAttack,&attack,2);
        }else{
            std::memcpy(entry.data()+BossApplier::HiggsDamage,&dmg,4);
            std::memcpy(entry.data()+BossApplier::HiggsAttack,&attack,2);
            std::memcpy(entry.data()+BossApplier::HiggsKind,&higgsKind,4);
        }
        queue.push_back(entry);
    }
    // Delivers a hit through damageapply::apply -> OnHit -> OnMsgDamage (ignoring DamageInfo.amount).
    da::Ops ops(){
        da::Ops o;
        o.read=[this](uint64_t a,void* out,size_t n){for(size_t i=0;i<n;++i)reinterpret_cast<uint8_t*>(out)[i]=get<uint8_t>(a+i);return true;};
        o.write=[this](uint64_t a,const void* in,size_t n){for(size_t i=0;i<n;++i)mem[a+i]=reinterpret_cast<const uint8_t*>(in)[i];return true;};
        o.ctxCreate=[this](uint64_t,uint16_t){return ctx;};
        o.ctxParams=[this](uint64_t){return params;};
        o.attackEntry=[this](uint16_t a){put<uint16_t>(resource+DamageApply::AttackId,a);return resource;};
        o.damageInfoInit=[](void*,uint64_t,float,const float*,float,uint32_t){};
        o.onHit=[this](uint64_t,void*){
            // DSCliffDamageComponent::OnMsgDamage (0x2fc8160) / DSHiggsDamageComponent::OnMsgDamage (0x2fc8ce0):
            // ignores DamageInfo.amount and queues the attack-id-derived entry for OnMsgEntityUpdate.
            const uint16_t atk=get<uint16_t>(params+DamageApply::ParamAttack);
            enqueueFromAttack(atk,0);
            const auto id=get<uint32_t>(params+DamageApply::ParamSerial);
            std::memcpy(queue.back().data()+(kind==mb::Kind::Cliff?0x60:0x48),&id,4);
        };
        o.release=[](void*){};
        o.onHitAddress=onHit;
        return o;
    }
    bool deliverViaDamageApply(uint16_t attack,float diAmount,bool finish=false){
        auto o=ops();
        if(finish)o.noteSynthetic=[this](uint32_t id){mb::hook::expect(id,kind,entity,true,false);};
        da::Request req;req.attack=attack;req.amount=diAmount;req.point[0]=1;req.point[1]=2;req.point[2]=3;
        return da::apply(o,entity,0,0x1001,req,serial).delivered;
    }
    // Models OnMsgEntityUpdate (0x2fda110 / 0x2fdb010) draining queued hits through the detoured applier.
    void drainUpdate(){
        auto pending=std::move(queue);queue.clear();
        for(auto& e:pending){
            if(kind==mb::Kind::Cliff){
                const auto act=mb::hook::dispatchCliff(actor,watched,e.data());
                actions.push_back(act);
                if(act==mb::hook::Action::Drop)continue;
                // Native Cliff applier 0x2fb6fb0 -> 0x2fe9c10: subtracts entry+0x00 from actor+0x160 and entry+0x08 from stamina.
                float d=0,st=0;
                std::memcpy(&d,e.data()+BossApplier::CliffDamage,4);
                std::memcpy(&st,e.data()+BossApplier::CliffStamina,4);
                life=std::max(0.f,life-d);
                stamina=std::max(0.f,stamina-st);
            }else{
                const auto act=mb::hook::dispatchHiggs(entity,watched,e.data());
                actions.push_back(act);
                if(act==mb::hook::Action::Drop)continue;
                // Native Higgs applier 0x2fea2e0: subtracts entry+0x40 from actor+0x158; phase 2 floors at 1.0 unless kind == 6.
                float d=0;uint32_t k=0;
                std::memcpy(&d,e.data()+BossApplier::HiggsDamage,4);
                std::memcpy(&k,e.data()+BossApplier::HiggsKind,4);
                if(phase==2&&k==BossApplier::HiggsKindSpecial){
                    life=0.f;
                }else if(phase==2){
                    const float next=life-d;
                    if(next<=1.f){life=1.f;downLatch=1;}else life=next;
                }else{
                    life=std::max(0.f,life-d);
                }
            }
        }
    }
};

storyboss::Local humanLocal(mb::Kind k,const FakeNativeBoss& b,const std::array<double,3>& porterAt){
    storyboss::Local l;
    l.inBoss=true;l.understood=true;l.available=true;
    l.kind=k==mb::Kind::Cliff?bc::StoryBossCliff:bc::StoryBossHiggs;
    l.at=porterAt;l.hasBossPos=true;l.bossPos={0,0,0};
    l.bossDistance=std::sqrt(porterAt[0]*porterAt[0]+porterAt[1]*porterAt[1]+porterAt[2]*porterAt[2]);
    storyboss::Part p;
    p.address=b.actor+(k==mb::Kind::Cliff?DSCliffGameActor::Life:DSHiggsGameActor::Life);
    p.percent=b.maxLife>0?b.life/b.maxLife*100.f:0.f;
    p.humanActor=b.actor;p.humanEntity=b.entity;p.humanKind=l.kind;p.humanPhase=b.phase;
    l.parts={p};
    storyboss::Mirror m;m.state=1;m.poseKnown=true;m.pos={0,0,0};
    l.mirror=m;l.bossLife=b.life;
    return l;
}

// End-to-end 2- and 3-player Cliff/Higgs fight over real StoryBoss + world::Relay + FakeNativeBoss + bossmirror::hook.
void endToEndHumanScaling(mb::Kind kind){
    mb::hook::resetState();
    const uint16_t atk=mb::profile(kind).testAttack;
    const float rawDmg=FakeNativeBoss::nativeDamageFor(kind,atk);
    const float startHp=kind==mb::Kind::Cliff?3000.f:6000.f;

    struct Peer {
        uint64_t id=0;world::RelayAddress addr{};std::array<double,3> at{};
        std::unique_ptr<bc::Client> client;
        std::unique_ptr<storyboss::StoryBoss> boss;
        std::unique_ptr<FakeNativeBoss> native;
        bool gone=false;
    };
    struct Net {
        struct Packet {bool up=false;world::RelayAddress addr;std::vector<uint8_t> bytes;};
        uint64_t now=100000;
        std::deque<Packet> q;
        std::vector<std::unique_ptr<Peer>> peers;
        static world::RelayConfig cfg(){world::RelayConfig c;c.token="k";c.seed=7;c.maxPlayers=16;return c;}
        world::Relay relay{cfg(),[this](const world::RelayAddress& to,const uint8_t* d,size_t n){q.push_back({false,to,{d,d+n}});}};
        Peer& add(mb::Kind k,uint64_t id,std::array<double,3> at,float hp,storyboss::Settings s){
            auto p=std::make_unique<Peer>();p->id=id;p->at=at;p->addr={0x7f000001,uint16_t(43000+peers.size())};
            p->native=std::make_unique<FakeNativeBoss>(k,0xA00000+id*0x1000,0xE00000+id*0x1000,hp);
            bc::ClientConfig cc;cc.token="k";cc.nickname="P"+std::to_string(id);cc.id=id;cc.build=Build;
            auto addr=p->addr;
            p->client=std::make_unique<bc::Client>(cc,[this,addr](const uint8_t* d,size_t n){q.push_back({true,addr,{d,d+n}});});
            Peer* raw=p.get();
            storyboss::Api api;
            api.applyHit=[raw](const storyboss::Part&,const storyboss::Hit& h,const std::array<double,3>&){
                return raw->native->deliverViaDamageApply(h.attack,h.amount,h.kind==BossApplier::HiggsKindSpecial);
            };
            p->boss=std::make_unique<storyboss::StoryBoss>(s,std::move(api),nullptr);
            peers.push_back(std::move(p));
            return *peers.back();
        }
        void syncOwnerScale(mb::Kind k,Peer& owner,bool scaleSetting){
            auto l=humanLocal(k,*owner.native,owner.at);
            auto plan=mb::scalePlanFor(scaleSetting,true,owner.boss->role(),l,owner.boss->activePlayers(now),owner.boss->activeDamageScale(now));
            if(plan.active)mb::hook::scale(plan.kind,plan.target,plan.factor);
            else mb::hook::scale(k,0,1.f);
        }
        void step(mb::Kind k,bool scaleSetting,uint64_t dt=50){
            now+=dt;
            for(auto& p:peers){
                if(p->gone)continue;
                p->client->setPosition(p->at,0);
                p->client->tick(now);p->client->takeEvents();
                auto l=humanLocal(k,*p->native,p->at);
                p->boss->tick(l,*p->client,now);
                if(p->boss->role()==storyboss::Role::Owner){
                    syncOwnerScale(k,*p,scaleSetting);
                }else if(p->boss->joined()){
                    // Visitor's copy is watched and never arms scaling.
                    CHECK(p->boss->activeDamageScale(now)==1.f);
                    auto visPlan=mb::scalePlanFor(scaleSetting,true,p->boss->role(),l,p->boss->activePlayers(now),p->boss->activeDamageScale(now));
                    CHECK(!visPlan.active);
                    p->native->watched=true;
                    p->boss->setLifeOwned(true);
                }
            }
            for(auto& p:peers)if(!p->gone)p->native->drainUpdate();
            size_t n=q.size();
            for(size_t i=0;i<n;++i){
                auto pkt=std::move(q.front());q.pop_front();
                if(pkt.up){relay.receive(pkt.addr,pkt.bytes.data(),pkt.bytes.size(),now);continue;}
                for(auto& p:peers)if(!p->gone&&p->addr==pkt.addr)p->client->receive(pkt.bytes.data(),pkt.bytes.size(),now);
            }
            relay.tick(now);
        }
        void run(mb::Kind k,bool scaleSetting,uint64_t ms){for(uint64_t t=0;t<ms;t+=50)step(k,scaleSetting,50);}
    };

    Net net;
    storyboss::Settings s;s.cliff=(kind==mb::Kind::Cliff);s.higgs=(kind==mb::Kind::Higgs);s.scale=true;
    auto& own=net.add(kind,1,{2,0,0},startHp,s);
    auto& vis=net.add(kind,2,{12,0,0},startHp,s);
    net.run(kind,true,2500);
    CHECK(own.boss->role()==storyboss::Role::Owner&&vis.boss->joined());
    CHECK(own.boss->activePlayers(net.now)==2);

    // 1) Visitor strikes his frozen copy: copy drops local damage (life untouched), captures unscaled hit, relays to owner.
    vis.native->enqueueFromAttack(atk);
    vis.native->drainUpdate();
    CHECK(vis.native->life==startHp);
    auto caps=mb::hook::take();
    CHECK(caps.size()==1&&caps[0].kind==kind&&caps[0].attack==atk&&caps[0].amount==mb::HitAmountMax&&caps[0].hitKind==0);
    storyboss::Hit h;h.attack=caps[0].attack;h.amount=caps[0].amount;
    vis.boss->noteHit(h,net.now);
    net.run(kind,true,1200);
    // Owner's OnMsgDamage ignored DamageInfo.amount (queued rawDmg), and the applier detour scaled it by 1/1.5!
    const float d2=rawDmg*mb::damageScale(2);
    CHECK(near(own.native->life,startHp-d2,0.1f));
    if(kind==mb::Kind::Cliff)CHECK(near(own.native->stamina,500.f-80.f,0.01f));   // stamina untouched by life scaling
    CHECK(mb::hook::scaled()==1&&mb::hook::dropped()==1);
    // The applier read: the pinned attack, the native raw life damage, the detour's scaled output and the armed owner target.
    {const auto r=mb::hook::lastApplier();
     CHECK(r.valid&&r.kind==kind&&r.attack==atk&&near(r.raw,rawDmg,0.01f)&&near(r.out,d2,0.1f)&&near(r.factor,mb::damageScale(2),1e-4f)
           &&r.targetMatch&&r.scaled&&r.calls>=1);}

    // 2) Owner strikes his own boss directly with 2 players active: symmetric scaling (also rawDmg / 1.5).
    own.native->enqueueFromAttack(atk);
    own.native->drainUpdate();
    CHECK(near(own.native->life,startHp-2.f*d2,0.1f)&&mb::hook::scaled()==2);
    {const auto r=mb::hook::lastApplier();
     CHECK(r.valid&&r.kind==kind&&r.attack==atk&&near(r.raw,rawDmg,0.01f)&&near(r.out,d2,0.1f)&&r.targetMatch&&r.scaled&&r.calls>=2);}

    // 3) Third player joins: 3 players -> damageScale(3) == 0.5.
    auto& vis2=net.add(kind,3,{15,0,0},startHp,s);
    net.run(kind,true,2500);
    CHECK(vis2.boss->joined()&&own.boss->activePlayers(net.now)==3);
    const float before3=own.native->life;
    own.native->enqueueFromAttack(atk);
    own.native->drainUpdate();
    const float d3=rawDmg*mb::damageScale(3);
    CHECK(near(own.native->life,before3-d3,0.1f)&&std::fabs(d3-rawDmg*0.5f)<0.01f);

    // 4) Both visitors leave / go stale: returns to solo (1 player) -> full unscaled rawDmg!
    vis.gone=true;vis2.gone=true;
    net.run(kind,true,storyboss::VisitorFreshMs+600);
    CHECK(own.boss->activePlayers(net.now)==1&&own.boss->activeDamageScale(net.now)==1.f);
    const float beforeSolo=own.native->life;
    own.native->enqueueFromAttack(atk);
    own.native->drainUpdate();
    CHECK(near(own.native->life,beforeSolo-rawDmg,0.1f));
    // Solo: the applier still reads the known attack and raw damage, with no armed target and no write.
    {const auto r=mb::hook::lastApplier();
     CHECK(r.valid&&r.kind==kind&&r.attack==atk&&near(r.raw,rawDmg,0.01f)&&near(r.out,rawDmg,0.01f)&&!r.targetMatch&&!r.scaled);}

    // 5) With group_boss_scale disabled in StoryBoss settings, activeDamageScale stays 1.0 even with 2 players
    //    and the native applier passes full rawDmg untouched.
    mb::hook::resetState();
    Net offNet;
    storyboss::Settings sOff=s;sOff.scale=false;
    auto& ownOff=offNet.add(kind,10,{2,0,0},startHp,sOff);
    auto& visOff=offNet.add(kind,11,{12,0,0},startHp,sOff);
    offNet.run(kind,true,2500);   // glue scaleEnabled=true, relying on StoryBoss::activeDamageScale(now)==1.0
    CHECK(ownOff.boss->role()==storyboss::Role::Owner&&visOff.boss->joined()&&ownOff.boss->activePlayers(offNet.now)==2);
    CHECK(ownOff.boss->activeDamageScale(offNet.now)==1.f);
    ownOff.native->enqueueFromAttack(atk);
    ownOff.native->drainUpdate();
    CHECK(near(ownOff.native->life,startHp-rawDmg,0.1f)&&mb::hook::scaled()==0);
    // Disabled: raw only, exactly as solo (the applier read shows no armed target and no write).
    {const auto r=mb::hook::lastApplier();
     CHECK(r.valid&&r.kind==kind&&r.attack==atk&&near(r.raw,rawDmg,0.01f)&&near(r.out,rawDmg,0.01f)&&!r.targetMatch&&!r.scaled);}
}

void higgsSpecialAndPhase2Floor(){
    mb::hook::resetState();
    FakeNativeBoss higgs(mb::Kind::Higgs,0xB1000,0xE1000,2000.f);
    higgs.phase=2;
    mb::hook::scale(mb::Kind::Higgs,mb::hook::scaleTargetOf(mb::Kind::Higgs,higgs.actor,higgs.entity),mb::damageScale(3));

    // Normal hit in phase 2: scaled by 0.5 (1190 -> 595).
    higgs.enqueueFromAttack(0x104,0);
    higgs.drainUpdate();
    CHECK(near(higgs.life,2000.f-595.f,0.1f)&&higgs.downLatch==0&&mb::hook::scaled()==1);
    {const auto r=mb::hook::lastApplier();
     CHECK(r.valid&&r.kind==mb::Kind::Higgs&&r.attack==0x104&&near(r.raw,1190.f,0.01f)&&near(r.out,595.f,0.01f)&&near(r.factor,0.5f,1e-4f)
           &&r.targetMatch&&r.scaled);}

    // Another normal hit exceeding remaining life in phase 2: scaled, still floors at 1.0 and sets down latch.
    higgs.life=200.f;
    higgs.enqueueFromAttack(0x104,0);
    higgs.drainUpdate();
    CHECK(higgs.life==1.f&&higgs.downLatch==1&&mb::hook::scaled()==2);

    // Phase-2 special finish (kind == 6, HiggsKindSpecial): MUST NOT be scaled (Action::Pass), finishes to 0!
    std::array<uint8_t,BossApplier::EntryBytes> special{};
    const float dmg=500.f;const uint16_t atk=0x104;const uint32_t kind6=BossApplier::HiggsKindSpecial;
    std::memcpy(special.data()+BossApplier::HiggsDamage,&dmg,4);
    std::memcpy(special.data()+BossApplier::HiggsAttack,&atk,2);
    std::memcpy(special.data()+BossApplier::HiggsKind,&kind6,4);
    const auto act=mb::hook::dispatchHiggs(higgs.entity,false,special.data());
    float afterDmg=0;std::memcpy(&afterDmg,special.data()+BossApplier::HiggsDamage,4);
    CHECK(act==mb::hook::Action::Pass&&afterDmg==500.f&&mb::hook::scaled()==2);
    // The phase-2 special entry is read but left untouched (no scale), even on the armed target.
    {const auto r=mb::hook::lastApplier();
     CHECK(r.valid&&r.kind==mb::Kind::Higgs&&r.attack==0x104&&near(r.raw,500.f,0.01f)&&near(r.out,500.f,0.01f)&&r.targetMatch&&!r.scaled);}

    higgs.enqueueFromAttack(0x104,BossApplier::HiggsKindSpecial);
    higgs.drainUpdate();
    CHECK(higgs.life==0.f&&mb::hook::scaled()==2);
    {const auto r=mb::hook::lastApplier();
     CHECK(r.valid&&r.kind==mb::Kind::Higgs&&r.attack==0x104&&near(r.raw,1190.f,0.01f)&&near(r.out,1190.f,0.01f)&&r.targetMatch&&!r.scaled);}
}

// Higgs's multi-phase finish (kind 6 MsgDSHiggsTarryDamage entry, his phase-2 applier branch): the visitor's frozen copy
// catches the finish kind (not a normal 0x104 hit), the owner's relayed finish marks the entry so the native applier sets
// the phase-2 life to 0 instead of flooring at 1, and the copy's own defeat is driven the same way.
void higgsFinishRelay(){
    using namespace mod::game;
    mb::hook::resetState();
    FakeNativeBoss copy(mb::Kind::Higgs,0xB2000,0xE2000,6000.f);
    copy.phase=2;copy.life=1;copy.downLatch=1;copy.watched=true;
    copy.enqueueFromAttack(0x104,BossApplier::HiggsKindSpecial);
    copy.drainUpdate();
    CHECK(copy.life==1&&mb::hook::dropped()==1);
    auto caps=mb::hook::take();
    CHECK(caps.size()==1&&caps[0].kind==mb::Kind::Higgs&&caps[0].attack==0x104&&caps[0].hitKind==BossApplier::HiggsKindSpecial);
    {const auto r=mb::hook::lastApplier();CHECK(!r.valid||r.calls==0);}   // a watched drop is captured, not an applier read
    // The game's own Tarry entry (its handler 0x2fd8310) carries kind 6 and attack 0: captured as the finish too (the relay
    // then sends the profile's pinned attack, which the owner's hit path needs).
    copy.enqueueFromAttack(0,BossApplier::HiggsKindSpecial);
    copy.drainUpdate();
    auto zero=mb::hook::take();
    CHECK(zero.size()==1&&zero[0].attack==0&&zero[0].hitKind==BossApplier::HiggsKindSpecial&&copy.life==1);
    // the owner's game: the relayed finish through the hit path (a normal entry, marked by the detour) ends phase 2
    FakeNativeBoss owner(mb::Kind::Higgs,0xB3000,0xE3000,6000.f);
    owner.phase=2;owner.life=1;owner.downLatch=1;
    CHECK(owner.deliverViaDamageApply(caps[0].attack,caps[0].amount,true));
    owner.drainUpdate();
    CHECK(owner.life==0.f);
    {const auto r=mb::hook::lastApplier();
     CHECK(r.valid&&r.kind==mb::Kind::Higgs&&r.finish&&r.attack==0x104&&near(r.raw,1190.f,0.01f)&&near(r.out,1190.f,0.01f)&&!r.scaled);}
    // a normal hit at the phase-2 floor still floors at 1 and sets the down latch (the finish is what ends him)
    FakeNativeBoss normal(mb::Kind::Higgs,0xB4000,0xE4000,6000.f);
    normal.phase=2;normal.life=1;
    normal.enqueueFromAttack(0x104,0);normal.drainUpdate();
    CHECK(normal.life==1.f&&normal.downLatch==1&&!mb::hook::lastApplier().finish);
    // the visitor's copy defeat: the marker then the hit through the copy's own applier
    FakeNativeBoss beat(mb::Kind::Higgs,0xB5000,0xE5000,6000.f);
    beat.phase=2;beat.life=1;
    CHECK(beat.deliverViaDamageApply(0x104,500.f,true));
    beat.drainUpdate();
    CHECK(beat.life==0.f&&mb::hook::lastApplier().finish);
    // Neither another attack nor a real weapon with the same attack inherits a pending finish.
    FakeNativeBoss other(mb::Kind::Higgs,0xB6000,0xE6000,6000.f);
    other.phase=2;other.life=500;
    mb::hook::expect(123,other.kind,other.entity,true,false);
    other.enqueueFromAttack(0x106,0);other.drainUpdate();
    CHECK(other.life<500&&other.life>1&&!mb::hook::lastApplier().finish);
    other.enqueueFromAttack(0x104,0);other.drainUpdate();
    CHECK(!mb::hook::lastApplier().finish);
    // a finish pending on one entity is not applied to another's entry
    FakeNativeBoss a(mb::Kind::Higgs,0xB7000,0xE7000,6000.f),b(mb::Kind::Higgs,0xB8000,0xE8000,6000.f);
    a.phase=2;a.life=1;b.phase=2;b.life=500;
    mb::hook::expect(0,a.kind,a.entity,true,false);
    b.enqueueFromAttack(0x104,0);b.drainUpdate();
    CHECK(b.life==1.f&&b.downLatch==1&&!mb::hook::lastApplier().finish);   // b's normal hit took him to the floor, not to 0
    a.enqueueFromAttack(0x104,0);a.drainUpdate();
    CHECK(a.life==0.f&&mb::hook::lastApplier().finish);                    // a's entry still carries his finish
}

void isolationOwnershipAndBounds(){
    mb::hook::resetState();
    // 1) Unrelated Cliff actor and unrelated Higgs entity must never be scaled.
    FakeNativeBoss ownerCliff(mb::Kind::Cliff,0xC1000,0xD1000,3000.f);
    FakeNativeBoss otherCliff(mb::Kind::Cliff,0xC2000,0xD2000,3000.f);
    mb::hook::scale(mb::Kind::Cliff,mb::hook::scaleTargetOf(mb::Kind::Cliff,ownerCliff.actor,ownerCliff.entity),0.5f);
    otherCliff.enqueueFromAttack(0x47);
    otherCliff.drainUpdate();
    CHECK(near(otherCliff.life,3000.f-505.f,0.01f)&&mb::hook::scaled()==0);
    {const auto r=mb::hook::lastApplier();
     CHECK(r.valid&&r.kind==mb::Kind::Cliff&&r.attack==0x47&&near(r.raw,505.f,0.01f)&&near(r.out,505.f,0.01f)&&!r.targetMatch&&!r.scaled);}
    ownerCliff.enqueueFromAttack(0x47);
    ownerCliff.drainUpdate();
    CHECK(near(ownerCliff.life,3000.f-252.5f,0.01f)&&mb::hook::scaled()==1);
    {const auto r=mb::hook::lastApplier();
     CHECK(r.valid&&r.kind==mb::Kind::Cliff&&r.attack==0x47&&near(r.raw,505.f,0.01f)&&near(r.out,252.5f,0.01f)&&r.targetMatch&&r.scaled);}

    FakeNativeBoss ownerHiggs(mb::Kind::Higgs,0xC3000,0xD3000,6000.f);
    FakeNativeBoss otherHiggs(mb::Kind::Higgs,0xC4000,0xD4000,6000.f);
    mb::hook::scale(mb::Kind::Higgs,mb::hook::scaleTargetOf(mb::Kind::Higgs,ownerHiggs.actor,ownerHiggs.entity),0.5f);
    otherHiggs.enqueueFromAttack(0x104);
    otherHiggs.drainUpdate();
    CHECK(near(otherHiggs.life,6000.f-1190.f,0.01f)&&mb::hook::scaled()==1);
    {const auto r=mb::hook::lastApplier();
     CHECK(r.valid&&r.kind==mb::Kind::Higgs&&r.attack==0x104&&near(r.raw,1190.f,0.01f)&&near(r.out,1190.f,0.01f)&&!r.targetMatch&&!r.scaled);}
    ownerHiggs.enqueueFromAttack(0x104);
    ownerHiggs.drainUpdate();
    {const auto r=mb::hook::lastApplier();
     CHECK(r.valid&&r.kind==mb::Kind::Higgs&&r.attack==0x104&&near(r.raw,1190.f,0.01f)&&near(r.out,595.f,0.01f)&&r.targetMatch&&r.scaled);}

    // 2) Watched visitor copy MUST drop and capture unscaled even if scale were also set on the same target.
    ownerCliff.watched=true;
    const uint64_t callsBefore=mb::hook::lastApplier().calls;
    const float beforeWatch=ownerCliff.life;
    ownerCliff.enqueueFromAttack(0x47);
    ownerCliff.drainUpdate();
    CHECK(ownerCliff.life==beforeWatch&&mb::hook::dropped()==1&&mb::hook::scaled()==2);
    CHECK(mb::hook::lastApplier().calls==callsBefore);   // a watched drop is captured, never a read
    auto caps=mb::hook::take();
    CHECK(caps.size()==1&&caps[0].amount==mb::HitAmountMax);

    ownerHiggs.watched=true;
    const uint64_t higgsCallsBefore=mb::hook::lastApplier().calls;
    const float beforeHiggsWatch=ownerHiggs.life;
    ownerHiggs.enqueueFromAttack(0x104);
    ownerHiggs.drainUpdate();
    CHECK(ownerHiggs.life==beforeHiggsWatch&&mb::hook::dropped()==2&&mb::hook::scaled()==2);
    CHECK(mb::hook::lastApplier().calls==higgsCallsBefore);
    caps=mb::hook::take();
    CHECK(caps.size()==1&&caps[0].amount==mb::HitAmountMax);

    // 3) ScalePlan refuses when scale disabled, hook not installed (unknown build), visitor, solo, or non-human boss.
    auto cliffL=humanLocal(mb::Kind::Cliff,ownerCliff,{2,0,0});
    CHECK(mb::scalePlanFor(true,true,storyboss::Role::Owner,cliffL,2,mb::damageScale(2)).active);
    CHECK(!mb::scalePlanFor(false,true,storyboss::Role::Owner,cliffL,2,mb::damageScale(2)).active);
    CHECK(!mb::scalePlanFor(true,false,storyboss::Role::Owner,cliffL,2,mb::damageScale(2)).active);
    CHECK(!mb::scalePlanFor(true,true,storyboss::Role::Visitor,cliffL,2,mb::damageScale(2)).active);
    CHECK(!mb::scalePlanFor(true,true,storyboss::Role::None,cliffL,2,mb::damageScale(2)).active);
    CHECK(!mb::scalePlanFor(true,true,storyboss::Role::Owner,cliffL,1,1.f).active);
    auto whaleL=cliffL;whaleL.kind=bc::StoryBossWhale;
    CHECK(!mb::scalePlanFor(true,true,storyboss::Role::Owner,whaleL,3,0.5f).active);

    // 4) Bounds sanitization: amplifying (>1), zero, negative, NaN scales are rejected as no-op; sub-floor clamps to ScaleMin.
    mb::hook::resetState();
    FakeNativeBoss b(mb::Kind::Cliff,0xC5000,0xD5000,5000.f);
    for(float bad:{2.f,0.f,-0.5f,NAN}){
        mb::hook::scale(mb::Kind::Cliff,b.actor,bad);
        const float before=b.life;
        b.enqueueFromAttack(0x47);b.drainUpdate();
        CHECK(near(b.life,before-505.f,0.01f)&&mb::hook::scaled()==0);
        {const auto r=mb::hook::lastApplier();
         CHECK(r.valid&&r.attack==0x47&&near(r.raw,505.f,0.01f)&&near(r.out,505.f,0.01f)&&!r.targetMatch&&!r.scaled);}
    }
    mb::hook::scale(mb::Kind::Cliff,b.actor,0.01f);   // below ScaleMin (0.1) -> clamped to 0.1
    const float beforeMin=b.life;
    b.enqueueFromAttack(0x47);b.drainUpdate();
    CHECK(near(b.life,beforeMin-505.f*mb::ScaleMin,0.05f)&&mb::hook::scaled()==1);
    {const auto r=mb::hook::lastApplier();
     CHECK(r.valid&&r.attack==0x47&&near(r.raw,505.f,0.01f)&&near(r.out,505.f*mb::ScaleMin,0.05f)&&r.targetMatch&&r.scaled);}
}

// The Xbox build: both appliers' pins hold the build's own prologues (the same 13 and 15 whole-instruction bytes the detours steal) and
// refuse the pinned ones there.
void xboxBuild(){
    const auto& t=mb::hook::pinTable();
    CHECK(t.size()==2&&mod::xboxpins::withXbox(t)==2);
    CHECK(t[0].builds[0].bytes.size()==13&&t[1].builds[0].bytes.size()==15);
    const std::string why=mod::xboxpins::problems(t);
    if(!why.empty())std::fprintf(stderr,"%s\n",why.c_str());
    CHECK(why.empty());
}
void unknownBuildPinRefusal(){
    constexpr uint64_t Base=0x140000000ull;
    static const uint8_t CliffBytes[]={0x48,0x89,0x5c,0x24,0x20,0x56,0x48,0x81,0xec,0x80,0x00,0x00,0x00};
    static const uint8_t HiggsBytes[]={0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20};
    std::map<uint64_t,uint8_t> mem;
    for(size_t i=0;i<sizeof CliffBytes;++i)mem[Base+BossApplier::Cliff+i]=CliffBytes[i];
    for(size_t i=0;i<sizeof HiggsBytes;++i)mem[Base+BossApplier::Higgs+i]=HiggsBytes[i];
    auto makeSampler=[&](bool exec){
        discovery::Sampler s([&mem](uint64_t a,void* out,size_t n){
            for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;reinterpret_cast<uint8_t*>(out)[i]=it->second;}
            return true;
        },Base);
        s.sections.push_back({Base+0x1000,0x4000000,exec});
        return s;
    };
    std::string why;
    auto okS=makeSampler(true);
    CHECK(mb::hook::verifyPins(okS,why)&&why.empty());
    // Non-executable section refused.
    auto noExec=makeSampler(false);
    CHECK(!mb::hook::verifyPins(noExec,why)&&!why.empty());
    // Any altered byte in Cliff or Higgs prologue refused (unknown build).
    mem[Base+BossApplier::Cliff+5]^=0x01;
    CHECK(!mb::hook::verifyPins(okS,why)&&!why.empty());
    mem[Base+BossApplier::Cliff+5]^=0x01;
    mem[Base+BossApplier::Higgs+10]^=0x01;
    CHECK(!mb::hook::verifyPins(okS,why)&&!why.empty());
}
}

void catcherIdentity(){
    using namespace mod::game;
    testsup::Memory mem;
    constexpr uint64_t base=0x140000000,component=0x10000,entity=0x20000,vt=base+0x30000;
    constexpr uint32_t actor=17;
    mod::discovery::Sampler s([&](uint64_t at,void* out,size_t n){return mem.read(at,out,n);},base);
    mem.put(component,base+DSCatcherBaseComponent::Vtable);mem.put(component+EntityComponent::Owner,entity);
    mem.put(entity,vt);mem.put(entity+Entity::ActorId,actor);
    auto live=[&]{return mb::catcherStillLive(s,entity,component+DSCatcherBaseComponent::Life,vt,actor);};
    CHECK(live());
    mem.put(component,uint64_t(0));CHECK(!live());mem.put(component,base+DSCatcherBaseComponent::Vtable);
    mem.put(component+EntityComponent::Owner,entity+8);CHECK(!live());mem.put(component+EntityComponent::Owner,entity);
    mem.put(entity,vt+8);CHECK(!live());mem.put(entity,vt);
    mem.put(entity+Entity::ActorId,actor+1);CHECK(!live());mem.put(entity+Entity::ActorId,actor);
    mem.deny(entity,8);CHECK(!live());
}
void titanDelivery(){
    constexpr uint64_t base=0x140000000,porter=0x90000,entity=0x50000,comp=0x60000,state=0x70000;
    constexpr uint64_t model=0x80000,table=model+0x1000,body=model+0x2000,vt=model+0x3000;
    FakeNativeBoss world(mb::Kind::Cliff,0,entity,500);
    world.put(porter,base+DSPlayerEntity::Vtable);world.put(porter+Entity::ActorId,0u);world.put(base+PorterActor::IdSlot,0u);
    world.put(comp,base+DSCatcherTitanDamageComponent::Vtable);world.put(comp+EntityComponent::Owner,entity);
    world.put(comp+storyboss::titan::State,state);world.put(state+storyboss::titan::Life,500.f);world.put(state+storyboss::titan::Full,2000.f);
    world.put(entity+Entity::Model,model);world.put(model+0x58,2);world.put(model+0x60,table);
    world.put(table+0x1ec,0x100u);world.put(table+0x1d0,body);world.put(body,vt);world.put(vt+0xa8,base+123);
    world.put(entity+Entity::Position,75.0);
    storyboss::Part p;p.titanEntity=entity;p.address=state+storyboss::titan::Life;p.titanDamage=comp;
    da::Ops ops;
    ops.read=[&](uint64_t a,void* out,size_t n){for(size_t i=0;i<n;++i)static_cast<uint8_t*>(out)[i]=world.get<uint8_t>(a+i);return true;};
    ops.write=[&](uint64_t a,const void* in,size_t n){for(size_t i=0;i<n;++i)world.put(a+i,static_cast<const uint8_t*>(in)[i]);return true;};
    discovery::Sampler s(ops.read,base);
    unsigned hits=0,contexts=0;
    ops.ctxCreate=[&](uint64_t owner,uint16_t attack){++contexts;CHECK(owner==porter&&attack==da::FinishAttack);return world.ctx;};
    ops.ctxParams=[&](uint64_t){return world.params;};
    ops.attackEntry=[&](uint16_t){return world.resource;};
    ops.damageInfoInit=[](void*,uint64_t,float amount,const float*,float,uint32_t part){CHECK(near(amount,300)&&part==1);};
    ops.onHitAddress=world.onHit;
    ops.onHit=[&](uint64_t receiver,void* di){
        ++hits;double x=0;std::memcpy(&x,static_cast<uint8_t*>(di)+DamageApply::DiPoint,8);
        CHECK(receiver==entity+DamageApply::ReceiverOfEntity&&x==75);
    };
    ops.release=[](void*){};
    auto strike=[&](float amount,bool percent){return mb::deliverTitan(s,ops,world.serial,p,porter,amount,percent,[](const std::string&){});};
    CHECK(strike(15,true)&&strike(300,false)&&!strike(90,true));
    world.put(table+0x1d0,uint64_t(0));CHECK(!strike(15,true)&&hits==2&&contexts==2);
}
void lostHits(mb::Kind k,bool copy){
    using Stream=mb::HumanHits;
    mb::hook::resetState();
    const bool cliff=k==mb::Kind::Cliff;
    FakeNativeBoss f(k,0x40000,0x50000,10000);
    f.watched=copy;
    auto ops=f.ops();
    Stream stream;
    storyboss::Part part;part.humanKind=cliff?bc::StoryBossCliff:bc::StoryBossHiggs;
    part.humanActor=f.actor;part.humanEntity=f.entity;
    da::Request r;r.amount=500;r.attack=mb::profile(k).testAttack;
    auto use=copy?Stream::Use::Copy:Stream::Use::Owner;
    std::string rows;
    auto log=[&](const std::string& line){rows+=line;};
    auto send=[&](uint64_t now){CHECK(stream.send(ops,0,f.serial,{part,r,use},now,log));};
    auto tick=[&](uint64_t now){stream.tick(ops,0,f.serial,&part,use,now,log,0x140000000);};
    auto failed=ops;failed.write=[](uint64_t,const void*,size_t){return false;};
    uint32_t badSerial=0;
    CHECK(!stream.send(failed,0,badSerial,{part,r,use},0,log)&&f.queue.empty()&&!stream.pending());
    // Three same-attack visitors. Only the middle hit arrives on time. One original arrives after the retry.
    send(0);send(0);send(0);
    auto late=f.queue.front();
    f.queue={f.queue[1]};f.drainUpdate();
    tick(499);CHECK(f.serial==3);
    tick(500);CHECK(f.serial==5&&f.queue.size()==2);
    f.queue.insert(f.queue.begin(),late);f.drainUpdate();tick(1000);
    CHECK(f.serial==5&&f.queue.empty());
    CHECK(mb::hook::take().size()==(copy?3u:0u));
    CHECK(near(f.life,10000-(copy?0:3*FakeNativeBoss::nativeDamageFor(k,r.attack))));
    CHECK(rows.find("missed applier")!=std::string::npos&&rows.find("reached applier")!=std::string::npos);
    // Both attempts lost. Stop after one retry, even with a persistent immunity bit.
    f.put(f.entity+Entity::Flags,0x100u);
    send(1100);f.queue.clear();tick(1600);f.queue.clear();tick(2100);tick(2600);
    CHECK(f.serial==7&&rows.find("immune at send")!=std::string::npos);
    f.put(f.entity+Entity::Flags,1u<<29);
    send(3000);f.queue.clear();++part.humanPhase;tick(3500);CHECK(f.serial==8);
    if(!cliff){
        f.put(f.entity+0x90,1u);f.put(f.entity+0x98,uint64_t(0x90000));
        f.put(0x90000,uint64_t(0xa0000));f.put(0xa0000,uint64_t(0x143e291f0));
        send(4000);f.queue.clear();f.put(0xa01a0,da::SerialPrefix|f.serial);tick(4500);
        CHECK(rows.find("consumed hit without applier")!=std::string::npos);
        stream.clear();f.drainUpdate();CHECK(f.actions.back()==mb::hook::Action::Drop&&mb::hook::take().empty());
    }else{
        f.put(f.resource+0x90,1u<<22);
        send(4000);f.queue.clear();tick(4500);CHECK(f.serial==9&&rows.find("merged")!=std::string::npos);
    }
    // A hand-off in the gap between submission and the update cannot reverse capture and local application.
    send(5000);f.watched=!copy;f.drainUpdate();stream.clear();
    CHECK(f.actions.back()==mb::hook::Action::Drop&&mb::hook::take().empty());
    if(cliff&&!copy){
        f.put(f.resource+0x90,0u);send(6000);f.queue.clear();
        stream.tick(ops,0,f.serial,&part,use,6500,log,{},1.f);
        CHECK(f.queue.empty()&&rows.find("lethal guard")!=std::string::npos);
    }
}
int main(){
    for(auto k:{mb::Kind::Cliff,mb::Kind::Higgs})for(bool copy:{true,false})lostHits(k,copy);
    titanDelivery();catcherIdentity();
    endToEndHumanScaling(mb::Kind::Cliff);
    endToEndHumanScaling(mb::Kind::Higgs);
    higgsSpecialAndPhase2Floor();
    higgsFinishRelay();
    isolationOwnershipAndBounds();
    xboxBuild();
    unknownBuildPinRefusal();
    if(failures){std::fprintf(stderr,"bossmirror hook: %u failure(s)\n",failures);return 1;}
    std::puts("bossmirror hook: Cliff and Higgs native applier scaling, ownership, phase-2 special, bounds and pins hold");
    return 0;
}
