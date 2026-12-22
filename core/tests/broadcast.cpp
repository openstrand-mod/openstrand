// The broadcast envelope (broadcast.h) and the player's side of it (broadcast_client.h): the layout byte for byte, every
// message through the wire and back, every malformed datagram refused whole; then a Client driven by hand-made server
// messages: the server's clock, the roster, entries in and out of order, strangers, impossible motion and teleports,
// versioned state with gaps repaired, what it publishes, and interpolation on the server's clock over a lossy, jittery
// link at the full rate and at the rate the server keeps for far players.
#include "../broadcast_client.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#define TEST_LABEL "broadcast"
#include "../../common/test_support.h"
using namespace ds;
using namespace ds::broadcast;
using WireError=ds::relay::Error;
template<class F> static bool throws(F f){try{f();}catch(const std::invalid_argument&){return true;}return false;}
static WireError parseBuffer(const Buffer& b,Message& m){return parse(b.data(),b.size(),m);}
static WireError parseBuffer(const Buffer& b){Message m;return parseBuffer(b,m);}
static uint64_t get(const Buffer& b,size_t at,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;++i)v|=uint64_t(b[at+i])<<(8*i);return v;}
static BuildId buildOf(uint8_t seed){BuildId b{};for(size_t i=0;i<b.size();++i)b[i]=uint8_t(seed+i);return b;}
static ds::State walker(double x,double z=0){ds::State s;s.position={x,1.5,z};s.velocity={1,0,0};s.yaw=0.5;s.action=3;s.phase=0.25;s.flags=Sprint;return s;}
static Presence blockOf(const ds::State& s){Packet q;q.kind=ds::Kind::Presence;q.state=s;auto b=ds::encode(q);return presenceOf(b.data());}
static Hello sampleHello(){
    Hello h;h.base.id=0x1122334455667788ull;h.base.token="group";h.base.nickname="Sam";h.base.sequence=7;h.base.stream=3;h.base.ack=9;h.base.area=42;
    h.base.havePosition=true;h.base.position={12.5,-3,100};h.game=13300582;h.build=buildOf(0xa0);h.t0=123456789;return h;}

