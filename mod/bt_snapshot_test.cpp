#include "bt_snapshot.h"
#include "enemyhit.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <stdexcept>
using namespace mod::bt_snapshot;
namespace {
int failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"bt snapshot line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
constexpr uint64_t Key=mod::bt_identity::KeyBit|123;
constexpr float Pi=3.14159265358979323846f;
template<class F> bool throws(F f){try{f();}catch(const std::invalid_argument&){return true;}return false;}
State state(uint64_t key=Key,uint32_t t=1000){State s;s.key=key;s.t=t;s.heading=0.4f;s.phase={0.1f,0.2f,0.3f};s.children=3;s.action=65535;return s;}
void wire(){
    auto s=state();s.cm={-100000,345,1200};s.epoch=254;s.seq=65535;
    for(unsigned kind=1;kind<=5;++kind){s.kind=mod::bt_identity::Kind(kind);auto bytes=encode({s});CHECK(bytes.size()==HeaderBytes+EntryBytes);
        auto d=decode(bytes.data(),bytes.size());CHECK(d&&d->size()==1);
        if(d){const auto& r=d->front();CHECK(r.key==s.key&&r.cm==s.cm&&r.seq==s.seq&&r.t==s.t&&r.epoch==s.epoch);
            CHECK(r.layout==s.layout&&r.kind==s.kind&&r.action==s.action&&r.children==s.children&&r.phase==s.phase);
            CHECK(std::fabs(r.heading-s.heading)<0.0001);}
        for(size_t n=0;n<bytes.size();++n)CHECK(!decode(bytes.data(),n));
        bytes.push_back(0);CHECK(!decode(bytes.data(),bytes.size()));
    }
    CHECK(!decode(nullptr,100));CHECK(throws([]{encode({});}));CHECK(throws([&]{encode({s,s});}));
    auto bad=s;bad.key|=uint64_t(1)<<50;CHECK(!valid(bad));
    bad=s;bad.layout=2;CHECK(!valid(bad));bad=s;bad.kind=mod::bt_identity::Kind(6);CHECK(!valid(bad));
    bad=s;bad.phase[0]=std::numeric_limits<float>::quiet_NaN();CHECK(!valid(bad));
    bad=s;bad.phase[1]=1;CHECK(!valid(bad));bad=s;bad.heading=Pi+0.1f;CHECK(!valid(bad));
    bad=s;bad.cm[0]=PositionMaxCm+1;CHECK(!valid(bad));bad=s;bad.children=8;CHECK(!valid(bad));
    bad=s;bad.visibility=4;CHECK(!valid(bad));bad=s;bad.alert=4;CHECK(!valid(bad));
    // Two same keys in bytes are malformed even if individually valid.
    auto bytes=encode({s});auto duplicate=bytes;duplicate[1]=2;duplicate.insert(duplicate.end(),bytes.begin()+2,bytes.end());
    CHECK(!decode(duplicate.data(),duplicate.size()));
    auto malformed=bytes;malformed[10]=2;CHECK(!decode(malformed.data(),malformed.size()));   // layout byte
    malformed=bytes;malformed[29]=0;malformed[30]=128;CHECK(!decode(malformed.data(),malformed.size()));   // -32768 heading
    // Random bytes and single-byte corruptions: every accepted list round-trips canonically and remains bounded.
    std::mt19937 rng(91);
    for(unsigned i=0;i<20000;++i){
        std::vector<uint8_t> fuzz;if(i%2){fuzz=bytes;fuzz[rng()%fuzz.size()]=uint8_t(rng());}
        else {fuzz.resize(rng()%1000);for(auto& c:fuzz)c=uint8_t(rng());}
        auto d=decode(fuzz.data(),fuzz.size());if(d){CHECK(d->size()<=EntriesMax);auto canonical=encode(*d);CHECK(canonical==fuzz);}
    }
}
void budget(){
    Encoder e;auto s=state();auto far=state(Key+1);CHECK(e.offer(far,200));CHECK(e.offer(s,0));
    // Closer one wins even though it has the larger map key.
    e.forget(Key);e.forget(Key+1);s.key=Key+1;far.key=Key;CHECK(e.offer(far,200));CHECK(e.offer(s,0));
    auto b=e.build(HeaderBytes+EntryBytes,100);auto d=decode(b.data(),b.size());CHECK(d&&d->front().key==s.key);
    CHECK(e.build(HeaderBytes+EntryBytes-1,101).empty());
    // Full repeated states recover an entirely lost first payload, and far members eventually get a turn.
    auto second=e.build(HeaderBytes+EntryBytes,150);d=decode(second.data(),second.size());CHECK(d&&d->front().key==far.key);
    bool nearSeen=false,farSeen=false;
    for(uint64_t n=200;n<1500;n+=50){auto packet=e.build(HeaderBytes+EntryBytes,n);CHECK(packet.size()<=HeaderBytes+EntryBytes);
        d=decode(packet.data(),packet.size());CHECK(d);if(d){nearSeen|=d->front().key==s.key;farSeen|=d->front().key==far.key;}}
    CHECK(nearSeen&&farSeen);
    auto bad=s;bad.phase[0]=-1;CHECK(!e.offer(bad,0));CHECK(!e.offer(s,-1));CHECK(!e.offer(s,std::numeric_limits<double>::infinity()));
    for(size_t cap=0;cap<900;++cap){auto packet=e.build(cap,2000+cap*50);CHECK(packet.empty()||packet.size()<=cap);}
}
void playback(){
    mod::authority::Table auth;auth.track(Key,10,0);Player p;
    auto a=state(Key,1000);a.seq=65535;a.cm={0,0,0};a.heading=Pi-0.1f;a.phase={0.95f,0,0};
    auto b=a;b.seq=0;b.t=1100;b.cm[0]=100;b.heading=-Pi+0.1f;b.phase[0]=0.05f;b.action=5;
    p.hear(10,{a},auth,5000);p.hear(10,{b},auth,5100);
    auto f=p.sample(Key,auth,5150);CHECK(f);if(f){CHECK(f->shownAt==1030);CHECK(std::fabs(f->cm[0]-30)<0.01);
        CHECK(std::fabs(std::fabs(f->heading)-Pi)<0.05);CHECK(f->phase[0]>0.97f);CHECK(f->discrete.action==a.action);}
    p.hear(10,{b},auth,5200);p.hear(10,{a},auth,5250);CHECK(p.rejected==2);   // duplicate and reordered
    CHECK(!p.sample(Key,auth,5501));   // old duplicates did not refresh
    // A stale epoch, a different sender and a changed kind cannot replace a stream.
    auto c=b;c.seq=1;c.t=1200;c.epoch=1;p.hear(10,{c},auth,5200);p.hear(20,{c},auth,5200);
    CHECK(p.rejected==4);c.epoch=0;c.kind=mod::bt_identity::Kind::Whale;p.hear(10,{c},auth,5200);CHECK(p.rejected==5);
    auth.heard(Key,20,1,5200);CHECK(!p.sample(Key,auth,5200));c.kind=a.kind;c.epoch=1;
    p.hear(10,{c},auth,5200);p.hear(20,{c},auth,5200);CHECK(p.sample(Key,auth,5200));
    p.hear(10,{a},auth,5201);CHECK(p.sample(Key,auth,5201)->discrete.epoch==1);
    // u32 time wrap and u16 sequence wrap each advance, with a constant remote clock skew.
    Player wrap;mod::authority::Table other;other.track(Key,10,0);a=state(Key,0xfffffff0u);a.seq=65535;
    b=a;b.seq=0;b.t=84;b.cm[0]=100;
    wrap.hear(10,{a},other,1000);wrap.hear(10,{b},other,1100);f=wrap.sample(Key,other,1150);
    CHECK(f&&std::fabs(f->cm[0]-30)<0.01);
    // Deterministic 30% loss, duplicates and delayed old packets. Latest full state always repairs the display.
    Player lossy;Encoder enc;std::vector<State> old;
    for(uint64_t n=0;n<=3000;n+=50){auto s=state(Key,uint32_t(n));s.cm[0]=int32_t(n);enc.offer(s,5);
        auto packet=enc.build(500,n);auto d=decode(packet.data(),packet.size());CHECK(d);
        if(d&&n%500>=150){lossy.hear(10,*d,other,10000+n);lossy.hear(10,*d,other,10000+n);}
        if(!old.empty())lossy.hear(10,old,other,10000+n);
        if(d)old=*d;
    }
    auto s=state(Key,3050);s.cm[0]=3050;enc.offer(s,5);auto packet=enc.build(500,3050);auto d=decode(packet.data(),packet.size());
    if(d)lossy.hear(10,*d,other,13050);
    f=lossy.sample(Key,other,13100);CHECK(f&&f->cm[0]>=2900&&f->cm[0]<=3050);
}
void container(){
    namespace act=mod::enemyact;
    act::Payload p;p.btStates=encode({state()});p.says.push_back({Key});p.able=1;p.poses={1,2,3};
    size_t room=act::btStateRoom(p,500);CHECK(room==500-1-4-18-3);   // magic, Able, Conditions, BT header
    auto wire=act::encodeAct(p,500);auto d=act::decodeAct(wire.data(),wire.size());CHECK(d&&d->btStates==p.btStates&&d->poses==p.poses);
    std::vector<uint8_t> ids;for(size_t i=1;i<wire.size();){ids.push_back(wire[i]);i+=3+wire[i+1]+256*wire[i+2];}
    CHECK((ids==std::vector<uint8_t>{act::SectionAble,act::SectionConditions,act::SectionBtStates,act::SectionPoses}));
    p.anim.clear();p.poses.clear();size_t exact=1+4+18+3+p.btStates.size();wire=act::encodeAct(p,exact);CHECK(wire.size()==exact);
    wire=act::encodeAct(p,exact-1);CHECK(wire.size()<=exact-1);d=act::decodeAct(wire.data(),wire.size());CHECK(d&&d->btStates.empty());
    // Known section repeated or empty is malformed; an older decoder treats id 7 exactly like any unknown section.
    p.says.clear();p.able=-1;wire=act::encodeAct(p);auto two=wire;two.insert(two.end(),wire.begin()+1,wire.end());
    CHECK(!act::decodeAct(two.data(),two.size()));
    auto future=wire;future[1]=200;d=act::decodeAct(future.data(),future.size());CHECK(d&&d->btStates.empty());
    std::vector<uint8_t> empty{act::Magic,act::SectionBtStates,0,0};CHECK(!act::decodeAct(empty.data(),empty.size()));
    CHECK(act::poseRoom(p,500)==500-wire.size()-3);CHECK(act::btStateRoom(p,500)==496);
    // BT state has priority over animation even when they cannot both fit.
    mod::enemyanim::Sample anim;anim.key=Key;anim.layout=1;anim.records=1;p.anim={anim};
    wire=act::encodeAct(p,1+3+p.btStates.size());d=act::decodeAct(wire.data(),wire.size());CHECK(d&&d->btStates==p.btStates&&d->anim.empty());
}
}
int main(){wire();budget();playback();container();std::printf("bt snapshot: %s\n",failures?"FAILED":"passed");return failures?1:0;}
