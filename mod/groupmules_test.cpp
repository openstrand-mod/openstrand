// MULEs in the same place in group play (groupmules.h): who holds an enemy group (the nearest porter, the hand-off's
// hysteresis, a tie, two holders settled, a silent holder, a holder whose MULEs went), what the others follow (never a
// group or a MULE of their own, never a stale holder), the bytes it costs with ten players at one camp, and the whole
// loop with the fake world's MULEs: the others' copies walk to the holder's places, a MULE far off is teleported.
#include "groupmules.h"
#include "enemy_poses.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
using namespace mod::groupmules;
namespace ep=mod::enemyposes;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"groupmules oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static double apart(const std::array<double,3>& a,const std::array<double,3>& b){return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);}
// One game: its porter, its own MULEs (a Herd), its authority, and the loop the mod runs (mod.cpp tickGroupEnemyPositions).
struct Game {
    uint64_t id=0;std::array<double,3> porter{};Herd herd;Authority authority;ep::Sampler sampler;Follower corrector;
    std::map<uint64_t,uint64_t> steered;Plan plan;uint64_t sentAt=0,sends=0,bytes=0,moves=0;bool silent=false,sent=false,act=true;
};
struct World {
    std::vector<std::unique_ptr<Game>> games;uint64_t now=1000;
    Game& add(uint64_t id,std::array<double,3> porter){auto g=std::make_unique<Game>();g->id=id;g->porter=porter;games.push_back(std::move(g));return *games.back();}
    // Every game puts the same MULE where it is in its own world.
    void mule(uint64_t key,std::vector<std::array<double,3>> at){for(size_t i=0;i<games.size();++i)games[i]->herd.set(key,at[i]);}
    void look(){
        now+=LookMs;std::vector<std::pair<uint64_t,bc::SteerNews>> out;
        for(auto& g:games){
            g->herd.walk(now);
            auto mules=g->herd.mules();
            auto sample=g->sampler.select(mules,g->porter,std::nullopt,now);
            g->plan=g->authority.step(g->id,sample,g->porter,now);
            if(!g->plan.say.empty()&&!g->silent&&(!g->sent||now>=g->sentAt+SendMs)){
                g->sent=true;g->sentAt=now;++g->sends;bc::Steer k{g->id,uint32_t(g->sends),g->plan.say};g->bytes+=bc::steerSize(k);
                bc::encodeSteer(k);   // throws for anything the wire cannot carry
                for(auto& r:games)if(r.get()!=g.get()&&apart(r->porter,g->porter)<=150)out.push_back({r->id,bc::SteerNews{g->id,"",g->plan.say,uint32_t(g->sends)}});}
            if(!g->act)continue;
            std::vector<ep::Move> steer;
            for(auto at=g->steered.begin();at!=g->steered.end();)if(now>at->second+ep::SteerHoldMs)at=g->steered.erase(at);else ++at;
            auto moves=g->corrector.decide(mules,g->plan,g->porter,now,g->steered,steer,View{g->porter,{0,1,0}});
            for(auto& s:steer)if(g->herd.steer(s.key,s.position))g->steered[s.key]=now;
            for(auto& m:moves){g->herd.teleport(m.key,m.position);++g->moves;}}
        for(auto& [to,n]:out)for(auto& g:games)if(g->id==to)g->authority.heard(n,now);
    }
    void run(uint64_t ms){for(uint64_t t=0;t<ms;t+=LookMs)look();}
    size_t holders(const Cell& c) const {size_t n=0;for(auto& g:games)n+=g->authority.holds(c);return n;}
};
static const Cell Camp{1,1};   // the cell from 128 to 256 on both flat axes: centre (192, 192)

