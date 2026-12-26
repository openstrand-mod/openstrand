// Enemies that perceive every Sam (perceive.h, perceive_stim.h, perceive_hook.h): the eligibility and tracking rules, the
// stimulus velocity, the target pick, the bucket plan, the stimulus driver on a fake pool (make, update, the two-step release,
// the destroy guard, refusals) and the sensor result's bucket on fake memory.
#include "xboxpins_test.h"
#include "perceive.h"
#include "perceive_hook.h"
#include "perceive_stim.h"
#include "../common/test_support.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>
using namespace mod::perceive;
namespace authority=mod::authority;
namespace {
Player body(uint64_t id,double enemyM=50){Player p;p.id=id;p.shown=true;p.bodyLive=true;p.able=true;p.poseAgeMs=100;p.enemyM=enemyM;return p;}
bool hasOrder(const std::vector<Order>& v,Order::Kind k,uint64_t player){for(const auto& o:v)if(o.kind==k&&o.player==player)return true;return false;}
void eligibility(){
    Gate g;
    CHECK(eligible(body(1),g,false)==Why::Ok);
    {Player p=body(1);p.shown=false;CHECK(eligible(p,g,false)==Why::NotShown);}
    {Player p=body(1);p.bodyLive=false;CHECK(eligible(p,g,false)==Why::NoBody);}
    {Player p=body(1);p.able=false;CHECK(eligible(p,g,false)==Why::Down);}
    {Player p=body(1);p.cutscene=true;CHECK(eligible(p,g,false)==Why::Cutscene);}
    {Player p=body(1);p.safeZone=true;CHECK(eligible(p,g,false)==Why::SafeZone);}
    {Player p=body(1);p.poseAgeMs=PoseFreshMs+1;CHECK(eligible(p,g,false)==Why::Stale);p.poseAgeMs=PoseFreshMs;CHECK(eligible(p,g,false)==Why::Ok);}
    {Player p=body(1,RadiusM+1);CHECK(eligible(p,g,false)==Why::Far);CHECK(eligible(p,g,true)==Why::Ok);   // held: the keep margin
     p.enemyM=RadiusM+RadiusKeepM+1;CHECK(eligible(p,g,true)==Why::Far);}
    {Player p=body(1,std::numeric_limits<double>::infinity());CHECK(eligible(p,g,false)==Why::Far);}   // no enemy near: no stimulus
    {Gate l;l.loading=true;CHECK(eligible(body(1),l,false)==Why::Loading);Gate n;n.samReady=false;CHECK(eligible(body(1),n,false)==Why::NoSam);}
    for(Why w:{Why::NotShown,Why::NoBody,Why::Down,Why::Cutscene,Why::SafeZone,Why::Loading,Why::NoSam})CHECK(hard(w));
    for(Why w:{Why::Ok,Why::Stale,Why::Far,Why::Capped})CHECK(!hard(w));
    CHECK(std::string(name(Why::SafeZone))=="safe zone"&&std::string(name(PickWhy::HitBy))=="hit by");
}
void tracker(){
    Gate g;
    {Tracker t;auto o=t.tick(1000,g,{body(1,40),body(2,10),body(3,20)});   // nearest enemy first
     CHECK(o.size()==3&&o[0].player==2&&o[1].player==3&&o[2].player==1&&t.held()==3);
     CHECK(t.tick(1100,g,{body(1,40),body(2,10),body(3,20)}).empty());}   // nothing again while all hold
    {Tracker t;std::vector<Player> ps;for(uint64_t i=1;i<=MaxStimuli+3;++i)ps.push_back(body(i,double(i)));
     auto o=t.tick(0,g,ps);CHECK(o.size()==MaxStimuli&&t.held()==MaxStimuli);   // the cap
     for(const auto& x:o)CHECK(x.kind==Order::Make&&x.player<=MaxStimuli);
     ps.erase(ps.begin());   // player 1 leaves: released at once, and the nearest waiting one takes the place next tick
     o=t.tick(10,g,ps);CHECK(hasOrder(o,Order::Release,1)&&hasOrder(o,Order::Make,MaxStimuli+1)&&t.held()==MaxStimuli);}
    {Tracker t;t.tick(0,g,{body(1)});
     Player p=body(1);p.cutscene=true;auto o=t.tick(100,g,{p});CHECK(hasOrder(o,Order::Release,1)&&!t.holds(1));   // a hard reason: at once
     CHECK(t.tick(200,g,{body(1)}).size()==1&&t.holds(1));}   // eligible again: made again
    {Tracker t;t.tick(0,g,{body(1)});
     Player p=body(1);p.safeZone=true;CHECK(hasOrder(t.tick(50,g,{p}),Order::Release,1));
     Tracker u;u.tick(0,g,{body(1)});p=body(1);p.able=false;CHECK(hasOrder(u.tick(50,g,{p}),Order::Release,1));
     Tracker w;w.tick(0,g,{body(1)});p=body(1);p.shown=false;CHECK(hasOrder(w.tick(50,g,{p}),Order::Release,1));}
    {Tracker t;t.tick(0,g,{body(1)});   // a soft reason waits SoftReleaseMs
     Player far=body(1,RadiusM+RadiusKeepM+10);
     CHECK(t.tick(100,g,{far}).empty()&&t.holds(1));
     CHECK(t.tick(100+SoftReleaseMs-1,g,{far}).empty()&&t.holds(1));
     CHECK(hasOrder(t.tick(100+SoftReleaseMs,g,{far}),Order::Release,1)&&!t.holds(1));
     Tracker u;u.tick(0,g,{body(1)});u.tick(100,g,{far});u.tick(500,g,{body(1)});   // back in range: the wait starts over
     CHECK(u.tick(2400,g,{far}).empty()&&u.holds(1));}
    {Tracker t;t.tick(0,g,{body(1)});Player stale=body(1);stale.poseAgeMs=PoseFreshMs+1;
     CHECK(t.tick(10,g,{stale}).empty()&&t.holds(1));CHECK(hasOrder(t.tick(10+SoftReleaseMs,g,{stale}),Order::Release,1));}
    {Tracker t;auto o=t.tick(0,g,{body(1)});CHECK(o.size()==1);t.failed(1,0);CHECK(!t.holds(1)&&t.refused==1);   // a refused create waits RetryMs
     CHECK(t.tick(RetryMs-1,g,{body(1)}).empty());CHECK(t.tick(RetryMs,g,{body(1)}).size()==1);}
    {Tracker t;Gate l;l.loading=true;t.tick(0,g,{body(1)});CHECK(hasOrder(t.tick(10,l,{body(1)}),Order::Release,1));   // a load releases all
     Tracker u;u.tick(0,g,{body(1)});Gate n;n.samReady=false;CHECK(hasOrder(u.tick(10,n,{body(1)}),Order::Release,1));}
    {Tracker t;auto o=t.tick(0,g,{body(0),body(5),body(5)});CHECK(o.size()==1&&o[0].player==5);}   // id 0 and a duplicate are ignored
    {Tracker t;t.tick(0,g,{body(1)});t.forget();CHECK(!t.holds(1)&&t.held()==0);}
}
void motion(){
    Motion m;auto v=velocity(m,{0,0,0},1000);CHECK(v[0]==0&&v[1]==0&&v[2]==0);   // the first sample has no velocity
    v=velocity(m,{1,0.5,0},1500);CHECK(std::fabs(v[0]-2)<1e-5&&std::fabs(v[1]-1)<1e-5&&v[3]==0);
    v=velocity(m,{1,0.5,0},2000);CHECK(v[0]==0&&v[1]==0);
    v=velocity(m,{5,0.5,0},2500);CHECK(v[0]==0&&v[1]==0&&v[2]==0);   // a jump of 4 m in 0.5 s: a teleport, no velocity
    v=velocity(m,{5+JumpM,0.5,0},3000);CHECK(std::fabs(v[0]-4)<1e-5);   // exactly JumpM is a step (4 m/s)
    v=velocity(m,{5+JumpM+1.9,0.5,0},3100);CHECK(std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2])<=SpeedMaxMps+1e-4&&v[0]>SpeedMaxMps-0.01);   // 19 m/s clamped to 12
    v=velocity(m,{8.5,0.5,0},5000);CHECK(v[0]==0);   // a gap over a second
    v=velocity(m,{NAN,0,0},5100);CHECK(v[0]==0&&!m.have);v=velocity(m,{1,1,1},5200);CHECK(v[0]==0&&m.have);
    const Vec3 p=stimulusPlace({1,2,3},1.6f);CHECK(p[0]==1&&p[1]==2&&std::fabs(p[2]-4.6)<1e-6);
    for(float bad:{-1824609280.f,NAN,INFINITY}){const Vec3 q=stimulusPlace({1,2,3},bad);CHECK(q[0]==1&&q[1]==2&&q[2]==3);}   // what lies after the resource, seen live, never moves the place
}
Cand cand(uint64_t id,bool seen,double metres,bool self=false,double threat=0,uint64_t hit=0,bool able=true){Cand c;c.player=id;c.seen=seen;c.metres=metres;c.self=self;c.threat=threat;c.hitAt=hit;c.able=able;return c;}
void picking(){
    // Only one seen: him. Self alone: unchanged behaviour (self).
    {Picker p;auto c=p.pick(1,{cand(100,true,30,true),cand(7,false,10)},1000);CHECK(c.player==100&&c.why==PickWhy::Only&&c.changed);}
    {Picker p;auto c=p.pick(1,{cand(100,false,30,true),cand(7,true,10)},1000);CHECK(c.player==7&&c.why==PickWhy::Only);}
    // Both seen, none current: the nearer; a tie goes to this game's own Sam.
    {Picker p;auto c=p.pick(1,{cand(100,true,30,true),cand(7,true,10)},1000);CHECK(c.player==7&&c.why==PickWhy::Nearer);}
    {Picker p;auto c=p.pick(1,{cand(100,true,10,true),cand(7,true,10)},1000);CHECK(c.player==100&&c.why==PickWhy::Default);}
    {Picker p;auto c=p.pick(1,{cand(7,true,10),cand(100,true,10,true),cand(8,true,10)},1000);CHECK(c.player==100&&c.why==PickWhy::Default);}
    {Picker p;auto c=p.pick(1,{cand(9,true,10),cand(7,true,10)},1000);CHECK(c.player==7);}   // a tie of two others: the lowest id
    // Threat counts like the authority's: 10 m a point, up to 4 points.
    {Picker p;auto c=p.pick(1,{cand(100,true,30,true),cand(7,true,50,false,3)},1000);CHECK(c.player==7);   // 50-30=20 beats 30
     Picker q;c=q.pick(1,{cand(100,true,30,true),cand(7,true,50,false,9)},1000);CHECK(c.player==7);        // capped at 4 points: 10
     Picker r;c=r.pick(1,{cand(100,true,30,true),cand(7,true,80,false,9)},1000);CHECK(c.player==100);}     // 80-40=40 > 30
    // Sticky and hysteresis: the pick stays until another is better by HysteresisM and the pick was held MinKeepMs.
    {Picker p;p.pick(1,{cand(100,true,30,true),cand(7,true,10)},1000);   // 7
     auto c=p.pick(1,{cand(100,true,5,true),cand(7,true,30)},1100);CHECK(c.player==7&&c.why==PickWhy::Sticky&&!c.changed);   // held 100 ms: kept
     c=p.pick(1,{cand(100,true,5,true),cand(7,true,30)},1000+authority::MinKeepMs);CHECK(c.player==100&&c.why==PickWhy::Nearer&&c.changed);   // now at 3500
     c=p.pick(1,{cand(100,true,30,true),cand(7,true,5)},3600);CHECK(c.player==100&&c.why==PickWhy::Sticky);   // 25 m nearer, but held 100 ms
     c=p.pick(1,{cand(100,true,10,true),cand(7,true,5)},3500+authority::MinKeepMs);CHECK(c.player==100&&c.why==PickWhy::Sticky);   // 5 m nearer is under the margin
     c=p.pick(1,{cand(100,true,30,true),cand(7,true,5)},3501+authority::MinKeepMs);CHECK(c.player==7&&c.why==PickWhy::Nearer);}
    {Picker p;p.pick(1,{cand(100,true,30,true),cand(7,true,10)},0);
     auto c=p.pick(1,{cand(100,true,30,true),cand(7,true,30-authority::HysteresisM+0.0)},authority::MinKeepMs+10);CHECK(c.player==7);   // 7 is not worse: stays
     Picker q;q.pick(1,{cand(100,true,30,true),cand(7,true,10)},0);
     c=q.pick(1,{cand(100,true,10,true),cand(7,true,10+authority::HysteresisM)},authority::MinKeepMs+10);CHECK(c.player==7&&c.why==PickWhy::Sticky);}   // exactly the margin: no change
    // A hit by another: only after the pick was held MinHoldMs, only after the pick began, only a recent one.
    {Picker p;p.pick(1,{cand(100,true,30,true),cand(7,true,10)},1000);   // 7
     auto c=p.pick(1,{cand(100,true,30,true,0,1200),cand(7,true,10)},1500);CHECK(c.player==7);   // held 500 ms: too soon
     c=p.pick(1,{cand(100,true,30,true,0,1200),cand(7,true,10)},2000);CHECK(c.player==100&&c.why==PickWhy::HitBy);
     c=p.pick(1,{cand(100,true,30,true,0,1200),cand(7,true,10)},2500);CHECK(c.player==100);   // the old hit does not flip it back
     Picker q;q.pick(1,{cand(100,true,30,true),cand(7,true,10)},1000);
     c=q.pick(1,{cand(100,true,30,true,0,900),cand(7,true,10)},3000);CHECK(c.player==7);}   // a hit before the pick began
    {Picker p;auto c=p.pick(1,{cand(100,true,10,true),cand(7,true,30,false,0,900)},1000);CHECK(c.player==7&&c.why==PickWhy::HitBy);   // no pick yet: the hit decides
     Picker q;c=q.pick(1,{cand(100,true,10,true),cand(7,true,30,false,0,1000-HitRecentMs-1)},1000);CHECK(c.player==100);}   // a hit too old
    // Freshness: a pick not seen for FreshMs is dropped; before that it holds.
    {Picker p;p.pick(1,{cand(100,true,30,true),cand(7,true,10)},1000);
     auto c=p.pick(1,{cand(100,false,30,true),cand(7,false,10)},1000+FreshMs);CHECK(c.player==7&&c.why==PickWhy::Sticky);
     c=p.pick(1,{cand(100,false,30,true),cand(7,false,10)},1001+FreshMs);CHECK(c.player==0&&c.why==PickWhy::Gone&&c.changed);
     c=p.pick(1,{cand(100,false,30,true),cand(7,false,10)},9000);CHECK(c.player==0&&c.why==PickWhy::None);}
    // A player who cannot be fought is never picked, and is dropped at once.
    {Picker p;auto c=p.pick(1,{cand(100,true,30,true),cand(7,true,10,false,0,0,false)},1000);CHECK(c.player==100);
     Picker q;q.pick(1,{cand(100,true,30,true),cand(7,true,10)},1000);
     c=q.pick(1,{cand(100,true,30,true),cand(7,true,10,false,0,0,false)},1100);CHECK(c.player==100&&c.why==PickWhy::Only);
     Picker r;c=r.pick(1,{cand(100,true,30,true,0,0,false),cand(7,true,10,false,0,0,false)},1000);CHECK(c.player==0);
     Picker s;c=s.pick(1,{cand(100,true,30,true),cand(7,false,10,false,0,900,false)},1000);CHECK(c.player==100);}   // an unable player's hit counts for nothing
    // Enemies are independent; forget and prune.
    {Picker p;p.pick(1,{cand(100,true,30,true),cand(7,true,10)},0);p.pick(2,{cand(100,true,10,true),cand(7,true,30)},0);
     CHECK(p.current(1)==7&&p.current(2)==100&&p.size()==2);p.forget(1);CHECK(p.current(1)==0&&p.size()==1);
     p.prune(100000,1000);CHECK(p.size()==0);}
    CHECK(std::fabs(score(cand(1,true,30,false,2))-10)<1e-9&&std::fabs(score(cand(1,true,30,false,NAN))-30)<1e-9&&std::fabs(score(cand(1,true,30,false,-3))-30)<1e-9);
}
void buckets(){
    const uint64_t S=100;
    auto act=[&](const std::vector<uint64_t>& o,uint64_t choice,std::set<uint64_t> blocked={},bool fresh=false){return planBucket(o,S,choice,blocked,fresh);};
    CHECK(act({},7).act==Plan::Keep);
    CHECK(act({7,S},7).act==Plan::Keep&&act({S,7},0).act==Plan::Keep&&act({S},S).act==Plan::Keep);
    {auto p=act({S,7},7);CHECK(p.act==Plan::Front&&p.index==1);}
    {auto p=act({S,8,7},7);CHECK(p.act==Plan::Front&&p.index==2);}
    {auto p=act({8,7,S},S);CHECK(p.act==Plan::Front&&p.index==2);}   // the porter's record to the front
    // The pick is hidden this call but was seen a moment ago: hold the bucket back.
    CHECK(act({S,8},7,{},true).act==Plan::Clear&&act({S,8},7,{},false).act==Plan::Keep);
    // A blocked player's record never stays first: another's takes the front, else the bucket is emptied.
    {auto p=act({7,S},0,{7});CHECK(p.act==Plan::Front&&p.index==1);}
    {auto p=act({7,8},0,{7});CHECK(p.act==Plan::Front&&p.index==1);}
    CHECK(act({7},0,{7}).act==Plan::Clear&&act({7,7},0,{7}).act==Plan::Clear);
    CHECK(act({S,7},0,{7}).act==Plan::Keep);
    {auto p=act({7,S},7,{7});CHECK(p.act==Plan::Front&&p.index==1);}   // a pick that is blocked anyway: never fronted
    CHECK(act({S},0,{S}).act==Plan::Keep);   // this game's own porter is never blocked by us
}
// ---- A fake pool -----------------------------------------------------------------------------------------------------
constexpr uint64_t Image=0x140000000ULL,Mgr=0x20000000ULL,Pool=0x30000000ULL,Res=0x40000000ULL,Porter=0x41000000ULL;
constexpr uint64_t E1=0x50000000ULL,A1=0x51000000ULL,E2=0x50001000ULL,A2=0x51001000ULL,SamAgent=0x52000000ULL;
struct Game {
    testsup::Memory mem;stim::Calls calls;unsigned created=0,cap=100,removes=0,lockDepth=0,locks=0;bool removeUnderLock=true,lockedRemove=true;
    std::map<uint64_t,uint64_t> agentOf;std::atomic<int> slow{0};std::thread::id slowThread;std::atomic<int> entered{0};std::atomic<bool> letGo{false};   // the slow thread stays inside until it is let go
    uint64_t copyNode=0;
    Game(){
        mem.put<uint64_t>(Image+stim::ManagerGlobal,Mgr);mem.put<uint64_t>(Mgr+stim::LiveOff,0);mem.put<uint64_t>(Mgr+stim::ThreadSafeOff,0);
        mem.put<float>(Res+stim::ResourceLife,-1.0f);
        mem.put<uint64_t>(E1+stim::EntityAgent,A1);mem.put<uint64_t>(E2+stim::EntityAgent,A2);agentOf[A1]=E1;agentOf[A2]=E2;
        calls.read=[this](uint64_t a,void* o,size_t n){return mem.read(a,o,n);};
        calls.write=[this](uint64_t a,const void* p,size_t n){mem.put_bytes(a,p,n);return true;};
        calls.store32=[this](uint64_t a,uint32_t v){
            if(slow.load()&&std::this_thread::get_id()==slowThread){entered=1;slow=0;for(int i=0;i<10000&&!letGo.load();++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            mem.put<uint32_t>(a,v);return true;};
        calls.cas64=[this](uint64_t a,uint64_t want,uint64_t to){if(mem.get<uint64_t>(a)!=want)return false;mem.put<uint64_t>(a,to);return true;};
        calls.create=[this](uint64_t mgr,uint64_t res,const double* place,const float* vel,uint64_t agent)->uint64_t{
            if(lockDepth==0)removeUnderLock=false;
            if(created>=cap)return 0;
            const uint64_t node=Pool+0x100ULL*created++;mem.zero(node,0xd0);
            mem.put<uint64_t>(node+stim::SRes,res);mem.put<uint64_t>(node+stim::SAgent,agent);
            for(uint64_t o:{stim::SPlace0,stim::SPlace1,stim::SPlace2})mem.put_bytes(node+o,place,24);
            mem.put_bytes(node+stim::SVel,vel,16);mem.put<uint32_t>(node+stim::SId,stim::NoActor);mem.put<float>(node+stim::SMul,1.0f);
            const uint64_t head=mem.get<uint64_t>(mgr+stim::LiveOff);mem.put<uint64_t>(node+stim::SNext,head);if(head)mem.put<uint64_t>(head+0xc0,node);
            mem.put<uint64_t>(mgr+stim::LiveOff,node);return node;};
        calls.remove=[this](uint64_t mgr,uint64_t s){
            // The game's own rules: an off node stays, a node without a resource stays.
            if(lockDepth==0)lockedRemove=false;
            if(mem.get<uint8_t>(s+stim::SOff)!=0||!mem.get<uint64_t>(s+stim::SRes))return true;
            ++removes;uint64_t prev=mem.get<uint64_t>(s+0xc0),next=mem.get<uint64_t>(s+stim::SNext);
            if(prev)mem.put<uint64_t>(prev+stim::SNext,next);else mem.put<uint64_t>(mgr+stim::LiveOff,next);
            if(next)mem.put<uint64_t>(next+0xc0,prev);
            mem.zero(s,0xd0);return true;};
        calls.lock=[this](uint64_t,bool enter){if(enter){++lockDepth;++locks;}else{if(lockDepth)--lockDepth;}return true;};
        calls.resource=[](uint64_t porter){return porter==Porter?Res:0;};
        calls.localId=[](uint32_t& id){id=0;return true;};
        calls.agentEntity=[this](uint64_t a){auto it=agentOf.find(a);return it==agentOf.end()?uint64_t(0):it->second;};
    }
    bool live(uint64_t node){uint64_t s=mem.get<uint64_t>(Mgr+stim::LiveOff);for(int i=0;s&&i<1000;++i){if(s==node)return true;s=mem.get<uint64_t>(s+stim::SNext);}return false;}
    uint64_t node(unsigned i){return Pool+0x100ULL*i;}
    std::vector<uint64_t> liveNodes(){std::vector<uint64_t> v;uint64_t s=mem.get<uint64_t>(Mgr+stim::LiveOff);for(int i=0;s&&i<1000;++i){v.push_back(s);s=mem.get<uint64_t>(s+stim::SNext);}return v;}
};
std::array<float,4> v0{0,0,0,0};
void stimuli(){
    {Game g;stim::Stimuli s(g.calls,Image);
     CHECK(s.place(7,E1,Porter,{10,20,30},{1,2,3,0},0.6f,0).empty());
     const uint64_t n=g.node(0);
     CHECK(g.created==1&&g.live(n)&&s.holds(7)&&s.count()==1&&s.counters().made==1);
     CHECK(g.mem.get<uint64_t>(n+stim::SAgent)==A1&&g.mem.get<uint64_t>(n+stim::SRes)==Res&&g.mem.get<uint32_t>(n+stim::SId)==0&&g.mem.get<float>(n+stim::SMul)==0.6f);   // the local id: the node is a player's
     for(uint64_t o:{stim::SPlace0,stim::SPlace1,stim::SPlace2})CHECK(g.mem.get<double>(n+o)==10&&g.mem.get<double>(n+o+8)==20&&g.mem.get<double>(n+o+16)==30);
     CHECK(g.mem.get<float>(n+stim::SVel+8)==3.f);
     CHECK(g.removeUnderLock&&g.lockDepth==0);   // the create ran under the pool lock, which is let go
     CHECK(s.ownerOfAgent(A1)==7&&s.ownerOfAgent(A2)==0&&s.ownerOfAgent(0)==0&&s.anyPublished());
     // An update writes the place (all three copies), the velocity and the multiplier; no second node.
     CHECK(s.place(7,E1,Porter,{11,21,31},{4,5,6,0},1.0f,1).empty());
     CHECK(g.created==1&&g.mem.get<double>(n+stim::SPlace2)==11&&g.mem.get<double>(n+stim::SPlace0+8)==21&&g.mem.get<float>(n+stim::SVel)==4.f&&g.mem.get<float>(n+stim::SMul)==1.0f&&s.counters().updated==1);
     // A second body: a node of its own.
     CHECK(s.place(8,E2,Porter,{0,0,0},v0,1.0f,1).empty()&&g.created==2&&s.ownerOfAgent(A2)==8&&s.count()==2);
     // Release: step 1 now (invisible, agent cleared), the remove two ticks later.
     s.release(7,10);
     CHECK(g.live(n)&&g.mem.get<uint64_t>(n+stim::SAgent)==0&&g.mem.get<uint32_t>(n+stim::SId)==stim::NoActor&&g.mem.get<float>(n+stim::SMul)==0.f&&g.mem.get<uint8_t>(n+stim::SOff)==1);
     CHECK(s.ownerOfAgent(A1)==0&&s.holds(7)&&g.removes==0);
     s.tick(11);CHECK(g.live(n)&&g.removes==0);   // not yet
     s.tick(12);CHECK(!g.live(n)&&g.removes==1&&!s.holds(7)&&s.counters().removed==1&&g.lockedRemove);
     CHECK(s.holds(8)&&g.live(g.node(1)));   // the other body's node is untouched
     // The place of a parked body is refused until it is gone.
     s.release(8,20);CHECK(s.place(8,E2,Porter,{0,0,0},v0,1.0f,20)=="being released");
     s.releaseAll(30,true);CHECK(!g.live(g.node(1))&&s.count()==0);}
    // Refusals make nothing.
    {Game g;stim::Stimuli s(g.calls,Image);
     CHECK(!s.place(7,E1,0,{0,0,0},v0,1,0).empty()&&g.created==0);                 // no resource
     g.mem.put<float>(Res+stim::ResourceLife,5.0f);CHECK(!s.place(7,E1,Porter,{0,0,0},v0,1,0).empty()&&g.created==0);   // a resource that does not last for ever: the game's remove would never take the node
     g.mem.put<float>(Res+stim::ResourceLife,-1.0f);
     CHECK(!s.place(7,0,Porter,{0,0,0},v0,1,0).empty()&&!s.place(0,E1,Porter,{0,0,0},v0,1,0).empty()&&!s.place(7,E1,Porter,{NAN,0,0},v0,1,0).empty());
     g.agentOf[A1]=E2;CHECK(!s.place(7,E1,Porter,{0,0,0},v0,1,0).empty()&&g.created==0);g.agentOf[A1]=E1;   // the agent does not name the body
     g.mem.put<uint64_t>(E1+stim::EntityAgent,0);CHECK(!s.place(7,E1,Porter,{0,0,0},v0,1,0).empty());g.mem.put<uint64_t>(E1+stim::EntityAgent,A1);
     g.cap=0;CHECK(!s.place(7,E1,Porter,{0,0,0},v0,1,0).empty()&&!s.holds(7)&&s.counters().refused>=1);g.cap=100;   // the pool is full
     g.mem.put<uint64_t>(Image+stim::ManagerGlobal,0);CHECK(s.place(7,E1,Porter,{0,0,0},v0,1,0)=="no AI manager");g.mem.put<uint64_t>(Image+stim::ManagerGlobal,Mgr);
     CHECK(g.created==0&&s.count()==0);
     for(uint64_t i=1;i<=stim::Stimuli::Slots;++i){g.mem.put<uint64_t>(0x50100000ULL+i*0x1000+stim::EntityAgent,0x51100000ULL+i*0x1000);g.agentOf[0x51100000ULL+i*0x1000]=0x50100000ULL+i*0x1000;
         CHECK(s.place(100+i,0x50100000ULL+i*0x1000,Porter,{0,0,0},v0,1,0).empty());}
     CHECK(s.place(7,E1,Porter,{0,0,0},v0,1,0)=="no free slot");}
    // The body changes: its node is released and a new one made for the new body.
    {Game g;stim::Stimuli s(g.calls,Image);s.place(7,E1,Porter,{0,0,0},v0,1,0);
     CHECK(!s.place(7,E2,Porter,{0,0,0},v0,1,1).empty()&&g.mem.get<uint64_t>(g.node(0)+stim::SAgent)==0);
     s.tick(3);CHECK(!g.live(g.node(0)));CHECK(s.place(7,E2,Porter,{0,0,0},v0,1,4).empty()&&s.ownerOfAgent(A2)==7);}
    // The AI manager changed (a new world): the node went with the old one, nothing is removed.
    {Game g;stim::Stimuli s(g.calls,Image);s.place(7,E1,Porter,{0,0,0},v0,1,0);
     g.mem.put<uint64_t>(Image+stim::ManagerGlobal,Mgr+0x100000);g.mem.put<uint64_t>(Mgr+0x100000+stim::LiveOff,0);
     CHECK(s.place(7,E1,Porter,{0,0,0},v0,1,1)=="the AI manager changed"&&!s.holds(7));}
    // A node that is gone (the game freed it) is lost, not updated or removed.
    {Game g;stim::Stimuli s(g.calls,Image);s.place(7,E1,Porter,{0,0,0},v0,1,0);
     g.mem.put<uint64_t>(Mgr+stim::LiveOff,0);   // the list no longer holds it
     CHECK(s.place(7,E1,Porter,{0,0,0},v0,1,1)=="no longer ours"&&!s.holds(7)&&s.counters().lost==1&&s.ownerOfAgent(A1)==0);}
    // A node another wrote over (the agent is not ours) is not ours: never touched again.
    {Game g;stim::Stimuli s(g.calls,Image);s.place(7,E1,Porter,{0,0,0},v0,1,0);
     g.mem.put<uint64_t>(g.node(0)+stim::SAgent,SamAgent);
     CHECK(s.place(7,E1,Porter,{5,5,5},v0,1,1)=="no longer ours"&&g.mem.get<double>(g.node(0)+stim::SPlace2)==0);}
    // The destroy guard: the game is about to free the body; the node is made invisible at once, from any thread, and removed later.
    {Game g;stim::Stimuli s(g.calls,Image);s.place(7,E1,Porter,{1,2,3},v0,1,0);s.place(8,E2,Porter,{1,2,3},v0,1,0);
     const uint64_t n=g.node(0);
     g.copyNode=0x60000000ULL;g.mem.zero(g.copyNode,0xd0);g.mem.put<uint64_t>(g.copyNode+stim::SAgent,A1);g.mem.put<uint64_t>(g.copyNode+stim::SRes,Res);g.mem.put<uint32_t>(g.copyNode+stim::SId,0);g.mem.put<float>(g.copyNode+stim::SMul,1.f);
     g.mem.put<uint64_t>(Mgr+stim::ThreadSafeOff,g.copyNode);   // the thread-safe copy the sensor reads
     s.removing(E1);
     CHECK(g.mem.get<float>(n+stim::SMul)==0.f&&g.mem.get<uint32_t>(n+stim::SId)==stim::NoActor&&g.mem.get<uint64_t>(n+stim::SAgent)==0&&g.mem.get<uint8_t>(n+stim::SOff)==1);
     CHECK(g.mem.get<float>(g.copyNode+stim::SMul)==0.f&&g.mem.get<uint32_t>(g.copyNode+stim::SId)==stim::NoActor&&g.mem.get<uint64_t>(g.copyNode+stim::SAgent)==A1);   // the copy: invisible, its agent kept
     CHECK(g.mem.get<float>(g.node(1)+stim::SMul)==1.f&&g.mem.get<uint64_t>(g.node(1)+stim::SAgent)==A2&&s.counters().guarded==1);   // the other body's node is not touched
     s.removing(0);s.removing(0x1234);CHECK(s.counters().guarded==1);
     // The next update sees a parked node: nothing is written to it, and it is removed two ticks on.
     CHECK(s.place(7,E1,Porter,{9,9,9},v0,1,5)=="parked by the destroy guard"&&g.mem.get<double>(n+stim::SPlace2)==1);
     CHECK(s.place(7,E1,Porter,{9,9,9},v0,1,5)=="being released");
     s.tick(6);CHECK(g.live(n));s.tick(7);CHECK(!g.live(n)&&!s.holds(7));}
    // The guard races a removal: while it still writes, the node stays; once it is done, it goes.
    {Game g;stim::Stimuli s(g.calls,Image);s.place(7,E1,Porter,{1,2,3},v0,1,0);const uint64_t n=g.node(0);
     g.slowThread=std::thread::id();
     std::thread t([&]{g.slowThread=std::this_thread::get_id();g.slow=1;s.removing(E1);});
     for(int i=0;i<2000&&!g.entered.load();++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));
     CHECK(g.entered.load()==1);
     s.release(7,10);   // unpublished while the guard is still inside
     s.tick(12);CHECK(g.live(n)&&g.removes==0);   // the guard is busy: no remove
     g.letGo=true;t.join();
     s.tick(13);CHECK(!g.live(n)&&g.removes==1);}
    // A node whose step 1 was undone (the agent back) is still ours: step 1 again, never a remove.
    {Game g;stim::Stimuli s(g.calls,Image);s.place(7,E1,Porter,{1,2,3},v0,1,0);const uint64_t n=g.node(0);
     s.release(7,10);g.mem.put<uint64_t>(n+stim::SAgent,A1);g.mem.put<uint8_t>(n+stim::SOff,0);g.mem.put<float>(n+stim::SMul,1.f);g.mem.put<uint32_t>(n+stim::SId,0);
     s.tick(12);CHECK(g.live(n)&&g.removes==0&&g.mem.get<uint64_t>(n+stim::SAgent)==0&&g.mem.get<float>(n+stim::SMul)==0.f);
     s.tick(14);CHECK(!g.live(n)&&g.removes==1);}
    // A node that another took over (a different agent and resource) is never removed.
    {Game g;stim::Stimuli s(g.calls,Image);s.place(7,E1,Porter,{1,2,3},v0,1,0);const uint64_t n=g.node(0);
     s.release(7,10);g.mem.put<uint64_t>(n+stim::SAgent,SamAgent);g.mem.put<uint64_t>(n+stim::SRes,Res+0x1000);
     s.tick(12);CHECK(g.live(n)&&g.removes==0&&!s.holds(7));}
    // A node that left the list by itself finishes the release without a remove.
    {Game g;stim::Stimuli s(g.calls,Image);s.place(7,E1,Porter,{1,2,3},v0,1,0);
     s.release(7,10);g.mem.put<uint64_t>(Mgr+stim::LiveOff,0);s.tick(12);CHECK(!s.holds(7)&&g.removes==0);}
    // A remove the game did nothing with leaves the node parked (off byte back to 1) to be tried again.
    {Game g;stim::Stimuli s(g.calls,Image);s.place(7,E1,Porter,{1,2,3},v0,1,0);const uint64_t n=g.node(0);
     g.mem.put<uint64_t>(n+0x1000,0);auto realRemove=g.calls.remove;g.calls.remove=[](uint64_t,uint64_t){return true;};
     stim::Stimuli t(g.calls,Image);(void)realRemove;
     t.place(8,E2,Porter,{1,2,3},v0,1,0);t.release(8,10);t.tick(12);CHECK(t.holds(8)&&g.mem.get<uint8_t>(g.node(1)+stim::SOff)==1);}
}
void binding(){
    // The Xbox build: its own bytes for the two recompiled functions (the others' bytes are the same there); the pinned bytes refuse.
    CHECK(mod::xboxpins::problems(stim::pinTable()).empty());CHECK(mod::xboxpins::withXbox(stim::pinTable())==2);
    {static const mod::image::Run runs[]={{0x1000,0x1000,0x7ff0000}};static const mod::image::Map xmap{"xbox","00",runs,1};
     auto xfill=[&](testsup::Memory& m,bool xbytes){
        m.put_bytes(Image+stim::Create,stim::CreatePin,sizeof stim::CreatePin);m.put_bytes(Image+stim::Remove,stim::RemovePin,sizeof stim::RemovePin);
        m.put_bytes(Image+stim::RemoveEntityNow,stim::RemoveEntityPin,sizeof stim::RemoveEntityPin);
        if(xbytes){uint8_t a[16],b[17];for(int i=0;i<16;++i)a[i]=uint8_t(stim::RefGetXboxPin[i]);for(int i=0;i<17;++i)b[i]=uint8_t(stim::SensorResultsXboxPin[i]);
            m.put_bytes(Image+stim::RefGet,a,16);m.put_bytes(Image+stim::ProcessSensorResults,b,17);}
        else{m.put_bytes(Image+stim::RefGet,stim::RefGetPin,sizeof stim::RefGetPin);m.put_bytes(Image+stim::ProcessSensorResults,stim::SensorResultsPin,sizeof stim::SensorResultsPin);}};
     auto xs=[&](testsup::Memory& m){mod::discovery::Sampler s(m.reader(),mod::image::Base(Image,&xmap));s.sections.push_back({Image,0x3b00000,true});return s;};
     {testsup::Memory m;xfill(m,true);auto s=xs(m);Game g;bool threw=false;try{stim::bind(s,g.calls);}catch(const std::exception&){threw=true;}CHECK(!threw);}
     {testsup::Memory m;xfill(m,false);auto s=xs(m);Game g;bool threw=false;try{stim::bind(s,g.calls);}catch(const std::exception&){threw=true;}CHECK(threw);}   // the pinned bytes on the Xbox build
     for(const uint64_t at:{stim::RefGet,stim::ProcessSensorResults}){testsup::Memory m;xfill(m,true);m.put<uint8_t>(Image+at+3,0xcc);auto s=xs(m);Game g;bool threw=false;try{stim::bind(s,g.calls);}catch(const std::exception&){threw=true;}CHECK(threw);}}
    const uint64_t pins[][2]={{stim::Create,0},{stim::Remove,1},{stim::RefGet,2},{stim::RemoveEntityNow,3},{stim::ProcessSensorResults,4}};
    auto fill=[&](testsup::Memory& m){
        m.put_bytes(Image+stim::Create,stim::CreatePin,sizeof stim::CreatePin);m.put_bytes(Image+stim::Remove,stim::RemovePin,sizeof stim::RemovePin);
        m.put_bytes(Image+stim::RefGet,stim::RefGetPin,sizeof stim::RefGetPin);m.put_bytes(Image+stim::RemoveEntityNow,stim::RemoveEntityPin,sizeof stim::RemoveEntityPin);
        m.put_bytes(Image+stim::ProcessSensorResults,stim::SensorResultsPin,sizeof stim::SensorResultsPin);};
    auto sampler=[&](testsup::Memory& m){mod::discovery::Sampler s(m.reader(),Image);s.sections.push_back({Image,0x3b00000,true});return s;};
    {testsup::Memory m;fill(m);auto s=sampler(m);Game g;bool threw=false;try{auto c=stim::bind(s,g.calls);CHECK(bool(c.create));}catch(const std::exception&){threw=true;}CHECK(!threw);}
    for(const auto& p:pins){
        testsup::Memory m;fill(m);m.put<uint8_t>(Image+p[0]+3,0xcc);auto s=sampler(m);Game g;bool threw=false;
        try{stim::bind(s,g.calls);}catch(const std::exception&){threw=true;}
        CHECK(threw);}   // every pinned function is checked
    {testsup::Memory m;fill(m);auto s=sampler(m);s.sections.clear();Game g;bool threw=false;try{stim::bind(s,g.calls);}catch(const std::exception&){threw=true;}CHECK(threw);}   // not in executable code
#ifndef _WIN32
    {testsup::Memory m;fill(m);auto s=sampler(m);bool threw=false;try{stim::native(s);}catch(const std::exception&){threw=true;}CHECK(threw);
     bool t2=false;try{Game g;stim::Stimuli st(g.calls,Image);hook::install(s,st,nullptr);}catch(const std::exception&){t2=true;}CHECK(t2&&!hook::installed());}
#endif
}
// ---- The sensor result's bucket ---------------------------------------------------------------------------------------
constexpr uint64_t N=0x60000000ULL,Arr=0x60001000ULL,Bk2=0x60002000ULL,Bk1=0x60003000ULL,Recs=0x60004000ULL,GameStim=0x70000000ULL,GameAgent=0x71000000ULL;
struct Sense {
    Game g;stim::Stimuli s;Sensor sensor;
    Sense():s(g.calls,Image),sensor(s,g.calls){
        g.mem.put<int32_t>(N+mod::perceive::NoticeStoreChannels,2);g.mem.put<uint64_t>(N+mod::perceive::NoticeStoreChannelList,Arr);
        g.mem.put<uint64_t>(Arr,Bk2);g.mem.put<uint64_t>(Arr+8,Bk1);
        g.mem.put<uint32_t>(Bk2,2);g.mem.put<int32_t>(Bk2+8,0);g.mem.put<uint32_t>(Bk1,1);g.mem.put<uint64_t>(Bk1+0x10,Recs);
        g.mem.zero(GameStim,0xd0);g.mem.put<uint64_t>(GameStim+stim::SAgent,GameAgent);g.mem.put<uint32_t>(GameStim+stim::SId,stim::NoActor);}
    void records(const std::vector<std::pair<uint64_t,float>>& rs){
        g.mem.put<int32_t>(Bk1+8,int32_t(rs.size()));
        for(size_t i=0;i<rs.size();++i){g.mem.zero(Recs+0x40*i,0x40);g.mem.put<uint64_t>(Recs+0x40*i,rs[i].first);g.mem.put<float>(Recs+0x40*i+0x20,rs[i].second);}}
    uint64_t first(){return g.mem.get<uint64_t>(Recs);}
    int32_t count(){return g.mem.get<int32_t>(Bk1+8);}
};
void sensor(){
    const uint64_t S=100;
    // The player channel is found once per enemy and looked at first after that; when it is another channel now it is searched for again.
    {Sense x;x.s.place(7,E1,Porter,{0,0,0},v0,1,0);x.sensor.publish(S,true,{{7,true,false}});x.records({});
     const unsigned a=x.g.mem.reads;x.sensor.process(N,1000);const unsigned first=x.g.mem.reads-a;
     x.sensor.process(N,1100);CHECK(x.g.mem.reads-a-first+2==first&&x.sensor.counters().emptyPlayerChannel==2);
     x.g.mem.put<uint32_t>(Bk1,2);x.g.mem.put<uint32_t>(Bk2,1);x.g.mem.put<uint64_t>(Bk2+0x10,Recs);   // the two changed places
     x.sensor.process(N,1200);CHECK(x.sensor.counters().emptyPlayerChannel==3&&x.sensor.counters().noPlayerChannel==0);
     x.records({{GameStim,5.f}});x.sensor.process(N,1300);CHECK(x.sensor.counters().emptyPlayerChannel==4);}   // the old place's records are not the player's any more
    // Nothing published: the bucket is not even read.
    {Sense x;x.records({{GameStim,20.f}});x.sensor.publish(S,true,{{7,true,false}});const unsigned r=x.g.mem.reads;
     CHECK(x.sensor.process(N,1000)==Sensor::Did::Nothing&&x.g.mem.reads==r&&x.first()==GameStim);}
    // The nearer body's record goes to the front; the game's own is attributed to this game's porter.
    {Sense x;x.s.place(7,E1,Porter,{0,0,0},v0,1,0);const uint64_t n=x.g.node(0);
     x.sensor.publish(S,true,{{7,true,false}});
     x.records({{GameStim,50.f},{n,10.f}});
     CHECK(x.sensor.process(N,1000)==Sensor::Did::Swapped&&x.first()==n&&x.g.mem.get<uint64_t>(Recs+0x40)==GameStim&&x.g.mem.get<float>(Recs+0x20)==10.f&&x.g.mem.get<float>(Recs+0x40+0x20)==50.f);   // the whole 64 bytes moved
     CHECK(x.sensor.current(N)==7);
     // The channel as the call read it (before the swap): the game's own record first, then the body's; the raw id shows which
     // GameActorID the stimulus carried (the game's own 0x1FFFFF, our body's local player id 0 here).
     const auto k0=x.sensor.counters();
     CHECK(k0.lastCount==2&&k0.lastSelf==S&&k0.lastOwners[0]==S&&k0.lastOwners[1]==7&&k0.lastMetres[0]==50.f&&k0.lastMetres[1]==10.f
           &&k0.lastStimIds[0]==stim::NoActor&&k0.lastStimIds[1]==0);
     // Next call: the game rebuilt the bucket in its order; the body is picked again (sticky) and brought to the front.
     x.records({{GameStim,5.f},{n,40.f}});CHECK(x.sensor.process(N,1100)==Sensor::Did::Swapped&&x.first()==n);   // held 100 ms: the porter 35 m nearer does not take it yet
     x.records({{GameStim,5.f},{n,40.f}});CHECK(x.sensor.process(N,1000+authority::MinKeepMs)==Sensor::Did::Nothing&&x.first()==GameStim&&x.sensor.current(N)==S);   // now the porter is the nearer: his record is first already
     CHECK(x.sensor.counters().swapped==2&&x.sensor.counters().changes==2&&x.sensor.counters().picks==3);}
    // A blow of the body's player on the enemies this game runs (the view's hitAt, threat) moves the pick to him though the porter is nearer, once the pick was held MinHoldMs.
    {Sense x;x.s.place(7,E1,Porter,{0,0,0},v0,1,0);const uint64_t n=x.g.node(0);
     x.sensor.publish(S,true,{{7,true,false}});
     x.records({{GameStim,5.f},{n,40.f}});CHECK(x.sensor.process(N,1000)==Sensor::Did::Nothing&&x.sensor.current(N)==S);   // no blow: the nearer porter
     View hit{7,true,false,2,1900};x.sensor.publish(S,true,{hit});
     x.records({{GameStim,5.f},{n,40.f}});CHECK(x.sensor.process(N,1500)==Sensor::Did::Nothing&&x.sensor.current(N)==S);   // held 500 ms: a blow does not move it yet
     x.records({{GameStim,5.f},{n,40.f}});CHECK(x.sensor.process(N,1000+MinHoldMs)==Sensor::Did::Swapped&&x.first()==n&&x.sensor.current(N)==7);
     Sense y;y.s.place(7,E1,Porter,{0,0,0},v0,1,0);const uint64_t m=y.g.node(0);y.sensor.publish(S,true,{View{7,true,false,2,1000}});   // a blow long ago does not count
     y.records({{GameStim,5.f},{m,40.f}});CHECK(y.sensor.process(N,10000)==Sensor::Did::Nothing);y.records({{GameStim,5.f},{m,40.f}});CHECK(y.sensor.process(N,12000)==Sensor::Did::Nothing&&y.sensor.current(N)==S);}
    // The body is not seen this call but was a moment ago: the bucket is held back; later it is released again.
    {Sense x;x.s.place(7,E1,Porter,{0,0,0},v0,1,0);const uint64_t n=x.g.node(0);x.sensor.publish(S,true,{{7,true,false}});
     x.records({{GameStim,50.f},{n,10.f}});x.sensor.process(N,1000);
     x.records({{GameStim,50.f}});CHECK(x.sensor.process(N,1200)==Sensor::Did::Cleared&&x.count()==0);
     x.records({{GameStim,50.f}});CHECK(x.sensor.process(N,1000+FreshMs+1)==Sensor::Did::Nothing&&x.count()==1);}   // gone: the game's own order
    // A blocked player (a cutscene, a safe zone) is never first, and an empty bucket is left when only he is in it.
    {Sense x;x.s.place(7,E1,Porter,{0,0,0},v0,1,0);const uint64_t n=x.g.node(0);x.sensor.publish(S,true,{{7,true,true}});
     x.records({{n,10.f},{GameStim,50.f}});CHECK(x.sensor.process(N,1000)==Sensor::Did::Swapped&&x.first()==GameStim);
     x.records({{n,10.f}});CHECK(x.sensor.process(N,1100)==Sensor::Did::Cleared&&x.count()==0);}
    // A body that is not able is not picked.
    {Sense x;x.s.place(7,E1,Porter,{0,0,0},v0,1,0);const uint64_t n=x.g.node(0);x.sensor.publish(S,true,{{7,false,false}});
     x.records({{GameStim,50.f},{n,10.f}});x.sensor.process(N,1000);CHECK(x.sensor.current(N)==S&&x.first()==GameStim);}
    // A body this game was not told about is blocked.
    {Sense x;x.s.place(7,E1,Porter,{0,0,0},v0,1,0);const uint64_t n=x.g.node(0);x.sensor.publish(S,true,{});
     x.records({{n,10.f},{GameStim,50.f}});CHECK(x.sensor.process(N,1000)==Sensor::Did::Swapped&&x.first()==GameStim);}
    // Our porter not able (down): the body is the target.
    {Sense x;x.s.place(7,E1,Porter,{0,0,0},v0,1,0);const uint64_t n=x.g.node(0);x.sensor.publish(S,false,{{7,true,false}});
     x.records({{GameStim,5.f},{n,30.f}});x.sensor.process(N,1000);CHECK(x.sensor.current(N)==7&&x.first()==n);}
    // Unreadable memory: the call does nothing and says so; an unreadable record is the porter's.
    {Sense x;x.s.place(7,E1,Porter,{0,0,0},v0,1,0);const uint64_t n=x.g.node(0);x.sensor.publish(S,true,{{7,true,false}});
     x.records({{GameStim,50.f},{n,10.f}});x.g.mem.deny(N+mod::perceive::NoticeStoreChannels,4);
     CHECK(x.sensor.process(N,1000)==Sensor::Did::Fault&&x.first()==GameStim&&x.sensor.counters().faults==1);}
    {Sense x;x.s.place(7,E1,Porter,{0,0,0},v0,1,0);const uint64_t n=x.g.node(0);x.sensor.publish(S,true,{{7,true,false}});
     x.records({{0x7777000ULL,50.f},{n,10.f}});   // a record whose stimulus does not read: the porter's
     CHECK(x.sensor.process(N,1000)==Sensor::Did::Swapped&&x.first()==n&&x.sensor.counters().unknownRecords==1);}
    // No bucket of the player channel, or an empty one, or this game's player unknown: nothing.
    {Sense x;x.s.place(7,E1,Porter,{0,0,0},v0,1,0);x.sensor.publish(S,true,{{7,true,false}});x.records({});CHECK(x.sensor.process(N,1000)==Sensor::Did::Nothing);
     x.g.mem.put<uint32_t>(Bk1,5);x.records({{GameStim,5.f}});CHECK(x.sensor.process(N,1100)==Sensor::Did::Nothing);
     Sense y;y.s.place(7,E1,Porter,{0,0,0},v0,1,0);y.records({{GameStim,5.f}});CHECK(y.sensor.process(N,1000)==Sensor::Did::Nothing);}   // nothing published by the game thread yet
    // After the stimulus is released, no record is attributed to the body any more.
    {Sense x;x.s.place(7,E1,Porter,{0,0,0},v0,1,0);x.sensor.publish(S,true,{{7,true,false}});x.s.release(7,5);CHECK(!x.s.anyPublished());
     x.records({{GameStim,50.f}});CHECK(x.sensor.process(N,1000)==Sensor::Did::Nothing);}
    // More than BucketMax records are read up to the cap only.
    {Sense x;x.s.place(7,E1,Porter,{0,0,0},v0,1,0);x.sensor.publish(S,true,{{7,true,false}});std::vector<std::pair<uint64_t,float>> rs;
     for(int i=0;i<20;++i){rs.push_back({GameStim,60.f});}
     x.records(rs);x.sensor.process(N,1000);CHECK(x.count()==20);}
    {Sense x;x.sensor.publish(S,true,{});x.sensor.clear();CHECK(x.sensor.current(N)==0);}
    // Whom the enemies of the world leave alone (a job's rule): this game's porter alone in the bucket is not noticed, also with nobody else's body about.
    {Sense x;x.sensor.publish(S,true,{});x.records({{GameStim,5.f}});CHECK(x.sensor.process(N,1000)==Sensor::Did::Nothing&&x.count()==1);
     x.sensor.leaveAlone({S},{});CHECK(x.sensor.leaves()&&x.sensor.process(N,1100)==Sensor::Did::Cleared&&x.count()==0&&x.sensor.counters().leftAlone==1);
     x.records({{GameStim,5.f}});x.sensor.leaveAlone({S},{N});CHECK(x.sensor.process(N,1200)!=Sensor::Did::Cleared&&x.count()==1);   // an enemy of the job notices everybody
     x.sensor.leaveAlone({},{});CHECK(!x.sensor.leaves()&&x.sensor.process(N,1300)==Sensor::Did::Nothing&&x.count()==1);}
    // Another player whom nothing protects is noticed instead of him, whoever is nearer; and he instead of another who is left alone.
    {Sense x;x.s.place(7,E1,Porter,{0,0,0},v0,1,0);const uint64_t n=x.g.node(0);x.sensor.publish(S,true,{{7,true,false}});x.sensor.leaveAlone({S},{});
     x.records({{GameStim,3.f},{n,60.f}});CHECK(x.sensor.process(N,1000)==Sensor::Did::Swapped&&x.first()==n&&x.count()==2);
     x.sensor.leaveAlone({7},{});x.records({{n,3.f},{GameStim,60.f}});CHECK(x.sensor.process(N,9000)==Sensor::Did::Swapped&&x.first()==GameStim);
     x.sensor.leaveAlone({S,7},{});x.records({{n,3.f},{GameStim,60.f}});CHECK(x.sensor.process(N,17000)==Sensor::Did::Cleared&&x.count()==0);
     x.sensor.clear();CHECK(!x.sensor.leaves());}
}
}
int main(){
    eligibility();tracker();motion();picking();buckets();stimuli();binding();sensor();
    CHECK(maySettle({})&&maySettle({{3,true},{251,false}})&&!maySettle({{3,true},{249,false}})&&!maySettle({{std::nan(""),false}}));
    if(failures){std::fprintf(stderr,"%u failure(s)\n",failures);return 1;}
    std::puts("perceive oracle ok");
    return 0;
}
