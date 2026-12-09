// The pure rules of a frozen, driven enemy puppet (enemypuppet_rules.h): entry refusals, the lease, the cutscene hold, the weapon flag, the slot
// book and the interest priority, the far placement of an unloaded copy. The rules are Stranded Together's (pinned commit 937adbe,
// native/mod/enemy_rules.hpp, tests/enemy_rules_tests.cpp); the scenarios are written for this mod's N-player model.
#include "enemypuppet_rules.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::enemypuppet;
namespace {
void entry(){
    EligibleIn e;CHECK(eligible(e)==Refusal::Ok);
    auto t=[&](auto set,Refusal want){EligibleIn x;set(x);CHECK(eligible(x)==want);};
    t([](EligibleIn& x){x.mine=true;},Refusal::Mine);
    t([](EligibleIn& x){x.cutscene=true;},Refusal::Cutscene);
    t([](EligibleIn& x){x.ownerDown=true;},Refusal::OwnerDown);
    t([](EligibleIn& x){x.fresh=false;},Refusal::Stale);
    t([](EligibleIn& x){x.realized=false;},Refusal::NotRealized);
    t([](EligibleIn& x){x.dead=true;},Refusal::Dead);
    t([](EligibleIn& x){x.hiddenOrAsleep=true;},Refusal::HiddenOrAsleep);        // Occupied{1} would show and wake it
    t([](EligibleIn& x){x.heldHere=true;},Refusal::HeldHere);                    // never end the game's own sequence hold
    t([](EligibleIn& x){x.inVehicle=true;},Refusal::InVehicle);
    t([](EligibleIn& x){x.ownerRealized=false;},Refusal::OwnerUnrealized);
    t([](EligibleIn& x){x.ownerHidden=true;},Refusal::OwnerHidden);
    t([](EligibleIn& x){x.entryErrM=EntryErrMaxM+1;},Refusal::EntryFar);
    t([](EligibleIn& x){x.entryErrM=EntryErrMaxM;},Refusal::Ok);
    t([](EligibleIn& x){x.ownerFarM=200;x.ownerSamM=201;},Refusal::OwnerFar);
    t([](EligibleIn& x){x.ownerFarM=200;x.ownerSamM=200;},Refusal::Ok);
    t([](EligibleIn& x){x.ownerFarM=0;x.ownerSamM=5000;},Refusal::Ok);               // the cap is off
    t([](EligibleIn& x){x.interested=false;},Refusal::OutOfInterest);
    t([](EligibleIn& x){x.slotFree=false;},Refusal::SlotsFull);
    t([](EligibleIn& x){x.retryWait=true;},Refusal::RetryWait);
    // The order: a cutscene refuses before anything else but this game's own hold.
    EligibleIn all;all.cutscene=all.dead=all.hiddenOrAsleep=true;CHECK(eligible(all)==Refusal::Cutscene);
    all.mine=true;CHECK(eligible(all)==Refusal::Mine);
    for(unsigned i=0;i<unsigned(Refusal::Count);++i)CHECK(std::string(text(Refusal(i))).size()>1);
}
LeaseIn frozen(){LeaseIn l;l.frozenByUs=true;return l;}
void leaseRules(){
    CHECK(lease(LeaseIn{})==Lease::None);                                            // never touch what we did not freeze
    CHECK(lease(frozen())==Lease::Keep);
    auto l=frozen();l.hold=true;CHECK(lease(l)==Lease::Hold);
    l.bit14Now=false;CHECK(lease(l)==Lease::Hold);                                   // a cutscene holds everything first
    l=frozen();l.bit14Now=false;CHECK(lease(l)==Lease::ForgetTaken&&!releases(lease(l)));   // a game sequence took it: nothing posted
    l.off=true;CHECK(lease(l)==Lease::ForgetTaken);                                  // not even for off
    l=frozen();l.off=true;CHECK(lease(l)==Lease::ReleaseOff&&releases(lease(l)));
    l=frozen();l.mine=true;CHECK(lease(l)==Lease::ReleaseMine);
    l=frozen();l.realized=false;CHECK(lease(l)==Lease::ReleaseUnrealized);
    l=frozen();l.distM=NearM;l.frameAgeMs=SilenceNearMs;CHECK(lease(l)==Lease::Keep);
    l.frameAgeMs=SilenceNearMs+1;CHECK(lease(l)==Lease::ReleaseSilence);
    l.distM=NearM+1;CHECK(lease(l)==Lease::Keep);                                    // a far copy waits longer
    l.frameAgeMs=SilenceFarMs+1;CHECK(lease(l)==Lease::ReleaseSilence);
    l=frozen();l.inVehicle=true;CHECK(lease(l)==Lease::ReleaseVehicle);
    l=frozen();l.ownerGuard=true;l.ownerRealized=false;CHECK(lease(l)==Lease::ReleaseOwnerUnrealized);
    l=frozen();l.ownerGuard=true;l.ownerHidden=true;CHECK(lease(l)==Lease::ReleaseOwnerHidden);
    l=frozen();l.ownerRealized=false;l.ownerHidden=true;CHECK(lease(l)==Lease::Keep);   // the frame bits count only while the guard reads them
    l=frozen();l.ownerFarM=100;l.ownerSamM=101;CHECK(lease(l)==Lease::ReleaseOwnerFar);
    l=frozen();l.distM=l.radiusM+RangeSlackM;CHECK(lease(l)==Lease::Keep);
    l.distM+=1;CHECK(lease(l)==Lease::ReleaseRange);
    for(int i=0;i<14;++i)CHECK(std::string(text(Lease(i))).size()>1);
    CHECK(keepOwnerHidden(true,100,true,true)&&!keepOwnerHidden(false,0,true,true)&&!keepOwnerHidden(true,OwnerHiddenStaleMs+1,true,true)
        &&!keepOwnerHidden(true,100,false,true)&&!keepOwnerHidden(true,100,true,false));
    CHECK(releaseAs(true)==ReleaseAs::HideSleep&&releaseAs(false)==ReleaseAs::Alive);   // a dead authority's copy is never given back alive
}
void cutscene(){
    CutsceneHold h;
    CHECK(h.step(false,0)==0);
    CHECK(h.step(true,1000)==1&&h.step(true,2000)==1);
    CHECK(h.step(false,3000)==1);                                                    // the cutscene ended: held 2 s more
    CHECK(h.step(false,4999)==1);
    CHECK(h.step(false,5000)==2);                                                    // released once
    CHECK(h.step(false,5001)==0&&h.step(false,9000)==0);
    CHECK(h.step(true,10000)==1&&h.step(false,10100)==1&&h.step(true,10500)==1&&h.step(false,10600)==1&&h.step(false,12600)==2);   // a second cutscene restarts it
}
void weapon(){
    CHECK(restoreWeapon(0,1,1,0));
    CHECK(!restoreWeapon(1,1,1,0));                                                  // it was set before our freeze: not ours
    CHECK(!restoreWeapon(0,0,1,0));                                                  // nothing to put back
    CHECK(!restoreWeapon(0,1,3,0)&&!restoreWeapon(0,1,4,0)&&!restoreWeapon(0,1,5,0));   // dead, down or removed: the game set it
    CHECK(!restoreWeapon(0,1,1,1)&&!restoreWeapon(0,1,1,2));                         // hidden or asleep
}
void slots(){
    Slots s;
    std::vector<SlotCand> c={{1,50},{2,30},{3,100},{4,200},{5,10,false},{6,-1},{0,5}};
    s.update(c,12);
    CHECK(s.used()==3&&s.has(1)&&s.has(2)&&s.has(3)&&!s.has(4)&&!s.has(5)&&!s.has(6));   // within 120 m, realized, known, a key
    CHECK(s.keys()[0]==2&&s.keys()[1]==1&&s.keys()[2]==3);                              // nearest first
    s.update(c,2);CHECK(s.used()==2&&s.has(2)&&s.has(1)&&!s.has(3));                    // the cap
    s.update(c,SlotsMax+100);CHECK(s.used()==3);
    s.update(c,0);CHECK(s.used()==0);
    // hysteresis: a member keeps its slot to 130 m and ranks 10 m nearer; a non-member needs 120 m
    s.update({{7,100}},4);CHECK(s.has(7));
    s.update({{7,125}},4);CHECK(s.has(7));                                              // 125 m: kept
    s.update({{7,131}},4);CHECK(!s.has(7));
    s.update({{8,125}},4);CHECK(!s.has(8));                                             // 125 m: not taken
    s.update({{8,100},{9,95}},1);CHECK(s.has(9));
    s.update({{8,100},{9,105}},1);CHECK(s.has(9)&&!s.has(8));                           // 9 keeps the slot: it ranks 10 m nearer, 95 < 100
    s.reset();CHECK(s.used()==0);
    // equal distances: the lower key
    s.update({{12,50},{11,50}},1);CHECK(s.has(11));
    CHECK(priorityFor(0)==4&&priorityFor(30)==4&&priorityFor(31)==2&&priorityFor(60)==2&&priorityFor(61)==1&&priorityFor(InterestM+HystM)==1
        &&priorityFor(InterestM+HystM+1)==0&&priorityFor(-1)==0);
}
void farPlace(){
    CHECK(farDue(false,100,5,500)&&!farDue(true,100,5,500));                            // only an unrealized copy
    CHECK(!farDue(false,-1,5,500)&&!farDue(false,FreshMs,5,500)&&!farDue(false,100,0.5,500)&&!farDue(false,100,5,499));
    CHECK(farRestore(false,true,FarRestoreSilenceMs,false)&&farRestore(false,true,-1,false)&&farRestore(false,true,0,true));
    CHECK(!farRestore(false,true,100,false)&&!farRestore(true,true,5000,true)&&!farRestore(false,false,5000,true));
}
}
int main(){entry();leaseRules();cutscene();weapon();slots();farPlace();
    if(!failures){std::puts("enemy puppet rules tests passed");}
    return failures?1:0;}