static void wire(){
    {   // HELLO: version 1's 112 bytes with 2 in the version field, then the build and the clock.
        auto h=sampleHello();auto b=encode(h);CHECK(b.size()==HelloSize&&HelloSize==140);
        CHECK(!std::memcmp(b.data(),"DSR1",4)&&b[4]==2&&b[5]==0&&b[6]==1&&b[7]==0);
        auto v1=relay::encode(h.base);CHECK(std::equal(v1.begin()+6,v1.end(),b.begin()+6));
        CHECK(get(b,112,4)==13300582&&b[116]==0xa0&&b[131]==0xaf&&get(b,132,8)==123456789);
        Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::Hello&&m.hello.base.id==h.base.id&&m.hello.base.token=="group"&&m.hello.base.nickname=="Sam");
        CHECK(m.hello.base.area==42&&m.hello.base.havePosition&&m.hello.base.position[2]==100&&m.hello.game==13300582&&m.hello.build==h.build&&m.hello.t0==123456789);
        // Version 1's parser refuses it, and this one refuses version 1's.
        relay::Message m1;CHECK(relay::parse(b.data(),b.size(),m1)==WireError::Version);
        CHECK(parse(v1.data(),v1.size(),m)==WireError::Version);
        auto as1=b;as1[4]=1;CHECK(parseBuffer(as1)==WireError::Version);as1[4]=3;CHECK(parseBuffer(as1)==WireError::Version);
        CHECK(versionOf(b.data(),b.size())==2&&versionOf(v1.data(),v1.size())==1&&versionOf(b.data(),3)==0);
        // Byte 65, reserved in version 1: who the player wants to be shown. 0 (everyone) is the HELLO of before.
        CHECK(b[65]==0&&m.hello.show==Show::Everyone);
        for(auto show:{Show::Friends,Show::Nobody}){
            h.show=show;auto c=encode(h);CHECK(c[65]==uint8_t(show)&&std::equal(c.begin(),c.begin()+65,b.begin())&&std::equal(c.begin()+66,c.end(),b.begin()+66));
            CHECK(parseBuffer(c,m)==WireError::None&&m.hello.show==show&&m.hello.base.nickname=="Sam"&&m.hello.base.area==42&&m.hello.t0==123456789);}
        for(uint8_t bad:{3,4,255}){auto c=b;c[65]=bad;CHECK(parseBuffer(c)==WireError::Range);}
        {auto c=b;c[66]=1;CHECK(parseBuffer(c)==WireError::Reserved);}   // the other reserved bytes stay reserved
        h.show=Show(3);CHECK(throws([&]{encode(h);}));
    }
    {   // WELCOME.
        Welcome w;w.base.id=5;w.base.sequence=11;w.base.stream=99;w.base.enterMetres=150;w.base.leaveMetres=200;w.base.timeoutSeconds=10;w.base.nearby=3;
        w.t0=1000;w.serverTime=0x123456789aull;w.versions={1,2,0,0xffffffffu};w.fullMetres=30;w.animationMetres=50;w.intervalMs=200;w.otherBuild=4;w.budget=1200;
        auto b=encode(w);CHECK(b.size()==WelcomeSize&&WelcomeSize==76&&b[4]==2&&b[6]==2);
        CHECK(get(b,32,8)==1000&&get(b,40,8)==0x123456789aull&&get(b,48,4)==1&&get(b,52,4)==2&&get(b,60,4)==0xffffffffu&&get(b,64,2)==30&&get(b,66,2)==50&&get(b,68,2)==200&&get(b,70,2)==4&&get(b,72,2)==1200);
        Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::Welcome&&m.welcome.base.stream==99&&m.welcome.base.nearby==3&&m.welcome.serverTime==w.serverTime&&m.welcome.versions==w.versions&&m.welcome.budget==1200);
        auto r=b;r[74]=1;CHECK(parseBuffer(r)==WireError::Reserved);
    }
    {   // REFUSED, with the new reason.
        Refused r;r.id=6;r.sequence=12;r.reason=Refusal::Build;auto b=encode(r);
        Message m;CHECK(b.size()==RefusedSize&&b[20]==3&&parseBuffer(b,m)==WireError::None&&m.refused.reason==Refusal::Build&&m.refused.sequence==12);
        b[20]=4;CHECK(parseBuffer(b)==WireError::Range);b[20]=0;CHECK(parseBuffer(b)==WireError::Range);
    }
    {   // ROSTER and BYE: version 1's.
        relay::Roster o;o.stream=4;o.first=100;o.events={{true,8,"Ann"},{false,9,""}};auto b=encodeRoster(o);
        Message m;CHECK(b[4]==2&&parseBuffer(b,m)==WireError::None&&m.type==Type::Roster&&m.roster.first==100&&m.roster.events.size()==2&&m.roster.events[0].nickname=="Ann");
        relay::Bye y;y.id=13;y.token="t";b=encodeBye(y);CHECK(b.size()==ByeSize&&b[6]==10&&parseBuffer(b,m)==WireError::None&&m.type==Type::Bye&&m.bye.id==13);
    }
    Presence block=blockOf(walker(12.34));
    std::vector<uint8_t> animation=encodeAnimationPayload([]{Animation a;a.held[0]=1;a.rose[2]=4;a.floats[5]=0.5f;return a;}());
    {   // PUBLISH: presence and animation, either alone.
        Update u;u.player=77;u.sequence=0xfffffffeu;u.stamp=5000;u.parts=HasPresence|HasAnimation;u.presence=block.data();u.animation=animation.data();u.animationSize=animation.size();
        auto b=encodePublish(u);CHECK(b.size()==PublishHeader+PresenceBytes+animation.size()&&b[6]==5);
        CHECK(get(b,8,8)==77&&get(b,16,4)==0xfffffffeu&&b[20]==3&&b[21]==0&&get(b,22,2)==animation.size()&&get(b,24,8)==5000);
        CHECK(!std::memcmp(b.data()+32,block.data(),PresenceBytes)&&!std::memcmp(b.data()+84,animation.data(),animation.size()));
        Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::Publish&&m.publish.player==77&&m.publish.parts==3&&m.publish.presence==b.data()+32&&m.publish.animationSize==animation.size());
        u.parts=HasPresence;u.animationSize=0;CHECK(parseBuffer(encodePublish(u),m)==WireError::None&&m.publish.animation==nullptr);
        u.parts=HasAnimation;u.animationSize=animation.size();b=encodePublish(u);CHECK(b.size()==PublishHeader+animation.size()&&parseBuffer(b,m)==WireError::None&&m.publish.presence==nullptr);
        u.parts=0;CHECK(throws([&]{encodePublish(u);}));u.parts=4|HasPresence;CHECK(throws([&]{encodePublish(u);}));
        u.parts=HasAnimation;u.animationSize=0;CHECK(throws([&]{encodePublish(u);}));
        u.parts=HasPresence|HasAnimation;b=encodePublish({77,1,5000,3,0,block.data(),animation.data(),animation.size()});
        auto v=b;v[20]=0;CHECK(parseBuffer(v)!=WireError::None);v=b;v[20]=7;CHECK(parseBuffer(v)==WireError::Reserved);v=b;v[21]=1;CHECK(parseBuffer(v)==WireError::Reserved);
        v=b;v[22]=uint8_t(animation.size()+1);CHECK(parseBuffer(v)==WireError::Length);v=b;v[22]=0;v[23]=0;CHECK(parseBuffer(v)!=WireError::None);
        v=b;std::fill(v.begin()+8,v.begin()+16,uint8_t(0));CHECK(parseBuffer(v)==WireError::Range);
        v=b;v[84]=33;CHECK(parseBuffer(v)==WireError::Range);   // more bool bytes than the core has
        v=b;v[31]=0x40;CHECK(parseBuffer(v)==WireError::Range);  // a stamp past 2^53
    }
    {   // FRAME: entries packed back to back, the count and the server's time at the front.
        Buffer b;beginFrame(b);
        Update a;a.player=1;a.sequence=10;a.stamp=900;a.parts=HasPresence;a.presence=block.data();a.generation=7;
        Update c;c.player=2;c.sequence=20;c.stamp=901;c.parts=HasPresence|HasAnimation;c.presence=block.data();c.animation=animation.data();c.animationSize=animation.size();
        Update d;d.player=3;d.sequence=30;d.stamp=902;d.parts=HasAnimation;d.animation=animation.data();d.animationSize=animation.size();
        appendEntry(b,a);appendEntry(b,c);appendEntry(b,d);finishFrame(b,4242);
        CHECK(b.size()==FrameHeader+3*EntryHeader+2*PresenceBytes+2*animation.size()&&b[6]==6&&get(b,8,8)==4242&&b[16]==3);
        CHECK(get(b,20,8)==1&&get(b,28,4)==10&&get(b,32,8)==900&&b[40]==1&&get(b,42,2)==0&&get(b,44,2)==7&&get(b,46,2)==0);
        Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::Frame&&m.frame.serverTime==4242&&m.frame.entries.size()==3);
        CHECK(m.frame.entries[0].generation==7&&m.frame.entries[1].animationSize==animation.size()&&m.frame.entries[2].presence==nullptr&&m.frame.entries[2].player==3);
        CHECK(!std::memcmp(m.frame.entries[1].presence,block.data(),PresenceBytes)&&!std::memcmp(m.frame.entries[2].animation,animation.data(),animation.size()));
        auto v=b;v.push_back(0);CHECK(parseBuffer(v)==WireError::Length);   // a byte after the last entry
        v=b;v[16]=4;CHECK(parseBuffer(v)==WireError::Length);v=b;v[16]=0;CHECK(parseBuffer(v)==WireError::Range);v=b;v[17]=1;CHECK(parseBuffer(v)==WireError::Reserved);
        v=b;v[46]=1;CHECK(parseBuffer(v)==WireError::Reserved);v=b;std::fill(v.begin()+20,v.begin()+28,uint8_t(0));CHECK(parseBuffer(v)==WireError::Range);
        // Nothing past the datagram's 1200 bytes.
        Buffer big;beginFrame(big);size_t fitted=0;try{for(;;){appendEntry(big,c);++fitted;}}catch(const std::invalid_argument&){}
        finishFrame(big,1);CHECK(big.size()<=MaxDatagram&&parseBuffer(big)==WireError::None&&fitted==(MaxDatagram-FrameHeader)/entrySize(c));
        Buffer empty;beginFrame(empty);CHECK(throws([&]{finishFrame(empty,1);}));
        // The longest entry fits alone: a full animation payload.
        std::vector<uint8_t> longest(AnimationMax,0);longest[0]=0;Update l=c;l.animation=longest.data();l.animationSize=longest.size();
        Buffer one;beginFrame(one);appendEntry(one,l);finishFrame(one,1);CHECK(one.size()<=MaxDatagram&&parseBuffer(one)==WireError::None);
    }
    {   // STATE up, SHARE down, FETCH.
        std::vector<uint8_t> payload(300,0x5a);
        StatePost s;s.player=9;s.kind=StateKind::Gear;s.version=4;s.payload=payload.data();s.size=payload.size();auto b=encode(s);
        CHECK(b.size()==StateHeader+300&&b[6]==7&&get(b,8,8)==9&&b[16]==2&&get(b,18,2)==300&&get(b,20,4)==4&&b[24]==0x5a);
        Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::State&&m.state.kind==StateKind::Gear&&m.state.version==4&&m.state.size==300);
        auto v=b;v[16]=5;CHECK(parseBuffer(v)==WireError::Range);v[16]=0;CHECK(parseBuffer(v)==WireError::Range);
        v=b;std::fill(v.begin()+20,v.begin()+24,uint8_t(0));CHECK(parseBuffer(v)==WireError::Range);v=b;v.pop_back();CHECK(parseBuffer(v)==WireError::Length);
        s.size=StateMax+1;std::vector<uint8_t> huge(StateMax+1);s.payload=huge.data();CHECK(throws([&]{encode(s);}));
        Share h;h.source=9;h.kind=StateKind::Carry;h.version=6;h.generation=0xfffe;h.versions={1,0,6,2};h.payload=payload.data();h.size=payload.size();b=encode(h);
        CHECK(b.size()==ShareHeader+300&&b[6]==8&&get(b,24,2)==0xfffe&&get(b,28,4)==1&&get(b,36,4)==6&&get(b,40,4)==2);
        CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::Share&&m.share.kind==StateKind::Carry&&m.share.generation==0xfffe&&m.share.versions==h.versions);
        v=b;v[36]=7;CHECK(parseBuffer(v)==WireError::Range);   // the kind's version disagrees with the list
        v=b;v[16]=6;CHECK(parseBuffer(v)==WireError::Range);
        // Nothing of a kind: version 0 and no payload, and nothing else.
        h.version=0;h.versions[2]=0;h.size=0;b=encode(h);CHECK(b.size()==ShareHeader&&parseBuffer(b,m)==WireError::None&&m.share.version==0&&m.share.payload==nullptr);
        v=b;v.push_back(1);CHECK(parseBuffer(v)!=WireError::None);
        h.version=3;CHECK(throws([&]{encode(h);}));
        Fetch f;f.player=1;f.source=2;b=encode(f);CHECK(b.size()==FetchSize&&get(b,16,8)==2&&parseBuffer(b,m)==WireError::None&&m.fetch.source==2);
        v=b;std::fill(v.begin()+16,v.end(),uint8_t(0));CHECK(parseBuffer(v)==WireError::Range);
    }
    {
        Transfer t;t.previous=10;t.owner=20;t.fight=1;t.info.fight=2;t.info.kind=1;t.info.most=8;t.info.radius=300;t.info.handoff=true;t.state={2,1,1,0,0x10,0x27,0};
        auto b=encode(t);Message m;CHECK(b[6]==115&&b.size()==67&&parseBuffer(b,m)==WireError::None);
        CHECK(m.transfer.previous==10&&m.transfer.owner==20&&m.transfer.fight==1&&m.transfer.info.fight==2&&m.transfer.state==t.state);
        for(size_t n=0;n<b.size();++n){auto cut=b;cut.resize(n);CHECK(parseBuffer(cut)!=WireError::None);}
        auto bad=b;bad[58]=1;CHECK(parseBuffer(bad)==WireError::Reserved);
        bad=b;bad[56]++;CHECK(parseBuffer(bad)==WireError::Length);
        bad=b;std::fill(bad.begin()+44,bad.begin()+52,0);CHECK(parseBuffer(bad)==WireError::Range);
    }
    // The fight channel: FIGHT and OFFER share a layout, JOIN, STATUS, POST and DELIVER.
    FightInfo info;info.fight=0x01020304;info.kind=1;info.most=9;info.radius=300;info.place={1.25,-2,1000};info.area=7;
    {
        Fight f;f.player=0x55;f.op=FightOp::Open;f.info=info;auto b=encode(f);
        CHECK(b.size()==FightSize&&FightSize==44&&b[4]==2&&b[6]==11&&get(b,8,8)==0x55&&get(b,16,4)==0x01020304&&b[20]==1&&b[21]==1&&b[22]==9&&b[23]==0);
        CHECK(get(b,24,2)==300&&get(b,26,2)==0&&int32_t(get(b,28,4))==125&&int32_t(uint32_t(get(b,32,4)))==-200&&get(b,36,4)==100000&&get(b,40,4)==7);
        Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::Fight&&m.fight.player==0x55&&m.fight.op==FightOp::Open&&m.fight.info.fight==info.fight);
        CHECK(m.fight.info.kind==1&&m.fight.info.most==9&&m.fight.info.radius==300&&m.fight.info.place==info.place&&m.fight.info.area==7);
        f.op=FightOp::Close;CHECK(parseBuffer(encode(f),m)==WireError::None&&m.fight.op==FightOp::Close);
        auto v=b;v[20]=3;CHECK(parseBuffer(v)==WireError::Range);v=b;v[21]=0;CHECK(parseBuffer(v)==WireError::Range);
        v=b;v[22]=0;CHECK(parseBuffer(v)==WireError::Range);v=b;v[22]=33;CHECK(parseBuffer(v)==WireError::Range);
        v=b;v[24]=0;v[25]=0;CHECK(parseBuffer(v)==WireError::Range);v=b;v[24]=0xe9;v[25]=3;CHECK(parseBuffer(v)==WireError::Range);   // 1001 m
        v=b;std::fill(v.begin()+16,v.begin()+20,uint8_t(0));CHECK(parseBuffer(v)==WireError::Range);
        v=b;v[23]=1;CHECK(parseBuffer(v,m)==WireError::None&&m.fight.info.handoff);v[23]=2;CHECK(parseBuffer(v)==WireError::Reserved);v=b;v[27]=1;CHECK(parseBuffer(v)==WireError::Reserved);
        v=b;v[31]=0x7f;CHECK(parseBuffer(v)==WireError::Range);   // a place beyond 100 km
        info.most=0;f.info=info;CHECK(throws([&]{encode(f);}));info.most=9;
        f.info=info;f.op=FightOp(3);CHECK(throws([&]{encode(f);}));
        Offer o;o.owner=0x55;o.visitors=4;o.info=info;b=encode(o);
        CHECK(b.size()==OfferSize&&b[6]==12&&b[20]==4&&b[21]==1&&b[22]==9&&parseBuffer(b,m)==WireError::None&&m.type==Type::Offer&&m.offer.owner==0x55&&m.offer.visitors==4&&m.offer.info.radius==300);
        v=b;v[20]=33;CHECK(parseBuffer(v)==WireError::Range);
        Join j;j.player=0x66;j.owner=0x55;j.fight=info.fight;j.op=JoinOp::Join;b=encode(j);
        CHECK(b.size()==JoinSize&&JoinSize==32&&b[6]==13&&get(b,8,8)==0x66&&get(b,16,8)==0x55&&get(b,24,4)==info.fight&&b[28]==1);
        CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::Join&&m.join.owner==0x55&&m.join.op==JoinOp::Join);
        v=b;v[28]=3;CHECK(parseBuffer(v,m)==WireError::None&&m.join.op==JoinOp::Yield);v=b;v[28]=4;CHECK(parseBuffer(v)==WireError::Range);v=b;v[28]=0;CHECK(parseBuffer(v)==WireError::Range);v=b;v[29]=1;CHECK(parseBuffer(v,m)==WireError::None&&m.join.takeover);v[29]=2;CHECK(parseBuffer(v)==WireError::Reserved);
        v=b;std::fill(v.begin()+16,v.begin()+24,uint8_t(0));CHECK(parseBuffer(v)==WireError::Range);
        Status st;st.owner=0x55;st.fight=info.fight;st.status=FightStatus::Released;st.visitors=9;b=encode(st);
        CHECK(b.size()==StatusSize&&b[6]==14&&b[20]==9&&b[21]==9&&parseBuffer(b,m)==WireError::None&&m.type==Type::Status&&m.status.status==FightStatus::Released);
        v=b;v[20]=12;CHECK(parseBuffer(v)==WireError::Range);v=b;v[20]=0;CHECK(parseBuffer(v)==WireError::Range);v=b;v[21]=33;CHECK(parseBuffer(v)==WireError::Range);
        v=b;v[22]=1;CHECK(parseBuffer(v)==WireError::Reserved);
        st.status=FightStatus(12);CHECK(throws([&]{encode(st);}));
        std::vector<uint8_t> payload(200,7);Post p;p.player=0x66;p.owner=0x55;p.fight=info.fight;p.version=3;p.payload=payload.data();p.size=payload.size();
        b=encodePost(p);CHECK(b.size()==PostHeader+200&&b[6]==15&&get(b,8,8)==0x66&&get(b,16,8)==0x55&&get(b,24,4)==info.fight&&get(b,28,4)==3&&get(b,32,2)==200&&b[36]==7);
        CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::Post&&m.post.player==0x66&&m.post.size==200&&m.post.payload==b.data()+36);
        auto d=encodeDeliver(p);CHECK(d[6]==16&&std::equal(d.begin()+7,d.end(),b.begin()+7)&&parseBuffer(d,m)==WireError::None&&m.type==Type::Deliver);
        v=b;v.pop_back();CHECK(parseBuffer(v)==WireError::Length);v=b;std::fill(v.begin()+28,v.begin()+32,uint8_t(0));CHECK(parseBuffer(v)==WireError::Range);
        v=b;v[34]=1;CHECK(parseBuffer(v)==WireError::Reserved);
        p.size=PostMax+1;std::vector<uint8_t> huge(PostMax+1);p.payload=huge.data();CHECK(throws([&]{encodePost(p);}));
        // A server or a game from before the channel refuses the types (version 1's parser here stands for it).
        relay::Message m1;CHECK(relay::parse(b.data(),b.size(),m1)!=WireError::None);
    }
    // Every sample cut short at any length, one byte longer, another magic, type or reserved byte: refused.
    std::vector<Buffer> samples;
    {Welcome w;w.base.id=5;Refused r;r.id=5;r.reason=Refusal::Full;relay::Bye y;y.id=5;Fetch f;f.player=1;f.source=2;
     std::vector<uint8_t> payload(10,1);StatePost s;s.player=9;s.version=1;s.payload=payload.data();s.size=10;
     Share h;h.source=9;h.version=1;h.versions={1,0,0,0};h.payload=payload.data();h.size=10;
     Buffer frame;beginFrame(frame);Update a;a.player=1;a.parts=HasPresence;a.presence=block.data();appendEntry(frame,a);finishFrame(frame,1);
     Update p=a;p.parts=HasPresence|HasAnimation;p.animation=animation.data();p.animationSize=animation.size();
     samples={encode(sampleHello()),encode(w),encode(r),encodeBye(y),encode(f),encode(s),encode(h),frame,encodePublish(p)};
     Fight g;g.player=3;g.info=info;Offer o;o.owner=3;o.info=info;Join j;j.player=4;j.owner=3;j.fight=1;Status st;st.owner=3;st.fight=1;
     Post q;q.player=4;q.owner=3;q.fight=1;q.version=1;q.payload=payload.data();q.size=10;
     for(auto x:{encode(g),encode(o),encode(j),encode(st),encodePost(q),encodeDeliver(q)})samples.push_back(x);}
    {Mark k;k.player=5;k.mark=0x12300001;samples.push_back(encodeMark(k));samples.push_back(encodeMarked(k));}
    {Signal g;g.player=5;g.serial=3;g.place={1,2,3};samples.push_back(encodeSignal(g));g.kind=SignalKind::Like;g.target=6;samples.push_back(encodeSignalled(g));}
    {Signal g;g.player=5;g.serial=3;g.place={1,2,3};g.kind=SignalKind::Scan;g.range=90;g.marks.resize(2);g.marks[1].kind=ScanMarkKind::Cargo;g.marks[1].place={4,5,6};
     samples.push_back(encodeSignal(g));samples.push_back(encodeSignalled(g));}
    for(auto& s:samples){
        for(size_t n=0;n<s.size();++n){Message m;CHECK(parse(s.data(),n,m)!=WireError::None);}
        auto more=s;more.push_back(0);CHECK(parseBuffer(more)!=WireError::None);
        auto v=s;v[0]='X';CHECK(parseBuffer(v)==WireError::Magic);v=s;v[7]=1;CHECK(parseBuffer(v)==WireError::Reserved);
        v=s;v[6]=0;CHECK(parseBuffer(v)==WireError::Type);v[6]=TypeLast+1;CHECK(parseBuffer(v)==WireError::Type);
        v=s;v[4]=1;CHECK(parseBuffer(v)==WireError::Version);}
    {Message m;CHECK(parse(nullptr,0,m)==WireError::Length);Buffer big(MaxDatagram+1,0);std::memcpy(big.data(),"DSR1\x02\x00\x06\x00",8);CHECK(parseBuffer(big)==WireError::Length);}
    // Damaged datagrams: never accepted with a wrong shape, never a crash.
    std::mt19937_64 rng(5);unsigned taken=0;
    for(unsigned i=0;i<40000;++i){
        auto v=samples[i%samples.size()];unsigned flips=1+unsigned(rng()%4);
        for(unsigned k=0;k<flips;++k)v[rng()%v.size()]^=uint8_t(1u<<(rng()%8));
        if(rng()%5==0)v.resize(rng()%(v.size()+1));
        Message m;if(parseBuffer(v,m)==WireError::None)++taken;}
    CHECK(taken<40000);
}

// ---- The player's side, against a hand-made server ----------------------------------------------------------------------
struct Bench {
    uint64_t now=10000;int64_t offset=500000;   // the server's clock is this side's plus offset
    std::vector<Buffer> sent;Client client;uint32_t stream=77;uint32_t rosterNext=1;
    explicit Bench(uint32_t delayMs=120,bool solo=false):client([&]{auto c=config(delayMs);c.soloPresence=solo;return c;}(),[this](const uint8_t* d,size_t n){sent.emplace_back(d,d+n);}){}
    static ClientConfig config(uint32_t delayMs){ClientConfig c;c.id=1;c.token="group";c.nickname="Me";c.build=buildOf(1);c.delayMs=delayMs;return c;}
    uint64_t server() const {return uint64_t(int64_t(now)+offset);}
    std::vector<Message> take(Type t){std::vector<Message> out;for(auto& b:sent){Message m;if(parse(b.data(),b.size(),m)==WireError::None&&m.type==t)out.push_back(m);}return out;}
    // The latest HELLO answered: `up` ms to the server, `down` back.
    void answer(uint32_t up=10,uint32_t down=10,Versions versions={},uint16_t nearby=0,bool advance=true){
        auto hellos=take(Type::Hello);if(hellos.empty())return;auto h=hellos.back().hello;
        Welcome w;w.base.id=1;w.base.sequence=h.base.sequence;w.base.stream=stream;w.base.enterMetres=150;w.base.leaveMetres=200;w.base.timeoutSeconds=10;w.base.nearby=nearby;
        w.t0=h.t0;w.serverTime=uint64_t(int64_t(h.t0)+offset+up);w.versions=versions;w.fullMetres=30;w.animationMetres=50;w.intervalMs=200;w.budget=1200;
        if(advance){now+=up+down;}
        auto b=encode(w);client.receive(b.data(),b.size(),now);}
    void online(){client.tick(now);answer();}
    void roster(std::vector<relay::RosterEvent> events){
        relay::Roster r;r.stream=stream;r.first=rosterNext;r.events=std::move(events);rosterNext+=uint32_t(r.events.size());
        auto b=encodeRoster(r);client.receive(b.data(),b.size(),now);client.takeEvents();}
    void frame(const std::vector<Update>& entries){
        Buffer b;beginFrame(b);for(auto& u:entries)appendEntry(b,u);finishFrame(b,server());client.receive(b.data(),b.size(),now);}
    // One entry of `source` with this state stamped at server time `stamp`.
    Presence keep;
    Update entry(uint64_t source,uint32_t sequence,uint64_t stamp,const ds::State& s,uint16_t generation=0){
        keep=blockOf(s);Update u;u.player=source;u.sequence=sequence;u.stamp=stamp;u.parts=HasPresence;u.presence=keep.data();u.generation=generation;return u;}
    void share(uint64_t source,StateKind kind,uint32_t version,uint16_t generation,Versions versions,std::vector<uint8_t> bytes){
        Share h;h.source=source;h.kind=kind;h.version=version;h.generation=generation;h.versions=versions;h.payload=bytes.data();h.size=bytes.size();
        auto b=encode(h);client.receive(b.data(),b.size(),now);}
};

