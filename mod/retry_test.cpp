#include "retry.h"
#include "../common/test_support.h"
using namespace mod::puppet;
// Ticks until the retry is due (bounded).
static unsigned until(Retry& r,unsigned limit=100000){unsigned n=0;while(n<limit&&!r.tick())++n;return n+1;}
int main(){
    // The waits grow: 5, 30, 60, 120, 300 s, then 300 s every time.
    CHECK(retryWaitTicks(0)==100&&retryWaitTicks(1)==600&&retryWaitTicks(2)==1200&&retryWaitTicks(3)==2400&&retryWaitTicks(4)==6000&&retryWaitTicks(5)==6000&&retryWaitTicks(40)==6000);
    Retry r;CHECK(!r.waiting()&&!r.tick()&&r.failures()==0);                            // nothing failed: never due
    r.failed();CHECK(r.waiting()&&r.failures()==1&&r.nextWaitSeconds()==5);
    CHECK(until(r)==100&&!r.waiting());                                                  // due after exactly the first wait, once
    CHECK(!r.tick()&&!r.tick());
    const unsigned expected[]={600,1200,2400,6000,6000,6000};
    for(unsigned w:expected){r.failed();CHECK(until(r)==w);}                              // each further failure waits longer, then stays at 300 s
    // Played ticks only: a caller that does not tick (paused, loading) does not shorten the wait.
    {Retry p;p.failed();for(unsigned i=0;i<99;++i)CHECK(!p.tick());CHECK(p.waiting()&&p.secondsLeft()>0&&p.secondsLeft()<.1);CHECK(p.tick());}
    // A new world: at once (the next call of tick finds nothing to wait for), and the waits start over.
    {Retry w;for(unsigned i=0;i<3;++i){w.failed();until(w);}w.failed();CHECK(w.nextWaitSeconds()==120);w.now();CHECK(w.waiting()&&w.tick()&&!w.waiting());w.failed();w.reset();CHECK(!w.waiting());w.failed();CHECK(w.nextWaitSeconds()==5);}
    {Retry n;n.now();CHECK(!n.tick());}   // nothing waiting: a reload alone does not make a try due
    // Recovered: the next failure is a first one.
    {Retry s;s.failed();until(s);s.failed();until(s);s.recovered();CHECK(!s.waiting()&&s.failures()==0);s.failed();CHECK(until(s)==100);}
    return failures?1:0;
}
