// The safety net of a cutscene follow's move (cutmove.h): a fall or a downed Sam after the move is first retried at the leader's exact point and
// then undone; a cutscene that never began undoes the move while Sam is still where it put him; the settings, the window and the load cases
// leave him alone.
#include "cutmove.h"
#include "../common/test_support.h"
using namespace mod::cutmove;
namespace {
using V=std::array<double,3>;
const V Before{10,20,30},Spot{500,600,100},Exact{502,603,101};
Probe at(V p,bool down=false,bool area=false){Probe r;r.readable=true;r.pos=p;r.down=down;r.areaChanged=area;return r;}
Move started(bool undo=true){Move m;m.begin(1000,Before,Spot,Exact,undo);return m;}
void fall(){
    {auto m=started();CHECK(m.step(2000,at({500,600,99})).kind==Out::Wait);}                    // standing: nothing
    {auto m=started();CHECK(m.step(2000,at({500,600,97.5})).kind==Out::Wait);}                  // a step down, within 3 m
    {auto m=started();auto o=m.step(2000,at({500,600,90}));                                      // fell 10 m: the leader's exact point first
     CHECK(o.kind==Out::Retry&&o.to==Exact&&o.why.find("fell")!=std::string::npos);
     m.moved(2000);auto o2=m.step(3000,at({500,600,50}));                                        // fell again: back where he was
     CHECK(o2.kind==Out::Undo&&o2.to==Before&&!m.active());CHECK(m.retries()==1&&m.undone()==1);}
    {auto m=started();m.step(2000,at({500,600,90}));m.moved(2000);CHECK(m.step(3000,at({502,603,100})).kind==Out::Wait);}   // the retry held
    {auto m=started();CHECK(m.step(2000,at({500,600,90},false,true)).kind==Out::Wait);}        // an area change took him: his place is not the spot
    {Probe p;auto m=started();CHECK(m.step(2000,p).kind==Out::Wait);}                           // unreadable: nothing
    {auto m=started();CHECK(m.step(1000+CheckMs+1,at({500,600,0})).kind==Out::Wait);}          // the check is over: a later drop is his own
    {auto m=started();auto o=m.step(1500,at({500,600,99},true));CHECK(o.kind==Out::Retry&&o.why.find("down")!=std::string::npos);}   // the game says he is down
    {auto m=started(false);CHECK(m.step(2000,at({500,600,10})).kind==Out::Wait&&!m.active());}  // cutscene_move_undo off: nothing is retried or undone
}
void never(){
    {auto m=started();auto o=m.neverBegan(10000,at(Spot));CHECK(o.kind==Out::Undo&&o.to==Before&&m.undone()==1&&!m.active());}
    {auto m=started();m.began();CHECK(m.neverBegan(10000,at(Spot)).kind==Out::Wait);}          // it began
    {auto m=started();CHECK(m.neverBegan(10000,at({560,600,100})).kind==Out::Wait);}           // he walked 60 m on: left alone
    {auto m=started();CHECK(m.neverBegan(10000,at({500,600,160})).kind==Out::Wait);}           // taken 60 m up: left alone
    {auto m=started();CHECK(m.neverBegan(10000,at(Spot,false,true)).kind==Out::Wait);}         // an area change
    {auto m=started();CHECK(m.neverBegan(1000+WatchMaxMs+1,at(Spot)).kind==Out::Wait);}        // long after: nothing
    {auto m=started(false);CHECK(m.neverBegan(10000,at(Spot)).kind==Out::Wait&&m.undone()==0);}   // setting off
    {Probe p;auto m=started();CHECK(m.neverBegan(10000,p).kind==Out::Wait);}
    {auto m=started();m.step(2000,at({500,600,90}));m.moved(2000);auto o=m.neverBegan(9000,at(Exact));CHECK(o.kind==Out::Undo);}   // after a retry he is near the exact point
}
}
int main(){fall();never();if(failures){std::fprintf(stderr,"%u cutmove failures\n",failures);return 1;}std::puts("cutmove ok");return 0;}
