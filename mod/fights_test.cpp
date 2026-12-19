// Fights with visitors (fights.h), game-free: every player a Fights over a broadcast client and a Sandbox (a game
// without the game: a catcher manager, gazers, a porter), through the players' own server (world/relay.h) in memory,
// each on a clock of its own. One owner and up to nine visitors (ten Sams), a tenth refused, a player with join_fights
// off, a player beyond the fight; damage both ways as one health bar on the owner's terms, the last hit, the owner
// leaving, a visitor whose own fight comes first, a visitor that also hosts. Every protection has a mutant
// (MUTANT_FIGHT_*; mod/Makefile) that this test must fail.
#include "fights.h"
#include "../world/relay.h"
#include <cmath>
#include <cstdio>
#include <deque>
#include <memory>
#define TEST_LABEL "fights"
#include "../common/test_support.h"
using namespace mod;namespace bc=ds::broadcast;
namespace {
const std::array<uint8_t,16> Build{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
struct Player {
    uint64_t id=0;world::RelayAddress address;uint64_t offset=0;std::array<double,3> at{};uint32_t area=200;bool electionLost=false,keepsLost=false;bool gone=false,postsLost=false;   // postsLost: its POSTs never arrive
    std::unique_ptr<bc::Client> client;fights::Sandbox game;std::unique_ptr<fights::Fights> fights;
    std::vector<std::vector<float>> livesSeen;   // this game's catchers at every look while a fight runs
    bool rose=false;                              // a catcher's life here ever went up during one fight
    bool unavailable=false;                       // this game is in a load: the porter is not in play
    std::vector<fights::Place> places;            // this game's catchers' places (the glue reads them for an owner)
    bool yieldsLost=false;                        // its JOIN yields never arrive (an older server drops them)
    bool joinsLost=false;                         // its JOIN joins never arrive
    uint64_t followGaps=0;                        // looks with its shown copy joined but nothing followed
    uint64_t transfers=0;                         // TRANSFER datagrams this player received
};
struct Sim {
    struct Datagram {bool up=false;world::RelayAddress address;std::vector<uint8_t> bytes;};
    uint64_t now=100000;std::deque<Datagram> queue;std::vector<std::unique_ptr<Player>> players;
    static world::RelayConfig relayConfig(){world::RelayConfig c;c.token="k";c.seed=7;c.maxPlayers=64;return c;}
    world::Relay relay{relayConfig(),[this](const world::RelayAddress& to,const uint8_t* d,size_t n){queue.push_back({false,to,{d,d+n}});}};
    uint64_t clock(const Player& p) const {return now+p.offset;}
    Player& add(uint64_t id,std::array<double,3> at,bool host,bool join,bool handoff=false,bool copies=false){
        auto p=std::make_unique<Player>();p->id=id;p->at=at;p->offset=id*7919;p->address={0x7f000001,uint16_t(40000+players.size())};
        auto address=p->address;
        bc::ClientConfig c;c.token="k";c.nickname="Porter "+std::to_string(id);c.id=id;c.build=Build;
        p->client=std::make_unique<bc::Client>(c,[this,address](const uint8_t* d,size_t n){queue.push_back({true,address,{d,d+n}});});
        fights::Settings s;s.host=host;s.join=join;s.handoff=handoff;s.copies=copies;
        p->fights=std::make_unique<fights::Fights>(s,p->game.api(),[](const std::string&){});
        players.push_back(std::move(p));return *players.back();}
    Player& at(uint64_t id){for(auto& p:players)if(p->id==id)return *p;std::abort();}
    void step(){
        now+=20;
        for(auto& p:players){
            if(p->gone)continue;
            auto t=clock(*p);p->client->setPosition(p->at,p->area);p->client->tick(t);p->client->takeEvents();
            auto before=p->game.lives();bool was=p->game.active();
            auto local=p->game.local(p->at,!p->unavailable);local.area=p->area;if(p->game.active())local.places=p->places;
            p->fights->tick(local,*p->client,t);
            if(p->fights->joined()&&p->fights->shown()&&!p->fights->follow())++p->followGaps;
            if(p->game.active()){
                if(was&&before.size()==p->game.lives().size())for(size_t i=0;i<before.size();++i)if(p->game.lives()[i]>before[i]+0.001f)p->rose=true;
                p->livesSeen.push_back(p->game.lives());}
        }
        size_t due=queue.size();
        for(size_t i=0;i<due;++i){
            auto d=std::move(queue.front());queue.pop_front();
            if(d.up){
                bool lost=false;for(auto& p:players)if(p->address==d.address&&d.bytes.size()>6)
                    lost=lost||(p->postsLost&&d.bytes[6]==uint8_t(bc::Type::Post))||(p->keepsLost&&d.bytes[6]==uint8_t(bc::Type::Fight))
                        ||(p->yieldsLost&&d.bytes[6]==uint8_t(bc::Type::Join)&&d.bytes.size()>28&&d.bytes[28]==uint8_t(bc::JoinOp::Yield))
                        ||(p->joinsLost&&d.bytes[6]==uint8_t(bc::Type::Join)&&d.bytes.size()>28&&d.bytes[28]==uint8_t(bc::JoinOp::Join));
                if(!lost)relay.receive(d.address,d.bytes.data(),d.bytes.size(),now);
                continue;}
            for(auto& p:players)if(!p->gone&&p->address==d.address){
                if(p->electionLost&&d.bytes.size()>6&&d.bytes[6]==uint8_t(bc::Type::Transfer)){p->electionLost=false;continue;}
                if(d.bytes.size()>6&&d.bytes[6]==uint8_t(bc::Type::Transfer))++p->transfers;
                p->client->receive(d.bytes.data(),d.bytes.size(),clock(*p));}}
        relay.tick(now);
    }
    void run(uint64_t ms){for(uint64_t t=0;t<ms;t+=20)step();}
    // Hits land between looks, as the game's do.
    void hit(Player& p,float percent){p.game.hit(0,percent);}
};
float life(const Player& p){return p.game.lives().empty()?-1.f:p.game.lives()[0];}
bool near(float a,float b){return std::fabs(a-b)<=0.05f;}
}

// Ten Sams: one owner, nine visitors; a tenth player refused for the cap, one with join_fights off, one beyond the fight.
static void ten(){
    Sim s;auto& o=s.add(1,{0,0,0},true,false);
    std::vector<Player*> v;for(uint64_t i=0;i<10;++i)v.push_back(&s.add(10+i,{double(i)*2,0,5},false,true));
    auto& off=s.add(30,{3,0,3},false,false);auto& far=s.add(31,{320,0,0},false,true);
    // Gazers: the same in every world (their locators' UUIDs are).
    for(auto& p:s.players)for(uint64_t k:{0x501ull,0x502ull})p->game.gazer(k,300);
    s.run(1500);
    // A fight starts in the owner's game: announced, offered, joined by nine.
    o.game.start(1);s.run(1500);
    CHECK(o.fights->role()==fights::Role::Owner&&s.relay.fightOf(1)!=0);
    size_t joined=0,refused=0;
    for(auto* p:v){if(p->fights->joined())++joined;else if(p->fights->role()==fights::Role::None)++refused;}
    CHECK(joined==9&&refused==1&&s.relay.visitorsOf(1)==9);
    // Each visitor shows it: its own catcher fight started by the game's command, at the owner's life.
    for(auto* p:v){
        if(!p->fights->joined()){CHECK(p->game.commands.empty()&&!p->game.active());continue;}
        CHECK(p->game.commands==std::vector<uint8_t>{0}&&p->game.active()&&near(life(*p),100));}
    // Nobody else is asked anything: the player with join_fights off, the one beyond the fight, the owner.
    CHECK(off.game.commands.empty()&&off.fights->counters().statesTaken==0&&far.game.commands.empty()&&far.fights->role()==fights::Role::None);
    CHECK(s.relay.visiting(30)==0&&s.relay.visiting(31)==0&&o.game.commands.empty());
    // One health bar on the owner's terms: a visitor's hit is taken off the owner's catcher, and every visitor follows;
    // the owner's own hit too. Nothing is counted twice: the owner's life is 100 less the real hits.
    Player* first=nullptr;for(auto* p:v)if(p->fights->joined()){first=p;break;}
    s.hit(*first,10);s.run(1500);
    CHECK(near(life(o),90));for(auto* p:v)if(p->fights->joined())CHECK(near(life(*p),90));
    CHECK(near(float(first->fights->damage().own),10)&&near(float(o.fights->damage().own),0));
    CHECK(near(float(first->fights->damage().total),10)&&near(float(o.fights->damage().total),10));
    s.hit(o,20);s.run(1500);
    CHECK(near(life(o),70));for(auto* p:v)if(p->fights->joined())CHECK(near(life(*p),70));
    // Three visitors hit at once.
    int hitters=0;for(auto* p:v)if(p->fights->joined()&&p!=first&&hitters<3){s.hit(*p,5);++hitters;}
    s.run(2000);CHECK(near(life(o),55));for(auto* p:v)if(p->fights->joined())CHECK(near(life(*p),55));
    // A visitor's reports lost for a while: the owner's states, higher than his copy, never heal it; his damage arrives
    // with the next report that does (they are counted from the start of his visit).
    {Player* lossy=nullptr;for(auto* p:v)if(p->fights->joined()&&p!=first&&!lossy)lossy=p;
     CHECK(lossy);if(!lossy)return;
     lossy->postsLost=true;s.hit(*lossy,4);s.run(2000);CHECK(near(life(*lossy),51)&&near(life(o),55));
     lossy->postsLost=false;s.run(2000);CHECK(near(life(o),51));for(auto* p:v)if(p->fights->joined())CHECK(near(life(*p),51));}
    // A visitor's life never went up (the owner's older state never heals it), and nothing was written as zero.
    for(auto* p:v)CHECK(!p->rose&&p->game.unkillable==0);
    // A gazer destroyed in a visitor's world is destroyed in the owner's; in no other visitor's.
    first->game.kill(0x501);s.run(1500);
    CHECK(o.game.life(0x501)==0&&o.game.destroyed==std::vector<uint64_t>{0x501});
    for(auto* p:v)if(p!=first)CHECK(p->game.life(0x501)==300&&p->game.destroyed.empty());
    // A visitor's report reaches the owner only: no visitor took any.
    for(auto* p:v)CHECK(p->fights->counters().reportsTaken==0);
    CHECK(o.fights->counters().reportsTaken>0&&o.fights->counters().statesTaken==0);
    // A kill claim while the owner's catcher is far from the floor: refused, the fight goes on.
    {fights::Report r;r.killed=true;   // a kill, and no damage
     Player* liar=nullptr;for(auto* p:v)if(p->fights->joined()&&p!=first&&!liar)liar=p;
     CHECK(liar);if(!liar)return;
     s.run(100);liar->client->postFight(fights::encode(r));s.run(500);
     CHECK(o.game.active()&&o.fights->counters().killsRefused==1&&o.fights->counters().killsTaken==0&&near(life(o),51));}
    // The last hit: visitors take the owner's catcher to the floor; one visitor's own hit kills his copy; the owner takes
    // the kill (its catcher is at the floor) and ends its fight with the area cleared; every visitor's copy ends the same
    // way; the visits end; the owner closes.
    s.hit(*first,50.9f);s.run(1500);
    CHECK(near(life(o),bts::HealthSync::Floor)&&o.game.active());
    for(auto* p:v)if(p->fights->joined())CHECK(near(life(*p),bts::HealthSync::Floor));
    Player* last=nullptr;for(auto* p:v)if(p->fights->joined()&&p!=first)last=p;
    CHECK(last);if(!last)return;
    s.hit(*last,1);CHECK(!last->game.active()&&last->game.cleared()==1);
    s.run(3000);
    CHECK(!o.game.active()&&o.game.cleared()==1&&o.game.commands==std::vector<uint8_t>{1}&&o.fights->counters().killsTaken==1);
    for(auto* p:v){
        if(p==last){CHECK(p->game.commands==std::vector<uint8_t>{0}&&p->game.cleared()==1);continue;}
        if(p->game.commands.empty())continue;   // the one refused for the cap
        CHECK(p->game.commands==(std::vector<uint8_t>{0,1})&&!p->game.active()&&p->game.cleared()==1);}
    for(auto* p:v)CHECK(p->fights->role()==fights::Role::None&&s.relay.visiting(p->id)==0);
    CHECK(o.fights->role()==fights::Role::None&&s.relay.fightOf(1)==0);
    // The worlds that took no part are as they were.
    CHECK(off.game.writes==0&&off.game.cleared()==0&&far.game.writes==0&&far.game.cleared()==0);
}

// The owner leaves in the middle of a fight: every visitor is released and his copy is sent back with no cleared area
// (nothing the visit made stays in his game); his own world keeps everything else it had.
static void ownerLeaves(){
    Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);auto& b=s.add(3,{8,0,0},true,true);
    for(auto& p:s.players)p->game.gazer(0x700,300);
    s.run(1500);o.game.start(1);s.run(1500);
    CHECK(a.fights->joined()&&b.fights->joined()&&a.game.active()&&b.game.active());
    // A visitor that also hosts never announces the fight it shows.
    CHECK(s.relay.fightOf(3)==0&&b.fights->role()==fights::Role::Visitor&&b.fights->counters().hosted==0);
    s.hit(o,30);s.run(1500);CHECK(near(life(a),70)&&near(life(b),70));
    a.game.kill(0x700);s.run(1000);CHECK(o.game.life(0x700)==0);
    auto writes=a.game.writes;auto cleared=a.game.cleared();
    // The owner's game goes away (BYE).
    o.client->bye();o.gone=true;s.run(1500);
    for(auto* p:{&a,&b}){
        CHECK(p->fights->role()==fights::Role::None&&!p->fights->joined()&&s.relay.visiting(p->id)==0);
        // The copy is sent back once (not the cleared command: no cleared area), and is over.
        CHECK(p->game.commands==std::vector<uint8_t>{0}&&p->game.sentBack==1&&!p->game.active()&&p->fights->counters().sentBack==1&&!p->fights->shown());
        CHECK(p->game.unkillable==0&&p->game.destroyed.empty());}
    CHECK(a.game.writes==writes&&a.game.cleared()==cleared&&b.game.cleared()==0&&b.game.life(0x700)==300);
    // The copy is never announced, even after the visit, by the visitor that hosts; nothing is sent back twice.
    s.run(1000);CHECK(s.relay.fightOf(3)==0&&b.fights->counters().hosted==0&&a.game.sentBack==1&&b.game.sentBack==1);
    // The next fight of his own is his and is announced, and is never sent back.
    b.game.start(1);s.run(1500);CHECK(s.relay.fightOf(3)!=0&&b.fights->role()==fights::Role::Owner);
    // And a visitor released is free to join another fight: a's game joins b's.
    s.run(3000);CHECK(a.fights->joined()&&s.relay.visiting(2)==3&&b.game.sentBack==1&&b.game.active());
}

