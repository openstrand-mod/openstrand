// Story bosses fought together (storyboss.h), game-free: every player runs a StoryBoss over a real broadcast client
// and a Sandbox through the real world/relay.h in memory, each on its own clock. Covers: wire format strictness,
// BT story bosses (Whale/Titan/Catcher), human bosses (Higgs/Cliff) with stagger, nearest-player owner election,
// simultaneous-start merge, active nearest-player hand-off with hysteresis (no flapping), owner death/disconnect
// takeover, rate and threshold limits on health mirroring, floor safety (never 0), no heal, no echo, no double-count
// under packet loss, safe refusal of unknown boss types (not while a fight is still starting), kind isolation, bystander refusal, and replay isolation.
// Every protection has a mutant (MUTANT_STORYBOSS_*; mod/Makefile) that this test must fail.
#include "storyboss.h"
#include "bt_layout.h"
#include "census.h"
#include "../world/relay.h"
#include "ui.h"
#include "config.h"
#include <cmath>
#include <cstdio>
#include <deque>
#include <memory>
#include <limits>
#include "../common/test_support.h"
using namespace mod;
namespace bc=ds::broadcast;

namespace {
const std::array<uint8_t,16> Build{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
// Synthetic unit RVAs, deliberately not claims about the executable (production: Higgs measured live, Cliff unknown).
// Higgs keeps his life on his actor (phase +0x154, life +0x158, phase full lives +0x160..); Cliff on his (life +0x160
// out of his config's MaxLife). Both have an entity for the position.
struct HumanWorld {
    static constexpr uint64_t Base=0x100000000ull,Manager=0x200000000ull,Units=Manager+0x1000,
        Unit=Manager+0x2000,Actors=Manager+0x3000,Actor=Manager+0x4000,Entity=Manager+0x5000,
        Config=Manager+0x6000,HiggsUnit=0x101000,CliffUnit=0x102000;
    std::map<uint64_t,uint8_t> bytes;
    storyboss::Settings settings;
    uint8_t kind;uint64_t flags;
    bool replay=false;uint64_t writes=0;
    discovery::Sampler sampler{[this](uint64_t a,void* out,size_t n){
        auto* p=static_cast<uint8_t*>(out);
        for(size_t i=0;i<n;++i){auto it=bytes.find(a+i);if(it==bytes.end())return false;p[i]=it->second;}
        return true;
    },Base};
    template<class T> void put(uint64_t a,T v){
        const auto* p=reinterpret_cast<const uint8_t*>(&v);for(size_t i=0;i<sizeof v;++i)bytes[a+i]=p[i];
    }
    explicit HumanWorld(uint8_t k):kind(k),flags(ui::bit(15)|ui::bit(k==bc::StoryBossHiggs?34:51)){
        settings.higgs=k==bc::StoryBossHiggs;settings.cliff=k==bc::StoryBossCliff;
        settings.higgsUnitRva=HiggsUnit;settings.cliffUnitRva=CliffUnit;
        put(Base+game::GameActorManager::Slot,Manager);put(Manager+game::GameActorManager::UnitCount,int32_t(1));put(Manager+game::GameActorManager::Units,Units);
        put(Units,Unit);put(Unit,Base+(k==bc::StoryBossHiggs?HiggsUnit:CliffUnit));
        put(Unit+0x40,uint32_t(1));put(Unit+0x48,Actors);put(Actors,Actor);
        put(Actor+0x20,uint8_t(1));put(Actor+0x24,uint32_t(2));put(Actor+0x68,Entity+0x20);
        put(Entity+0xc8,10.0);put(Entity+0xd0,20.0);put(Entity+0xd8,3.0);
        if(higgs()){put(Actor,Base+storyboss::higgs::ActorVtable);put(Actor+0x154,uint8_t(0));put(Actor+0x158,200.f);
            put(Actor+0x160,200.f);put(Actor+0x164,300.f);put(Actor+0x168,400.f);}
        else{put(Actor,Base+storyboss::cliff::ActorVtable);put(Actor+0xb8,Config);put(Config+0x20,200.f);put(Actor+0x160,200.f);}
    }
    bool higgs()const{return kind==bc::StoryBossHiggs;}
    storyboss::Local local(const std::array<double,3>& at={}){
        return storyboss::readLocal(sampler,Base,at,7,true,false,replay,flags,true,settings.replays,settings);
    }
    float life(){auto l=local();return l.parts.empty()?-1.f:l.parts[0].percent;}
    void hit(float percent){
        if(higgs()){uint8_t phase=0;float full=0,life=0;sampler.read(Actor+0x154,&phase,1);sampler.read(Actor+0x160+4*phase,&full,4);
            sampler.read(Actor+0x158,&life,4);put(Actor+0x158,life-full*percent/100.f);return;}
        float life=0;sampler.read(Actor+0x160,&life,4);put(Actor+0x160,life-2.f*percent);
    }
    storyboss::Api api(){storyboss::Api a;a.hurt=[this](const storyboss::Part& p,float percent){
        if(auto value=storyboss::humanWriteFor(sampler,p,percent)){put(p.address,*value);++writes;}
    };return a;}
};
struct Player {
    uint64_t id=0;
    world::RelayAddress address;
    uint64_t offset=0;
    std::array<double,3> at{};
    bool gone=false,postsLost=false;
    std::unique_ptr<bc::Client> client;
    storyboss::Sandbox game;
    std::unique_ptr<storyboss::StoryBoss> boss;
    std::vector<std::string> logs;
    bool rose=false;
    std::function<storyboss::Local()> read;
};
struct Sim {
    struct Datagram {bool up=false;world::RelayAddress address;std::vector<uint8_t> bytes;};
    uint64_t now=100000;
    std::deque<Datagram> queue;
    std::vector<std::unique_ptr<Player>> players;
    static world::RelayConfig relayConfig(){world::RelayConfig c;c.token="k";c.seed=9;c.maxPlayers=64;return c;}
    world::Relay relay{relayConfig(),[this](const world::RelayAddress& to,const uint8_t* d,size_t n){queue.push_back({false,to,{d,d+n}});}};
    uint64_t clock(const Player& p) const {return now+p.offset;}
    Player& add(uint64_t id,std::array<double,3> at,storyboss::Settings settings={}){
        auto p=std::make_unique<Player>();p->id=id;p->at=at;p->offset=id*4093;p->address={0x7f000001,uint16_t(42000+players.size())};
        auto address=p->address;
        bc::ClientConfig c;c.token="k";c.nickname="Porter "+std::to_string(id);c.id=id;c.build=Build;
        p->client=std::make_unique<bc::Client>(c,[this,address](const uint8_t* d,size_t n){queue.push_back({true,address,{d,d+n}});});
        Player* raw=p.get();
        p->boss=std::make_unique<storyboss::StoryBoss>(settings,p->game.api([this,raw]{return clock(*raw);}),[raw](const std::string& row){raw->logs.push_back(row);});
        players.push_back(std::move(p));
        return *players.back();
    }
    void step(uint64_t dt=50){
        now+=dt;
        for(auto& p:players){
            if(p->gone)continue;
            auto t=clock(*p);
            p->client->setPosition(p->at,p->game.area);
            p->client->tick(t);p->client->takeEvents();
            auto before=p->game.lives();bool was=p->game.active();
            p->boss->tick(p->read?p->read():p->game.local(p->at),*p->client,t);
            if(p->game.active()&&was&&before.size()==p->game.lives().size())
                for(size_t i=0;i<before.size();++i)if(p->game.lives()[i]>before[i]+0.001f)p->rose=true;
        }
        size_t due=queue.size();
        for(size_t i=0;i<due;++i){
            auto d=std::move(queue.front());queue.pop_front();
            if(d.up){
                bool lost=false;
                for(auto& p:players)lost=lost||(p->address==d.address&&p->postsLost&&d.bytes.size()>6&&d.bytes[6]==uint8_t(bc::Type::Post));
                if(!lost)relay.receive(d.address,d.bytes.data(),d.bytes.size(),now);
                continue;
            }
            for(auto& p:players)if(!p->gone&&p->address==d.address)p->client->receive(d.bytes.data(),d.bytes.size(),clock(*p));
        }
        relay.tick(now);
    }
    void run(uint64_t ms,uint64_t dt=50){for(uint64_t t=0;t<ms;t+=dt)step(dt);}
};
float life(const Player& p,size_t i=0){return i<p.game.lives().size()?p.game.lives()[i]:-1.f;}
float stagger(const Player& p,size_t i=0){return i<p.game.staggers().size()?p.game.staggers()[i]:-1.f;}
bool near(float a,float b,float tol=0.35f){return std::fabs(a-b)<=tol;}
}

static void formats(){
    CHECK(storyboss::catcherStoryKind(0)==bc::StoryBossCatcher&&storyboss::catcherStoryKind(1)==bc::StoryBossCatcher&&storyboss::catcherStoryKind(4)==bc::StoryBossCatcher);
    CHECK(storyboss::catcherStoryKind(2)==bc::StoryBossWhale&&storyboss::catcherStoryKind(3)==bc::StoryBossTitan&&storyboss::catcherStoryKind(5)==0);
    storyboss::State st;st.phase=storyboss::Phase::Running;st.kind=bc::StoryBossWhale;st.ownerDistance=12.4;st.lives={82.5f,0.05f};st.stagger={10.f,25.5f};
    auto b=storyboss::encode(st);auto d=storyboss::decodeState(b);
    CHECK(b.size()==16+8&&d&&d->phase==storyboss::Phase::Running&&d->kind==bc::StoryBossWhale&&std::fabs(d->ownerDistance-12.4)<=0.11&&d->lives.size()==2&&near(d->lives[0],82.5f,0.02f)&&near(d->stagger[1],25.5f,0.02f));
    for(size_t n=0;n<b.size();++n)CHECK(!storyboss::decodeState({b.begin(),b.begin()+long(n)}));
    {auto x=b;x[0]=1;CHECK(!storyboss::decodeState(x));}
    {auto x=b;x[1]=4;CHECK(!storyboss::decodeState(x));}
    {auto x=b;x[2]=1;CHECK(!storyboss::decodeState(x));}     // kind outside 110..114 refused
    {auto x=b;x[2]=115;CHECK(!storyboss::decodeState(x));}
    {auto x=b;x[5]=4;CHECK(!storyboss::decodeState(x));}     // boss phase: 0, or Higgs's 1..3
    {auto x=b;x[5]=2;auto y=storyboss::decodeState(x);CHECK(y&&y->bossPhase==2);}
    {auto p=st;p.bossPhase=3;auto y=storyboss::decodeState(storyboss::encode(p));CHECK(y&&y->bossPhase==3);}
    {auto x=b;x[8]=1;CHECK(!storyboss::decodeState(x));}     // handOffTo nonzero while Running
    // HandOff requires nonzero target.
    storyboss::State ho=st;ho.phase=storyboss::Phase::HandOff;ho.handOffTo=0;CHECK(storyboss::encode(ho).empty());
    ho.handOffTo=42;auto hb=storyboss::encode(ho);auto hd=storyboss::decodeState(hb);CHECK(hd&&hd->phase==storyboss::Phase::HandOff&&hd->handOffTo==42);

    storyboss::Report r;r.kind=bc::StoryBossHiggs;r.alive=true;r.distance=8.3;r.damage={15.25f};r.stagger={12.5f};
    auto c=storyboss::encode(r);auto e=storyboss::decodeReport(c);
    CHECK(c.size()==8+8&&e&&e->kind==bc::StoryBossHiggs&&e->alive&&std::fabs(e->distance-8.3)<=0.11&&near(e->damage[0],15.25f,0.02f)&&near(e->stagger[0],12.5f,0.02f));
    for(size_t n=0;n<c.size();++n)CHECK(!storyboss::decodeReport({c.begin(),c.begin()+long(n)}));
    {auto x=c;x[0]=99;CHECK(!storyboss::decodeReport(x));}
    {auto x=c;x[1]=109;CHECK(!storyboss::decodeReport(x));}
    {auto x=c;x[3]=4;CHECK(!storyboss::decodeReport(x));}
    {auto x=c;x[6]=4;CHECK(!storyboss::decodeReport(x));}
    {auto x=c;x[7]=1;CHECK(!storyboss::decodeReport(x));}     // reserved byte
    {auto p=r;p.bossPhase=2;auto y=storyboss::decodeReport(storyboss::encode(p));CHECK(y&&y->bossPhase==2&&!(*y==r));}
}

// Three players in the same Whale story boss fight: nearest elects as owner, damage from all players counts on one
// health bar, packet loss never heals and never double-counts, floor prevents 0 writes, bystander never joins.
static void whaleSharedFight(){
    Sim s;storyboss::Settings floored;floored.finish=false;   // the floor is what a game without the real finishing hit falls back to
    auto& a=s.add(1,{20,0,0},floored);   // 20 m from boss
    auto& b=s.add(2,{5,0,0},floored);    // 5 m from boss -> nearest!
    auto& c=s.add(3,{35,0,0},floored);   // 35 m from boss
    auto& bystander=s.add(4,{4,0,0});   // NOT in a boss fight!
    s.run(1000);
    for(auto* p:{&a,&b,&c}){p->game.setBossPos({0,0,0});p->game.start(bc::StoryBossWhale,1);}
    s.run(2500);
    // Nearest player (b) is owner, a and c joined; bystander stays Role::None.
    CHECK(b.boss->role()==storyboss::Role::Owner);
    CHECK(a.boss->joined()&&a.boss->owner()==2);
    CHECK(c.boss->joined()&&c.boss->owner()==2);
    CHECK(bystander.boss->role()==storyboss::Role::None&&bystander.game.writes==0);
    // Visitor a hits for 15%, owner b hits for 20%, visitor c hits for 10% -> all converge to 55%!
    a.game.hit(0,15.f);s.run(1500);
    CHECK(near(life(b),85.f)&&near(life(a),85.f)&&near(life(c),85.f));
    b.game.hit(0,20.f);s.run(1500);
    CHECK(near(life(b),65.f)&&near(life(a),65.f)&&near(life(c),65.f));
    c.game.hit(0,10.f);s.run(1500);
    CHECK(near(life(b),55.f)&&near(life(a),55.f)&&near(life(c),55.f));
    CHECK(near(float(a.boss->damage().own),15)&&near(float(b.boss->damage().own),20)&&near(float(c.boss->damage().own),10));
    CHECK(near(float(a.boss->damage().total),45)&&near(float(b.boss->damage().total),45)&&near(float(c.boss->damage().total),45));
    // Verify no echo runaway and no double-counting on repeated reports.
    s.run(3000);
    CHECK(near(life(b),55.f)&&near(life(a),55.f)&&near(life(c),55.f));
    // Packet loss on visitor a: a hits for 8% while posts are lost -> owner's higher state (55%) must NEVER heal a (47%).
    a.postsLost=true;a.game.hit(0,8.f);s.run(1500);
    CHECK(near(life(a),47.f)&&near(life(b),55.f)&&a.game.heals==0&&!a.rose);
    // Link recovers -> a's 8% arrives once -> all converge to 47%.
    a.postsLost=false;s.run(1500);
    CHECK(near(life(b),47.f)&&near(life(a),47.f)&&near(life(c),47.f));
    // Floor safety: combined hits from a and c exceed remaining 47% life -> owner clamped to Floor (0.05%), NEVER 0.
    a.game.hit(0,30.f);c.game.hit(0,30.f);s.run(1500);
    CHECK(near(life(b),storyboss::Floor,0.02f)&&b.game.active()&&b.game.unkillable==0);
    CHECK(near(life(c),storyboss::Floor,0.02f)&&c.game.active()&&c.game.unkillable==0);
    for(auto* p:{&a,&b,&c})CHECK(p->game.heals==0&&p->game.unkillable==0&&!p->rose);
}

// Human boss (Higgs) with stagger gauge sync + kind isolation (Titan does not join Higgs, replay does not join).
static void humanBossAndIsolation(){
    Sim s;storyboss::Settings humans;humans.higgs=true;
    auto& h1=s.add(10,{3,0,0},humans);
    auto& h2=s.add(11,{12,0,0},humans);
    auto& titan=s.add(12,{4,0,0});
    auto& replay=s.add(13,{5,0,0});
    s.run(1000);
    h1.game.setBossPos({0,0,0});h1.game.start(bc::StoryBossHiggs,1,true,true);
    h2.game.setBossPos({0,0,0});h2.game.start(bc::StoryBossHiggs,1,true,true);
    s.run(1500);
    // Start Titan and Replay while Higgs is already broadcasting Offers, so kind/replay isolation is tested against live Offers.
    titan.game.setBossPos({0,0,0});titan.game.start(bc::StoryBossTitan,1,true,false);
    replay.game.setBossPos({0,0,0});replay.game.isReplay=true;replay.game.start(bc::StoryBossHiggs,1,true,true);
    s.run(2000);
    CHECK(h1.boss->role()==storyboss::Role::Owner&&h2.boss->joined()&&h2.boss->owner()==10);
    // Titan owns its own Titan fight and NEVER joins Higgs.
    CHECK(titan.boss->role()==storyboss::Role::Owner&&titan.boss->kind()==bc::StoryBossTitan);
    // Private-room replay NEVER hosts or joins story bosses.
    CHECK(replay.boss->role()==storyboss::Role::None&&replay.game.writes==0);
    // Health + stagger sync between h1 and h2; Titan unaffected.
    h2.game.hit(0,12.f);h2.game.addStagger(0,30.f);s.run(1500);
    CHECK(near(life(h1),88.f)&&near(life(h2),88.f)&&near(stagger(h1),30.f)&&near(stagger(h2),30.f));
    CHECK(near(life(titan),100.f)&&titan.game.writes==0);
}

// ---- The boss mirror and the hit ring on the wire (State flags bit 1, Report flags bit 2), and the owner taking a visitor's hits ----
static storyboss::Mirror aMirror(){
    storyboss::Mirror m;m.state=1;m.flags=0x4000;m.pos={123.45,-67.89,10.01};m.yaw=1.25f;m.vel={1.5f,-2.25f,0.f};m.poseKnown=true;return m;
}
static void mirrorWire(){
    storyboss::State s;s.kind=bc::StoryBossCliff;s.lives={80.f};s.mirror=storyboss::quantised(aMirror());
    auto b=storyboss::encode(s);
    CHECK(!b.empty()&&b.size()==16+2+storyboss::MirrorBytes&&(b[4]&2)!=0);
    auto d=storyboss::decodeState(b);
    CHECK(d&&d->mirror&&*d->mirror==*s.mirror&&std::fabs(d->mirror->pos[0]-123.45)<0.006&&std::fabs(d->mirror->vel[1]+2.25f)<0.006f);
    auto m=*s.mirror;m.defeated=true;m.hidden=true;m.immune=true;s.mirror=m;
    d=storyboss::decodeState(storyboss::encode(s));CHECK(d&&d->mirror&&d->mirror->defeated&&d->mirror->hidden&&d->mirror->immune&&!d->mirror->asleep);
    auto bad=b;bad.pop_back();CHECK(!storyboss::decodeState(bad));                       // a short block
    bad=b;bad.push_back(0);CHECK(!storyboss::decodeState(bad));                          // a stray byte
    bad=b;bad[16+2]|=0x80;CHECK(!storyboss::decodeState(bad));                           // an unknown mirror flag
    bad=b;bad[16+2+1]=16;CHECK(!storyboss::decodeState(bad));                            // a state out of range
    bad=b;bad[2]=bc::StoryBossWhale;CHECK(!storyboss::decodeState(bad));                 // a catcher carries no mirror
    storyboss::State w;w.kind=bc::StoryBossWhale;w.lives={50.f};w.mirror=aMirror();CHECK(storyboss::encode(w).empty());
    storyboss::State nan;nan.kind=bc::StoryBossCliff;nan.lives={50.f};auto nm=aMirror();nm.pos[0]=NAN;nan.mirror=nm;CHECK(storyboss::encode(nan).empty());
    storyboss::State plain;plain.kind=bc::StoryBossCliff;plain.lives={50.f};CHECK(storyboss::encode(plain).size()==18);   // without it: the old size
}
static storyboss::Hit aHit(uint32_t seq,uint16_t attack=0x47,float amount=12.5f,uint8_t kind=0){
    storyboss::Hit h;h.seq=seq;h.attack=attack;h.amount=amount;h.part=3;h.offset={0.5f,-1.25f,2.f};h.kind=kind;return h;
}
static void hitWire(){
    storyboss::Report r;r.kind=bc::StoryBossHiggs;r.damage={5.f};r.hits={aHit(7),aHit(8,0x104,40.f),aHit(9,0x104,500.f,mod::bossmirror::HitKindHiggsFinish)};
    auto b=storyboss::encode(r);
    CHECK(!b.empty()&&(b[3]&4)!=0&&b.size()==8+4+1+3*storyboss::HitBytes&&storyboss::HitBytes==21);
    auto d=storyboss::decodeReport(b);
    CHECK(d&&d->hits.size()==3&&d->hits[0]==r.hits[0]&&d->hits[1].attack==0x104&&d->hits[1].amount==40.f&&std::fabs(d->hits[0].offset[1]+1.25f)<0.006f);
    CHECK(d->hits[2].kind==mod::bossmirror::HitKindHiggsFinish&&d->hits[2].seq==9);
    auto bad=b;bad[8+4]=0;CHECK(!storyboss::decodeReport(bad));                          // 0 hits flagged
    bad=b;bad[8+4]=5;CHECK(!storyboss::decodeReport(bad));                               // more than the ring
    bad=b;bad.pop_back();CHECK(!storyboss::decodeReport(bad));
    bad=b;bad[1]=bc::StoryBossWhale;CHECK(!storyboss::decodeReport(bad));               // a catcher's report carries no hits
    storyboss::Report many=r;many.hits.assign(storyboss::HitsMax+1,aHit(1));CHECK(storyboss::encode(many).empty());
    storyboss::Report nan=r;nan.hits[0].amount=NAN;CHECK(storyboss::encode(nan).empty());
    storyboss::Report whale;whale.kind=bc::StoryBossWhale;whale.damage={5.f};whale.hits={aHit(1)};CHECK(storyboss::encode(whale).empty());
    storyboss::Report plain;plain.kind=bc::StoryBossHiggs;plain.damage={5.f};CHECK(storyboss::encode(plain).size()==12);
    // a hit's kind is 0 or Higgs's kind-6 finish only; a Cliff report or another kind is refused on the wire
    storyboss::Report cliff;cliff.kind=bc::StoryBossCliff;cliff.damage={5.f};cliff.hits={aHit(1,0x47,1.f,mod::bossmirror::HitKindHiggsFinish)};
    CHECK(storyboss::encode(cliff).empty());
    storyboss::Report badKind=r;badKind.hits={aHit(1,0x104,1.f,1)};CHECK(storyboss::encode(badKind).empty());
    auto badK=b;badK[8+4+1+storyboss::HitBytes*2+20]=1;CHECK(!storyboss::decodeReport(badK));
    auto cliffWire=b;cliffWire[1]=bc::StoryBossCliff;CHECK(!storyboss::decodeReport(cliffWire));
}
static void relayedHits(){
    Sim s;storyboss::Settings humans;humans.cliff=true;
    auto& own=s.add(10,{3,0,0},humans);auto& vis=s.add(11,{12,0,0},humans);
    s.run(1000);
    storyboss::Mirror m;m.state=1;
    own.game.setBossPos({0,0,0});own.game.start(bc::StoryBossCliff,1,true,false);own.game.mirror=m;own.game.bossLife=500;
    vis.game.setBossPos({0,0,0});vis.game.start(bc::StoryBossCliff,1,true,false);vis.game.mirror=m;
    s.run(2500);
    CHECK(own.boss->role()==storyboss::Role::Owner&&vis.boss->joined());
    // the owner's frame reaches the visitor: his copy knows where the boss is
    CHECK(vis.boss->ownerFrame().have&&vis.boss->ownerFrame().mirror.state==1);
    // a hit lands on the visitor's copy: the owner's game is handed it once, though it rides in several reports
    auto t=s.clock(vis);vis.boss->noteHit(aHit(0),t);s.run(1500);
    CHECK(own.game.hitsApplied.size()==1&&own.game.hitsApplied[0].attack==0x47&&std::fabs(own.game.hitsApplied[0].amount-12.5f/1.5f)<0.01f);
    CHECK(own.boss->counters().hitsApplied==1&&own.boss->counters().hitsDup>=1);
    // refusals: an attack no hit carries, a far point, an amount out of range, a dead boss, an asleep boss
    auto before=own.game.hitsApplied.size();
    vis.boss->noteHit(aHit(0,0x180),s.clock(vis));s.run(600);
    auto far=aHit(0);far.offset={20,0,0};vis.boss->noteHit(far,s.clock(vis));s.run(600);
    vis.boss->noteHit(aHit(0,0x47,900.f),s.clock(vis));s.run(600);
    CHECK(own.game.hitsApplied.size()==before&&own.boss->counters().hitsRefused>=3);
    auto dead=m;dead.state=2;own.game.mirror=dead;vis.boss->noteHit(aHit(0),s.clock(vis));s.run(600);CHECK(own.game.hitsApplied.size()==before);
    auto asleep=m;asleep.asleep=true;own.game.mirror=asleep;vis.boss->noteHit(aHit(0),s.clock(vis));s.run(600);CHECK(own.game.hitsApplied.size()==before);
    own.game.mirror=m;
    // the crowd: with one visitor in the fight the hit counts 1/1.5 of what it did in the visitor's game
    CHECK(own.game.hitsApplied.empty()||std::fabs(own.game.hitsApplied[0].amount-12.5f/1.5f)<0.01f);
    CHECK(own.boss->activePlayers(s.clock(own))==2&&std::fabs(own.boss->activeDamageScale(s.clock(own))-1.f/1.5f)<1e-5f);
    CHECK(vis.boss->activePlayers(s.clock(vis))==0&&vis.boss->activeDamageScale(s.clock(vis))==1.f);
    // A second visitor brings activePlayers to 3 -> scale 0.5; with group_boss_scale off the owner stays at 1.0.
    {Sim q;storyboss::Settings off=humans;off.scale=false;
     auto& o3=q.add(20,{2,0,0},humans);auto& v3a=q.add(21,{10,0,0},humans);auto& v3b=q.add(22,{14,0,0},humans);
     q.run(1000);
     for(auto* p:{&o3,&v3a,&v3b}){p->game.setBossPos({0,0,0});p->game.start(bc::StoryBossCliff,1,true,false);p->game.mirror=m;p->game.bossLife=500;}
     q.run(2500);
     CHECK(o3.boss->role()==storyboss::Role::Owner&&v3a.boss->joined()&&v3b.boss->joined());
     CHECK(o3.boss->activePlayers(q.clock(o3))==3&&std::fabs(o3.boss->activeDamageScale(q.clock(o3))-0.5f)<1e-5f);
     CHECK(v3a.boss->activeDamageScale(q.clock(v3a))==1.f&&v3b.boss->activeDamageScale(q.clock(v3b))==1.f);
     // Visitors going silent past VisitorFreshMs returns solo scale 1.0.
     v3a.gone=true;v3b.gone=true;q.run(storyboss::VisitorFreshMs+500);
     CHECK(o3.boss->activePlayers(q.clock(o3))==1&&o3.boss->activeDamageScale(q.clock(o3))==1.f);
     // Scale explicitly disabled: stays 1.0 even with a fresh visitor.
     Sim r;auto& oOff=r.add(30,{2,0,0},off);auto& vOff=r.add(31,{10,0,0},off);r.run(1000);
     for(auto* p:{&oOff,&vOff}){p->game.setBossPos({0,0,0});p->game.start(bc::StoryBossCliff,1,true,false);p->game.mirror=m;p->game.bossLife=500;}
     r.run(2500);
     CHECK(oOff.boss->role()==storyboss::Role::Owner&&vOff.boss->joined());
     CHECK(oOff.boss->activePlayers(r.clock(oOff))==2&&oOff.boss->activeDamageScale(r.clock(oOff))==1.f);
     vOff.boss->noteHit(aHit(0),r.clock(vOff));r.run(1500);
     CHECK(oOff.game.hitsApplied.size()==1&&std::fabs(oOff.game.hitsApplied[0].amount-12.5f)<0.01f);}
    // the lethal guard: a hit while the boss's life is at 1 is refused unless group_boss_hits_lethal
    own.game.bossLife=1;vis.boss->noteHit(aHit(0),s.clock(vis));s.run(600);CHECK(own.game.hitsApplied.size()==before);
    own.game.bossLife=500;
    // a delivery that fails is counted, not repeated
    own.game.applyOk=false;vis.boss->noteHit(aHit(0),s.clock(vis));s.run(600);
    CHECK(own.game.hitsApplied.size()==before&&own.boss->counters().hitsRefused>=6);
    own.game.applyOk=true;
    // more than 10 a second from one visitor: the rest are refused
    size_t applied=own.game.hitsApplied.size();
    for(int i=0;i<30;++i){vis.boss->noteHit(aHit(0),s.clock(vis));s.run(50);}
    CHECK(own.game.hitsApplied.size()-applied<=16&&own.game.hitsApplied.size()-applied>=8);
}
static void lifeHeldByTheEngine(){
    Sim s;auto& own=s.add(10,{3,0,0});auto& vis=s.add(11,{12,0,0});s.run(1000);
    own.game.setBossPos({0,0,0});own.game.start(bc::StoryBossWhale,1,true,false);vis.game.setBossPos({0,0,0});vis.game.start(bc::StoryBossWhale,1,true,false);
    s.run(2500);CHECK(vis.boss->joined());
    // the mirror engine writes the copy's life (the owner's): this game's observation of that is not damage it dealt
    vis.boss->setLifeOwned(true);vis.game.hit(0,20.f);s.run(1500);
    CHECK(near(life(own),100.f));
    vis.boss->setLifeOwned(false);vis.game.hit(0,10.f);s.run(1500);
    CHECK(near(life(own),90.f));
}
static void catcherFinish(){
    Sim s;
    auto& own=s.add(10,{3,0,0});auto& vis=s.add(11,{12,0,0});
    s.run(1000);
    own.game.setBossPos({0,0,0});own.game.start(bc::StoryBossCatcher,1,true,false);
    vis.game.setBossPos({0,0,0});vis.game.start(bc::StoryBossCatcher,1,true,false);
    s.run(2500);
    CHECK(vis.boss->joined());
    own.game.hit(0,30.f);vis.game.hit(0,99.f);s.run(2000);   // the visitor takes nearly all of his catcher's life off
    // his damage reaches the end: the owner's catcher is finished by a real hit, not left at the floor
        CHECK(own.game.finishes==1&&own.boss->counters().finishes==1&&life(own)==0.f);
    // the live sequence: 10 by the owner, 15 by the visitor, then the rest of the visitor's life: its report's remainder (75 - 74.95) is a float
    // above the floor, and the finishing hit still lands
    Sim u;auto& o4=u.add(10,{3,0,0});auto& v4=u.add(11,{12,0,0});u.run(1000);
    o4.game.setBossPos({0,0,0});o4.game.start(bc::StoryBossCatcher,1,true,false);v4.game.setBossPos({0,0,0});v4.game.start(bc::StoryBossCatcher,1,true,false);
    u.run(2500);o4.game.hit(0,10.f);u.run(1500);v4.game.hit(0,15.f);u.run(1500);v4.game.hit(0,74.95f);u.run(1500);   // before FloorFinishMs could end it instead
    CHECK(o4.game.finishes==1&&life(o4)==0.f&&o4.game.finishesAtFloor==1);   // the part was at the floor when the finishing hit landed
    // the owner's catcher ended and its fight closed: the visitor's game is told, to end its own catcher the same way
    u.run(1500);CHECK(v4.boss->takeOwnerDefeated());
    // the live ending: the boss fight flag stays on through the ending cutscene with no catcher left, so the owner only closes the fight
    Sim w;auto& o5=w.add(10,{3,0,0});auto& v5=w.add(11,{12,0,0});w.run(1000);o5.game.lingerOnFinish=true;
    o5.game.setBossPos({0,0,0});o5.game.start(bc::StoryBossCatcher,1,true,false);v5.game.setBossPos({0,0,0});v5.game.start(bc::StoryBossCatcher,1,true,false);
    w.run(2500);o5.game.hit(0,10.f);w.run(1500);v5.game.hit(0,15.f);w.run(1500);v5.game.hit(0,74.95f);w.run(5000);
    CHECK(o5.game.finishes==1&&v5.boss->takeOwnerDefeated());
    // a finish that does not deliver falls back to the floor (a catcher is never written to 0)
    Sim t;auto& o2=t.add(10,{3,0,0});auto& v2=t.add(11,{12,0,0});t.run(1000);
    o2.game.setBossPos({0,0,0});o2.game.start(bc::StoryBossCatcher,1,true,false);v2.game.setBossPos({0,0,0});v2.game.start(bc::StoryBossCatcher,1,true,false);
    t.run(2500);o2.game.finishOk=false;o2.game.hit(0,30.f);v2.game.hit(0,99.f);t.run(2000);
    CHECK(o2.game.finishes==0&&o2.boss->counters().finishFailed==1&&near(life(o2),storyboss::Floor,0.02f));
    // the owner's own hits leave a rest under the floor (order 16: 14 hits of 1/14): a visitor has nothing left to take off, the owner's game ends it
    Sim f;auto& o6=f.add(10,{3,0,0});auto& v6=f.add(11,{12,0,0});f.run(1000);
    for(auto* p:{&o6,&v6}){p->game.setBossPos({0,0,0});p->game.start(bc::StoryBossCatcher,1,true,false);}
    f.run(2500);o6.game.hit(0,99.98f);f.run(1000);CHECK(o6.game.finishes==0);f.run(3000);CHECK(o6.game.finishes==1&&life(o6)==0.f);
    // alone it stays the game's own business
    Sim g;auto& o7=g.add(10,{3,0,0});g.run(1000);o7.game.setBossPos({0,0,0});o7.game.start(bc::StoryBossCatcher,1,true,false);
    g.run(2500);o7.game.hit(0,99.98f);g.run(5000);CHECK(o7.game.finishes==0);
    // a human boss is never finished this way (its hits go through the hit ring)
    Sim h;storyboss::Settings humans;humans.cliff=true;auto& o3=h.add(10,{3,0,0},humans);auto& v3=h.add(11,{12,0,0},humans);h.run(1000);
    o3.game.setBossPos({0,0,0});o3.game.start(bc::StoryBossCliff,1,true,false);v3.game.setBossPos({0,0,0});v3.game.start(bc::StoryBossCliff,1,true,false);
    h.run(2500);v3.game.hit(0,99.f);h.run(2000);CHECK(o3.game.finishes==0);
}

// The story catcher's ownership: no distance hand-off (each game's catcher hunts its own Sam) unless the visitors' copies
// follow the owner's, still a hand-off when the owner dies; and after the owner's catcher is defeated, a visitor whose own catcher is still being finished elects nothing for
// DefeatQuietMs (then a boss that is still there is fought again).
static bool loggedRefusal(const Player& p);static bool refusalNotice(Player& p);
static void placeWire(){
    storyboss::Mirror m;m.pos={-1917.51,-653.73,144.99};m.yaw=1.25f;m.vel={2.5f,-1.f,0.f};
    auto b=storyboss::encodePlace(bc::StoryBossCatcher,m);CHECK(b.size()==storyboss::PlaceBytes&&b[0]==storyboss::PlaceFormat);
    auto d=storyboss::decodePlace(b);CHECK(d&&d->first==bc::StoryBossCatcher&&d->second.poseKnown&&near(float(d->second.pos[0]),-1917.51f,0.01f)&&near(float(d->second.pos[2]),144.99f,0.01f)
        &&near(d->second.yaw,1.25f,0.01f)&&near(d->second.vel[0],2.5f,0.01f));
    // an older build's state decoder skips it; a wrong size, format or kind is refused; a point out of range is not sent
    CHECK(!storyboss::decodeState(b));
    {auto x=b;x.pop_back();CHECK(!storyboss::decodePlace(x));}
    {auto x=b;x[1]=7;CHECK(!storyboss::decodePlace(x));}
    {auto x=m;x.pos[0]=3e6;CHECK(storyboss::encodePlace(bc::StoryBossCatcher,x).empty());}
}
static void catcherOwnership(){
    Sim s;auto& a=s.add(1,{5,0,0});auto& b=s.add(2,{12,0,0});s.run(1000);
    for(auto* p:{&a,&b}){p->game.setBossPos({0,0,0});p->game.start(bc::StoryBossCatcher,1,true,false);}
    s.run(2500);CHECK(a.boss->role()==storyboss::Role::Owner&&b.boss->joined());
    s.run(storyboss::HandOffCooldownMs+500);
    a.at={60,0,0};b.at={2,0,0};s.run(6000);
    CHECK(a.boss->role()==storyboss::Role::Owner&&a.boss->counters().handOffsSent==0&&b.boss->joined());
    a.game.dead=true;s.run(2000);
    CHECK(b.boss->role()==storyboss::Role::Owner&&b.boss->counters().handOffsTaken>=1);
    // With the visitors' copies following the owner's catcher (its place in the owner's frames), the catcher is handed off by
    // distance: the boss runs in the game of the Sam it is nearest.
    {Sim c;auto& a2=c.add(1,{5,0,0});auto& b2=c.add(2,{12,0,0});c.run(1000);
     for(auto* p:{&a2,&b2}){p->game.setBossPos({0,0,0});p->game.start(bc::StoryBossCatcher,1,true,false);p->game.copiesFollow=true;
         storyboss::Mirror m;m.poseKnown=true;m.pos={1,2,3};p->game.mirror=m;}
     c.run(2500);CHECK(a2.boss->role()==storyboss::Role::Owner&&b2.boss->joined());
     CHECK(b2.boss->ownerFrame().placeAt&&b2.boss->ownerFrame().mirror.poseKnown&&near(float(b2.boss->ownerFrame().mirror.pos[1]),2.f)&&b2.boss->counters().placesTaken>0);
     // still: sent once a second; moving: every PlaceEveryMs
     {const auto before=a2.boss->counters().places;c.run(2000);const auto still=a2.boss->counters().places-before;CHECK(still>=1&&still<=3);
      for(int i=0;i<10;++i){storyboss::Mirror m;m.poseKnown=true;m.pos={1.0+i,2,3};a2.game.mirror=m;c.run(200);}
      CHECK(a2.boss->counters().places-before-still>=8&&near(float(b2.boss->ownerFrame().mirror.pos[0]),10.f));}
     c.run(storyboss::HandOffCooldownMs+500);a2.at={60,0,0};b2.at={2,0,0};c.run(6000);
     CHECK(b2.boss->role()==storyboss::Role::Owner&&b2.boss->counters().handOffsTaken>=1&&a2.boss->joined());}
    // The titan and the whale too: their place goes out and they are handed off by distance only while the copies follow.
    for(uint8_t kind:{bc::StoryBossTitan,bc::StoryBossWhale}){
     CHECK(storyboss::placedKind(kind)&&!storyboss::placedKind(bc::StoryBossHiggs)&&!storyboss::placedKind(bc::StoryBossCliff));
     Sim c;auto& a2=c.add(1,{5,0,0});auto& b2=c.add(2,{40,0,0});c.run(1000);
     for(auto* p:{&a2,&b2}){p->game.setBossPos({0,0,0});p->game.start(kind,1,true,false);
         storyboss::Mirror m;m.poseKnown=true;m.pos={1,2,3};p->game.mirror=m;}
     c.run(2500);CHECK(a2.boss->role()==storyboss::Role::Owner&&b2.boss->joined());
     c.run(storyboss::HandOffCooldownMs+500);a2.at={40,0,0};b2.at={2,0,0};c.run(6000);
     CHECK(a2.boss->role()==storyboss::Role::Owner&&a2.boss->counters().handOffsSent==0);   // each game's own boss: no hand-off
     for(auto* p:{&a2,&b2})p->game.copiesFollow=true;
     c.run(1000);CHECK(b2.boss->counters().placesTaken>0&&b2.boss->ownerFrame().mirror.poseKnown);   // before the 2 s hold hands it over
     c.run(6000);CHECK(b2.boss->role()==storyboss::Role::Owner&&a2.boss->counters().handOffsSent==1);}
    // The catcher at the owner's heels (4 m) and another Sam right at it (0.5 m): a 15 m margin would never hand it over; the
    // catcher's is a quarter of the owner's distance (at least 3 m). Never while the owner or the nearer Sam is caught.
    {CHECK(storyboss::handOffMargin(bc::StoryBossCatcher,4)==storyboss::CatcherMarginMinM&&storyboss::handOffMargin(bc::StoryBossCatcher,40)==10
           &&storyboss::handOffMargin(bc::StoryBossCatcher,400)==storyboss::HandOffMarginMetres&&storyboss::handOffMargin(bc::StoryBossWhale,4)==storyboss::HandOffMarginMetres);
     Sim c;auto& a2=c.add(1,{4,0,0});auto& b2=c.add(2,{12,0,0});c.run(1000);
     for(auto* p:{&a2,&b2}){p->game.setBossPos({0,0,0});p->game.start(bc::StoryBossCatcher,1,true,false);p->game.copiesFollow=true;}
     c.run(2500);CHECK(a2.boss->role()==storyboss::Role::Owner&&b2.boss->joined());
     c.run(storyboss::HandOffCooldownMs+500);
     a2.game.caught=true;b2.at={0.5,0,0};c.run(6000);
     CHECK(a2.boss->role()==storyboss::Role::Owner&&a2.boss->counters().handOffsSent==0);
     a2.game.caught=false;b2.game.caught=true;c.run(6000);
     CHECK(a2.boss->role()==storyboss::Role::Owner&&a2.boss->counters().handOffsSent==0);
     b2.game.caught=false;c.run(6000);
     CHECK(b2.boss->role()==storyboss::Role::Owner&&a2.boss->counters().handOffsSent==1&&a2.boss->joined());}
    // Never while the owner's catcher attacks (enemyattack.h): the attack ends in the owner's game first.
    {Sim c;auto& a2=c.add(1,{4,0,0});auto& b2=c.add(2,{12,0,0});c.run(1000);
     for(auto* p:{&a2,&b2}){p->game.setBossPos({0,0,0});p->game.start(bc::StoryBossCatcher,1,true,false);p->game.copiesFollow=true;}
     c.run(2500);CHECK(a2.boss->role()==storyboss::Role::Owner&&b2.boss->joined());
     c.run(storyboss::HandOffCooldownMs+500);
     a2.game.attacking=true;b2.at={0.5,0,0};c.run(6000);
     CHECK(a2.boss->role()==storyboss::Role::Owner&&a2.boss->counters().handOffsSent==0);
     a2.game.attacking=false;c.run(6000);
     CHECK(b2.boss->role()==storyboss::Role::Owner&&a2.boss->counters().handOffsSent==1);}
    // the quiet after a defeat
    Sim u;auto& o=u.add(10,{3,0,0});auto& v=u.add(11,{12,0,0});u.run(1000);
    o.game.setBossPos({0,0,0});o.game.start(bc::StoryBossCatcher,1,true,false);v.game.setBossPos({0,0,0});v.game.start(bc::StoryBossCatcher,1,true,false);
    u.run(2500);u.run(storyboss::BossStartGraceMs);   // a fight older than the start grace (live: minutes)
    o.game.hit(0,10.f);u.run(1500);v.game.hit(0,89.95f);u.run(2500);
    CHECK(o.game.finishes==1);
    CHECK(v.boss->takeOwnerDefeated());
    u.run(2000);CHECK(v.boss->role()==storyboss::Role::None);   // its own catcher is still here: not elected
    // its catcher ends (the glue's finishing hit) and BossBattle lingers with no boss: the ending, not a fight to refuse
    v.game.startPending();u.run(3000);
    CHECK(v.boss->role()==storyboss::Role::None&&v.boss->counters().refusedUnknown==0&&!loggedRefusal(v)&&!refusalNotice(v));
    v.game.start(bc::StoryBossCatcher,1,true,false);   // (a boss still there after the quiet: below)
    u.run(storyboss::DefeatQuietMs);CHECK(v.boss->role()!=storyboss::Role::None);   // still here after the quiet: fought again
}

// group_boss_replays: two players who each started the same Boss Battle replay (the whale) in their own game share it
// as a story boss (owner and visitor, one life); a player with the option off still leaves his replay alone.
static void replaysOptedIn(){
    Sim s;storyboss::Settings on;on.replays=true;
    auto& a=s.add(20,{3,0,0},on);
    auto& b=s.add(21,{9,0,0},on);
    auto& off=s.add(22,{6,0,0});
    s.run(1000);
    for(auto* p:{&a,&b,&off}){p->game.setBossPos({0,0,0});p->game.isReplay=true;p->game.start(bc::StoryBossWhale,1,true,false);}
    s.run(3000);
    CHECK(a.boss->role()==storyboss::Role::Owner&&a.boss->kind()==bc::StoryBossWhale);
    CHECK(b.boss->joined()&&b.boss->owner()==20);
    CHECK(off.boss->role()==storyboss::Role::None);
    b.game.hit(0,20.f);s.run(1500);
    CHECK(near(life(a),80.f)&&near(life(b),80.f));
    CHECK(near(life(off),100.f)&&off.game.writes==0);
}

// Simultaneous owners of the same story boss (walk into range after starting apart): merge cleanly onto ONE owner!
static void simultaneousMerge(){
    Sim s;
    auto& a=s.add(1,{0,0,0});
    auto& b=s.add(2,{500,0,0});   // starts out of reach, so BOTH become owners independently!
    s.run(1000);
    a.game.setBossPos({0,0,0});a.game.start(bc::StoryBossCatcher,1);
    b.game.setBossPos({500,0,0});b.game.start(bc::StoryBossCatcher,1);
    s.run(1500);
    CHECK(a.boss->role()==storyboss::Role::Owner&&b.boss->role()==storyboss::Role::Owner);
    // Now both are in the same arena within reach: b (higher id) must yield and join a!
    b.at={10,0,0};b.game.setBossPos({0,0,0});
    s.run(3000);
    CHECK((a.boss->role()==storyboss::Role::Owner&&b.boss->joined()&&b.boss->owner()==1)
          ||(b.boss->role()==storyboss::Role::Owner&&a.boss->joined()&&a.boss->owner()==2));
    CHECK(a.boss->counters().merges+b.boss->counters().merges>=1);
    a.game.hit(0,15.f);s.run(1500);
    CHECK(near(life(a),85.f)&&near(life(b),85.f));
}

// Nearest-player hand-off with hysteresis (no flapping when distances are close; hands off cleanly when much nearer)
// AND automatic takeover when owner disconnects or dies.
static void handOffAndTakeover(){
    Sim s;
    auto& a=s.add(1,{5,0,0});
    auto& b=s.add(2,{12,0,0});
    auto& c=s.add(3,{30,0,0});
    s.run(1000);
    for(auto* p:{&a,&b,&c}){p->game.setBossPos({0,0,0});p->game.start(bc::StoryBossWhale,1);p->game.copiesFollow=true;}   // one whale: the copies follow
    s.run(2500);
    CHECK(a.boss->role()==storyboss::Role::Owner&&b.boss->joined()&&c.boss->joined());
    a.game.hit(0,20.f);s.run(1000);
    CHECK(near(life(a),80.f)&&near(life(b),80.f)&&near(life(c),80.f));

    // Wait past HandOffCooldownMs, then move b only slightly nearer than a (within HandOffMarginMetres=15m): MUST NOT flap!
    s.run(storyboss::HandOffCooldownMs+500);
    a.at={14,0,0};b.at={6,0,0};   // diff = 8 m < 15 m margin
    s.run(3500);
    CHECK(a.boss->role()==storyboss::Role::Owner&&a.boss->counters().handOffsSent==0);

    // Now move a far away (40 m) while b stays at 5 m (diff = 35 m > 15 m margin) for > HandOffHoldMs: MUST hand off to b!
    a.at={40,0,0};b.at={5,0,0};
    s.run(4500);
    CHECK(b.boss->role()==storyboss::Role::Owner&&b.boss->counters().handOffsTaken>=1);
    CHECK(a.boss->joined()&&a.boss->owner()==2&&c.boss->joined()&&c.boss->owner()==2);
    // Health preserved across hand-off and subsequent hits from former owner a count!
    CHECK(near(life(b),80.f)&&near(life(a),80.f));
    a.game.hit(0,10.f);s.run(1500);
    CHECK(near(life(b),70.f)&&near(life(a),70.f)&&near(life(c),70.f));

    // Owner b disconnects (BYE): surviving nearer player c (30 m vs a 40 m) takes over at 70%!
    b.client->bye();b.gone=true;
    s.run(3500);
    CHECK(c.boss->role()==storyboss::Role::Owner&&a.boss->joined()&&a.boss->owner()==3);
    CHECK(near(life(c),70.f)&&near(life(a),70.f));
    a.game.hit(0,10.f);s.run(1500);
    CHECK(near(life(c),60.f)&&near(life(a),60.f));

    // Visitor a dies, leaves, revives and rejoins c's SAME fight: subsequent hit still counts (cumulative total preserved).
    a.game.dead=true;s.run(600);
    CHECK(a.boss->role()==storyboss::Role::None);
    a.game.dead=false;s.run(2000);
    CHECK(a.boss->joined()&&a.boss->owner()==3);
    a.game.hit(0,5.f);s.run(1500);
    CHECK(near(life(c),55.f)&&near(life(a),55.f));

    // Owner c dies: immediately hands off to alive visitor a at 55%!
    c.game.dead=true;s.run(2000);
    CHECK(a.boss->role()==storyboss::Role::Owner&&a.boss->counters().handOffsTaken>=1&&near(life(a),55.f));
}

// Mirror rate (MirrorEveryMs) and threshold (MirrorThreshold) enforced on participant writes.
static void mirrorRateAndThreshold(){
    Sim s;
    auto& owner=s.add(1,{2,0,0});
    auto& v=s.add(2,{10,0,0});
    s.run(1000);
    owner.game.setBossPos({0,0,0});owner.game.start(bc::StoryBossWhale,1);
    v.game.setBossPos({0,0,0});v.game.start(bc::StoryBossWhale,1);
    s.run(2000);
    CHECK(owner.boss->role()==storyboss::Role::Owner&&v.boss->joined());
    auto writesBefore=v.game.writes;
    // Sub-threshold drop (0.10% < MirrorThreshold 0.25%): owner posts it, visitor MUST skip writing it.
    owner.game.hit(0,0.10f);s.run(1200);
    CHECK(v.game.writes==writesBefore&&v.boss->counters().mirrorSkippedThreshold>=1);

    // Rate limit: directly deliver two rapid States 75 ms apart (< MirrorEveryMs 200 ms) from the owner.
    storyboss::State s1;s1.phase=storyboss::Phase::Running;s1.kind=bc::StoryBossWhale;s1.lives={90.f};
    storyboss::State s2=s1;s2.lives={80.f};
    owner.client->postFight(storyboss::encode(s1));s.step(25);s.step(25);s.step(25);
    CHECK(near(life(v),90.f)&&v.game.writes==writesBefore+1&&!v.game.writeTimes.empty());
    uint64_t tFirst=v.game.writeTimes.empty()?0:v.game.writeTimes.back();
    owner.client->postFight(storyboss::encode(s2));s.step(25);s.step(25);s.step(25);
    // Second state arrived only 75 ms after first write (< MirrorEveryMs 200 ms) -> deferred, NOT written yet!
    CHECK(v.boss->counters().mirrorSkippedRate>=1&&v.game.writes==writesBefore+1);
    // Once MirrorEveryMs (200 ms) passes, deferred state flushes cleanly!
    s.run(250);
    CHECK(near(life(v),80.f)&&v.game.writes==writesBefore+2);
    CHECK(!v.game.writeTimes.empty()&&v.game.writeTimes.back()>=tFirst+storyboss::MirrorEveryMs);
}

// Safe refusal of unknown boss type (logs once, never hosts, never joins, never writes).
static void unknownRefused(){
    Sim s;
    auto& known=s.add(1,{2,0,0});
    auto& unk=s.add(2,{5,0,0});
    s.run(1000);
    known.game.setBossPos({0,0,0});known.game.start(bc::StoryBossWhale,1);
    unk.game.startUnknown("Cliff story boss (MemoriesOfCliff): entity health reader unverified");
    s.run(2500);
    CHECK(known.boss->role()==storyboss::Role::Owner);
    CHECK(unk.boss->role()==storyboss::Role::None&&unk.boss->counters().refusedUnknown==1&&unk.game.writes==0);
    bool logged=false;for(auto& row:unk.logs)if(row.find("STORYBOSS refused safely:")!=std::string::npos)logged=true;
    CHECK(logged);
    auto notices=unk.boss->takeNotices();CHECK(notices.size()==1);
}

// A fight still starting (live: the Boss Battle replay of the first catcher sets BossBattle through its loading screen
// and opening cutscene before the catcher is up) is not refused: no refusal and no notice while BossBattle has no boss
// for the grace, counted from the last look with start-up flags; then the catcher fight is shared as usual. A bare
// BossBattle that stays unrecognised past the grace is refused once (one notice), and a catcher fight after that still
// hosts. Mutant START_REFUSES.
static bool loggedRefusal(const Player& p){
    for(auto& row:p.logs)if(row.find("STORYBOSS refused safely:")!=std::string::npos)return true;
    return false;
}
static bool refusalNotice(Player& p){
    bool found=false;
    for(auto& n:p.boss->takeNotices())if(n.find("not supported for co-op")!=std::string::npos)found=true;
    return found;
}
static void startGrace(){
    Sim s;
    auto& a=s.add(1,{2,0,0});
    auto& b=s.add(2,{5,0,0});
    s.run(1000);
    // Loading screen and opening cutscene: start-up flags, longer than the grace, no catcher.
    a.game.settling=b.game.settling=true;
    a.game.startPending();b.game.startPending();
    s.run(storyboss::BossStartGraceMs+10000,100);
    // Gameplay, still no catcher for most of the grace.
    a.game.settling=b.game.settling=false;
    s.run(storyboss::BossStartGraceMs-5000,100);
    for(Player* p:{&a,&b}){
        CHECK(p->boss->role()==storyboss::Role::None&&p->boss->counters().refusedUnknown==0&&p->boss->counters().startWaits==1);
        CHECK(p->boss->takeNotices().empty()&&!loggedRefusal(*p)&&p->game.writes==0);
    }
    // The catcher comes up: one owner (nearest), one visitor, no refusal and no notice at any point.
    a.game.setBossPos({0,0,0});b.game.setBossPos({0,0,0});
    a.game.start(bc::StoryBossCatcher,1);b.game.start(bc::StoryBossCatcher,1);
    s.run(3000);
    CHECK(a.boss->role()==storyboss::Role::Owner&&b.boss->joined()&&b.boss->owner()==1);
    for(Player* p:{&a,&b})CHECK(p->boss->counters().refusedUnknown==0&&!refusalNotice(*p)&&!loggedRefusal(*p));

    // A bare BossBattle that stays unrecognised past the grace is refused once.
    Sim t;
    auto& c=t.add(3,{2,0,0});
    t.run(1000);
    c.game.startPending();
    t.run(storyboss::BossStartGraceMs-1000,100);
    CHECK(c.boss->counters().refusedUnknown==0&&c.boss->takeNotices().empty());
    t.run(2000,100);
    CHECK(c.boss->role()==storyboss::Role::None&&c.boss->counters().refusedUnknown==1&&loggedRefusal(c)&&c.game.writes==0);
    t.run(5000,100);
    CHECK(c.boss->counters().refusedUnknown==1&&c.boss->takeNotices().size()==1);
    // A supported catcher fight after the refusal still hosts.
    c.game.setBossPos({0,0,0});c.game.start(bc::StoryBossCatcher,1);
    t.run(1000);
    CHECK(c.boss->role()==storyboss::Role::Owner&&c.boss->counters().refusedUnknown==1);
}

// Fake-memory test of native readLocal: BT whale readable with distance, unknown catcher type refused, Higgs/Cliff refused.
static void nativeReader(){
    std::map<uint64_t,uint8_t> bytes;
    auto put=[&](uint64_t at,auto v){
        const uint8_t* p=reinterpret_cast<const uint8_t*>(&v);
        for(size_t i=0;i<sizeof v;++i)bytes[at+i]=p[i];
    };
    const uint64_t base=0x100000000ull;
    const uint64_t mgr=0x200000000ull,recs=0x200010000ull,ent=0x200020000ull,comps=0x200030000ull,comp=0x200040000ull;
    put(base+0x7bee060,mgr);
    put(mgr+0x88,int32_t(1));
    put(mgr+0x90,recs);
    for(size_t i=0;i<0x110;++i)bytes[recs+i]=0;
    put(recs+0x0,ent+0x20);           // weak entity = entity + 0x20
    put(recs+0x20,uint32_t(77));      // actor id
    put(recs+0x28,uint8_t(2));        // type 2 = whale
    put(recs+0xf0,uint8_t(0));        // active
    put(ent+0x90,int32_t(1));
    put(ent+0x98,comps);
    put(comps,comp);
    put(ent+0xc8,double(10.0));       // game x
    put(ent+0xd0,double(20.0));       // game y (core z)
    put(ent+0xd8,double(0.0));        // game z (core y)
    put(comp+0x0,base+0x3daf340);     // catcher base component vtable
    put(comp+0x48,ent);
    put(comp+0x58,uint32_t(77));
    put(comp+0x138,float(100.f));
    put(comp+0x13c,float(75.f));
    discovery::Sampler s([&](uint64_t a,void* out,size_t n){
        auto* dst=static_cast<uint8_t*>(out);
        for(size_t i=0;i<n;++i){auto it=bytes.find(a+i);if(it==bytes.end())return false;dst[i]=it->second;}
        return true;
    },base);
    auto l=storyboss::readLocal(s,base,{10.0,0.0,10.0},0,true,false,false,ui::bit(15),true);
    CHECK(l.inBoss&&l.understood&&l.kind==bc::StoryBossWhale&&l.parts.size()==1&&near(l.parts[0].percent,75.f,0.01f));
    CHECK(l.hasBossPos&&std::fabs(l.bossDistance-10.0)<0.01);
    // A hunter it called at the Sam's feet: the whale's distance is still its own body's (not the hunter's 0 m).
    {const uint64_t ent2=0x200050000ull,comps2=0x200060000ull,comp2=0x200070000ull;
     put(mgr+0x88,int32_t(2));for(size_t i=0;i<0x110;++i)bytes[recs+0x110+i]=0;
     put(recs+0x110,ent2+0x20);put(recs+0x110+0x20,uint32_t(78));put(recs+0x110+0x28,uint8_t(0));
     put(ent2+0x90,int32_t(1));put(ent2+0x98,comps2);put(comps2,comp2);
     put(ent2+0xc8,double(10.0));put(ent2+0xd0,double(10.0));put(ent2+0xd8,double(0.0));   // at the Sam
     put(comp2+0x0,base+0x3daf340);put(comp2+0x48,ent2);put(comp2+0x58,uint32_t(78));put(comp2+0x138,float(100.f));put(comp2+0x13c,float(100.f));
     auto two=storyboss::readLocal(s,base,{10.0,0.0,10.0},0,true,false,false,ui::bit(15),true);
     CHECK(two.understood&&two.kind==bc::StoryBossWhale&&two.parts.size()==2&&std::fabs(two.bossDistance-10.0)<0.01);
     put(mgr+0x88,int32_t(1));}
    // Unknown catcher type (9) -> refused safely!
    put(recs+0x28,uint8_t(9));
    auto bad=storyboss::readLocal(s,base,{10.0,0.0,10.0},0,true,false,false,ui::bit(15),true);
    CHECK(bad.inBoss&&!bad.understood&&bad.parts.empty()&&bad.refusalReason.find("unknown BT catcher type 9")!=std::string::npos);
    // No active catcher + HiggsFistfight bit -> refused safely with Higgs reason!
    put(mgr+0x88,int32_t(0));
    auto higgs=storyboss::readLocal(s,base,{0,0,0},0,true,false,false,ui::bit(15)|ui::bit(34),true);
    CHECK(higgs.inBoss&&!higgs.understood&&higgs.kind==bc::StoryBossHiggs&&higgs.refusalReason.find("Higgs")!=std::string::npos);
    // No active catcher + MemoriesOfCliff bit -> refused safely with Cliff reason!
    auto cliff=storyboss::readLocal(s,base,{0,0,0},0,true,false,false,ui::bit(15)|ui::bit(51),true);
    CHECK(cliff.inBoss&&!cliff.understood&&cliff.kind==bc::StoryBossCliff&&cliff.refusalReason.find("Cliff")!=std::string::npos);
    CHECK(!higgs.starting&&!cliff.starting&&!l.starting);
    // No active catcher and no human-boss flag: a fight that may still be starting; start-up flags are reported.
    auto bare=storyboss::readLocal(s,base,{0,0,0},0,true,false,false,ui::bit(15)|ui::bit(35),true);
    CHECK(bare.inBoss&&!bare.understood&&bare.starting&&!bare.settling&&bare.kind==0);
    auto loading=storyboss::readLocal(s,base,{0,0,0},0,true,false,false,ui::bit(15)|ui::bit(26)|ui::bit(28)|ui::bit(41),true);
    CHECK(loading.inBoss&&loading.starting&&loading.settling);
    auto cutscene=storyboss::readLocal(s,base,{0,0,0},0,true,false,false,ui::bit(15)|ui::bit(6),true);
    CHECK(cutscene.starting&&cutscene.settling);
    // A Boss Battle replay (fact 12) with its whale up: not a story boss by default, even with BossBattle set; with
    // group_boss_replays it is one, also when BossBattle is not set.
    put(mgr+0x88,int32_t(1));put(recs+0x28,uint8_t(2));
    auto replayOff=storyboss::readLocal(s,base,{10.0,0.0,10.0},0,true,false,true,ui::bit(15),true);
    CHECK(!replayOff.inBoss&&replayOff.parts.empty());
    auto replayOn=storyboss::readLocal(s,base,{10.0,0.0,10.0},0,true,false,true,0,true,true);
    CHECK(replayOn.inBoss&&replayOn.understood&&replayOn.kind==bc::StoryBossWhale&&replayOn.parts.size()==1);
    // Neither BossBattle nor a replay: no boss, the option changes nothing.
    auto plain=storyboss::readLocal(s,base,{10.0,0.0,10.0},0,true,false,false,0,true,true);
    CHECK(!plain.inBoss);
}

static void humanNativeReaders(){
    for(auto kind:{bc::StoryBossHiggs,bc::StoryBossCliff}){
        HumanWorld w(kind);
        auto l=w.local({10,3,10});
        CHECK(l.inBoss&&l.understood&&l.kind==kind&&l.parts.size()==1);
        if(l.parts.empty())continue;
        CHECK(near(l.parts[0].percent,100.f,0.01f)&&!l.parts[0].hasStagger);
        CHECK(l.parts[0].address==HumanWorld::Actor+(w.higgs()?0x158:0x160));
        CHECK(l.hasBossPos&&std::fabs(l.bossDistance-10)<0.01&&l.bossPos[1]==3&&l.bossPos[2]==20);
        w.hit(25.f);CHECK(near(w.life(),75.f,0.01f)); // 150 / 200
        auto p=w.local().parts[0];
        auto value=storyboss::humanWriteFor(w.sampler,p,50.f);
        CHECK(value&&near(*value,100.f,0.001f)); // the life itself
        CHECK(!storyboss::humanWriteFor(w.sampler,p,80.f)); // never heal, using fresh health
        CHECK(!storyboss::humanWriteFor(w.sampler,p,0.f));
        CHECK(!storyboss::humanWriteFor(w.sampler,p,-10.f));
        CHECK(!storyboss::humanWriteFor(w.sampler,p,std::numeric_limits<float>::quiet_NaN()));
        auto floor=storyboss::humanWriteFor(w.sampler,p,storyboss::Floor);
        CHECK(floor&&*floor>0.f);
        w.put(w.higgs()?HumanWorld::Actor+0x160:HumanWorld::Config+0x20,std::numeric_limits<float>::infinity());
        CHECK(!w.local().understood); // overflow must not look like healthy life
    }
    // All human flags and replay isolation, including a replay without BossBattle.
    for(uint64_t flag:{ui::bit(34),ui::bit(33),ui::bit(51),ui::bit(32)}){
        auto kind=(flag==ui::bit(34)||flag==ui::bit(33))?bc::StoryBossHiggs:bc::StoryBossCliff;
        HumanWorld w(kind);w.flags=ui::bit(15)|flag;
        auto enabled=w.settings;
        w.settings.higgs=false;w.settings.cliff=false;
        auto off=w.local();CHECK(off.inBoss&&!off.understood&&off.parts.empty());
        // Enabling only the other human kind must leave this boss refused too.
        w.settings.higgs=kind==bc::StoryBossCliff;w.settings.cliff=kind==bc::StoryBossHiggs;
        CHECK(!w.local().understood&&w.local().parts.empty());
        w.settings=enabled;CHECK(w.local().understood);
        w.replay=true;CHECK(!w.local().inBoss);
        w.settings.replays=true;w.flags=flag;CHECK(w.local().understood);
        w.replay=false;CHECK(!w.local().inBoss); // arena flags alone never start a campaign fight
    }
    // Refuse unknown unit identities and unrelated units, never pick a nearest NPC.
    {HumanWorld w(bc::StoryBossHiggs);w.settings.higgsUnitRva=0;CHECK(!w.local().understood&&w.local().parts.empty());}
    {HumanWorld w(bc::StoryBossHiggs);w.put(HumanWorld::Unit,HumanWorld::Base+HumanWorld::CliffUnit);
     CHECK(!w.local().understood&&w.local().parts.empty());}
    for(auto lod:{0u,1u,3u}){HumanWorld w(bc::StoryBossCliff);w.put(HumanWorld::Actor+0x24,lod);CHECK(!w.local().understood);}
    {HumanWorld w(bc::StoryBossHiggs);w.put(HumanWorld::Actor+0x20,uint8_t(0));CHECK(!w.local().understood);}
    {HumanWorld w(bc::StoryBossHiggs);w.put(HumanWorld::Unit+0x40,uint32_t(1025));
     uint64_t large=HumanWorld::Manager+0x10000;w.put(HumanWorld::Unit+0x48,large);w.put(large,HumanWorld::Actor);
     for(uint64_t j=1;j<1025;++j)w.put(large+j*8,uint64_t(0));
     CHECK(!w.local().understood&&w.local().parts.empty());}
    // The unit list's one bound is the actor census's (census.h): over it nothing is read; at it, the list is read.
    for(uint32_t n:{mod::census::MaxUnits+1,mod::census::MaxUnits}){HumanWorld w(bc::StoryBossHiggs);w.put(HumanWorld::Manager+game::GameActorManager::UnitCount,int32_t(n));
     uint64_t other=HumanWorld::Manager+0x9000,list=HumanWorld::Manager+0x100000;w.put(other,HumanWorld::Base+0x106000);
     w.put(HumanWorld::Manager+game::GameActorManager::Units,list);w.put(list,HumanWorld::Unit);
     for(uint64_t j=1;j<n;++j)w.put(list+j*8,other);
     CHECK(w.local().understood==(n==mod::census::MaxUnits));}
    {HumanWorld w(bc::StoryBossCliff);w.put(HumanWorld::Unit+0x40,uint32_t(2));
     w.put(HumanWorld::Actors+8,HumanWorld::Actor);CHECK(!w.local().understood&&w.local().parts.empty());}
    for(auto field:{HumanWorld::Actor+0x68,HumanWorld::Actor+0xb8}){
        HumanWorld w(bc::StoryBossCliff);w.put(field,uint64_t(0));CHECK(!w.local().understood);
    }
    {HumanWorld w(bc::StoryBossHiggs);w.put(HumanWorld::Actor+0x68,uint64_t(0));CHECK(!w.local().understood);}
    for(auto field:{HumanWorld::Config+0x20,HumanWorld::Actor+0x160}){
        HumanWorld w(bc::StoryBossCliff);w.bytes.erase(field);CHECK(!w.local().understood);
        w.put(field,std::numeric_limits<float>::quiet_NaN());CHECK(!w.local().understood);
        w.put(field,std::numeric_limits<float>::infinity());CHECK(!w.local().understood);
    }
    for(float life:{-1.f,201.f,0.f}){
        HumanWorld w(bc::StoryBossCliff);w.put(HumanWorld::Actor+0x160,life);CHECK(!w.local().understood);
    }
    {HumanWorld w(bc::StoryBossCliff);w.put(HumanWorld::Config+0x20,0.f);CHECK(!w.local().understood);}
    {HumanWorld w(bc::StoryBossCliff);w.put(HumanWorld::Actor,HumanWorld::Base+storyboss::higgs::ActorVtable);CHECK(!w.local().understood);}
    // A healthy replacement at the same actor slot must not receive a write intended for the old entity.
    {HumanWorld w(bc::StoryBossHiggs);auto p=w.local().parts[0];uint64_t replacement=HumanWorld::Entity+0x100;
     w.put(HumanWorld::Actor+0x68,replacement+0x20);
     CHECK(!storyboss::humanWriteFor(w.sampler,p,50.f));}
    {HumanWorld w(bc::StoryBossCliff);auto p=w.local().parts[0];w.put(HumanWorld::Actor+0x20,uint8_t(0));
     CHECK(!storyboss::humanWriteFor(w.sampler,p,50.f));}
    {HumanWorld w(bc::StoryBossCliff);auto p=w.local().parts[0];uint64_t actor=HumanWorld::Actor+0x100;
     w.put(HumanWorld::Actors,actor);w.put(actor+0x20,uint8_t(1));w.put(actor+0x24,uint32_t(2));
     w.put(actor+0x68,HumanWorld::Entity+0x20);CHECK(!storyboss::humanWriteFor(w.sampler,p,50.f));}
}

// Higgs's own layout: his actor class, the phase and its full life, a phase change between read and write, and a
// bare BossBattle (the replay sets no arena flag) told by his unit and actor only with group_boss_higgs on.
static void higgsActorHealth(){
    {HumanWorld w(bc::StoryBossHiggs);w.put(HumanWorld::Actor,HumanWorld::Base+0x3e2b000);CHECK(!w.local().understood);}
    {HumanWorld w(bc::StoryBossHiggs);w.put(HumanWorld::Actor+0x154,uint8_t(1));w.put(HumanWorld::Actor+0x158,150.f);
     auto l=w.local();CHECK(l.understood&&!l.parts.empty()&&near(l.parts[0].percent,50.f,0.01f)&&l.parts[0].humanPhase==1);}
    {HumanWorld w(bc::StoryBossHiggs);w.put(HumanWorld::Actor+0x154,uint8_t(3));w.put(HumanWorld::Actor+0x16c,400.f);
     w.put(HumanWorld::Actor+0x158,100.f);CHECK(!w.local().understood);} // no phase after the third
    {HumanWorld w(bc::StoryBossHiggs);w.put(HumanWorld::Actor+0x158,std::numeric_limits<float>::quiet_NaN());CHECK(!w.local().understood);}
    {HumanWorld w(bc::StoryBossHiggs);w.put(HumanWorld::Actor+0x158,150.f);auto p=w.local().parts[0];
     w.put(HumanWorld::Actor+0x154,uint8_t(1));w.put(HumanWorld::Actor+0x158,300.f); // the next phase began at full
     CHECK(!storyboss::humanWriteFor(w.sampler,p,50.f));}
    {HumanWorld w(bc::StoryBossHiggs);w.flags=ui::bit(15);
     auto l=w.local({10,3,10});CHECK(l.inBoss&&l.understood&&l.kind==bc::StoryBossHiggs&&!l.starting&&l.parts.size()==1&&l.hasBossPos);
     w.settings.higgs=false;l=w.local();CHECK(l.inBoss&&!l.understood&&l.kind==0&&l.starting&&l.parts.empty());
     w.settings.higgs=true;w.put(HumanWorld::Unit,HumanWorld::Base+HumanWorld::CliffUnit);
     l=w.local();CHECK(!l.understood&&l.kind==0&&l.starting);}
    storyboss::Settings defaults;
    CHECK(!defaults.higgs&&!defaults.cliff&&defaults.higgsUnitRva==storyboss::higgs::UnitVtable&&defaults.cliffUnitRva==storyboss::cliff::UnitVtable);
    // Cliff on a bare BossBattle too (the replay's arena flags are not known), only with group_boss_cliff on.
    {HumanWorld w(bc::StoryBossCliff);w.flags=ui::bit(15);auto l=w.local();CHECK(l.understood&&l.kind==bc::StoryBossCliff);
     w.settings.cliff=false;l=w.local();CHECK(!l.understood&&l.kind==0&&l.starting);}
}

// The titan: no catcher base component; its life is on its damage component's state block. Exact class, owner entity,
// a fresh re-read before writing, never zero and never healing.
struct TitanWorld {
    static constexpr uint64_t Base=0x100000000ull,Manager=0x200000000ull,Records=Manager+0x1000,Entity=Manager+0x2000,
        Comps=Manager+0x3000,Decoy=Manager+0x4000,Comp=Manager+0x5000,State=Manager+0x6000,DecoyState=Manager+0x7000;
    std::map<uint64_t,uint8_t> bytes;
    discovery::Sampler sampler{[this](uint64_t a,void* out,size_t n){
        auto* p=static_cast<uint8_t*>(out);
        for(size_t i=0;i<n;++i){auto it=bytes.find(a+i);if(it==bytes.end())return false;p[i]=it->second;}
        return true;
    },Base};
    template<class T> void put(uint64_t a,T v){
        const auto* p=reinterpret_cast<const uint8_t*>(&v);for(size_t i=0;i<sizeof v;++i)bytes[a+i]=p[i];
    }
    TitanWorld(){
        put(Base+0x7bee060,Manager);put(Manager+0x88,int32_t(1));put(Manager+0x90,Records);
        for(uint64_t i=0;i<0x110;++i)bytes[Records+i]=0;
        put(Records,Entity+0x20);put(Records+0x20,uint32_t(0x2001));put(Records+0x28,uint8_t(3));
        put(Entity+0x90,int32_t(2));put(Entity+0x98,Comps);put(Comps,Decoy);put(Comps+8,Comp);
        put(Entity+0xc8,10.0);put(Entity+0xd0,20.0);put(Entity+0xd8,3.0);
        // A titan component of another class with the same owner and a state-like block first in the list.
        put(Decoy,Base+0x3dae7a0);put(Decoy+0x48,Entity);put(Decoy+0x880,DecoyState);put(DecoyState+0x50,10.f);put(DecoyState+0x54,100.f);
        put(Comp,Base+game::DSCatcherTitanDamageComponent::Vtable);put(Comp+0x48,Entity);put(Comp+0x880,State);
        put(State+0x50,600.f);put(State+0x54,1000.f);
    }
    storyboss::Local local(){return storyboss::readLocal(sampler,Base,{10,3,10},0,true,false,true,ui::bit(15),true,true);}
};
static void titanArena(){
    using namespace titanfight;
    CHECK(fresh(1500,0)&&!fresh(1501,0)&&!fresh(0,1));
    Stream stream;stream.select(1,2,true,false,100);
    CHECK(stream.native({1,2,3},true,150));
    Frame sent;stream.collect(sent,200);CHECK(sent.requests.size()==1&&sent.requests[0].flag);
    Frame expired;stream.collect(expired,1700);CHECK(expired.requests.empty());
    stream.last=8;stream.select(2,3,false,true,2000);CHECK(stream.last==0);
    CHECK(!stream.native({},false,2050)&&stream.native({},false,2500));
    stream.collect(expired,2010);CHECK(expired.requests.empty());
    Frame f;f.start={{1,2,3},25,4};f.target={{-10,20,30},50,9};f.blend=.5f;f.level=17;
    f.hunters=true;f.requests={{7,{2,3,4},true},{8,{-2,5,7},false}};
    storyboss::State state;state.kind=bc::StoryBossTitan;state.lives={75};state.arena=f;
    auto bytes=storyboss::encode(state);auto d=storyboss::decodeState(bytes);
    CHECK(d&&d->arena&&d->arena->target.centre==f.target.centre&&d->arena->requests.size()==2);
    for(size_t n=0;n<bytes.size();++n)CHECK(!storyboss::decodeState({bytes.begin(),bytes.begin()+n}));
    auto bad=bytes;bad.back()=2;CHECK(!storyboss::decodeState(bad));
    bad=bytes;bad[2]=bc::StoryBossWhale;CHECK(!storyboss::decodeState(bad));
    auto invalid=f;invalid.level=std::numeric_limits<float>::infinity();CHECK(!valid(invalid));
    invalid=f;invalid.requests[1].seq=7;CHECK(!valid(invalid));
    invalid=f;invalid.hunters=false;CHECK(!valid(invalid));
    TitanWorld w;uint32_t last=0;unsigned spawns=0,writes=0;
    auto write=[&](uint64_t offset,const void* data,size_t n){
        ++writes;
        for(size_t i=0;i<n;++i)w.put(TitanWorld::Manager+offset+i,static_cast<const uint8_t*>(data)[i]);
    };
    auto spawn=[&](const Request& r){++spawns;CHECK(r.flag==(r.seq==7));};
    CHECK(!follow(f,{3000,0,0},last,write,spawn)&&!writes&&!last);
    CHECK(follow(f,{},last,write,spawn)&&follow(f,{},last,write,spawn)&&spawns==2&&last==8);
    Frame back;CHECK(read(w.sampler,TitanWorld::Manager,back)&&back.level==17&&back.blend==.5f
        &&back.start.centre==f.start.centre&&back.target.radius==50&&back.target.height==9);
    const uint64_t e=TitanWorld::Entity,porter=e+0x10000,model=e+0x20000,table=model+0x1000;
    w.put(porter,TitanWorld::Base+game::DSPlayerEntity::Vtable);
    w.put(porter+game::Entity::ActorId,0x2323u);w.put(e+0xb8,model);w.put(model+0x58,3);w.put(model+0x60,table);
    w.put(table+0xec,0u);w.put(table+0x1ec,0x100u);w.put(table+0x1d0,uint64_t(0));
    CHECK(!hitPart(w.sampler,e,porter,0x2323));
    w.put(table+0x2ec,0x100u);w.put(table+0x2d0,model+0x3000);w.put(model+0x3000,model+0x4000);w.put(model+0x40a8,model+0x5000);
    CHECK(hitPart(w.sampler,e,porter,0x2323)==2&&!hitPart(w.sampler,e,porter,0x2324)&&!hitPart(w.sampler,e,0,0));
    w.put(porter+game::Entity::ActorId,0u);CHECK(hitPart(w.sampler,e,porter,0)==2);
    w.put(porter,uint64_t(0));CHECK(!hitPart(w.sampler,e,porter,0));
    {TitanWorld extra;
     auto rec=TitanWorld::Records+0x110;
     extra.put(TitanWorld::Manager+0x88,2);
     for(size_t i=0;i<0x110;++i)extra.bytes[rec+i]=0;
     extra.put(rec,porter+0x20);extra.put(rec+0x20,78u);
     extra.put(porter+0x90,1);extra.put(porter+0x98,table);extra.put(table,model);
     extra.put(model,TitanWorld::Base+game::DSCatcherBaseComponent::Vtable);
     extra.put(model+0x48,porter);extra.put(model+0x58,78u);extra.put(model+0x138,100.f);extra.put(model+0x13c,100.f);
     auto l=extra.local();CHECK(l.parts.size()==1&&l.parts[0].titanEntity==e);}
    for(bool enabled:{true,false}){
        Sim sim;storyboss::Settings settings;settings.mirror=settings.hits=enabled;settings.finish=false;
        auto& a=sim.add(1,{2,0,0},settings);auto& b=sim.add(2,{40,0,0},settings);
        int hits=0;auto api=a.game.api([&]{return sim.now;});
        api.titanHit=[&](const storyboss::Part&,float loss){++hits;a.game.hit(0,loss);return true;};
        a.boss=std::make_unique<storyboss::StoryBoss>(settings,api,[](const std::string&){});
        sim.run(1000);
        for(auto* p:{&a,&b}){p->game.setBossPos({0,0,0});p->game.start(bc::StoryBossTitan,1);}
        a.read=[&]{auto l=a.game.local(a.at);l.parts[0].titanDamage=1;l.arena=f;return l;};
        sim.run(3000);CHECK(b.boss->joined()&&b.boss->ownerFrame().arena.has_value()==enabled);
        b.game.hit(0,15);sim.run(3000);
        CHECK(hits==int(enabled)&&a.game.writes==unsigned(!enabled)&&near(life(a),85)&&near(life(b),85));
        b.game.hit(0,84.96f);sim.run(1500);
        CHECK(hits==int(enabled)&&near(life(a),storyboss::Floor,.01f));
    }
}
static void titanCaptured(){
    titanfight::DamageStream q;
    uint8_t comp[0x60]{},rows[0xc0]{};auto* data=rows;
    const auto address=reinterpret_cast<uint64_t>(comp);
    q.select(address,2,3,true,100);
    int n=2;uint32_t serial=17;float raw=12;
    std::memcpy(comp+0x50,&n,4);std::memcpy(comp+0x58,&data,sizeof data);
    std::memcpy(rows+0x44,&raw,4);std::memcpy(rows+0x60+0x44,&raw,4);
    std::memcpy(rows+0x60+0x50,&serial,4);
    q.expect(serial,31,100);q.appendedRow(address,101);
    CHECK(q.take()==31&&q.last.native==12&&q.missing(2000)==0);
    CHECK(!std::memcmp(rows+0x44,&raw,4)&&!std::memcmp(rows+0x60+0x50,&serial,4));
    std::memcpy(&raw,rows+0x60+0x44,4);CHECK(raw==0);
    q.select(1,2,3,true,100);
    float d=7;
    q.appended(2,11,0,d,101);CHECK(d==7);
    q.appended(1,11,0,d,600);CHECK(d==7);
    q.appended(1,11,64,d,101);CHECK(d==7&&q.take()==0);
    q.appended(1,11,0,d,101);CHECK(d==0);
    q.select(1,2,4,true,102);CHECK(q.take()==0);
    q.expect(12,500,102);
    d=15;q.appended(1,76,0,d,103);CHECK(d==0&&q.take()==15);
    q.appended(1,12,0,d,104);CHECK(d==0&&q.take()==500);
    q.select(1,2,4,false,105);
    q.expect(13,300,105);q.appended(1,13,0,d,106);CHECK(d==300&&q.take()==0);
    d=10;q.appended(1,14,0,d,107);CHECK(d==10&&q.take()==0);
    q.expect(15,200,110);CHECK(q.missing(1609)==0&&q.missing(1610)==200&&q.missing(1611)==0);
    q.appended(1,15,0,d,1612);CHECK(d==0);

    Sim sim;storyboss::Settings settings;settings.mirror=settings.hits=true;
    auto& a=sim.add(1,{2,0,0},settings);auto& b=sim.add(2,{40,0,0},settings);auto& c=sim.add(3,{50,0,0},settings);
    int hits=0;auto api=a.game.api([&]{return sim.now;});
    api.titanHit=[&](const storyboss::Part&,float loss){++hits;a.game.hit(0,loss);return true;};
    a.boss=std::make_unique<storyboss::StoryBoss>(settings,api,[](const std::string&){});
    sim.run(1000);
    for(auto* p:{&a,&b,&c}){p->game.setBossPos({0,0,0});p->game.start(bc::StoryBossTitan,1);}
    a.read=[&]{auto l=a.game.local(a.at);l.parts[0].titanDamage=1;return l;};
    sim.run(3000);CHECK(b.boss->joined()&&c.boss->joined());
    q.select(1,2,5,true,200);
    d=30;q.appended(1,1,0,d,201);d=50;q.appended(1,1,0,d,202);
    d=20;q.appended(1,2,0,d,203);
    b.postsLost=true;b.boss->noteTitanDamage(q.take()/10);CHECK(q.take()==0);
    c.boss->noteTitanDamage(3);sim.run(350);b.postsLost=false;sim.run(3000);
    CHECK(hits==2&&a.game.writes==0&&near(life(a),90)&&near(life(b),90)&&near(life(c),90));
    for(int i=0;i<3;++i){b.boss->noteTitanDamage(.02f);sim.run(400);}
    CHECK(hits==3&&near(life(a),89.94f,.005f));
    auto p=a.read().parts.front();
    b.boss->missingTitanDamage(p,100);CHECK(p.percent>80);
    a.boss->missingTitanDamage(p,100);CHECK(near(life(a),storyboss::Floor,.001f)&&a.game.writes==1);
}
static void titanNativeHealth(){
    titanCaptured();
    {TitanWorld w;auto l=w.local();
     CHECK(l.inBoss&&l.understood&&l.kind==bc::StoryBossTitan&&l.parts.size()==1&&l.hasBossPos&&std::fabs(l.bossDistance-10)<0.01);
     if(!l.parts.empty()){
         auto p=l.parts[0];
         CHECK(near(p.percent,60.f,0.01f)&&p.address==TitanWorld::State+0x50&&p.titanDamage==TitanWorld::Comp&&p.catcherType==3);
         auto next=storyboss::titanLifeFor(w.sampler,p,50.f);CHECK(next&&near(*next,500.f,0.01f));
         CHECK(!storyboss::titanLifeFor(w.sampler,p,70.f));   // never heal
         CHECK(!storyboss::titanLifeFor(w.sampler,p,0.f));    // the titan dies when its update sees life <= 0
         CHECK(!storyboss::titanLifeFor(w.sampler,p,std::numeric_limits<float>::quiet_NaN()));
         auto floor=storyboss::titanLifeFor(w.sampler,p,storyboss::Floor);CHECK(floor&&*floor>0.f);
         // The component now belongs to another entity: not the titan that was read, nothing written.
         w.put(TitanWorld::Comp+0x48,TitanWorld::Entity+0x800);CHECK(!storyboss::titanLifeFor(w.sampler,p,50.f));w.put(TitanWorld::Comp+0x48,TitanWorld::Entity);
         CHECK(p.titanEntity==TitanWorld::Entity&&storyboss::titanLifeFor(w.sampler,p,50.f));
         // Another state block on the same component (a respawn): the old address is not written.
         w.put(TitanWorld::Comp+0x880,TitanWorld::State+0x100);w.put(TitanWorld::State+0x150,900.f);w.put(TitanWorld::State+0x154,1000.f);
         CHECK(!storyboss::titanLifeFor(w.sampler,p,50.f));
     }}
    {TitanWorld w;w.put(TitanWorld::Comp+0x48,TitanWorld::Entity+0x800);auto l=w.local();CHECK(!l.understood&&l.parts.empty());}
    {TitanWorld w;w.put(TitanWorld::State+0x50,std::numeric_limits<float>::quiet_NaN());CHECK(!w.local().understood);}
    {TitanWorld w;w.put(TitanWorld::State+0x50,1200.f);CHECK(!w.local().understood);}
    // Another catcher type with only titan-like components is not read as a titan.
    {TitanWorld w;w.put(TitanWorld::Records+0x28,uint8_t(2));CHECK(!w.local().understood);}
}

static void humanSharedNativeHealth(){
    for(auto kind:{bc::StoryBossHiggs,bc::StoryBossCliff}){
        Sim s;HumanWorld owner(kind),visitor(kind),off(kind);
        auto& a=s.add(1,{10,3,21},owner.settings);
        auto& b=s.add(2,{10,3,30},visitor.settings);
        auto& c=s.add(3,{10,3,22}); // default-off tick guard even if a caller supplied understood parts
        for(auto* p:{&a,&b,&c})p->game.area=7;
        a.read=[&]{return owner.local(a.at);};b.read=[&]{return visitor.local(b.at);};c.read=[&]{return off.local(c.at);};
        a.boss=std::make_unique<storyboss::StoryBoss>(owner.settings,owner.api(),[&](const std::string& row){a.logs.push_back(row);});
        b.boss=std::make_unique<storyboss::StoryBoss>(visitor.settings,visitor.api(),[&](const std::string& row){b.logs.push_back(row);});
        // The off player's writer is observable too, so the test proves there were no writes.
        c.boss=std::make_unique<storyboss::StoryBoss>(storyboss::Settings{},off.api(),[&](const std::string& row){c.logs.push_back(row);});
        s.run(3500);
        CHECK(a.boss->role()==storyboss::Role::Owner&&b.boss->joined()&&b.boss->owner()==1);
        CHECK(c.boss->role()==storyboss::Role::None&&c.boss->counters().refusedUnknown==1&&off.writes==0);
        visitor.hit(20.f);s.run(1800);
        CHECK(near(owner.life(),80.f)&&near(visitor.life(),80.f)&&owner.writes>0);
        owner.hit(15.f);s.run(1800);
        CHECK(near(owner.life(),65.f)&&near(visitor.life(),65.f)&&visitor.writes>0);
        s.run(2500);CHECK(near(owner.life(),65.f)&&near(visitor.life(),65.f)); // mirror not echoed
        visitor.hit(64.99f);s.run(1800);
        CHECK(near(owner.life(),storyboss::Floor,0.02f)&&owner.life()>0);
        CHECK(near(off.life(),100.f)&&off.writes==0);
        // Turning the kind off while owning must release the fight before processing another report.
        owner.settings.higgs=false;owner.settings.cliff=false;s.run(1500);
        CHECK(a.boss->role()==storyboss::Role::None);
    }
}

// Higgs's three phases: each percent is of its own phase's full life. An owner in another phase than the visitor
// neither mirrors his percent to the visitor nor takes the visitor's damage; in the same phase again both work.
// Mutant PHASE_MIX.
static void higgsPhases(){
    Sim s;HumanWorld owner(bc::StoryBossHiggs),visitor(bc::StoryBossHiggs);
    auto& a=s.add(1,{10,3,21},owner.settings);auto& b=s.add(2,{10,3,30},visitor.settings);
    for(auto* p:{&a,&b})p->game.area=7;
    a.read=[&]{return owner.local(a.at);};b.read=[&]{return visitor.local(b.at);};
    a.boss=std::make_unique<storyboss::StoryBoss>(owner.settings,owner.api(),[&](const std::string& row){a.logs.push_back(row);});
    b.boss=std::make_unique<storyboss::StoryBoss>(visitor.settings,visitor.api(),[&](const std::string& row){b.logs.push_back(row);});
    s.run(3500);CHECK(a.boss->role()==storyboss::Role::Owner&&b.boss->joined());
    owner.put(HumanWorld::Actor+0x154,uint8_t(1));owner.put(HumanWorld::Actor+0x158,150.f);   // phase 2 of 3 at half its life
    s.run(1800);CHECK(near(owner.life(),50.f)&&near(visitor.life(),100.f)&&b.boss->counters().phaseMismatch>0);
    visitor.hit(10.f);s.run(1800);CHECK(near(owner.life(),50.f)&&near(visitor.life(),90.f)&&a.boss->counters().phaseMismatch>0);
    visitor.put(HumanWorld::Actor+0x154,uint8_t(1));visitor.put(HumanWorld::Actor+0x158,300.f);   // the visitor reaches phase 2
    s.run(1800);CHECK(near(owner.life(),50.f)&&near(visitor.life(),50.f));
    visitor.hit(10.f);s.run(1800);CHECK(near(owner.life(),40.f)&&near(visitor.life(),40.f));
}

// Higgs's scripted finish (kind 6, his phase-2 entry) relayed by a visitor: refused by the lethal guard as damage at the floor,
// accepted as the finish only in his phase 2, and handed to the owner's game as the finish kind. A finish in another phase
// is refused. Mutants HIT_UNGATED, PHASE_MIX (gate) and the rules' MIRROR_FINISH.
static void higgsFinishRelayed(){
    namespace mb=mod::bossmirror;
    Sim s;storyboss::Settings humans;humans.higgs=true;
    auto& own=s.add(10,{3,0,0},humans);auto& vis=s.add(11,{12,0,0},humans);
    s.run(1000);
    storyboss::Mirror m;m.poseKnown=true;
    for(auto* p:{&own,&vis}){p->game.setBossPos({0,0,0});p->game.start(bc::StoryBossHiggs,1,true,false);p->game.mirror=m;p->game.humanPhase=2;p->game.bossLife=1;}
    s.run(2500);
    CHECK(own.boss->role()==storyboss::Role::Owner&&vis.boss->joined());
    // at the phase-2 floor a normal hit is refused (lethal guard); the finish is accepted and applied with its kind
    vis.boss->noteHit(aHit(0,0x104,12.5f),s.clock(vis));s.run(800);
    CHECK(own.game.hitsApplied.empty()&&own.boss->counters().hitsRefused>=1);
    vis.boss->noteHit(aHit(0,0x104,500.f,mb::HitKindHiggsFinish),s.clock(vis));s.run(800);
    CHECK(own.game.hitsApplied.size()==1&&own.game.hitsApplied[0].kind==mb::HitKindHiggsFinish&&own.game.hitsApplied[0].attack==0x104);
    // the finish is refused outside the last phase (and a phase gate still refuses an ordinary hit of another phase)
    own.game.humanPhase=1;own.game.bossLife=50;
    vis.boss->noteHit(aHit(0,0x104,500.f,mb::HitKindHiggsFinish),s.clock(vis));s.run(800);
    CHECK(own.game.hitsApplied.size()==1&&own.boss->counters().hitsRefused>=2);
    // the visitor's hit queue is what carries the kind across the wire (encode/decode: hitWire above)
    CHECK(own.boss->counters().hitsApplied==1);
}

// A cutscene between phases (or a pause) that reads BossBattle off does not end the shared fight: held while the game's
// flags are still set; then the usual misread grace and close. Mutant SETTLING_DROPS.
static void settlingHold(){
    Sim s;storyboss::Settings on;on.higgs=true;
    auto& own=s.add(1,{0,0,0},on);auto& vis=s.add(2,{5,0,0},on);
    own.game.setBossPos({0,0,0});vis.game.setBossPos({0,0,0});
    own.game.start(bc::StoryBossHiggs,1);vis.game.start(bc::StoryBossHiggs,1);
    s.run(2500);CHECK(own.boss->role()==storyboss::Role::Owner&&vis.boss->joined());
    // between the phases: a cutscene reads BossBattle off with the cutscene flags set
    own.read=[&own]{auto l=own.game.local(own.at);l.inBoss=false;l.understood=false;l.settling=true;l.parts.clear();return l;};
    vis.read=[&vis]{auto l=vis.game.local(vis.at);l.inBoss=false;l.understood=false;l.settling=true;l.parts.clear();return l;};
    s.run(storyboss::MisreadGraceMs+2000);
    CHECK(own.boss->role()==storyboss::Role::Owner&&vis.boss->joined()&&own.boss->counters().misreads==0);
    // play resumes in the next phase: still one fight, hits still shared
    own.read=nullptr;vis.read=nullptr;vis.game.humanPhase=1;
    s.run(600);CHECK(own.boss->role()==storyboss::Role::Owner&&vis.boss->joined());
    own.game.hit(0,10.f);s.run(1000);
    // the cutscene over and the fight really gone: the misread grace closes it
    own.read=[&own]{auto l=own.game.local(own.at);l.inBoss=false;l.understood=false;l.settling=false;l.parts.clear();return l;};
    vis.read=[&vis]{auto l=vis.game.local(vis.at);l.inBoss=false;l.understood=false;l.settling=false;l.parts.clear();return l;};
    s.run(storyboss::MisreadGraceMs+500);
    CHECK(own.boss->role()==storyboss::Role::None);
}

// One look that misses the fight (BossBattle read off, or the boss not read) does not drop it: the owner keeps it and
// the visitor stays joined; a fight not seen for longer than MisreadGraceMs is left. Mutant MISREAD_DROPS.
static void misreadGrace(){
    Sim s;HumanWorld owner(bc::StoryBossCliff),visitor(bc::StoryBossCliff);
    auto& a=s.add(1,{10,3,21},owner.settings);auto& b=s.add(2,{10,3,30},visitor.settings);
    for(auto* p:{&a,&b})p->game.area=7;
    int ownerMiss=0,visitorMiss=0;
    a.read=[&]{auto l=owner.local(a.at);if(ownerMiss>0){--ownerMiss;owner.put(HumanWorld::Unit+0x40,uint32_t(0));l=owner.local(a.at);owner.put(HumanWorld::Unit+0x40,uint32_t(1));}return l;};
    b.read=[&]{auto l=visitor.local(b.at);if(visitorMiss>0){--visitorMiss;l.inBoss=false;l.understood=false;l.parts.clear();}return l;};
    a.boss=std::make_unique<storyboss::StoryBoss>(owner.settings,owner.api(),[&](const std::string& row){a.logs.push_back(row);});
    b.boss=std::make_unique<storyboss::StoryBoss>(visitor.settings,visitor.api(),[&](const std::string& row){b.logs.push_back(row);});
    s.run(3500);CHECK(a.boss->role()==storyboss::Role::Owner&&b.boss->joined());
    const auto hosted=a.boss->counters().hosted;
    ownerMiss=2;visitorMiss=2;s.run(1000);
    CHECK(a.boss->role()==storyboss::Role::Owner&&a.boss->counters().hosted==hosted&&b.boss->joined()&&!b.boss->counters().released);
    CHECK(a.boss->counters().misreads==1&&b.boss->counters().misreads==1);
    visitor.hit(10.f);s.run(1800);CHECK(near(owner.life(),90.f));   // still one fight
    visitorMiss=1000;s.run(storyboss::MisreadGraceMs+500);CHECK(b.boss->role()==storyboss::Role::None&&b.boss->counters().released==1);
}

// A human boss's arena flag is up before his actor spawns (live: Boss Battle replay 292, Cliff under WW1, refused at
// the start of a fight that then was shared): with his group_boss_<name> flag on, an actor not found yet is a fight
// still starting, no refusal and no notice for the grace; then owner and visitor as usual. Still not found after the
// grace: one refusal. With the flag off the refusal stays immediate, and an invalid unit RVA is never waited for.
// Mutants HUMAN_START_REFUSES (the reader) and START_REFUSES (the wait).
static void humanStartGrace(){
    // The reader: flag on and no actor yet is starting; flag off, or a bad unit RVA, is not.
    for(auto kind:{bc::StoryBossHiggs,bc::StoryBossCliff}){
        HumanWorld w(kind);w.flags=ui::bit(15)|ui::bit(kind==bc::StoryBossHiggs?34:32);
        w.put(HumanWorld::Unit+0x40,uint32_t(0));
        auto l=w.local();CHECK(l.inBoss&&!l.understood&&l.kind==kind&&l.starting&&l.parts.empty());
        w.settings.higgs=w.settings.cliff=false;l=w.local();CHECK(!l.understood&&l.kind==kind&&!l.starting);
        w.settings.higgs=w.settings.cliff=true;(kind==bc::StoryBossHiggs?w.settings.higgsUnitRva:w.settings.cliffUnitRva)=0;
        l=w.local();CHECK(!l.understood&&!l.starting);
        w.settings.higgsUnitRva=HumanWorld::HiggsUnit;w.settings.cliffUnitRva=HumanWorld::CliffUnit;
        w.put(HumanWorld::Unit+0x40,uint32_t(1));l=w.local();CHECK(l.understood&&l.kind==kind&&!l.starting);
    }
    // Two Cliff players through the replay's loading and cutscene, then gameplay with Cliff not spawned for most of the
    // grace; a third player with group_boss_cliff off is refused at once.
    Sim s;HumanWorld owner(bc::StoryBossCliff),visitor(bc::StoryBossCliff),off(bc::StoryBossCliff);
    off.settings.cliff=false;
    auto& a=s.add(1,{10,3,21},owner.settings);
    auto& b=s.add(2,{10,3,30},visitor.settings);
    auto& c=s.add(3,{10,3,22});
    for(auto* p:{&a,&b,&c})p->game.area=7;
    for(auto* w:{&owner,&visitor,&off}){w->flags=ui::bit(15)|ui::bit(32)|ui::bit(26);w->put(HumanWorld::Unit+0x40,uint32_t(0));}
    a.read=[&]{return owner.local(a.at);};b.read=[&]{return visitor.local(b.at);};c.read=[&]{return off.local(c.at);};
    a.boss=std::make_unique<storyboss::StoryBoss>(owner.settings,owner.api(),[&](const std::string& row){a.logs.push_back(row);});
    b.boss=std::make_unique<storyboss::StoryBoss>(visitor.settings,visitor.api(),[&](const std::string& row){b.logs.push_back(row);});
    c.boss=std::make_unique<storyboss::StoryBoss>(storyboss::Settings{},off.api(),[&](const std::string& row){c.logs.push_back(row);});
    s.run(500,100);
    CHECK(c.boss->counters().refusedUnknown==1&&refusalNotice(c)&&loggedRefusal(c)&&c.boss->counters().startWaits==0);
    s.run(storyboss::BossStartGraceMs+10000,100);
    for(auto* w:{&owner,&visitor,&off})w->flags=ui::bit(15)|ui::bit(32);
    s.run(storyboss::BossStartGraceMs-5000,100);
    for(Player* p:{&a,&b}){
        CHECK(p->boss->role()==storyboss::Role::None&&p->boss->counters().refusedUnknown==0&&p->boss->counters().startWaits==1);
        CHECK(p->boss->takeNotices().empty()&&!loggedRefusal(*p));
        bool waited=false;for(auto& row:p->logs)if(row.find("STORYBOSS Cliff not spawned yet: waiting for the fight to start")!=std::string::npos)waited=true;
        CHECK(waited);
    }
    CHECK(owner.writes==0&&visitor.writes==0);
    // Cliff spawns: one owner (nearest), one visitor, hits shared, never a refusal.
    owner.put(HumanWorld::Unit+0x40,uint32_t(1));visitor.put(HumanWorld::Unit+0x40,uint32_t(1));
    s.run(3500);
    CHECK(a.boss->role()==storyboss::Role::Owner&&b.boss->joined()&&b.boss->owner()==1);
    visitor.hit(25.f);s.run(1800);
    CHECK(near(owner.life(),75.f)&&near(visitor.life(),75.f));
    for(Player* p:{&a,&b})CHECK(p->boss->counters().refusedUnknown==0&&!refusalNotice(*p)&&!loggedRefusal(*p));
    CHECK(c.boss->counters().refusedUnknown==1&&off.writes==0);

    // Cliff never appears: refused once, after the grace.
    Sim t;storyboss::Settings cliffOn;cliffOn.cliff=true;
    auto& d=t.add(4,{2,0,0},cliffOn);
    t.run(1000);
    d.game.startHumanPending(bc::StoryBossCliff);
    t.run(storyboss::BossStartGraceMs-1000,100);
    CHECK(d.boss->counters().refusedUnknown==0&&d.boss->counters().startWaits==1&&d.boss->takeNotices().empty());
    t.run(2000,100);
    CHECK(d.boss->role()==storyboss::Role::None&&d.boss->counters().refusedUnknown==1&&loggedRefusal(d)&&d.game.writes==0);
    t.run(5000,100);
    CHECK(d.boss->counters().refusedUnknown==1&&d.boss->takeNotices().size()==1);
}

static void humanConfig(){
    std::string base=R"({"server":"10.1.2.3","slot":0,"nickname":"test","provider":"game","session":123,"game_thread":true,"puppet_probe":true,"required":true,"others":4,"relay":"127.0.0.1:8090","relay_key":"k","player_id":7,"relay_mode":"broadcast","discovery_sha256":")";
    base+=discovery::PinnedHash; // close the hash string, append options below
    auto config=[&](const std::string& options){return mod::parseConfig(base+"\","+options+"}");};
    auto refused=[&](const std::string& options){try{config(options);return false;}catch(const std::exception&){return true;}};
    auto defaults=config("\"group_bosses\":true");
    // Higgs and Cliff go with the story bosses unless turned off one by one; group_bosses itself is on in group play.
    CHECK(defaults.groupBossHiggs&&defaults.groupBossCliff&&defaults.groupBossHiggsUnitRva==0x3e2b878&&defaults.groupBossCliffUnitRva==0x3e2a8b0);
    {auto plain=config("\"group_boss_scale\":true");CHECK(plain.groupBosses&&plain.groupBossHiggs&&plain.groupBossCliff);}
    {auto off=config("\"group_bosses\":false");CHECK(!off.groupBossHiggs&&!off.groupBossCliff);}
    {auto one=config("\"group_bosses\":true,\"group_boss_cliff\":false");CHECK(one.groupBossHiggs&&!one.groupBossCliff);}
    // The shared boss copy: on by default (new features are), the lethal guard stays on until the player lets a hit end the boss.
    CHECK(defaults.groupBossMirror&&defaults.groupBossHits&&defaults.groupBossFinish&&defaults.groupBossScale&&!defaults.groupBossHitsLethal);
    {auto off=config("\"group_bosses\":true,\"group_boss_mirror\":false,\"group_boss_hits\":false,\"group_boss_finish\":false,\"group_boss_hits_lethal\":true");
     CHECK(!off.groupBossMirror&&!off.groupBossHits&&!off.groupBossFinish&&off.groupBossHitsLethal);
     CHECK(refused("\"group_boss_mirror\":1"));}
    for(auto kind:{"higgs","cliff"}){
        auto key=std::string("\"group_boss_")+kind+"\":";
        CHECK(refused("\"group_bosses\":false,"+key+"true"));
        CHECK(refused("\"group_bosses\":true,"+key+"1"));
        auto c=config("\"group_bosses\":true,"+key+"true");
        CHECK((std::string(kind)=="higgs"?c.groupBossHiggs:c.groupBossCliff));
        auto rva=std::string("\"group_boss_")+kind+"_unit_rva\":";
        c=config("\"group_bosses\":true,"+key+"true,"+rva+"1052672");
        CHECK((std::string(kind)=="higgs"?c.groupBossHiggsUnitRva:c.groupBossCliffUnitRva)==1052672);
        CHECK(refused(rva+"7")&&refused(rva+"4294967296")&&refused(rva+"\"1052672\""));
    }
}

