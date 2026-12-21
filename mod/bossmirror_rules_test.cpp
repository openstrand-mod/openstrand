// The pure rules of a story boss copy (bossmirror_rules.h): entry, placing, holding, releasing, the defeat hold, the gauge, and the
// gates for a hit a visitor landed. Ported from Stranded Together's boss_share_rules tests in spirit; written for this mod.
#include "bossmirror_rules.h"
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::bossmirror;
namespace {
GuestIn ready(){GuestIn g;g.shared=true;g.realized=true;g.frameAgeMs=100;g.ownerDistM=10;return g;}
void entry(){
    CHECK(guestStep(ready()).v==Verdict::Freeze);
    auto g=ready();g.shared=false;CHECK(guestStep(g).why==Why::NotShared);
    g=ready();g.dead=true;CHECK(guestStep(g).why==Why::Dead&&guestStep(g).v==Verdict::None);
    g=ready();g.cutscene=true;CHECK(guestStep(g).why==Why::Cutscene);
    g=ready();g.gameOccupied=true;CHECK(guestStep(g).why==Why::Occupied);            // never end the game's own hold
    g=ready();g.hidden=true;CHECK(guestStep(g).why==Why::Hidden);                    // Occupied{1} would show and wake it
    g=ready();g.frameAgeMs=-1;CHECK(guestStep(g).why==Why::NoFrame);
    g=ready();g.frameAgeMs=FreshMs;CHECK(guestStep(g).why==Why::Stale);
    g=ready();g.frameAgeMs=FreshMs-1;CHECK(guestStep(g).v==Verdict::Freeze);
    g=ready();g.ownerDistM=EntryMaxDistM+1;CHECK(guestStep(g).why==Why::TooFar);
    g=ready();g.ownerDistM=-1;CHECK(guestStep(g).why==Why::TooFar);
    g=ready();g.retryWait=true;CHECK(guestStep(g).why==Why::RetryWait);
    g=ready();g.phaseOk=false;CHECK(guestStep(g).why==Why::Phase);
}
void frozen(){
    GuestIn g=ready();g.frozen=true;
    CHECK(guestStep(g).v==Verdict::Place);
    g.frameAgeMs=FreshMs;CHECK(guestStep(g).v==Verdict::Hold);                       // late frames: held where it is
    g.frameAgeMs=LostMs;CHECK(guestStep(g).v==Verdict::Release);
    g.frameAgeMs=-1;CHECK(guestStep(g).v==Verdict::Release);
    g=ready();g.frozen=true;g.cutscene=true;CHECK(guestStep(g).v==Verdict::Hold);
    g=ready();g.frozen=true;g.notHolding=true;CHECK(guestStep(g).v==Verdict::Release&&guestStep(g).why==Why::NotHolding);
    g=ready();g.frozen=true;g.occupied=false;CHECK(guestStep(g).v==Verdict::Refreeze);
    g.refreezeOk=false;CHECK(guestStep(g).v==Verdict::Release&&guestStep(g).why==Why::RefreezeGivenUp);
    g=ready();g.frozen=true;g.phaseOk=false;g.phaseBadMs=PhaseHoldMs-1;CHECK(guestStep(g).v==Verdict::Hold);
    g.phaseBadMs=PhaseHoldMs;CHECK(guestStep(g).v==Verdict::Release);
    g=ready();g.frozen=true;g.realized=false;CHECK(guestStep(g).v==Verdict::Release);
}
void defeat(){
    GuestIn g=ready();g.frozen=true;g.defeated=true;
    CHECK(guestStep(g).v==Verdict::Place&&guestStep(g).why==Why::Defeated);
    g.frameAgeMs=-1;CHECK(guestStep(g).v==Verdict::Hold);                            // frames stop: held, not released
    g.frameAgeMs=100;g.connected=false;CHECK(guestStep(g).v==Verdict::Release);
    g.connected=true;g.defeatMs=DefeatHoldMaxMs;CHECK(guestStep(g).v==Verdict::Release);
    g.defeatMs=0;g.occupied=false;CHECK(guestStep(g).v==Verdict::Refreeze);
    g.refreezeOk=false;CHECK(guestStep(g).v==Verdict::Hold);                         // never given up in a defeat
    const auto& cliff=profile(Kind::Cliff);const auto& higgs=profile(Kind::Higgs);
    CHECK(defeatLatch(cliff,true,false,true,false,2));
    CHECK(defeatLatch(cliff,true,false,true,true,0));
    CHECK(!defeatLatch(cliff,true,true,true,true,2));                                 // latches once
    CHECK(!defeatLatch(cliff,false,false,true,true,2));
    CHECK(!defeatLatch(cliff,true,false,false,true,2));                               // a frame of another boss
    CHECK(!defeatLatch(higgs,true,false,true,true,2));                                // Higgs has no defeat hold
    CHECK(gaugeValue(true,500)==0&&gaugeValue(false,500)==500);
    CHECK(defeatHide(true,LostMs,false)&&!defeatHide(true,LostMs-1,false)&&!defeatHide(true,LostMs,true)&&!defeatHide(false,LostMs,false));
}
void band_(){
    CHECK(band(0.01,1,1000,0)==Drive::None);
    CHECK(band(0.01,5,1000,0)==Drive::Set);
    CHECK(band(1.9,0,1000,0)==Drive::Set);
    CHECK(band(2.1,0,1000,0)==Drive::Teleport);
    CHECK(band(2.1,0,1000,600)==Drive::Set);                                          // a teleport gap of 500 ms
    CHECK(band(2.1,0,1000,500)==Drive::Teleport);
    CHECK(!notHolding(10,3)&&notHolding(10.1,3)&&!notHolding(50,2));
}
void gates(){
    RefreezeGate r;CHECK(r.ok(0));r.note(0);CHECK(!r.ok(500)&&r.ok(1000));r.note(1000);r.note(2000);CHECK(!r.ok(3500));    CHECK(r.ok(11001));                                                                // the window passed
    CHECK(frameAccept(false,0,5,0)&&frameAccept(true,10,11,5)&&!frameAccept(true,10,9,100)&&frameAccept(true,10,9,LostMs+1));
    CHECK(frameAccept(true,1000,1,100)&&frameAccept(true,0xfffffffeu,2,100));          // restarted sequence, wrap
    CHECK(clampLife(0,100)==1&&clampLife(-5,100)==1&&clampLife(500,100)==100&&clampLife(50,100)==50);
    CHECK(clampLife(NAN,100)==-1&&clampLife(5,0)==-1&&clampLife(5,1e9f)==-1);
    CHECK(gaugeDue(-1,10)&&!gaugeDue(10,10.4f)&&gaugeDue(10,11)&&!gaugeDue(0,-1));
    CHECK(hiddenFollow(true,false,false)==Hide::Hide&&hiddenFollow(false,true,true)==Hide::Show&&hiddenFollow(false,true,false)==Hide::None&&hiddenFollow(true,true,true)==Hide::None);
    const auto& higgs=profile(Kind::Higgs);const auto& cliff=profile(Kind::Cliff);
    CHECK(showAfterRelease(higgs,true,true,false)&&!showAfterRelease(cliff,true,true,false)&&!showAfterRelease(higgs,true,true,true));
    CHECK(releaseUndoBits(higgs,true,true)==2&&releaseUndoBits(cliff,true,true)==3&&releaseUndoBits(higgs,false,false)==3);
}
HitIn good(Kind k=Kind::Cliff){HitIn h;h.kind=k;h.shared=true;h.idOk=true;h.realized=true;h.state=1;h.phase=1;h.distM=2;h.attack=k==Kind::Cliff?0x47:0x104;h.amount=10;h.life=500;return h;}
void hits(){
    CHECK(hitGate(good())==HitR::Applied&&hitGate(good(Kind::Higgs))==HitR::Applied);
    auto h=good();h.shared=false;CHECK(hitGate(h)==HitR::NotShared);
    h=good();h.idOk=false;CHECK(hitGate(h)==HitR::WrongId);
    h=good();h.state=2;CHECK(hitGate(h)==HitR::Dead);
    h=good();h.phase=3;CHECK(hitGate(h)==HitR::Phase3);
    h=good(Kind::Higgs);h.phase=3;CHECK(hitGate(h)==HitR::Phase3);
    h=good();h.asleep=true;CHECK(hitGate(h)==HitR::Asleep);
    h=good();h.immune=true;CHECK(hitGate(h)==HitR::Immune);
    h=good();h.distM=ApplyMaxM+.1;CHECK(hitGate(h)==HitR::TooFar);
    h=good();h.distM=-1;CHECK(hitGate(h)==HitR::TooFar);
    h=good();h.attack=0x180;CHECK(hitGate(h)==HitR::Attack);                          // aim target
    h=good();h.attack=0;CHECK(hitGate(h)==HitR::Attack);
    h=good();h.attack=0x18d;CHECK(hitGate(h)==HitR::Attack);
    h=good(Kind::Higgs);h.attack=0x47;CHECK(hitGate(h)==HitR::Attack);                // not on his list
    h=good(Kind::Higgs);h.attack=0x15c;CHECK(hitGate(h)==HitR::Applied);
    h=good();h.amount=HitAmountMax+1;CHECK(hitGate(h)==HitR::Values);
    h=good();h.amount=-1;CHECK(hitGate(h)==HitR::Values);
    h=good();h.rateOk=false;CHECK(hitGate(h)==HitR::Rate);
    h=good();h.life=1;CHECK(hitGate(h)==HitR::Lethal);                                // guard on: life at 1
    h.lethalAllowed=true;CHECK(hitGate(h)==HitR::Applied);
    h=good(Kind::Higgs);h.phase=1;h.life=0;CHECK(hitGate(h)==HitR::Lethal);
    h.life=0.5f;CHECK(hitGate(h)==HitR::Applied);                                     // phases 0 and 1 floor at 0: a hit may end the phase
    h=good(Kind::Higgs);h.phase=2;h.life=1;CHECK(hitGate(h)==HitR::Lethal);
    HitRate rate;for(int i=0;i<10;++i){CHECK(rate.ok(i*10));rate.note(i*10);}
    CHECK(!rate.ok(100)&&!rate.ok(999)&&rate.ok(1000));
    CHECK(lethalRoom(1,10)==0&&lethalRoom(101,10)==10&&lethalRoom(NAN,10)==0&&lethalRoom(101,0)==1.0);
    CHECK(lifeCoef(1,1)==1&&lifeCoef(0.1f,10)==10&&lifeCoef(5,4)==20&&lifeCoef(-1,1)==100&&lifeCoef(100,1)==100);
    CHECK(damageScale(0)==1&&damageScale(1)==1&&std::fabs(damageScale(2)-1.f/1.5f)<1e-6f&&std::fabs(damageScale(3)-0.5f)<1e-6f&&damageScale(100)==ScaleMin);
    CHECK(damageScale(2)<1&&damageScale(5)<damageScale(2));
    CHECK(sanitizeScale(NAN)==1.f&&sanitizeScale(0.f)==1.f&&sanitizeScale(-0.5f)==1.f&&sanitizeScale(1.f)==1.f&&sanitizeScale(2.f)==1.f);
    CHECK(std::fabs(sanitizeScale(0.01f)-ScaleMin)<1e-6f&&std::fabs(sanitizeScale(0.5f)-0.5f)<1e-6f);
    CHECK(std::fabs(scaleDamage(505.f,damageScale(2))-505.f/1.5f)<1e-3f&&scaleDamage(505.f,1.f)==505.f&&scaleDamage(505.f,2.f)==505.f);
    CHECK(scaleDamage(0.f,0.5f)==0.f&&scaleDamage(-5.f,0.5f)==-5.f&&std::isnan(scaleDamage(NAN,0.5f)));
    CHECK(scaleDamage(1e-38f,0.1f)>0.f);
    CHECK(pointUsable(1,2,3)&&pointUsable(0,0,1)&&!pointUsable(0,0,0)&&!pointUsable(NAN,0,0)&&!pointUsable(1,INFINITY,0));
    // the copy's real defeat: the game's own death, not a life of 0 (Cliff's sections, Higgs's phases 0 and 1)
    CHECK(!copyDefeatDone(Kind::Cliff,true,false,0,false)&&copyDefeatDone(Kind::Cliff,true,true,0,false));
    CHECK(!copyDefeatDone(Kind::Higgs,true,false,0,false)&&!copyDefeatDone(Kind::Higgs,true,false,2,false)&&copyDefeatDone(Kind::Higgs,true,false,3,false));
    CHECK(copyDefeatDone(Kind::Cliff,true,false,0,true)&&copyDefeatDone(Kind::Higgs,false,false,0,false));
    CHECK(cliffLastSection(0.25f)==3&&cliffLastSection(1.f)==0&&cliffLastSection(0.5f)==1&&cliffLastSection(0.f)==0&&cliffLastSection(NAN)==0&&cliffLastSection(0.01f)==0);
    CHECK(copyDefeatLower(10500.f,14000.f)&&!copyDefeatLower(CopyDefeatLife,14000.f)&&!copyDefeatLower(10.f,0.f));
    // a copy's death: Higgs's phase 2 needs the game's own kind-6 finish; other phases take a normal hit
    CHECK(copyDefeatKind(Kind::Higgs,2)==HitKindHiggsFinish&&copyDefeatKind(Kind::Higgs,0)==HitKindNone&&copyDefeatKind(Kind::Higgs,1)==HitKindNone);
    CHECK(copyDefeatKind(Kind::Cliff,2)==HitKindNone&&copyDefeatKind(Kind::Cliff,0)==HitKindNone);
    CHECK(holdUnreadCopy(true,true)&&!holdUnreadCopy(true,false)&&!holdUnreadCopy(false,true)&&!holdUnreadCopy(false,false));
    // the visitor's frozen copy is given the owner's Higgs phase (0..2 only; 3 is the ending, never written)
    CHECK(phaseToSet(Kind::Higgs,1,0)==1&&phaseToSet(Kind::Higgs,0,2)==0&&phaseToSet(Kind::Higgs,2,1)==2);
    CHECK(phaseToSet(Kind::Higgs,1,1)==-1&&phaseToSet(Kind::Higgs,3,2)==-1&&phaseToSet(Kind::Higgs,-1,0)==-1&&phaseToSet(Kind::Higgs,1,3)==-1&&phaseToSet(Kind::Higgs,1,-1)==-1);
    CHECK(phaseToSet(Kind::Cliff,1,0)==-1);
    // a relayed kind-6 finish: Higgs's phase 2 only, accepted even at the floor (it is the ending, not damage)
    auto fin=good(Kind::Higgs);fin.finish=true;fin.phase=2;fin.life=1;CHECK(hitGate(fin)==HitR::Applied);
    fin.phase=1;CHECK(hitGate(fin)==HitR::Finish);
    fin.phase=0;CHECK(hitGate(fin)==HitR::Finish);
    fin=good(Kind::Cliff);fin.finish=true;fin.phase=2;CHECK(hitGate(fin)==HitR::Finish);
    fin=good(Kind::Higgs);fin.finish=true;fin.phase=2;fin.attack=0x47;CHECK(hitGate(fin)==HitR::Attack);   // the attack list still holds
    fin=good(Kind::Higgs);fin.finish=true;fin.phase=2;fin.attack=0;CHECK(hitGate(fin)==HitR::Attack);      // the player's Tarry entry's 0 is normalised by the relay
    fin=good(Kind::Higgs);fin.finish=true;fin.phase=2;fin.rateOk=false;CHECK(hitGate(fin)==HitR::Rate);
    CHECK(finishHit(Kind::Higgs,HitKindHiggsFinish)&&!finishHit(Kind::Cliff,HitKindHiggsFinish)&&!finishHit(Kind::Higgs,0));
    CHECK(profile(Kind::Cliff).gauge&&!profile(Kind::Higgs).gauge&&text(HitR::Lethal)[0]=='l'&&text(Why::Phase)[0]=='a');
    CHECK(std::string(text(HitR::Finish))=="a finish that is not Higgs's phase 2");
}
}
int main(){entry();frozen();defeat();band_();gates();hits();
    if(failures){std::fprintf(stderr,"bossmirror rules: %u failure(s)\n",failures);return 1;}
    std::puts("bossmirror rules: entry, placing, holding, defeat hold, gauge and hit gates hold");return 0;}