// A game that runs a fight of its own takes no offer: its own comes first, and nothing is written to it.
static void ownFirst(){
    Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
    s.run(1500);a.game.start(1);s.hit(a,25);s.run(500);o.game.start(1);s.run(2500);
    CHECK(o.fights->role()==fights::Role::Owner&&a.fights->role()==fights::Role::None&&s.relay.visiting(2)==0);
    CHECK(a.fights->counters().joined==0&&a.fights->counters().ownFirst>=1&&a.game.commands.empty()&&a.game.writes==0&&near(life(a),75));
    // Its own fight over, it joins.
    a.game.end(true);s.run(2500);CHECK(a.fights->joined()&&a.game.commands==std::vector<uint8_t>{0});
}

// A story boss: never offered, and a game in one joins nobody's fight.
static void boss(){
    Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
    s.run(1500);o.game.boss=true;o.game.start(1);s.run(2500);
    CHECK(o.fights->role()==fights::Role::None&&o.fights->counters().hosted==0&&a.game.commands.empty());
    Sim t;auto& p=t.add(1,{0,0,0},true,false);auto& q=t.add(2,{5,0,0},false,true);
    t.run(1500);q.game.boss=true;p.game.start(1);t.run(2500);
    CHECK(p.fights->role()==fights::Role::Owner&&!q.fights->joined()&&q.game.commands.empty());
}

