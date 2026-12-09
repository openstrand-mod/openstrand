// The relay rules (enemyrelay_rules.h): the handler a hit is caught in, the serial dedupe window and the tie gauge fill.
#include "enemyrelay_rules.h"
#include <cstdio>
#include <limits>
#include "../common/test_support.h"
using namespace mod::enemyrelay;
int main(){
    CHECK(handlerFor(Class::Mule)==MuleHandler&&handlerFor(Class::Other)==0);       // never the shared stub
    CHECK(MuleHandler!=SharedOnHit&&MuleHandlerThunk!=SharedOnHit);
    SerialSeen s;
    CHECK(s.fresh(7,1000));
    CHECK(!s.fresh(7,1200));                                                         // a repeat inside the window
    CHECK(s.fresh(8,1200));
    CHECK(s.fresh(7,1000+DedupeMs+1));                                               // past the window it is new again
    for(uint32_t i=0;i<200;++i)s.fresh(100+i,5000);
    CHECK(s.size()<=SerialSeen::Max);
    Gauge g;g.value=40;g.max=100;
    auto f=fill(g,30);CHECK(f.ok&&f.value==70&&!f.tied);
    f=fill(g,80);CHECK(f.ok&&f.value==100&&f.tied);                                  // clamped to the maximum
    CHECK(!fill(g,0).ok&&!fill(g,-5).ok&&!fill(g,std::numeric_limits<float>::quiet_NaN()).ok);
    Gauge bad=g;bad.max=0;CHECK(!fill(bad,5).ok);
    bad=g;bad.value=-1;CHECK(!fill(bad,5).ok);
    bad=g;bad.value=500;CHECK(!fill(bad,5).ok);                                      // not a gauge: a wrong address
    bad=g;bad.max=std::numeric_limits<float>::infinity();CHECK(!fill(bad,5).ok);
    g.decaysFull=true;f=fill(g,80);CHECK(holdFull(g,f));
    f=fill(g,10);CHECK(!holdFull(g,f));                                              // not tied: nothing to hold
    g.decaysFull=false;f=fill(g,80);CHECK(!holdFull(g,f));
    if(!failures)std::puts("enemy relay rules tests passed");
    return failures?1:0;}
