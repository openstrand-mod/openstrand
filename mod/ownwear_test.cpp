// The own-wear diagnostic (ownwear.h): which lines are written at which moments, and that a quiet porter costs no lines.
#include "ownwear.h"
#include <iostream>
#include "../common/test_support.h"
using namespace mod::ownwear;
namespace {
Sample suit(uint64_t world=1){Sample s;s.world=world;s.variantRead=true;s.worn=0;s.wanted=0;s.variantName="suit";s.gearRead=true;s.pieces=6;s.backpack=true;s.settled=true;return s;}
Sample naked(uint64_t world=1){Sample s=suit(world);s.worn=4;s.wanted=4;s.suspect=true;s.variantName="naked";s.pieces=0;s.backpack=false;return s;}
bool has(const std::vector<std::string>& v,const char* text){for(auto& l:v)if(l.find(text)!=std::string::npos)return true;return false;}
}
int main(){try{
    // The first look in a world is written once; the same look again is quiet.
    {Watch w;auto a=w.step(suit(),0);REQUIRE(a.size()==1&&has(a,"first look in this world")&&has(a,"6 worn pieces, backpack yes")&&has(a,"body variant 0 (suit)"));
     unsigned follows=0;
     for(uint64_t t=1000;t<120000;t+=1000){auto l=w.step(suit(),t);if(!l.empty()){++follows;REQUIRE(l.size()==1&&has(l,"s after first look in this world"));}}
     REQUIRE(follows==2);}   // 5 s and 30 s after the first look, then quiet
    // A new world, a game event and a load are each written, as is the same moment 5 s and 30 s later (settled), and no more.
    {Watch w;w.step(suit(),0);
     auto b=w.step(suit(2),10000);REQUIRE(b.size()==1&&has(b,"a new world"));
     Sample ev=suit(2);ev.inEvent=true;ev.settled=false;ev.gearRead=false;
     auto c=w.step(ev,11000);REQUIRE(c.size()==1&&has(c,"a game event began")&&has(c,"worn gear not read (not settled)"));
     REQUIRE(w.step(ev,13000).empty());
     auto d=w.step(suit(2),14000);REQUIRE(d.size()==1&&has(d,"a game event is over"));
     REQUIRE(w.step(suit(2),18000).empty());
     auto e=w.step(suit(2),19500);REQUIRE(e.size()==1&&has(e,"5 s after a game event is over"));
     REQUIRE(w.step(suit(2),40000).empty());
     auto f=w.step(suit(2),44500);REQUIRE(f.size()==1&&has(f,"30 s after a game event is over"));
     REQUIRE(w.step(suit(2),80000).empty());
     Sample ld=suit(2);ld.loading=true;ld.settled=false;ld.gearRead=false;REQUIRE(has(w.step(ld,90000),"a load began"));}
    // A change is written with the last transition: the variant, the worn pieces, the backpack; an unreadable look is not a change.
    {Watch w;w.step(suit(),0);w.step(suit(),40000);
     Sample un=suit();un.variantRead=false;un.gearRead=false;REQUIRE(w.step(un,41000).empty());REQUIRE(w.step(suit(),42000).empty());
     auto a=w.step(naked(),43000);REQUIRE(has(a,"the body variant changed from 0 to 4"));
     Watch g;g.step(suit(),0);g.step(suit(),40000);Sample lost=suit();lost.pieces=5;lost.backpack=false;
     auto b=g.step(lost,41000);REQUIRE(b.size()==1&&has(b,"the worn gear changed from 6 pieces, backpack yes to 5 pieces, backpack no")&&has(b,"last transition: first look in this world 41 s ago"));
     Watch h;h.step(suit(),0);h.step(suit(),40000);Sample unsettled=suit();unsettled.settled=false;unsettled.pieces=0;REQUIRE(h.step(unsettled,41000).empty());}   // gear is not trusted before it settles
    // A porter who stays bare is warned about now and then, at most MostWarnings times per world; a new world starts again.
    {Watch w;w.step(naked(),0);unsigned warned=0;
     for(uint64_t t=1000;t<1000+WarnEveryMs*12;t+=1000){if(has(w.step(naked(),t),"warning"))++warned;}
     REQUIRE(warned==MostWarnings);
     auto n=w.step(naked(2),WarnEveryMs*13);REQUIRE(has(n,"a new world"));
     unsigned again=0;
     for(uint64_t t=1;t<=WarnEveryMs*2+1000;t+=1000){if(has(w.step(naked(2),WarnEveryMs*13+t),"warning"))++again;}
     REQUIRE(again>=1);}
    // No pieces while settled and long after the transition is bare too (a suit variant, nothing worn).
    {Watch w;w.step(suit(),0);Sample bare=suit();bare.pieces=0;bare.backpack=false;unsigned warned=0;
     for(uint64_t t=1000;t<200000;t+=1000){if(has(w.step(bare,t),"warning"))++warned;}
     REQUIRE(warned>=1);}
    // Right after a transition the gear has not settled yet: no warning before the 30 s follow-up.
    {Watch w;w.step(suit(),0);Sample ev=suit();ev.inEvent=true;ev.settled=false;ev.gearRead=false;
     w.step(ev,100000);w.step(suit(),101000);   // event over at 101 s
     Sample bare=suit();bare.pieces=0;bare.backpack=false;
     for(uint64_t t=102000;t<130000;t+=1000)REQUIRE(!has(w.step(bare,t),"warning"));
     bool later=false;for(uint64_t t=130000;t<200000;t+=1000){if(has(w.step(bare,t),"warning"))later=true;}
     REQUIRE(later);}
    // The budget: a flapping porter writes at most MostLines per window, and says how many he did not write.
    {Watch w;unsigned written=0;uint64_t t=0;
     for(unsigned i=0;i<200;++i){Sample s=suit(1+i);written+=unsigned(w.step(s,t).size());t+=1000;}
     REQUIRE(written==MostLines&&w.dropped()>0);
     auto later=w.step(suit(999),t+WindowMs);REQUIRE(later.size()==1&&has(later,"were not written"));}
    // No world, nothing.
    {Watch w;Sample s=suit(0);REQUIRE(w.step(s,0).empty());}
    std::cout<<"own wear diagnostic passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