// Catcher notify feed consumer in StoryBoss: matched Defeat on a BT story boss posts Phase::Defeated immediately when the
// catcher disappears into the lingering BossBattle cutscene (even from >Floor HP, with no MisreadGraceMs stall or refusal);
// unmatched id, plain Gone, Annihilate, and human bosses never falsely credit defeat.
static void catchFeedConsumer(){
    auto mkEdge=[](catchfeed::Kind k,uint32_t id,bool def=false,bool ann=false){
        catchfeed::Edge e;e.kind=k;e.id=id;e.defeated=def;e.annihilated=ann;return e;};
    // 1) BT story boss (Catcher): owner kills from 25% HP -> Defeat(1) + BossBattle lingers with no catcher -> Phase::Defeated immediately, visitor gets ownerDefeated.
    {Sim s;auto& o=s.add(1,{0,0,0});auto& v=s.add(2,{5,0,0});
     o.game.setBossPos({2,0,0});v.game.setBossPos({2,0,0});
     o.game.start(bc::StoryBossCatcher,1);v.game.start(bc::StoryBossCatcher,1);
     s.run(2500);CHECK(o.boss->role()==storyboss::Role::Owner&&v.boss->joined());
     o.game.hit(0,75);s.run(600);
     o.boss->onCatchEdge(mkEdge(catchfeed::Kind::Defeat,1,true,false));
     o.game.lingerNoCatcher();
     s.run(400);   // far shorter than MisreadGraceMs (1500 ms)
     CHECK(o.boss->role()==storyboss::Role::None&&o.boss->counters().catchDefeats==1&&o.boss->counters().misreads==0&&o.boss->counters().refusedUnknown==0);
     CHECK(v.boss->takeOwnerDefeated()&&v.boss->role()==storyboss::Role::None);}
    // 2) Unmatched catcher id is ignored: lingering BossBattle stalls in misreadGrace and never sends Phase::Defeated.
    {Sim s;auto& o=s.add(1,{0,0,0});auto& v=s.add(2,{5,0,0});
     o.game.setBossPos({2,0,0});v.game.setBossPos({2,0,0});
     o.game.start(bc::StoryBossCatcher,1);v.game.start(bc::StoryBossCatcher,1);
     s.run(2500);CHECK(o.boss->role()==storyboss::Role::Owner&&v.boss->joined());
     o.boss->onCatchEdge(mkEdge(catchfeed::Kind::Defeat,99,true,false));
     o.game.lingerNoCatcher();s.run(400);
     CHECK(o.boss->counters().catchDefeats==0&&o.boss->role()==storyboss::Role::Owner&&!v.boss->takeOwnerDefeated());}
    // 3) Plain Gone (no Defeat/Annihilate) stays ambiguous: never posts Phase::Defeated.
    {Sim s;auto& o=s.add(1,{0,0,0});auto& v=s.add(2,{5,0,0});
     o.game.setBossPos({2,0,0});v.game.setBossPos({2,0,0});
     o.game.start(bc::StoryBossCatcher,1);v.game.start(bc::StoryBossCatcher,1);
     s.run(2500);CHECK(o.boss->role()==storyboss::Role::Owner&&v.boss->joined());
     o.boss->onCatchEdge(mkEdge(catchfeed::Kind::Gone,1,false,false));
     o.game.lingerNoCatcher();s.run(400);
     CHECK(o.boss->counters().catchDefeats==0&&o.boss->role()==storyboss::Role::Owner&&!v.boss->takeOwnerDefeated());}
    // 4) Annihilate overrides Defeat and never posts Phase::Defeated.
    {Sim s;auto& o=s.add(1,{0,0,0});auto& v=s.add(2,{5,0,0});
     o.game.setBossPos({2,0,0});v.game.setBossPos({2,0,0});
     o.game.start(bc::StoryBossCatcher,1);v.game.start(bc::StoryBossCatcher,1);
     s.run(2500);CHECK(o.boss->role()==storyboss::Role::Owner&&v.boss->joined());
     o.boss->onCatchEdge(mkEdge(catchfeed::Kind::Defeat,1,true,false));
     o.boss->onCatchEdge(mkEdge(catchfeed::Kind::Annihilate,1,true,true));
     o.game.lingerNoCatcher();s.run(400);
     CHECK(o.boss->counters().catchAnnihilates==1&&o.boss->role()==storyboss::Role::Owner&&!v.boss->takeOwnerDefeated());}
    // 5) Human story boss (Cliff): catcher notify edges are ignored and never credit defeat.
    {Sim s;storyboss::Settings cliffOn;cliffOn.cliff=true;
     auto& o=s.add(1,{0,0,0},cliffOn);auto& v=s.add(2,{5,0,0},cliffOn);
     o.game.setBossPos({2,0,0});v.game.setBossPos({2,0,0});
     o.game.start(bc::StoryBossCliff,1);v.game.start(bc::StoryBossCliff,1);
     s.run(2500);CHECK(o.boss->role()==storyboss::Role::Owner&&v.boss->joined());
     o.boss->onCatchEdge(mkEdge(catchfeed::Kind::Defeat,1,true,false));
     o.game.lingerNoCatcher();s.run(400);
     CHECK(o.boss->counters().catchDefeats==0&&o.boss->role()==storyboss::Role::Owner&&!v.boss->takeOwnerDefeated());}
}