static void clockAndRoster(){
    Bench t;t.client.setPosition({1,2,3});t.client.tick(t.now);
    auto hello=t.take(Type::Hello);CHECK(hello.size()==1&&hello[0].hello.build==buildOf(1)&&hello[0].hello.game==GameBuild&&hello[0].hello.t0==t.now);
    CHECK(hello[0].hello.show==Show::Everyone);
    // Who the player wants to be shown goes in every HELLO; a choice the wire has no value for is refused.
    {auto c=Bench::config(120);c.show=Show::Friends;std::vector<Buffer> sent;Client f(c,[&](const uint8_t* d,size_t n){sent.emplace_back(d,d+n);});
     f.tick(5);f.tick(600);Message m;CHECK(sent.size()==2&&parse(sent[1].data(),sent[1].size(),m)==WireError::None&&m.hello.show==Show::Friends);
     c.show=Show(3);CHECK(throws([&]{Client x(c,[](const uint8_t*,size_t){});}));}
    CHECK(!t.client.clockValid()&&!t.client.online());
    // Symmetric 10 ms each way: the offset to within a millisecond.
    t.answer(10,10);CHECK(t.client.online()&&t.client.clockValid()&&std::fabs(t.client.offsetMs()-500000)<=1&&t.client.rttMs()==20);
    CHECK(t.client.serverNow(t.now)==t.server()||t.client.serverNow(t.now)+1==t.server()||t.client.serverNow(t.now)==t.server()+1);
    // A slow round trip later does not move it more than 1 % of the time passed; the quickest round trip wins.
    for(int i=0;i<10;++i){t.now+=500;t.client.tick(t.now);t.answer(200,10);}
    CHECK(std::fabs(t.client.offsetMs()-500000)<=1);
    // A WELCOME for a HELLO never sent, or a second answer to the same one: no clock sample, no change.
    {Welcome w;w.base.id=1;w.base.sequence=999;w.base.stream=t.stream;w.t0=1;w.serverTime=1;auto b=encode(w);t.client.receive(b.data(),b.size(),t.now);}
    CHECK(std::fabs(t.client.offsetMs()-500000)<=1&&t.client.online());
    // The roster: in order, with the server's nicknames.
    t.roster({{true,2,"Ann"},{true,3,"Bob"}});CHECK(t.client.nearby().size()==2&&t.client.nearby().at(2)=="Ann");
    {relay::Roster r;r.stream=t.stream;r.first=10;r.events={{true,4,"Cy"}};auto b=encodeRoster(r);t.client.receive(b.data(),b.size(),t.now);}
    CHECK(!t.client.nearby().count(4));   // a gap is not taken
    // A WELCOME with another stream: the server began again; everyone leaves, the clock is taken again.
    t.stream=78;t.rosterNext=1;t.now+=500;t.client.tick(t.now);t.offset=900000;t.answer(10,10);
    auto events=t.client.takeEvents();
    CHECK(t.client.nearby().empty()&&events.size()==2&&!events[0].enter&&!events[1].enter);
    CHECK(std::fabs(t.client.offsetMs()-900000)<=1);
    // Five seconds without a WELCOME: offline.
    t.roster({{true,2,"Ann"}});CHECK(t.client.nearby().size()==1);
    for(int i=0;i<12;++i){t.now+=500;t.client.tick(t.now);}
    CHECK(!t.client.online()&&t.client.nearby().empty());
    // Refused for another build.
    {auto hellos=t.take(Type::Hello);Refused r;r.id=1;r.sequence=hellos.back().hello.base.sequence;r.reason=Refusal::Build;auto b=encode(r);t.client.receive(b.data(),b.size(),t.now);}
    CHECK(t.client.refusal()==Refusal::Build);
}

static void entries(){
    Bench t;t.online();t.roster({{true,2,"Ann"},{true,3,"Bob"}});
    uint64_t s0=t.server();
    // In order: taken and shown on the server's clock.
    for(uint32_t i=0;i<10;++i){t.frame({t.entry(2,i+1,s0+50*i,walker(10+0.05*i))});t.now+=50;}
    CHECK(t.client.counters().accepted==10&&t.client.live(2,t.now));
    auto r=t.client.render(2,t.now);CHECK(r.visible&&r.state.position[0]>10&&r.state.position[0]<10.5);
    // A repeat, an older one and one whose stamp does not advance: refused.
    auto accepted=t.client.counters().accepted;
    t.frame({t.entry(2,10,s0+450,walker(10.45))});t.frame({t.entry(2,5,s0+200,walker(10.2))});t.frame({t.entry(2,11,s0+450,walker(10.5))});
    CHECK(t.client.counters().accepted==accepted&&t.client.counters().refused>=3);
    // A stamp far from the server's clock: refused.
    t.frame({t.entry(2,12,t.server()+5000,walker(10.5))});t.frame({t.entry(2,13,t.server()-5000,walker(10.5))});
    CHECK(t.client.counters().accepted==accepted);
    // A stranger: counted, nothing shown, no state kept.
    auto unknown=t.client.counters().unknown;
    t.frame({t.entry(99,1,t.server(),walker(0))});
    CHECK(t.client.counters().unknown==unknown+1&&!t.client.render(99,t.now).visible&&!t.client.live(99,t.now));
    t.share(99,StateKind::Name,1,1,{1,0,0,0},{1,2,3});CHECK(t.client.state(99,StateKind::Name)==nullptr&&t.client.counters().unknown==unknown+2);
    // Several sources in one FRAME, each to its own.
    uint64_t s1=t.server();
    t.frame({t.entry(3,1,s1,walker(-20)),t.entry(2,20,s1,walker(11))});
    auto b3=t.client.counters().accepted;CHECK(b3==accepted+2);
    // Impossible motion: refused; a second of it (by the source's stamps) is a fresh baseline.
    t.now+=50;t.frame({t.entry(2,21,t.server(),walker(500))});CHECK(t.client.counters().accepted==b3);
    for(uint32_t i=0;i<25;++i){t.now+=50;t.frame({t.entry(2,22+i,t.server(),walker(500+0.05*i))});}
    CHECK(t.client.counters().rebased==1&&t.client.counters().accepted>b3);
    t.now+=500;r=t.client.render(2,t.now);CHECK(r.visible&&r.state.position[0]>499);
    // Teleports: one taken, the next within five seconds refused, the one after taken.
    auto jump=[&](double x,uint32_t& seq){ds::State s=walker(x);s.flags|=Teleport;t.frame({t.entry(3,seq++,t.server(),s)});};
    uint32_t seq=2;accepted=t.client.counters().accepted;
    t.now+=100;jump(1000,seq);CHECK(t.client.counters().accepted==accepted+1);
    t.now+=1000;jump(2000,seq);CHECK(t.client.counters().accepted==accepted+1);
    t.now+=4500;jump(3000,seq);CHECK(t.client.counters().accepted==accepted+2);
    // A source that leaves is forgotten; its entries are strangers' from then on.
    t.roster({{false,3,""}});unknown=t.client.counters().unknown;t.frame({t.entry(3,seq++,t.server(),walker(3000))});
    CHECK(t.client.counters().unknown==unknown+1&&!t.client.render(3,t.now).visible);
    // Live: 3 s after the last presence it is not.
    t.now+=3500;CHECK(!t.client.live(2,t.now));
}

static void state(){
    Bench t;t.online();t.roster({{true,2,"Ann"}});
    // A SHARE complete in itself: taken, generation known, no FETCH.
    t.share(2,StateKind::Name,1,1,{1,0,0,0},{'A','n','n'});
    uint64_t revision=0;auto* name=t.client.state(2,StateKind::Name,&revision);
    CHECK(name&&*name==std::vector<uint8_t>({'A','n','n'})&&t.client.generation(2)==1&&revision==1);
    t.frame({t.entry(2,1,t.server(),walker(0),1)});
    for(int i=0;i<10;++i){t.now+=100;t.client.tick(t.now);}
    CHECK(t.take(Type::Fetch).empty());
    // An entry with a generation this side does not have: after the grace, one FETCH every half second until settled.
    t.frame({t.entry(2,2,t.server(),walker(0),3)});
    t.now+=100;t.client.tick(t.now);CHECK(t.take(Type::Fetch).empty());   // a SHARE may be on its way
    t.now+=250;t.client.tick(t.now);auto fetches=t.take(Type::Fetch);CHECK(fetches.size()==1&&fetches[0].fetch.source==2&&fetches[0].fetch.player==1);
    t.now+=100;t.client.tick(t.now);CHECK(t.take(Type::Fetch).size()==1);
    t.now+=450;t.client.tick(t.now);CHECK(t.take(Type::Fetch).size()==2);
    // The answer: every kind, an empty one among them.
    t.share(2,StateKind::Name,1,3,{1,2,0,0},{'A','n','n'});t.share(2,StateKind::Gear,2,3,{1,2,0,0},{9,9});
    t.share(2,StateKind::Carry,0,3,{1,2,0,0},{});t.share(2,StateKind::Places,0,3,{1,2,0,0},{});
    CHECK(t.client.generation(2)==3&&t.client.state(2,StateKind::Gear)&&t.client.state(2,StateKind::Carry)==nullptr);
    t.client.state(2,StateKind::Name,&revision);CHECK(revision==1);   // the same bytes: the same revision
    auto sent=t.take(Type::Fetch).size();for(int i=0;i<10;++i){t.now+=100;t.client.tick(t.now);}CHECK(t.take(Type::Fetch).size()==sent);
    // An older SHARE that arrives late changes nothing.
    t.share(2,StateKind::Gear,4,6,{1,4,0,0},{4,4});t.share(2,StateKind::Gear,3,5,{1,3,0,0},{3,3});
    CHECK(*t.client.state(2,StateKind::Gear)==std::vector<uint8_t>({4,4})&&t.client.generation(2)==6);
    // Neither it nor an entry of an older generation (one the server had queued before the state changed) is a gap.
    t.frame({t.entry(2,3,t.server(),walker(0),5)});
    sent=t.take(Type::Fetch).size();for(int i=0;i<10;++i){t.now+=100;t.client.tick(t.now);}CHECK(t.take(Type::Fetch).size()==sent);
    // A SHARE older than the generation this side has complete adds nothing, even of a kind it does not hold.
    t.share(2,StateKind::Places,1,4,{1,2,0,1},{7});CHECK(t.client.state(2,StateKind::Places)==nullptr&&t.client.generation(2)==6);
    // A kind that is gone (the player's game started again): dropped.
    t.share(2,StateKind::Gear,0,7,{1,0,0,0},{});CHECK(t.client.state(2,StateKind::Gear)==nullptr&&t.client.generation(2)==7);
    // This porter's own state: a version per change, none for the same bytes, sent at once; again after a WELCOME that
    // shows the server holds an older version.
    CHECK(t.client.setState(StateKind::Name,{'M','e'})&&t.client.versions()[0]==1);
    auto posts=t.take(Type::State);CHECK(posts.size()==1&&posts[0].state.version==1&&posts[0].state.kind==StateKind::Name);
    CHECK(t.client.setState(StateKind::Name,{'M','e'})&&t.client.versions()[0]==1&&t.take(Type::State).size()==1);
    CHECK(t.client.setState(StateKind::Name,{'M','e','!'})&&t.client.versions()[0]==2&&t.take(Type::State).size()==2);
    CHECK(!t.client.setState(StateKind::Gear,{})&&!t.client.setState(StateKind::Gear,std::vector<uint8_t>(StateMax+1,1)));
    t.now+=500;t.client.tick(t.now);t.answer(10,10,{1,0,0,0});posts=t.take(Type::State);
    CHECK(posts.size()==3&&posts.back().state.version==2);
    t.now+=500;t.client.tick(t.now);t.answer(10,10,{2,0,0,0});CHECK(t.take(Type::State).size()==3);
}

