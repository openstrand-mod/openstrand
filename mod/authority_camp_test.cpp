// A camp's say in who holds its members (authority_camp.h, CampGate in authority.h): spread-scaled distances, no hand-over by proximity while a
// member is in caution or alert, the 15 s hold, the flap guard, the pause keep, an unloaded camp by distance alone, the nearest standing member
// as the camp's place. The rules are Stranded Together's (pinned commit 937adbe, native/mod/enemy_rules.hpp, tests/enemy_rules_tests.cpp), the
// scenarios here are written for this mod's N-player table.
#include "authority_camp.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::authority;
namespace {
constexpr uint64_t Key=0x8000000123401ull,Group=7;
camp::Member at(double x,double y=0,uint8_t phase=0,bool standing=true){camp::Member m;m.at={x,y,0};m.phase=phase;m.standing=standing;return m;}
camp::Env calmCamp(){camp::Env e;e.members={at(0,0),at(10,0),at(0,10)};return e;}
// Game 2's table of a member player 1 holds. `go` runs a decision every 200 ms for `ms` (player 1 keeps saying the member while it holds it,
// unless it is silent) and returns the last claim reason game 2 made.
struct Run {
    Table t2;uint64_t now=100000;Vec3 place{0,0,0};
    Run(){t2.track(Key,1,now,Group);t2.heard(Key,1,0,now);}
    Why go(const std::vector<Sam>& sams,const CampGate* g,uint64_t ms,bool authoritySpeaks=true){
        Why last=Why::None;
        for(uint64_t t=0;t<ms;t+=200){now+=200;if(authoritySpeaks&&t2.of(Key)==1)t2.heard(Key,1,0,now);
            const Why w=t2.decide(Key,place,sams,2,now,g);if(w!=Why::None)last=w;}
        return last;}
};
void formulas(){
    CHECK(camp::rOf(0)==camp::RMinM&&camp::rOf(500)==camp::RMaxM&&camp::rOf(30)==30);
    CHECK(camp::engageOf(10)==40&&camp::engageOf(50)==80&&camp::engageOf(120)==150);
    CHECK(camp::marginOf(10)==15&&camp::marginOf(50)==25&&camp::marginOf(120)==40);
    CHECK(camp::leftOf(10)==60&&camp::leftOf(120)==170);
    CHECK(camp::spreadOf({})==0);
    CHECK(std::fabs(camp::spreadOf({at(-20,0),at(20,0)})-20)<1e-9);
    CHECK(std::fabs(camp::spreadOf({at(-20,0),at(20,0),at(900,0,0,false)})-20)<1e-9);     // a member that lies down does not widen it
    CHECK(std::fabs(camp::spreadOf({at(-20,0,0,false),at(20,0,0,false)})-20)<1e-9);        // none standing: all count
    CHECK(camp::calm(0)&&camp::calm(1)&&camp::calm(2)&&!camp::calm(3)&&!camp::calm(5)&&!camp::calm(camp::PhaseUnknown));
    CHECK(camp::left(calmCamp(),camp::leftOf(camp::rOf(camp::spreadOf(calmCamp().members)))+1)&&!camp::left(calmCamp(),10));
}
void alertGate(){
    auto e=calmCamp();CHECK(!camp::gateFor(e).blockNearer);
    e.members[1].phase=2;CHECK(!camp::gateFor(e).blockNearer);                           // pre-caution is calm
    e.members[1].phase=3;CHECK(camp::gateFor(e).blockNearer);                            // caution
    e.members[1].phase=5;CHECK(camp::gateFor(e).blockNearer);                            // alert
    e.members[1].phase=camp::PhaseUnknown;CHECK(camp::gateFor(e).blockNearer);           // unreadable is not calm
    e.members[1].standing=false;CHECK(!camp::gateFor(e).blockNearer);                    // a member that lies down no longer alerts it
    e=calmCamp();e.members[0].phase=5;e.loaded=false;CHECK(!camp::gateFor(e).blockNearer);   // an unloaded camp: distance alone
}
void otherGates(){
    auto e=calmCamp();e.sinceChangeMs=camp::HoldMs-1;CHECK(camp::gateFor(e).blockNearer&&!camp::gateFor(e).blockThreat);
    e.sinceChangeMs=camp::HoldMs;CHECK(!camp::gateFor(e).blockNearer);
    e=calmCamp();e.flips=camp::FlipMax-1;CHECK(!camp::gateFor(e).blockNearer);
    e.flips=camp::FlipMax;CHECK(camp::gateFor(e).blockNearer&&camp::gateFor(e).blockThreat);   // flapping stops a hit's hand-over too
    e=calmCamp();e.authorityPaused=true;{auto g=camp::gateFor(e);CHECK(g.blockNearer&&g.holdStale);}
    e=calmCamp();e.memberDown=true;CHECK(!camp::gateFor(e).blockNearer);                    // outcomes carried: nothing to protect
    e.outcomesCarried=false;CHECK(camp::gateFor(e).blockNearer);
    camp::FlipWindow w;for(int i=0;i<3;++i)w.add(1000+uint64_t(i)*10000);
    CHECK(w.within(31000)==3&&w.within(61500)==2&&w.within(200000)==0);
    for(int i=0;i<20;++i){w.add(300000+uint64_t(i));}
    CHECK(w.within(300100)==camp::FlipRing);                                                // a ring: the newest only
    CHECK(camp::clampPauseKeepS(-1)==0&&camp::clampPauseKeepS(120)==120&&camp::clampPauseKeepS(9999)==camp::PauseKeepMaxS);
    CHECK(camp::pauseKeeps(true,1000,120000)&&!camp::pauseKeeps(false,1000,120000)&&!camp::pauseKeeps(true,130000,120000)&&!camp::pauseKeeps(true,0,0));
}
void gateFields(){
    camp::Env e;e.members={at(-30,0),at(30,0)};{auto g=camp::gateFor(e);CHECK(g.engageM==60&&g.marginM==19&&g.keepMs==camp::HoldMs&&g.at.size()==2);}
    e.members={at(0,0),at(1,0),at(900,0,0,false)};{auto g=camp::gateFor(e);CHECK(g.at.size()==2);}   // the standing members' places
}
void spreadMargin(){
    // A wide camp (members 60 m apart: r 30, margin 19). Sam 2 is 12 m nearer than Sam 1: more than the member-level 8 m, less than the camp's.
    camp::Env e;e.members={at(-30,0),at(30,0)};const auto g=camp::gateFor(e);
    const std::vector<Sam> sams={{1,{30,20,0}},{2,{30,8,0}}};
    Run plain;plain.place={30,0,0};CHECK(plain.go(sams,nullptr,3000)==Why::Nearer);                        // the member-level rule hands it over
    Run gated;gated.place={30,0,0};CHECK(gated.go(sams,&g,3000)==Why::None&&gated.t2.of(Key)==1);        // the camp's margin keeps it
    const std::vector<Sam> farther={{1,{30,60,0}},{2,{30,8,0}}};                                         // 52 m nearer: beyond the margin, it goes
    Run far;far.place={30,0,0};CHECK(far.go(farther,&g,3000)==Why::Nearer&&far.t2.of(Key)==2);
}
void engageDistance(){
    camp::Env tight;tight.members={at(0,0),at(2,0)};const auto gt=camp::gateFor(tight);   // r 10: engage 40
    camp::Env wide;wide.members={at(-100,0),at(100,0)};const auto gw=camp::gateFor(wide); // r 100: engage 130
    const std::vector<Sam> sams={{1,{100,300,0}},{2,{100,100,0}}};                          // Sam 2 is 100 m from the nearer member of the wide camp
    Run a;CHECK(a.go(sams,&gt,3000)==Why::None&&a.t2.of(Key)==1);                          // 141 m from a tight camp: not engaged, it stays
    Run b;CHECK(b.go(sams,&gw,3000)==Why::Nearer&&b.t2.of(Key)==2);                        // 100 m from a wide one (130): engaged
    Run c;CHECK(c.go(sams,nullptr,3000)==Why::None);                                        // the member-level EngageM (80 m) would not
}
void nearestMember(){
    // Two members 200 m apart; each Sam stands by one: neither is nearer the camp, so it stays with player 1.
    camp::Env e;e.members={at(-100,0),at(100,0)};const auto g=camp::gateFor(e);
    Run r;CHECK(r.go({{1,{-100,5,0}},{2,{100,5,0}}},&g,5000)==Why::None&&r.t2.of(Key)==1);
    // Sam 1 stands 60 m off the camp; Sam 2 stands by the member at the far end of it, 100 m from the member's own place at (0,0): the camp's
    // nearest-member distance says Sam 2 is at the camp, the member's own place says it is 100 m away (further than EngageM, no candidate).
    Run edge;CHECK(edge.go({{1,{-100,200,0}},{2,{100,3,0}}},&g,3000)==Why::Nearer);
    Run own;CHECK(own.go({{1,{-100,200,0}},{2,{100,3,0}}},nullptr,3000)==Why::None);
}
void blocks(){
    camp::Env e=calmCamp();e.members[1].phase=5;const auto alert=camp::gateFor(e);
    const std::vector<Sam> sams={{1,{200,0,0}},{2,{5,0,0}}};
    Run a;CHECK(a.go(sams,&alert,5000)==Why::None&&a.t2.of(Key)==1);                        // a Sam merely nearer does not take an alerted camp
    const auto calm=camp::gateFor(calmCamp());
    Run c;CHECK(c.go(sams,&calm,5000)==Why::Nearer&&c.t2.of(Key)==2);                       // the same camp calm: it goes
    // The hold: the camp changed hands 5 s ago; Sam 2's lead is real and old, the camp keeps it for 15 s.
    camp::Env h=calmCamp();h.sinceChangeMs=5000;const auto held=camp::gateFor(h);
    Run hr;CHECK(hr.go(sams,&held,5000)==Why::None);
    h.sinceChangeMs=camp::HoldMs;const auto open=camp::gateFor(h);
    Run ho;CHECK(ho.go(sams,&open,5000)==Why::Nearer);
    // The keep after a real hand-over: Table::lastChange sees it, and game 1's turn back waits the camp's hold, not the member's 2.5 s.
    Table one;uint64_t now=100000;one.track(Key,1,now,Group);one.heard(Key,1,0,now);
    const std::vector<Sam> sams1={{1,{5,0,0}},{2,{300,0,0}}};
    CHECK(one.lastChange(Group)==0&&one.lastChange(0)==0);
    one.decide(Key,Vec3{0,0,0},sams1,1,now);CHECK(one.mine(Key,1));
    one.heard(Key,2,1,now+10);CHECK(one.of(Key)==2&&one.lastChange(Group)==now+10);        // player 2 claimed it (heard)
    CHECK(one.lastChange(Group+1)==0);
    auto g=camp::gateFor(calmCamp());
    uint64_t t=now+10;Why w=Why::None;
    for(int i=0;i<20;++i){t+=200;one.heard(Key,2,1,t);w=one.decide(Key,Vec3{0,0,0},sams1,1,t,&g);if(w!=Why::None)break;}
    CHECK(w==Why::None&&one.of(Key)==2);                                                    // 4 s on: the member-level 2.5 s keep is over, the camp's 15 s hold is not
    Table two;two.track(Key,1,now,Group);two.heard(Key,1,0,now);two.heard(Key,2,1,now+10);t=now+10;w=Why::None;
    for(int i=0;i<20;++i){t+=200;two.heard(Key,2,1,t);w=two.decide(Key,Vec3{0,0,0},sams1,1,t,nullptr);if(w!=Why::None)break;}
    CHECK(w==Why::Nearer&&two.of(Key)==1);                                                  // without the camp the same table took it back inside 4 s
}
void unableNotBlocked(){
    camp::Env e=calmCamp();e.members[1].phase=5;const auto g=camp::gateFor(e);
    std::vector<Sam> sams={{1,{5,0,0},false},{2,{50,0,0}}};                                // the authority's Sam is down: any able Sam takes it
    Run r;CHECK(r.go(sams,&g,3000)==Why::Unable&&r.t2.of(Key)==2);
}
void threat(){
    const std::vector<Sam> sams={{1,{30,0,0}},{2,{20,0,0}}};                                // only 10 m nearer: the 15 m margin alone would not hand it over
    const auto calm=camp::gateFor(calmCamp());
    Run n;CHECK(n.go(sams,&calm,3000)==Why::None);
    Run r;r.t2.threat(Key,2,4,r.now);CHECK(r.go(sams,&calm,3000)==Why::Threat&&r.t2.of(Key)==2);   // a hit hands a calm camp over
    camp::Env f=calmCamp();f.members[1].phase=5;const auto ga=camp::gateFor(f);
    Run alert;alert.t2.threat(Key,2,4,alert.now);CHECK(alert.go(sams,&ga,3000)==Why::Threat&&alert.t2.of(Key)==2);   // an alerted camp still goes to the Sam that hit it
    Run alertNear;CHECK(alertNear.go(sams,&ga,3000)==Why::None);                                     // ...but not to one that is only nearer (10 m: no margin either)
    camp::Env h=calmCamp();h.flips=camp::FlipMax;const auto gf=camp::gateFor(h);
    Run flap;flap.t2.threat(Key,2,4,flap.now);CHECK(flap.go(sams,&gf,3000)==Why::None&&flap.t2.of(Key)==1);   // a flapping camp holds still even for a hit
}
void pauseKeep(){
    camp::Env e=calmCamp();e.authorityPaused=true;const auto g=camp::gateFor(e);
    const std::vector<Sam> sams={{2,{5,0,0}}};                                               // player 1's Sam is not shown here: only silence can end its hold
    Run r;CHECK(r.go(sams,&g,20000,false)==Why::None&&r.t2.of(Key)==1);                      // 20 s of silence from a paused game: still its
    Run open;CHECK(open.go(sams,nullptr,20000,false)==Why::Stale&&open.t2.of(Key)==2);       // not paused: the stale rule takes it
    const auto plain=camp::gateFor(calmCamp());
    Run beyond;CHECK(beyond.go(sams,&plain,20000,false)==Why::Stale);                        // the keep over: the ordinary rules
}
void unloaded(){
    camp::Env e=calmCamp();e.members[0].phase=5;e.loaded=false;
    const std::vector<Sam> sams={{1,{200,0,0}},{2,{5,0,0}}};
    const auto g=camp::gateFor(e);Run r;CHECK(r.go(sams,&g,5000)==Why::Nearer);               // an unloaded camp's stale alert does not hold it
}
}
int main(){formulas();alertGate();otherGates();gateFields();spreadMargin();engageDistance();nearestMember();blocks();unableNotBlocked();threat();pauseKeep();unloaded();
    if(!failures){std::puts("authority camp tests passed");}
    return failures?1:0;}
