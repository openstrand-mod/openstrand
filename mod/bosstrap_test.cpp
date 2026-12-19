// The titan and whale trap driver (bosstrap.h) on its Sandbox: the load ahead of the trap, the fight at the place, the
// release in order on every way out (the trap's stage over, the job gone, a refusal, a Game Over and the load after it,
// another world), nothing run in a load, a refused release step tried again and never skipped.
#include "bosstrap.h"
#include "gamelayout.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include "../common/test_support.h"
using namespace mod::bosstrap;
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
// A titan's entity, its components and its three children (bosstrap.h, leave::).
struct Mem : testsup::Memory {
    static constexpr uint64_t B=0x140000000,E=0x500000,L=0x501000,C=0x502000,K=0x510000;
    mod::discovery::Sampler sampler(){return {reader(),B};}
    uint64_t child(size_t k) const {return K+0x1000*k;}
    Mem(){using namespace leave;
        put(E+mod::game::Entity::Flags,InWorld|1);put(E+mod::game::Entity::ComponentCount,int32_t(3));put(E+mod::game::Entity::Components,L);
        put(L,uint64_t(0x503000));put(L+8,C);put(L+16,uint64_t(0x504000));
        put(uint64_t(0x503000),B+0x3000000);put(uint64_t(0x503000)+mod::game::EntityComponent::Owner,E);put(uint64_t(0x504000),B+mod::game::DSCatcherTitanComponent::Vtable);put(uint64_t(0x504000)+mod::game::EntityComponent::Owner,uint64_t(0x777));   // another entity's
        put(C,B+mod::game::DSCatcherTitanComponent::Vtable);put(C+mod::game::EntityComponent::Owner,E);
        for(size_t k=0;k<3;++k){put(C+Children[k],child(k)+mod::game::WeakPtrRTTITarget::Bias);put(child(k)+mod::game::Entity::Parent,E);put(child(k)+mod::game::Entity::Flags,InWorld);}}
    // What the engine's removal does: out of the world, MsgPrepareForRemoval: the children removed, their references cleared.
    void remove(){using namespace leave;put(E+mod::game::Entity::Flags,(get<uint64_t>(E+mod::game::Entity::Flags)&~InWorld)|Leaving|Removed);for(size_t k=0;k<3;++k)put(C+Children[k],uint64_t(0));}
};
}
int main(){
    REQUIRE_EXIT(of("titan")==Boss::Titan&&of("whale")==Boss::Whale&&!of("higgs")&&catcherType(Boss::Titan)==3&&catcherType(Boss::Whale)==2);
    // Loaded ahead of the trap, the fight at the place when it fires, the stage over: everything given back, in order.
    {Rig r;r.run(preload(),30);
     REQUIRE_EXIT(r.d.phase()==Phase::Ready&&r.heard(News::Kind::Loaded)&&r.calls()=="load"&&r.s.kept&&r.s.listed);
     r.run(fight(7),5);REQUIRE_EXIT(r.d.phase()==Phase::Fighting&&r.d.fightMine()&&r.d.fightSerial()==7&&r.s.fight&&r.heard(News::Kind::Fighting));
     REQUIRE_EXIT(r.s.calls.back()=="spawn 1185 295 149");
     r.run(fight(7),20);REQUIRE_EXIT(r.calls()=="load,spawn");   // one fight per trap
     r.s.fight=false;r.s.life=0;r.run(fight(7),5);REQUIRE_EXIT(r.d.phase()==Phase::Fighting);   // beaten: held until the stage ends
     r.run(none,20);
     REQUIRE_EXIT(r.d.phase()==Phase::Idle&&r.calls()=="load,spawn,end,dropfar,dropkept,unload"&&!r.s.requested&&!r.s.kept&&!r.s.borrowed&&r.heard(News::Kind::Released));}
    // The job abandoned (the want gone) while the boss still fights: the fight ended first, then the rest.
    {Rig r;r.run(fight(3),40);REQUIRE_EXIT(r.d.phase()==Phase::Fighting&&r.calls()=="load,spawn");
     r.run(none,20);REQUIRE_EXIT(r.d.phase()==Phase::Idle&&!r.s.fight&&r.calls()=="load,spawn,end,dropfar,dropkept,unload");}
    // Not wanted any more while still loading or ready: released, no fight asked.
    {Rig r;r.s.pollsToLoad=50;r.run(preload(),5);REQUIRE_EXIT(r.d.phase()==Phase::Loading);r.run(none,10);REQUIRE_EXIT(r.d.phase()==Phase::Idle&&r.calls()=="load,dropfar,dropkept,unload"&&!r.s.requested);}
    {Rig r;r.run(preload(),30);r.run(none,10);REQUIRE_EXIT(r.d.phase()==Phase::Idle&&r.calls()=="load,dropfar,dropkept,unload");}
    // A Game Over in the fight, then the load: nothing runs meanwhile; in the new world the fight is forgotten (its actor
    // id is another actor there: never ended), the borrowed territory, the keep and the load given back.
    {Rig r;r.run(fight(4),40);REQUIRE_EXIT(r.d.phase()==Phase::Fighting);const size_t before=r.s.calls.size();
     r.s.loaded=false;r.run(fight(4),30);r.run(none,30);REQUIRE_EXIT(r.s.calls.size()==before);   // the Game Over screen and the load
     r.s.worldChange();r.s.loaded=true;r.run(none,30);REQUIRE_EXIT(r.s.calls.size()==before&&!r.heard(News::Kind::WorldChanged));   // settling
     r.run(none,30);
     REQUIRE_EXIT(r.heard(News::Kind::WorldChanged)&&r.s.staleEnds==0&&r.calls()=="load,spawn,dropfar,dropkept,unload"&&r.d.phase()==Phase::Idle&&!r.s.requested);}
    // The same load with the same addresses (the game may give them again): still another world.
    {Rig r;r.run(fight(4),40);r.s.loaded=false;r.tick(fight(4));r.s.fight=false;r.s.loaded=true;r.run(fight(4),80);
     REQUIRE_EXIT(r.heard(News::Kind::WorldChanged)&&r.calls()=="load,spawn,dropfar,dropkept,unload,load"&&r.d.phase()==Phase::Ready);}   // that trap's fight not asked again
    // The job ended because the boss won before the Game Over showed (live: the result came first, then a step ran in the
    // Game Over): nothing runs while the world still looks loaded, nor in the gap after the Game Over's menu (no flag
    // says Game Over or load there), nor in the load; the world after it counts only once it settled (SettleMs, the
    // porter in the world: not in the cutscene after the load); then the old fight is never ended, the rest given back.
    {Rig r;r.run(fight(6),40);REQUIRE_EXIT(r.d.phase()==Phase::Fighting);const size_t before=r.s.calls.size();
     Want lost=none;lost.lost=true;r.tick(lost);r.run(none,40);REQUIRE_EXIT(r.s.calls.size()==before);   // the result, the death, the menu
     r.s.loaded=false;r.run(none,20);r.s.loaded=true;r.run(none,20);r.s.loaded=false;r.run(none,20);REQUIRE_EXIT(r.s.calls.size()==before);   // a gap, the load
     r.s.worldChange();r.s.loaded=true;r.s.inWorld=false;r.run(none,100);REQUIRE_EXIT(r.s.calls.size()==before&&!r.heard(News::Kind::WorldChanged));   // the cutscene
     r.s.inWorld=true;r.run(none,30);REQUIRE_EXIT(r.s.calls.size()==before);r.run(none,40);
     REQUIRE_EXIT(r.heard(News::Kind::WorldChanged)&&r.s.staleEnds==0&&r.calls()=="load,spawn,dropfar,dropkept,unload"&&r.d.phase()==Phase::Idle&&!r.s.requested&&!r.s.kept);}
    // The same with no load after it (the boss won and the game ended its fight, yet the world stayed): after SettleMs it
    // is taken as another world (the fight never ended by the driver) and the rest given back.
    {Rig r;r.run(fight(6),40);Want lost=none;lost.lost=true;r.tick(lost);r.s.fight=false;r.run(none,45);REQUIRE_EXIT(r.calls()=="load,spawn");
     r.run(none,20);REQUIRE_EXIT(r.calls()=="load,spawn,dropfar,dropkept,unload"&&r.d.phase()==Phase::Idle);}
    // A titan won (live ate2): the result, then the Game Over shows while its world still stands. Its fight is ended
    // there, before the load (left to the load, the titan is removed after its child entities and the game reads a
    // removed one: game_offsets.md "A titan must leave before its world is torn down"); nothing else until the world
    // after it settled, then the rest given back.
    {Rig r;r.run(fight(6),40);REQUIRE_EXIT(r.d.phase()==Phase::Fighting&&r.s.fight);
     Want lost=none;lost.lost=true;r.tick(lost);r.run(none,5);REQUIRE_EXIT(r.calls()=="load,spawn");   // the result, the death
     r.s.over=true;r.run(none,5);REQUIRE_EXIT(r.calls()=="load,spawn,end"&&!r.s.fight&&!r.d.fightMine()&&r.heard(News::Kind::EndedBeforeLoad));
     r.run(none,20);r.s.over=false;r.run(none,5);r.s.loaded=false;r.run(none,20);REQUIRE_EXIT(r.calls()=="load,spawn,end");   // the menu, the gap, the load
     r.s.worldChange();r.s.loaded=true;r.run(none,80);
     REQUIRE_EXIT(r.heard(News::Kind::WorldChanged)&&r.s.staleEnds==0&&r.calls()=="load,spawn,end,dropfar,dropkept,unload"&&r.d.phase()==Phase::Idle&&!r.s.requested);}
    // Never once its world went: the Game Over seen only after a load began (the same addresses again), or with another
    // porter: the fight is the load's to forget, not ended.
    for(int how=0;how<2;++how){Rig r;r.run(fight(6),40);Want lost=none;lost.lost=true;r.tick(lost);
     if(how==0){r.s.loaded=false;r.run(none,5);r.s.loaded=true;}else ++r.s.porter;
     r.s.over=true;r.run(none,20);REQUIRE_EXIT(r.calls()=="load,spawn");
     r.s.over=false;r.s.worldChange();r.run(none,80);REQUIRE_EXIT(r.calls()=="load,spawn,dropfar,dropkept,unload"&&r.s.staleEnds==0);}
    // A whale's fight is left to the load (live alw2), as before.
    {Rig r;r.run(fight(6,Boss::Whale),40);Want lost=none;lost.lost=true;lost.boss=Boss::Whale;r.tick(lost);
     r.s.over=true;r.run(none,20);REQUIRE_EXIT(r.calls()=="load,spawn");
     r.s.over=false;r.s.loaded=false;r.run(none,5);r.s.worldChange();r.s.loaded=true;r.run(none,80);REQUIRE_EXIT(r.calls()=="load,spawn,dropfar,dropkept,unload");}
    // A titan's entity taken out of the world: only while it is in the world with its titan component and all three
    // children attached and in the world (a child gone already is the crash: nothing is called then).
    {Mem m;auto s=m.sampler();const auto t=titanEntity(s,Mem::E);
     REQUIRE_EXIT(t.refused.empty()&&t.component==Mem::C&&t.children[0]==m.child(0)&&t.children[2]==m.child(2));
     REQUIRE_EXIT(leftWorld(s,t).rfind("STILL IN THE WORLD",0)==0);m.remove();REQUIRE_EXIT(leftWorld(s,t)=="removed (its MsgPrepareForRemoval ran), 3 of 3 children's references cleared");}
    // Another catcher's body (instant despawn): in the world with readable components, never a titan's.
    {Mem m;auto s=m.sampler();REQUIRE_EXIT(bodyEntity(s,Mem::E).refused.find("titan's")!=std::string::npos);
     m.put(Mem::C,uint64_t(0x140000000+0x3d00000));const auto b=bodyEntity(s,Mem::E);REQUIRE_EXIT(b.refused.empty()&&!b.gone&&b.entity==Mem::E);
     m.put(Mem::E+mod::game::Entity::Flags,uint64_t(leave::Leaving));REQUIRE_EXIT(bodyEntity(s,Mem::E).gone);REQUIRE_EXIT(!bodyEntity(s,0).refused.empty());}
    {Mem m;auto s=m.sampler();m.put(Mem::C+leave::Children[1],uint64_t(0));const auto t=titanEntity(s,Mem::E);REQUIRE_EXIT(t.refused.find("Higgs is gone already")!=std::string::npos);}
    {Mem m;auto s=m.sampler();m.put(m.child(2)+mod::game::Entity::Parent,uint64_t(0));REQUIRE_EXIT(titanEntity(s,Mem::E).refused.find("tar ball")!=std::string::npos);}
    {Mem m;auto s=m.sampler();m.put(Mem::E+mod::game::Entity::Flags,uint64_t(leave::Leaving));REQUIRE_EXIT(titanEntity(s,Mem::E).refused.find("not in the world")!=std::string::npos);}
    {Mem m;auto s=m.sampler();m.put(Mem::E+mod::game::Entity::Flags,uint64_t(1));REQUIRE_EXIT(titanEntity(s,Mem::E).refused.find("not in the world")!=std::string::npos);}
    {Mem m;auto s=m.sampler();m.put(Mem::C+mod::game::EntityComponent::Owner,uint64_t(0x888));REQUIRE_EXIT(titanEntity(s,Mem::E).refused.find("no titan component")!=std::string::npos);
     REQUIRE_EXIT(!titanEntity(s,0).refused.empty());}
    // The removal's pins as the live image has them (tgo2: the world's own class, vtable image+0x3d5d140, whose vt[+0x20]
    // is image+0x3587110; the base class's 0x237ae10 was expected and the removal never ran).
    {const uint64_t B=0x7ff751b70000,W=0x7e300000000;
     REQUIRE_EXIT(removalPins(B,leave::RemoveEntityBytes,W,B+0x3d5d140,B+0x3587110).empty());
     REQUIRE_EXIT(removalPins(B,leave::RemoveEntityBytes,W,B+0x3d07ec8,B+0x237ae10).find("vtable is image+0x3d07ec8, expected image+0x3d5d140")!=std::string::npos);
     REQUIRE_EXIT(removalPins(B,leave::RemoveEntityBytes,W,B+0x3d5d140,B+0x237ae10).find("vt[+0x20] is image+0x237ae10, expected image+0x3587110")!=std::string::npos);
     auto hooked=leave::RemoveEntityBytes;hooked[0]=0xe9;
     REQUIRE_EXIT(removalPins(B,hooked,W,B+0x3d5d140,B+0x3587110).find("reads e98bd1")!=std::string::npos);
     REQUIRE_EXIT(!removalPins(B,leave::RemoveEntityBytes,0,0,0).empty());
     // The Xbox app's build: its own bytes (its own displacement) pass there, the pinned ones do not.
     static const mod::image::Run runs[]={{0x1000,0x1000,0x7ff0000}};static const mod::image::Map xmap{"xbox","00",runs,1};
     const mod::ImageBase X(B,&xmap);
     REQUIRE_EXIT(removalPins(X,leave::XboxRemoveEntityBytes,W,B+0x3d5d140,B+0x3587110).empty());
     REQUIRE_EXIT(removalPins(X,leave::RemoveEntityBytes,W,B+0x3d5d140,B+0x3587110).find("expected 488bd14533c9488b0d6b160f03")!=std::string::npos);
     REQUIRE_EXIT(!removalPins(B,leave::XboxRemoveEntityBytes,W,B+0x3d5d140,B+0x3587110).empty());}
    // Which titan entity an end or a drop takes out: that record's, a titan's, not one an active record of another fight
    // names (an old record's entity may be another titan's by now).
    {std::vector<SeenRecord> r{{0xe001,3,false,0x500},{0xe002,3,true,0x600},{0xe003,2,true,0x700},{0xe004,3,true,0x500}};
     REQUIRE_EXIT(entityToTake(r,0xe002)==0x600&&entityToTake(r,0xe003)==0&&entityToTake(r,0xe009)==0&&entityToTake(r,0xe001)==0);
     r[3].active=false;REQUIRE_EXIT(entityToTake(r,0xe001)==0x500);}
    // Lab titans in a Game Over: the lab's active titan fights only (not a job driver's, not another boss), once the Game
    // Over showed while the world stands; never once a load began or the porter changed; again after the world is back.
    {const std::vector<MadeFight> made{{0xe001,false},{0xe002,true},{0xe003,false},{0xe004,false}};
     const std::vector<SeenRecord> recs{{0xe001,3,true,1},{0xe002,3,true,2},{0xe003,2,true,3},{0xe004,3,false,4}};
     const auto ids=labTitansToEnd(made,recs);REQUIRE_EXIT(ids.size()==1&&ids[0]==0xe001);}
    {GameOverWatch w;Look l;l.loaded=true;l.porter=1;l.manager=1;uint64_t t=1000;REQUIRE_EXIT(!w.step(l,t));
     l.loaded=false;REQUIRE_EXIT(!w.step(l,t+=100));                    // the death: the world going, no Game Over yet
     l.gameOver=true;REQUIRE_EXIT(w.step(l,t+=100));w.tried(t);REQUIRE_EXIT(!w.step(l,t+=100));REQUIRE_EXIT(w.step(l,t+=DyingEndEveryMs));   // again while refused
     l.gameOver=false;l.loading=true;REQUIRE_EXIT(!w.step(l,t+=1000));l.loading=false;l.gameOver=true;REQUIRE_EXIT(!w.step(l,t+=1000));   // a load began: never again
     l.loaded=true;l.gameOver=false;l.porter=2;l.manager=2;REQUIRE_EXIT(!w.step(l,t+=100));   // the world after it
     l.loaded=false;l.gameOver=true;REQUIRE_EXIT(w.step(l,t+=100));}  // a Game Over there: a new watch
    {GameOverWatch w;Look l;l.loaded=true;l.porter=1;l.manager=1;uint64_t t=1000;w.step(l,t);
     l.loaded=false;l.porter=7;l.gameOver=true;REQUIRE_EXIT(!w.step(l,t+=100));REQUIRE_EXIT(!w.step(l,t+=1000));}   // another porter: not this world
    {GameOverWatch w;Look l;l.loaded=true;l.porter=1;l.manager=1;uint64_t t=1000;w.step(l,t);
     l.loaded=false;for(int k=0;k<20;++k)REQUIRE_EXIT(!w.step(l,t+=300));}   // no Game Over shown (a load's first flags): nothing
    // Another world while preloading, the trap still ahead: released, then loaded again in this world.
    {Rig r;r.run(preload(),30);r.s.worldChange();r.run(preload(),90);REQUIRE_EXIT(r.calls()=="load,dropfar,dropkept,unload,load"&&r.d.phase()==Phase::Ready);}
    // A release step refused (a fight of the game's own still runs) is tried again, backing off, and never skipped.
    {Rig r;r.run(fight(5),40);r.run(none,1);REQUIRE_EXIT(r.calls()=="load,spawn,end");
     r.s.fight=true;r.run(none,20,500);REQUIRE_EXIT(r.d.phase()==Phase::Releasing&&r.s.requested&&r.s.borrowed);
     const size_t tries=r.s.calls.size();r.run(none,4,500);REQUIRE_EXIT(r.s.calls.size()<=tries+1);   // backing off
     r.s.fight=false;r.run(none,40,1000);REQUIRE_EXIT(r.d.phase()==Phase::Idle&&!r.s.requested&&!r.s.borrowed&&!r.s.kept);}
    // A refused load: said, nothing to give back, not asked again at once.
    {Rig r;r.s.loadable=false;r.run(preload(),5);REQUIRE_EXIT(r.heard(News::Kind::LoadRefused)&&r.d.phase()==Phase::Idle&&r.calls()=="load");
     r.run(preload(),50);REQUIRE_EXIT(r.calls()=="load");r.s.loadable=true;r.run(preload(),300);REQUIRE_EXIT(r.d.phase()==Phase::Ready);}
    // A load that never completes: given up after LoadMs and released.
    {Rig r;r.s.pollsToLoad=100000;r.run(preload(),(LoadMs/1000)+5,1000);REQUIRE_EXIT(r.heard(News::Kind::LoadRefused)&&r.calls()=="load,dropfar,dropkept,unload"&&!r.s.requested);}
    // A fight that will not start (a cleared sphere): tried for SpawnMs, then said; the arena kept for the next trap.
    {Rig r;r.s.spawnable=false;r.run(fight(9),(SpawnMs/1000)+40,500);REQUIRE_EXIT(r.heard(News::Kind::SpawnRefused)&&r.d.phase()==Phase::Ready&&!r.s.fight);
     size_t spawns=0;for(auto& c:r.s.calls)spawns+=c.rfind("spawn",0)==0;REQUIRE_EXIT(spawns>=5&&spawns<=12);
     r.run(fight(9),10);size_t again=0;for(auto& c:r.s.calls)again+=c.rfind("spawn",0)==0;REQUIRE_EXIT(again==spawns);   // given up for that trap
     r.s.spawnable=true;r.run(fight(10),5);REQUIRE_EXIT(r.d.phase()==Phase::Fighting&&r.d.fightSerial()==10);}
    // Another boss wanted: the titan's arena given back first, then the whale's loaded.
    {Rig r;r.run(preload(),30);r.run(preload(Boss::Whale),60);REQUIRE_EXIT(r.calls()=="load,dropfar,dropkept,unload,load"&&r.d.boss()==Boss::Whale&&r.d.phase()==Phase::Ready);}
    // Nothing is asked in a load, also from idle.
    {Rig r;r.s.loaded=false;r.run(fight(1),20);REQUIRE_EXIT(r.s.calls.empty()&&r.d.phase()==Phase::Idle);}
    std::puts("boss traps: the arena loaded ahead, the fight at the place, released in order on the stage's end, the job's end, a refusal and another world; nothing in a load nor before the world after a Game Over settled; a titan's fight ended in its own Game Over before the load, never once a load began; the old world's fight never ended");
    return 0;
}
