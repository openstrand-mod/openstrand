#include "throwrules.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include "../common/test_support.h"
using namespace mod::throwrules;
static Sample sample(uint16_t id,uint16_t seq,Kind k=Kind::Lethal,Type t=Type::Sample){Sample s;s.id=id;s.seq=seq;s.kind=k;s.type=t;s.pos[0]=100;s.pos[1]=-20;s.pos[2]=5;s.vel[0]=3;s.weapon=5;return s;}
int main(){
    // The kinds: weapon ids to kinds, a javelin and a war shell by their class.
    CHECK(kindOfWeapon(5)==Kind::Lethal&&kindOfWeapon(6)==Kind::Hematic&&kindOfWeapon(8)==Kind::Hematic&&kindOfWeapon(9)==Kind::Electric);
    CHECK(kindOfWeapon(13)==Kind::Smoke&&kindOfWeapon(18)==Kind::Ex&&kindOfWeapon(39)==Kind::Shell&&kindOfWeapon(66)==Kind::Enemy&&kindOfWeapon(15)==Kind::Other);
    CHECK(kindOfWeapon(0)==Kind::None&&kindOfWeapon(1)==Kind::None&&kindOfWeapon(255)==Kind::None);
    CHECK(kindOf(5,true,false)==Kind::Spear&&kindOf(5,false,true)==Kind::WarShell&&kindOf(0,true,false)==Kind::Spear&&!drawn(kindOf(0,false,false)));
    {bool e=true;CHECK(std::strcmp(propKey(Kind::Lethal,&e),"w_grenade")==0&&e);CHECK(std::strcmp(propKey(Kind::Ex,&e),"w_blood_grenade")==0&&!e);CHECK(!propKey(Kind::None,&e)&&!e);}
    // The payload: a round trip, and everything the decoder must refuse.
    {   Sample a=sample(7,1),b=sample(8,2,Kind::Smoke,Type::End);b.flags=FlagGone|FlagEnemy;b.q[3]=0.5f;b.ageMs=1234;b.ammo=9;
        Sample both[2]={a,b};auto bytes=encode(both,2);CHECK(bytes.size()==HeaderBytes+2*SampleBytes&&bytes[0]=='T'&&bytes[1]=='H');
        std::vector<Sample> got;CHECK(decode(bytes.data(),bytes.size(),got)&&got.size()==2);
        if(got.size()==2){CHECK(got[0].id==7&&got[0].seq==1&&got[0].kind==Kind::Lethal&&got[0].pos[0]==100&&got[0].vel[0]==3&&got[0].weapon==5);
            CHECK(got[1].type==Type::End&&got[1].flags==(FlagGone|FlagEnemy)&&got[1].ageMs==1234&&got[1].ammo==9&&std::fabs(got[1].q[3]-0.5f)<1e-3);}
        std::vector<Sample> sink;
        auto bad=[&](auto mutate){auto c=bytes;mutate(c);return decode(c.data(),c.size(),sink);};
        CHECK(!bad([](auto& c){c[0]='S';}));                                            // a shot's magic
        CHECK(!bad([](auto& c){c[2]=2;}));CHECK(!bad([](auto& c){c[3]=0;}));CHECK(!bad([](auto& c){c[3]=3;}));CHECK(!bad([](auto& c){c[3]=17;}));
        CHECK(!bad([](auto& c){c[5]=1;}));                                              // reserved
        CHECK(!bad([](auto& c){c.pop_back();}));CHECK(!bad([](auto& c){c.push_back(0);}));
        CHECK(!bad([](auto& c){c[HeaderBytes]=3;}));CHECK(!bad([](auto& c){c[HeaderBytes]=0;}));       // the type
        CHECK(!bad([](auto& c){c[HeaderBytes+1]=0;}));CHECK(!bad([](auto& c){c[HeaderBytes+1]=11;}));  // the kind
        CHECK(!bad([](auto& c){c[HeaderBytes+2]=16;}));CHECK(!bad([](auto& c){c[HeaderBytes+11]=1;}));  // an unknown flag, the reserved byte
        CHECK(!bad([](auto& c){const float nan=std::numeric_limits<float>::quiet_NaN();std::memcpy(&c[HeaderBytes+12],&nan,4);}));
        CHECK(!bad([](auto& c){const float big=2e6f;std::memcpy(&c[HeaderBytes+16],&big,4);}));
        CHECK(!bad([](auto& c){const float fast=500.0f;std::memcpy(&c[HeaderBytes+24],&fast,4);}));
        CHECK(!decode(nullptr,0,sink)&&!decode(bytes.data(),4,sink)&&sink.empty());   // nothing taken from a refusal
        Sample nan=a;nan.pos[1]=std::numeric_limits<float>::quiet_NaN();CHECK(encode(&nan,1).empty());
        Sample none=a;none.kind=Kind::None;CHECK(encode(&none,1).empty());
        Sample fl=a;fl.flags=16;CHECK(encode(&fl,1).empty());
        std::vector<Sample> many(MaxSamples+1,a);CHECK(encode(many.data(),MaxSamples+1).empty()&&!encode(many.data(),MaxSamples).empty()&&encode(many.data(),0).empty());
        CHECK(MaxPayload<=1100);   // the shot channel's payload bound (core/broadcast.h ShotMax) }
    }
    // The sender's verdict.
    CHECK(sendVerdict(Kind::Lethal,Thrower::OurSam,false,true,10,0)==SendWhy::Send);
    CHECK(sendVerdict(Kind::None,Thrower::OurSam,false,true,10,0)==SendWhy::NoKind&&sendVerdict(Kind::Lethal,Thrower::Unknown,false,true,10,0)==SendWhy::NotOurs);
    CHECK(sendVerdict(Kind::Spear,Thrower::Enemy,true,true,10,0)==SendWhy::Puppet&&sendVerdict(Kind::Spear,Thrower::Enemy,false,false,10,0)==SendWhy::NotOurs);
    CHECK(sendVerdict(Kind::Spear,Thrower::Enemy,false,true,10,0)==SendWhy::Send);
    CHECK(sendVerdict(Kind::Lethal,Thrower::OurSam,false,true,200.1,0)==SendWhy::TooFar&&sendVerdict(Kind::Lethal,Thrower::OurSam,false,true,-1,0)==SendWhy::TooFar);
    CHECK(sendVerdict(Kind::Lethal,Thrower::OurSam,false,true,10,16)==SendWhy::Full&&sendVerdict(Kind::Lethal,Thrower::OurSam,false,true,10,15)==SendWhy::Send);
    CHECK(sampleDue(0,100,1.0)&&!sampleDue(0,99,1.0)&&!sampleDue(0,499,0.0)&&sampleDue(0,500,0.0)&&!sampleDue(0,100,0.01));
    {double p0[3]={0,0,0},p1[3]={1,0,0};float v[3];velocityFrom(p0,0,p1,100,v);CHECK(std::fabs(v[0]-10)<1e-4&&v[1]==0);velocityFrom(p0,0,p1,2,v);CHECK(v[0]==0);}
    CHECK(ageOf(-5)==0&&ageOf(1234.7)==1234&&ageOf(1e9)==65535);
    // The receiver: one table per source. Predict is capped. A far throw is not drawn.
    {   float pos[3]={0,0,10},vel[3]={10,0,0};double out[3];
        predict(pos,vel,0.1,out);CHECK(std::fabs(out[0]-1)<1e-9&&std::fabs(out[2]-(10-0.5*Gravity*0.01))<1e-9);
        predict(pos,vel,5.0,out);CHECK(std::fabs(out[0]-1.5)<1e-9);                         // at most 0.15 s ahead
        predict(pos,vel,-1,out);CHECK(out[0]==0);
        float rest[3]={0.5f,0,0};predict(pos,rest,0.1,out);CHECK(out[2]==10);               // lying or rolling: no fall
        CHECK(drawnHere(0)&&drawnHere(250)&&!drawnHere(250.1)&&!drawnHere(-1)); }
    {   Table t;const Throw* x=nullptr;
        CHECK(t.apply(1,sample(5,10),1000,&x)==Rx::Started&&x&&x->kind==Kind::Lethal&&t.live()==1);
        CHECK(t.apply(1,sample(5,11),1100)==Rx::Updated&&t.apply(1,sample(5,11),1110)==Rx::Dup&&t.apply(1,sample(5,9),1120)==Rx::Dup);   // a repeat and an old one
        CHECK(t.apply(2,sample(5,1,Kind::Smoke),1130)==Rx::Started&&t.live()==2&&t.sources()==2);   // another player's throw 5 is another throw
        auto all=t.all();int lethal=0,smoke=0;for(auto& [s,th]:all){if(th->kind==Kind::Lethal&&s==1)++lethal;if(th->kind==Kind::Smoke&&s==2)++smoke;}CHECK(lethal==1&&smoke==1);
        CHECK(t.apply(1,sample(5,12,Kind::Lethal,Type::End),1200)==Rx::Ended&&t.live()==1);
        CHECK(t.apply(1,sample(5,13),1210)==Rx::Dup);                                       // nothing after the end
        CHECK(t.apply(1,sample(99,1,Kind::Lethal,Type::End),1220)==Rx::Dup);               // the end of a throw never seen
        // Stale: no sample for 1.5 s ends it as lost.
        CHECK(t.expire(1500)==0&&t.expire(1130+1501)==1&&t.live()==0&&t.expire(9999)==0);
        t.drop(1,5);t.drop(2,5);CHECK(t.all().empty());
        // The slots: 16 throws a source; the 17th is refused, a free slot is taken again.
        for(uint16_t i=0;i<PerSourceMax;++i)CHECK(t.apply(3,sample(i,1),0)==Rx::Started);
        CHECK(t.apply(3,sample(100,1),0)==Rx::Full);t.drop(3,4);CHECK(t.apply(3,sample(100,1),0)==Rx::Started);
        t.forget(3);CHECK(t.sources()==2&&t.live()==0);t.forget(1);t.forget(2);
        CHECK(t.apply(0,sample(1,1),0)==Rx::Dup&&t.sources()==0);   // owner 0 is not a player: nothing is keyed to it
        for(uint64_t s=1;s<=SourcesMax;++s)CHECK(t.apply(s,sample(1,1),0)==Rx::Started);
        CHECK(t.apply(SourcesMax+1,sample(1,1),0)==Rx::Full); }
    // The bounded receiver lifecycle: no prop drawer calls drop(), so a finished throw must retire by itself and a late frame
    // must not restart it. The final sample stays readable for RetainMs.
    {   Table t;const Throw* x=nullptr;
        CHECK(t.apply(1,sample(4,1),1000,&x)==Rx::Started);
        Sample end=sample(4,2,Kind::WarShell,Type::End);end.pos[0]=42;end.flags=FlagGone;
        CHECK(t.apply(1,end,1100,&x)==Rx::Ended&&x&&x->ended&&x->gone&&x->pos[0]==42&&x->endedMs==1100);
        CHECK(t.all().size()==1&&t.all()[0].second->pos[0]==42);          // the final sample is readable now ...
        CHECK(t.expire(1100+RetainMs-1)==0&&t.all().size()==1);           // ... and for the whole retain window ...
        CHECK(t.expire(1100+RetainMs)==0&&t.all().empty()&&t.live()==0);  // ... then its slot is free without drop()
        CHECK(t.apply(1,sample(4,3),1100+RetainMs+1)==Rx::Dup);           // a post-impact frame after retirement is refused
    }
    // A war shell's End with FlagImpact says it burst there (the receiver plays its explosion); without it, it did not. Its
    // launcher tag rides the weapon and ammo bytes and survives the payload.
    {   Table t;const Throw* x=nullptr;
        Sample a=sample(6,1,Kind::WarShell);setWarTag(a,0xbeef);CHECK(warTag(a)==0xbeef&&a.weapon==0xef&&a.ammo==0xbe);
        const auto bytes=encode(&a,1);std::vector<Sample> back;CHECK(decode(bytes.data(),bytes.size(),back)&&back.size()==1&&warTag(back[0])==0xbeef);
        CHECK(t.apply(1,back[0],0,&x)==Rx::Started&&x&&warTag(*x)==0xbeef&&!x->impact);
        Sample e=sample(6,2,Kind::WarShell,Type::End);e.flags=FlagImpact;
        const auto eb=encode(&e,1);std::vector<Sample> eback;CHECK(decode(eb.data(),eb.size(),eback)&&eback[0].flags==FlagImpact);
        CHECK(t.apply(1,eback[0],100,&x)==Rx::Ended&&x&&x->impact&&!x->gone);
        CHECK(t.apply(1,sample(7,1,Kind::WarShell),0,&x)==Rx::Started);
        CHECK(t.apply(1,sample(7,2,Kind::WarShell,Type::End),100,&x)==Rx::Ended&&x&&!x->impact);
        Sample g=sample(8,1);setWarTag(g,0x1234);CHECK(warTag(g)==0);   // only a war shell carries a tag
    }
    // A throw that stops sending goes stale; a frame of it that arrives afterwards is refused (Stale), and the id is remembered
    // only TombstoneMs (a bound, so a very late reuse can start a new throw).
    {   Table t;
        CHECK(t.apply(2,sample(9,1),0)==Rx::Started);
        CHECK(t.expire(StaleMs)==0&&t.expire(StaleMs+1)==1);              // no sample for StaleMs: ended as lost
        auto all=t.all();CHECK(all.size()==1&&all[0].second->ended&&!all[0].second->gone);
        CHECK(t.apply(2,sample(9,2),StaleMs+2)==Rx::Stale);               // a stale frame does not restart it
        CHECK(t.expire(StaleMs+1+RetainMs)==0&&t.all().empty());          // retained, then retired
        CHECK(t.apply(2,sample(9,3),StaleMs+1+RetainMs+1)==Rx::Stale);    // still remembered after retirement
        CHECK(t.apply(2,sample(10,1),StaleMs+1+RetainMs+2)==Rx::Started); // another id is a new throw
        // Past TombstoneMs the remembered id is forgotten: a reuse is a new throw again (the memory is bounded).
        const double late=StaleMs+1+RetainMs+2+TombstoneMs+1;
        CHECK(t.expire(late)==1);                                          // id 10 also went stale, one lost end
        CHECK(t.apply(2,sample(9,4),late+1)==Rx::Started);
    }
    // Repeated throws beyond one source's capacity: 16 slots, and after the ended rows retire the next 16 start.
    {   Table t;
        for(uint16_t i=0;i<PerSourceMax;++i)CHECK(t.apply(1,sample(i,1),0)==Rx::Started);
        CHECK(t.apply(1,sample(200,1),0)==Rx::Full);                      // no prop drawer, before the retain window
        for(uint16_t i=0;i<PerSourceMax;++i)CHECK(t.apply(1,sample(i,2,Kind::Lethal,Type::End),100)==Rx::Ended);
        CHECK(t.live()==0);
        CHECK(t.expire(100+RetainMs-1)==0&&t.apply(1,sample(201,1),100+RetainMs-1)==Rx::Full);
        CHECK(t.expire(100+RetainMs)==0);
        for(uint16_t i=200;i<200+PerSourceMax;++i)CHECK(t.apply(1,sample(i,1),100+RetainMs)==Rx::Started);   // the slots are reused
        CHECK(t.apply(1,sample(999,1),100+RetainMs)==Rx::Full);
    }
    // Unknown owners: id 0 is refused, and an owner with no throws left is forgotten after SourceIdleMs so its SourcesMax slot
    // can be used by a new player.
    {   Table t;
        CHECK(t.apply(0,sample(1,1),0)==Rx::Dup&&t.sources()==0&&t.live()==0);
        for(uint64_t s=1;s<=SourcesMax;++s)CHECK(t.apply(s,sample(1,1),0)==Rx::Started);
        CHECK(t.apply(SourcesMax+1,sample(1,1),0)==Rx::Full);
        for(uint64_t s=1;s<=SourcesMax;++s)CHECK(t.apply(s,sample(1,2,Kind::Lethal,Type::End),0)==Rx::Ended);
        t.expire(RetainMs);                                               // the rows retire but the owners are still recent
        CHECK(t.sources()==SourcesMax&&t.apply(SourcesMax+1,sample(1,1),RetainMs)==Rx::Full);
        t.expire(SourceIdleMs);                                           // idle owners are forgotten
        CHECK(t.sources()==0&&t.apply(SourcesMax+1,sample(1,1),SourceIdleMs)==Rx::Started);
    }
    // A sequence that wraps still counts as newer.
    {Table t;t.apply(1,sample(1,65535),0);CHECK(t.apply(1,sample(1,0),1)==Rx::Updated&&t.apply(1,sample(1,65535),2)==Rx::Dup);}
    // Whose hit: a thrown case is the porter within 40 m; a blast the porter whose throw landed within 30 m in the last 15 s; two about equal: nobody.
    {   CHECK(cargoAttack(0x104)&&cargoAttack(0x106)&&!cargoAttack(0x103)&&!cargoAttack(0x107));
        CHECK(throwableAttack(0x0D)&&throwableAttack(0x1D)&&!throwableAttack(0x14)&&!throwableAttack(0x18)&&throwableAttack(0x38)&&throwableAttack(0x3D)&&!throwableAttack(0x3E)&&throwableAttack(0x101)&&throwableAttack(0x168)&&!throwableAttack(0x16B)&&!throwableAttack(0x117));
        CHECK(creditedTo(0x105,true,{{7,20,-1}})==7&&creditedTo(0x105,true,{{7,41,-1}})==0&&creditedTo(0x105,false,{{7,20,-1}})==0);
        CHECK(creditedTo(0x105,true,{{7,20,-1},{8,35,-1}})==7);                              // 15 m apart: the nearer
        CHECK(creditedTo(0x105,true,{{7,20,-1},{8,25,-1}})==0);                              // 5 m apart: nobody
        CHECK(creditedTo(0x105,true,{{7,41,-1},{8,25,-1}})==8);                              // the other one is out of range
        CHECK(creditedTo(0x0D,false,{{7,10,500}})==7&&creditedTo(0x0D,false,{{7,31,500}})==0&&creditedTo(0x0D,false,{{7,10,15001}})==0&&creditedTo(0x0D,false,{{7,10,-1}})==0);
        CHECK(creditedTo(0x117,true,{{7,1,1}})==0&&creditedTo(0x0D,false,{})==0);             // a punch is not a throw
        CHECK(creditedTo(0x0D,false,{{7,10,500},{8,12,100}})==0&&creditedTo(0x0D,false,{{7,10,500},{8,30,100}})==7); }
    // The war sections: the launcher's authority by distance with a hold; Own, Frozen or Native; a shell goes out only from the game that runs it.
    {   CHECK(warArea(500)&&warArea(510)&&warArea(520)&&!warArea(0)&&!warArea(501));
        CHECK(launcherAuthority({},0)==0&&launcherAuthority({{1,601}},0)==0&&launcherAuthority({{1,600}},0)==1&&launcherAuthority({{1,-1}},0)==0);
        CHECK(launcherAuthority({{1,100},{2,200}},0)==1&&launcherAuthority({{1,100},{2,100}},0)==1&&launcherAuthority({{2,100},{1,100}},0)==1);   // the id breaks a tie
        CHECK(launcherAuthority({{1,100},{2,70}},1)==1);                                       // 30 m nearer: the owner keeps it
        CHECK(launcherAuthority({{1,100},{2,60}},1)==2&&launcherAuthority({{1,100},{2,10}},1)==2);   // 40 m nearer: it moves
        CHECK(launcherAuthority({{2,100}},1)==2);                                              // the owner left the range
        CHECK(launcherMode(true,true,500,1,1)==Launcher::Own&&launcherMode(true,true,500,2,1)==Launcher::Frozen);
        CHECK(launcherMode(false,true,500,2,1)==Launcher::Native&&launcherMode(true,false,500,2,1)==Launcher::Native&&launcherMode(true,true,0,2,1)==Launcher::Native);
        CHECK(launcherMode(true,true,500,0,1)==Launcher::Native&&launcherMode(true,true,500,2,0)==Launcher::Native);   // nobody known: the game's own
        CHECK(shellSent(1,1,10,0)&&!shellSent(2,1,10,0)&&!shellSent(0,0,10,0)&&!shellSent(1,1,400.1,0)&&shellSent(1,1,400,0)&&!shellSent(1,1,10,16)&&!shellSent(1,1,-1,0));
        CHECK(std::strcmp(warName(500),"WW1")==0&&std::strcmp(warName(520),"Vietnam")==0); }
    // On the shot channel: told apart by the magic, one rate shared in turns, a per-source table, a bounded queue.
    {   Sample a=sample(7,1);auto th=encode(&a,1);const uint8_t sh[10]={'S','H',1,1,0,0,0,0,0,0};
        CHECK(isThrowPayload(th.data(),th.size())&&!isThrowPayload(sh,sizeof sh)&&!isThrowPayload(nullptr,0)&&!isThrowPayload(th.data(),1));
        const uint8_t tx[2]={'T','X'};CHECK(!isThrowPayload(tx,2));
        CHECK(shotMaySend(false,Sent::Shot)&&shotMaySend(true,Sent::Throw)&&shotMaySend(true,Sent::None)&&!shotMaySend(true,Sent::Shot));   // a throw waits one turn at most
        Channel c;
        for(unsigned i=0;i<Channel::OutMax+10;++i)c.queue(sample(uint16_t(i),1));
        CHECK(c.counters().queued==Channel::OutMax&&c.counters().queueFull==10&&c.waiting());
        size_t n=0;auto p=c.peek(n);std::vector<Sample> back;
        CHECK(n==MaxSamples&&decode(p.data(),p.size(),back)&&back.size()==MaxSamples&&back[0].id==0&&back[15].id==15);
        c.sent(n);size_t m=0;auto q=c.peek(m);CHECK(decode(q.data(),q.size(),back)&&back[0].id==16&&c.counters().sentSamples==16);
        Sample bad=sample(1,1,Kind::None);c.clearOut();c.queue(bad);size_t b=0;CHECK(c.peek(b).empty()&&b==1);c.dropUnencodable();CHECK(!c.waiting());
        // Receiving: a strict decode per payload, each source with its own ids.
        Channel r;Sample s1=sample(7,1);auto pay=encode(&s1,1);
        CHECK(r.receive(10,pay.data(),pay.size(),1000)&&r.receive(11,pay.data(),pay.size(),1000));
        CHECK(r.table().live()==2&&r.table().sources()==2&&r.counters().heardSamples==2&&r.counters().started==2);     // two players' throw 7 are two throws
        CHECK(r.receive(10,pay.data(),pay.size(),1010)&&r.counters().dups==1);                                      // the same sequence again
        CHECK(!r.receive(10,sh,sizeof sh,1000)&&!r.receive(10,pay.data(),pay.size()-1,1000)&&r.counters().badPayload==2&&r.table().live()==2);
        Sample e=sample(7,2,Kind::Lethal,Type::End);auto ep=encode(&e,1);CHECK(r.receive(10,ep.data(),ep.size(),1100)&&r.counters().ended==1&&r.table().live()==1);
        CHECK(r.expire(1100+StaleMs+1)==1&&r.table().live()==0);
        CHECK(r.receive(11,pay.data(),pay.size(),1100+StaleMs+2)&&r.counters().stale==1&&r.table().live()==0);   // a stale frame is refused and counted
        r.forget(11);CHECK(r.table().sources()==1);
    }
    if(!failures)std::puts("throw rules checks passed");
    return failures?1:0;
}
