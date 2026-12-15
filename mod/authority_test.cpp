// Dynamic authority (authority.h): three games of a convoy without a game. Each game has its own Table and hears the
// others' poses one tick late, as the relay passes them. Checked: the member goes to the Sam it engages, every game
// agrees, a Sam that is only a little nearer (hysteresis) or nearer for a moment (hold) takes nothing, two claims at
// once settle on the lowest id, a silent authority is replaced by the nearest live game, a member with no Sam near
// stays, a lab pin hands it over, the epoch survives the key, a puppet walks in steps instead of jumping, and the porter's view
// says which places he could see. Then the
// threat model: a Sam that hit a member takes it within a second and gives it back as the threat decays, a Sam that
// cannot fight is passed over, a trap's members share out between two Sams without flapping, a member nobody holds is
// claimed at once, a handed-over member is kept a moment, and 200 seeded runs with delayed, lossy views, poses and hits
// end with one authority per member.
#include "authority.h"
#include "../core/core.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>
#include "../common/test_support.h"
using namespace mod::authority;
namespace {
constexpr uint64_t Key=0x8000000123401ull;
struct Pose {uint64_t from=0,key=0;bool attacking=false;};
struct World {
    Table t[3];uint64_t ids[3]={1,2,3};bool silent[3]={false,false,false};
    std::vector<Sam> sams;Vec3 member{0,0,0};uint64_t now=10000;std::vector<Pose> wire;bool attacking=false;   // attacking: the authority's copy attacks (its poses say so)
    World(uint64_t owner=1){for(auto& x:t)x.track(Key,owner,now);}
    // One 200 ms tick: deliver last tick's poses, every game decides, the authorities say the member.
    void tick(){now+=200;
        auto in=wire;wire.clear();
        for(int g=0;g<3;++g)for(const auto& p:in)if(p.from!=ids[g])t[g].heard(bare(p.key),p.from,epochOf(p.key),now,p.attacking);
        for(int g=0;g<3;++g){t[g].decide(Key,member,sams,ids[g],now);
            if(t[g].mine(Key,ids[g])&&!silent[g])wire.push_back({ids[g],withEpoch(Key,t[g].find(Key)->epoch),attacking});}}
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
// Threat, able, first claims, spread: the same three games with a table each, any number of members, views and messages
// that may arrive late or not at all. The truth (sams, place) is edited by the test; each game sees it viewLag ticks old.
struct Msg {int due=0,to=0;bool pose=true;uint64_t from=0,key=0,player=0;uint8_t epoch=0;double pts=0;};
struct Sim {
    int tickMs,delay,lag,poseEvery,n=0;double loss;std::mt19937_64 rng;
    Table t[3];uint64_t ids[3]={1,2,3};std::vector<uint64_t> keys;std::vector<Vec3> place;
    std::vector<std::vector<Sam>> hist;std::vector<Msg> q;std::vector<Sam> sams;uint64_t now=10000;std::vector<char> agreed;int lastClaim=0;
    Sim(int members,uint64_t group,uint64_t owner,uint64_t seed=1,int tickMs_=200,int delay_=1,int lag_=0,double loss_=0,int poseEvery_=1)
        :tickMs(tickMs_),delay(delay_),lag(lag_),poseEvery(poseEvery_),loss(loss_),rng(seed){
        for(int m=0;m<members;++m){keys.push_back(Key+uint64_t(m)*16);place.push_back({0,0,0});for(auto& x:t)x.track(keys.back(),owner,now,group);}}
    bool drop(){return loss>0&&std::uniform_real_distribution<double>(0,1)(rng)<loss;}
    void send(Msg m){if(m.to>=0&&!drop()){m.due=n+delay;q.push_back(m);}}
    // `player` hit member m: his own game knows at once, the others hear it (the broadcast).
    void hit(size_t m,uint64_t player,double pts){
        for(int g=0;g<3;++g){if(ids[g]==player){t[g].threat(keys[m],player,pts,now);continue;}
            Msg x;x.to=g;x.pose=false;x.key=keys[m];x.player=player;x.pts=pts;send(x);}}
    void tick(){++n;now+=uint64_t(tickMs);hist.push_back(sams);
        std::vector<Msg> keep;
        for(const auto& m:q){if(m.due>n){keep.push_back(m);continue;}
            if(m.pose)t[m.to].heard(bare(m.key),m.from,epochOf(m.key),now);else t[m.to].threat(m.key,m.player,m.pts,now);}
        q=keep;
        for(int g=0;g<3;++g){
            const int back=lag?(std::uniform_int_distribution<int>(0,9)(rng)==0?2*lag:lag):0;   // one view in ten is older still
            auto view=hist[size_t(std::max(0,n-1-back))];
            for(auto& s:view)if(s.player==ids[g]&&size_t(&s-view.data())<sams.size())s=sams[size_t(&s-view.data())];   // its own Sam is current
            for(size_t m=0;m<keys.size();++m){const size_t c=t[g].find(keys[m])->claims;
                t[g].decide(keys[m],place[m],view,ids[g],now);if(t[g].find(keys[m])->claims!=c){lastClaim=n;if(getenv("DBG"))std::fprintf(stderr,"tick %d game %d member %zu claims -> epoch %d\n",n,g,m,t[g].find(keys[m])->epoch);}}}
        if(n%poseEvery==0)for(int g=0;g<3;++g)for(size_t m=0;m<keys.size();++m)if(t[g].mine(keys[m],ids[g]))
            for(int o=0;o<3;++o)if(o!=g){Msg x;x.to=o;x.from=ids[g];x.key=withEpoch(keys[m],t[g].find(keys[m])->epoch);send(x);}}
    void settle(){agreed.push_back(allOne());}
    void run(int k){for(int i=0;i<k;++i)tick();}
    bool one(size_t m) const {int owners=0;for(int g=0;g<3;++g){owners+=t[g].mine(keys[m],ids[g]);
        if(t[g].of(keys[m])!=t[0].of(keys[m])||t[g].find(keys[m])->epoch!=t[0].find(keys[m])->epoch)return false;}return owners==1;}
    bool allOne() const {for(size_t m=0;m<keys.size();++m)if(!one(m))return false;return true;}
    int held(uint64_t p) const {int c=0;for(uint64_t k:keys)c+=t[0].of(k)==p;return c;}
    uint32_t handovers() const {uint32_t c=0;for(uint64_t k:keys)c+=t[0].find(k)->handovers;return c;}
};
void unable(){
    // Ann's Sam is down: after the hold Bob's game (the nearest able Sam) takes it; no hysteresis is needed.
    World w;w.sams={{1,{5,0,0}},{2,{9,0,0}},{3,{-70,0,0}}};
    w.run(10);CHECK(w.agree(1));w.sams[0].able=false;
    w.run(4);CHECK(w.agree(1));   // 0.8 s: held
    w.run(10);CHECK(w.agree(2));CHECK(w.owners()==1);
    // A Sam that cannot fight is never a candidate, however near.
    World v;v.sams={{1,{40,0,0}},{2,{3,0,0},false},{3,{-70,0,0}}};v.run(50);CHECK(v.agree(1));CHECK(v.t[0].find(Key)->handovers==0);
    // Nobody able in range: nothing changes (the unable authority keeps it).
    World u;u.sams={{1,{5,0,0},false},{2,{100,0,0}},{3,{-200,0,0}}};u.run(50);CHECK(u.agree(1));CHECK(u.t[0].find(Key)->handovers==0);
    // Not an unable Sam of the authority's alone: it is also passed over when it is back and recovers (able again).
    w.sams[0].able=true;w.sams[1].at={60,0,0};w.sams[0].at={2,0,0};w.run(40);CHECK(w.agree(1));
}
void firstClaim(){
    // Nobody holds it: the nearest able Sam in range claims on the first tick, no hold; every game agrees a tick later.
    World w(0);w.sams={{1,{30,0,0}},{2,{20,0,0}},{3,{25,0,0}}};
    w.run(2);CHECK(w.agree(2));CHECK(w.owners()==1);CHECK(w.t[0].find(Key)->epoch==1);
    // The nearest is unable: the next one. Nobody in range: it stays unheld.
    World u(0);u.sams={{1,{30,0,0}},{2,{2,0,0},false},{3,{25,0,0}}};u.run(3);CHECK(u.agree(3));
    World f(0);f.sams={{1,{300,0,0}},{2,{EngageM+5,0,0}},{3,{-200,0,0}}};f.run(10);CHECK(f.agree(0)&&f.owners()==0);
    // Two games each think their own Sam is the nearest: two claims of epoch 1, the lowest id keeps it.
    World s(0);s.sams={{1,{70,0,0}},{2,{20,0,0}},{3,{21,0,0}}};
    for(int i=0;i<10;++i){s.now+=200;auto in=s.wire;s.wire.clear();
        for(int g=0;g<3;++g)for(const auto& p:in)if(p.from!=s.ids[g])s.t[g].heard(bare(p.key),p.from,epochOf(p.key),s.now);
        for(int g=0;g<3;++g){auto mine=s.sams;if(g>0)mine[size_t(g)].at[0]=10;s.t[g].decide(Key,s.member,mine,s.ids[g],s.now);
            if(s.t[g].mine(Key,s.ids[g]))s.wire.push_back({s.ids[g],withEpoch(Key,s.t[g].find(Key)->epoch)});}}
    CHECK(s.agree(2));CHECK(s.owners()==1);
}
void threatSteals(){
    // Ann holds it with her Sam at 10 m, Bob's is at 30 m: a heavy hit by Bob takes it inside a second (ThreatHoldMs),
    // it stays with him a while and goes back to Ann as the threat decays (6 s half-life).
    World w;w.sams={{1,{10,0,0}},{2,{30,0,0}},{3,{-70,0,0}}};w.run(20);CHECK(w.agree(1));
    for(auto& x:w.t)x.threat(Key,2,4,w.now);
    w.run(5);CHECK(w.agree(2));CHECK(w.owners()==1);
    w.run(10);CHECK(w.agree(2));   // 2 s later: 4 points are still 3 and a bit
    w.run(100);CHECK(w.agree(1));CHECK(w.owners()==1);   // 20 s: back to the nearer Sam
    // A light hit (1 point = 10 m) from a Sam only 20 m farther is not enough against the margin.
    World l;l.sams={{1,{10,0,0}},{2,{30,0,0}},{3,{-70,0,0}}};l.run(10);for(auto& x:l.t)x.threat(Key,2,1,l.now);l.run(20);CHECK(l.agree(1));
    // A hit right after a hand-over still counts (the keep is only against 'nearer').
    World k;k.sams={{1,{30,0,0}},{2,{3,0,0}},{3,{10,0,0}}};k.run(10);CHECK(k.agree(2));   // handed over about 1.8 s ago: 0.7 s of the keep are left
    k.sams[0].at={300,0,0};for(auto& x:k.t)x.threat(Key,3,4,k.now);k.run(5);CHECK(k.agree(3));   // and 1 s on it is Cid's
    // A hitter beyond EngageM but within ThreatReachM is a candidate; nobody without a hit is.
    World r;r.sams={{1,{79,0,0}},{2,{100,0,0}},{3,{-300,0,0}}};r.run(10);CHECK(r.agree(1));
    for(auto& x:r.t)x.threat(Key,2,4,r.now);
    r.run(6);CHECK(r.agree(2));
    World q;q.sams={{1,{79,0,0}},{2,{100,0,0}},{3,{-300,0,0}}};q.run(30);CHECK(q.agree(1));
    // Beyond ThreatReachM nothing counts; and more points than the cap do not buy more distance.
    World z;z.sams={{1,{79,0,0}},{2,{160,0,0}},{3,{-300,0,0}}};z.run(5);for(auto& x:z.t)x.threat(Key,2,40,z.now);z.run(20);CHECK(z.agree(1));
    World c;c.sams={{1,{40,0,0}},{2,{100,0,0}},{3,{-300,0,0}}};c.run(5);for(auto& x:c.t)x.threat(Key,2,40,c.now);c.run(20);CHECK(c.agree(1));
    // Threat is per player and per member: Cid's hit on another member moves nothing here.
    CHECK(c.t[0].threatOf(Key,2,c.now)>0&&c.t[0].threatOf(Key,3,c.now)==0&&c.t[0].threatOf(Key+1,2,c.now)==0);
    // The score halves every ThreatHalfMs.
    Table h;h.track(Key,1,0);h.threat(Key,2,2,1000);CHECK(std::fabs(h.threatOf(Key,2,1000+ThreatHalfMs)-1)<1e-9);
}
// An attack begun ends in its game: while the authority says its copy attacks, a nearer Sam and a hit take nothing; once it
// says the attack is over, the hold starts again. A silent authority's last word lapses (AttackHeardMs), a Sam that cannot
// fight is still replaced.
void attackHolds(){
    World w;w.sams={{1,{5,0,0}},{2,{60,0,0}},{3,{-70,0,0}}};w.run(20);CHECK(w.agree(1));
    w.attacking=true;w.run(2);
    w.sams[0].at={30,0,0};w.sams[1].at={3,0,0};w.run(30);CHECK(w.agree(1));CHECK(w.t[1].attacking(Key,w.now));
    for(auto& x:w.t)x.threat(Key,3,4,w.now);w.run(5);CHECK(w.agree(1));   // nor a hit
    w.attacking=false;w.run(2);CHECK(!w.t[1].attacking(Key,w.now));
    w.run(5);CHECK(w.agree(1));   // over: the hold starts anew (1 s < HoldMs)
    w.run(15);CHECK(w.agree(2));CHECK(w.owners()==1);   // then the nearer Sam takes it
    // The word lapses when the authority goes quiet about it (a lost pose): AttackHeardMs after the last.
    Table t;t.track(Key,1,1000);t.heard(Key,1,0,2000,true);CHECK(t.attacking(Key,2000+AttackHeardMs-1)&&!t.attacking(Key,2000+AttackHeardMs));
    t.heard(Key,1,0,2100,false);CHECK(!t.attacking(Key,2100));
    // A Sam that cannot fight is replaced even mid-attack.
    World u;u.sams={{1,{5,0,0}},{2,{20,0,0}},{3,{-70,0,0}}};u.run(20);u.attacking=true;u.run(2);
    u.sams[0].able=false;u.run(15);CHECK(u.agree(2));
}
void keepAgainstFlapping(){
    // Two Sams swap places every 1.8 s, each time nearer by 10 m than the other: without the keep the member would
    // change hands at every swap (about 33 times in 60 s); with it a third of that (11: each hand-over then blocks the next
    // 2.5 s, which skips every other swap).
    World w;w.sams={{1,{10,0,0}},{2,{0,0,0}},{3,{-300,0,0}}};
    for(int i=0;i<300;++i){if(i%9==0)std::swap(w.sams[0].at,w.sams[1].at);w.tick();}
    CHECK(w.t[0].find(Key)->handovers<=15);CHECK(w.agree(w.t[0].of(Key)));
}
void spreadOut(){
    // Four members of one trap, both Sams about 5 m from them, nobody holds them: they share out two and two.
    Sim s(4,7,0);s.sams={{1,{5,0,0}},{2,{6,0,0}},{3,{300,0,0}}};
    s.run(30);CHECK(s.allOne());CHECK(s.held(1)==2&&s.held(2)==2);
    // Held by one Sam, a bunch 6 m nearer than the other: the crowd (capped at SpreadCapM) does not move them.
    Sim c(6,7,1);c.sams={{1,{10,0,0}},{2,{16,0,0}},{3,{-300,0,0}}};c.run(100);CHECK(c.handovers()==0);
    // Without a group nothing spreads: all four go to the nearest.
    Sim n(4,0,0);n.sams={{1,{5,0,0}},{2,{6,0,0}},{3,{300,0,0}}};n.run(30);CHECK(n.held(1)==4);
}
// Both Sams walk round at random near four members that share out between them: hand-overs stay few over 60 s.
void spreadSteady(){
    uint32_t worst=0;
    for(uint64_t seed=1;seed<=20;++seed){
        Sim s(4,7,0,seed);s.sams={{1,{5,0,0}},{2,{6,0,0}},{3,{300,0,0}}};
        std::mt19937_64 r(seed*977);std::uniform_real_distribution<double> u(-1,1);
        for(int i=0;i<300;++i){for(int k=0;k<2;++k)for(int a=0;a<2;++a){double& x=s.sams[size_t(k)].at[size_t(a)];x=std::clamp(x+u(r)*4,-30.0,30.0);}s.tick();}
        CHECK(s.allOne());worst=std::max(worst,s.handovers());}
    CHECK(worst<=24);   // 4 members in 60 s (1 s of walk could swap a member now and then, never at every tick)
}
// The random runs: three games, Sam views 120 ms (two ticks of 60 ms) late and one in ten older, poses and hits lose
// 20 %, Sams walk, fall down and recover, members move, hits land; then everything freezes. Every member ends with one
// authority in every game, and within 2 s of the last claim.
void converge(){
    for(uint64_t seed=1;seed<=200;++seed){
        const int M=1+int(seed%5);Sim s(M,seed%3?7:0,seed%2?0:1,seed*31,60,2,2,0.2,3);   // poses every 180 ms
        std::mt19937_64 r(seed*7919);std::uniform_real_distribution<double> u(-1,1),p(0,1);
        s.sams={{1,{20,0,0}},{2,{-20,5,0}},{3,{50,50,0}}};
        const int active=500,total=active+700;   // 30 s of change, then 42 s of nothing (the threat decays)
        for(int i=0;i<total;++i){
            if(i<active){
                for(auto& m:s.sams){for(int a=0;a<2;++a)m.at[size_t(a)]=std::clamp(m.at[size_t(a)]+u(r)*3,-120.0,120.0);
                    if(p(r)<0.004)m.able=!m.able;}
                for(auto& m:s.place)for(int a=0;a<2;++a)m[size_t(a)]+=u(r)*0.3;
                if(p(r)<0.04)s.hit(size_t(r()%uint64_t(M)),1+r()%3,1+2*p(r));}
            s.tick();s.settle();}
        const bool ok=s.allOne();CHECK(ok);
        // 2 s (34 ticks) after the last claim every game agrees (a claim in the last 2 s, a threat decaying across the
        // margin, has no such tick to look at; the end state is checked all the same).
        if(s.lastClaim+34<=total)CHECK(s.agreed[size_t(s.lastClaim+33)]);
        if(!ok||failures)std::fprintf(stderr,"  (seed %llu, %d members, last claim tick %d of %d)\n",(unsigned long long)seed,M,s.lastClaim,total);
        if(failures)break;}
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
void camera(){
    // The camera stands 4 m behind the porter and looks north (+y), rows: right, -up, forward. North of it is in view, south
    // (behind) and far to the east are not, the camera's own spot is; not a rotation, or a porter 135 m off: no view.
    auto v=view({192,211,2},{1,0,0, 0,0,-1, 0,1,0},{192,215,0});
    CHECK(v&&std::fabs(v->forward[1]-1)<1e-6&&seen(*v,{200,240,0})&&seen(*v,{230,240,0})&&!seen(*v,{180,150,0})&&!seen(*v,{260,211,0})&&seen(*v,{192,209,2}));
    CHECK(!view({192,211,2},{1,0,0, 0,0,1, 0,1,0.5f},{192,215,0})&&!view({192,80,2},{1,0,0, 0,0,-1, 0,1,0},{192,215,0}));
}
void ableFlags(){
    CHECK(ableOfFlags(0)&&ableOfFlags(ds::Sprint|ds::Crouch|ds::Cargo|ds::Vehicle|ds::Call|ds::Rest|ds::Passenger));
    CHECK(!ableOfFlags(ds::Down)&&!ableOfFlags(ds::Caught)&&!ableOfFlags(ds::PrivateRoom)&&!ableOfFlags(ds::Sprint|ds::Down));
}
void parsing(){
    CHECK(parse("authority run","run")&&!parse("authority run","run")->give&&!parse("authority run","run")->tag);
    auto a=parse("authority tag 3 run","run");CHECK(a&&a->tag==3u&&!a->give);
    auto b=parse("authority give tag 3 member 1 77 run","run");CHECK(b&&b->give&&b->tag==3u&&b->member==1u&&b->player==77);
    auto c=parse("authority give tag 3 me run","run");CHECK(c&&c->me);
    auto d=parse("authority give tag 3 auto run","run");CHECK(d&&d->give&&!d->me&&d->player==0);
    CHECK(!parse("authority give 77 run","run"));CHECK(!parse("authority tag 3 run","other"));CHECK(!parse("authority tag x run","run"));
    auto y=parse("authority able yes run","run");CHECK(y&&y->able&&y->ableSet==1&&!y->give);
    auto n=parse("authority able no run","run");CHECK(n&&n->able&&n->ableSet==0);
    auto u=parse("authority able auto run","run");CHECK(u&&u->able&&u->ableSet==-1);
    auto mu=parse("authority mute 12 run","run");CHECK(mu&&mu->muteS==12&&!mu->able&&!mu->give);
    CHECK(parse("authority mute 0 run","run")->muteS==0&&parse("authority mute 600 run","run")&&!parse("authority mute 601 run","run"));
    CHECK(!parse("authority mute run","run")&&!parse("authority mute x run","run")&&!parse("authority mute 5 run","other")&&!parse("authority mute -1 run","run"));
    CHECK(parse("authority run","run")->muteS==-1);
    CHECK(!parse("authority able maybe run","run"));CHECK(!parse("authority able yes run","other"));CHECK(!parse("authority able run","run"));
    CHECK(!parse("authority run","run")->able);
}
}
// The authority a member just left: its last word on a member that fell as it changed hands still counts, for a moment.
static void left(){
    Table t;t.track(7,1,1000);t.heard(7,2,1,5000);
    CHECK(t.justLeft(7,1,5000,2500)&&t.justLeft(7,1,7499,2500)&&!t.justLeft(7,1,7500,2500));
    CHECK(!t.justLeft(7,2,5100,2500)&&!t.justLeft(7,3,5100,2500)&&!t.justLeft(8,1,5100,2500)&&!t.justLeft(7,0,5100,2500));
    Table u;u.track(7,1,1000);u.pin(7,3);CHECK(u.decide(7,Vec3{0,0,0},{},3,2000)==Why::Pinned&&u.justLeft(7,1,2500,2500));
}
// A world MULE's first claim reaches WorldFirstM (120 m); a trap member's stays EngageM (80 m).
void worldFirst(){
    const std::vector<Sam> sams{{1,{100,0,0}},{2,{300,0,0}}};
    Table w,t;w.track(7,0,1000,0,WorldFirstM);t.track(7,0,1000);
    CHECK(w.decide(7,Vec3{0,0,0},sams,1,1000)==Why::First&&w.of(7)==1);
    CHECK(t.decide(7,Vec3{0,0,0},sams,1,1000)==Why::None&&t.of(7)==0);
    Table far;far.track(7,0,1000,0,WorldFirstM);
    CHECK(far.decide(7,Vec3{0,0,0},{{1,{WorldFirstM+5,0,0}}},1,1000)==Why::None&&far.of(7)==0);   // beyond: it stays native
}
// A move of more than PuppetSlideM slides when the porter could see it, is put there at once when he could not.
void slide(){
    const Vec3 a{0,0,0},b{60,0,0};
    CHECK(!puppetStep(a,b,50,0,1).snapped&&puppetStep(a,b,50,0,1).to[0]<=PuppetMps*0.05+1e-9);   // seen: slides, even 60 m
    CHECK(puppetStep(a,{20,0,0},50,0,0).snapped&&puppetStep(a,{20,0,0},50,0,0).to[0]==20);            // unseen, 20 m: at once
    CHECK(!puppetStep(a,{10,0,0},50,0,0).snapped);                                                    // under 15 m: a step, seen or not
    CHECK(puppetStep(a,b,50,0).snapped&&!puppetStep(a,{20,0,0},50,0).snapped);                       // unknown: the old rule (beyond 40 m)
}
// A trap started again makes the same member keys. Game 1 kept the last run's authority (player 2, epoch 3), game 2
// forgot it: tracked for the new spawn, both start over with the trap's owner at epoch 0 and agree at once, instead of each
// taking the other for the authority (both asleep until the stale rule). The same spawn tracked again keeps its entry.
void respawn(){
    Table a,b;uint64_t now=1000;a.track(Key,1,now,0,0,37);a.heard(Key,2,3,now+100);CHECK(a.of(Key)==2&&a.find(Key)->epoch==3);
    now=20000;b.track(Key,1,now,0,0,38);
    CHECK(a.track(Key,1,now,0,0,38));CHECK(a.of(Key)==1&&a.find(Key)->epoch==0&&a.find(Key)->handovers==0);CHECK(a.of(Key)==b.of(Key));
    a.heard(Key,2,1,now+100);CHECK(!a.track(Key,1,now+200,0,0,38));CHECK(a.of(Key)==2);   // the same spawn: kept
    Table w;w.track(Key,0,now);w.heard(Key,2,1,now+100);CHECK(!w.track(Key,0,now+200));CHECK(w.of(Key)==2);   // no spawn (the world's): kept
}
void sources(){
    const std::set<uint64_t> roster{2,3};
    CHECK(knownSource(2,1,roster)&&knownSource(3,1,roster)&&knownSource(1,1,roster));   // the roster, and this game's own echo
    CHECK(!knownSource(9,1,roster)&&!knownSource(0,1,roster)&&!knownSource(4,1,{}));        // a stranger, nobody
}
// A game that stopped following a member and tracks it again starts from the epoch it had (its next claim beats the one the
// others still hold), and an authority silent for StaleMs loses to any claim, whatever its epoch (live 2026-12-06: gazers whose
// claims restarted at epoch 1 were refused by every other game and their puppets stood still).
void forgotten(){
    uint64_t now=50000;Table a,b;a.track(Key,1,now);b.track(Key,1,now);
    a.heard(Key,2,4,now);b.heard(Key,2,4,now);CHECK(a.of(Key)==2&&b.of(Key)==2);
    a.keep({});CHECK(!a.find(Key));
    a.track(Key,0,now+100);CHECK(a.find(Key)&&a.find(Key)->epoch==4);
    a.heard(Key,3,3,now+110);CHECK(!a.of(Key));                            // an older claim stays refused
    a.heard(Key,2,4,now+120);CHECK(a.of(Key)==2);                          // the current owner is still sending epoch 4
    b.heard(Key,1,uint8_t(a.find(Key)->epoch+1),now+200);CHECK(b.of(Key)==1);   // a's next claim is later than 4
    Table c;c.track(Key,1,now);c.heard(Key,2,4,now);
    c.heard(Key,3,1,now+1000);CHECK(c.of(Key)==2);                           // 2 still speaks: an earlier epoch is refused
    c.heard(Key,3,1,now+StaleMs+1);CHECK(c.of(Key)==3&&c.find(Key)->epoch==1); // 2 went silent: taken
    Table n;n.track(Key,2,now,0,0,38);n.heard(Key,2,4,now);n.keep({});
    n.track(Key,0,now+100,0,0,39);n.heard(Key,2,4,now+110);CHECK(!n.of(Key)); // a previous trap run cannot claim its replacement
    Table d;for(uint64_t k=1;k<=Table::RetiredMax+10;++k)d.track(k,1,now);d.keep({});d.track(1,1,now);d.track(Table::RetiredMax+10,1,now);
    CHECK(d.find(1)->epoch==0);                                               // the oldest floors are dropped
}
int main(){sources();respawn();forgotten();
    worldFirst();slide();unseen();handover();hysteresis();tie();stale();farAway();pinned();unable();firstClaim();threatSteals();attackHolds();keepAgainstFlapping();spreadOut();spreadSteady();converge();wire();puppet();camera();ableFlags();left();parsing();
    if(failures){std::fprintf(stderr,"authority: %d failure(s)\n",failures);return 1;}
    std::puts("authority: dynamic authority over trap members holds (3 games)");
    return 0;
}