// A BossBattle that comes after the fight began (a followed story cutscene spawns the catcher first, live 2026-12-14): the
// owner closes its fight and holds no role, so the story boss sharing can take it; a visitor whose own game enters one leaves.
static void bossLate(){
    Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
    s.run(1500);o.game.start(1);s.run(2500);
    CHECK(o.fights->role()==fights::Role::Owner&&a.fights->joined());
    o.game.boss=true;s.run(1500);
    CHECK(o.fights->role()==fights::Role::None&&o.fights->counters().bossYielded==1&&s.relay.fightOf(1)==0);
    s.run(3000);CHECK(o.fights->role()==fights::Role::None&&o.fights->counters().hosted==1);   // never offered again
    Sim t;auto& p=t.add(1,{0,0,0},true,false);auto& q=t.add(2,{5,0,0},false,true);
    t.run(1500);p.game.start(1);t.run(2500);CHECK(q.fights->joined()&&q.fights->role()==fights::Role::Visitor);
    q.game.boss=true;t.run(1500);
    CHECK(q.fights->role()==fights::Role::None&&q.fights->counters().bossYielded==1&&q.fights->counters().released>=1);
}

// The wire formats: whole or nothing.
static void formats(){
    fights::State st;st.phase=fights::Phase::Cleared;st.lives={100,0.05f,55.5f};
    auto b=fights::encode(st);auto d=fights::decodeState(b);
    CHECK(b.size()==10&&d&&d->phase==fights::Phase::Cleared&&d->lives.size()==3&&near(d->lives[1],0.05f)&&near(d->lives[2],55.5f));
    for(size_t n=0;n<b.size();++n)CHECK(!fights::decodeState({b.begin(),b.begin()+long(n)}));
    {auto x=b;x[1]=4;CHECK(!fights::decodeState(x));x=b;x[3]=1;CHECK(!fights::decodeState(x));x=b;x[4]=0xff;x[5]=0xff;CHECK(!fights::decodeState(x));}
    fights::Report r;r.killed=true;r.caught=2;r.damage={10.5f,0};r.gazers={0x501,(uint64_t(1)<<52)-1};
    auto c=fights::encode(r);auto e=fights::decodeReport(c);
    CHECK(c.size()==8+8+16&&e&&e->killed&&e->caught==2&&near(e->damage[0],10.5f)&&e->gazers==r.gazers);
    for(size_t n=0;n<c.size();++n)CHECK(!fights::decodeReport({c.begin(),c.begin()+long(n)}));
    {auto x=c;x[1]=2;CHECK(!fights::decodeReport(x));x=c;x[6]=1;CHECK(!fights::decodeReport(x));x=c;x.back()=0x10;CHECK(!fights::decodeReport(x));}
    r.gazers.resize(fights::MaxGazers+1);CHECK(fights::encode(r).empty());
}

// The floor: an owner's catcher left at almost nothing by its own hit is shown at the floor, never at zero (a catcher
// written to zero cannot die).
static void floor(){
    Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
    s.run(1500);o.game.start(1);s.run(1500);CHECK(a.fights->joined());
    s.hit(o,99.996f);s.run(1000);CHECK(o.game.active()&&life(o)<0.01f);
    CHECK(near(life(a),bts::HealthSync::Floor)&&a.game.unkillable==0);
}

