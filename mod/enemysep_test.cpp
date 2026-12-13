// The separation rule and the measurement of enemysep.h; scenarios from Stranded Together's enemy_rules_tests (TestSeparate), rewritten.
#include "enemysep.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::enemysep;
namespace {
void rule(){
    const At her{10,20,5};
    At t{10.3,20,5.2};
    CHECK(std::fabs(separate(her,0,t)-0.3)<1e-9);
    CHECK(std::fabs(t[0]-10.6)<1e-9&&std::fabs(t[1]-20)<1e-9&&t[2]==5.2);                 // along the line, its height kept
    At far{10,20.7,5};CHECK(separate(her,0,far)==0&&far[1]==20.7);                       // clear already
    const At origin{0,0,0};At edge{0.5,0.5,0};CHECK(separate(origin,0,edge,0.5)==0&&edge[0]==0.5);   // exactly at the distance (0.707 m off)
    At almost{0.3,0.4,0};CHECK(separate(origin,0,almost,0.5)==0);                         // 0.5 m: at the distance
    At above{10.1,20,6.5};CHECK(separate(her,0,above)==0&&above[0]==10.1);               // another level (a ledge)
    At level{10.1,20,6.0};CHECK(separate(her,0,level)>0);                                // 1.0 m up is still the same level
    At ledge{10.1,20,6.3};CHECK(separate(her,0,ledge)==0);                               // 1.3 m up is not
    At same{10,20,5};CHECK(std::fabs(separate(her,1.5707963267948966,same)-MinM)<1e-9);   // on top of her: ahead of her facing
    CHECK(std::fabs(same[0]-10)<1e-9&&std::fabs(same[1]-20.6)<1e-9);
    At diag{10.3,20.4,5};CHECK(std::fabs(separate(her,0,diag)-0.1)<1e-9);
    CHECK(std::fabs(diag[0]-10.36)<1e-9&&std::fabs(diag[1]-20.48)<1e-9);                 // out to 0.6 m on the same line
    At bad{std::nan(""),20,5};CHECK(separate(her,0,bad)==0);
    const At nan{10,std::nan(""),5};At ok{10.1,20,5};CHECK(separate(nan,0,ok)==0&&ok[0]==10.1);
    At once{10.2,20,5};separate(her,0,once);At again=once;CHECK(separate(her,0,again)<1e-9&&std::fabs(again[0]-once[0])<1e-9);   // idempotent: a copy put clear stays
}
void gate(){
    CHECK(applies(true,true,0,0,0)&&applies(true,true,1,0,0)&&applies(true,true,2,0,0));
    CHECK(!applies(false,true,0,0,0)&&!applies(true,false,0,0,0));                      // no Sam, no place
    for(uint32_t s:{3u,4u,5u})CHECK(!applies(true,true,s,0,0));                          // down kinds and dead
    CHECK(!applies(true,true,0,1,0)&&!applies(true,true,0,2,0));                         // hidden, asleep
    CHECK(!applies(true,true,0,0,SeqRequiredBit)&&applies(true,true,0,0,1u<<14));        // a game sequence holds it; our own Occupied bit does not
}
void measure(){
    Closest c;const At sam{0,0,0};
    CHECK(c.closestM()<0&&c.line(1000).empty());
    c.look(7,sam,{5,0,0},1000);CHECK(std::fabs(c.closestM()-5)<1e-9&&c.level()==1&&c.inside()==0);
    c.look(7,sam,{0.3,0.4,0.1},1100);CHECK(std::fabs(c.closestM()-0.5)<1e-9&&c.inside()==1);
    c.look(8,sam,{0.1,0,3},1200);CHECK(std::fabs(c.closestM()-0.5)<1e-9&&c.level()==2&&c.looks()==3);   // another level: looked at, not measured
    c.look(8,sam,{std::nan(""),0,0},1300);CHECK(c.looks()==3);
    const auto first=c.line(1000);CHECK(first.find("closest 0.50 m (copy 7)")!=std::string::npos&&first.find("2 looks")!=std::string::npos&&first.find("1 inside")!=std::string::npos);
    CHECK(c.line(1001).empty());                                                           // said once, nothing new
    c.look(9,sam,{0.48,0,0},1400);CHECK(c.line(1002).empty());                              // 2 cm better: not worth a line
    c.look(9,sam,{0.2,0,0},1500);CHECK(c.line(1003).find("closest 0.20 m (copy 9)")!=std::string::npos);
    c.look(9,sam,{3,0,0},1600);CHECK(c.line(1004).empty());                                 // a new look, but within the pause
    CHECK(!c.line(1000+30001+1000).empty()&&c.line(1000+30001+1001).empty());              // after the pause, once per change
    c.pushed(0.3);c.pushed(0.1);CHECK(c.pushes()==2&&std::fabs(c.largestPush()-0.3)<1e-9);
    CHECK(c.line(1,30000,true).find("pushed 2 times, largest 0.30 m")!=std::string::npos);
}
}
int main(){rule();gate();measure();if(!failures)std::puts("enemy separation tests passed");return failures?1:0;}
