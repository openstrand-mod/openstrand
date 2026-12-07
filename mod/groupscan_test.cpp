// Odradek scans in group play (groupscan.h), without a game: when a scan is read and sent (a new pulse, after its wave
// spread, at most one in a gap, never an old one), which marks go (BTs first, nearest first, none beyond the range, none
// twice, at most the wire's), how the others' scans are shown (once, never one's own, for ShowMs, a BT where this game has
// it), the line naming the scanner, and the read-only readers over a fake process memory.
#include "gamelayout.h"
#include "groupscan.h"
#include "signals.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
using namespace mod::groupscan;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"groupscan oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static std::array<uint8_t,16> uuid(uint8_t seed){std::array<uint8_t,16> u{};for(uint8_t i=0;i<16;++i)u[i]=uint8_t(seed*16+i);return u;}
static Found bt(uint8_t seed,std::array<double,3> at){Found f;f.kind=bc::ScanMarkKind::Bt;f.at=at;f.id=uuid(seed);return f;}
static Found cargo(std::array<double,3> at,uint32_t hash=0x1234){Found f;f.kind=bc::ScanMarkKind::Cargo;f.at=at;std::memcpy(f.id.data(),&hash,4);return f;}
int main(){
    const std::array<double,3> here{100,5,200};
    {   // The sender: the first count learns; a new pulse is read SettleMs after it fired, once; a newer one replaces it.
        Sender s;const uint64_t t=1000000;
        CHECK(!s.observe(t,7u,here));                                  // learned: seven old scans are not news
        CHECK(!s.observe(t+100,7u,here));
        CHECK(!s.observe(t+200,8u,here));                              // fired: its wave spreads first
        CHECK(!s.observe(t+200+SettleMs-1,8u,std::array<double,3>{1,1,1}));
        auto p=s.observe(t+200+SettleMs,8u,std::array<double,3>{1,1,1});
        CHECK(p&&p->pulse==8&&p->origin==here&&p->firedAt==t+200);    // where he was when it fired
        CHECK(!s.observe(t+300+SettleMs,8u,here));                     // once
        // Two pulses in a row: the newer is read, when the gap since the last one sent is over.
        CHECK(!s.observe(t+400+SettleMs,9u,here)&&!s.observe(t+500+SettleMs,10u,std::array<double,3>{2,2,2}));
        CHECK(!s.observe(t+199+SettleMs+SendGapMs,10u,here));
        auto q=s.observe(t+200+SettleMs+SendGapMs,10u,here);CHECK(q&&q->pulse==10&&q->origin==(std::array<double,3>{2,2,2}));
        // A pulse right after one was sent: settled before the gap is over, sent when it is.
        Sender g;CHECK(SendGapMs>SettleMs+10&&!g.observe(t,1u,here)&&!g.observe(t+10,2u,here));
        CHECK(!g.observe(t+9+SettleMs,2u,here)&&g.observe(t+10+SettleMs,2u,here));
        CHECK(!g.observe(t+20+SettleMs,3u,here)&&!g.observe(t+20+2*SettleMs,3u,here));
        CHECK(!g.observe(t+9+SettleMs+SendGapMs,3u,here)&&g.observe(t+10+SettleMs+SendGapMs,3u,here));
    }
    {   // Unreadable, lower and unknown places: learned again, never sent.
        Sender s;const uint64_t t=2000000;
        CHECK(!s.observe(t,4u,here)&&!s.observe(t+10,5u,here));
        CHECK(!s.observe(t+20,std::nullopt,here));                     // the world changed: the waiting one is dropped
        CHECK(!s.observe(t+30,9u,here)&&!s.observe(t+30+SettleMs,9u,here));   // a new world: learned
        CHECK(!s.observe(t+40+SettleMs,3u,here)&&!s.observe(t+40+2*SettleMs,3u,here));   // lower: learned
        CHECK(!s.observe(t+50+2*SettleMs,4u,std::nullopt)&&!s.observe(t+50+3*SettleMs,4u,here));   // fired with no place: not sent
        CHECK(!s.observe(t+60+3*SettleMs,5u,std::array<double,3>{std::nan(""),0,0})&&!s.observe(t+60+4*SettleMs,5u,here));
        CHECK(!s.observe(t+70+4*SettleMs,6u,here)&&s.observe(t+70+5*SettleMs,6u,here));
    }
    {   // The marks: BTs first, each kind nearest first, none beyond range + slack, none twice, at most the wire's.
        const std::array<double,3> o{0,0,0};
        auto m=compose(o,100,{cargo({30,0,0}),bt(1,{80,0,0}),cargo({10,0,0}),bt(2,{20,0,0}),bt(1,{81,0,0}),cargo({10,0,0},9),
                              bt(3,{151,0,0}),cargo({0,0,149}),bt(4,{std::nan(""),0,0})});
        CHECK(m.size()==5);
        if(m.size()==5){
            CHECK(m[0].kind==bc::ScanMarkKind::Bt&&m[0].id==uuid(2)&&m[1].id==uuid(1)&&m[1].place[0]==80);
            CHECK(m[2].kind==bc::ScanMarkKind::Cargo&&m[2].place[0]==10&&m[3].place[0]==30&&m[4].place[2]==149);}
        std::set<std::array<uint8_t,16>> ids;size_t bts=0;for(auto& k:m)if(k.kind==bc::ScanMarkKind::Bt){++bts;ids.insert(k.id);}
        CHECK(bts==2&&ids.size()==2);                                  // BT 3 beyond 150 m, BT 4 nowhere, BT 1 once
        std::vector<Found> many;for(unsigned i=0;i<60;++i)many.push_back(cargo({double(i),0,0},i+1));
        many.push_back(bt(9,{90,0,0}));
        auto full=compose(o,100,many);CHECK(full.size()==bc::ScanMarksMax&&full[0].kind==bc::ScanMarkKind::Bt&&full[1].place[0]==0&&full.back().place[0]==bc::ScanMarksMax-2);
        // What compose gives is a valid scan on the wire.
        bc::Signal k;k.player=5;k.kind=bc::SignalKind::Scan;k.serial=1;k.place=o;k.range=100;k.marks=full;
        bool ok=true;try{bc::encodeSignal(k);}catch(...){ok=false;}CHECK(ok);
        CHECK(rangeOf(std::nullopt)==DefaultRange&&rangeOf(120.4f)==120&&rangeOf(0.2f)==1&&rangeOf(5000.f)==bc::ScanRangeMax);
    }
    {   // Shown once per (sender, serial), never one's own, for ShowMs; a sender's newer scan replaces his older one.
        Shown s(42);const uint64_t t=3000000;
        Scan a;a.sender=11;a.serial=1;a.origin={0,0,0};a.range=100;a.marks.resize(2);
        a.marks[0].kind=bc::ScanMarkKind::Bt;a.marks[0].place={10,2,30};a.marks[0].id=uuid(1);
        a.marks[1].kind=bc::ScanMarkKind::Cargo;a.marks[1].place={-5,1,7};
        CHECK(s.take(a,t)&&!s.take(a,t+10)&&s.shown(t+10)==1);
        auto own=a;own.sender=42;own.serial=99;CHECK(!s.take(own,t));
        auto none=a;none.serial=2;none.sender=12;none.marks.clear();CHECK(s.take(none,t)&&s.shown(t)==1&&!s.take(none,t+1));   // told, nothing to show
        auto bad=a;bad.serial=3;bad.origin[0]=std::nan("");CHECK(!s.take(bad,t));
        auto m=s.marks(t+20);
        CHECK(m.size()==2&&m[0].x==10&&m[0].y==30&&m[0].z==2&&m[1].x==-5&&m[1].y==7&&m[1].z==1);   // game axes (z up)
        CHECK(m[0].id>>48==0x5047&&m[0].id!=m[1].id&&m[0].id==markId(11,1,0)&&markId(11,1,0)!=markId(11,2,0));
        CHECK(mod::hudmarkers::ownId(m[0].id));
        // A BT is shown where this game has it; cargo where it was sent; an unknown BT where it was sent.
        auto local=s.marks(t+20,[](const bc::ScanMark& k)->std::optional<std::array<double,3>>{
            if(k.kind==bc::ScanMarkKind::Bt&&k.id==uuid(1))return std::array<double,3>{11,31,3};
            return std::nullopt;});
        CHECK(local.size()==2&&local[0].x==11&&local[0].y==31&&local[0].z==3&&local[1].x==-5);
        auto b=a;b.serial=4;b.marks.resize(1);b.marks[0].place={50,0,50};CHECK(s.take(b,t+30)&&s.shown(t+30)==1&&s.marks(t+30).size()==1&&s.marks(t+30)[0].x==50);
        CHECK(s.shown(t+30+ShowMs-1)==1&&s.shown(t+30+ShowMs)==0&&s.marks(t+30+ShowMs).empty());
        CHECK(!s.take(b,t+40+ShowMs));                                 // remembered after it went
        Shown many;for(uint64_t k=1;k<=MaxScans+3;++k){auto c=a;c.sender=k;many.take(c,t+k);}
        CHECK(many.shown(t+100)==MaxScans&&many.marks(t+100).size()==2*MaxScans);
    }
    {   // The tally and the line.
        std::vector<bc::ScanMark> m(3);m[0].kind=bc::ScanMarkKind::Bt;m[1].kind=bc::ScanMarkKind::Bt;m[2].kind=bc::ScanMarkKind::Cargo;
        auto t=tally(m,{0,0,0},100,std::array<double,3>{30,0,40});CHECK(t.bts==2&&t.cargo==1&&t.close&&std::fabs(t.metres-50)<1e-9);
        CHECK(scanLine("Ann",t)==u"Ann scanned: 2 BTs, 1 cargo near you.");
        auto far=tally(m,{0,0,0},100,std::array<double,3>{240,0,0});CHECK(!far.close&&scanLine("Ann",far)==u"Ann scanned 240 m away: 2 BTs, 1 cargo.");
        CHECK(!tally(m,{0,0,0},100,std::array<double,3>{160.5,0,0}).close&&tally(m,{0,0,0},100,std::array<double,3>{159.5,0,0}).close);
        CHECK(scanLine("",tally({m[0]},{0,0,0},100,std::nullopt))==u"A player scanned: 1 BT.");
        CHECK(scanLine("Bob",tally({},{0,0,0},100,std::array<double,3>{1,0,0}))==u"Bob scanned: nothing found.");
        CHECK(scanLine("Cy",tally({m[2]},{0,0,0},100,std::array<double,3>{1500,0,0}))==u"Cy scanned 1.5 km away: 1 cargo.");
    }
    // The readers over a fake process memory.
    const uint64_t base=0x10000,entity=base+0x1000,state=base+0x8000,list=base+0x10000,system=base+0x12000,other=base+0x400;
    const uint64_t manager=base+0x13000,units=base+0x13800,unit=base+0x14000,actors=base+0x14800,actor0=base+0x15000,actor1=base+0x15100,locator0=base+0x16000,locator1=base+0x16100;
    // A sparse memory: pages made on the first write; a read of a page never written fails.
    std::map<uint64_t,std::vector<uint8_t>> pages;bool deny=false;
    auto at=[&](uint64_t a)->uint8_t&{auto& pg=pages[a>>12];if(pg.empty())pg.resize(4096);return pg[a&4095];};
    mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){if(deny)return false;
        for(size_t i=0;i<n;++i){auto it=pages.find((a+i)>>12);if(it==pages.end())return false;static_cast<uint8_t*>(p)[i]=it->second[(a+i)&4095];}return true;},base};
    auto putn=[&](uint64_t a,const void* v,size_t n){for(size_t i=0;i<n;++i)at(a+i)=static_cast<const uint8_t*>(v)[i];};
    auto put64=[&](uint64_t a,uint64_t v){putn(a,&v,8);};auto put32=[&](uint64_t a,uint32_t v){putn(a,&v,4);};
    auto putf=[&](uint64_t a,float v){putn(a,&v,4);};auto putd=[&](uint64_t a,double v){putn(a,&v,8);};
    {   // The reaction points the given pulse's wave reached: actors only, this pulse only, reached only, each once.
        using namespace mod::signals;
        put64(entity+PlayerState,state);put64(state+StateOwner,entity);put32(state+RevealCount,5);put64(state+RevealList,list);
        auto entry=[&](int i,uint32_t id,uint8_t point,uint32_t pulse,uint8_t reached){uint64_t e=list+uint64_t(i)*RevealStride;
            put32(e,id);at(e+RevealPoint)=point;put32(e+RevealPulse,pulse);at(e+RevealScanned)=reached;};
        entry(0,0x2001,0,8,1);entry(1,0x2002,0,7,1);entry(2,0x2003,0,8,0);entry(3,0x2004,1,8,1);entry(4,0x2001,0,8,1);
        auto r=readRevealed(s,entity,8);CHECK(r.size()==1&&r[0]==0x2001);
        CHECK(readRevealed(s,entity,7).size()==1&&readRevealed(s,entity,7)[0]==0x2002);
        put64(state+StateOwner,other);CHECK(readRevealed(s,entity,8).empty());put64(state+StateOwner,entity);   // not this porter's
        put32(state+RevealCount,RevealMax+1);CHECK(readRevealed(s,entity,8).empty());put32(state+RevealCount,5);
        CHECK(readRevealed(s,0,8).empty());deny=true;CHECK(readRevealed(s,entity,8).empty());deny=false;
        put64(base+mod::game::DSPlayerSystem::Slot,system);putf(system+ScanRange,96.5f);CHECK(readRange(s,base)&&*readRange(s,base)==96.5f);
        putf(system+ScanRange,0.f);CHECK(!readRange(s,base));putf(system+ScanRange,std::nanf(""));CHECK(!readRange(s,base));
        put64(base+mod::game::DSPlayerSystem::Slot,0);CHECK(!readRange(s,base));
    }
    {   // The gazers: the gazer unit only (by its vtable), live actors with a locator, their game actor id (+0x8, the gazer
        // class's index 8; the unit is second in the list), UUID and place.
        put64(base+0x7bbb8c0,manager);put32(manager+0x440,2);put64(manager+0x448,units);
        put64(units,base+0x13900);put64(base+0x13900,base+0x3db71b8);   // unit 0: the MULEs' (skipped)
        put64(units+8,unit);put64(unit,base+0x3da58a8);put32(unit+0x30,4);put32(unit+0x40,2);put64(unit+0x48,actors);
        put64(actors,actor0);put64(actors+8,actor1);
        at(actor0+0x20)=1;put32(actor0+0x8,(8u<<13)|4u);put64(actor0+0x18,locator0);putd(actor0+0x28,10);putd(actor0+0x30,20);putd(actor0+0x38,3);
        at(actor1+0x20)=0;put64(actor1+0x18,locator1);
        auto u=uuid(5);putn(locator0+8,u.data(),16);for(unsigned i=0;i<16;++i)at(locator1+8+i)=0;
        auto g=readGazers(s,base);
        CHECK(g.size()==1&&g[0].id==((8u<<13)|4u)&&g[0].uuid==u&&g[0].at[0]==10&&g[0].at[1]==20&&g[0].at[2]==3);
        at(actor1+0x20)=1;CHECK(readGazers(s,base).size()==1);   // live, but its locator's UUID is zero: no identity to share
        put64(unit,base+0x3da58a0);CHECK(readGazers(s,base).empty());put64(unit,base+0x3da58a8);
        put64(base+0x7bbb8c0,0);CHECK(readGazers(s,base).empty());
    }
    if(failures){std::fprintf(stderr,"%u group scan failures\n",failures);return 1;}
    std::puts("group scan tests passed");return 0;
}
