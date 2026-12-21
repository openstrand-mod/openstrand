// The life of a character body on another player (charbody.h) against a fake game: begin, poll, the load clock that
// ignores stopped time, validation, the collision switch, placement, hiding, removal with the teardown the spawner needs in
// every state, the failure ladder, the world change, and the fall back to the Sam body (a failed or refused body never
// leaves a player without one). The game side is a fake that counts every call and owns every spawner it hands out.
//
// The lifecycle follows Stranded Together (TrollTaylor/stranded-together@781ee2a, native/mod/real_body.cpp BeginByPathGuid,
// Validate, Teardown); the numbers are the design's defaults (docs/design/character-choice.md 3.4, 3.9).
#define TEST_LABEL "charbody"
#include "charbody.h"
#include "../common/test_support.h"
#include <set>
using namespace mod;using namespace mod::charbody;
using entityspawn::Poll;using entityspawn::Teardown;using entityspawn::teardownPlan;
namespace {
constexpr uint8_t Fragile=16,Cliff=5,Sam=1;   // fragile_suit, cliff, sam (the table's ids)
// The fake game.
struct Game {
    struct Spawn {uint8_t id=0;bool loaded=false,realized=false,failed=false,alive=true,released=false;uint64_t entity=0;unsigned polls=0;};
    std::map<uint64_t,Spawn> spawns;uint64_t next=0x1000;
    unsigned loadPolls=1,begins=0,ends=0,forgets=0,collisionCalls=0,doubleReleases=0,placeCalls=0,polls=0;
    bool refuseBegin=false,failLoad=false,neverLoad=false;
    Facts good;Collision collision{true,0,false};
    std::vector<std::string> order;std::vector<Teardown> plans;std::vector<uint64_t> detached;
    puppet::Transform lastBegin;std::map<uint64_t,puppet::Transform> placed;std::map<uint64_t,bool> shown;
    double mb=1000;std::vector<std::string> log;
    Game(){good.read=good.guidMatches=good.controlledResource=good.skinnedModel=good.namesMatch=true;good.joints=77;good.layout=0xbe39c83f;
        good.handlers=2;good.physics=4;good.collisionFlag=true;}
    Api api(){
        Api a;
        a.begin=[this](const characters::Body& b,const puppet::Transform& at)->uint64_t{
            if(refuseBegin)return 0;
            ++begins;lastBegin=at;order.push_back("begin");
            const uint64_t t=next+=0x10;spawns[t].id=b.id;return t;};
        a.poll=[this](uint64_t t,uint64_t& e)->Poll{
            ++polls;auto& s=spawns.at(t);
            if(failLoad)return Poll::Failed;
            if(neverLoad)return Poll::Loading;
            if(++s.polls<loadPolls)return Poll::Loading;
            s.loaded=s.realized=true;s.entity=t+8;e=s.entity;return Poll::Ready;};
        a.inspect=[this](uint64_t,const characters::Body&){order.push_back("inspect");return good;};
        a.collisionOff=[this](uint64_t){++collisionCalls;order.push_back("collision");return collision;};
        a.place=[this](uint64_t e,const puppet::Transform& t){++placeCalls;placed[e]=t;order.push_back("place");};
        a.visible=[this](uint64_t e,bool on){shown[e]=on;order.push_back(on?"show":"hide");};
        a.alive=[this](uint64_t e){for(auto& [t,s]:spawns)if(s.entity==e)return s.alive;return false;};
        a.detach=[this](uint64_t e){order.push_back("detach");detached.push_back(e);};
        a.end=[this](uint64_t t,uint64_t e){
            ++ends;order.push_back("end");
            auto it=spawns.find(t);if(it==spawns.end())return;Spawn& s=it->second;
            if(s.released){++doubleReleases;return;}
            // What the native side does: the plan from what is known of the spawner, then our one reference let go.
            bool release=true;
            const Teardown plan=teardownPlan(s.realized,s.alive&&(e==0||e==s.entity),s.loaded,true,&release);
            plans.push_back(plan);if(release)s.released=true;};
        a.forgetWorld=[this]{++forgets;spawns.clear();};
        a.privateMb=[this]{return mb+=3.5;};
        return a;}
    unsigned outstanding() const {unsigned n=0;for(auto& [t,s]:spawns)n+=!s.released;return n;}
};
Want want(uint64_t player,uint8_t id,bool shown=true,double x=10){Want w;w.player=player;w.id=id;w.shown=shown;w.at.position={x,20,30};return w;}
struct Run {
    Game g;std::vector<std::string> log;characterrules::Settings settings;Bodies b;uint64_t now=0;uint64_t world=7;bool stopped=false,event=false;
    Run():b(g.api(),settings,[this](const std::string& s){log.push_back(s);}){}
    void tick(const std::vector<Want>& w,uint64_t dt=100){now+=dt;Context c;c.now=now;c.world=world;c.stopped=stopped;c.event=event;b.tick(c,w);}
    // Ticks of 100 ms for ms, with these wants.
    void run(const std::vector<Want>& w,uint64_t ms){for(uint64_t t=0;t<ms;t+=100)tick(w);}
    bool has(const std::string& part) const {for(auto& l:log)if(l.find(part)!=std::string::npos)return true;return false;}
    size_t count(const std::string& part) const {size_t n=0;for(auto& l:log)if(l.find(part)!=std::string::npos)++n;return n;}
    // Past the start-up quiet time with nobody wanted.
    void settle(){tick({});run({},QuietMs+200);}
};
}
int main(){
    // ---- the checks (judge) ----
    {
        Game g;
        CHECK(judge(g.good)==Refusal::Ok);
        auto bad=[&](auto change,Refusal want){Facts f=g.good;change(f);CHECK(judge(f)==want);};
        bad([](Facts& f){f.read=false;},Refusal::Unreadable);
        bad([](Facts& f){f.guidMatches=false;},Refusal::Guid);
        bad([](Facts& f){f.controlledResource=false;},Refusal::NotControlled);
        bad([](Facts& f){f.humanoid=true;},Refusal::Humanoid);
        bad([](Facts& f){f.controller=true;},Refusal::Controller);
        bad([](Facts& f){f.skinnedModel=false;},Refusal::NoModel);
        bad([](Facts& f){f.joints=76;},Refusal::Joints);
        bad([](Facts& f){f.joints=78;},Refusal::Joints);
        bad([](Facts& f){f.namesMatch=false;},Refusal::Names);
        CHECK(judge(g.good,Collision{true,0,false})==Refusal::Ok);
        CHECK(judge(g.good,Collision{true,2,false})==Refusal::Collision);   // a physics instance is left
        CHECK(judge(g.good,Collision{false,0,true})==Refusal::Collision);   // the flag is still set
        CHECK(judge(g.good,Collision{false,-1,false})==Refusal::Collision); // not read back
        for(Refusal r:{Refusal::Ok,Refusal::Unreadable,Refusal::Guid,Refusal::NotControlled,Refusal::Humanoid,Refusal::Controller,Refusal::NoModel,Refusal::Joints,Refusal::Names,Refusal::Collision})CHECK(refusalText(r)&&*refusalText(r));
    }
    // ---- the teardown plan in every state ----
    {
        bool rel=false;
        for(bool canRemove:{true,false}){
            CHECK(teardownPlan(true,true,true,canRemove,&rel)==(canRemove?Teardown::RemoveEntity:Teardown::Leak)&&rel==canRemove);
            CHECK(teardownPlan(true,false,true,canRemove,&rel)==Teardown::Nothing&&rel);                       // realized, the game took it: only our reference goes
            CHECK(teardownPlan(false,false,true,canRemove,&rel)==(canRemove?Teardown::RealizeAndRemove:Teardown::Leak)&&rel==canRemove);
            CHECK(teardownPlan(false,false,false,canRemove,&rel)==Teardown::Cancel&&rel);                      // still loading: cancelled
        }
    }
    // ---- one body, from the wish to the screen ----
    {
        Run r;r.settle();
        std::vector<Want> w{want(7,Fragile)};
        r.tick(w);
        CHECK(r.g.begins==1&&r.b.state(7)==State::Loading&&!r.b.samHidden(7));            // the Sam body stays while it loads
        CHECK(r.g.lastBegin.position[0]==10&&r.g.lastBegin.position[1]==20&&r.g.lastBegin.position[2]==30-SpawnBelowMetres);   // made 60 m under the player
        CHECK(r.has("CHARACTER begun fragile_suit for player 7"));
        r.tick(w);
        CHECK(r.b.state(7)==State::Live&&r.b.samHidden(7)&&r.b.live()==1);
        CHECK(r.has("CHARACTER spawned fragile_suit for player 7 in 100 ms"));
        CHECK(r.has("CHARACTER validation fragile_suit for player 7: ok"));
        CHECK(r.has("MsgModifyAnimatedPose handlers 2, physics instances 0, collision flag 0"));
        CHECK(r.has("private memory 1003.5 MB before, 1007.0 MB after (+3.5 MB)"));
        // The order: checked, collision off, then placed, then shown.
        auto at=[&](const char* s){for(size_t i=0;i<r.g.order.size();++i)if(r.g.order[i]==s)return int(i);return -1;};
        CHECK(at("inspect")>=0&&at("collision")>at("inspect")&&at("place")>at("collision")&&at("show")>at("place"));
        CHECK(r.g.collisionCalls==1);
        // Placed at the player's place every tick (unposed: nothing else is ever called).
        const uint64_t e=r.b.entity(7);CHECK(e&&r.g.shown[e]);
        w[0].at.position={11,22,33};r.tick(w);
        CHECK(r.g.placed[e].position[0]==11&&r.g.placed[e].position[2]==33);
        const unsigned places=r.g.placeCalls;r.tick(w);CHECK(r.g.placeCalls==places+1);
        CHECK(r.g.collisionCalls==1&&r.g.begins==1);
        // Between two ticks: only moved, and only while it is shown and the game still has it.
        {const auto steps=r.g.order.size();puppet::Transform there;there.position={50,60,70};
         CHECK(r.b.follow(7,there)&&r.g.placed[e].position[0]==50&&r.g.order.size()==steps+1&&!r.b.follow(8,there));
         w[0].shown=false;r.tick(w);there.position[0]=51;CHECK(!r.b.follow(7,there)&&r.g.placed[e].position[0]==50);
         w[0].shown=true;r.tick(w);CHECK(r.b.follow(7,there)&&r.g.placed[e].position[0]==51);
         for(auto& [t,sp]:r.g.spawns)sp.alive=false;
         there.position[0]=52;CHECK(!r.b.follow(7,there)&&r.g.placed[e].position[0]==51);
         for(auto& [t,sp]:r.g.spawns)sp.alive=true;}
        // Back to Sam: removed once, the Sam body is back at once.
        w[0].id=Sam;r.tick(w);
        CHECK(r.b.state(7)==State::None&&!r.b.samHidden(7)&&r.g.ends==1&&r.g.doubleReleases==0&&r.g.outstanding()==0);
        CHECK(r.g.plans.size()==1&&r.g.plans[0]==Teardown::RemoveEntity);
        CHECK(r.has("CHARACTER removed fragile_suit for player 7: the player is Sam again"));
    }
    // ---- the game is stopped, in an event, or has just been: nothing is begun ----
    {
        Run r;r.tick({});
        std::vector<Want> w{want(7,Fragile)};
        r.run(w,QuietMs-1000);CHECK(r.g.begins==0);                    // the quiet time after a new world
        r.run(w,1500);CHECK(r.g.begins==1);
        Run s;s.settle();s.stopped=true;s.run(w,2000);CHECK(s.g.begins==0&&s.g.polls==0);
        s.stopped=false;s.event=true;s.run(w,1000);CHECK(s.g.begins==0);
        s.event=false;s.run(w,QuietMs-1000);CHECK(s.g.begins==0);       // the quiet time starts again when the event ends
        s.run(w,1500);CHECK(s.g.begins==1);
    }
    // ---- one body a tick and one every SpawnGapMs ----
    {
        Run r;r.settle();
        std::vector<Want> w{want(7,Fragile),want(8,Cliff),want(9,Fragile)};
        r.tick(w);CHECK(r.g.begins==1);
        r.tick(w);CHECK(r.g.begins==1);r.tick(w);CHECK(r.g.begins==1);
        r.tick(w);CHECK(r.g.begins==2);                                  // 300 ms later
        r.run(w,400);CHECK(r.g.begins==3);
    }
    // ---- the load clock does not count time the game was stopped ----
    {
        Run r;r.g.neverLoad=true;r.settle();
        std::vector<Want> w{want(7,Fragile)};
        r.tick(w);CHECK(r.b.state(7)==State::Loading);
        r.run(w,10000);CHECK(r.b.state(7)==State::Loading);
        r.stopped=true;r.run(w,60000);                                   // a pause menu or a load: a minute
        CHECK(r.b.state(7)==State::Loading&&r.g.ends==0&&r.b.counters().timeouts==0);
        r.stopped=false;r.run(w,5000);CHECK(r.b.state(7)==State::Loading&&r.b.counters().timeouts==0);   // 15 s played
        r.run(w,6000);                                                   // past 20 s played
        CHECK(r.b.state(7)==State::None&&r.b.counters().timeouts==1&&!r.b.samHidden(7));
        CHECK(r.g.ends==1&&r.g.plans.size()==1&&r.g.plans[0]==Teardown::Cancel&&r.g.outstanding()==0);   // a load still running is cancelled
        CHECK(r.has("the load timed out")&&r.has("tried again later")&&r.has("the player stays Sam"));
    }
    // ---- a failed load: the player stays Sam, tried again by the ladder (60 s, then 120 s, ...) ----
    {
        Run r;r.g.failLoad=true;r.settle();
        std::vector<Want> w{want(7,Fragile)};
        r.tick(w);r.tick(w);
        CHECK(r.g.begins==1&&r.b.state(7)==State::None&&!r.b.samHidden(7)&&r.b.counters().failed==1);
        r.run(w,50000);CHECK(r.g.begins==1);                              // 60 s not over
        r.run(w,12000);CHECK(r.g.begins==2);
        r.run(w,100000);CHECK(r.g.begins==2);                             // 120 s for the second failure
        r.run(w,25000);CHECK(r.g.begins==3);
        CHECK(!r.b.samHidden(7));
        // Other characters are not held up by this one.
        r.g.failLoad=false;std::vector<Want> w2{want(7,Cliff)};r.run(w2,500);CHECK(r.b.state(7)==State::Live&&r.b.samHidden(7));
    }
    // ---- a failed begin (the game would not start the load) is a failure too ----
    {
        Run r;r.g.refuseBegin=true;r.settle();
        std::vector<Want> w{want(7,Fragile)};
        r.run(w,2000);CHECK(r.g.begins==0&&r.b.state(7)==State::None&&!r.b.samHidden(7)&&r.b.counters().failed==1);
        CHECK(r.has("the game would not start the load")&&r.g.ends==0);
    }
    // ---- validation: a body that cannot be used is removed, refused until a new world, the player stays Sam ----
    {
        auto refused=[&](auto change,const char* why){
            Run r;change(r.g);r.settle();
            std::vector<Want> w{want(7,Fragile)};
            r.run(w,500);
            CHECK(r.b.state(7)==State::None&&!r.b.samHidden(7));
            CHECK(r.g.ends==1&&r.g.plans.size()==1&&r.g.plans[0]==Teardown::RemoveEntity&&r.g.outstanding()==0&&r.g.doubleReleases==0);
            CHECK(r.has("validation fragile_suit for player 7: refused")&&r.has(why)&&r.has("not tried again in this world"));
            CHECK(r.b.refused(Fragile));
            const unsigned begins=r.g.begins;r.run(w,400000);CHECK(r.g.begins==begins);   // never again in this world, whatever the wait
            CHECK(r.g.shown.empty()||!r.g.shown.begin()->second);                          // never drawn
            // Another character still works.
            std::vector<Want> w2{want(7,Cliff)};r.g.good=Game().good;r.g.collision=Collision{true,0,false};r.run(w2,1000);CHECK(r.g.begins==begins+1);
            // A new world (a load): the refusal is forgotten and the body is tried again; this time it passes and is shown.
            r.world=8;r.run(w,10000);CHECK(!r.b.refused(Fragile)&&r.g.begins==begins+2&&r.b.samHidden(7)&&r.b.id(7)==Fragile);
        };
        refused([](Game& g){g.good.guidMatches=false;},"its resource GUID differs");
        refused([](Game& g){g.good.controlledResource=false;},"not a DSControlledEntityResource");
        refused([](Game& g){g.good.humanoid=true;},"Humanoid or player");
        refused([](Game& g){g.good.controller=true;},"AI, body or controller");
        refused([](Game& g){g.good.skinnedModel=false;},"no SkinnedModel");
        refused([](Game& g){g.good.joints=40;},"not a 77-joint");
        refused([](Game& g){g.good.namesMatch=false;},"do not match Sam's");
        refused([](Game& g){g.good.read=false;},"does not read");
        refused([](Game& g){g.collision=Collision{false,3,true};},"collision would not turn off");
    }
    // ---- the collision is switched off for every body that is shown, once, and a body that keeps it is not shown ----
    {
        Run r;r.settle();r.run({want(7,Fragile)},500);
        CHECK(r.g.collisionCalls==1&&r.b.samHidden(7));
        Run c;c.g.collision=Collision{false,1,false};c.settle();c.run({want(7,Fragile)},500);
        CHECK(c.g.collisionCalls==1&&!c.b.samHidden(7)&&c.g.placeCalls==0&&c.g.shown.empty());
        Run n;n.g.good.joints=3;n.settle();n.run({want(7,Fragile)},500);
        CHECK(n.g.collisionCalls==0);                                     // a refused body is not touched further
    }
    // ---- the game takes the body: lost, removed, tried again later; the Sam body is back ----
    {
        Run r;r.settle();
        std::vector<Want> w{want(7,Fragile)};
        r.run(w,500);const uint64_t e=r.b.entity(7);CHECK(e&&r.b.samHidden(7));
        r.g.spawns.begin()->second.alive=false;
        r.tick(w);
        CHECK(r.b.state(7)==State::None&&!r.b.samHidden(7)&&r.b.counters().lost==1&&r.g.ends==1);
        CHECK(r.g.plans.size()==1&&r.g.plans[0]==Teardown::Nothing&&r.g.outstanding()==0);   // realized, not alive: only the spawner goes
        CHECK(r.has("the game took the body"));
        r.run(w,30000);CHECK(r.g.begins==1);r.run(w,40000);CHECK(r.g.begins==2);
    }
    // ---- who keeps a body: leaving, another pick, the list ----
    {
        Run r;r.settle();
        std::vector<Want> w{want(7,Fragile),want(8,Cliff)};
        r.run(w,1500);CHECK(r.b.live()==2&&r.b.size()==2);
        // Player 7 leaves.
        w.erase(w.begin());r.tick(w);CHECK(r.b.state(7)==State::None&&r.b.state(8)==State::Live&&r.g.ends==1);
        // Player 8 picks another character: the old body goes, the new one is made.
        w[0].id=Fragile;r.tick(w);CHECK(r.g.ends==2&&r.b.state(8)==State::Loading&&!r.b.samHidden(8));
        r.run(w,1000);CHECK(r.b.state(8)==State::Live);
        CHECK(r.g.doubleReleases==0);
        r.b.clear();CHECK(r.b.size()==0&&r.g.outstanding()==0);
        // An unknown id is no body.
        Run u;u.settle();u.run({want(7,200)},1000);CHECK(u.g.begins==0&&!u.b.samHidden(7));
        Run z;z.settle();z.run({want(7,0)},1000);CHECK(z.g.begins==0);
    }
    // ---- loading when the player leaves: the load is cancelled ----
    {
        Run r;r.g.neverLoad=true;r.settle();
        std::vector<Want> w{want(7,Fragile)};
        r.run(w,300);CHECK(r.b.state(7)==State::Loading);
        r.tick({});
        CHECK(r.g.ends==1&&r.g.plans.size()==1&&r.g.plans[0]==Teardown::Cancel&&r.g.outstanding()==0);
    }
    // ---- a hidden player: the body is hidden and not placed, removed after HideMs, shown again when they are ----
    {
        Run r;r.settle();
        std::vector<Want> w{want(7,Fragile)};
        r.run(w,500);const uint64_t e=r.b.entity(7);CHECK(r.g.shown[e]);
        CHECK(r.b.shownEntity(7)==e);
        w[0].shown=false;r.tick(w);
        CHECK(r.b.shownEntity(7)==0);   // hidden for now: not posed
        CHECK(!r.g.shown[e]&&r.b.samHidden(7));                           // the Sam body is hidden too (by the same rule), no flicker
        const unsigned places=r.g.placeCalls;r.run(w,10000);CHECK(r.g.placeCalls==places&&r.b.state(7)==State::Live);
        w[0].shown=true;r.tick(w);CHECK(r.g.shown[e]&&r.g.placeCalls>places);
        w[0].shown=false;r.run(w,HideMs-500);CHECK(r.b.state(7)==State::Live);
        r.run(w,1000);CHECK(r.b.state(7)==State::None&&!r.b.samHidden(7)&&r.g.ends==1);
        // the pose registration is let go of first (stage 4b): detach comes right before end, for the made entity only
        CHECK(r.g.detached==std::vector<uint64_t>{e}&&r.g.order.size()>=2&&r.g.order[r.g.order.size()-2]=="detach"&&r.g.order.back()=="end");
        CHECK(r.has("hidden too long"));
    }
    // ---- a hidden player gets no new body; a slow load keeps the Sam body until it is checked ----
    {
        Run r;r.settle();r.run({want(7,Fragile,false)},1000);CHECK(r.g.begins==0);
        Run s;s.g.loadPolls=6;s.settle();std::vector<Want> w{want(7,Fragile)};
        s.run(w,400);CHECK(s.b.state(7)==State::Loading&&!s.b.samHidden(7)&&s.g.shown.empty());
        s.run(w,600);CHECK(s.b.samHidden(7)&&s.b.state(7)==State::Live);
        CHECK(s.has("spawned fragile_suit for player 7 in 600 ms")||s.has("spawned fragile_suit for player 7 in 500 ms"));
    }
    // ---- a new world: everything forgotten without a native call, the ladder starts again ----
    {
        Run r;r.g.failLoad=true;r.settle();
        std::vector<Want> w{want(7,Fragile)};
        r.run(w,300);CHECK(r.g.begins==1&&r.b.counters().failed==1);
        Run s;s.settle();std::vector<Want> w2{want(7,Cliff),want(8,Fragile)};
        s.run(w2,1500);CHECK(s.b.live()==2);
        const unsigned ends=s.g.ends,forgets=s.g.forgets;
        s.world=99;s.tick(w2);
        CHECK(s.g.ends==ends&&s.g.forgets==forgets+1&&s.b.size()==0&&!s.b.samHidden(7)&&s.b.counters().forgotten==2);   // no native call on the old entities
        CHECK(s.has("a new world"));
        s.run(w2,QuietMs-500);CHECK(s.b.size()==0);                       // quiet again
        s.run(w2,2000);CHECK(s.b.live()==2);                              // remade
        // The world token going to zero (a load) forgets too, and nothing is called while there is none.
        s.world=0;s.stopped=true;s.tick(w2);CHECK(s.g.forgets==forgets+2&&s.b.size()==0);
        // A failed id is tried at once in a new world.
        r.g.failLoad=false;r.world=5;r.run(w,QuietMs+1000);CHECK(r.b.live()==1);
    }
    // ---- the Sam body is hidden only while a validated body is there ----
    {
        Run r;r.settle();
        std::vector<Want> w{want(7,Fragile),want(8,Sam)};
        r.tick(w);CHECK(!r.b.samHidden(7)&&!r.b.samHidden(8)&&!r.b.samHidden(99));
        r.run(w,500);CHECK(r.b.samHidden(7)&&!r.b.samHidden(8));
    }
    // ---- a body that fails to load and then retried successfully clears its failure ----
    {
        Run r;r.g.failLoad=true;r.settle();
        std::vector<Want> w{want(7,Fragile)};
        r.run(w,300);r.g.failLoad=false;r.run(w,65000);
        CHECK(r.b.state(7)==State::Live&&r.b.mayTry(Fragile,r.now));
    }
    return failures?1:0;
}
