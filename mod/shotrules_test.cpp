// Shots in group play, the pure rules (shotrules.h): the payload and its strict decoder, which attacks and categories may be replayed, the
// bounded replay set and the exact identity checks that tell a replay's bullet from the game's own, the per-source dedupe, rate cap, pull
// grouping and fair queue, the ordered admission verdict and the body anchor. Each protection has a mutant (the Makefile's SHOTRULES list).
#include "shotrules.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "../common/test_support.h"
#include "../core/broadcast.h"
using namespace mod::shotrules;
namespace {
Shot rifle(uint32_t id=1){
    Shot s;s.id=id;s.attack=0x2A;s.weapon=7;s.magazine=3;s.origin[0]=-1153.4;s.origin[1]=338.0;s.origin[2]=612.25;
    s.dir[0]=0.6f;s.dir[1]=0.8f;s.dir[2]=0;s.speed=900.5f;s.rec04=1;s.rec05=2;s.rec06=3;s.rec58=4;s.rec5A=71;s.recD0=0x21;s.recD1=1;s.flags=Muzzle|Anchored;
    s.ageMs=12;s.rec84=0xCAFE;s.rec94=2.5f;s.anchor[0]=0.4f;s.anchor[1]=-0.2f;s.anchor[2]=1.3f;s.yaw=1.0f;return s;}
void wire(){
    static_assert(MaxPayload<=ds::broadcast::ShotMax,"a full payload fits one SHOT datagram");
    static_assert(ShotBytes==62&&HeaderBytes==8,"the layout");
    const Shot a=rifle();auto b=encode(&a,1);
    CHECK(b.size()==HeaderBytes+ShotBytes&&b[0]=='S'&&b[1]=='H'&&b[2]==Version&&b[3]==1);
    std::vector<Shot> got;CHECK(decode(b.data(),b.size(),got)&&got.size()==1);
    const Shot& g=got[0];
    CHECK(g.id==1&&g.attack==0x2A&&g.weapon==7&&g.magazine==3&&std::fabs(g.origin[0]+1153.4)<0.001&&std::fabs(g.origin[2]-612.25)<0.001);
    CHECK(std::fabs(g.dir[0]-0.6f)<0.001f&&std::fabs(g.dir[1]-0.8f)<0.001f&&std::fabs(g.speed-900.5f)<0.06f);
    CHECK(g.rec04==1&&g.rec05==2&&g.rec06==3&&g.rec58==4&&g.rec5A==71&&g.recD0==0x21&&g.recD1==1&&g.flags==(Muzzle|Anchored)&&g.ageMs==12&&g.rec84==0xCAFE&&g.rec94==2.5f);
    CHECK(std::fabs(g.anchor[0]-0.4f)<0.001f&&std::fabs(g.anchor[1]+0.2f)<0.001f&&std::fabs(g.anchor[2]-1.3f)<0.001f&&std::fabs(g.yaw-1.0f)<0.001f);
    CHECK(g.target==0);{Shot t=rifle();t.target=0x1122334455667788ULL;auto c=encode(&t,1);CHECK(decode(c.data(),c.size(),got)&&got[0].target==t.target);}   // whom it was turned onto
    Shot many[MaxShots];for(unsigned i=0;i<MaxShots;++i)many[i]=rifle(100+i);
    auto big=encode(many,MaxShots);CHECK(big.size()==MaxPayload&&decode(big.data(),big.size(),got)&&got.size()==MaxShots&&got[13].id==113);
    CHECK(encode(many,MaxShots+1).empty()&&encode(many,0).empty()&&encode(nullptr,1).empty());
    // a shot the decoder would refuse does not encode
    Shot bad=rifle();bad.speed=0;CHECK(encode(&bad,1).empty());
    bad=rifle();bad.dir[0]=bad.dir[1]=bad.dir[2]=0;CHECK(encode(&bad,1).empty());
    bad=rifle();bad.origin[0]=NAN;CHECK(encode(&bad,1).empty());
    bad=rifle();bad.origin[1]=3e6;CHECK(encode(&bad,1).empty());
    bad=rifle();bad.attack=0;CHECK(encode(&bad,1).empty());
    bad=rifle();bad.recD1=2;CHECK(encode(&bad,1).empty());
    // strict decoder: the whole payload is refused, nothing taken
    auto v=b;v[2]=1;CHECK(!decode(v.data(),v.size(),got));                                           // version
    v=b;v[4]=1;CHECK(!decode(v.data(),v.size(),got));                                              // reserved
    v=b;v[0]='X';CHECK(!decode(v.data(),v.size(),got));
    v=b;v[3]=0;CHECK(!decode(v.data(),v.size(),got));v=b;v[3]=15;CHECK(!decode(v.data(),v.size(),got));
    v=b;v.pop_back();CHECK(!decode(v.data(),v.size(),got));v=b;v.push_back(0);CHECK(!decode(v.data(),v.size(),got));
    v=b;v.resize(HeaderBytes-1);CHECK(!decode(v.data(),v.size(),got));
    v=b;v[HeaderBytes+26]=0;v[HeaderBytes+27]=0;CHECK(!decode(v.data(),v.size(),got));              // speed 0
    v=b;v[HeaderBytes+20]=v[HeaderBytes+21]=v[HeaderBytes+22]=v[HeaderBytes+23]=v[HeaderBytes+24]=v[HeaderBytes+25]=0;CHECK(!decode(v.data(),v.size(),got));   // no direction
    v=b;v[HeaderBytes+4]=0x5F;v[HeaderBytes+5]=0;CHECK(!decode(v.data(),v.size(),got));              // the projectile-entity attack
    v=b;v[HeaderBytes+4]=0x95;v[HeaderBytes+5]=1;CHECK(!decode(v.data(),v.size(),got));              // above 0x194
    v=b;v[HeaderBytes+34]=2;CHECK(!decode(v.data(),v.size(),got));                                   // recD1 bit 1: the context path
    v=b;v[HeaderBytes+45]=0xFF;v[HeaderBytes+44]=0xFF;v[HeaderBytes+43]=0xC0;v[HeaderBytes+42]=0x7F;CHECK(!decode(v.data(),v.size(),got));   // rec94 NaN
    // the decoder never reads past a short buffer
    for(size_t n=0;n<b.size();++n)CHECK(!decode(b.data(),n,got));
}
void attacks(){
    CHECK(!attackReplayable(0)&&attackReplayable(1)&&attackReplayable(0x18C)&&!attackReplayable(0x18D)&&!attackReplayable(0x18E)&&attackReplayable(0x18E,true)&&attackReplayable(0x194,true)&&!attackReplayable(0x195,true));
    CHECK(!attackReplayable(0x5F)&&!attackReplayable(0x60)&&!attackReplayable(0x5F,true)&&attackReplayable(0x5E)&&attackReplayable(0x61));
    uint8_t listed[64]={};
    CHECK(attackAllowed(0x2A,nullptr)&&!attackAllowed(0x191,nullptr)&&!attackAllowed(0,nullptr)&&!attackAllowed(0x5F,listed));
    CHECK(!attackAllowed(0x191,listed));listed[0x191>>3]|=1u<<(0x191&7);
    CHECK(attackAllowed(0x191,listed)&&!attackAllowed(0x192,listed)&&!attackAllowed(0x18D,listed)&&!attackAllowed(0x195,listed));
    CHECK(recordAttack(0x31,71,true,5,6,0)==0x31&&recordAttack(0,71,true,5,6,0)==5&&recordAttack(0,71,true,5,6,1)==6&&recordAttack(0,71,false,5,6,0)==0&&recordAttack(0,0,true,5,6,0)==0);
    CHECK(maskD1(0)==0&&maskD1(1)==1&&maskD1(2)==0&&maskD1(3)==1&&maskD1(0xFF)==1);
    CHECK(categoryOk(71,0,true)&&!categoryOk(71,0,false)&&categoryOk(0,0,false)&&!categoryOk(0,2,false)&&categoryOk(0,1,false)&&categoryOk(0,2,true));
    D0Args a;a.p8=1;a.p9=0;a.p10=1;a.p11=0;a.p12=1;const uint8_t d0=packD0(a);
    CHECK(d0==(0x01|0x20|0x80)&&unpackD0(d0).p8==1&&unpackD0(d0).p10==1&&unpackD0(d0).p12==1&&unpackD0(d0).p9==0&&unpackD0(d0).p11==0);
    CHECK((packD0(D0Args{},0xFF)&0x1A)==0x1A&&(packD0(a,0)&0x1A)==0);
    IdCheck ok;ok.listed=true;IdCheck no;IdCheck nochild;nochild.listed=true;nochild.childOk=false;
    CHECK(validId(7,ok)==7&&validId(7,no)==0&&validId(7,nochild)==0&&validId(0,ok)==0);
}
void replaySet(){
    ReplaySet* rs=new ReplaySet;
    CHECK(ttlMs(1000)==TtlMinMs&&ttlMs(10)==TtlMaxMs&&ttlMs(0)==TtlMaxMs&&ttlMs(30)==6000&&ttlMs(25)==7000);
    const uint64_t refs[2]={0x1000,0x2000};rs->add(refs,2,100,42,KindPeer,5000);
    uint64_t who=0;uint8_t kind=0;int how=-1;
    CHECK(rs->find(0x1000,200,&who,&kind,&how)&&who==42&&kind==KindPeer&&how==0&&rs->find(0x2000,200));
    CHECK(rs->find(0x1020,200,nullptr,nullptr,&how)&&how==1&&rs->find(0x0FE0,200,nullptr,nullptr,&how)&&how==2);   // the +0x20 an entity and its reference differ by
    CHECK(!rs->find(0,200)&&!rs->find(0x3000,200)&&!rs->find(0x1021,200));
    CHECK(rs->find(0x1000,5100)&&!rs->find(0x1000,5101)&&!rs->find(0x1000,-901));                // the TTL, and a clock that went back
    CHECK(rs->live(200)==1&&rs->live(6000)==0);
    rs->clear();CHECK(!rs->find(0x1000,200)&&rs->live(200)==0);
    // 200 replays never grow it, and a full set refuses rather than push out a live entry
    for(unsigned i=0;i<200;++i){const uint64_t r[1]={0x10000+0x100ull*i};CHECK(rs->hasRoom(1000));rs->add(r,1,1000+i,1,KindPeer,TtlMaxMs);}
    CHECK(rs->live(1500)==200&&sizeof(ReplaySet)<400000);
    for(unsigned i=200;i<SetSize;++i){const uint64_t r[1]={0x90000+0x100ull*i};CHECK(rs->hasRoom(1000+i));rs->add(r,1,1000+i,1,KindPeer,TtlMaxMs);}
    CHECK(!rs->hasRoom(3100)&&rs->find(0x10000,3100));                                           // the oldest entry is live: no room
    CHECK(rs->hasRoom(1000+TtlMaxMs+1));                                                          // and when it has gone, there is
    delete rs;
}
void identity(){
    CHECK(replayHit(true,0x500,0x500)&&replayHit(true,0x520,0x500)&&replayHit(true,0x500,0x520));
    CHECK(!replayHit(true,0x600,0x500)&&!replayHit(true,0,0x500)&&!replayHit(true,0x500,0)&&!replayHit(false,0x500,0x500));
    CHECK(ownerIsDummy(0x500,0x500)&&!ownerIsDummy(0x501,0x500)&&!ownerIsDummy(0,0)&&!ownerIsDummy(0x500,0));
    CHECK(bulletRule(true,true,false,false)==BulletVerdict::drop);                               // a replay on anything: dropped
    CHECK(bulletRule(true,true,true,false)==BulletVerdict::pass);                                // on our own Sam: the Sam filter decides
    CHECK(bulletRule(true,true,false,true)==BulletVerdict::pass);                                // the hidden-run control
    CHECK(bulletRule(false,true,false,false)==BulletVerdict::pass&&bulletRule(false,false,false,false)==BulletVerdict::pass);
    CHECK(bulletRule(true,false,false,false)==BulletVerdict::pass);                              // the game's own bullet whose reference was reused
}
void dedupe(){
    Dedupe d;CHECK(d.accept(10)&&!d.accept(10)&&d.accept(11)&&d.accept(9)&&!d.accept(9)&&d.accept(8));
    CHECK(d.accept(300)&&!d.accept(300)&&!d.accept(10));                                          // 10 is now 290 behind: outside the window
    CHECK(d.accept(299)&&!d.accept(299)&&d.accept(45)&&!d.accept(45));
    Dedupe e;CHECK(e.accept(0xFFFFFFF0u)&&e.accept(5)&&!e.accept(0xFFFFFFF0u)&&e.accept(0xFFFFFFF1u));   // the id wraps
    Dedupe w;w.accept(1000);CHECK(!w.accept(1000-256)&&!w.accept(1000-1000));                      // a long way back: refused, never indexed
    w.reset();CHECK(w.accept(1000));
}
void rates(){
    RateCap c(3);CHECK(c.take(0)&&c.take(10)&&c.take(20)&&!c.take(30)&&!c.take(99)&&c.take(100)&&!c.take(105)&&c.take(110));
    RateCap s(SenderCap);unsigned took=0;for(unsigned i=0;i<100;++i)took+=s.take(i*0.5);CHECK(took==SenderCap&&s.take(100)&&!s.take(100));   // 32 in the first 16 ms, then none until the window moves
    PullGroup p;CHECK(p.first(0,7)&&!p.first(10,7)&&!p.first(20,7)&&p.first(100,7)&&p.first(110,8)&&p.first(0,8));
}
void queue(){
    Pending q;Shot s=rifle();
    for(unsigned i=0;i<PerSourceMax;++i){s.id=i;CHECK(q.push(1,s,0));}
    s.id=99;CHECK(!q.push(1,s,0)&&q.overflow==1&&q.size()==PerSourceMax);                          // the oldest is dropped
    auto got=q.take(10,1);CHECK(got.size()==1&&got[0].shot.id==1);
    // fairness: a busy source does not starve the others
    Pending f;for(unsigned i=0;i<30;++i){s.id=i;f.push(1,s,0);}s.id=500;f.push(2,s,0);s.id=600;f.push(3,s,0);
    got=f.take(1,3);CHECK(got.size()==3&&got[0].source+got[1].source+got[2].source==6);            // one each
    got=f.take(2,2);CHECK(got.size()==2&&got[0].source==1&&got[1].source==1&&f.size()==27);
    Pending g;for(unsigned i=0;i<10;++i){s.id=i;g.push(1,s,0);g.push(2,s,0);g.push(3,s,0);}
    unsigned per[4]={};for(int t=0;t<9;++t)for(auto& it:g.take(t,2))++per[it.source];
    CHECK(per[1]==6&&per[2]==6&&per[3]==6);                                                           // 18 shots in 9 ticks of 2, six each
    // late ones are dropped, counted, and do not block fresh ones behind them
    Pending l;s.id=1;l.push(1,s,0);s.id=2;l.push(1,s,400);got=l.take(LateMs+100,5);CHECK(got.size()==1&&got[0].shot.id==2&&l.late==1);
    got=l.take(LateMs+101,5);CHECK(got.empty()&&l.size()==0);
    // sources are bounded, and a left source is forgotten
    Pending b;for(uint64_t i=0;i<SourcesMax;++i)CHECK(b.push(i+1,s,0));CHECK(!b.push(1000,s,0)&&b.refusedSources==1);
    b.forget(5);CHECK(b.push(1000,s,0)&&b.size()==SourcesMax);
}
void admission(){
    AdmitIn in;CHECK(admit(in)==Admit::yes);
    auto with=[&](auto f){AdmitIn x;f(x);return admit(x);};
    CHECK(with([](AdmitIn& x){x.on=false;})==Admit::off);
    CHECK(with([](AdmitIn& x){x.dummyKnown=false;})==Admit::dummyUnknown);
    CHECK(with([](AdmitIn& x){x.haveBody=false;})==Admit::noBody);
    CHECK(with([](AdmitIn& x){x.bodyToUsM=InterestM+1;})==Admit::farFromUs&&with([](AdmitIn& x){x.bodyToUsM=InterestM;})==Admit::yes&&with([](AdmitIn& x){x.bodyToUsM=NAN;})==Admit::farFromUs);
    CHECK(with([](AdmitIn& x){x.originToBodyM=OriginMaxM+0.1;})==Admit::originFar&&with([](AdmitIn& x){x.originToBodyM=NAN;})==Admit::originFar);
    CHECK(with([](AdmitIn& x){x.attackOk=false;})==Admit::attack);
    CHECK(with([](AdmitIn& x){x.speed=MinSpeed-0.1f;})==Admit::speed&&with([](AdmitIn& x){x.speed=MinSpeed;})==Admit::yes&&with([](AdmitIn& x){x.speed=NAN;})==Admit::speed);
    CHECK(with([](AdmitIn& x){x.categoryOk=false;})==Admit::category);
    CHECK(with([](AdmitIn& x){x.setRoom=false;})==Admit::setFull);
    CHECK(with([](AdmitIn& x){x.duplicate=true;})==Admit::duplicate);
    CHECK(with([](AdmitIn& x){x.ageMs=LateMs+1;})==Admit::stale&&with([](AdmitIn& x){x.ageMs=LateMs;})==Admit::yes);
    // the order: a shot that fails several is refused for the first
    CHECK(with([](AdmitIn& x){x.on=false;x.haveBody=false;})==Admit::off&&with([](AdmitIn& x){x.dummyKnown=false;x.attackOk=false;})==Admit::dummyUnknown);
    CHECK(with([](AdmitIn& x){x.haveBody=false;x.bodyToUsM=1e9;})==Admit::noBody&&with([](AdmitIn& x){x.bodyToUsM=1e9;x.originToBodyM=1e9;})==Admit::farFromUs);
    CHECK(with([](AdmitIn& x){x.originToBodyM=1e9;x.attackOk=false;})==Admit::originFar&&with([](AdmitIn& x){x.attackOk=false;x.speed=1;x.categoryOk=false;})==Admit::attack);
    for(unsigned i=0;i<=unsigned(Admit::stale);++i)CHECK(*name(Admit(i)));
}
void anchoring(){
    Shot s=rifle();s.origin[0]=100;s.origin[1]=200;s.origin[2]=50;s.anchor[0]=0.5f;s.anchor[1]=0;s.anchor[2]=1.2f;
    const double root[3]={100,200,48.8};double out[3];
    CHECK(anchored(s,root,0.0f,out)&&std::fabs(out[0]-100.5)<1e-6&&std::fabs(out[1]-200)<1e-6&&std::fabs(out[2]-50)<1e-6);       // facing +x: forward is +x
    CHECK(anchored(s,root,float(3.14159265358979/2),out)&&std::fabs(out[0]-100)<1e-5&&std::fabs(out[1]-200.5)<1e-5);                  // facing +y
    const double far[3]={110,200,48.8};CHECK(!anchored(s,far,0.0f,out)&&out[0]==100&&out[1]==200&&out[2]==50);                      // the drawn body is elsewhere: the sent origin
    s.flags=0;CHECK(!anchored(s,root,0.0f,out)&&out[0]==100);                                                                          // no anchor sent
    float rel[3];const double delta[3]={1,2,3};toYawFrame(delta,0.7f,rel);double back[3];const double zero[3]={0,0,0};fromYawFrame(rel,0.7f,zero,back);
    CHECK(std::fabs(back[0]-1)<1e-5&&std::fabs(back[1]-2)<1e-5&&std::fabs(back[2]-3)<1e-5);
    const float fwd[3]={0,1,0};CHECK(std::fabs(yawOf(fwd)-1.5707963f)<1e-5);
    double t[3];Shot d=rifle();d.origin[0]=0;d.origin[1]=0;d.origin[2]=0;targetOf(d,t);CHECK(std::fabs(t[0]-90)<1e-3&&std::fabs(t[1]-120)<1e-3&&t[2]==0);
}
}
int main(){
    wire();attacks();replaySet();identity();dedupe();rates();queue();admission();anchoring();
    if(failures){std::fprintf(stderr,"shotrules test: %u failure(s)\n",failures);return 1;}
    std::puts("shotrules: all checks passed");return 0;
}