static void soloStats(){
    Bench t(120,true);t.online();
    for(int i=0;i<40;++i){t.now+=50;t.client.setLocal(walker(0.1*i),true,false,t.now,false);t.client.tick(t.now);}
    auto u=t.take(Type::Publish);CHECK(u.size()>=3&&u.size()<=5);
    for(auto& p:u)CHECK(p.publish.parts==HasPresence);
    const auto count=u.size();
    for(int i=0;i<10;++i){t.now+=50;t.client.setLocal(walker(4),true,true,t.now,false);t.client.tick(t.now);}
    CHECK(t.take(Type::Publish).size()==count);
}
static void publishing(){
    Bench t;t.online();
    ds::State me=walker(5);t.client.setLocal(me,true,false,t.now,false);
    // Nobody near: nothing published.
    for(int i=0;i<5;++i){t.now+=50;t.client.setLocal(walker(5+i),true,false,t.now,false);t.client.tick(t.now);}
    CHECK(t.take(Type::Publish).empty());
    t.roster({{true,2,"Ann"}});
    // Moving: at most 20 a second, stamped on the server's clock, the presence the core's encoder gives.
    for(int i=0;i<40;++i){t.now+=10;t.client.setLocal(walker(5+0.01*i),true,false,t.now-3,false);t.client.tick(t.now);}
    auto ups=t.take(Type::Publish);CHECK(ups.size()>=7&&ups.size()<=9);
    for(size_t i=1;i<ups.size();++i)CHECK(later(ups[i].publish.sequence,ups[i-1].publish.sequence)&&ups[i].publish.stamp>ups[i-1].publish.stamp);
    {auto& u=ups.back().publish;CHECK(u.parts==HasPresence&&u.stamp<=t.server()&&u.stamp+60>=t.server()&&u.player==1);
     ds::Bytes b=ds::encode([&]{Packet q;q.kind=ds::Kind::Presence;q.sequence=u.sequence;q.stamp=u.stamp;q.state=walker(5.39);return q;}());
     Packet p;presenceInto(u.presence,b.data());uint32_t h=2166136261u;for(size_t i=0;i<128;++i){h^=(i>=120&&i<124)?0:b[i];h*=16777619u;}for(unsigned i=0;i<4;++i)b[120+i]=uint8_t(h>>(8*i));
     CHECK(ds::decode(b.data(),b.size(),p)==ds::Error::None&&p.state.position[0]>=5.3&&p.state.position[0]<=5.395&&p.state.flags==Sprint&&p.state.action==3);}
    // Standing still: every 500 ms.
    for(int i=0;i<100;++i){t.now+=10;t.client.setLocal(walker(9),true,false,t.now,false);t.client.tick(t.now);}
    auto still=t.take(Type::Publish).size()-ups.size();CHECK(still>=2&&still<=4);
    // Gated, or no pose: no presence.
    auto before=t.take(Type::Publish).size();
    for(int i=0;i<20;++i){t.now+=50;t.client.setLocal(walker(10+i),true,true,t.now,false);t.client.tick(t.now);}
    for(int i=0;i<20;++i){t.now+=50;t.client.setLocal(walker(10+i),false,false,t.now,false);t.client.tick(t.now);}
    CHECK(t.take(Type::Publish).size()==before);
    // A jump: the teleport flag goes on the next PUBLISH with presence, and only that one.
    t.now+=50;t.client.setLocal(walker(500),true,false,t.now,true);t.client.tick(t.now);
    t.now+=50;t.client.setLocal(walker(500.5),true,false,t.now,false);t.client.tick(t.now);
    ups=t.take(Type::Publish);CHECK(ups.size()==before+2);
    CHECK((presenceFlags(ups[before].publish.presence)&Teleport)!=0&&(presenceFlags(ups[before+1].publish.presence)&Teleport)==0);
    // Animation: offered at most every 50 ms; a sample not yet sent passes its pulses on to the next; sent with the
    // presence of the same tick, or alone.
    Animation a;a.held[0]=1;a.rose[0]=1;Animation b=a;b.held[0]=3;b.rose[0]=2;
    t.now+=50;CHECK(t.client.offerAnimation(a,t.now));CHECK(!t.client.offerAnimation(b,t.now+10));
    CHECK(t.client.offerAnimation(b,t.now+60));t.now+=60;
    t.client.tick(t.now);ups=t.take(Type::Publish);
    {auto& u=ups.back().publish;Animation got;CHECK((u.parts&HasAnimation)&&decodeAnimationPayload(u.animation,u.animationSize,got)&&got.held[0]==3&&got.rose[0]==3);}
    t.now+=20;CHECK(!t.client.offerAnimation(b,t.now));t.now+=500;CHECK(t.client.offerAnimation(b,t.now));t.client.tick(t.now);
    ups=t.take(Type::Publish);CHECK(ups.back().publish.parts&HasAnimation);
    // Nothing offered while gated or alone.
    t.client.setLocal(walker(500.5),true,true,t.now,false);t.now+=600;CHECK(!t.client.offerAnimation(a,t.now));
    t.client.setLocal(walker(500.5),true,false,t.now,false);t.roster({{false,2,""}});t.now+=600;CHECK(!t.client.offerAnimation(a,t.now));
    // BYE: once, and everyone is gone.
    t.client.bye();CHECK(t.take(Type::Bye).size()==1&&!t.client.online());
}

// Interpolation on the server's clock: a player walking a circle, sampled every 50 ms; the server sends every sample
// (near) or one in 200 ms (far); the link delays each FRAME by 20..120 ms (so they cross), loses 10 % and repeats 5 %.
// The shown pose is compared with the true one at the shown time (the server's now minus that player's delay).
struct Result {double p95=0,p99=0,max=0,late=0;size_t samples=0;};
static Result interpolate(uint64_t seed,uint32_t intervalMs,unsigned lossPercent){
    std::mt19937_64 rng(seed);Bench t;t.offset=int64_t(rng()%2000000)+1000;t.online();t.roster({{true,2,"Ann"}});
    const double radius=15,speed=3;auto truth=[&](double ms){double a=speed*ms/1000/radius;ds::State s;s.position={radius*std::cos(a),0,radius*std::sin(a)};
        s.velocity={-speed*std::sin(a),0,speed*std::cos(a)};s.yaw=0;return s;};
    uint64_t start=t.server();std::vector<std::pair<uint64_t,Buffer>> link;uint32_t seq=0;uint64_t lastSent=0;
    std::vector<double> errors;size_t late=0;
    for(uint64_t ms=0;ms<12000;ms+=10){
        t.now+=10;uint64_t server=t.server();
        if(ms%50==0){
            ++seq;uint64_t stamp=start+ms;
            if(!lastSent||stamp>=lastSent+intervalMs){lastSent=stamp;
                ds::State s=truth(double(ms));Buffer b;beginFrame(b);appendEntry(b,t.entry(2,seq,stamp,s));finishFrame(b,server);
                if(rng()%100>=lossPercent){uint64_t due=t.now+20+rng()%101;link.push_back({due,b});if(rng()%100<5)link.push_back({due+rng()%30,b});}}
        }
        for(size_t i=0;i<link.size();)if(link[i].first<=t.now){t.client.receive(link[i].second.data(),link[i].second.size(),t.now);link.erase(link.begin()+long(i));}else ++i;
        if(t.now%500==0){t.client.tick(t.now);t.answer(0,0,{},0,false);}
        if(ms<2000)continue;   // the delay settles
        auto r=t.client.render(2,t.now);if(!r.visible)continue;
        double shown=double(t.client.serverNow(t.now))-double(t.client.presentationDelayMs(2))-double(start);
        auto want=truth(shown);double e=std::hypot(r.state.position[0]-want.position[0],r.state.position[2]-want.position[2]);
        errors.push_back(e);late+=r.late;}
    Result out;if(errors.empty())return out;std::sort(errors.begin(),errors.end());
    out.samples=errors.size();out.p95=errors[(errors.size()-1)*95/100];out.p99=errors[(errors.size()-1)*99/100];out.max=errors.back();out.late=double(late)/double(errors.size());return out;
}
static void interpolation(){
    // At the full rate a lost sample is bridged by the next; one in 200 ms bridges nothing, so a lost one freezes the
    // pose for a moment (the core's extrapolation cap): that is the price of the server's interval for far players.
    struct Case {uint32_t interval;unsigned loss;double p95,p99,late;};
    for(auto c:{Case{0,10,0.02,0.02,0.02},Case{200,0,0.02,0.02,0.01},Case{200,3,0.05,0.3,0.10},Case{200,10,0.2,1.2,0.16}}){
        std::vector<double> p95s,p99s;double worstLate=0,worstMax=0;size_t samples=0;
        for(uint64_t seed=1;seed<=40;++seed){auto r=interpolate(seed,c.interval,c.loss);p95s.push_back(r.p95);p99s.push_back(r.p99);worstLate=std::max(worstLate,r.late);worstMax=std::max(worstMax,r.max);samples+=r.samples;}
        double p95=*std::max_element(p95s.begin(),p95s.end()),p99=*std::max_element(p99s.begin(),p99s.end());
        std::printf("broadcast interpolation, %s, %u %% lost: %zu poses, worst p95 %.3f m, p99 %.3f m, max %.3f m, shown past the newest sample %.1f %%\n",
                    c.interval?"one sample in 200 ms":"every sample",c.loss,samples,p95,p99,worstMax,100*worstLate);
        CHECK(samples>40*900);CHECK(p95<c.p95);CHECK(p99<c.p99);CHECK(worstLate<c.late);
    }
}

// The fight channel on the player's side: the owner keeps its fight and posts; a visitor joins until answered, posts
// only once joined, and takes the state of its own fight from its owner only, each version once; offline ends a visit.
static void fights(){
    FightInfo info;info.fight=21;info.kind=1;info.most=9;info.radius=300;info.place={10,0,10};
    auto status=[](Bench& t,uint64_t owner,uint32_t fight,FightStatus s,uint8_t visitors=0){Status x;x.owner=owner;x.fight=fight;x.status=s;x.visitors=visitors;auto b=encode(x);t.client.receive(b.data(),b.size(),t.now);};
    auto deliver=[](Bench& t,uint64_t source,uint64_t owner,uint32_t fight,uint32_t version,std::vector<uint8_t> bytes){
        Post p;p.player=source;p.owner=owner;p.fight=fight;p.version=version;p.payload=bytes.data();p.size=bytes.size();auto b=encodeDeliver(p);t.client.receive(b.data(),b.size(),t.now);};
    {   // The owner.
        Bench t;t.online();CHECK(!t.client.postFight({1}));
        t.client.hostFight(info,t.now);auto f=t.take(Type::Fight);CHECK(f.size()==1&&f[0].fight.op==FightOp::Open&&f[0].fight.info.fight==21&&f[0].fight.player==1);
        for(int i=0;i<25;++i){t.now+=100;t.client.tick(t.now);}
        CHECK(t.take(Type::Fight).size()==3&&!t.client.fightsHere());
        status(t,1,21,FightStatus::Open,2);CHECK(t.client.fightsHere()&&t.client.visitors()==2&&t.client.hosting()==21);
        CHECK(t.client.postFight({1,2,3})&&t.client.postFight({4}));auto p=t.take(Type::Post);
        CHECK(p.size()==2&&p[0].post.owner==1&&p[0].post.fight==21&&p[0].post.version==1&&p[1].post.version==2);
        // Reports from a visitor, each version once; nothing of another fight, of this player himself, or for another owner.
        deliver(t,7,1,21,1,{9});deliver(t,7,1,21,1,{9});deliver(t,7,1,21,2,{8});deliver(t,8,1,21,1,{5});
        deliver(t,7,1,22,3,{9});deliver(t,1,1,21,9,{9});deliver(t,7,5,21,4,{9});
        auto news=t.client.takeFightNews();size_t taken=0;for(auto& n:news)taken+=n.delivered;
        CHECK(taken==3&&t.client.counters().fightRefused==4);
        // Joining while hosting: refused; closing: one FIGHT close, nothing posts any more.
        CHECK(!t.client.joinFight(9,1,t.now));t.client.closeFight();f=t.take(Type::Fight);CHECK(f.back().fight.op==FightOp::Close&&!t.client.hosting()&&!t.client.postFight({1}));
    }
    {   // A visitor.
        Bench t;t.online();
        {Offer o;o.owner=5;o.visitors=1;o.info=info;auto b=encode(o);t.client.receive(b.data(),b.size(),t.now);}
        CHECK(t.client.fightOffers(t.now).size()==1&&t.client.fightOffers(t.now)[0].owner==5);
        CHECK(t.client.fightOffers(t.now+FightOfferMs+1).empty());
        CHECK(t.client.joinFight(5,21,t.now)&&!t.client.joined()&&!t.client.postFight({1}));
        for(int i=0;i<12;++i){t.now+=100;t.client.tick(t.now);}
        auto j=t.take(Type::Join);CHECK(j.size()==3&&j[0].join.owner==5&&j[0].join.fight==21&&j[0].join.op==JoinOp::Join);
        status(t,5,22,FightStatus::Joined);CHECK(!t.client.joined());   // another fight's answer
        status(t,5,21,FightStatus::Joined);CHECK(t.client.joined()&&t.client.visitingOwner()==5);
        for(int i=0;i<12;++i){t.now+=100;t.client.tick(t.now);}CHECK(t.take(Type::Join).size()==3);   // answered: no more
        CHECK(t.client.postFight({6,6}));auto p=t.take(Type::Post);CHECK(p.size()==1&&p[0].post.owner==5&&p[0].post.fight==21&&p[0].post.player==1);
        // The owner's state: taken in order; another visitor's report, another fight's state and an older version: not.
        deliver(t,5,5,21,1,{1});deliver(t,6,5,21,2,{2});deliver(t,5,5,22,2,{2});deliver(t,5,5,21,1,{1});deliver(t,5,5,21,3,{3});
        auto news=t.client.takeFightNews();std::vector<uint32_t> versions;for(auto& n:news)if(n.delivered){versions.push_back(n.version);CHECK(n.source==5);}
        CHECK((versions==std::vector<uint32_t>{1,3}));
        // The owner closes: the visit ends; nothing more is taken from it.
        status(t,5,21,FightStatus::Closed);news=t.client.takeFightNews();CHECK(news.size()==1&&news[0].status.status==FightStatus::Closed&&!t.client.visitingOwner());
        deliver(t,5,5,21,4,{4});CHECK(t.client.takeFightNews().empty());
        // Refused (full): the visit ends too. Joined again, then silence: offline ends it as Gone.
        t.client.joinFight(5,23,t.now);status(t,5,23,FightStatus::Full);CHECK(!t.client.visitingOwner()&&t.client.takeFightNews().back().status.status==FightStatus::Full);
        t.client.joinFight(5,23,t.now);status(t,5,23,FightStatus::Joined);t.client.takeFightNews();
        // The post versions go on from the last visit's: the server and the owner take a source's versions only forward.
        CHECK(t.client.postFight({7}));p=t.take(Type::Post);CHECK(p.size()==2&&p[1].post.version==2&&p[1].post.fight==23);
        for(int i=0;i<12;++i){t.now+=500;t.client.tick(t.now);}
        news=t.client.takeFightNews();CHECK(!t.client.online()&&news.size()==1&&news[0].status.status==FightStatus::Gone&&!t.client.joined());
    }
}

