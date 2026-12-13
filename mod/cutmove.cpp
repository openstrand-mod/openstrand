#include "cutmove.h"
#include <cmath>
namespace mod::cutmove {
namespace {
double flat(const std::array<double,3>& a,const std::array<double,3>& b){return std::hypot(a[0]-b[0],a[1]-b[1]);}
}
void Move::begin(double now,const std::array<double,3>& before,const std::array<double,3>& spot,const std::array<double,3>& exact,bool undo){
    on_=true;undo_=undo;began_=false;retried_=false;at_=now;before_=before;spot_=spot;exact_=exact;
}
void Move::moved(double now){at_=now;}
Out Move::fail(const std::string& why,const Probe& p){
    Out o;(void)p;
#ifndef MUTANT_CUTMOVE_OFF
    if(!undo_){on_=false;return o;}   // the setting is off: nothing is retried or undone
#endif
#ifndef MUTANT_CUTMOVE_RETRY
    if(!retried_){retried_=true;++retries_;o.kind=Out::Retry;o.why=why;o.to=exact_;spot_=exact_;return o;}
#endif
    ++undone_;on_=false;o.kind=Out::Undo;o.why=why;o.to=before_;return o;
}
Out Move::step(double now,const Probe& p){
    Out o;
    if(!on_||!p.readable)return o;
#ifndef MUTANT_CUTMOVE_WINDOW
    if(now-at_>CheckMs)return o;                       // the check is over: a later drop is Sam's own doing (a cliff, a fight)
#endif
#ifndef MUTANT_CUTMOVE_AREA
    if(p.areaChanged)return o;                          // a load took Sam: the spot is no longer his place
#endif
#ifndef MUTANT_CUTMOVE_DOWN
    if(p.down)return fail("the game says Sam is down",p);
#endif
#ifndef MUTANT_CUTMOVE_FALL
    if(spot_[2]-p.pos[2]>FallM)return fail("Sam fell "+std::to_string(int(spot_[2]-p.pos[2]))+" m below the spot he was moved to",p);
#else
    (void)spot_;
#endif
    return o;
}
Out Move::neverBegan(double now,const Probe& p){
    Out o;
    if(!on_||!p.readable)return o;
#ifndef MUTANT_CUTMOVE_BEGAN
    if(began_)return o;                                 // it began: the follow worked, nothing to undo
#endif
#ifndef MUTANT_CUTMOVE_AREA
    if(p.areaChanged)return o;
#endif
#ifndef MUTANT_CUTMOVE_STAY
    if(flat(p.pos,spot_)>StayM||std::fabs(p.pos[2]-spot_[2])>StayM)return o;   // he walked on, or was taken elsewhere
#endif
    if(now-at_>WatchMaxMs)return o;
#ifndef MUTANT_CUTMOVE_OFF
    if(!undo_){on_=false;return o;}
#endif
    ++undone_;on_=false;o.kind=Out::Undo;o.why="the cutscene did not begin here";o.to=before_;return o;
}
}
