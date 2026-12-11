// Sound and voice from other players' bodies, the pure rules (soundrules.h): the payload and its strict decoder, the event lists, the
// ownership classes, places and offsets, the send bucket and repeat suppressor, the receive admission verdict, the fair queue, the playing
// tracker, the object pool and the voice dedupe. Each protection has a mutant (the Makefile's SOUNDRULES list).
#include "soundrules.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
#include "../common/test_support.h"
#include "../core/broadcast.h"
using namespace mod::soundrules;
namespace {
Item foot(uint32_t ev=0x3CA60F68){
    Item it;it.kind=Kind::event;it.event=ev;it.slot=2;it.cat=Steps;it.ageMs=40;it.offCm[0]=12;it.offCm[1]=-30;it.offCm[2]=5;it.nrtpc=2;
    it.rtpc[0]={0xAABBCCDD,0.5f};it.rtpc[1]={7,-12.25f};return it;}
Item line(uint8_t seed=1){Item it;it.kind=Kind::voice;it.ageMs=9;for(int i=0;i<16;++i)it.guid[i]=uint8_t(seed+i);return it;}
void wire(){
    static_assert(MaxPayload<=ds::broadcast::ActMax,"a full payload fits one SOUND datagram");
    static_assert(MaxPayload==4+16*48,"the largest payload");
    const Item a=foot();auto b=encode(&a,1);
    CHECK(b.size()==HeaderBytes+EventBytes+2*RtpcBytes&&b[0]=='S'&&b[1]=='D'&&b[2]==Version&&b[3]==1);
    std::vector<Item> got;CHECK(decode(b.data(),b.size(),got)&&got.size()==1);
    const Item& g=got[0];
    CHECK(g.kind==Kind::event&&g.event==0x3CA60F68&&g.slot==2&&g.cat==Steps&&g.ageMs==40&&g.offCm[0]==12&&g.offCm[1]==-30&&g.offCm[2]==5&&g.nrtpc==2);
    CHECK(g.rtpc[0].id==0xAABBCCDD&&g.rtpc[0].value==0.5f&&g.rtpc[1].id==7&&g.rtpc[1].value==-12.25f);
    Item bare=foot();bare.nrtpc=0;
    const auto barePayload=encode(&bare,1);
    CHECK(barePayload.size()==HeaderBytes+EventBytes);
    CHECK(decode(barePayload.data(),barePayload.size(),got)&&got.size()==1&&got[0].event==bare.event&&got[0].nrtpc==0);
    // events and voice together, in order
    Item mix[3]={foot(1),line(),foot(2)};mix[0].nrtpc=0;auto m=encode(mix,3);
    CHECK(m.size()==HeaderBytes+EventBytes+VoiceBytes+EventBytes+2*RtpcBytes&&decode(m.data(),m.size(),got)&&got.size()==3);
    CHECK(got[0].event==1&&got[1].kind==Kind::voice&&got[1].guid[0]==1&&got[1].guid[15]==16&&got[1].ageMs==9&&got[2].event==2);
    Item many[MaxItems];for(unsigned i=0;i<MaxItems;++i){many[i]=foot(100+i);many[i].nrtpc=MaxRtpc;}
    auto big=encode(many,MaxItems);CHECK(big.size()==MaxPayload&&decode(big.data(),big.size(),got)&&got.size()==MaxItems&&got[15].event==115);
    CHECK(encode(many,MaxItems+1).empty()&&encode(many,0).empty()&&encode(nullptr,1).empty());
    // an item the decoder would refuse does not encode
    Item bad=foot();bad.event=0;CHECK(encode(&bad,1).empty());
    bad=foot();bad.slot=Slots;CHECK(encode(&bad,1).empty());
    bad=foot();bad.cat=CatCount;CHECK(encode(&bad,1).empty());
    bad=foot();bad.nrtpc=MaxRtpc+1;CHECK(encode(&bad,1).empty());
    bad=foot();bad.rtpc[0].value=NAN;CHECK(encode(&bad,1).empty());
    bad=line();std::memset(bad.guid,0,16);CHECK(encode(&bad,1).empty());
    // strict decoder: the whole payload is refused, nothing taken
    got.assign(1,Item{});got[0].event=99;
    auto v=b;v[2]=2;CHECK(!decode(v.data(),v.size(),got)&&got.size()==1&&got[0].event==99);          // version
    v=b;v[0]='X';CHECK(!decode(v.data(),v.size(),got));
    v=b;v[3]=0;CHECK(!decode(v.data(),v.size(),got));                                              // count
    v=b;v[3]=MaxItems+1;CHECK(!decode(v.data(),v.size(),got));
    v=b;v[HeaderBytes]=9;CHECK(!decode(v.data(),v.size(),got));                                     // an unknown kind
    v=b;v.push_back(0);CHECK(!decode(v.data(),v.size(),got));                                       // trailing bytes
    v=b;v.pop_back();CHECK(!decode(v.data(),v.size(),got));                                         // truncated
    v=b;v[HeaderBytes+3]=5;CHECK(!decode(v.data(),v.size(),got));                                   // more RTPCs than allowed
    v=b;v[HeaderBytes+1]=7;CHECK(!decode(v.data(),v.size(),got));                                   // slot
    v=b;v[HeaderBytes+2]=6;CHECK(!decode(v.data(),v.size(),got));                                   // category
    v=b;{const uint32_t nan=0x7FC00000;std::memcpy(v.data()+HeaderBytes+EventBytes+4,&nan,4);}CHECK(!decode(v.data(),v.size(),got));   // a NaN value
    Item one=line();auto lv=encode(&one,1);CHECK(decode(lv.data(),lv.size(),got));
    lv[HeaderBytes+1]=1;CHECK(!decode(lv.data(),lv.size(),got));                                    // the voice item's reserved byte
    CHECK(!decode(nullptr,0,got)&&!decode(b.data(),3,got));
}
void lists(){
    CHECK(SeedCount==48&&DenyCount==44);
    for(size_t i=0;i<SeedCount;++i)CHECK(!denied(SeedEvents[i]));   // no seed is also denied
    CHECK(denied(0x3D4BF9E2)&&denied(0x8118407C)&&denied(0xE9C1B3E7)&&denied(0x7913AFCB)&&denied(0xFF918A85)&&!denied(0x3CA60F68));
    CHECK(seeded(0x3CA60F68)&&seeded(0xEE160B69)&&!seeded(0x3D4BF9E2)&&!seeded(0x12345678));
    Allow a;
    CHECK(a.sendOk(0x12345678)&&!a.sendOk(0)&&!a.sendOk(0x3D4BF9E2));                // the owner decides, the list vetoes
    CHECK(a.playOk(0x3CA60F68)&&!a.playOk(0x12345678)&&!a.playOk(0x3D4BF9E2));       // a seed, not an unknown id
    CHECK(a.learn(0x12345678)&&!a.learn(0x12345678)&&a.playOk(0x12345678)&&a.known(0x12345678)&&a.learned()==1);
    CHECK(!a.learn(0x3D4BF9E2)&&!a.playOk(0x3D4BF9E2)&&!a.learn(0));              // a denied id is never learned
    for(uint32_t i=0;i<Allow::Max+10;++i)a.learn(0x40000000u+i);
    CHECK(a.learned()==Allow::Max);
    a.clear();CHECK(a.learned()==0&&!a.playOk(0x12345678));
}
void owner(){
    Policy p;OwnerFacts f;
    f.emitter=true;auto c=classify(f,p);CHECK(c.own==Own::emitter&&c.cat==Steps);
    Policy off;off.steps=false;CHECK(classify(f,off).own==Own::denied);
    f=OwnerFacts{};CHECK(classify(f,p).own==Own::none);                                 // no component, not an emitter
    f.depth=-1;f.customSound=true;CHECK(classify(f,p).own==Own::none);                    // a component of someone else
    f=OwnerFacts{};f.depth=0;f.customSound=true;c=classify(f,p);CHECK(c.own==Own::component&&c.cat==Foley);
    f=OwnerFacts{};f.depth=0;f.talk=true;f.customSound=true;CHECK(classify(f,p).own==Own::denied);   // voice is the voice path's
    f=OwnerFacts{};f.depth=1;f.weapon=true;c=classify(f,p);CHECK(c.own==Own::component&&c.cat==Weapon);
    f=OwnerFacts{};f.depth=2;f.cargo=true;c=classify(f,p);CHECK(c.own==Own::component&&c.cat==Cargo);
    f=OwnerFacts{};f.depth=1;f.camera=true;f.weapon=true;CHECK(classify(f,p).own==Own::denied);
    f=OwnerFacts{};f.depth=1;f.odradek=true;CHECK(classify(f,p).own==Own::denied);
    f=OwnerFacts{};f.depth=1;CHECK(classify(f,p).own==Own::denied);                     // a child entity that is none of the allowed
    f=OwnerFacts{};f.depth=1;f.customSound=true;CHECK(classify(f,p).own==Own::denied);   // the custom sound component of a child, not Sam's
    f=OwnerFacts{};f.depth=1;f.bb=true;CHECK(classify(f,p).own==Own::denied&&std::strcmp(classify(f,p).why,"BB")==0);   // held back until live-proven
    Policy open;open.bb=true;open.gear=true;c=classify(f,open);CHECK(c.own==Own::component&&c.cat==Bb);
    f=OwnerFacts{};f.depth=1;f.gear=true;CHECK(classify(f,p).own==Own::denied);c=classify(f,open);CHECK(c.cat==Gear);
    CHECK(emitterOwned(0.5,9)&&emitterOwned(9,0.4)&&!emitterOwned(1.2,0.8)&&emitterOwned(1.0,9)&&!emitterOwned(1e9,1e9));
}
void places(){
    double j[Slots][3];for(unsigned s=0;s<Slots;++s){j[s][0]=100+s;j[s][1]=200;j[s][2]=10;}
    double p[3]={102.1,200.2,10.0},d=0;
    CHECK(nearestSlot(j,p,d)==2&&d<0.3);
    double q[3]={0,0,0};CHECK(nearestSlot(j,q,d)==0&&d>100);
    int16_t off[3];CHECK(offsetCm(j[2],p,off)&&off[0]==10&&off[1]==20&&off[2]==0);
    double faraway[3]={102,260,10};CHECK(!offsetCm(j[2],faraway,off));                    // 60 m from the joint
    double nan[3]={NAN,0,0};CHECK(!offsetCm(j[2],nan,off));
    double out[3];int16_t o2[3]={10,20,-5};CHECK(placeOf(j[2],o2,out)&&std::fabs(out[0]-102.1)<1e-9&&std::fabs(out[1]-200.2)<1e-9&&std::fabs(out[2]-9.95)<1e-9);
    int16_t big[3]={30000,0,0};CHECK(placeOf(j[2],big,out)&&std::fabs(out[0]-104.0)<1e-9);   // 300 m offset is cut to 2 m
    double bad[3]={NAN,0,0};CHECK(!placeOf(bad,o2,out));
    double root[3]={5,6,7},fb[3];fallbackJoint(0,root,fb);CHECK(fb[2]==7+1.55&&fb[0]==5);fallbackJoint(99,root,fb);CHECK(fb[2]==8.0);
}
void send(){
    Bucket b(SendItemsPerSecond,SendBurst);
    unsigned n=0;for(int i=0;i<100;++i)n+=b.take(1000.0)?1:0;CHECK(n==unsigned(SendBurst));   // a burst, no more
    n=0;for(int i=0;i<100;++i)n+=b.take(1500.0)?1:0;CHECK(n==unsigned(SendBurst));                    // 0.5 s at 40 a second refills the burst, no more
    n=0;for(int i=0;i<100;++i)n+=b.take(1520.0)?1:0;CHECK(n==0);                                    // 20 ms at 40 a second is under one token
    Bucket v(SendVoicePerSecond,SendVoiceBurst);n=0;for(int i=0;i<10;++i)n+=v.take(0)?1:0;CHECK(n==3);
    Repeat r;CHECK(r.fresh(1,2,100)&&!r.fresh(1,2,120)&&r.fresh(1,3,120)&&r.fresh(2,2,120)&&r.fresh(1,2,131));
    CHECK(std::strcmp(name(Send::rate),"rate")==0);
}
void receive(){
    AdmitIn a;CHECK(admit(a)==Admit::yes);
    a=AdmitIn{};a.on=false;CHECK(admit(a)==Admit::off);
    a=AdmitIn{};a.gated=true;CHECK(admit(a)==Admit::gated);
    a=AdmitIn{};a.haveBody=false;CHECK(admit(a)==Admit::noBody);
    a=AdmitIn{};a.bodyM=100.5;CHECK(admit(a)==Admit::tooFar);a.bodyM=100;CHECK(admit(a)==Admit::yes);a.bodyM=NAN;CHECK(admit(a)==Admit::tooFar);
    a=AdmitIn{};a.ageMs=1501;CHECK(admit(a)==Admit::late);a.ageMs=1500;CHECK(admit(a)==Admit::yes);
    a=AdmitIn{};a.allowed=false;CHECK(admit(a)==Admit::notAllowed);
    a=AdmitIn{};a.slotOk=false;CHECK(admit(a)==Admit::slot);
    a=AdmitIn{};a.gated=true;a.allowed=false;CHECK(admit(a)==Admit::gated);                    // the first refusal in the order wins
    VoiceIn v;CHECK(admitVoice(v)==AdmitVoice::yes);
    v=VoiceIn{};v.on=false;CHECK(admitVoice(v)==AdmitVoice::off);
    v=VoiceIn{};v.gated=true;CHECK(admitVoice(v)==AdmitVoice::gated);                           // never during a cutscene
    v=VoiceIn{};v.haveBody=false;CHECK(admitVoice(v)==AdmitVoice::noBody);
    v=VoiceIn{};v.bodyM=101;CHECK(admitVoice(v)==AdmitVoice::tooFar);
    v=VoiceIn{};v.ageMs=2000;CHECK(admitVoice(v)==AdmitVoice::late);
    v=VoiceIn{};v.resolved=false;CHECK(admitVoice(v)==AdmitVoice::unresolved);
    v=VoiceIn{};v.haveTalker=false;CHECK(admitVoice(v)==AdmitVoice::noTalker);
    CHECK(talkOk(true,0,1)&&talkOk(true,0,4)&&!talkOk(false,0,1)&&!talkOk(true,1,1)&&!talkOk(true,0,0)&&!talkOk(true,0,5));
}
void queue(){
    Pending q;Item e=foot(),v=line();
    for(unsigned i=0;i<PerSourceQueue;++i)CHECK(q.push(1,e,0));
    CHECK(!q.push(1,e,0)&&q.push(2,e,0));                                                     // a source's queue is bounded
    q.clear();
    for(uint64_t s=1;s<=SourcesKept;++s)CHECK(q.push(s,e,0));
    CHECK(!q.push(SourcesKept+1,e,0)&&q.push(3,e,0)&&q.sources()==SourcesKept);
    q.clear();
    // fairness: two sources with plenty queued, three plays a tick: over many ticks both are served about equally
    for(int i=0;i<24;++i){q.push(10,e,0);q.push(20,e,0);}
    std::map<uint64_t,int> served;unsigned late=0;
    for(int t=0;t<6;++t)for(auto& s:q.take(10,3,0,late))served[s.source]++;
    CHECK(served[10]==9&&served[20]==9&&late==0);
    // the per-tick caps, events and voices apart
    q.clear();for(int i=0;i<5;++i){q.push(1,e,0);q.push(1,v,0);}
    auto t=q.take(10,2,1,late);unsigned ne=0,nv=0;for(auto& s:t)(s.item.kind==Kind::voice?nv:ne)++;
    CHECK(t.size()==3&&ne==2&&nv==1);
    // an item that waited past MaxLateMs here is dropped and counted
    q.clear();q.push(1,e,0);q.push(1,e,1000);late=0;t=q.take(1600,12,2,late);CHECK(t.size()==1&&late==1&&t[0].recvMs==1000);
    CHECK(q.take(5000,12,2,late).empty()&&q.size()==0&&q.sources()==0);
    q.push(7,e,0);q.forget(7);CHECK(q.size()==0);
}
void playing(){
    Tracker t;
    CHECK(t.add(1,5,0).empty()&&t.add(2,5,3000).empty()&&t.size()==2);
    auto x=t.expired(7999);CHECK(x.empty());x=t.expired(8000);CHECK(x.size()==1&&x[0]==1&&t.size()==1);
    CHECK(t.add(0,5,0).empty()&&t.size()==1);                                                  // a failed post has no id
    t.dropAll();for(uint32_t i=1;i<=PerSourcePlaying;++i)t.add(i,9,double(i));
    x=t.add(100,9,50);CHECK(x.size()==1&&x[0]==1&&t.size()==PerSourcePlaying);                 // the source's oldest is stopped to make room
    t.dropAll();for(uint32_t i=0;i<PlayingMax;++i)t.add(1000+i,100+i,double(i));
    CHECK(t.size()==PlayingMax);x=t.add(5000,999,100);CHECK(x.size()==1&&x[0]==1000&&t.size()==PlayingMax);
    t.dropAll();t.add(1,1,0);t.add(2,2,0);t.add(3,1,0);x=t.dropSource(1);CHECK(x.size()==2&&t.size()==1);
    x=t.dropAll();CHECK(x.size()==1&&x[0]==2&&t.size()==0);
}
void pool(){
    Pool p;bool fresh=false;
    const unsigned a=p.acquire(1,2,0,fresh);CHECK(fresh);
    CHECK(p.acquire(1,2,10,fresh)==a&&!fresh);                                                  // the same body's same joint keeps its object
    const unsigned b=p.acquire(1,3,20,fresh);CHECK(fresh&&b!=a);
    uint64_t s=0;uint8_t sl=0;CHECK(p.bound(a,s,sl)&&s==1&&sl==2&&!p.bound(PoolSize,s,sl));
    // every object taken: the one unused the longest is taken over
    Pool q;for(unsigned i=0;i<PoolSize;++i)q.acquire(100+i,0,100.0+i,fresh);
    q.touch(0,500);const unsigned z=q.acquire(999,0,600,fresh);CHECK(fresh&&z==1);           // 0 was used lately, 1 the longest ago
    q.release(999);CHECK(!q.bound(z,s,sl));
    const unsigned y=q.acquire(998,0,601,fresh);CHECK(fresh&&y==z);                              // a released object is taken first
}
void voice(){
    VoiceDedupe d;uint8_t g1[16],g2[16];for(int i=0;i<16;++i){g1[i]=uint8_t(i+1);g2[i]=uint8_t(i+2);}
    CHECK(d.fresh(1,g1,0)&&!d.fresh(1,g1,299)&&d.fresh(1,g1,300)&&d.fresh(1,g2,310)&&d.fresh(2,g2,310)&&!d.fresh(2,g2,311));
}
}
int main(){wire();lists();owner();places();send();receive();queue();playing();pool();voice();
    if(failures){std::fprintf(stderr,"soundrules: %u failure(s)\n",failures);return 1;}
    std::puts("soundrules ok");return 0;}
