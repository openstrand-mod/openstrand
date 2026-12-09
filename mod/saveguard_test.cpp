// The save guard's rules (saveguard.h): when a save is busy, which captures the guard covers, and the hold of one capture
// on each kick frame (held while the porter rides or is set down, released after 2 settled frames, capped at 3 s, the
// post-load save never held, a new capture starting clean).
#include "saveguard.h"
#include "../common/test_support.h"
using namespace mod::saveguard;
int main(){
    // busy
    CHECK(!busy({}));
    {Phase p;p.request=true;CHECK(busy(p));}
    {Phase p;p.head=1;CHECK(busy(p));p.head=4;CHECK(busy(p));p.head=5;CHECK(!busy(p));}
    {Phase p;p.job=true;CHECK(busy(p));}
    // covers
    {Phase p;p.request=true;CHECK(covers(p,0));p.postLoadRequest=true;CHECK(!covers(p,0));}   // a request about to be issued; not the post-load one
    {Phase p;p.job=true;p.task=7;CHECK(covers(p,0)&&!covers(p,7));p.taskPostLoad=true;CHECK(!covers(p,0));}
    {Phase p;p.job=true;p.task=7;p.inFlight=true;CHECK(!covers(p,0));}
    {Phase p;p.head=3;p.job=true;p.task=7;CHECK(!covers(p,0));}
    {Phase p;p.head=1;CHECK(covers(p,0));p.taskPostLoad=true;CHECK(!covers(p,0));}
    {Phase p;p.head=2;CHECK(!covers(p,0));}
    // the hold
    {Hold h;uint64_t t=1000;
     CHECK(h.decide(5,false,true,false,t)==Step::Hold&&h.holding()&&h.wantsOff());
     CHECK(h.decide(5,false,true,false,t+=16)==Step::Hold);
     CHECK(h.decide(5,false,false,true,t+=16)==Step::Hold&&!h.wantsOff());      // set down, his placement still waits
     CHECK(h.decide(5,false,false,false,t+=16)==Step::Hold);                    // one frame settled
     CHECK(h.decide(5,false,false,false,t+=16)==Step::Run&&h.released()==1);     // two: the kick runs
     CHECK(h.doneTask()==5&&h.decide(5,false,true,false,t+=16)==Step::Run);      // never held again for this capture
     CHECK(h.decide(6,false,true,false,t+=16)==Step::Hold);}                    // the next capture starts clean
    {Hold h;uint64_t t=1000;   // not riding: the capture runs at once after two frames... the porter was never on a ride
     CHECK(h.decide(5,false,false,false,t)==Step::Hold);CHECK(h.decide(5,false,false,false,t+16)==Step::Run);}
    {Hold h;uint64_t t=1000;CHECK(h.decide(5,true,true,false,t)==Step::Run&&!h.holding());}   // post-load: never held
    {Hold h;uint64_t t=1000;h.decide(5,false,true,false,t);
     CHECK(h.decide(5,false,true,false,t+2999)==Step::Hold);
     CHECK(h.decide(5,false,true,false,t+3000)==Step::RunCapped&&h.capped()==1&&!h.holding());
     CHECK(h.decide(5,false,true,false,t+3016)==Step::Run);}
    // the guard: no job, nothing to hold; disabled, passes; a hold returns false until released
    {Guard g;Published pub;Phase none;CHECK(g.kick(none,pub,1000));
     Phase job;job.job=true;job.task=9;pub.riding=true;
     CHECK(!g.kick(job,pub,1000)&&pub.wantOff.load());
     pub.riding=false;CHECK(!g.kick(job,pub,1016)&&!pub.wantOff.load());CHECK(g.kick(job,pub,1032)&&pub.doneTask.load()==9);
     Guard g2;Published off;off.enabled=false;off.riding=true;CHECK(g2.kick(job,off,1000));}
    return failures?1:0;
}