// Bug marks (F2): MARK and MARKED byte for byte and refused when bad; the player's side sends at most one every 2 s and
// 30 an hour, nothing offline, and takes a passed-on mark only from a player in the roster, with the roster's name.
static void marks(){
    {   Mark k;k.player=0x1122334455667788ull;k.mark=0x5a100003;
        for(auto b:{encodeMark(k),encodeMarked(k)}){
            CHECK(b.size()==MarkSize&&MarkSize==24&&!std::memcmp(b.data(),"DSR1",4)&&b[4]==2&&get(b,8,8)==k.player&&get(b,16,4)==k.mark&&get(b,20,4)==0);
            Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.mark.player==k.player&&m.mark.mark==k.mark);
            auto v=b;v[16]=v[17]=v[18]=v[19]=0;CHECK(parseBuffer(v)==WireError::Range);    // mark 0
            v=b;for(size_t i=8;i<16;++i)v[i]=0;CHECK(parseBuffer(v)==WireError::Range);      // player 0
            v=b;v[22]=1;CHECK(parseBuffer(v)==WireError::Reserved);
            v=b;v.push_back(0);CHECK(parseBuffer(v)==WireError::Length);}
        CHECK(encodeMark(k)[6]==uint8_t(Type::Mark)&&encodeMarked(k)[6]==uint8_t(Type::Marked)&&uint8_t(Type::Mark)==17&&uint8_t(Type::Marked)==18);
        k.mark=0;CHECK(throws([&]{encodeMark(k);}));k.mark=1;k.player=0;CHECK(throws([&]{encodeMarked(k);}));}
    {   // Sending: offline nothing; online one, then none within 2 s; 30 in an hour; the hour over, again.
        Bench t;CHECK(!t.client.mark(7,t.now)&&t.take(Type::Mark).empty());
        t.online();CHECK(t.client.mark(7,t.now));auto sent=t.take(Type::Mark);CHECK(sent.size()==1&&sent[0].mark.player==1&&sent[0].mark.mark==7);
        CHECK(!t.client.mark(8,t.now+1999)&&t.take(Type::Mark).size()==1);
        uint64_t first=t.now;unsigned taken=1;
        for(unsigned i=1;i<40;++i){t.now=first+2000*i;t.client.tick(t.now);t.answer(1,1,{},0,false);taken+=t.client.mark(100+i,t.now);}
        CHECK(taken==MarksPerHour&&t.take(Type::Mark).size()==MarksPerHour&&t.client.counters().marksHeld>=10);
        t.now=first+MarkHourMs;t.client.tick(t.now);t.answer(1,1,{},0,false);CHECK(t.client.online()&&t.client.mark(200,t.now));}
    {   // Receiving: from a player in the roster with his name; from a stranger, or this player himself, nothing.
        Bench t;t.online();t.roster({{true,2,"Ann"}});
        auto marked=[&](uint64_t source,uint32_t mark){Mark k;k.player=source;k.mark=mark;auto b=encodeMarked(k);t.client.receive(b.data(),b.size(),t.now);};
        marked(2,11);marked(9,12);marked(1,13);
        auto got=t.client.takeMarks();CHECK(got.size()==1&&got[0].source==2&&got[0].name=="Ann"&&got[0].mark==11);
        CHECK(t.client.counters().marked==1&&t.client.counters().markRefused==2&&t.client.takeMarks().empty());
        // A MARK (the server's type) sent to a player is not his.
        {Mark k;k.player=2;k.mark=14;auto b=encodeMark(k);t.client.receive(b.data(),b.size(),t.now);}CHECK(t.client.takeMarks().empty());
        // Kept for the adapter at most MarkNewsMax.
        for(unsigned i=0;i<MarkNewsMax+10;++i){marked(2,100+i);}
        CHECK(t.client.takeMarks().size()==MarkNewsMax);}
}

// Pings and likes: SIGNAL and SIGNALLED byte for byte and refused when bad; the player's side sends at most one every
// 500 ms and 20 a minute, nothing offline or invalid, and takes a passed-on signal only from a player in the roster, a
// like only when it names this player.
static void signalsTest(){
    {   Signal g;g.player=0x1122334455667788ull;g.kind=SignalKind::Ping;g.serial=0x01020304;g.place={-1234.56,78.9,99999.99};
        for(auto b:{encodeSignal(g),encodeSignalled(g)}){
            CHECK(b.size()==SignalSize&&SignalSize==44&&b[4]==2&&get(b,8,8)==g.player&&b[16]==1&&get(b,17,3)==0&&get(b,20,4)==g.serial&&get(b,24,8)==0);
            CHECK(int32_t(uint32_t(get(b,32,4)))==-123456&&int32_t(uint32_t(get(b,36,4)))==7890&&int32_t(uint32_t(get(b,40,4)))==9999999);
            Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.signal.player==g.player&&m.signal.kind==SignalKind::Ping&&m.signal.serial==g.serial&&m.signal.target==0);
            CHECK(std::fabs(m.signal.place[0]+1234.56)<1e-6&&std::fabs(m.signal.place[2]-99999.99)<1e-6);
            auto v=b;v[20]=v[21]=v[22]=v[23]=0;CHECK(parseBuffer(v)==WireError::Range);      // serial 0
            v=b;for(size_t i=8;i<16;++i)v[i]=0;CHECK(parseBuffer(v)==WireError::Range);       // player 0
            v=b;v[16]=0;CHECK(parseBuffer(v)==WireError::Range);v[16]=4;CHECK(parseBuffer(v)==WireError::Range);   // kind
            v=b;v[24]=9;CHECK(parseBuffer(v)==WireError::Range);                              // a ping names nobody
            v=b;v[18]=1;CHECK(parseBuffer(v)==WireError::Reserved);
            v=b;v[35]=0x7f;CHECK(parseBuffer(v)==WireError::Range);                           // a place beyond 100 km
            v=b;v.push_back(0);CHECK(parseBuffer(v)==WireError::Length);}
        g.kind=SignalKind::QuickChat;g.target=5;
        {auto b=encodeSignal(g);Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.signal.kind==SignalKind::QuickChat&&m.signal.target==5);
         auto v=b;v[24]=0;CHECK(parseBuffer(v)==WireError::Range);                            // quick chat phrase 0
         v=b;v[24]=9;CHECK(parseBuffer(v)==WireError::Range);}                                // quick chat phrase > 8
        g.kind=SignalKind::CasesChanged;g.target=0;   // cases changed: kind 80, names nobody, carries nothing
        {auto b=encodeSignal(g);Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.signal.kind==SignalKind::CasesChanged&&m.signal.target==0&&b[16]==80);
         auto v=b;v[24]=3;CHECK(parseBuffer(v)==WireError::Range);}
        g.kind=SignalKind::Like;g.target=0x99;
        {auto b=encodeSignal(g);Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.signal.kind==SignalKind::Like&&m.signal.target==0x99);
         auto v=b;for(size_t i=24;i<32;++i)v[i]=0;CHECK(parseBuffer(v)==WireError::Range);       // a like names somebody
         v=b;for(size_t i=0;i<8;++i)v[24+i]=v[8+i];CHECK(parseBuffer(v)==WireError::Range);}     // not the sender himself
        CHECK(encodeSignal(g)[6]==uint8_t(Type::Signal)&&encodeSignalled(g)[6]==uint8_t(Type::Signalled)&&uint8_t(Type::Signal)==19&&uint8_t(Type::Signalled)==20);
        g.serial=0;CHECK(throws([&]{encodeSignal(g);}));g.serial=1;g.target=0;CHECK(throws([&]{encodeSignal(g);}));
        g.kind=SignalKind::Ping;g.target=4;CHECK(throws([&]{encodeSignal(g);}));g.target=0;g.place[1]=2e5;CHECK(throws([&]{encodeSignal(g);}));}
    {   // Sending: offline nothing; online one, then none within 500 ms; 20 in a minute; the minute over, again.
        Bench t;CHECK(!t.client.signal(SignalKind::Ping,1,0,{1,2,3},t.now)&&t.take(Type::Signal).empty());
        t.online();CHECK(!t.client.signal(SignalKind::Like,1,1,{1,2,3},t.now));   // a like for himself is no signal
        CHECK(!t.client.signal(SignalKind::Ping,1,7,{1,2,3},t.now)&&t.take(Type::Signal).empty());
        CHECK(t.client.signal(SignalKind::Ping,1,0,{1,2,3},t.now));
        auto sent=t.take(Type::Signal);CHECK(sent.size()==1&&sent[0].signal.player==1&&sent[0].signal.serial==1&&sent[0].signal.place[2]==3);
        CHECK(!t.client.signal(SignalKind::Like,2,9,{1,2,3},t.now+499)&&t.take(Type::Signal).size()==1);
        uint64_t first=t.now;unsigned taken=1;
        for(unsigned i=1;i<30;++i){t.now=first+500*i;t.client.tick(t.now);t.answer(1,1,{},0,false);taken+=t.client.signal(SignalKind::Like,10+i,9,{0,0,0},t.now);}
        CHECK(taken==SignalsPerMinute&&t.take(Type::Signal).size()==SignalsPerMinute&&t.client.counters().signalsHeld>=10);
        t.now=first+SignalMinuteMs;t.client.tick(t.now);t.answer(1,1,{},0,false);CHECK(t.client.online()&&t.client.signal(SignalKind::Ping,99,0,{0,0,0},t.now));}
    {   // Receiving: from a player in the roster with his name; a like only for this player; strangers and himself nothing.
        Bench t;t.online();t.roster({{true,2,"Ann"}});
        auto signalled=[&](uint64_t source,SignalKind kind,uint64_t target,uint32_t serial){Signal k;k.player=source;k.kind=kind;k.target=target;k.serial=serial;k.place={5,6,7};
            auto b=encodeSignalled(k);t.client.receive(b.data(),b.size(),t.now);};
        signalled(2,SignalKind::Ping,0,11);signalled(9,SignalKind::Ping,0,12);signalled(1,SignalKind::Ping,0,13);
        signalled(2,SignalKind::Like,1,14);signalled(2,SignalKind::Like,3,15);signalled(2,SignalKind::QuickChat,4,17);
        auto got=t.client.takeSignals();
        CHECK(got.size()==3&&got[0].source==2&&got[0].name=="Ann"&&got[0].kind==SignalKind::Ping&&got[0].serial==11&&got[0].place[1]==6);
        CHECK(got[1].kind==SignalKind::Like&&got[1].serial==14&&got[1].target==1&&got[2].kind==SignalKind::QuickChat&&got[2].serial==17&&got[2].target==4);
        CHECK(t.client.counters().signalled==3&&t.client.counters().signalRefused==3);
        // A SIGNAL (the server's type) sent to a player is not his.
        {Signal k;k.player=2;k.serial=16;auto b=encodeSignal(k);t.client.receive(b.data(),b.size(),t.now);}CHECK(t.client.takeSignals().empty());
        for(unsigned i=0;i<SignalNewsMax+10;++i)signalled(2,SignalKind::Ping,0,100+i);
        CHECK(t.client.takeSignals().size()==SignalNewsMax);}
    {   // Blood for a downed or caught player (kinds 61 and 62): each names one player, never nobody or the sender; the
        // kinds between and after are refused; taken only by the player named.
        Signal g;g.player=5;g.kind=SignalKind::BloodGive;g.serial=0x19000007;g.target=6;g.place={1,2,3};
        for(auto kind:{SignalKind::BloodGive,SignalKind::BloodGiven,SignalKind::PullFree,SignalKind::PullHelped,SignalKind::PullOrBlood}){g.kind=kind;auto b=encodeSignal(g);Message m;
            CHECK(b[16]==uint8_t(kind)&&parseBuffer(b,m)==WireError::None&&m.signal.kind==kind&&m.signal.target==6&&m.signal.serial==0x19000007);
            auto v=b;for(size_t i=24;i<32;++i)v[i]=0;CHECK(parseBuffer(v)==WireError::Range);           // names somebody
            v=b;v[24]=5;CHECK(parseBuffer(v)==WireError::Range);}                                       // not the sender
        {auto b=encodeSignal(g);for(uint8_t k:{uint8_t(60),uint8_t(63),uint8_t(64),uint8_t(124),uint8_t(128),uint8_t(129),uint8_t(255)}){auto v=b;v[16]=k;CHECK(parseBuffer(v)==WireError::Range);}}
        CHECK(uint8_t(SignalKind::BloodGive)==61&&uint8_t(SignalKind::BloodGiven)==62&&!signalTargeted(SignalKind::Ping)&&signalTargeted(SignalKind::BloodGive));
        g.target=0;CHECK(throws([&]{encodeSignal(g);}));
        Bench t;t.online();t.roster({{true,2,"Ann"}});
        auto signalled=[&](SignalKind kind,uint64_t target,uint32_t serial){Signal k;k.player=2;k.kind=kind;k.target=target;k.serial=serial;k.place={5,6,7};
            auto b=encodeSignalled(k);t.client.receive(b.data(),b.size(),t.now);};
        signalled(SignalKind::BloodGive,3,21);signalled(SignalKind::BloodGiven,3,22);signalled(SignalKind::BloodGive,1,23);signalled(SignalKind::BloodGiven,1,24);
        auto got=t.client.takeSignals();
        CHECK(got.size()==2&&got[0].kind==SignalKind::BloodGive&&got[0].serial==23&&got[1].kind==SignalKind::BloodGiven&&got[1].serial==24&&t.client.counters().signalRefused==2);}
    {   // Carrying another player (kinds 73..76): each names one player, never nobody or the sender; the kinds around them
        // are refused; taken only by the player named.
        Signal g;g.player=5;g.serial=0x02000007;g.target=6;g.place={1,2,3};
        for(auto kind:{SignalKind::CarryAsk,SignalKind::CarryAccept,SignalKind::CarryEnd,SignalKind::CarryHold}){g.kind=kind;auto b=encodeSignal(g);Message m;
            CHECK(b[16]==uint8_t(kind)&&parseBuffer(b,m)==WireError::None&&m.signal.kind==kind&&m.signal.target==6&&m.signal.serial==0x02000007);
            auto v=b;for(size_t i=24;i<32;++i)v[i]=0;CHECK(parseBuffer(v)==WireError::Range);           // names somebody
            v=b;v[24]=5;CHECK(parseBuffer(v)==WireError::Range);                                        // not the sender
            CHECK(signalTargeted(kind));}
        {g.kind=SignalKind::CarryAsk;auto b=encodeSignal(g);for(uint8_t k:{uint8_t(4),uint8_t(63),uint8_t(72),uint8_t(77),uint8_t(255)}){auto v=b;v[16]=k;CHECK(parseBuffer(v)==WireError::Range);}}
        CHECK(uint8_t(SignalKind::CarryAsk)==73&&uint8_t(SignalKind::CarryHold)==76&&!signalKindKnown(0)&&signalKindKnown(2));
        g.target=0;CHECK(throws([&]{encodeSignal(g);}));
        Bench t;t.online();t.roster({{true,2,"Ann"}});
        auto signalled=[&](SignalKind kind,uint64_t target,uint32_t serial){Signal k;k.player=2;k.kind=kind;k.target=target;k.serial=serial;k.place={5,6,7};
            auto b=encodeSignalled(k);t.client.receive(b.data(),b.size(),t.now);};
        signalled(SignalKind::CarryAsk,3,31);signalled(SignalKind::CarryEnd,3,32);signalled(SignalKind::CarryAsk,1,33);signalled(SignalKind::CarryHold,1,34);
        auto got=t.client.takeSignals();
        CHECK(got.size()==2&&got[0].kind==SignalKind::CarryAsk&&got[0].serial==33&&got[1].kind==SignalKind::CarryHold&&got[1].serial==34&&t.client.counters().signalRefused==2);}
    {   // Jobs (kinds 113..115): the target's fields checked per kind; their own rate, apart from pings; a convoy's event
        // from a player outside the roster is taken (the server routes them by convoy), a JobJoin from him is not.
        Signal g;g.player=5;g.serial=0xdeadbeef;g.place={1,2,3};
        g.kind=SignalKind::JobJoin;g.target=jobTarget(0,1,2,0);{auto b=encodeSignal(g);Message m;CHECK(b[16]==113&&parseBuffer(b,m)==WireError::None&&m.signal.target==g.target);}
        g.kind=SignalKind::JobEvent;g.target=jobTarget(0x123456,4,7,9);{auto b=encodeSignal(g);Message m;CHECK(b[16]==114&&parseBuffer(b,m)==WireError::None&&jobTeam(m.signal.target)==0x123456&&jobField(m.signal.target)==4&&jobArg(m.signal.target)==7&&jobSeq(m.signal.target)==9);}
        g.kind=SignalKind::JobLeave;g.target=jobTarget(0x123456,1,0,0);{auto b=encodeSignal(g);Message m;CHECK(b[16]==115&&parseBuffer(b,m)==WireError::None);}
        for(auto bad:{std::pair<SignalKind,uint64_t>{SignalKind::JobJoin,jobTarget(0,0,0,0)},{SignalKind::JobJoin,jobTarget(0,JobModeLast+1,0,0)},{SignalKind::JobJoin,jobTarget(0,1,9,0)},{SignalKind::JobJoin,jobTarget(0,1,0,4)},
                      {SignalKind::JobEvent,jobTarget(0,4,0,1)},{SignalKind::JobEvent,jobTarget(7,0,0,1)},{SignalKind::JobEvent,jobTarget(7,JobEventKindLast+1,0,1)},{SignalKind::JobEvent,jobTarget(7,4,0,0)},
                      {SignalKind::JobLeave,jobTarget(0,1,0,0)},{SignalKind::JobLeave,jobTarget(7,5,0,0)},{SignalKind::JobLeave,jobTarget(7,1,0,3)}}){
            Signal k=g;k.kind=bad.first;k.target=bad.second;CHECK(throws([&]{encodeSignal(k);}));
            Signal ok=g;ok.kind=bad.first;ok.target=bad.first==SignalKind::JobJoin?jobTarget(0,1,0,0):bad.first==SignalKind::JobEvent?jobTarget(7,4,0,1):jobTarget(7,1,0,0);
            auto b=encodeSignal(ok);for(int i=0;i<8;++i)b[24+size_t(i)]=uint8_t(bad.second>>(8*i));CHECK(parseBuffer(b)==WireError::Range);}
        // Hostile mode's kinds (116, 117): a serial of a convoy id and a sequence, neither zero; the kinds after them unknown.
        for(auto kind:{SignalKind::HostileHit,SignalKind::HostileAck,SignalKind::HostileBattery}){Signal h=g;h.kind=kind;h.target=2;h.serial=hostileSerial(0x123456,7);
            auto b=encodeSignal(h);Message m;CHECK(b[16]==uint8_t(kind)&&parseBuffer(b,m)==WireError::None&&hostileTeam(m.signal.serial)==0x123456&&hostileSeq(m.signal.serial)==7);
            h.serial=hostileSerial(0,7);CHECK(throws([&]{encodeSignal(h);}));h.serial=hostileSerial(0x123456,0);CHECK(throws([&]{encodeSignal(h);}));}
        {auto b=encodeSignal(g);for(uint8_t k:{uint8_t(119),uint8_t(120)}){auto v=b;v[16]=k;CHECK(parseBuffer(v)==WireError::Range);}}
        CHECK(!signalTargeted(SignalKind::JobEvent)&&!signalTargeted(SignalKind::JobJoin));
        Bench t;t.online();
        CHECK(t.client.signal(SignalKind::JobEvent,7,jobTarget(5,2,0,1),{0,0,0},t.now)&&!t.client.signal(SignalKind::JobEvent,7,jobTarget(5,2,0,2),{0,0,0},t.now+JobEveryMs-1));
        CHECK(t.client.signal(SignalKind::Ping,1,0,{0,0,0},t.now+JobEveryMs-1));   // a ping is not held by a job's rate
        CHECK(t.client.signal(SignalKind::JobEvent,7,jobTarget(5,2,0,3),{0,0,0},t.now+JobEveryMs));
        unsigned sent=2;for(unsigned i=2;i<200;++i)sent+=t.client.signal(SignalKind::JobEvent,7,jobTarget(5,2,0,uint16_t(i+2)),{0,0,0},t.now+JobEveryMs*i);
        CHECK(sent==JobsPerMinute);
        Bench u;u.online();u.roster({{true,2,"Ann"}});
        auto signalled=[&](uint64_t source,SignalKind kind,uint64_t target){Signal k;k.player=source;k.kind=kind;k.target=target;k.serial=7;k.place={5,6,7};
            auto b=encodeSignalled(k);u.client.receive(b.data(),b.size(),u.now);};
        signalled(9,SignalKind::JobEvent,jobTarget(5,2,0,1));signalled(9,SignalKind::JobJoin,jobTarget(0,1,0,0));signalled(2,SignalKind::JobJoin,jobTarget(0,1,0,0));signalled(9,SignalKind::JobJoin,jobTarget(5,1,0,0));signalled(9,SignalKind::JobLeave,jobTarget(5,1,0,0));
        auto got=u.client.takeSignals();
        // ... and a stranger's wish to play, which the server passes on under open_play (it was dropped: live st2, nobody far away was asked), and a member's
        // JobJoin naming his convoy: the server passes it to the convoy's members only (relay.cpp; ../world/broadcast_test.cpp runUnderWay).
        CHECK(got.size()==5&&got[0].source==9&&got[0].name.empty()&&got[0].kind==SignalKind::JobEvent&&got[1].source==9&&got[1].name.empty()&&got[1].kind==SignalKind::JobJoin&&got[2].name=="Ann"&&got[3].source==9&&got[3].kind==SignalKind::JobJoin&&jobTeam(got[3].target)==5&&got[4].kind==SignalKind::JobLeave);}
}

