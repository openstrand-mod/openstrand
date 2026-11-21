// MULEs in the same place in group play (groupmules.h): who holds an enemy group (the nearest porter, the hand-off's
// hysteresis, a tie, two holders settled, a silent holder, a holder whose MULEs went), what the others follow (never a
// MULE they say themselves, never a stale holder; one voice for a MULE on the two sides of a cell's edge), the bytes it
// costs with ten players at one camp, and the whole loop with the fake world's MULEs: the others' copies walk to the
// holder's places, a MULE far off, one that does not take the walk and one left behind a running MULE are teleported.
#include "groupmules.h"
#include "enemy_poses.h"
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
    uint64_t id=0;std::array<double,3> porter{};Herd herd;Authority authority;ep::Sampler sampler;ep::Corrector corrector;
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
            auto moves=g->corrector.decide(mules,g->plan.follow,g->porter,now,false,&g->steered,&steer,SnapM,SteerSnapM);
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
    // A MULE that stands in Ann's group here and in Bob's there: both would say it. The better claim keeps it (both
    // holders 5.7 m from their centres: the lower id, Ann's); Bob follows her and walks his copy to her place, and a
    // third player follows Ann too.
    World w;auto& a=w.add(1,{60,60,0});auto& b=w.add(2,{196,60,0});auto& c=w.add(3,{130,30,0});
    w.mule(21,{{126,60,0},{130,60,0},{128,61,0}});w.mule(22,{{40,40,0},{40,40,0},{40,40,0}});w.mule(23,{{210,50,0},{210,50,0},{210,50,0}});
    w.run(2000);
    CHECK(a.authority.holds({0,0})&&b.authority.holds({1,0})&&!c.authority.holds({0,0})&&!c.authority.holds({1,0}));
    auto follows=[](const Game& g,uint64_t k){for(auto& p:g.plan.follow)if(p.key==k)return true;return false;};
    auto says=[](const Game& g,uint64_t k){for(auto& gr:g.plan.say)for(auto& p:gr.poses)if(p.key==k)return true;return false;};
    CHECK(says(a,21)&&!follows(a,21)&&!says(b,21)&&follows(b,21));
    const ds::EnemyPose* p21=nullptr;for(auto& p:c.plan.follow)if(p.key==21)p21=&p;
    CHECK(p21&&p21->position==(std::array<double,3>{126,60,0}));
    w.run(6000);
    CHECK(apart(*b.herd.at(21),{126,60,0})<1&&*a.herd.at(21)==(std::array<double,3>{126,60,0})&&apart(*c.herd.at(21),{126,60,0})<1);
    CHECK(says(a,21)&&!says(b,21)&&follows(b,21));   // and it stays Ann's once Bob's copy is in her group
    // Each holder keeps the MULEs of its own group: Bob says 23, Ann follows it.
    CHECK(says(b,23)&&follows(a,23)&&says(a,22)&&follows(b,22));
}
static void edge(){
    // The live case: the cells' edge runs through a camp, Ann holds the west side and Bob the east. A MULE stands on
    // Bob's side in Ann's game and on Ann's side in Bob's: no holder has it in his own group. Each says it for nobody
    // else, the better claim (Bob, nearer his centre) keeps it, and Ann's copy walks to Bob's.
    World w;auto& a=w.add(1,{100,64,0});auto& b=w.add(2,{160,64,0});   // 36 and 32 m from their centres
    w.mule(31,{{110,60,0},{110,60,0}});w.mule(32,{{150,60,0},{150,60,0}});   // one in each group, the same in both games
    w.mule(33,{{131,70,0},{124,70,0}});
    w.run(2000);
    CHECK(a.authority.holds({0,0})&&b.authority.holds({1,0})&&w.holders({0,0})==1&&w.holders({1,0})==1);
    auto says=[](const Game& g,uint64_t k){for(auto& gr:g.plan.say)for(auto& p:gr.poses)if(p.key==k)return true;return false;};
    CHECK(says(b,33)&&!says(a,33));
    w.run(8000);
    CHECK(apart(*a.herd.at(33),{124,70,0})<1&&*b.herd.at(33)==(std::array<double,3>{124,70,0})&&a.herd.teleports==0);
    // Bob's MULE walks on into his own group there: it stays his, and Ann's copy follows it over the edge.
    b.herd.set(33,{140,70,0});w.run(10000);
    CHECK(says(b,33)&&!says(a,33)&&apart(*a.herd.at(33),{140,70,0})<1);
    for(auto& g:w.games)for(auto& gr:g->plan.say){bc::Steer k{g->id,1,g->plan.say};bc::encodeSteer(k);(void)gr;}   // the wire takes a MULE said in another group
}
static void late(){
    // A MULE of Ann's group stands near Bob, who holds a group of his own nearer its centre than Ann is to hers. Ann's
    // STEERs come late for a moment: Bob says it for nobody else meanwhile. When Ann speaks again it is hers again (said
    // from the group it stands in), her copy never moves, and Bob's walks to hers.
    World w;auto& a=w.add(1,{192,162,0});auto& b=w.add(2,{318,192,0});
    w.mule(41,{{250,190,0},{250,186,0}});w.mule(42,{{330,190,0},{330,190,0}});w.mule(43,{{190,190,0},{190,190,0}});
    w.run(2000);
    auto says=[](const Game& g,uint64_t k){for(auto& gr:g.plan.say)for(auto& p:gr.poses)if(p.key==k)return true;return false;};
    CHECK(a.authority.holds(Camp)&&b.authority.holds({2,1})&&!b.authority.holds(Camp)&&says(a,41)&&!says(b,41));
    a.silent=true;w.run(1200);
    CHECK(says(b,41)&&says(a,41)&&a.authority.holds(Camp));   // Bob says it for nobody; Ann keeps saying it
    a.silent=false;w.run(3000);
    CHECK(says(a,41)&&!says(b,41)&&*a.herd.at(41)==(std::array<double,3>{250,190,0})&&apart(*b.herd.at(41),{250,190,0})<1);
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
    // A MULE 8 m off walks there; one 30 m off is teleported (SteerSnapM); one without its holder's pose is left alone.
    World w;auto& a=w.add(1,{192,162,0});auto& b=w.add(2,{192,132,0});
    w.mule(11,{{190,190,0},{190,198,0}});w.mule(12,{{200,200,0},{200,230,0}});
    w.run(1200);
    CHECK(b.herd.teleports==1&&apart(*b.herd.at(12),{200,200,0})<0.01&&apart(*b.herd.at(11),{190,190,0})<7.5&&apart(*b.herd.at(11),{190,190,0})>0.5&&b.herd.steers>=1);   // 11 on its way
    (void)a;
}
static void standing(){
    // Live: a copy that stood in a wait step refused every forced destination and stayed 4.5 to 13 m off. One that
    // does not take the walk is teleported from SnapM; one 3 m off that does not walk is left there.
    World w;auto& a=w.add(1,{192,162,0});auto& b=w.add(2,{192,132,0});
    w.mule(11,{{190,190,0},{190,196,0}});w.mule(12,{{200,200,0},{200,203,0}});
    b.herd.waits(11,true);b.herd.waits(12,true);
    w.run(1500);
    CHECK(b.herd.teleports==1&&apart(*b.herd.at(11),{190,190,0})<0.01&&apart(*b.herd.at(12),{200,203,0})<0.01&&b.herd.steers==0);
    (void)a;
}
static void trailing(){
    // Live: once the camp was alarmed the holder's MULE went faster than the forced walk, and the follower's copy
    // trailed it 5 to 9 m. Ann's MULE runs at 3 m/s, Bob's copy walks at 1.5 m/s: from SteerSnapM it is put there.
    World w;auto& a=w.add(1,{192,162,0});auto& b=w.add(2,{192,132,0});
    w.mule(11,{{150,190,0},{150,190,0}});
    w.run(1000);
    double worst=0;
    for(int i=0;i<60;++i){a.herd.set(11,{150+0.6*double(i),190,0});w.look();
        if(i>=10)worst=std::max(worst,apart(*b.herd.at(11),*a.herd.at(11)));}
    std::printf("group MULE positions: a copy walking behind a running MULE: at most %.1f m behind, %llu teleports\n",worst,(unsigned long long)b.herd.teleports);
    CHECK(b.herd.teleports>=1&&b.herd.steers>0&&worst<14);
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
int main(){
    holding();ties();silence();cells();edge();late();budget();snaps();standing();trailing();wireAndHerd();
    if(failures)return 1;
    std::puts("group MULE positions: holders, hand-off, ties, silence, cells, the edge, a late holder, budget, snaps, standing, trailing and the fake herd passed");return 0;
}