// A visitor's damage that reaches the end of the owner's catcher is a real hit: the game ends the catcher as it ends one a weapon took
// down. When that hit does not deliver, the catcher is left at the floor as before (never written to zero).
static void finishingHit(){
    Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
    s.run(1500);o.game.start(1);s.run(1500);CHECK(a.fights->joined());
    s.hit(a,99.995f);s.run(1500);
    CHECK(o.game.finishes==1&&o.fights->counters().finishes==1&&life(o)==0.f&&o.game.unkillable==0&&o.game.finishesAtFloor==1);
    Sim t;auto& o2=t.add(1,{0,0,0},true,false);auto& a2=t.add(2,{5,0,0},false,true);
    t.run(1500);o2.game.start(1);t.run(1500);CHECK(a2.fights->joined());
    o2.game.finishOk=false;t.hit(a2,99.995f);t.run(1500);
    CHECK(o2.game.finishes==0&&o2.fights->counters().finishFailed==1&&near(life(o2),bts::HealthSync::Floor)&&o2.game.unkillable==0);
}

// A visitor who goes out of reach is released; back in reach (his copy over, after the quiet time) he joins the same
// fight again: what he did before is not taken again, what he does now is.
static void rejoin(){
    Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
    s.run(1500);o.game.start(1);s.run(1500);CHECK(a.fights->joined());
    s.hit(a,10);s.run(1500);CHECK(near(life(o),90));
    a.at={400,0,0};s.run(1500);CHECK(a.fights->role()==fights::Role::None&&s.relay.visiting(2)==0&&!a.game.active()&&a.game.sentBack==1&&a.game.cleared()==0);
    a.at={5,0,0};s.run(3000);CHECK(!a.fights->joined());   // not at once
    s.run(9000);CHECK(a.fights->joined()&&a.game.commands==(std::vector<uint8_t>{0,0})&&near(life(a),90));
    s.hit(a,5);s.run(1500);CHECK(near(life(o),85)&&near(life(a),85));
}

// The owner's fight is lost while the visitor's game is in a load: the copy is not sent back there (the catcher manager
// may be another world's); it is sent back at the first look with the porter in play. A copy that ended by itself in
// the meantime is left alone, and so is a fight of the game's own that the visit never made. A copy the mod already
// ended for a trap's cleanup (endCopy) is not ended twice and is not reported as the visitor's kill.
static void lostVisit(){
    {Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
     s.run(1500);o.game.start(1);s.run(1500);CHECK(a.fights->joined()&&a.game.active());
     a.unavailable=true;o.game.end(false);s.run(2500);
     CHECK(a.fights->role()==fights::Role::None&&a.game.active()&&a.game.sentBack==0);   // waits: nothing in a load
     a.unavailable=false;s.run(500);
     CHECK(!a.game.active()&&a.game.sentBack==1&&a.game.cleared()==0&&a.game.commands==std::vector<uint8_t>{0});}
    {Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
     s.run(1500);o.game.start(1);s.run(1500);CHECK(a.fights->joined()&&a.game.active());
     a.unavailable=true;o.game.end(false);s.run(2500);a.game.end(false);s.run(500);   // his copy ended by itself (the load)
     a.unavailable=false;a.game.start(1);s.run(1500);                                 // a fight of his game's own
     CHECK(a.game.active()&&a.game.sentBack==0&&a.fights->counters().sentBack==0);}
    {Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
     s.run(1500);CHECK(!a.fights->endCopy("no copy"));a.game.start(1);s.run(500);CHECK(!a.fights->endCopy("its own fight")&&a.game.active());
     a.game.end(false);s.run(500);o.game.start(1);s.run(1500);CHECK(a.fights->joined()&&a.game.active());
     CHECK(a.fights->endCopy("a trap's cleanup")&&!a.game.active()&&a.game.sentBack==1&&!a.fights->endCopy("again"));
     s.run(1500);CHECK(o.game.active()&&o.fights->counters().killsTaken==0&&o.fights->counters().killsRefused==0);   // not his kill
     CHECK(a.game.commands==std::vector<uint8_t>{0}&&!a.game.active());                                              // and no second copy
     o.game.end(false);s.run(2500);CHECK(a.fights->role()==fights::Role::None&&a.game.sentBack==1&&a.game.cleared()==0);}
}

// Two through eight visitors: independent cumulative reports, late join, one nearest successor, then the next.
static void manyHandoffs(){
    for(size_t count=2;count<=8;++count){
        Sim s;auto& o=s.add(1,{0,0,0},true,false,true);std::vector<Player*> visitors;
        for(size_t i=0;i<count;++i)visitors.push_back(&s.add(100-i,{double(i+1)*3,0,0},true,true,i<2));
        s.run(1500);o.game.start();s.run(2000);
        for(auto* p:visitors)CHECK(p->fights->joined());
        for(auto* p:visitors)s.hit(*p,2);
        s.run(1800);
        float expected=100-2*float(count);CHECK(near(life(o),expected));
        auto& late=s.add(30,{35,0,0},false,true,false);s.run(1800);CHECK(late.fights->joined()&&near(life(late),expected));
        // The successor has a hit that never reached the old owner. Its report must count once after the snapshot.
        visitors[0]->postsLost=true;s.hit(*visitors[0],3);s.run(500);
        for(auto* p:visitors)p->electionLost=true;
        o.client->bye();o.gone=true;visitors[0]->postsLost=false;s.run(2200);expected-=3;
        CHECK(s.relay.fightOf(1)==0&&visitors[0]->fights->role()==fights::Role::Owner);
        for(auto* p:visitors)CHECK(near(life(*p),expected));
        CHECK(near(life(late),expected));
        for(auto* p:visitors)s.hit(*p,1);
        s.run(2500);expected-=float(count);
        for(auto* p:visitors)CHECK(near(life(*p),expected));
        CHECK(near(life(late),expected));
        visitors[0]->client->bye();visitors[0]->gone=true;s.run(2200);
        CHECK(visitors[1]->fights->role()==fights::Role::Owner);
        size_t owners=0;for(auto& p:s.players)if(!p->gone&&p->fights->role()==fights::Role::Owner)++owners;CHECK(owners==1);
        s.run(2000);for(size_t i=1;i<visitors.size();++i)CHECK(near(life(*visitors[i]),expected));
    }
}
static void successorIdReuse(){
    Sim s;auto& a=s.add(1,{0,0,0},true,false,true);auto& b=s.add(2,{3,0,0},true,true,true);auto& c=s.add(3,{6,0,0},true,true,true);
    s.run(1500);a.game.start();s.run(2000);a.client->bye();a.gone=true;s.run(2000);
    CHECK(b.fights->role()==fights::Role::Owner&&b.fights->fight()==2);
    b.keepsLost=true;s.run(4500);CHECK(c.fights->role()==fights::Role::Owner&&b.fights->role()==fights::Role::None);
    b.keepsLost=false;c.game.end(true);s.run(2500);b.game.end(false);s.run(500);
    auto& d=s.add(4,{0,0,0},true,false,true);s.run(500);d.game.start();s.run(2500);
    CHECK(b.fights->joined());
    d.client->bye();d.gone=true;s.run(2500);
    // b retired fight 2 earlier. An unrelated owner's fight 1 must not give b that fenced id again.
    CHECK(b.fights->role()==fights::Role::Owner&&b.fights->fight()!=2);
    s.hit(c,7);s.run(2000);CHECK(near(life(b),93)&&near(life(c),93));
}
static void pendingHitBeforeState(){
    Sim s;auto& o=s.add(1,{0,0,0},true,false,true);auto& v=s.add(2,{3,0,0},false,true,true);
    s.run(1500);o.game.start();s.run(2000);CHECK(v.fights->joined());
    // The visitor's 5% hit and a lower owner snapshot arrive before the next game-thread look. Applying that
    // snapshot first would replace both his observed health and baseline, silently dropping his own hit.
    s.hit(o,20);s.hit(v,5);
    fights::State state;state.lives={80};auto bytes=fights::encode(state);
    bc::Post p;p.player=o.id;p.owner=o.id;p.fight=o.fights->fight();p.version=uint32_t(o.client->counters().posts+1);p.payload=bytes.data();p.size=bytes.size();
    auto wire=bc::encodeDeliver(p);v.client->receive(wire.data(),wire.size(),s.clock(v));
    s.run(2000);CHECK(near(life(o),75)&&near(life(v),75));
}

