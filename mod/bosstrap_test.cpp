// The titan and whale trap driver (bosstrap.h) on its Sandbox: the load ahead of the trap, the fight at the place, the
// release in order on every way out (the trap's stage over, the job gone, a refusal, a Game Over and the load after it,
// another world), nothing run in a load, a refused release step tried again and never skipped.
#include "bosstrap.h"
#include <cstdio>
#include <cstdlib>
#include <string>
using namespace mod::bosstrap;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"%s:%d: CHECK(%s) failed\n",__FILE__,__LINE__,#x);std::exit(1);}}while(0)
namespace {
struct Rig {
    Driver d;Sandbox s;uint64_t ms=1000;std::vector<News> news;
    // One tick: the step the driver asks, run on the sandbox.
    Step tick(const Want& w,uint64_t step=100){
        ms+=step;const Step x=d.next(w,s.look(),ms);
        if(x!=Step::None){std::string why;const Result r=s.run(x,{w.at[0],w.at[1],w.at[2]},d.boss(),why);d.done(x,r,why,ms);}
        for(auto& n:d.take())news.push_back(n);
        return x;}
    void run(const Want& w,unsigned n,uint64_t step=100){for(unsigned i=0;i<n;++i)tick(w,step);}
    bool heard(News::Kind k) const {for(auto& n:news)if(n.kind==k)return true;return false;}
    std::string calls() const {std::string o;for(auto& c:s.calls)o+=(o.empty()?"":",")+(c.rfind("spawn",0)==0?std::string("spawn"):c);return o;}
};
Want preload(Boss b=Boss::Titan){Want w;w.on=true;w.boss=b;return w;}
Want fight(uint32_t serial,Boss b=Boss::Titan){Want w;w.on=true;w.fight=true;w.boss=b;w.at={1185,295,149};w.serial=serial;return w;}
const Want none{};
}
int main(){
    CHECK(of("titan")==Boss::Titan&&of("whale")==Boss::Whale&&!of("higgs")&&catcherType(Boss::Titan)==3&&catcherType(Boss::Whale)==2);
    // Loaded ahead of the trap, the fight at the place when it fires, the stage over: everything given back, in order.
    {Rig r;r.run(preload(),30);
     CHECK(r.d.phase()==Phase::Ready&&r.heard(News::Kind::Loaded)&&r.calls()=="load"&&r.s.kept&&r.s.listed);
     r.run(fight(7),5);CHECK(r.d.phase()==Phase::Fighting&&r.d.fightMine()&&r.d.fightSerial()==7&&r.s.fight&&r.heard(News::Kind::Fighting));
     CHECK(r.s.calls.back()=="spawn 1185 295 149");
     r.run(fight(7),20);CHECK(r.calls()=="load,spawn");   // one fight per trap
     r.s.fight=false;r.s.life=0;r.run(fight(7),5);CHECK(r.d.phase()==Phase::Fighting);   // beaten: held until the stage ends
     r.run(none,20);
     CHECK(r.d.phase()==Phase::Idle&&r.calls()=="load,spawn,end,dropfar,dropkept,unload"&&!r.s.requested&&!r.s.kept&&!r.s.borrowed&&r.heard(News::Kind::Released));}
    // The job abandoned (the want gone) while the boss still fights: the fight ended first, then the rest.
    {Rig r;r.run(fight(3),40);CHECK(r.d.phase()==Phase::Fighting&&r.calls()=="load,spawn");
     r.run(none,20);CHECK(r.d.phase()==Phase::Idle&&!r.s.fight&&r.calls()=="load,spawn,end,dropfar,dropkept,unload");}
    // Not wanted any more while still loading or ready: released, no fight asked.
    {Rig r;r.s.pollsToLoad=50;r.run(preload(),5);CHECK(r.d.phase()==Phase::Loading);r.run(none,10);CHECK(r.d.phase()==Phase::Idle&&r.calls()=="load,dropfar,dropkept,unload"&&!r.s.requested);}
    {Rig r;r.run(preload(),30);r.run(none,10);CHECK(r.d.phase()==Phase::Idle&&r.calls()=="load,dropfar,dropkept,unload");}
    // A Game Over in the fight, then the load: nothing runs meanwhile; in the new world the fight is forgotten (its actor
    // id is another actor there: never ended), the borrowed territory, the keep and the load given back.
    {Rig r;r.run(fight(4),40);CHECK(r.d.phase()==Phase::Fighting);const size_t before=r.s.calls.size();
     r.s.loaded=false;r.run(fight(4),30);r.run(none,30);CHECK(r.s.calls.size()==before);   // the Game Over screen and the load
     r.s.worldChange();r.s.loaded=true;r.run(none,30);CHECK(r.s.calls.size()==before&&!r.heard(News::Kind::WorldChanged));   // settling
     r.run(none,30);
     CHECK(r.heard(News::Kind::WorldChanged)&&r.s.staleEnds==0&&r.calls()=="load,spawn,dropfar,dropkept,unload"&&r.d.phase()==Phase::Idle&&!r.s.requested);}
    // The same load with the same addresses (the game may give them again): still another world.
    {Rig r;r.run(fight(4),40);r.s.loaded=false;r.tick(fight(4));r.s.fight=false;r.s.loaded=true;r.run(fight(4),80);
     CHECK(r.heard(News::Kind::WorldChanged)&&r.calls()=="load,spawn,dropfar,dropkept,unload,load"&&r.d.phase()==Phase::Ready);}   // that trap's fight not asked again
    // The job ended because the boss won before the Game Over showed (live: the result came first, then a step ran in the
    // Game Over): nothing runs while the world still looks loaded, nor in the gap after the Game Over's menu (no flag
    // says Game Over or load there), nor in the load; the world after it counts only once it settled (SettleMs, the
    // porter in the world: not in the cutscene after the load); then the old fight is never ended, the rest given back.
    {Rig r;r.run(fight(6),40);CHECK(r.d.phase()==Phase::Fighting);const size_t before=r.s.calls.size();
     Want lost=none;lost.lost=true;r.tick(lost);r.run(none,40);CHECK(r.s.calls.size()==before);   // the result, the death, the menu
     r.s.loaded=false;r.run(none,20);r.s.loaded=true;r.run(none,20);r.s.loaded=false;r.run(none,20);CHECK(r.s.calls.size()==before);   // a gap, the load
     r.s.worldChange();r.s.loaded=true;r.s.inWorld=false;r.run(none,100);CHECK(r.s.calls.size()==before&&!r.heard(News::Kind::WorldChanged));   // the cutscene
     r.s.inWorld=true;r.run(none,30);CHECK(r.s.calls.size()==before);r.run(none,40);
     CHECK(r.heard(News::Kind::WorldChanged)&&r.s.staleEnds==0&&r.calls()=="load,spawn,dropfar,dropkept,unload"&&r.d.phase()==Phase::Idle&&!r.s.requested&&!r.s.kept);}
    // The same with no load after it (the boss won and the game ended its fight, yet the world stayed): after SettleMs it
    // is taken as another world (the fight never ended by the driver) and the rest given back.
    {Rig r;r.run(fight(6),40);Want lost=none;lost.lost=true;r.tick(lost);r.s.fight=false;r.run(none,45);CHECK(r.calls()=="load,spawn");
     r.run(none,20);CHECK(r.calls()=="load,spawn,dropfar,dropkept,unload"&&r.d.phase()==Phase::Idle);}
    // A titan won (live ate2): the result, then the Game Over shows while its world still stands. Its fight is ended
    // there, before the load (left to the load, the titan is removed after its child entities and the game reads a
    // removed one: game_offsets.md "A titan must leave before its world is torn down"); nothing else until the world
    // after it settled, then the rest given back.
    {Rig r;r.run(fight(6),40);CHECK(r.d.phase()==Phase::Fighting&&r.s.fight);
     Want lost=none;lost.lost=true;r.tick(lost);r.run(none,5);CHECK(r.calls()=="load,spawn");   // the result, the death
     r.s.over=true;r.run(none,5);CHECK(r.calls()=="load,spawn,end"&&!r.s.fight&&!r.d.fightMine()&&r.heard(News::Kind::EndedBeforeLoad));
     r.run(none,20);r.s.over=false;r.run(none,5);r.s.loaded=false;r.run(none,20);CHECK(r.calls()=="load,spawn,end");   // the menu, the gap, the load
     r.s.worldChange();r.s.loaded=true;r.run(none,80);
     CHECK(r.heard(News::Kind::WorldChanged)&&r.s.staleEnds==0&&r.calls()=="load,spawn,end,dropfar,dropkept,unload"&&r.d.phase()==Phase::Idle&&!r.s.requested);}
    // Never once its world went: the Game Over seen only after a load began (the same addresses again), or with another
    // porter: the fight is the load's to forget, not ended.
    for(int how=0;how<2;++how){Rig r;r.run(fight(6),40);Want lost=none;lost.lost=true;r.tick(lost);
     if(how==0){r.s.loaded=false;r.run(none,5);r.s.loaded=true;}else ++r.s.porter;
     r.s.over=true;r.run(none,20);CHECK(r.calls()=="load,spawn");
     r.s.over=false;r.s.worldChange();r.run(none,80);CHECK(r.calls()=="load,spawn,dropfar,dropkept,unload"&&r.s.staleEnds==0);}
    // A whale's fight is left to the load (live alw2), as before.
    {Rig r;r.run(fight(6,Boss::Whale),40);Want lost=none;lost.lost=true;lost.boss=Boss::Whale;r.tick(lost);
     r.s.over=true;r.run(none,20);CHECK(r.calls()=="load,spawn");
     r.s.over=false;r.s.loaded=false;r.run(none,5);r.s.worldChange();r.s.loaded=true;r.run(none,80);CHECK(r.calls()=="load,spawn,dropfar,dropkept,unload");}
    // Another world while preloading, the trap still ahead: released, then loaded again in this world.
    {Rig r;r.run(preload(),30);r.s.worldChange();r.run(preload(),90);CHECK(r.calls()=="load,dropfar,dropkept,unload,load"&&r.d.phase()==Phase::Ready);}
    // A release step refused (a fight of the game's own still runs) is tried again, backing off, and never skipped.
    {Rig r;r.run(fight(5),40);r.run(none,1);CHECK(r.calls()=="load,spawn,end");
     r.s.fight=true;r.run(none,20,500);CHECK(r.d.phase()==Phase::Releasing&&r.s.requested&&r.s.borrowed);
     const size_t tries=r.s.calls.size();r.run(none,4,500);CHECK(r.s.calls.size()<=tries+1);   // backing off
     r.s.fight=false;r.run(none,40,1000);CHECK(r.d.phase()==Phase::Idle&&!r.s.requested&&!r.s.borrowed&&!r.s.kept);}
    // A refused load: said, nothing to give back, not asked again at once.
    {Rig r;r.s.loadable=false;r.run(preload(),5);CHECK(r.heard(News::Kind::LoadRefused)&&r.d.phase()==Phase::Idle&&r.calls()=="load");
     r.run(preload(),50);CHECK(r.calls()=="load");r.s.loadable=true;r.run(preload(),300);CHECK(r.d.phase()==Phase::Ready);}
    // A load that never completes: given up after LoadMs and released.
    {Rig r;r.s.pollsToLoad=100000;r.run(preload(),(LoadMs/1000)+5,1000);CHECK(r.heard(News::Kind::LoadRefused)&&r.calls()=="load,dropfar,dropkept,unload"&&!r.s.requested);}
    // A fight that will not start (a cleared sphere): tried for SpawnMs, then said; the arena kept for the next trap.
    {Rig r;r.s.spawnable=false;r.run(fight(9),(SpawnMs/1000)+40,500);CHECK(r.heard(News::Kind::SpawnRefused)&&r.d.phase()==Phase::Ready&&!r.s.fight);
     size_t spawns=0;for(auto& c:r.s.calls)spawns+=c.rfind("spawn",0)==0;CHECK(spawns>=5&&spawns<=12);
     r.run(fight(9),10);size_t again=0;for(auto& c:r.s.calls)again+=c.rfind("spawn",0)==0;CHECK(again==spawns);   // given up for that trap
     r.s.spawnable=true;r.run(fight(10),5);CHECK(r.d.phase()==Phase::Fighting&&r.d.fightSerial()==10);}
    // Another boss wanted: the titan's arena given back first, then the whale's loaded.
    {Rig r;r.run(preload(),30);r.run(preload(Boss::Whale),60);CHECK(r.calls()=="load,dropfar,dropkept,unload,load"&&r.d.boss()==Boss::Whale&&r.d.phase()==Phase::Ready);}
    // Nothing is asked in a load, also from idle.
    {Rig r;r.s.loaded=false;r.run(fight(1),20);CHECK(r.s.calls.empty()&&r.d.phase()==Phase::Idle);}
    std::puts("boss traps: the arena loaded ahead, the fight at the place, released in order on the stage's end, the job's end, a refusal and another world; nothing in a load nor before the world after a Game Over settled; a titan's fight ended in its own Game Over before the load, never once a load began; the old world's fight never ended");
    return 0;
}
