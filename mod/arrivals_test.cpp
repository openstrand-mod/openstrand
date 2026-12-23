// Somebody has come to the server (arrivals.h).
#include "../common/test_support.h"
#include "arrivals.h"
using namespace mod::arrivals;
int main(){
    Watch w;const One bea{7,"Bea"},cy{8,"Cy"},nobody{9,""};uint64_t t=1000;
    CHECK(w.saw({bea},{},"F11",t).empty());CHECK(w.saw({bea},{},"F11",t+=1000).empty());                                       // there when he came
    CHECK(w.saw({bea,cy},{},"F11",t+=1000)=="Cy has come to this server. F11 shows who is here."&&w.saw({bea,cy},{},"F11",t+=1000).empty());
    CHECK(w.saw({bea},{},"F11",t+=1000).empty()&&w.saw({bea,cy},{},"F11",t+=30000).empty());                                     // gone for a moment
    CHECK(w.saw({bea},{},"F11",t+=GoneMs-1000).empty());CHECK(!w.saw({bea,cy},{},"F11",t+=1000).empty());                       // back after a long while
    {Watch n;n.saw({},{},"F11",1);CHECK(n.saw({bea},{},"F11",2).rfind("Bea",0)==0&&n.saw({bea,cy},{},"F11",3).empty()&&n.saw({bea,cy,nobody},{},"F11",4).empty()&&n.saw({bea,cy,nobody},{},"F11",2+EveryMs)=="2 players have come to this server. F11 shows who is here.");}
    {Watch n;n.saw({},{},"F11",1);n.saw({bea},{},"F11",2);CHECK(n.saw({bea,cy},{},"F11",3).empty()&&n.saw({bea},{},"F11",4).empty()&&n.saw({bea},{},"F11",2+EveryMs).empty());}   // gone again before it was said
    {Watch n;n.saw({},{},"F11",1);CHECK(n.saw({bea},{7},"F11",2).empty()&&n.saw({bea,nobody},{7},"F11",3)=="A porter has come to this server. F11 shows who is here.");}
    {Watch n;std::vector<One> many;for(uint64_t i=1;i<Busy;++i)many.push_back({i,"P"+std::to_string(i)});n.saw({},{},"F11",1);n.saw({many[0]},{},"F11",2);uint64_t at=2+EveryMs;CHECK(!n.saw(many,{},"F11",at).empty());   // the last that is said
     many.push_back({99,"Zoe"});CHECK(n.saw(many,{},"F11",at+=EveryMs).empty());many.pop_back();CHECK(n.saw(many,{},"F11",at+=EveryMs).empty());}   // where many are nobody is announced, nor later
    if(failures)return 1;
    std::puts("arrivals: said once, not at the start, not after a moment, not of the silenced");return 0;}
