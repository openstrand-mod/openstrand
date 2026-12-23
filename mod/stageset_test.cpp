#include "stageset.h"
#include "../common/test_support.h"
using namespace mod::stageset;
int main(){
    Set s;std::vector<Want> w{{"o1",19,{0,0,5},0},{"o2",23,{10,0,5},90},{"far",23,{900,0,5},0}};uint32_t next=100001;std::vector<Seen> world;
    auto run=[&](uint64_t now){auto x=s.step(w,world,{0,0,0},now);for(auto r:x.remove){for(size_t i=0;i<world.size();++i)if(world[i].record==r)world.erase(world.begin()+long(i));s.removed(r);}
        for(auto& b:x.build){s.made(b,next,now);world.push_back({next++,2});}return x;};
    auto a=run(0);CHECK(a.build.size()==2&&a.remove.empty()&&world.size()==2);a=run(100);CHECK(a.build.empty()&&a.remove.empty());
    w[0].at[0]=3;a=run(200);CHECK(a.remove.size()==1&&a.build.size()==1&&world.size()==2);          // moved: the old one down, a new one up
    run(250);world.clear();a=run(300);CHECK(a.build.size()==2);                                             // the world was loaded again
    run(350);
    w.clear();a=run(400);CHECK(a.remove.size()==2&&world.empty());run(500);CHECK(s.idle());
    // One the game never makes is asked for three times, not for ever.
    w={{"x",19,{0,0,0},0}};unsigned asked=0;for(uint64_t t=1000;t<60000;t+=500){auto x=s.step(w,{},{0,0,0},t);for(auto& b:x.build){++asked;s.made(b,7,t);}}CHECK(asked==Tries);
    // One that comes after another was asked for in its place goes again: there is one of each, and none is left when the job is over.
    {Set l;std::vector<Want> v{{"r",45,{0,0,0},0}};auto x=l.step(v,{},{0,0,0},0);l.made(v[0],50,0);x=l.step(v,{},{0,0,0},AppearMs);CHECK(x.build.size()==1);l.made(v[0],51,AppearMs);
     x=l.step(v,{{50,2},{51,2}},{0,0,0},AppearMs+100);CHECK(x.remove==std::vector<uint32_t>{50}&&x.build.empty());l.removed(50);x=l.step({},{{51,2}},{0,0,0},AppearMs+200);CHECK(x.remove==std::vector<uint32_t>{51});l.removed(51);CHECK(l.idle());}
    if(!failures)std::puts("stageset: built near, moved, taken down, rebuilt after a load, given up");return failures?1:0;
}