// Odradek scans: kind 69 with its marks after the ping's bytes, byte for byte, refused when bad; the player's side sends
// one under the signals' rate and keeps the others' scans apart from pings and likes.
static void scansTest(){
    Signal g;g.player=0x1122334455667788ull;g.kind=SignalKind::Scan;g.serial=9;g.place={100,2,-50};g.range=150;
    g.marks.resize(3);
    g.marks[0].kind=ScanMarkKind::Bt;g.marks[0].place={150.25,3,-60};for(uint8_t i=0;i<16;++i)g.marks[0].id[i]=uint8_t(0xa0+i);
    g.marks[1].kind=ScanMarkKind::Bt;g.marks[1].place={-90,2,-50};   // 190 m: within range and slack
    g.marks[2].kind=ScanMarkKind::Cargo;g.marks[2].place={101,2,-49};g.marks[2].id[0]=0x78;g.marks[2].id[3]=0x12;
    CHECK(uint8_t(SignalKind::Scan)==69&&ScanHeader==48&&ScanMarkSize==32&&ScanHeader+ScanMarkSize*ScanMarksMax<=MaxDatagram);
    for(auto b:{encodeSignal(g),encodeSignalled(g)}){
        CHECK(b.size()==ScanHeader+3*ScanMarkSize&&b[16]==69&&get(b,24,8)==0&&get(b,44,2)==3&&get(b,46,2)==150);
        CHECK(b[48]==1&&get(b,49,3)==0&&int32_t(uint32_t(get(b,52,4)))==15025&&b[64]==0xa0&&b[79]==0xaf&&b[48+64]==2&&b[48+64+16]==0x78);
        Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.signal.kind==SignalKind::Scan&&m.signal.range==150&&m.signal.marks.size()==3&&m.signal.serial==9);
        if(m.signal.marks.size()==3){auto& k=m.signal.marks;
            CHECK(k[0].kind==ScanMarkKind::Bt&&k[0].id==g.marks[0].id&&std::fabs(k[0].place[0]-150.25)<1e-6&&k[1].place[0]==-90);
            CHECK(k[2].kind==ScanMarkKind::Cargo&&k[2].id==g.marks[2].id&&k[2].place[2]==-49);}
        auto v=b;v.push_back(0);CHECK(parseBuffer(v)==WireError::Length);                      // one byte more
        v=b;v.pop_back();CHECK(parseBuffer(v)==WireError::Length);                             // one byte less
        v=b;v[44]=4;CHECK(parseBuffer(v)==WireError::Length);                                  // a count the marks do not fill
        v=b;v[44]=uint8_t(ScanMarksMax+1);CHECK(parseBuffer(v)==WireError::Range);             // too many
        v=b;v[46]=v[47]=0;CHECK(parseBuffer(v)==WireError::Range);                             // range 0
        v=b;v[46]=0xe9;v[47]=0x03;CHECK(parseBuffer(v)==WireError::Range);                     // range 1001
        v=b;v[48]=0;CHECK(parseBuffer(v)==WireError::Range);v[48]=3;CHECK(parseBuffer(v)==WireError::Range);   // mark kind
        v=b;v[50]=1;CHECK(parseBuffer(v)==WireError::Reserved);
        v=b;v[24]=1;CHECK(parseBuffer(v)==WireError::Range);                                   // a scan names nobody
        v=b;v[55]=0x01;CHECK(parseBuffer(v)==WireError::Range);                                // a mark 167 km away: beyond its reach
        Buffer ping(b.begin(),b.begin()+SignalSize);CHECK(parseBuffer(ping)==WireError::Length);}   // a scan without its tail
    {   // A mark beyond the range and the slack, or with a scan of no range, is no scan; marks on a ping are no ping.
        auto h=g;h.marks[1].place={-101,2,-50};CHECK(throws([&]{encodeSignal(h);}));
        h=g;h.range=0;CHECK(throws([&]{encodeSignal(h);}));
        h=g;h.marks.resize(ScanMarksMax+1);CHECK(throws([&]{encodeSignal(h);}));
        h=g;h.kind=SignalKind::Ping;CHECK(throws([&]{encodeSignal(h);}));
        h=g;h.marks.clear();{auto b=encodeSignal(h);Message m;CHECK(b.size()==ScanHeader&&parseBuffer(b,m)==WireError::None&&m.signal.marks.empty());}
        h=g;h.marks.resize(ScanMarksMax);for(auto& k:h.marks)k.place=h.place;{auto b=encodeSignal(h);CHECK(b.size()==ScanHeader+ScanMarkSize*ScanMarksMax&&parseBuffer(b)==WireError::None);}}
    {   // Sending: offline nothing; online one, under the signals' rate (a ping right after it waits); signal() takes no scan.
        Bench t;CHECK(!t.client.scan(1,g.place,150,g.marks,t.now)&&t.take(Type::Signal).empty());
        t.online();CHECK(!t.client.signal(SignalKind::Scan,1,0,g.place,t.now)&&t.take(Type::Signal).empty());
        CHECK(!t.client.scan(1,g.place,0,g.marks,t.now)&&t.take(Type::Signal).empty());
        CHECK(t.client.scan(1,g.place,150,g.marks,t.now));
        auto sent=t.take(Type::Signal);CHECK(sent.size()==1&&sent[0].signal.kind==SignalKind::Scan&&sent[0].signal.player==1&&sent[0].signal.marks.size()==3);
        CHECK(!t.client.signal(SignalKind::Ping,2,0,{0,0,0},t.now+100)&&!t.client.scan(3,g.place,150,{},t.now+100));}
    {   // Receiving: from a player in the roster, apart from pings and likes; strangers and himself nothing; kept at most ScanNewsMax.
        Bench t;t.online();t.roster({{true,2,"Ann"}});
        auto scanned=[&](uint64_t source,uint32_t serial){auto k=g;k.player=source;k.serial=serial;auto b=encodeSignalled(k);t.client.receive(b.data(),b.size(),t.now);};
        scanned(2,11);scanned(9,12);scanned(1,13);
        {Signal k;k.player=2;k.serial=14;k.place={5,6,7};auto b=encodeSignalled(k);t.client.receive(b.data(),b.size(),t.now);}
        auto got=t.client.takeScans();auto pings=t.client.takeSignals();
        CHECK(got.size()==1&&got[0].source==2&&got[0].name=="Ann"&&got[0].serial==11&&got[0].range==150&&got[0].marks.size()==3&&got[0].place[2]==-50);
        CHECK(pings.size()==1&&pings[0].kind==SignalKind::Ping&&pings[0].serial==14);
        for(unsigned i=0;i<ScanNewsMax+5;++i)scanned(2,100+i);
        CHECK(t.client.takeScans().size()==ScanNewsMax&&t.client.takeSignals().empty());}
}

