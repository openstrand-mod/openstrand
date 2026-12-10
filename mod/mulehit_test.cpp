// Native hits on a MULE (mulehit.h): the 0x90-byte record (layout, build, validation), which attacks are replayed, the wire form
// through enemyhit's ACT container, attribution to the local porter, the lock-free watch set, allow window and ring (also under
// threads), the gate the vtable wraps call (puppet rejection, capture, repeats, awake copies, silenced swings) and the pins.
// The wraps and the replay themselves are Windows-only and live-checked.
#include "mulehit.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <thread>
#include "../common/test_support.h"
using namespace mod::mulehit;
namespace enemyhit=mod::enemyhit;
namespace {
constexpr float Nan=std::numeric_limits<float>::quiet_NaN();
MuleHit fist(){
    MuleHit h;h.life=12.5f;h.conscious=30.f;h.reaction=1.f;h.attackId=0x117;h.pos[0]=1234.56;h.pos[1]=-77.25;h.pos[2]=5.5;
    h.normal[0]=0;h.normal[1]=0;h.normal[2]=1;h.impulse[0]=3;h.impulse[1]=4;h.impulse[2]=0;h.eventId=77;h.attackFlag=0x8000000000000004ull;h.joint=-1;h.source=0x1234;return h;}
// What a record is made of, byte by byte (research "Normalized record").
void layout(){
    static_assert(RecordBytes==0x90&&OffWeak==0x68&&OffSource==0x64,"the layout");
    MuleHit h=fist();uint8_t r[RecordBytes];std::memset(r,0xcc,sizeof r);build(h,r);
    float f;std::memcpy(&f,r+0x00,4);CHECK(f==12.5f);std::memcpy(&f,r+0x04,4);CHECK(f==30.f);std::memcpy(&f,r+0x08,4);CHECK(f==1.f);
    uint16_t a;std::memcpy(&a,r+0x0c,2);CHECK(a==0x117);double d;std::memcpy(&d,r+0x10,8);CHECK(d==1234.56);std::memcpy(&d,r+0x20,8);CHECK(d==5.5);
    std::memcpy(&f,r+0x38,4);CHECK(f==1.f);std::memcpy(&f,r+0x40,4);CHECK(f==3.f);std::memcpy(&f,r+0x44,4);CHECK(f==4.f);
    uint32_t u;std::memcpy(&u,r+0x50,4);CHECK(u==77);uint64_t q;std::memcpy(&q,r+0x58,8);CHECK(q==0x8000000000000004ull);
    int32_t j;std::memcpy(&j,r+0x60,4);CHECK(j==-1);std::memcpy(&u,r+0x64,4);CHECK(u==0x1234);
    for(size_t i=0x68;i<0x80;++i)CHECK(r[i]==0);                         // the weak pointer: zeroed, never carried
    for(size_t i=0x81;i<RecordBytes;++i)CHECK(r[i]==0);                  // padding zero
    CHECK(r[0x0e]==0&&r[0x0f]==0&&r[0x0c+2]==0&&r[0x54]==0);
    CHECK(decode(r)==h);
    h.b80=5;build(h,r);CHECK(r[0x80]==5&&decode(r).b80==5);
    uint8_t dirty[RecordBytes];std::memset(dirty,0xff,sizeof dirty);std::memcpy(dirty+0x68,"weakweakweakweakweakweak",24);
    MuleHit z=decode(dirty);CHECK(z.attackId==0xffff&&z.joint==-1);   // the weak bytes are not part of a MuleHit
    build(z,dirty);for(size_t i=0x68;i<0x80;++i)CHECK(dirty[i]==0);
    // the same record twice: equal bytes
    uint8_t r2[RecordBytes];build(fist(),r2);std::memset(r,0x55,sizeof r);build(fist(),r);CHECK(std::memcmp(r,r2,sizeof r)==0);
}
void validation(){
    MuleHit h=fist();CHECK(valid(h,40));
    h=fist();h.life=Nan;CHECK(!valid(h,40));h=fist();h.conscious=-1;CHECK(!valid(h,40));h=fist();h.life=AmountMax*2;CHECK(!valid(h,40));
    h=fist();h.life=std::numeric_limits<float>::infinity();CHECK(!valid(h,40));h=fist();h.reaction=Nan;CHECK(!valid(h,40));h=fist();h.reaction=-2;CHECK(valid(h,40));
    h=fist();h.pos[1]=std::numeric_limits<double>::infinity();CHECK(!valid(h,40));h=fist();h.pos[0]=1e9;CHECK(!valid(h,40));
    h=fist();h.normal[2]=Nan;CHECK(!valid(h,40));h=fist();h.impulse[3]=Nan;CHECK(!valid(h,40));h=fist();h.impulse[0]=1e9f;CHECK(!valid(h,40));
    h=fist();h.joint=39;CHECK(valid(h,40));h.joint=40;CHECK(!valid(h,40));h.joint=-2;CHECK(!valid(h,40));h.joint=0;CHECK(!valid(h,0));h.joint=-1;CHECK(valid(h,0));
    h=fist();h.attackId=0;CHECK(!valid(h,40));h.attackId=0x74;CHECK(!valid(h,40));h.attackId=0x195;CHECK(!valid(h,40));h.attackId=0x194;CHECK(valid(h,40));h.attackId=0xffff;CHECK(!valid(h,40));
    h=fist();h.source=0x200000;CHECK(!valid(h,40));h.source=NoSource;CHECK(valid(h,40));
}
void classes(){
    for(uint16_t id:{0x01,0x04,0x0d,0x1d,0x20,0x26,0x27,0x32,0x38,0x3e,0x41,0x48,0x4a,0x4e,0x104,0x105,0x106,0x10b,0x117,0x118,0x119,0x11a,0x11b,0x11c,0x11e,0x11f,0x120,0x123,0x124,0x126,0x15e})
        CHECK(classify(id)==Class::Replay&&replayable(id));
    for(uint16_t id:{0x1e,0x1f,0x102,0x103,0x157,0x158,0x159,0x15a,0x15b,0x15c,0x15d,0x17d,0x109,0x16f,0x170,0x1b7&0x194,0x11d,0x73,0x101})
        CHECK(classify(id)==Class::StateOnly&&!replayable(id)&&enumerated(id));
    for(uint16_t id:{0,0x74,0x100,0x195,0x1000,0xffff})CHECK(classify(id)==Class::Unknown&&!replayable(id)&&!enumerated(id));
    CHECK(classify(0x1e)!=Class::Replay&&classify(0x157)!=Class::Replay&&classify(0x15d)!=Class::Replay);
}
void wire(){
    MuleHit h=fist();auto n=toNative(h);
    CHECK(n.attackId==0x117&&n.joint==-1&&n.reaction==1.f&&n.conscious==30.f&&n.attackFlag==h.attackFlag&&n.posCm[0]==123456&&n.posCm[1]==-7725&&n.posCm[2]==550);
    CHECK(n.normal[0]==0&&n.normal[2]==32767&&std::fabs(n.impulseMag-5.f)<1e-5f&&n.impulse[0]==int16_t(std::lround(0.6*32767))&&n.impulse[1]==int16_t(std::lround(0.8*32767)));
    auto back=fromNative(n);
    CHECK(back.attackId==h.attackId&&back.joint==h.joint&&back.attackFlag==h.attackFlag&&std::fabs(back.pos[0]-1234.56)<0.006&&std::fabs(back.pos[1]+77.25)<0.006);
    CHECK(std::fabs(back.impulse[0]-3)<1e-3&&std::fabs(back.impulse[1]-4)<1e-3&&std::fabs(back.normal[2]-1)<1e-4&&back.source==NoSource&&back.eventId==0);
    CHECK(valid(back,40));
    MuleHit z=fist();z.impulse[0]=z.impulse[1]=z.impulse[2]=0;z.joint=300;auto zn=toNative(z);CHECK(zn.impulse[0]==0&&zn.impulseMag==0&&zn.joint==300);
    z.joint=100000;CHECK(toNative(z).joint==enemyhit::JointMax);z.joint=-5;CHECK(toNative(z).joint==-1);
    MuleHit far=fist();far.pos[0]=9e6;far.pos[2]=-9e6;auto fn=toNative(far);CHECK(fn.posCm[0]==900000000&&fn.posCm[2]==-900000000);
    // through enemyhit's container
    auto eh=toHit(h,0x1234);CHECK(enemyhit::valid(eh)&&eh.flags==enemyhit::FlagNative&&eh.life==12.5f&&eh.stamina==30.f&&eh.key==0x1234&&eh.native==n);
    MuleHit rope=fist();rope.attackId=0x15c;auto reh=toHit(rope,0x1234);CHECK((reh.flags&(enemyhit::FlagNative|enemyhit::FlagTied))==(enemyhit::FlagNative|enemyhit::FlagTied));
    MuleHit bola=fist();bola.attackId=0x1e;auto beh=toHit(bola,0x1234);CHECK((beh.flags&(enemyhit::FlagNative|enemyhit::FlagTied))==(enemyhit::FlagNative|enemyhit::FlagTied));
    // A rope that took no life or conscious is still a valid tied record (the send gate must pass it to the authority's gauge).
    MuleHit rope0=fist();rope0.attackId=0x15c;rope0.life=0;rope0.conscious=0;auto r0=toHit(rope0,0x1234);
    CHECK(enemyhit::valid(r0)&&r0.life==0.f&&r0.stamina==0.f&&(r0.flags&enemyhit::FlagTied));
    CHECK(directionOf(h)==int16_t(std::lround(std::atan2(4.0,3.0)*32767/3.14159265358979323846))&&eh.direction==directionOf(h));
    MuleHit still=fist();still.impulse[0]=still.impulse[1]=0;CHECK(directionOf(still)==0);
    mod::enemyact::Payload p;eh.seq=5;p.hits={eh};auto bytes=mod::enemyact::encodeAct(p);auto got=mod::enemyact::decodeAct(bytes.data(),bytes.size());
    CHECK(got&&got->hits.size()==1&&got->hits[0]==eh&&replayable(fromNative(got->hits[0].native).attackId));
    // a record far beyond the ranges is clamped into a valid hit
    MuleHit big=fist();big.life=9e9f;big.conscious=9e9f;auto bh=toHit(big,1);CHECK(bh.life==AmountMax&&bh.stamina==AmountMax&&enemyhit::valid(bh));
}
void received(){
    // what a sender puts in a hit comes back whole on the authority: the life amount too (it is not in the native part)
    const MuleHit sent=fist();const auto hit=toHit(sent,0x77);
    const MuleHit got=fromHit(hit);
    CHECK(got.life==sent.life&&got.conscious==sent.conscious&&got.attackId==sent.attackId&&got.joint==sent.joint&&valid(got,0));
    CHECK(fromNative(hit.native).life==0);   // the native part alone has none
    MuleHit big=sent;big.life=AmountMax;CHECK(fromHit(toHit(big,1)).life==AmountMax);
    enemyhit::Hit bad=hit;bad.life=-3;CHECK(!valid(fromHit(bad),0));   // a wire amount out of range does not validate
    bad.life=float(AmountMax)*2;CHECK(!valid(fromHit(bad),0));
}
void attribution(){
    CHECK(attribute(0x1234,0x1234)==Who::Local&&attribute(0x1235,0x1234)==Who::Other&&attribute(NoSource,0x1234)==Who::Unknown);
    CHECK(attribute(0x1234,0xffffffffu)==Who::Unknown&&attribute(0x1234,NoSource)==Who::Unknown);
    CHECK(attribute(0xffe01234u,0x1234)==Who::Local);   // only 21 bits are the actor
    CHECK(takes(Who::Local,-1)&&takes(Who::Local,1e9));
    CHECK(!takes(Who::Other,0)&&!takes(Who::Other,1));
    CHECK(takes(Who::Unknown,0)&&takes(Who::Unknown,60)&&!takes(Who::Unknown,60.5)&&!takes(Who::Unknown,-1)&&!takes(Who::Unknown,std::numeric_limits<double>::quiet_NaN()));
}
void watching(){
    Watch w;CHECK(w.role(5)==Role::None&&w.role(0)==Role::None);
    CHECK(w.set({{0x1000,Role::Puppet},{0x2000,Role::Mine}}));CHECK(w.role(0x1000)==Role::Puppet&&w.role(0x2000)==Role::Mine&&w.role(0x3000)==Role::None&&w.used()==2);
    CHECK(w.set({{0x2000,Role::Puppet}}));CHECK(w.role(0x1000)==Role::None&&w.role(0x2000)==Role::Puppet&&w.used()==1);   // replaced, not added
    CHECK(w.set({}));CHECK(w.role(0x2000)==Role::None&&w.used()==0);
    // a long session: far more entities than slots, a few at a time; the slots of gone ones are reused and every lookup stays right
    for(uint64_t round=0;round<400;++round){
        std::vector<std::pair<uint64_t,Role>> v;for(uint64_t k=0;k<5;++k)v.push_back({0x10000+(round*5+k)*0x230,k%2?Role::Mine:Role::Puppet});
        CHECK(w.set(v));for(uint64_t k=0;k<5;++k)CHECK(w.role(v[k].first)==v[k].second);
        if(round>0)CHECK(w.role(0x10000+((round-1)*5)*0x230)==Role::None);
        CHECK(w.used()==5);}
    // too many at once: the ones that fit are watched, false says so
    Watch f;std::vector<std::pair<uint64_t,Role>> many;for(uint64_t k=0;k<300;++k)many.push_back({0x1000+k*0x40,Role::Puppet});
    CHECK(!f.set(many)&&f.used()==Watch::Size);
    // a reader on another thread never sees an entity with a wrong role
    Watch t;std::atomic<bool> stop{false};std::atomic<int> bad{0};
    std::thread reader([&]{while(!stop.load()){const Role a=t.role(0x5000),b=t.role(0x6000);if(a==Role::Mine||b==Role::Puppet)++bad;}});
    for(int i=0;i<20000;++i){t.set({{0x5000,Role::Puppet},{0x6000,Role::Mine}});t.set({{0x5000+0x40000ull*uint64_t(i%7),Role::Puppet}});}
    stop=true;reader.join();CHECK(bad==0);
}
void allowing(){
    Allow a;CHECK(!a.allowed(5,0));
    a.grant(5,1500,1000);CHECK(a.allowed(5,1000)&&a.allowed(5,1499)&&!a.allowed(5,1500)&&!a.allowed(6,1000));
    a.grant(5,3000,2000);CHECK(a.allowed(5,2999)&&!a.allowed(5,3000));   // the same entity: its slot is renewed
    a.grant(6,3500,2000);CHECK(a.allowed(5,2500)&&a.allowed(6,2500));
    a.grant(7,0xfffffff0u,0xffffff00u);CHECK(a.allowed(7,0xffffff80u)&&!a.allowed(7,0xfffffff0u));   // the millisecond count wraps
    a.grant(8,10,0xfffffff8u);CHECK(a.allowed(8,0xfffffffcu)&&a.allowed(8,5)&&!a.allowed(8,10));
    for(uint64_t e=20;e<40;++e)a.grant(e,5000,4000);
    int n=0;
    for(uint64_t e=20;e<40;++e)n+=a.allowed(e,4100);
    CHECK(n==int(Allow::Size)&&a.allowed(39,4100));   // eight at a time at most
}
Captured cap(uint32_t event){Captured c;c.hit=fist();c.hit.eventId=event;c.entity=0x9000+event;c.role=Role::Puppet;c.who=Who::Local;c.atMs=event;return c;}
void ringing(){
    Ring r;std::vector<Captured> out;CHECK(r.drain(out)==0);
    for(uint32_t i=0;i<10;++i)r.push(cap(i));
    CHECK(r.drain(out)==10&&out.size()==10&&r.dropped()==0);for(uint32_t i=0;i<10;++i)CHECK(out[i].hit.eventId==i&&out[i].entity==0x9000+i);
    CHECK(r.drain(out)==0);
    // overflow: the oldest 64 are kept, what does not fit is counted as dropped
    out.clear();for(uint32_t i=0;i<100;++i)r.push(cap(1000+i));
    CHECK(r.drain(out)==Ring::Size&&r.dropped()==36&&out.front().hit.eventId==1000&&out.back().hit.eventId==1063&&r.pushed()==10+Ring::Size);
    out.clear();
    for(uint32_t i=0;i<Ring::Size;++i)r.push(cap(2000+i));   // drained: the slots are free again, over several laps
    CHECK(r.drain(out)==Ring::Size&&r.dropped()==36&&out.front().hit.eventId==2000);   // exactly full: nothing lost
    for(int lap=0;lap<5;++lap){out.clear();for(uint32_t i=0;i<Ring::Size/2;++i)r.push(cap(3000+i));CHECK(r.drain(out)==Ring::Size/2&&out.back().hit.eventId==3000+Ring::Size/2-1);}
    // several producers and a consumer: every record that arrives is whole (each slot is owned by one writer at a time), order is
    // kept per producer, and every push is either taken or counted as dropped
    Ring q;std::atomic<bool> go{false};constexpr uint32_t PerThread=20000;constexpr int Threads=4;std::atomic<int> done{0};
    std::vector<std::thread> ts;
    for(int t=0;t<Threads;++t)ts.emplace_back([&,t]{while(!go.load()){}for(uint32_t i=0;i<PerThread;++i){Captured c=cap(0);c.hit.eventId=uint32_t(t)<<24|i;c.hit.joint=int32_t(i);c.entity=uint64_t(t)<<32|i;c.atMs=i^0x5a5a5a5au;q.push(c);}++done;});
    std::vector<Captured> seen;uint64_t torn=0;go=true;
    auto check=[&]{for(const auto& c:seen){const uint32_t t=c.hit.eventId>>24,i=c.hit.eventId&0xffffff;if(c.entity!=(uint64_t(t)<<32|i)||c.hit.joint!=int32_t(i)||c.atMs!=(i^0x5a5a5a5au))++torn;}seen.clear();};
    uint64_t got=0;std::vector<uint32_t> last(Threads,0);bool order=true;std::vector<bool> any(Threads,false);
    while(done<Threads){std::vector<Captured> b;got+=q.drain(b);for(const auto& c:b){const uint32_t t=c.hit.eventId>>24,i=c.hit.eventId&0xffffff;if(t<unsigned(Threads)){if(any[t]&&i<=last[t])order=false;last[t]=i;any[t]=true;}}seen=b;check();}
    for(auto& t:ts)t.join();
    {std::vector<Captured> b;got+=q.drain(b);seen=b;check();}
    CHECK(torn==0&&order&&got==q.pushed()&&got+q.dropped()==uint64_t(Threads)*PerThread&&got>0);
    // a slow consumer: the producers fill the queue, nothing is overwritten while it is unread
    Ring slow;std::vector<std::thread> ps;for(int t=0;t<Threads;++t)ps.emplace_back([&,t]{for(uint32_t i=0;i<1000;++i){Captured c=cap(0);c.hit.eventId=uint32_t(t)<<24|i;c.entity=uint64_t(t)<<32|i;slow.push(c);}});
    for(auto& t:ps)t.join();
    std::vector<Captured> all;slow.drain(all);bool whole=all.size()==Ring::Size&&slow.dropped()==4000-Ring::Size;
    for(const auto& c:all)whole=whole&&c.entity==(uint64_t(c.hit.eventId>>24)<<32|(c.hit.eventId&0xffffff));
    CHECK(whole);
}
// Watch and Allow: one entity's role or deadline is never read with another's, though the slot is reused at full speed.
size_t slotOf(uint64_t e){return size_t((e>>4)*0x9e3779b97f4a7c15ULL>>54)%Watch::Size;}
void pairs(){
    uint64_t e1=0x10000,e2=0x20000;while(slotOf(e2)!=slotOf(e1))e2+=0x10;   // two entities that start at the same slot
    Watch w;std::atomic<bool> stop{false};std::atomic<int> bad{0};
    std::thread reader([&]{while(!stop.load()){if(w.role(e1)==Role::Mine||w.role(e2)==Role::Puppet)++bad;}});
    for(int i=0;i<3000&&!bad;++i){w.set({{e1,Role::Puppet}});w.set({{e2,Role::Mine}});}
    stop=true;reader.join();CHECK(bad==0);
    // the deadlines: E1's is always past, E2's always ahead of the time the reader uses, in the same slot
    Allow a;std::atomic<uint32_t> now{1000000};std::atomic<bool> halt{false};std::atomic<int> wrong{0};
    std::thread rd([&]{while(!halt.load()){if(a.allowed(0x111000,now.load()))++wrong;}});
    for(int i=0;i<3000&&!wrong;++i){const uint32_t t=now.load()+1000;now=t;a.grant(0x111000,1,t);a.grant(0x222000,t+500,t);}
    halt=true;rd.join();CHECK(wrong==0);
}
// What the wraps do with the game's calls.
constexpr uint32_t Porter=0x1234,Now=100000;
void gating(){
    Gate g;const uint64_t P=0x7000,M=0x8000,X=0x9000;uint8_t rec[RecordBytes];
    g.watch.set({{P,Role::Puppet},{M,Role::Mine}});
    MuleHit h=fist();build(h,rec);
    // a puppet: rejected, the local porter's blow copied (only when the game would have accepted it)
    CHECK(g.reject(P,rec,0,Porter,Now)==1);std::vector<Captured> out;CHECK(g.ring.drain(out)==1&&out[0].entity==P&&out[0].role==Role::Puppet&&out[0].who==Who::Local&&out[0].hit==h&&out[0].atMs==Now);
    CHECK(g.stats.captured==1&&g.stats.rejected==1);
    // the same event again (the game calls the predicate again): one copy
    out.clear();CHECK(g.reject(P,rec,0,Porter,Now+1)==1&&g.ring.drain(out)==0&&g.stats.duplicates==1);
    // another event, another joint
    h.eventId=78;build(h,rec);out.clear();CHECK(g.reject(P,rec,0,Porter,Now+2)==1&&g.ring.drain(out)==1);
    h.joint=3;build(h,rec);out.clear();CHECK(g.reject(P,rec,0,Porter,Now+3)==1&&g.ring.drain(out)==1);
    // the game would have refused it: rejected still, not copied
    h.eventId=79;build(h,rec);out.clear();CHECK(g.reject(P,rec,1,Porter,Now+4)==1&&g.ring.drain(out)==0);
    // someone else's blow (another actor): rejected, not copied
    h.eventId=80;h.source=0x4321;build(h,rec);out.clear();CHECK(g.reject(P,rec,0,Porter,Now+5)==1&&g.ring.drain(out)==0&&g.stats.foreign==1);
    // no source: copied as unknown (the glue decides by distance); and with the porter's id not learned
    h.eventId=81;h.source=NoSource;build(h,rec);out.clear();CHECK(g.reject(P,rec,0,Porter,Now+6)==1&&g.ring.drain(out)==1&&out[0].who==Who::Unknown);
    h.eventId=82;h.source=0x1234;build(h,rec);out.clear();CHECK(g.reject(P,rec,0,0xffffffffu,Now+7)==1&&g.ring.drain(out)==1&&out[0].who==Who::Unknown);
    // an allowed own write passes with the game's own answer, whichever it is
    g.allow.grant(P,Now+500,Now);h.eventId=83;h.source=Porter;build(h,rec);out.clear();
    CHECK(g.reject(P,rec,0,Porter,Now+10)==0&&g.reject(P,rec,1,Porter,Now+11)==1&&g.ring.drain(out)==0&&g.stats.passed==2);
    CHECK(g.reject(P,rec,0,Porter,Now+600)==1);   // the window is over
    out.clear();CHECK(g.ring.drain(out)==1);out.clear();
    // an awake copy: the game's answer, never rejected, copied by the builder for the threat table
    CHECK(g.reject(M,rec,0,Porter,Now)==0&&g.reject(M,rec,1,Porter,Now)==1);out.clear();CHECK(g.ring.drain(out)==0);
    g.built(M,rec,Porter,Now+20);CHECK(g.ring.drain(out)==1&&out[0].role==Role::Mine&&out[0].who==Who::Local&&out[0].entity==M&&g.stats.mine==1);
    // Exact serials a local DamageInfo apply injected (EchoSerials) are suppressed as echoes on both Mine and Puppet. A genuine
    // native event id that merely shares a synthetic prefix is not suppressed.
    g.echo.note(0x5c000001u);
    h.eventId=0x5c000001u;build(h,rec);out.clear();
    g.built(M,rec,Porter,Now+620);CHECK(g.ring.drain(out)==0&&g.stats.mine==1&&g.stats.echoes==1);
    CHECK(g.reject(P,rec,0,Porter,Now+621)==1&&g.ring.drain(out)==0&&g.stats.echoes==2);
    h.eventId=0x5c000002u;build(h,rec);out.clear();   // same prefix, never injected: a real record
    g.built(M,rec,Porter,Now+622);CHECK(g.ring.drain(out)==1&&out[0].role==Role::Mine&&g.stats.echoes==2);
    h=fist();build(h,rec);
    g.built(P,rec,Porter,Now+21);out.clear();CHECK(g.ring.drain(out)==0);   // a puppet's record is taken at the predicate, not at the builder
    // an entity that is not watched: untouched
    CHECK(g.reject(X,rec,0,Porter,Now)==0&&g.reject(X,rec,1,Porter,Now)==1&&g.reject(0,rec,0,Porter,Now)==0);g.built(X,rec,Porter,Now);g.built(0,rec,Porter,Now);out.clear();CHECK(g.ring.drain(out)==0);
    // swings: a puppet's modes are silent, an awake copy's and others' are not
    CHECK(g.silence(P)&&!g.silence(M)&&!g.silence(X)&&!g.silence(0));
    // when the watch changes the rejection follows
    g.watch.set({});CHECK(g.reject(P,rec,0,Porter,Now+700)==0&&!g.silence(P));
}
// Reads of a fake image.
struct Image {
    std::map<uint64_t,uint8_t> m;
    void put(uint64_t a,const uint8_t* b,size_t n){for(size_t i=0;i<n;++i)m[a+i]=b[i];}
    void put64(uint64_t a,uint64_t v){put(a,reinterpret_cast<const uint8_t*>(&v),8);}
    bool read(uint64_t a,void* out,size_t n) const {for(size_t i=0;i<n;++i){auto it=m.find(a+i);if(it==m.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}return true;}
};
Image pinned(uint64_t base){Image im;for(const auto& p:Pins)for(size_t i=0;i<p.bytes.size();++i)im.m[base+p.rva+i]=uint8_t(p.bytes[i]);for(const auto& s:Slots)im.put64(base+s.vtable+s.offset,base+s.fn);return im;}
// The image as the runtime's sampler reads it, with its code section (codepins.h: a pin must lie in executable code).
mod::discovery::Sampler sampler(const Image& im,uint64_t base,uint64_t code=0x3b00000){
    mod::discovery::Sampler s([&im](uint64_t a,void* o,size_t n){return im.read(a,o,n);},base);s.sections.push_back({base,code,true});return s;}
void pins(){
    const uint64_t base=0x140000000ull;
    Image im=pinned(base);CHECK(check(sampler(im,base)).empty());
    for(const auto& p:Pins){Image bad=im;for(size_t i:{size_t(0),p.bytes.size()-1}){bad=im;bad.m[base+p.rva+i]^=1;CHECK(!check(sampler(bad,base)).empty());}}   // first and last byte of each pin
    for(const auto& s:Slots){Image bad=im;bad.put64(base+s.vtable+s.offset,base+s.fn+0x10);CHECK(!check(sampler(bad,base)).empty());}
    Image gone=im;gone.m.erase(base+Pins[2].rva+3);CHECK(!check(sampler(gone,base)).empty());
    Image noslot=im;noslot.m.erase(base+Slots[4].vtable+Slots[4].offset);CHECK(!check(sampler(noslot,base)).empty());
    CHECK(!check(sampler(im,base,0x2af0000)).empty());   // the pins outside the code section: refused
    // the table is the research's, byte for byte (docs: research/mule-hits.md "Byte checks"; the throw event is from the disassembly)
    CHECK(Pins.size()==8);
    CHECK(Pins[0].rva==0x2af89f0&&Pins[0].bytes.size()==13&&Pins[0].bytes[0]==0x40&&Pins[0].bytes[12]==0x28);
    CHECK(Pins[1].rva==0x2afd7a0&&Pins[1].bytes[0]==0x48&&Pins[1].bytes[9]==0x30);
    CHECK(Pins[2].rva==0x2af1660&&Pins[2].bytes.size()==14&&Pins[2].bytes[13]==0x08);
    CHECK(Pins[5].rva==0x2b459b0&&Pins[5].bytes[2]==0xc7&&Pins[5].bytes[12]==0xc3);
    CHECK(Slots[0].offset==0xa8&&Slots[1].offset==0x158&&Slots[0].vtable==0x3db9d28&&Slots[2].vtable==0x3dba370&&Slots[4].vtable==0x3dba310);
    for(const auto& p:Pins)CHECK(!p.bytes.empty()&&p.bytes.size()<=16&&p.name&&*p.name&&std::none_of(p.bytes.begin(),p.bytes.end(),[](int16_t b){return b<0;}));
}
}
int main(){
    layout();validation();classes();wire();received();attribution();watching();allowing();ringing();pairs();gating();pins();
    if(failures){std::fprintf(stderr,"mulehit test: %d failure(s)\n",failures);return 1;}
    std::puts("mulehit: all checks passed");return 0;
}
