// The first flights (firststeps.h): each step ticked by what he does and by nothing else, kept, and gone for good when done.
#include "../common/test_support.h"
#include "firststeps.h"
using namespace mod::firststeps;
static Seen at(size_t things,uint64_t revision,const std::string& hand="checkpoint",bool catalogue=false,double x=0){Seen s;s.things=things;s.revision=revision;s.hand=hand;s.catalogue=catalogue;s.eye={x,0,60};return s;}
int main(){
    Guide g;CHECK(!g.over()&&!g.shown(1));g.begin(at(1,5,"checkpoint",true));CHECK(g.shown(1)&&g.changed()&&!g.changed()&&g.rows(false).size()==Steps&&g.title()=="First steps");
    for(int i=0;i<20;++i)g.saw(at(1,5,"checkpoint",true),2);
    for(unsigned s=0;s<Steps;++s)CHECK(!g.did(Step(s)));                       // looking on does nothing
    g.saw(at(1,5,"checkpoint"),3);CHECK(!g.did(Take));                           // the catalogue closed with nothing taken
    g.saw(at(1,5,"mule"),3);CHECK(!g.did(Take));                                 // from the bar
    g.saw(at(1,5,"mule",true),3);g.saw(at(1,5,"titan"),3);CHECK(g.did(Take)&&g.changed());
    g.saw(at(2,6,"titan"),4);CHECK(g.did(Put)&&!g.did(Change));g.saw(at(2,7,"titan"),5);CHECK(g.did(Change));
    for(int i=1;i<=5;++i)g.saw(at(2,7,"titan",false,i*4.),6);
    CHECK(!g.did(Fly));
    g.saw(at(2,7,"titan",false,900),6);CHECK(!g.did(Fly));                       // the view from above is no flight
    for(int i=1;i<=3;++i)g.saw(at(2,7,"titan",false,900+i*4.),6);
    CHECK(g.did(Fly)&&!g.did(Play));
    // Kept over a restart; the last one done, it says so for a moment and never comes again.
    Guide h(g.kept());CHECK(h.did(Fly)&&!h.did(Play)&&!h.over()&&h.kept()==g.kept());h.begin(at(2,7));h.plays(100);CHECK(h.did(Play)&&h.shown(100+DoneMs-1)&&h.title()!="First steps"&&h.rows(true).size()==1&&!h.shown(100+DoneMs));
    h.end();CHECK(h.over());h.begin(at(2,7));CHECK(!h.shown(101));CHECK(Guide(h.kept()).over());
    // Who built before is left alone; who does not care for it, after a few flights.
    CHECK(Guide("",true).over()&&!Guide("3 1\n",true).over()&&!Guide("nonsense").over());
    Guide w;for(unsigned i=0;i<FlightsMost;++i){CHECK(!w.over());w.begin(at(1,1));CHECK(w.shown(1));w.end();}CHECK(w.over()&&Guide(w.kept()).over());
    if(failures)return 1;
    std::puts("first steps: ok");return 0;}
