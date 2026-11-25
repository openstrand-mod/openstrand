// The ground under a point (groundz.h) with a fake cast.
#include "groundz.h"
#include <cstdio>
using namespace mod::groundz;
namespace {
int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"groundz oracle line %d: %s\n",__LINE__,#x);++failures;}}while(0)
}
int main(){
    // A bridge at 160 over ground at 150, and a crane at 400 above both: the highest surface below the ray's start.
    std::vector<Vec3> asked;
    Cast cast=[&](const Vec3& from,const Vec3& to)->std::optional<std::vector<Vec3>>{asked.push_back(from);asked.push_back(to);
        std::vector<Vec3> h;for(double z:{400.0,160.0,150.0})if(z<=from[2]&&z>=to[2])h.push_back({from[0],from[1],z});return h;};
    {auto g=groundAt(cast,10,20,152.0);CHECK(g.found&&g.z==160&&asked[0][2]==152+TopM&&asked[1][2]==152-DownM);}   // under the point given: the bridge
    {auto g=groundAt(cast,10,20,std::nullopt);CHECK(g.found&&g.z==400&&g.source.find("ground")==0);}                  // no height: the highest surface
    CHECK(highest({{0,0,500},{0,0,150},{0,0,149}},200)==150.0&&!highest({},10)&&!highest({{0,0,300}},200));
    {Cast none=[](const Vec3&,const Vec3&)->std::optional<std::vector<Vec3>>{return std::vector<Vec3>{};};
     auto g=groundAt(none,1,2,77.0);CHECK(!g.found&&g.z==77&&g.source.find("given")==0);}
    {auto g=groundAt(nullptr,1,2,std::nullopt);CHECK(!g.found&&g.source.find("none")==0);}
    {auto p=parse("groundz 1 2 run","run");CHECK(p&&p->size()==1&&std::isnan((*p)[0][2]));
     p=parse("groundz 1 2 3;4.5 6 ; 7 8 9 run","run");CHECK(p&&p->size()==3&&(*p)[1][0]==4.5&&(*p)[2][2]==9);
     CHECK(!parse("groundz 1 run","run")&&!parse("groundz 1 2 x run","run")&&!parse("groundz 1 2","run")&&!parse("groundz run","run"));}
    if(failures)return 1;std::puts("groundz tests passed");return 0;
}
