// Portals (portals.h): who goes through one, and where and how they come out of the other; one mutant for the feet, one for the rim.
#include "portals.h"
#include "../common/test_support.h"
#include <cmath>
#include <cstdio>
using namespace mod;using portals::Vec3;
static double apart(const Vec3& a,const Vec3& b){return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);}
int main(){
    // One in the south that faces south, one far in the east that faces east: whoever walks north into the first walks east out of the second, as high over the ground as he was.
    std::vector<portals::Portal> p{{"a",{0,50,2},2,180,0,1,1},{"b",{300,0,12},2,90,0,1,0}};
    {const auto o=portals::through(p,{.5,49.9,1},{.5,50.1,1},{0,4,0},0);CHECK(o&&o->in==0&&o->out==1&&apart(o->at,{300.7,-.5,11})<1e-6&&apart(o->speed,{4,0,0})<1e-6&&std::fabs(std::remainder(o->yaw-90,360))<1e-6);
     // And back again: the same place, the other way round.
     const auto r=portals::through(p,{300.7,-.5,11},{299.9,-.5,11},{-4,0,0},270);CHECK(r&&r->in==1&&r->out==0&&std::fabs(r->at[0]-.5)<1e-6&&r->at[1]<50&&r->speed[1]<-3.9&&std::fabs(std::remainder(r->yaw-180,360))<1e-6);}
    // Past it, along it, a jump from somewhere else, or one that leads nowhere: nothing.
    CHECK(!portals::through(p,{2.5,49.9,2},{2.5,50.1,2},{0,4,0},0)&&!portals::through(p,{-1,49.9,2},{1,49.9,2},{4,0,0},90)&&!portals::through(p,{0,0,2},{0,100,2},{0,4,0},0));
    {auto shut=p;shut[0].to=-1;CHECK(!portals::through(shut,{0,49.9,2},{0,50.1,2},{0,4,0},0));shut[0].to=0;CHECK(!portals::through(shut,{0,49.9,2},{0,50.1,2},{0,4,0},0));shut[0].to=9;CHECK(!portals::through(shut,{0,49.9,2},{0,50.1,2},{0,4,0},0));}
    // Into its back: out of the other's back.
    {const auto o=portals::through(p,{0,50.1,2},{0,49.9,2},{0,-4,0},180);CHECK(o&&o->at[0]<299.4&&o->speed[0]<-3.9);}
    // One that lies on the ground, one that stands: a fall into it is a shot out of the other, as quick as the fall was. Out of one that lies he is thrown up.
    {std::vector<portals::Portal> q{{"a",{0,0,0},3,0,90,1,1},{"b",{100,0,30},3,90,0,1,0}};const auto o=portals::through(q,{.5,.5,.4},{.5,.5,-.3},{0,1,-40},0);
     CHECK(o&&o->speed[0]>39.9&&std::fabs(o->speed[2])<1.1&&std::fabs(std::remainder(o->yaw-90,360))<3&&o->at[0]>100.6&&std::fabs(o->at[2]-30)<1);
     const auto r=portals::through(q,{100.2,0,30},{99.8,0,30},{-9,0,0},270);CHECK(r&&r->speed[2]>8.9&&r->at[2]>.6);}
    // One that lies on the ground is touched with the feet: from above, or over its rim; whoever stands in it stays. One that hangs over him is touched with the head, and nobody falls up into it from below its rim.
    {std::vector<portals::Portal> q{{"a",{0,0,.3},3,0,90,1,1},{"b",{100,0,30},3,90,0,1,0}};const auto o=portals::through(q,{.5,.5,2},{.5,.5,1.2},{0,0,-20},0,1);CHECK(o&&o->in==0&&o->speed[0]>19.9&&o->at[0]>=100+portals::ClearM-1e-9);
     CHECK(!portals::through(q,{.5,.5,2},{.5,.5,1.2},{0,0,-20},0)&&!portals::through(q,{.5,.5,1},{.6,.5,1},{1,0,0},90,1)&&!portals::through(q,{2.9,0,1},{3.1,0,1},{3,0,0},90,1));
     const auto r=portals::through(q,{3.1,0,1},{2.9,0,1},{-3,0,0},270,1);CHECK(r&&r->speed[0]>=portals::LeastOut-1e-9&&std::fabs(r->at[1])>2.8);
     CHECK(!portals::through(q,{3.1,0,2.2},{2.9,0,2.2},{-3,0,0},270,1)&&!portals::through(q,{3.1,0,-.3},{2.9,0,-.3},{-3,0,0},270,1));
     auto over=q;over[0].at[2]=2.6;over[0].tilt=-90;CHECK(!portals::through(over,{3.1,0,1},{2.9,0,1},{-3,0,0},270,1));const auto h=portals::through(over,{0,0,1},{0,0,1.7},{0,0,6},0,1);CHECK(h&&h->speed[0]>5.9);}
    // Whoever hardly moves comes out all the same, and far enough in front of it not to stand in it; some send him on quicker.
    {const auto o=portals::through(p,{0,49.99,2},{0,50.001,2},{0,.1,0},0);CHECK(o&&o->speed[0]>=portals::LeastOut-1e-9&&o->at[0]>=300+portals::ClearM-1e-9);p[0].quick=3;const auto f=portals::through(p,{0,49.9,2},{0,50.1,2},{0,10,0},0);CHECK(f&&std::fabs(f->speed[0]-30)<1e-6);p[0].quick=1;}
    // Set down somewhere is not gone there, on foot or at the wheel; whoever runs, falls, flies or drives is, however long a picture takes.
    CHECK(portals::carried({30,-6,150},{38,14,152},.012,5)&&portals::carried({0,0,0},{0,12,0},.012,0)&&portals::carried({0,0,0},{0,59,0},.016,120));
    CHECK(!portals::carried({0,0,0},{0,.1,0},.016,6)&&!portals::carried({0,0,0},{0,4.8,0},.016,300)&&!portals::carried({0,0,0},{0,0,-5},.012,100)&&!portals::carried({0,0,0},{0,30,0},.3,100)&&!portals::carried({0,0,0},{1.5,0,0},.012,0));
    // Different sizes: the edge of the one is the edge of the other.
    {auto w=p;w[1].radius=6;const auto o=portals::through(w,{1.8,49.9,2},{1.8,50.1,2},{0,4,0},0);CHECK(o&&std::fabs(o->at[1]+5.4)<1e-6);}
    // Two on the way: the first one counts.
    {auto w=p;w.push_back({"c",{0,51,2},2,180,0,1,1});const auto o=portals::through(w,{0,49,2},{0,52,2},{0,60,0},0);CHECK(o&&o->in==0);}
    // A vehicle keeps its wheels down between two that stand, and its nose goes the way it comes out; its axes stay square to each other.
    {const auto o=portals::through(p,{0,49.5,2},{0,50.4,2},{0,20,0},0);CHECK(o);const auto r=portals::turned(*o,{1,0,0,0,1,0,0,0,1});CHECK(std::fabs(r[8]-1)<1e-9&&std::fabs(r[3]-1)<1e-9&&std::fabs(r[1]+1)<1e-9);
     double det=r[0]*(r[4]*r[8]-r[5]*r[7])-r[1]*(r[3]*r[8]-r[5]*r[6])+r[2]*(r[3]*r[7]-r[4]*r[6]);CHECK(std::fabs(det-1)<1e-9);}
    for(double yaw:{0.,37.,180.,300.})for(double tilt:{-90.,-20.,0.,45.,90.}){const auto f=portals::frame({"x",{},3,yaw,tilt,1,-1});CHECK(std::fabs(portals::dot(f.ahead,f.side))<1e-9&&std::fabs(portals::dot(f.ahead,f.top))<1e-9&&std::fabs(portals::dot(f.side,f.top))<1e-9&&std::fabs(portals::dot(f.top,f.top)-1)<1e-9);}
    if(!failures)std::puts("PASS: portals: in at the one, out at the other, as quick as before");
    return failures?1:0;}