// A human boss beaten in the owner's game: BossBattle stays on with AfterBeatBoss through the ending and the reader no longer
// sees him (Cliff's life 0, Higgs past his last phase). The owner posts the defeat (the visitor's copy gets it), not a type
// change (live 2026-12-17). The visitor's own boss, still standing, starts no fight of its own while its defeat is given.
// Mutant HUMAN_DEFEAT_DROPPED.
static void humanDefeatInTheEnding(){
    for(uint8_t kind:{uint8_t(bc::StoryBossCliff),uint8_t(bc::StoryBossHiggs)}){
        Sim s;storyboss::Settings on;on.cliff=true;on.higgs=true;
        auto& o=s.add(1,{0,0,0},on);auto& v=s.add(2,{5,0,0},on);
        o.game.setBossPos({2,0,0});v.game.setBossPos({2,0,0});
        o.game.start(kind,1);v.game.start(kind,1);
        s.run(2500);CHECK(o.boss->role()==storyboss::Role::Owner&&v.boss->joined());
        o.game.lingerBeaten();s.run(400);
        CHECK(v.boss->takeOwnerDefeated());
        CHECK(o.boss->role()==storyboss::Role::None&&v.boss->role()==storyboss::Role::None);
        bool unsupported=false,defeated=false;
        for(auto& r:o.logs){unsupported=unsupported||r.find("unsupported type")!=std::string::npos;defeated=defeated||r.find("closed ownership (story boss defeated)")!=std::string::npos;}
        CHECK(defeated&&!unsupported);
        // the visitor's boss stands while the glue gives it the defeat: held quiet, no new fight
        for(int i=0;i<300;++i){v.boss->holdDefeatQuiet(s.clock(v));s.step();}
        CHECK(v.boss->role()==storyboss::Role::None);
        s.run(12000);CHECK(v.boss->role()==storyboss::Role::Owner);   // the hold let go: its own fight again
    }
}

int main(){
    placeWire();catcherOwnership();
    formats();whaleSharedFight();humanBossAndIsolation();replaysOptedIn();simultaneousMerge();
    handOffAndTakeover();mirrorRateAndThreshold();unknownRefused();startGrace();nativeReader();
    humanNativeReaders();higgsActorHealth();titanArena();titanNativeHealth();humanSharedNativeHealth();humanStartGrace();humanConfig();higgsPhases();misreadGrace();
    mirrorWire();hitWire();relayedHits();higgsFinishRelayed();settlingHold();lifeHeldByTheEngine();catcherFinish();humanDefeatInTheEnding();catchFeedConsumer();
    if(failures)return 1;
    std::puts("storyboss ok");return 0;
}
