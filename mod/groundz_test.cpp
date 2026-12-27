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
    // The floor under a roof: a gate as measured (floor, underside, top), a rock on the land, a pile of rocks, open land, a slope beside the place.
    {const auto world=[](std::vector<double> faces)->Cast{return [faces](const Vec3& a,const Vec3& b)->std::optional<std::vector<Vec3>>{std::vector<Vec3> h;for(double z:faces)if(z<=std::max(a[2],b[2])&&z>=std::min(a[2],b[2]))h.push_back({a[0],a[1],z});return h;};};
     const auto gate=world({168.34,161.02,154.44,151.2});
     CHECK(groundAt(gate,0,0,154.44).z==168.34&&floorAt(gate,0,0,154.44).z==154.44&&floorAt(gate,0,0,154.5).z==154.44&&floorAt(gate,0,0,153.6).z==154.44);
     CHECK(floorAt(gate,0,0,168.3).z==168.34&&floorAt(gate,0,0,120).z==168.34);                       // on the roof; no floor at that height
     CHECK(floorAt(world({163.41,157.9,154.2}),0,0,157.8).z==163.41);                                 // a rock on the land: from inside it only its top is above
     CHECK(floorAt(world({158.97,158.81,158.23,156.98}),0,0,156.9).z==158.97&&floorAt(world({162.,157.5,156.98}),0,0,156.9).z==162.);   // faces close over it: no room for a man
     CHECK(floorAt(world({150}),0,0,152).z==150&&floorAt(world({170}),0,0,152).z==170&&!floorAt(world({}),0,0,152).found&&floorAt(world({156,150}),0,0,150).z==156&&!floorAt(nullptr,1,2,3).found);}
    // Where the height is a guess nothing inside the hill is a floor. Faces with their layers, as measured (1 the land, 15 rocks and what is built).
    {const auto world=[](std::vector<std::pair<double,uint32_t>> faces)->RayCast{return [faces](const Vec3& a,const Vec3& b,uint32_t)->std::optional<std::vector<Hit>>{std::vector<Hit> h;for(auto& [z,l]:faces)if(z<=std::max(a[2],b[2])&&z>=std::min(a[2],b[2]))h.push_back({{a[0],a[1],z},l});return h;};};
     const auto hill=world({{163.14,1},{156.73,15},{153.36,15},{131.08,15}});
     CHECK(floorAt(placesOf(hill,MuleLayer),0,0,153.75).z==153.36&&floorOn(hill,MuleLayer,0,0,153.75).z==163.14&&landAt(hill,MuleLayer,0,0,153.75)==163.14);
     const auto gate=world({{167.86,15},{160.43,15},{154.44,15},{154.24,11},{153.44,1}});CHECK(floorOn(gate,MuleLayer,0,0,154.4).z==154.44&&floorOn(gate,MuleLayer,0,0,153.).z==154.44&&landAt(gate,MuleLayer,0,0,154.4)==153.44);   // under the roof of a gate
     const auto bridge=world({{160,15},{158.9,15},{150,1}});CHECK(floorOn(bridge,MuleLayer,0,0,152).z==150&&floorOn(bridge,MuleLayer,0,0,140).z==150&&floorOn(bridge,MuleLayer,0,0,159.8).z==160);
     CHECK(floorOn(world({{166,15},{163,1},{162.5,15}}),MuleLayer,0,0,153).z==166);                      // a rock that stands on the hill: its top
     CHECK(floorOn(world({{453,1},{150,15}}),MuleLayer,0,0,152).z==453&&floorOn(world({{40,1}}),MuleLayer,0,0,152).z==40);   // far up the mountain, far down
     {unsigned looks=0;const RayCast once=[&](const Vec3& a,const Vec3& b,uint32_t l){++looks;return bridge(a,b,l);};CHECK(floorOn(once,MuleLayer,0,0,152).z==150&&looks==1);}   // one look for all of it
     CHECK(inHill(hill,MuleLayer,{0,0,155})&&!inHill(hill,MuleLayer,{0,0,163.2})&&!inHill(hill,MuleLayer,{0,0,162.5})&&!inHill(gate,MuleLayer,{0,0,154.44}));
     const auto unread=world({{163.14,NoLayer},{156.73,NoLayer},{153.36,NoLayer}});CHECK(!landAt(unread,MuleLayer,0,0,153.75)&&!inHill(unread,MuleLayer,{0,0,155})&&floorOn(unread,MuleLayer,0,0,153.75).z==153.36);   // no layers: as before
     CHECK(!floorOn(nullptr,MuleLayer,1,2,3).found&&!landAt(nullptr,MuleLayer,1,2,3)&&!floorOn(world({}),MuleLayer,1,2,3).found);}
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
    // How high what stands there reaches over the land, and whether anything but the land is between two places.
    {std::vector<Hit> there{{{0,0,150},1,0},{{0,0,171},15,0},{{0,0,154},15,0}};bool works=true;const RayCast rc=[&](const Vec3&,const Vec3&,uint32_t l)->std::optional<std::vector<Hit>>{if(!works||l!=MuleLayer)return std::nullopt;return there;};
     auto r=reachAt(rc,MuleLayer,1,2,151);CHECK(r&&r->land==150&&r->top==171&&!freeOf(rc,MuleLayer,{0,0,0},{9,0,0}));there.resize(1);r=reachAt(rc,MuleLayer,1,2,151);CHECK(r&&r->land==150&&r->top==150&&freeOf(rc,MuleLayer,{0,0,0},{9,0,0}));
     there={{{0,0,171},15,0},{{0,0,154},15,0}};r=reachAt(rc,MuleLayer,1,2,151);CHECK(r&&r->land==154&&r->top==171);there={{{0,0,171},NoLayer,0}};CHECK(freeOf(rc,MuleLayer,{0,0,0},{9,0,0}));there.clear();CHECK(!reachAt(rc,MuleLayer,1,2,151));works=false;
     CHECK(!reachAt(rc,MuleLayer,1,2,151)&&!reachAt(nullptr,MuleLayer,1,2,151)&&freeOf(rc,MuleLayer,{0,0,0},{9,0,0})&&freeOf(nullptr,MuleLayer,{0,0,0},{9,0,0}));}
    // Where a friend's cases are laid out: a distribution centre's terminal as measured (South Knot City: the floor 138.44, the console 139.84 at the
    // place itself, the lift's hatch 139.13 beside it), a wall beside the place, a slope, a ledge; nothing loaded.
    {using F=std::function<double(double,double)>;
     // The floor by place, and a wall: nothing gets from one side of x = wall to the other.
     const auto world=[](F top,double wall)->Cast{return [top,wall](const Vec3& a,const Vec3& b)->std::optional<std::vector<Vec3>>{std::vector<Vec3> h;
         if(a[0]==b[0]&&a[1]==b[1]){const double z=top(a[0],a[1]);if(std::isfinite(z)&&z<=std::max(a[2],b[2])&&z>=std::min(a[2],b[2]))h.push_back({a[0],a[1],z});}
         else if((a[0]<wall)!=(b[0]<wall))h.push_back({wall,a[1],a[2]});
         return h;};};
     const Vec3 at{1378.90,-1284.69,138.43};
     const auto hatch=[](double x,double y){return x>1376.5&&x<1379.4&&y<-1286.0&&y>-1287.4;};const auto console=[](double x,double y){return x>1378.0&&x<1379.2&&std::fabs(y+1284.69)<.25;};
     const F city=[&](double x,double y){return hatch(x,y)?139.13:console(x,y)?139.84:138.44;};
     auto p=layPlaces(world(city,1e9),at);CHECK(p.size()>=12);double last=0;
     for(size_t i=0;i<p.size();++i){const double d=std::hypot(p[i][0]-at[0],p[i][1]-at[1]);CHECK(p[i][2]==138.44&&d<=LayReachM+1e-6&&d>=last-1e-5);last=d;
         for(double r:{0.,.3,.5})for(double t=0;t<6.28;t+=1.5707963)CHECK(!hatch(p[i][0]+r*std::cos(t),p[i][1]+r*std::sin(t))&&!console(p[i][0]+r*std::cos(t),p[i][1]+r*std::sin(t)));
         for(size_t k=0;k<i;++k)CHECK(std::hypot(p[i][0]-p[k][0],p[i][1]-p[k][1])>=LayGridM-1e-6);}
     // A wall 1.5 m beside it: nothing behind it, wherever the count began.
     p=layPlaces(world([](double,double){return 10.;},-1.5),{0,0,10});CHECK(p.size()>=12);for(auto& q:p)CHECK(q[0]>-1.5);
     // A slope that can be walked keeps its own heights; a ledge a step up is another part; a raised strip that is met first is not the floor.
     p=layPlaces(world([](double x,double){return 10+x*.2;},1e9),{0,0,10});CHECK(p.size()>=12);bool up=false,down=false;for(auto& q:p){CHECK(std::fabs(q[2]-(10+q[0]*.2))<1e-9);up|=q[2]>10.3;down|=q[2]<9.7;}CHECK(up&&down);
     p=layPlaces(world([](double x,double){return x<-1?10.6:10.;},1e9),{0,0,10});CHECK(p.size()>=8);for(auto& q:p)CHECK(q[2]==10&&q[0]>-1);
     // A narrow way: no place with room on each side, so what floor there is. No floor at that height, none loaded, no query.
     p=layPlaces(world([](double,double y){return std::fabs(y)<.5?10.:NAN;},1e9),{0,0,10});CHECK(p.size()==9);for(auto& q:p)CHECK(std::fabs(q[1])<.5);
     CHECK(layPlaces(world([](double,double){return 14.;},1e9),{0,0,10}).empty()&&layPlaces(world([](double,double){return double(NAN);},1e9),{0,0,10}).empty()&&layPlaces(nullptr,at).empty());}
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
