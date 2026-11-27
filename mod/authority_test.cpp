// Dynamic authority (authority.h): three games of a convoy without a game. Each game has its own Table and hears the
// others' poses one tick late, as the relay passes them. Checked: the member goes to the Sam it engages, every game
// agrees, a Sam that is only a little nearer (hysteresis) or nearer for a moment (hold) takes nothing, two claims at
// once settle on the lowest id, a silent authority is replaced by the nearest live game, a member with no Sam near
// stays, a lab pin hands it over, the epoch survives the key, and a puppet walks in steps instead of jumping.
#include "authority.h"
#include <cmath>
#include <cstdio>
#include <vector>
using namespace mod::authority;
namespace {
int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"authority oracle line %d: %s\n",__LINE__,#x);++failures;}}while(0)
constexpr uint64_t Key=0x8000000123401ull;
struct Pose {uint64_t from=0,key=0;};
struct World {
    Table t[3];uint64_t ids[3]={1,2,3};bool silent[3]={false,false,false};
    std::vector<Sam> sams;Vec3 member{0,0,0};uint64_t now=10000;std::vector<Pose> wire;
    World(uint64_t owner=1){for(auto& x:t)x.track(Key,owner,now);}
    // One 200 ms tick: deliver last tick's poses, every game decides, the authorities say the member.
    void tick(){now+=200;
        auto in=wire;wire.clear();
        for(int g=0;g<3;++g)for(const auto& p:in)if(p.from!=ids[g])t[g].heard(bare(p.key),p.from,epochOf(p.key),now);
        for(int g=0;g<3;++g){t[g].decide(Key,member,sams,ids[g],now);
            if(t[g].mine(Key,ids[g])&&!silent[g])wire.push_back({ids[g],withEpoch(Key,t[g].find(Key)->epoch)});}}
    void run(int n){for(int i=0;i<n;++i)tick();}
    bool agree(uint64_t who) const {for(const auto& x:t)if(x.of(Key)!=who)return false;return true;}
    int owners() const {int n=0;for(int g=0;g<3;++g)n+=t[g].mine(Key,ids[g]);return n;}
};
// A game that does not see the authority's Sam (not shown there) claims nothing while the authority speaks.
void unseen(){
    Table a,b;uint64_t now=10000;a.track(Key,1,now);b.track(Key,1,now);
    const Vec3 member{0,0,0};const std::vector<Sam> bSees={{2,{5,0,0}}};   // game 2 sees only its own Sam
    for(int i=0;i<30;++i){now+=200;b.heard(Key,1,0,now);b.decide(Key,member,bSees,2,now);}
    CHECK(b.of(Key)==1);CHECK(!b.mine(Key,2));
    now+=StaleMs+400;b.decide(Key,member,bSees,2,now);CHECK(b.mine(Key,2));   // silent: the stale rule still hands it over
}
void handover(){
    World w;w.sams={{1,{5,0,0}},{2,{60,0,0}},{3,{-70,0,0}}};
    w.run(20);CHECK(w.agree(1));CHECK(w.owners()==1);
    // Bob walks up to the member, Ann walks away: Bob's game takes it after the hold, every game agrees.
    w.sams[0].at={30,0,0};w.sams[1].at={3,0,0};
    w.run(5);CHECK(w.agree(1));   // held: not yet (1 s < HoldMs)
    w.run(10);CHECK(w.agree(2));CHECK(w.owners()==1);CHECK(w.t[1].find(Key)->claims==1);
    CHECK(w.t[0].find(Key)->epoch==1&&w.t[2].find(Key)->epoch==1);
    // It stays with Bob while nothing changes (no flip-flop).
    const auto before=w.t[0].find(Key)->handovers;w.run(50);CHECK(w.agree(2));CHECK(w.t[0].find(Key)->handovers==before);
}
void hysteresis(){
    // Ann holds it; Bob comes within a few metres of Ann's distance and wavers there: never more than HysteresisM nearer.
    World w;w.sams={{1,{10,0,0}},{2,{-12,0,0}},{3,{200,0,0}}};
    for(int i=0;i<60;++i){w.sams[1].at={-(10-HysteresisM/2+(i%2?1.0:-1.0)),0,0};w.tick();}
    CHECK(w.agree(1));CHECK(w.t[0].find(Key)->handovers==0);
    // A moment nearer is not enough either (hold): Bob is right at the member for 1 s, then far again.
    w.sams[1].at={0.5,0,0};w.run(4);w.sams[1].at={-60,0,0};w.run(20);CHECK(w.agree(1));CHECK(w.t[0].find(Key)->handovers==0);
}
void tie(){
    // Bob and Cid both think they are the nearest at once (their Sams at the same distance): the lowest id keeps it.
    World w;w.sams={{1,{70,0,0}},{2,{2,0,0}},{3,{-2,0,0}}};
    // Each game sees its own Sam a little nearer (their data differ), so both claim the same epoch.
    for(int i=0;i<20;++i){w.now+=200;auto in=w.wire;w.wire.clear();
        for(int g=0;g<3;++g)for(const auto& p:in)if(p.from!=w.ids[g])w.t[g].heard(bare(p.key),p.from,epochOf(p.key),w.now);
        for(int g=0;g<3;++g){auto mine=w.sams;mine[size_t(g)].at[0]*=0.5;w.t[g].decide(Key,w.member,mine,w.ids[g],w.now);
            if(w.t[g].mine(Key,w.ids[g]))w.wire.push_back({w.ids[g],withEpoch(Key,w.t[g].find(Key)->epoch)});}}
    CHECK(w.agree(2));CHECK(w.owners()==1);
}
void stale(){
    // Ann holds it and goes silent (her game crashed); Cid is the nearest other live Sam (nobody within EngageM, so
    // only the silence moves it): Cid's game takes it.
    World w;w.sams={{1,{1,0,0}},{2,{150,0,0}},{3,{100,0,0}}};
    w.run(10);CHECK(w.agree(1));
    w.silent[0]=true;w.sams.erase(w.sams.begin());   // and her porter is gone from the others' views
    w.run(int(StaleMs/200)+3);CHECK(w.t[1].of(Key)==3&&w.t[2].of(Key)==3);
}
void farAway(){
    // Nobody within EngageM: Ann's game keeps it however much nearer Bob is.
    World w;w.sams={{1,{400,0,0}},{2,{EngageM+20,0,0}},{3,{-500,0,0}}};
    w.run(40);CHECK(w.agree(1));CHECK(w.t[0].find(Key)->handovers==0);
}
void pinned(){
    // The lab hand-over (run in every game): Cid's game takes it though Ann's Sam is nearest; auto gives it back.
    World w;w.sams={{1,{1,0,0}},{2,{50,0,0}},{3,{60,0,0}}};
    w.run(5);for(auto& x:w.t){x.pin(Key,3);}w.run(3);CHECK(w.agree(3));
    w.run(20);CHECK(w.agree(3));
    for(auto& x:w.t){x.pin(Key,0);}w.run(15);CHECK(w.agree(1));
}
void wire(){
    const uint64_t k=Key;CHECK(bare(withEpoch(k,0xab))==k);CHECK(epochOf(withEpoch(k,0xab))==0xab);
    CHECK(later(1,0)&&later(0,255)&&!later(0,1)&&!later(5,5));
    // A pose of an older epoch from the old authority moves nothing.
    Table t;t.track(Key,1,0);t.heard(Key,2,1,10);CHECK(t.of(Key)==2);t.heard(Key,1,0,20);CHECK(t.of(Key)==2&&t.ignored==1);
}
void puppet(){
    // 6 m off at 50 ms a step: about 0.6 m a step, there in ten steps; 50 m off: put there at once; 0.2 m off: nothing.
    Vec3 at{0,0,0};const Vec3 goal{6,0,0};int steps=0;double most=0;
    while(std::hypot(goal[0]-at[0],goal[1]-at[1])>PuppetDeadM&&steps<100){auto s=puppetStep(at,goal,PuppetEveryMs,0);
        most=std::max(most,std::hypot(s.to[0]-at[0],s.to[1]-at[1]));at=s.to;++steps;}
    CHECK(steps>=9&&steps<=11);CHECK(most<=PuppetMps*PuppetEveryMs/1000.0+1e-9);
    CHECK(puppetStep({0,0,0},{50,0,0},50,0).snapped);
    CHECK(!puppetStep({0,0,0},{0.2,0,0},50,1.5).move);
    CHECK(std::fabs(puppetStep({0,0,0},{0,5,0},50,1.5).yaw)<1e-9);   // walking +y: yaw 0
}
void parsing(){
    CHECK(parse("authority run","run")&&!parse("authority run","run")->give&&!parse("authority run","run")->tag);
    auto a=parse("authority tag 3 run","run");CHECK(a&&a->tag==3u&&!a->give);
    auto b=parse("authority give tag 3 member 1 77 run","run");CHECK(b&&b->give&&b->tag==3u&&b->member==1u&&b->player==77);
    auto c=parse("authority give tag 3 me run","run");CHECK(c&&c->me);
    auto d=parse("authority give tag 3 auto run","run");CHECK(d&&d->give&&!d->me&&d->player==0);
    CHECK(!parse("authority give 77 run","run"));CHECK(!parse("authority tag 3 run","other"));CHECK(!parse("authority tag x run","run"));
}
}
int main(){
    unseen();handover();hysteresis();tie();stale();farAway();pinned();wire();puppet();parsing();
    if(failures){std::fprintf(stderr,"authority: %d failure(s)\n",failures);return 1;}
    std::puts("authority: dynamic authority over trap members holds (3 games)");
    return 0;
}