static void holding(){
    // Ann 30 m from the camp's centre, Bob 60 m: Ann holds it, Bob follows her and walks his copies to her places.
    World w;auto& a=w.add(1,{192,162,0});auto& b=w.add(2,{192,132,0});
    w.mule(11,{{190,190,0},{196,190,0}});w.mule(12,{{200,200,0},{200,206,0}});
    w.run(1000);
    CHECK(a.authority.holds(Camp)&&!b.authority.holds(Camp)&&w.holders(Camp)==1);
    CHECK(a.plan.say.size()==1&&a.plan.say[0].x==1&&a.plan.say[0].y==1&&a.plan.say[0].distance==300&&a.plan.say[0].poses.size()==2&&a.plan.follow.empty());
    CHECK(b.plan.say.empty()&&b.plan.following.count(Camp)&&b.plan.following[Camp]==1&&b.plan.follow.size()==2);
    w.run(6000);
    CHECK(apart(*b.herd.at(11),{190,190,0})<1&&apart(*b.herd.at(12),{200,200,0})<1&&b.herd.steers>0&&b.herd.teleports==0);   // walked, not put there
    CHECK(*a.herd.at(11)==(std::array<double,3>{190,190,0})&&a.herd.steers==0&&a.herd.teleports==0);                        // the holder's own never moved
    // Bob comes 10 m nearer than Ann (less than HandoffM): Ann keeps it.
    b.porter={192,172,0};w.run(3000);CHECK(a.authority.holds(Camp)&&w.holders(Camp)==1&&a.authority.counters().lost==0);
    // 20 m nearer: Bob takes it and Ann lets it go within a STEER or two; then it stays with Bob.
    auto bTook=b.authority.counters().taken;   // once already: at the first look both took it, and Bob gave it up
    b.porter={192,182,0};a.porter={192,152,0};w.run(1200);
    CHECK(b.authority.holds(Camp)&&!a.authority.holds(Camp)&&a.authority.counters().lost==1&&b.authority.counters().taken==bTook+1);
    auto taken=b.authority.counters().taken+a.authority.counters().taken;w.run(5000);
    CHECK(w.holders(Camp)==1&&b.authority.holds(Camp)&&b.authority.counters().taken+a.authority.counters().taken==taken);
    // Ann now follows Bob: her copy of a MULE he moved walks there.
    b.herd.set(11,{180,180,0});w.run(12000);CHECK(apart(*a.herd.at(11),{180,180,0})<1&&a.plan.following[Camp]==2);
}
static void ties(){
    // Both start at once, equally near: the lower id keeps it, the other lets it go.
    World w;auto& a=w.add(7,{192,152,0});auto& b=w.add(3,{232,192,0});
    w.mule(11,{{190,190,0},{190,190,0}});
    w.run(1000);CHECK(b.authority.holds(Camp)&&!a.authority.holds(Camp)&&w.holders(Camp)==1);
    // Both start at once, Ann nearer: she keeps it, Bob lets it go (taken at once, given up at the first STEER heard).
    World v;auto& c=v.add(5,{192,162,0});auto& d=v.add(4,{192,142,0});v.mule(11,{{190,190,0},{190,190,0}});
    v.look();CHECK(c.authority.holds(Camp)&&d.authority.holds(Camp));
    v.run(600);CHECK(c.authority.holds(Camp)&&!d.authority.holds(Camp)&&d.authority.counters().lost==1);
}
static void silence(){
    // Ann holds the camp and goes silent: Bob follows her poses for PoseStaleMs, then nothing, and takes it after ClaimStaleMs.
    World w;auto& a=w.add(1,{192,162,0});auto& b=w.add(2,{192,132,0});w.mule(11,{{190,190,0},{196,190,0}});
    w.run(1000);CHECK(a.authority.holds(Camp));
    a.silent=true;w.run(800);CHECK(!b.authority.holds(Camp));
    w.run(400);CHECK(b.plan.follow.empty());   // her last poses are over a second old
    w.run(600);CHECK(b.authority.holds(Camp));   // and her claim over ClaimStaleMs
    // Ann speaks again (she never let it go): two holders, the nearer keeps it.
    a.silent=false;w.run(1200);CHECK(a.authority.holds(Camp)&&!b.authority.holds(Camp));
    // Ann's MULEs walk away from her (beyond the sampler's 100 m): she lets the group go; Bob, who still has them near, takes it.
    a.herd.set(11,{196,320,0});a.act=false;w.run(400);CHECK(!a.authority.holds(Camp)&&a.authority.counters().released==1);
    w.run(2000);CHECK(b.authority.holds(Camp));
}
static void cells(){
    // A MULE that stands in Ann's group here and in Bob's there: each says it in his own group; neither moves it, a
    // third player follows the nearer holder of the two.
    World w;auto& a=w.add(1,{60,60,0});auto& b=w.add(2,{196,60,0});auto& c=w.add(3,{130,30,0});
    w.mule(21,{{126,60,0},{130,60,0},{128,61,0}});w.mule(22,{{40,40,0},{40,40,0},{40,40,0}});w.mule(23,{{210,50,0},{210,50,0},{210,50,0}});
    w.run(2000);
    CHECK(a.authority.holds({0,0})&&b.authority.holds({1,0})&&!c.authority.holds({0,0})&&!c.authority.holds({1,0}));
    bool aFollows21=false,bFollows21=false;for(auto& p:a.plan.follow)aFollows21|=p.key==21;for(auto& p:b.plan.follow)bFollows21|=p.key==21;
    CHECK(!aFollows21&&!bFollows21);
    const ds::EnemyPose* p21=nullptr;for(auto& p:c.plan.follow)if(p.key==21)p21=&p;
    CHECK(p21&&p21->position==(std::array<double,3>{126,60,0}));   // Ann's: both holders 5.7 m from their centres, the lower id
}
static void budget(){
    // Ten players around one camp of twelve MULEs: one holder, two STEERs a second, nobody else sends.
    World w;for(uint64_t i=0;i<10;++i)w.add(1+i,{192+5.*double(i),150,0});
    for(uint64_t k=0;k<12;++k){std::vector<std::array<double,3>> at;for(size_t i=0;i<10;++i)at.push_back({170+3.*double(k),190+0.3*double(i),0});w.mule(100+k,at);}
    w.run(2000);for(auto& g:w.games){g->sends=0;g->bytes=0;}
    w.run(10000);
    uint64_t senders=0,bytes=0;for(auto& g:w.games){senders+=g->sends>0;bytes+=g->bytes;}
    std::printf("group MULE positions: 10 players at one camp, 12 MULEs: %llu sender, %.0f bytes a second up, %.0f down to each other player\n",
                (unsigned long long)senders,double(bytes)/10.,double(bytes)/10.);
    CHECK(senders==1&&w.holders(Camp)==1&&w.games[0]->authority.holds(Camp));
    CHECK(bytes<=21*(bc::SteerHeader+bc::SteerGroupBytes+12*bc::SteerPoseBytes)&&double(bytes)/10.<700);
    for(auto& g:w.games)if(g->id!=1)CHECK(g->plan.follow.size()==12);
}
static void snaps(){
    // A MULE 6 m off walks there; one 30 m off beyond the view distance is teleported.
    World w;auto& a=w.add(1,{192,162,0});auto& b=w.add(2,{192,132,0});
    w.mule(11,{{190,190,0},{190,196,0}});w.mule(12,{{200,200,0},{200,230,0}});
    w.run(1200);
    CHECK(b.herd.teleports==1&&apart(*b.herd.at(12),{200,200,0})<0.01&&apart(*b.herd.at(11),{190,190,0})<5.5&&apart(*b.herd.at(11),{190,190,0})>0.5&&b.herd.steers>=1);   // 11 on its way
    (void)a;
}
static void wireAndHerd(){
    ds::EnemyPose p;p.key=77;p.position={1,2,3};p.heading=0.5;p.flags=0x13;
    auto w=wire(p);CHECK(w.key==77&&w.position==p.position&&w.heading==0.5&&w.flags==3);
    auto back=pose(w);CHECK(back.key==77&&back.position==p.position&&back.flags==3);
    CHECK(decimetres({192,162,0},Camp)==300&&decimetres({1e9,0,0},Camp)==65535);
    Herd h;h.set(5,{0,0,0});uint64_t t=1000;h.walk(t);CHECK(h.steer(5,{3,4,0}));
    t+=1000;h.walk(t);CHECK(std::fabs(apart(*h.at(5),{0,0,0})-Herd::WalkMps)<1e-9);
    t+=3000;h.walk(t);CHECK(*h.at(5)==(std::array<double,3>{3,4,0}));
    CHECK(h.teleport(5,{9,9,9})&&*h.at(5)==(std::array<double,3>{9,9,9})&&!h.steer(6,{0,0,0}));
    auto m=h.mules();CHECK(m.size()==1&&mod::enemies::key(m[0].uuid)==5&&m[0].lod==2&&mod::enemies::condition(m[0].state,m[0].flags)==mod::enemies::Up);
    h.set(6,{1,1,1},false);CHECK(!h.steer(6,{0,0,0})&&mod::enemies::condition(h.mules()[1].state,h.mules()[1].flags)!=mod::enemies::Up);
}
static void prediction(){
    Authority a;bc::SteerNews n;n.source=1;n.groups={{1,1,10,{}}};
    ds::EnemyPose p;p.key=11;p.position={190,190,0};p.flags=ep::HasBody;
    n.groups[0].poses={wire(p)};a.heard(n,1000);
    p.position[0]+=1;n.groups[0].poses={wire(p)};a.heard(n,1500);
    auto plan=a.step(2,{}, {192,132,0},1700);
    CHECK(plan.follow.size()==1&&plan.motion[11].ageMs==200&&std::fabs(plan.motion[11].velocity[0]-2)<1e-9);
    Herd h;h.set(11,{187,190,0});Follower f;std::map<uint64_t,uint64_t> steered;std::vector<ep::Move> steer;
    f.decide(h.mules(),plan,{192,132,0},1700,steered,steer,std::nullopt);
    CHECK(steer.size()==1&&std::fabs(steer[0].position[0]-194.4)<1e-9);
    // At one second old a pose is no longer extrapolated; a missing update never extends its lifetime.
    Authority stale=a;
    plan=stale.step(2,{}, {192,132,0},2500);f.decide(h.mules(),plan,{192,132,0},2500,steered,steer,std::nullopt);
    CHECK(steer.size()==1&&steer[0].position==p.position);
    CHECK(stale.step(2,{}, {192,132,0},2501).follow.empty());
    // Discontinuities are capped; switching holders and long gaps start without velocity.
    p.position[0]+=20;n.groups[0].poses={wire(p)};a.heard(n,2000);
    plan=a.step(2,{}, {192,132,0},2100);CHECK(std::fabs(plan.motion[11].velocity[0]-PredictMps)<1e-9);
    n.source=3;n.groups[0].distance=0;a.heard(n,2200);
    plan=a.step(2,{}, {192,132,0},2300);CHECK(plan.following[Camp]==3&&plan.motion[11].velocity==(std::array<double,3>{}));
    a.heard(n,3300);plan=a.step(2,{}, {192,132,0},3400);CHECK(plan.motion[11].velocity==(std::array<double,3>{}));
}
static void visibility(){
    const View view{{192,160,2},{0,1,0}};
    CHECK(!hidden(view,{192,180,0})&&hidden(view,{192,140,0})&&hidden(view,{222,160,0}));
    CHECK(!hidden(view,{192,220,0})&&hidden(view,{192,224,0}));
    CHECK(!hidden(View{{192,160,2},{0,0,0}},{192,140,0}));
    for(auto camera:{std::optional<View>(view),std::optional<View>()}){
        Follower f;Herd h;h.set(11,{192,184,0});Plan plan;ds::EnemyPose p;p.key=11;p.position={192,194,0};p.flags=ep::HasBody;plan.follow={p};
        std::map<uint64_t,uint64_t> steered;std::vector<ep::Move> steer;
        for(uint64_t now=1000;now<5000;now+=LookMs){
            auto moves=f.decide(h.mules(),plan,{192,160,0},now,steered,steer,camera);
            CHECK(moves.empty()&&steer.size()==1);}
    }
    // Neither an off-screen source with an on-screen landing nor the reverse may pop.
    for(bool reverse:{false,true}){
        Follower f;Herd h;h.set(11,reverse?std::array<double,3>{192,190,0}:std::array<double,3>{192,140,0});
        Plan plan;ds::EnemyPose p;p.key=11;p.position=reverse?std::array<double,3>{192,140,0}:std::array<double,3>{192,190,0};plan.follow={p};
        std::map<uint64_t,uint64_t> steered;std::vector<ep::Move> steer;
        for(uint64_t now=1000;now<2200;now+=LookMs)CHECK(f.decide(h.mules(),plan,{192,160,0},now,steered,steer,view).empty());
    }
    Follower f;Herd h;h.set(11,{192,140,0});Plan plan;ds::EnemyPose p;p.key=11;p.position={202,140,0};plan.follow={p};
    std::map<uint64_t,uint64_t> steered;std::vector<ep::Move> steer;unsigned snaps=0;
    for(uint64_t now=1000;now<2200;now+=LookMs)snaps+=unsigned(f.decide(h.mules(),plan,{192,160,0},now,steered,steer,view).size());
    CHECK(snaps==1); // hidden and 10 m off: the lower threshold really takes effect
}
static void patrol(){
    // Twelve patrollers, 1.3 m/s, 500 ms samples and 100 ms delivery delay. The follower's walk approaches its
    // destination with a 1.2 s response, capped at the herd's 1.5 m/s (no assumed run-speed memory write).
    Authority authority;Follower follower;std::map<uint64_t,uint64_t> steered;
    std::array<std::array<double,3>,12> at{},goal{};std::vector<double> gaps;unsigned snapsInView=0,snaps=0;
    std::optional<bc::SteerNews> pending;const View view{{192,145,2},{0,1,0}};
    auto holder=[](size_t k,double t){double angle=t*1.3/12.+double(k)*0.3;return std::array<double,3>{192+12*std::cos(angle),192+12*std::sin(angle),0};};
    for(size_t k=0;k<12;++k){at[k]=holder(k,0);at[k][0]-=8;goal[k]=at[k];}
    for(uint64_t now=1000;now<91000;now+=100){
        double t=double(now-1000)/1000.;
        if(pending){authority.heard(*pending,now);pending.reset();}
        if((now-1000)%SendMs==0){bc::SteerNews n;n.source=1;n.groups={{1,1,10,{}}};
            for(size_t k=0;k<12;++k){ds::EnemyPose p;p.key=100+k;p.position=holder(k,t);p.flags=ep::HasBody;n.groups[0].poses.push_back(wire(p));}pending=n;}
        if(now%LookMs==0){
            Herd local;ds::EnemyPoses sample;
            for(size_t k=0;k<12;++k){local.set(100+k,at[k]);auto& p=sample.poses[sample.count++];p.key=100+k;p.position=at[k];p.flags=ep::HasBody;}
            auto plan=authority.step(2,sample,{192,140,0},now);std::vector<ep::Move> steer;
            auto moves=follower.decide(local.mules(),plan,{192,140,0},now,steered,steer,view);
            for(auto& g:steer){goal[g.key-100]=g.position;steered[g.key]=now;}
            for(auto& m:moves){++snaps;snapsInView+=!hidden(view,m.from)||!hidden(view,m.position);at[m.key-100]=m.position;goal[m.key-100]=m.position;}
        }
        for(size_t k=0;k<12;++k){
            if(t>=20)gaps.push_back(apart(at[k],holder(k,t)));
            const double d=apart(at[k],goal[k]);if(d==0)continue;
            const double step=std::min(d/1.2,Herd::WalkMps)*0.1;
            for(size_t i=0;i<3;++i)at[k][i]+=(goal[k][i]-at[k][i])*step/d;
        }
    }
    std::sort(gaps.begin(),gaps.end());const double median=gaps[gaps.size()/2];
    std::printf("patrolling herd: median gap %.3f m, teleports %u, in view %u\n",median,snaps,snapsInView);
    CHECK(median<2&&snapsInView==0&&snaps==0);
}
int main(){
    holding();ties();silence();cells();budget();snaps();wireAndHerd();prediction();visibility();patrol();
    if(failures)return 1;
    std::puts("group MULE positions: holders, hand-off, ties, silence, cells, budget, snaps and the fake herd passed");return 0;
}
