// The ground under a point (groundz.h) with a fake cast.
#include "groundz.h"
#include "fakexbox.h"
#include "gamelayout.h"
#include <cstdio>
#include <memory>
#include "../common/test_support.h"
using namespace mod::groundz;
namespace {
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
    // The general ray (`ray`): the hit nearest the start, its layer and kind, the line's parse and answer.
    {std::vector<Hit> h={{{10,0,1},8,0x3bdde88},{{2,0,1},1,0x3bddcc0},{{NAN,0,1},1,0}};
     const auto n=nearest(h,{0,0,1});CHECK(n&&n->at[0]==2&&n->layer==1);
     CHECK(!nearest({},{0,0,0})&&!nearest({{{NAN,0,0},1,0}},{0,0,0}));
     Ray r;r.from={0,0,1};r.to={20,0,1};r.layer=8;
     const auto row=rayRow(3,r,h);
     CHECK(row.find("RAY 3 layer 8 hits 3 first 2.00 0.00 1.00 dist 2.00 hitlayer 1 kind 0x3bddcc0")==0);
     CHECK(rayRow(0,r,std::vector<Hit>{})=="RAY 0 layer 8 hits 0 clear");
     CHECK(rayRow(1,r,std::nullopt).find("RAY 1 failed")==0);
     CHECK(rayRow(2,r,std::vector<Hit>{{{5,0,1},NoLayer,0}}).find("hitlayer ? kind ?")!=std::string::npos);}
    {auto p=parseRay("ray 1 2 3 4 5 6 run","run");CHECK(p&&p->size()==1&&(*p)[0].layer==WalkLayer&&(*p)[0].to[2]==6);
     p=parseRay("ray 1 2 3 4 5 6 0x4f; 7 8 9 10 11 12 47 run","run");CHECK(p&&p->size()==2&&(*p)[0].layer==0x4f&&(*p)[1].layer==47&&(*p)[1].from[0]==7);
     CHECK(!parseRay("ray 1 2 3 4 5 run","run")&&!parseRay("ray 1 2 3 4 5 6 x run","run")&&!parseRay("ray 1 2 3 4 5 6 200 run","run")
           &&!parseRay("ray 1 2 3 4 5 6 -1 run","run")&&!parseRay("ray 1 2 3 4 5 6","run")&&!parseRay("groundz 1 2 run","run")&&!parseRay("ray run","run"));
     std::string many="ray";for(size_t i=0;i<=MaxRays;++i)many+=" 1 2 3 4 5 6;";CHECK(!parseRay(many+" run","run"));}
    // placesOf: groundAt's places from a RayCast, with the layer asked passed through.
    {uint32_t seen=0;RayCast rc=[&](const Vec3& f,const Vec3&,uint32_t l)->std::optional<std::vector<Hit>>{seen=l;return std::vector<Hit>{{{f[0],f[1],150},1,0}};};
     auto g=groundAt(placesOf(rc,MuleLayer),1,2,152.0);CHECK(g.found&&g.z==150&&seen==MuleLayer);
     CHECK(!placesOf(nullptr,MuleLayer));}
    // The native cast's code on the Xbox app's build: its own bytes pass, the pinned build's query there is refused.
    {namespace fx=mod::fakexbox;
     const std::vector<int16_t> head={0x40,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x81,0xec};
     auto with=[&](int16_t frame,bool& layers){auto img=std::make_unique<fx::Image>();
         auto query=head;query.push_back(frame);img->bytes(img->build(QueryFn),query);
         img->bytes(img->build(mod::game::Engine::Free),{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc9,0x48,0x85,0xc9});
         img->bytes(img->build(FilterInfo),{0x8b,0x41,0x58,0x89});
         img->pointer(FilterVtable,FilterDtor);img->rip(ProjectionCall,1,5,QueryFn);
         return checkNative(img->sampler,layers);};
     bool layers=false;CHECK(with(0xd0,layers).empty()&&layers);
     CHECK(with(0xb0,layers).find("physics query")!=std::string::npos);}
    if(failures)return 1;std::puts("groundz tests passed");return 0;
}
