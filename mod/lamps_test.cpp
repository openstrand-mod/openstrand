// Lamps that shine (lamps.h): what is wanted against what shines, over worlds that come and go. Each MUTANT_LAMPS_* build must fail.
#include "lamps.h"
#include "../common/test_support.h"
#include <cmath>
#include <set>
using namespace mod;using namespace mod::lamps;
int main(){
    uint64_t world=7,next=100;std::map<uint64_t,Lamp> on;unsigned made=0,refuse=0;
    Api a;a.world=[&]{return world;};a.light=[&](const Lamp& l)->uint64_t{++made;if(refuse){--refuse;return 0;}on[++next]=l;return next;};a.out=[&](uint64_t n){CHECK(on.erase(n)==1);};
    Set s(a);std::map<std::string,Lamp> w;for(int i=0;i<20;++i)w["l"+std::to_string(i)]={{double(i),0,5},{1,.8f,.5f},900,12};
    s.step(w);CHECK(s.shining()==PerStep&&on.size()==PerStep);for(int i=0;i<4;++i)s.step(w);CHECK(on.size()==20&&made==20);   // a few at a time, each once
    w["l3"].strength=50;w.erase("l4");s.step(w);CHECK(on.size()==19&&made==21&&s.shining()==19);                            // another one: made anew
    w["bad"]={{NAN,0,0},{1,1,1},10,5};w["far"]={{0,0,0},{1,1,1},10,900};w["dark"]={{0,0,0},{1,2,1},10,5};s.step(w);CHECK(made==21&&!sound(w["bad"])&&!sound(w["far"])&&!sound(w["dark"]));
    refuse=1;w["no"]={{1,1,1},{1,1,1},10,5};for(int i=0;i<5;++i)s.step(w);CHECK(made==22&&on.size()==19);w["no"].reach=6;s.step(w);CHECK(made==23&&on.size()==20);   // refused: not asked for again and again
    on.clear();world=8;s.step(w);for(int i=0;i<4;++i)s.step(w);CHECK(on.size()==20&&made==43);                                // another world: they went with the last one
    world=0;on.clear();s.step(w);CHECK(s.shining()==0&&made==43);world=9;s.step({});CHECK(made==43);
    for(int i=0;i<300;++i)w["m"+std::to_string(i)]={{0,0,double(i)},{1,1,1},10,5};for(int i=0;i<60;++i)s.step(w);CHECK(s.shining()==Most&&on.size()==Most);s.step({});CHECK(on.empty()&&!s.shining());
    if(failures)return 1;
    std::puts("PASS: lamps, as many as are wanted");return 0;
}