// The map: a fight is offered within its owner's map only (the relay compares the fight's area with each player's), so the
// fight carries the owner's map; a player at the same coordinates in another map is never offered it.
static void areas(){
    Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& same=s.add(2,{3,0,0},false,true);auto& other=s.add(3,{3,0,0},false,true);other.area=300;
    s.run(1500);o.game.start(1);s.run(1500);
    CHECK(o.fights->role()==fights::Role::Owner&&same.fights->role()==fights::Role::Visitor&&same.game.active());
    CHECK(other.fights->role()==fights::Role::None&&!other.game.active());
}
// The owner's first catcher is not read for a while (its record, at one look after another): it keeps its place, so
// the visitor's copy is not taken down to the second catcher's life and the visitor's damage waits for the first.
static void unreadCatcher(){
    Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
    s.run(1500);o.game.start(2);s.run(1500);CHECK(a.fights->joined());
    o.game.hit(1,70);s.run(1000);CHECK(near(life(a),100));
    o.game.unread=0;s.run(1000);CHECK(near(life(a),100));
    s.hit(a,10);s.run(1000);CHECK(o.game.lives().size()==2&&near(o.game.lives()[0],100)&&near(o.game.lives()[1],30));
    o.game.unread=SIZE_MAX;s.run(1500);CHECK(near(o.game.lives()[0],90)&&near(o.game.lives()[1],30)&&near(life(a),90));
}
// The owner's fight ends and its cleared sphere comes a moment later (live 2026-12-06: s1's kill was told as lost and the
// visitors' copies sent back): the end waits for the sphere; with none it is a loss after fights::ClearWaitMs.
static void lateClear(){
    {Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
     s.run(1500);o.game.start(1);s.run(1500);CHECK(a.fights->joined()&&a.game.active());
     o.game.hit(0,99.5f);s.run(500);o.game.fall();s.run(1200);CHECK(a.game.active()&&a.game.sentBack==0);
     o.game.clear();s.run(2500);
     CHECK(!a.game.active()&&a.game.cleared()==1&&a.game.sentBack==0&&a.fights->role()==fights::Role::None);}
    {Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
     s.run(1500);o.game.start(1);s.run(1500);CHECK(a.fights->joined()&&a.game.active());
     o.game.hit(0,99.5f);s.run(500);o.game.fall();s.run(fights::ClearWaitMs+2500);
     CHECK(!a.game.active()&&a.game.cleared()==0&&a.game.sentBack==1&&a.fights->role()==fights::Role::None);}
}
// A visitor outside the catcher territory gets no fight from the game (live 2026-12-06): his copy is asked for at the
// owner's place, again every fights::BringRetryMs, until it comes up.
static void bringAgain(){
    Sim s;auto& o=s.add(1,{10,0,20},true,false);auto& a=s.add(2,{30,0,20},false,true);a.game.bringable=true;a.game.bringFails=3;
    {fights::Settings v;v.join=true;a.fights=std::make_unique<fights::Fights>(v,a.game.api(),[](const std::string&){});}
    s.run(1500);o.game.start(1);s.run(1500);CHECK(a.fights->role()==fights::Role::Visitor&&!a.game.active());
    s.run(4*fights::BringRetryMs+1000);
    CHECK(a.game.active()&&a.game.brought.size()==4&&a.fights->shown());
    for(auto& p:a.game.brought)CHECK(near(float(p[0]),10)&&near(float(p[2]),20));   // the owner's place, not his
    o.game.hit(0,40);s.run(1500);CHECK(near(life(a),60));
}
// A copy that never came up (every ask refused) and a visit that ends: this game owns its next fight and offers it.
static void phantomCopy(){
    Sim s;auto& o=s.add(1,{0,0,0},true,true);auto& a=s.add(2,{5,0,0},true,true);a.game.deaf=true;
    s.run(1500);o.game.start(1);s.run(1500);CHECK(a.fights->joined()&&!a.game.active());   // asked, nothing came
    o.game.end(false);s.run(2500);CHECK(a.fights->role()==fights::Role::None&&!a.fights->shown());
    a.game.deaf=false;a.game.start(1);s.run(1500);CHECK(a.fights->role()==fights::Role::Owner&&o.fights->role()==fights::Role::Visitor);
}
// Catcher notify feed consumer in Fights: matched Defeat clears even when killed from >KillLife before a cleared sphere;
// unmatched id and plain Gone preserve fallback; Annihilate resolves Lost immediately without ClearWaitMs; partial defeat
// in a multi-catcher fight does not force Cleared.
static void catchFeedConsumer(){
    auto mkEdge=[](catchfeed::Kind k,uint32_t id,bool def=false,bool ann=false){
        catchfeed::Edge e;e.kind=k;e.id=id;e.defeated=def;e.annihilated=ann;return e;};
    // 1) Matched Defeat on a one-shot kill from 20% HP before any cleared sphere: Cleared immediately.
    {Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
     s.run(1500);o.game.start(1);s.run(1500);CHECK(a.fights->joined()&&a.game.active());
     o.game.hit(0,80);s.run(400);
     o.fights->onCatchEdge(mkEdge(catchfeed::Kind::Defeat,1,true,false));
     o.game.fall();s.run(2000);
     CHECK(o.fights->counters().catchDefeats==1&&!a.game.active()&&a.game.cleared()==1&&a.game.sentBack==0&&a.fights->role()==fights::Role::None);}
    // 2) Unmatched catcher id is ignored: fight falling from 20% HP with no cleared sphere is Lost.
    {Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
     s.run(1500);o.game.start(1);s.run(1500);CHECK(a.fights->joined()&&a.game.active());
     o.game.hit(0,80);s.run(400);
     o.fights->onCatchEdge(mkEdge(catchfeed::Kind::Defeat,99,true,false));
     o.game.fall();s.run(2000);
     CHECK(o.fights->counters().catchDefeats==0&&!a.game.active()&&a.game.cleared()==0&&a.game.sentBack==1&&a.fights->role()==fights::Role::None);}
    // 3) Plain Gone (no Defeat/Annihilate) stays ambiguous: fight falling from 20% HP with no cleared sphere is Lost.
    {Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
     s.run(1500);o.game.start(1);s.run(1500);CHECK(a.fights->joined()&&a.game.active());
     o.game.hit(0,80);s.run(400);
     o.fights->onCatchEdge(mkEdge(catchfeed::Kind::Gone,1,false,false));
     o.game.fall();s.run(2000);
     CHECK(o.fights->counters().catchDefeats==0&&!a.game.active()&&a.game.cleared()==0&&a.game.sentBack==1&&a.fights->role()==fights::Role::None);}
    // 4) Annihilate on a dying fight (0.5% <= KillLife): Lost immediately, never waits ClearWaitMs (10 s).
    {Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
     s.run(1500);o.game.start(1);s.run(1500);CHECK(a.fights->joined()&&a.game.active());
     o.game.hit(0,99.5f);s.run(400);
     o.fights->onCatchEdge(mkEdge(catchfeed::Kind::Annihilate,1,false,true));
     o.game.fall();s.run(2000);
     CHECK(o.fights->counters().catchAnnihilates==1&&!a.game.active()&&a.game.cleared()==0&&a.game.sentBack==1&&a.fights->role()==fights::Role::None);}
    // 5) Two-catcher fight: only 1 of 2 defeated does NOT force Cleared; both defeated DOES.
    {Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
     s.run(1500);o.game.start(2);s.run(1500);CHECK(a.fights->joined()&&a.game.active());
     o.fights->onCatchEdge(mkEdge(catchfeed::Kind::Defeat,1,true,false));
     o.game.fall();s.run(2000);
     CHECK(!a.game.active()&&a.game.cleared()==0&&a.game.sentBack==1);}
    {Sim s;auto& o=s.add(1,{0,0,0},true,false);auto& a=s.add(2,{5,0,0},false,true);
     s.run(1500);o.game.start(2);s.run(1500);CHECK(a.fights->joined()&&a.game.active());
     o.fights->onCatchEdge(mkEdge(catchfeed::Kind::Defeat,1,true,false));
     o.fights->onCatchEdge(mkEdge(catchfeed::Kind::Defeat,2,true,false));
     o.game.fall();s.run(2000);
     CHECK(!a.game.active()&&a.game.cleared()==1&&a.game.sentBack==0);}
}
// One catcher entity: the owner's catchers' places go right before each state, a visitor's shown copy follows them, the
// relay's snapshot stays a state (a hand-off still runs), an older build drops the places, and the copy's catchers are woken
// before the mod ends the copy.
static void places(){
    std::vector<fights::Place> v(2);
    v[0].key=0x123456789abull;v[0].pos={-1920.47,145.05,-621.1};v[0].yaw=-3.0f;v[0].vel={1.5f,-0.25f,320.f};
    v[1].key=7;v[1].pos={1,2,3};v[1].yaw=3.1f;
    auto b=fights::encodePlaces(v);CHECK(b.size()==2+2*fights::PlaceBytes);
    auto d=fights::decodePlaces(b);
    CHECK(d&&d->size()==2);
    if(d&&d->size()==2){
        for(size_t i=0;i<2;++i){CHECK((*d)[i].key==v[i].key);for(unsigned k=0;k<3;++k)CHECK(std::fabs((*d)[i].pos[k]-v[i].pos[k])<=0.006);
            CHECK(std::fabs((*d)[i].yaw-v[i].yaw)<=0.001f);}
        CHECK(std::fabs((*d)[0].vel[0]-1.5f)<=0.006f&&std::fabs((*d)[0].vel[1]+0.25f)<=0.006f&&std::fabs((*d)[0].vel[2]-320.f)<=0.006f);}
    CHECK(!fights::decodeState(b));                                   // an older build drops it
    {auto t=b;t.pop_back();CHECK(!fights::decodePlaces(t));}
    {auto t=b;t[1]=0;CHECK(!fights::decodePlaces(t));}
    {auto t=b;t[1]=9;CHECK(!fights::decodePlaces(t));}
    {auto w=v;w[0].pos[0]=NAN;CHECK(fights::encodePlaces(w).empty());}
    {auto w=v;w[1].pos[2]=3e7;CHECK(fights::encodePlaces(w).empty());}
    CHECK(fights::encodePlaces({}).empty());
    // Matching: one on each side whatever the key; else by key, a key twice matching nothing.
    std::vector<bts::Catcher> mine(1);mine[0].key=99;
    CHECK(fights::matchPlaces(mine,{v[1]}).size()==1);
    mine.resize(2);mine[0].key=7;mine[1].key=0x123456789abull;
    {auto m=fights::matchPlaces(mine,v);CHECK(m.size()==2&&m[0].first==0&&m[0].second.key==7&&m[1].first==1);}
    mine[1].key=7;CHECK(fights::matchPlaces(mine,v).empty());
    // Live: an owner and two visitors (copies on), hand-off on.
    Sim s;auto& o=s.add(1,{0,0,0},true,false,true,true);auto& a=s.add(2,{5,0,0},false,true,true,true);auto& c=s.add(3,{8,0,0},false,true,true,true);
    o.places={fights::Place{}};o.places[0].pos={10,0,10};o.places[0].yaw=1.f;
    a.places={fights::Place{}};a.places[0].pos={40,0,40};c.places=a.places;
    s.run(1500);o.game.start();s.run(2000);
    CHECK(a.fights->joined()&&c.fights->joined()&&a.game.active());
    CHECK(o.fights->counters().places>0&&a.fights->counters().placesTaken>0&&a.fights->counters().malformed==0);
    auto* f=a.fights->follow();CHECK(f&&f->places.size()==1);
    if(f&&f->places.size()==1)CHECK(std::fabs(f->places[0].pos[0]-10)<0.01&&std::fabs(f->places[0].yaw-1.f)<0.001f);
    CHECK(!o.fights->follow());
    o.places[0].pos={12,0,10};s.run(600);
    f=a.fights->follow();CHECK(f&&f->places.size()==1&&std::fabs(f->places[0].pos[0]-12)<0.01);
    // A hit on the asleep copy is still the visitor's damage.
    s.hit(a,10);s.run(1500);CHECK(near(life(o),90));
    // The owner leaves: the snapshot the relay hands over is a state; the new owner follows nothing and posts its places.
    o.client->bye();o.gone=true;s.run(2500);
    auto& next=a.fights->role()==fights::Role::Owner?a:c;auto& other=&next==&a?c:a;
    CHECK(next.fights->role()==fights::Role::Owner&&!next.fights->follow());
    CHECK(other.fights->joined());
    s.run(1000);
    f=other.fights->follow();CHECK(f&&f->places.size()==1);
    if(f&&f->places.size()==1)CHECK(std::fabs(f->places[0].pos[0]-40)<0.01);
    // The owner's area is cleared: the visitor's copy is woken before its cleared command.
    CHECK(other.game.unfollowed.empty());
    next.game.hit(0,95);s.run(2500);
    CHECK(!other.game.unfollowed.empty()&&!other.fights->follow());
    if(!other.game.unfollowed.empty())CHECK(other.game.unfollowed[0]==std::string("the owner's area is cleared"));
    // A copy with copies off follows nothing; the places are no malformed state for it.
    Sim t;auto& p=t.add(1,{0,0,0},true,false,false,true);auto& q=t.add(2,{5,0,0},false,true,false,false);
    p.places={fights::Place{}};t.run(1500);p.game.start();t.run(2000);
    CHECK(q.fights->joined()&&!q.fights->follow()&&q.fights->counters().placesTaken>0&&q.fights->counters().malformed==0);
    // The owner's fight lost: the copy is sent back, woken first.
    Sim u;auto& uo=u.add(1,{0,0,0},true,false,false,true);auto& ua=u.add(2,{5,0,0},false,true,false,true);
    uo.places={fights::Place{}};u.run(1500);uo.game.start();u.run(2000);CHECK(ua.fights->follow());
    uo.game.end(false);u.run(2500);
    CHECK(ua.game.sentBack==1&&ua.game.unfollowed.size()==1&&!ua.fights->follow());
}
// The catcher runs in the game of the Sam it engages: the owner hands the fight to a visitor clearly nearer its catcher
// (margin, hold, cooldown, not caught, fresh distances), the server makes him the owner and keeps the old owner as a
// visitor whose own catchers follow the new owner's; the old owner's fight is never sent back, and is its own again
// when that visit ends without a clear.
static void engaged(){
    {fights::Near n;n.ready=true;n.distance=12.34;auto b=fights::encodeNear(n);CHECK(b.size()==4);
     auto d=fights::decodeNear(b);CHECK(d&&d->ready&&std::fabs(d->distance-12.3)<0.051);
     CHECK(!fights::decodeReport(b)&&!fights::decodeState(b)&&!fights::decodePlaces(b));   // older builds drop it
     {auto t=b;t.push_back(0);CHECK(!fights::decodeNear(t));}
     {auto t=b;t[1]=2;CHECK(!fights::decodeNear(t));}
     n.distance=fights::NearUnknown;n.ready=false;d=fights::decodeNear(fights::encodeNear(n));CHECK(d&&!d->ready&&d->distance<0);
     n.distance=1e9;d=fights::decodeNear(fights::encodeNear(n));CHECK(d&&d->distance>6000);}
    CHECK(fights::yieldMargin(2)==fights::YieldMarginMinM&&fights::yieldMargin(200)==fights::YieldMarginMaxM&&std::fabs(fights::yieldMargin(20)-5)<1e-9);
    auto catcherAt=[](Player& p,std::array<double,3> at){p.places={fights::Place{}};p.places[0].pos=at;};
    // The owner at the fight's place, a far visitor (a) and one near the place (c): the server's own choice would be c.
    Sim s;auto& o=s.add(1,{0,0,0},true,false,true,true);auto& a=s.add(2,{36,0,0},false,true,true,true);auto& c=s.add(3,{-6,0,0},false,true,true,true);
    catcherAt(o,{20,0,0});catcherAt(a,{36,0,0});catcherAt(c,{-6,0,0});
    s.run(1500);o.game.start();s.run(2000);
    CHECK(a.fights->follow()&&c.fights->follow()&&o.fights->role()==fights::Role::Owner);
    // a is 16 m from the catcher, the owner 20: nearer, but not by the margin (5 m at 20 m). Past the cooldown: kept.
    s.run(7000);CHECK(o.fights->role()==fights::Role::Owner&&o.fights->counters().yieldsAsked==0);
    CHECK(o.fights->counters().nearsTaken>0&&a.fights->counters().nears>0);
    // a 8 m from it: handed over after the hold, not before.
    a.at={28,0,0};s.run(1000);CHECK(o.fights->role()==fights::Role::Owner&&o.fights->counters().yieldsAsked==0);
    c.followGaps=0;s.run(2500);
    CHECK(c.followGaps==0);   // c's catchers follow through the hand-over (never let go for a moment)
    CHECK(a.fights->role()==fights::Role::Owner&&s.relay.fightOf(2)!=0&&s.relay.fightOf(1)==0);
    CHECK(o.fights->role()==fights::Role::Visitor&&o.fights->joined()&&s.relay.visiting(1)==2&&s.relay.visiting(3)==2);
    CHECK(o.fights->counters().yieldsGiven==1&&a.fights->counters().yieldsTaken==1);
    // The new owner's catchers run (nothing followed there); the old owner's follow the new owner's; nothing sent back.
    s.run(1000);
    CHECK(!a.fights->follow());
    auto* f=o.fights->follow();CHECK(f&&f->places.size()==1);
    if(f&&f->places.size()==1)CHECK(std::fabs(f->places[0].pos[0]-36)<0.01);
    f=c.fights->follow();CHECK(f&&f->places.size()==1);
    CHECK(o.game.sentBack==0&&o.game.commands.empty()&&o.game.active()&&o.fights->shown());
    // The server stopped telling the old owner once he joined as a visitor.
    auto told=o.transfers;s.run(2000);CHECK(o.transfers==told);
    // Damage still one health bar: the old owner's hit on his own (now following) catcher counts on the new owner's.
    s.hit(o,20);s.run(1500);CHECK(near(life(a),80)&&near(life(c),80));
    // The new owner's fight ends lost (its catcher voided him out): one catcher, so it ends in every game, the old owner's too.
    a.game.end(false);s.run(3000);
    CHECK(c.game.sentBack==1&&o.game.sentBack==1&&!o.game.active()&&!c.game.active());
    CHECK(o.fights->role()==fights::Role::None&&s.relay.fightOf(1)==0&&!o.fights->follow()&&o.game.unfollowed.size()==1);

    // Never while the owner's porter is caught; never to a visitor who is caught.
    {Sim t;auto& p=t.add(1,{0,0,0},true,false,true,true);auto& q=t.add(2,{28,0,0},false,true,true,true);
     catcherAt(p,{20,0,0});catcherAt(q,{28,0,0});t.run(1500);p.game.start();t.run(2000);
     p.game.caught=true;t.run(8000);CHECK(p.fights->role()==fights::Role::Owner&&p.fights->counters().yieldsAsked==0);
     p.game.caught=false;q.game.caught=true;t.run(4000);CHECK(p.fights->role()==fights::Role::Owner&&p.fights->counters().yieldsAsked==0);
     q.game.caught=false;t.run(4000);CHECK(q.fights->role()==fights::Role::Owner);}
    // Never while the owner's catcher attacks (a wind-up, a pounce: enemyattack.h); the hold starts again after it.
    {Sim t;auto& p=t.add(1,{0,0,0},true,false,true,true);auto& q=t.add(2,{28,0,0},false,true,true,true);
     catcherAt(p,{20,0,0});catcherAt(q,{28,0,0});t.run(1500);p.game.start();t.run(2000);
     p.game.attacking=true;t.run(8000);CHECK(p.fights->role()==fights::Role::Owner&&p.fights->counters().yieldsAsked==0);
     p.game.attacking=false;t.run(fights::YieldHoldMs-300);CHECK(p.fights->role()==fights::Role::Owner&&p.fights->counters().yieldsAsked==0);
     t.run(4000);CHECK(q.fights->role()==fights::Role::Owner);}
    // A distance not heard again for NearFreshMs is no reason: the visitor near at the start, then silent.
    {Sim t;auto& p=t.add(1,{0,0,0},true,false,true,true);auto& q=t.add(2,{28,0,0},false,true,true,true);
     catcherAt(p,{20,0,0});catcherAt(q,{28,0,0});t.run(1500);p.game.start();t.run(2500);
     CHECK(p.fights->counters().nearsTaken>0);q.postsLost=true;t.run(8000);
     CHECK(p.fights->role()==fights::Role::Owner&&p.fights->counters().yieldsAsked==0);}
    // A server that drops the yield: asked, lapsed, three times in a row, then no more.
    {Sim t;auto& p=t.add(1,{0,0,0},true,false,true,true);auto& q=t.add(2,{28,0,0},false,true,true,true);
     catcherAt(p,{20,0,0});catcherAt(q,{28,0,0});p.yieldsLost=true;t.run(1500);p.game.start();t.run(40000);
     CHECK(p.fights->role()==fights::Role::Owner&&p.fights->counters().yieldsLapsed==3);
     auto asked=p.fights->counters().yieldsAsked;t.run(20000);CHECK(p.fights->counters().yieldsAsked==asked);}
    // The old owner is in the new owner's fight from the hand-over on, not from his JOIN: with every JOIN of his lost, his
    // catchers still follow the new owner's.
    {Sim t;auto& p=t.add(1,{0,0,0},true,false,true,true);auto& q=t.add(2,{28,0,0},false,true,true,true);
     catcherAt(p,{20,0,0});catcherAt(q,{28,0,0});p.joinsLost=true;t.run(1500);p.game.start();t.run(9000);
     CHECK(q.fights->role()==fights::Role::Owner&&t.relay.visiting(1)==2&&p.fights->follow());}
    // A catcher already hurt is handed over with its life: nothing counted before is counted again as the old owner's (live
    // 2026-12-19: his 25 % was taken off twice); a hit of his that the handed state did not hold yet is, once.
    for(bool late:{false,true}){
     Sim t;auto& p=t.add(1,{0,0,0},true,false,true,true);auto& q=t.add(2,{28,0,0},false,true,true,true);
     catcherAt(p,{20,0,0});catcherAt(q,{28,0,0});t.run(1500);p.game.start();t.run(2000);
     t.hit(p,30);t.hit(q,10);t.run(1500);CHECK(near(life(p),60)&&near(life(q),60)&&p.fights->role()==fights::Role::Owner);
     for(int i=0;i<1000&&!p.fights->counters().yieldsAsked;++i)t.step();
     CHECK(p.fights->counters().yieldsAsked==1);if(late)t.hit(p,15);
     const float want=late?45.f:60.f;
     t.run(6000);CHECK(q.fights->role()==fights::Role::Owner&&p.fights->role()==fights::Role::Visitor);
     CHECK(near(life(q),want)&&near(life(p),want));
     t.hit(p,20);t.run(1500);CHECK(near(life(q),want-20)&&near(life(p),want-20));}
    // Hand-off off, or copies off: never.
    {Sim t;auto& p=t.add(1,{0,0,0},true,false,true,false);auto& q=t.add(2,{28,0,0},false,true,true,false);
     catcherAt(p,{20,0,0});catcherAt(q,{28,0,0});t.run(1500);p.game.start();t.run(10000);
     CHECK(p.fights->role()==fights::Role::Owner&&p.fights->counters().yieldsAsked==0&&q.fights->counters().nears==0);}
}
int main(){
    engaged();
    places();
    lateClear();bringAgain();phantomCopy();finishingHit();catchFeedConsumer();
    unreadCatcher();areas();lostVisit();manyHandoffs();successorIdReuse();pendingHitBeforeState();formats();ten();ownerLeaves();ownFirst();floor();rejoin();boss();bossLate();
    if(failures)return 1;
    std::puts("fights ok");return 0;
}
