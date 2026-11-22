// Story bosses fought together (storyboss.h), game-free: every player runs a StoryBoss over a real broadcast client
// and a Sandbox through the real world/relay.h in memory, each on its own clock. Covers: wire format strictness,
// BT story bosses (Whale/Titan/Catcher), human bosses (Higgs/Cliff) with stagger, nearest-player owner election,
// simultaneous-start merge, active nearest-player hand-off with hysteresis (no flapping), owner death/disconnect
// takeover, rate and threshold limits on health mirroring, floor safety (never 0), no heal, no echo, no double-count
// under packet loss, safe refusal of unknown boss types (not while a fight is still starting), kind isolation, bystander refusal, and replay isolation.
// Every protection has a mutant (MUTANT_STORYBOSS_*; mod/Makefile) that this test must fail.
#include "storyboss.h"
#include "../world/relay.h"
#include "ui.h"
#include <cmath>
#include <cstdio>
#include <deque>
#include <memory>
using namespace mod;
namespace bc=ds::broadcast;
unsigned failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"storyboss oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)

namespace {
const std::array<uint8_t,16> Build{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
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
            p->boss->tick(p->game.local(p->at),*p->client,t);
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
    {auto x=b;x[5]=1;CHECK(!storyboss::decodeState(x));}     // reserved byte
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
    {auto x=c;x[6]=1;CHECK(!storyboss::decodeReport(x));}
}

// Three players in the same Whale story boss fight: nearest elects as owner, damage from all players counts on one
// health bar, packet loss never heals and never double-counts, floor prevents 0 writes, bystander never joins.
static void whaleSharedFight(){
    Sim s;
    auto& a=s.add(1,{20,0,0});   // 20 m from boss
    auto& b=s.add(2,{5,0,0});    // 5 m from boss -> nearest!
    auto& c=s.add(3,{35,0,0});   // 35 m from boss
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
    Sim s;
    auto& h1=s.add(10,{3,0,0});
    auto& h2=s.add(11,{12,0,0});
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
    for(auto* p:{&a,&b,&c}){p->game.setBossPos({0,0,0});p->game.start(bc::StoryBossWhale,1);}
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

int main(){
    formats();whaleSharedFight();humanBossAndIsolation();replaysOptedIn();simultaneousMerge();
    handOffAndTakeover();mirrorRateAndThreshold();unknownRefused();startGrace();nativeReader();
    if(failures)return 1;
    std::puts("storyboss ok");return 0;
}
