// What stands between the camera and a place on the ground (sight.h).
#include "sight.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace mod;
int main(){
    using V=sight::Vec3;unsigned rays=0;double wall=50;
    // A long wall across the way at y=wall, 10 m high, and flat ground at 0.
    groundz::RayCast ray=[&](const groundz::Vec3& a,const groundz::Vec3& b,uint32_t)->std::optional<std::vector<groundz::Hit>>{++rays;std::vector<groundz::Hit> h;const double u=(wall-a[1])/(b[1]-a[1]);
        if(u>0&&u<1){const double z=a[2]+(b[2]-a[2])*u;if(z<10)h.push_back({{a[0]+(b[0]-a[0])*u,wall,z}});}return h;};
    const V eye{0,0,2};
    CHECK(!sight::blocked(eye,{0,40,0},ray)&&sight::blocked(eye,{0,80,0},ray)&&!sight::blocked({0,0,60},{0,80,0},ray)&&!sight::blocked(eye,{0,600,0},ray)&&!sight::blocked(eye,{0,80,0},{}));
    {const double was=wall;wall=2;CHECK(!sight::blocked(eye,{0,80,0},ray));wall=79;CHECK(!sight::blocked(eye,{0,80,0},ray));wall=was;}   // Sam in front of the camera; the ground the place is on
    sight::Board b;overlay::Scene s;overlay::Ring near,far;near.at={0,20,0};for(int i=0;i<30;++i)far.rim.push_back({double(i),80,0});s.rings={near,far};overlay::Line l;l.points={{0,20,0},{0,80,0}};s.lines={l};
    b.paint(s,1000);CHECK(s.rings[0].open.size()==1&&s.rings[1].open.size()==30&&s.lines[0].open.size()==2&&s.rings[1].open[3]==1&&b.size()==16);
    rays=0;CHECK(b.look(eye,ray,1000,10)==10&&rays==10&&b.look(eye,ray,1010,10)==6&&b.look(eye,ray,1020,10)==0&&b.hidden()==15);          // so many a tick, each place once
    b.paint(s,1030);CHECK(s.rings[0].open[0]==1&&s.rings[1].open[3]==sight::Through&&s.lines[0].open[1]==sight::Through);
    wall=-5;for(uint64_t t=1420;t<1520;t+=50){b.look(eye,ray,t);}
    b.paint(s,1520);CHECK(s.rings[1].open[3]>sight::Through&&s.rings[1].open[3]<1);                    // the way is clear now: it fades in
    for(uint64_t t=1520;t<2200;t+=50){b.look(eye,ray,t);}
    b.paint(s,2200);CHECK(s.rings[1].open[3]>.999f&&b.hidden()==0);
    b.look(eye,ray,2200+sight::ForgetMs+1);CHECK(b.size()==0);                                                                                            // nobody asks any more
    {overlay::Scene t;overlay::Line up;up.points={{0,80,0},{0,80,30}};t.lines={up};b.paint(t,9000);CHECK(t.lines[0].open.empty()&&b.size()==0);}
    {   // something to pick up behind the wall: who plays does not see it, also not before anybody looked; who builds sees it faintly
        sight::Board h;overlay::Scene t;overlay::Gem in,out;in.at={0,80,1.1};out.at={0,20,1.1};t.gems={in,out};wall=50;h.paint(t,1000,true);CHECK(t.gems[0].open==0&&t.gems[1].open==0);h.look(eye,ray,1000);h.paint(t,1010,true);CHECK(t.gems[0].open==0&&t.gems[1].open==1);
        sight::Board k;k.paint(t,1000);k.look(eye,ray,1000);k.paint(t,1010);CHECK(t.gems[0].open==sight::Through&&t.gems[1].open==1);}
    {sight::Board h;overlay::Scene t;overlay::Sign in,out;in.at={0,80,3};out.at={0,20,3};t.signs={in,out};wall=50;h.paint(t,1000,true);h.look(eye,ray,1000);h.paint(t,1010,true);CHECK(t.signs[0].open==0&&t.signs[1].open==1);h.paint(t,1020);CHECK(t.signs[0].open==sight::Through);}   // a sign: the same
    if(!failures)std::puts("sight tests passed");
    return failures?1:0;
}