// MULE positions (types 106, 107): the layout byte for byte, every refusal, the rate, and who is taken.
static void steersTest(){
    auto pose=[](uint64_t key,double x,double y,uint8_t flags=0){SteerPose p;p.key=key;p.position={x,y,-2.5};p.heading=double(int16_t(13038))*3.14159265358979323846/32767.;p.flags=flags;return p;};   // a heading the wire carries exactly
    Steer g;g.player=5;g.sequence=9;
    {SteerGroup a;a.x=0;a.y=1;a.distance=512;a.poses={pose(3,10,140,1),pose(0xfffffffffffffull,20.25,150)};
     SteerGroup b;b.x=1;b.y=-1;b.distance=1499;b.poses={pose(2,130,-60,3)};g.groups={a,b};}
    {   auto b=encodeSteer(g);CHECK(b.size()==SteerHeader+2*SteerGroupBytes+3*SteerPoseBytes&&b.size()==steerSize(g)&&b.size()==24+24+66);
        CHECK(b[6]==106&&encodeSteered(g)[6]==107&&uint8_t(Type::Steer)==106&&uint8_t(Type::Steered)==107&&typeKnown(106)&&typeKnown(107)&&!typeKnown(105)&&!typeKnown(108)&&!typeKnown(21));
        CHECK(get(b,8,8)==5&&get(b,16,4)==9&&b[20]==2&&b[21]==3&&get(b,22,2)==0);
        CHECK(get(b,24,4)==0&&get(b,28,4)==1&&get(b,32,2)==512&&b[34]==2&&b[35]==0&&get(b,36,4)==1&&get(b,40,4)==0xffffffffu&&get(b,44,2)==1499&&b[46]==1);
        CHECK(get(b,48,7)==3&&int32_t(uint32_t(get(b,55,4)))==1000&&int32_t(uint32_t(get(b,59,4)))==14000&&int32_t(uint32_t(get(b,63,4)))==-250&&b[69]==1);
        CHECK(get(b,70,7)==0xfffffffffffffull&&get(b,92,7)==2&&b[113]==3);
        Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::Steer&&m.steer.player==5&&m.steer.sequence==9&&m.steer.groups.size()==2);
        CHECK(m.steer.groups[0].distance==512&&m.steer.groups[1].x==1&&m.steer.groups[1].y==-1&&m.steer.groups[0].poses.size()==2&&m.steer.groups[1].poses[0].key==2);
        CHECK(m.steer.groups[0].poses[1].position[0]==20.25&&std::fabs(m.steer.groups[0].poses[0].heading-1.25)<1e-3&&m.steer.groups[1].poses[0].flags==3);
        // What the server sends on is the same bytes: re-encoded from the parse, it is equal.
        auto again=encodeSteer(m.steer);CHECK(again==b);
        // Refused whole: cut, longer, reserved bytes, counts, a key, a flag, order, the same key twice, a cell or place out of range.
        Buffer v=b;v.pop_back();CHECK(parseBuffer(v)==WireError::Length);v=b;v.push_back(0);CHECK(parseBuffer(v)==WireError::Length);
        v=b;v[22]=1;CHECK(parseBuffer(v)==WireError::Reserved);v=b;v[35]=1;CHECK(parseBuffer(v)==WireError::Reserved);
        v=b;for(size_t i=8;i<16;++i)v[i]=0;CHECK(parseBuffer(v)==WireError::Range);
        v=b;v[20]=0;CHECK(parseBuffer(v)!=WireError::None);v=b;v[20]=5;CHECK(parseBuffer(v)!=WireError::None);
        v=b;v[34]=3;CHECK(parseBuffer(v)==WireError::Range);v=b;v[34]=1;CHECK(parseBuffer(v)==WireError::Range);   // the groups' poses do not add up
        v=b;for(size_t i=48;i<55;++i)v[i]=0;CHECK(parseBuffer(v)==WireError::Range);                        // key 0
        v=b;v[76]=0x10;CHECK(parseBuffer(v)==WireError::Range);                                               // a key beyond 52 bits
        v=b;v[69]=16;CHECK(parseBuffer(v)==WireError::Range);                                                 // a flag beyond the mask
        v=b;for(size_t i=0;i<7;++i)std::swap(v[48+i],v[70+i]);CHECK(parseBuffer(v)==WireError::Range);      // keys out of order within a group
        v=b;for(size_t i=0;i<7;++i)v[92+i]=v[48+i];CHECK(parseBuffer(v)==WireError::Range);                  // one key in two groups
        v=b;for(size_t i=0;i<12;++i)std::swap(v[24+i],v[36+i]);std::rotate(v.begin()+48,v.begin()+92,v.end());CHECK(parseBuffer(v)==WireError::Range);   // cells out of order
        v=b;v[58]=0x7f;CHECK(parseBuffer(v)==WireError::Range);                                               // a place beyond 100 km
        v=b;v[27]=0x7f;CHECK(parseBuffer(v)==WireError::Range);}                                              // a cell beyond it
    {   // The encoder refuses what the wire cannot carry.
        auto bad=g;bad.groups.clear();CHECK(throws([&]{encodeSteer(bad);}));
        bad=g;bad.groups[0].poses[0].key=0;CHECK(throws([&]{encodeSteer(bad);}));
        bad=g;bad.groups[0].poses[0].flags=16;CHECK(throws([&]{encodeSteer(bad);}));
        bad=g;bad.groups[0].poses[1].position[1]=2e5;CHECK(throws([&]{encodeSteer(bad);}));
        bad=g;bad.groups[1].poses[0].key=3;CHECK(throws([&]{encodeSteer(bad);}));
        bad=g;for(int i=0;i<4;++i){SteerGroup x;x.x=5+i;bad.groups.push_back(x);}CHECK(throws([&]{encodeSteer(bad);}));
        bad=g;for(uint64_t k=10;k<30;++k)bad.groups[1].poses.push_back(pose(k,0,0));CHECK(throws([&]{encodeSteer(bad);}));
        CHECK(steerCell({-0.5,127.9,0})==(std::array<int32_t,2>{-1,0})&&steerCell({128,-128,0})==(std::array<int32_t,2>{1,-1})&&steerCentre(1,-1)==(std::array<double,2>{192,-64}));}
    {   // Sending: offline nothing; online one, then none within SteerEveryMs; one again after it.
        Bench t;CHECK(!t.client.steer(g.groups,t.now)&&t.take(Type::Steer).empty());
        t.online();CHECK(t.client.steer(g.groups,t.now));
        auto sent=t.take(Type::Steer);CHECK(sent.size()==1&&sent[0].steer.player==1&&sent[0].steer.sequence==1&&sent[0].steer.groups==g.groups);
        CHECK(!t.client.steer(g.groups,t.now+SteerEveryMs-1)&&t.take(Type::Steer).size()==1);
        CHECK(t.client.steer(g.groups,t.now+SteerEveryMs));sent=t.take(Type::Steer);CHECK(sent.size()==2&&sent[1].steer.sequence==2);
        auto bad=g.groups;bad[0].poses[0].key=0;CHECK(!t.client.steer(bad,t.now+10*SteerEveryMs));
        CHECK(t.client.counters().steers==2&&t.client.counters().steerBytes==2*steerSize(g)&&t.client.counters().steersHeld==3);}
    {   // Receiving: from a player in the roster with his name; strangers and himself nothing; at most SteerNewsMax kept.
        Bench t;t.online();t.roster({{true,2,"Ann"}});
        auto steered=[&](uint64_t source){Steer k=g;k.player=source;auto b=encodeSteered(k);t.client.receive(b.data(),b.size(),t.now);};
        steered(2);steered(9);steered(1);
        auto got=t.client.takeSteers();
        CHECK(got.size()==1&&got[0].source==2&&got[0].name=="Ann"&&got[0].groups==g.groups&&got[0].sequence==9);
        CHECK(t.client.counters().steered==1&&t.client.counters().steerRefused==2&&t.client.counters().steeredBytes==steerSize(g));
        {auto b=encodeSteer(g);t.client.receive(b.data(),b.size(),t.now);}CHECK(t.client.takeSteers().empty());   // the server's type is not his
        for(unsigned i=0;i<SteerNewsMax+10;++i)steered(2);
        CHECK(t.client.takeSteers().size()==SteerNewsMax);}
}

// Enemy animation (types 116, 117): an opaque payload, 1..ActMax bytes, up and down; the client's rate and ordering.
// Sound and voice (types 120, 121): ACT's body and codec under their own types, their own rate and order on the client.
static void soundsTest(){
    std::vector<uint8_t> pay(SoundMax);for(size_t i=0;i<pay.size();++i)pay[i]=uint8_t(i*11+3);
    auto act=[&](uint64_t player,uint32_t sequence,size_t n){Act k;k.player=player;k.sequence=sequence;k.payload=pay.data();k.size=n;return k;};
    {   CHECK(uint8_t(Type::Sound)==120&&uint8_t(Type::Sounded)==121&&typeKnown(120)&&typeKnown(121)&&typeKnown(119)&&!typeKnown(124)&&SoundHeader+SoundMax<=MaxDatagram);
        auto b=encodeSound(act(5,9,3));CHECK(b.size()==SoundHeader+3&&b[6]==120&&encodeSounded(act(5,9,3))[6]==121);
        Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::Sound&&m.act.player==5&&m.act.sequence==9&&m.act.size==3&&std::equal(pay.begin(),pay.begin()+3,m.act.payload));
        auto d=encodeSounded(act(5,9,SoundMax));CHECK(parseBuffer(d,m)==WireError::None&&m.type==Type::Sounded&&m.act.size==SoundMax&&encodeSounded(m.act)==d);
        Buffer v=b;v[22]=1;CHECK(parseBuffer(v)==WireError::Reserved);v=b;v.pop_back();CHECK(parseBuffer(v)==WireError::Length);
        v=encodeSound(act(5,9,1));v.pop_back();v[20]=0;v[21]=0;CHECK(parseBuffer(v)==WireError::Range);
        CHECK(throws([&]{encodeSound(act(5,1,0));}));CHECK(throws([&]{encodeSounded(act(0,1,3));}));}
    {   Bench t;CHECK(!t.client.sound(pay.data(),3,t.now)&&t.take(Type::Sound).empty());
        t.online();CHECK(t.client.sound(pay.data(),3,t.now));
        auto sent=t.take(Type::Sound);CHECK(sent.size()==1&&sent[0].act.player==1&&sent[0].act.sequence==1&&sent[0].act.size==3);
        CHECK(!t.client.sound(pay.data(),3,t.now+SoundEveryMs-1)&&t.take(Type::Sound).size()==1);
        CHECK(t.client.sound(pay.data(),SoundMax,t.now+SoundEveryMs));
        CHECK(!t.client.sound(pay.data(),0,t.now+10*SoundEveryMs)&&!t.client.sound(pay.data(),SoundMax+1,t.now+10*SoundEveryMs)&&!t.client.sound(nullptr,3,t.now+10*SoundEveryMs));
        CHECK(t.client.counters().sounds==2&&t.client.counters().soundBytes==2*SoundHeader+3+SoundMax&&t.client.counters().soundsHeld==5&&t.client.counters().acts==0);}
    {   Bench t;t.online();t.roster({{true,2,"Ann"},{true,3,"Bob"}});
        auto sounded=[&](uint64_t source,uint32_t sequence,size_t n=4){auto b=encodeSounded(act(source,sequence,n));t.client.receive(b.data(),b.size(),t.now);};
        sounded(2,5);sounded(9,1);sounded(1,1);
        auto got=t.client.takeSounds();
        CHECK(got.size()==1&&got[0].player==2&&got[0].sequence==5&&got[0].payload==std::vector<uint8_t>(pay.begin(),pay.begin()+4));
        CHECK(t.client.counters().sounded==1&&t.client.counters().soundRefused==2&&t.client.takeActs().empty());
        sounded(2,5);sounded(2,4);CHECK(t.client.takeSounds().empty()&&t.client.counters().soundRefused==4);
        {auto b=encodeActed(act(2,60,4));t.client.receive(b.data(),b.size(),t.now);}CHECK(t.client.takeSounds().empty()&&t.client.takeActs().size()==1);   // an ACTED is not a sound
        t.roster({{false,2,"Ann"}});t.roster({{true,2,"Ann"}});sounded(2,1);CHECK(t.client.takeSounds().size()==1);   // back in the roster: his order starts again
        for(unsigned i=0;i<SoundNewsMax+10;++i)sounded(3,uint32_t(10+i));
        CHECK(t.client.takeSounds().size()==SoundNewsMax);}
}

static void actsTest(){
    std::vector<uint8_t> pay(ActMax);for(size_t i=0;i<pay.size();++i)pay[i]=uint8_t(i*7+1);
    auto act=[&](uint64_t player,uint32_t sequence,size_t n){Act k;k.player=player;k.sequence=sequence;k.payload=pay.data();k.size=n;return k;};
    {   CHECK(uint8_t(Type::Act)==116&&uint8_t(Type::Acted)==117&&typeKnown(116)&&typeKnown(117)&&!typeKnown(124)&&!typeKnown(114)&&ActHeader+ActMax<=MaxDatagram);
        auto b=encodeAct(act(5,9,3));CHECK(b.size()==ActHeader+3&&b[6]==116&&encodeActed(act(5,9,3))[6]==117);
        Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::Act&&m.act.player==5&&m.act.sequence==9&&m.act.size==3&&std::equal(pay.begin(),pay.begin()+3,m.act.payload));
        auto d=encodeActed(act(5,9,ActMax));CHECK(d.size()==ActHeader+ActMax&&parseBuffer(d,m)==WireError::None&&m.type==Type::Acted&&m.act.size==ActMax&&std::equal(pay.begin(),pay.end(),m.act.payload)&&encodeActed(m.act)==d);
        auto one=encodeAct(act(5,9,1));CHECK(parseBuffer(one,m)==WireError::None&&m.act.size==1);
        // Refused whole: size 0 and ActMax+1 (the field matching the datagram), a size that does not match, reserved bytes, player 0, a cut header.
        Buffer v=one;v.pop_back();v[20]=0;v[21]=0;CHECK(parseBuffer(v)==WireError::Range);
        v=d;v.push_back(1);v[20]=uint8_t((ActMax+1)&255);v[21]=uint8_t((ActMax+1)>>8);CHECK(parseBuffer(v)==WireError::Range);
        v=b;v.pop_back();CHECK(parseBuffer(v)==WireError::Length);v=b;v.push_back(0);CHECK(parseBuffer(v)==WireError::Length);
        v=b;v[22]=1;CHECK(parseBuffer(v)==WireError::Reserved);v=b;v[23]=1;CHECK(parseBuffer(v)==WireError::Reserved);
        v=b;for(size_t i=8;i<16;++i)v[i]=0;CHECK(parseBuffer(v)==WireError::Range);
        v=b;v.resize(ActHeader-1);CHECK(parseBuffer(v)==WireError::Length);
        CHECK(throws([&]{encodeAct(act(5,1,0));}));CHECK(throws([&]{encodeAct(act(5,1,ActMax+1));}));CHECK(throws([&]{encodeActed(act(0,1,3));}));
        Act none=act(5,1,3);none.payload=nullptr;CHECK(throws([&]{encodeAct(none);}));}
    {   // Sending: offline or invalid nothing; online one, then none within ActEveryMs; one again after it.
        Bench t;CHECK(!t.client.act(pay.data(),3,t.now)&&t.take(Type::Act).empty());
        t.online();CHECK(t.client.act(pay.data(),3,t.now));
        auto sent=t.take(Type::Act);CHECK(sent.size()==1&&sent[0].act.player==1&&sent[0].act.sequence==1&&sent[0].act.size==3);
        CHECK(!t.client.act(pay.data(),3,t.now+ActEveryMs-1)&&t.take(Type::Act).size()==1);
        CHECK(t.client.act(pay.data(),ActMax,t.now+ActEveryMs));sent=t.take(Type::Act);CHECK(sent.size()==2&&sent[1].act.sequence==2&&sent[1].act.size==ActMax);
        CHECK(!t.client.act(pay.data(),0,t.now+10*ActEveryMs)&&!t.client.act(pay.data(),ActMax+1,t.now+10*ActEveryMs)&&!t.client.act(nullptr,3,t.now+10*ActEveryMs));
        CHECK(t.client.counters().acts==2&&t.client.counters().actBytes==2*ActHeader+3+ActMax&&t.client.counters().actsHeld==5);}
    {   // Receiving: from a player in the roster; strangers and himself nothing; an old or repeated sequence nothing; a later one taken.
        Bench t;t.online();t.roster({{true,2,"Ann"},{true,3,"Bob"}});
        auto acted=[&](uint64_t source,uint32_t sequence,size_t n=4){auto b=encodeActed(act(source,sequence,n));t.client.receive(b.data(),b.size(),t.now);};
        acted(2,5);acted(9,1);acted(1,1);
        auto got=t.client.takeActs();
        CHECK(got.size()==1&&got[0].player==2&&got[0].sequence==5&&got[0].payload==std::vector<uint8_t>(pay.begin(),pay.begin()+4));
        CHECK(t.client.counters().acted==1&&t.client.counters().actRefused==2&&t.client.counters().actedBytes==ActHeader+4);
        acted(2,5);acted(2,4);CHECK(t.client.takeActs().empty()&&t.client.counters().actRefused==4);   // the same and an older one
        acted(2,6);acted(3,1);got=t.client.takeActs();CHECK(got.size()==2&&got[0].sequence==6&&got[1].player==3);   // a later one; another source has its own order
        {auto b=encodeAct(act(2,50,4));t.client.receive(b.data(),b.size(),t.now);}CHECK(t.client.takeActs().empty());   // the server's type is not his
        t.roster({{false,2,"Ann"}});t.roster({{true,2,"Ann"}});acted(2,1);CHECK(t.client.takeActs().size()==1);   // back in the roster: his order starts again
        for(unsigned i=0;i<ActNewsMax+10;++i)acted(3,uint32_t(10+i));
        CHECK(t.client.takeActs().size()==ActNewsMax);}
}

// Shots (types 118, 119): ACT's body and codec under their own types, their own rate and order on the client.
static void shotsTest(){
    std::vector<uint8_t> pay(ShotMax);for(size_t i=0;i<pay.size();++i)pay[i]=uint8_t(i*11+3);
    auto act=[&](uint64_t player,uint32_t sequence,size_t n){Act k;k.player=player;k.sequence=sequence;k.payload=pay.data();k.size=n;return k;};
    {   CHECK(uint8_t(Type::Shot)==118&&uint8_t(Type::Shotted)==119&&typeKnown(118)&&typeKnown(119)&&typeKnown(120)&&!typeKnown(124)&&ShotHeader+ShotMax<=MaxDatagram);
        auto b=encodeShot(act(5,9,3));CHECK(b.size()==ShotHeader+3&&b[6]==118&&encodeShotted(act(5,9,3))[6]==119);
        Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::Shot&&m.act.player==5&&m.act.sequence==9&&m.act.size==3&&std::equal(pay.begin(),pay.begin()+3,m.act.payload));
        auto d=encodeShotted(act(5,9,ShotMax));CHECK(parseBuffer(d,m)==WireError::None&&m.type==Type::Shotted&&m.act.size==ShotMax&&encodeShotted(m.act)==d);
        Buffer v=b;v[22]=1;CHECK(parseBuffer(v)==WireError::Reserved);v=b;v.pop_back();CHECK(parseBuffer(v)==WireError::Length);
        v=encodeShot(act(5,9,1));v.pop_back();v[20]=0;v[21]=0;CHECK(parseBuffer(v)==WireError::Range);
        CHECK(throws([&]{encodeShot(act(5,1,0));}));CHECK(throws([&]{encodeShotted(act(0,1,3));}));}
    {   Bench t;CHECK(!t.client.shot(pay.data(),3,t.now)&&t.take(Type::Shot).empty());
        t.online();CHECK(t.client.shot(pay.data(),3,t.now));
        auto sent=t.take(Type::Shot);CHECK(sent.size()==1&&sent[0].act.player==1&&sent[0].act.sequence==1&&sent[0].act.size==3);
        CHECK(!t.client.shot(pay.data(),3,t.now+ShotEveryMs-1)&&t.take(Type::Shot).size()==1);
        CHECK(t.client.shot(pay.data(),ShotMax,t.now+ShotEveryMs));
        CHECK(!t.client.shot(pay.data(),0,t.now+10*ShotEveryMs)&&!t.client.shot(pay.data(),ShotMax+1,t.now+10*ShotEveryMs)&&!t.client.shot(nullptr,3,t.now+10*ShotEveryMs));
        CHECK(t.client.counters().shots==2&&t.client.counters().shotBytes==2*ShotHeader+3+ShotMax&&t.client.counters().shotsHeld==5&&t.client.counters().acts==0);}
    {   Bench t;t.online();t.roster({{true,2,"Ann"},{true,3,"Bob"}});
        auto shotted=[&](uint64_t source,uint32_t sequence,size_t n=4){auto b=encodeShotted(act(source,sequence,n));t.client.receive(b.data(),b.size(),t.now);};
        shotted(2,5);shotted(9,1);shotted(1,1);
        auto got=t.client.takeShots();
        CHECK(got.size()==1&&got[0].player==2&&got[0].sequence==5&&got[0].payload==std::vector<uint8_t>(pay.begin(),pay.begin()+4));
        CHECK(t.client.counters().shotted==1&&t.client.counters().shotRefused==2&&t.client.takeActs().empty());
        shotted(2,5);shotted(2,4);CHECK(t.client.takeShots().empty()&&t.client.counters().shotRefused==4);
        {auto b=encodeActed(act(2,60,4));t.client.receive(b.data(),b.size(),t.now);}CHECK(t.client.takeShots().empty()&&t.client.takeActs().size()==1);   // an ACTED is not a shot
        shotted(2,6);shotted(3,1);got=t.client.takeShots();CHECK(got.size()==2&&got[0].sequence==6&&got[1].player==3);
        for(unsigned i=0;i<ShotNewsMax+10;++i)shotted(3,uint32_t(10+i));
        CHECK(t.client.takeShots().size()==ShotNewsMax);}
}
// Driven vehicles (types 122, 123): ACT's body and codec under their own types, their own rate and order on the client.
static void drivesTest(){
    std::vector<uint8_t> pay(DriveMax);for(size_t i=0;i<pay.size();++i)pay[i]=uint8_t(i*13+5);
    auto act=[&](uint64_t player,uint32_t sequence,size_t n){Act k;k.player=player;k.sequence=sequence;k.payload=pay.data();k.size=n;return k;};
    {   CHECK(uint8_t(Type::Drive)==122&&uint8_t(Type::Driven)==123&&typeKnown(122)&&typeKnown(123)&&typeKnown(121)&&!typeKnown(124)&&DriveHeader+DriveMax<=MaxDatagram);
        auto b=encodeDrive(act(5,9,3));CHECK(b.size()==DriveHeader+3&&b[6]==122&&encodeDriven(act(5,9,3))[6]==123);
        Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::Drive&&m.act.player==5&&m.act.sequence==9&&m.act.size==3&&std::equal(pay.begin(),pay.begin()+3,m.act.payload));
        auto d=encodeDriven(act(5,9,DriveMax));CHECK(parseBuffer(d,m)==WireError::None&&m.type==Type::Driven&&m.act.size==DriveMax&&encodeDriven(m.act)==d);
        Buffer v=b;v[22]=1;CHECK(parseBuffer(v)==WireError::Reserved);v=b;v.pop_back();CHECK(parseBuffer(v)==WireError::Length);
        CHECK(throws([&]{encodeDrive(act(5,1,0));}));CHECK(throws([&]{encodeDriven(act(0,1,3));}));}
    {   Bench t;CHECK(!t.client.drive(pay.data(),3,t.now)&&t.take(Type::Drive).empty());
        t.online();CHECK(t.client.drive(pay.data(),3,t.now));
        auto sent=t.take(Type::Drive);CHECK(sent.size()==1&&sent[0].act.player==1&&sent[0].act.sequence==1&&sent[0].act.size==3);
        CHECK(!t.client.drive(pay.data(),3,t.now+DriveEveryMs-1)&&t.take(Type::Drive).size()==1);
        CHECK(t.client.drive(pay.data(),DriveMax,t.now+DriveEveryMs));
        CHECK(!t.client.drive(pay.data(),0,t.now+10*DriveEveryMs)&&!t.client.drive(pay.data(),DriveMax+1,t.now+10*DriveEveryMs)&&!t.client.drive(nullptr,3,t.now+10*DriveEveryMs));
        CHECK(t.client.counters().drives==2&&t.client.counters().driveBytes==2*DriveHeader+3+DriveMax&&t.client.counters().drivesHeld==5&&t.client.counters().acts==0);}
    {   Bench t;t.online();t.roster({{true,2,"Ann"},{true,3,"Bob"}});
        auto driven=[&](uint64_t source,uint32_t sequence,size_t n=4){auto b=encodeDriven(act(source,sequence,n));t.client.receive(b.data(),b.size(),t.now);};
        driven(2,5);driven(9,1);driven(1,1);
        auto got=t.client.takeDrives();
        CHECK(got.size()==1&&got[0].player==2&&got[0].sequence==5&&got[0].payload==std::vector<uint8_t>(pay.begin(),pay.begin()+4));
        CHECK(t.client.counters().driven==1&&t.client.counters().driveRefused==2&&t.client.takeActs().empty());
        driven(2,5);driven(2,4);CHECK(t.client.takeDrives().empty()&&t.client.counters().driveRefused==4);
        {auto b=encodeActed(act(2,60,4));t.client.receive(b.data(),b.size(),t.now);}CHECK(t.client.takeDrives().empty()&&t.client.takeActs().size()==1);   // an ACTED is not a drive
        driven(2,6);driven(3,1);got=t.client.takeDrives();CHECK(got.size()==2&&got[0].sequence==6&&got[1].player==3);
        for(unsigned i=0;i<DriveNewsMax+10;++i)driven(3,uint32_t(10+i));
        CHECK(t.client.takeDrives().size()==DriveNewsMax);}
}

static void storyBossKinds(){
    CHECK(StoryBossKindFirst==110&&StoryBossKindLast==114);
    CHECK(StoryBossCatcher==110&&StoryBossWhale==111&&StoryBossTitan==112&&StoryBossHiggs==113&&StoryBossCliff==114);
    for(uint8_t k=110;k<=114;++k){
        CHECK(storyBossFightKind(k));
        Fight f;f.player=1;f.op=FightOp::Open;f.info.fight=5;f.info.kind=k;f.info.most=9;f.info.radius=300;f.info.place={1,2,3};
        auto b=encode(f);Message m;CHECK(parseBuffer(b,m)==WireError::None&&m.type==Type::Fight&&m.fight.info.kind==k);
        Offer o;o.owner=1;o.visitors=2;o.info=f.info;
        auto ob=encode(o);Message om;CHECK(parseBuffer(ob,om)==WireError::None&&om.type==Type::Offer&&om.offer.info.kind==k);
    }
    for(uint8_t k:{uint8_t(0),uint8_t(1),uint8_t(109),uint8_t(115),uint8_t(255)})CHECK(!storyBossFightKind(k));
}

int main(){
    wire();clockAndRoster();entries();state();publishing();soloStats();interpolation();fights();marks();signalsTest();scansTest();steersTest();actsTest();shotsTest();soundsTest();drivesTest();soundsTest();drivesTest();storyBossKinds();
    if(failures)return 1;
    std::puts("broadcast tests passed");return 0;
}
