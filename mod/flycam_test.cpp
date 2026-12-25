// The editor's free camera (flycam.h): flight, the view's transform, the aim's nearest hit, the lab line.
#include "flycam.h"
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::flycam;
namespace {
bool near(double a,double b,double e=1e-6){return std::fabs(a-b)<=e;}
constexpr double Pi=3.14159265358979323846;
}
int main(){
    // Flight: heading north (yaw 0), one second forward at the normal speed moves north only; pitch does not tilt it.
    {View v;v.at={100,200,50};v.pitch=1.0;
     Input in;in.forward=1;
     auto s=step(v,in,0.2);CHECK(near(s.at[0],100)&&near(s.at[1],200+Speed*0.2)&&near(s.at[2],50));
     in={};in.right=1;s=step(v,in,0.2);CHECK(near(s.at[0],100+Speed*0.2)&&near(s.at[1],200));     // right of north is east
     in={};in.up=-1;in.fast=true;s=step(v,in,0.1);CHECK(near(s.at[2],50-FastSpeed*0.1));
     in={};in.forward=1;s=step(v,in,5.0);CHECK(near(s.at[1],200+Speed*MaxStep));                     // a long frame: one MaxStep
     in={};in.forward=1;s=step(v,in,-1);CHECK(s.at==v.at);
     in={};in.forward=7;s=step(v,in,0.1);CHECK(near(s.at[1],200+Speed*0.1));}                        // axes clamp to 1
    // Heading east (yaw 90 degrees): forward is east.
    {View v;v.yaw=Pi/2;Input in;in.forward=1;auto s=step(v,in,0.1);CHECK(near(s.at[0],Speed*0.1)&&near(s.at[1],0,1e-9));}
    // Mouse: pitch is clamped short of straight down and straight up.
    {View v;Input in;in.mouseDy=100000;auto s=step(v,in,0);CHECK(near(s.pitch,MaxPitch));
     in.mouseDy=-100000;s=step(v,in,0);CHECK(near(s.pitch,MinPitch));}
    // Transform and back.
    {View v;v.at={1,2,3};v.yaw=0.7;v.pitch=0.4;
     auto t=transform(v);CHECK(t.has_value());
     auto back=t?viewOf(*t):std::nullopt;CHECK(back&&near(back->yaw,0.7,1e-5)&&near(back->pitch,0.4,1e-5)&&back->at==v.at);
     auto f=forward(v);CHECK(t&&near(t->rotation[3],f[0],1e-6)&&near(t->rotation[5],f[2],1e-6)&&f[2]<0);   // pitch down looks down
     v.pitch=9;t=transform(v);CHECK(t&&t->rotation[8]>0.1);                                                 // never upside down
     v.at={1,2,NAN};CHECK(!transform(v));v.at={1e9,0,0};CHECK(!transform(v));}
    // Aim: the nearest hit on the ray, not one off it or behind the camera.
    {const Vec3 from{0,0,100},to{0,300,-200};
     std::vector<Vec3> hits={{0,250,-150},{0,50,50},{30,20,80},{0,-10,110}};
     auto n=nearest(hits,from,to);CHECK(n&&near((*n)[1],50));
     CHECK(!nearest({},from,to)&&!nearest(hits,from,from));
     View v;v.at={0,0,100};v.pitch=Pi/4;   // 45 degrees down, north: the ground at z 0 is hit 100 m north
     Vec3 askedFrom{},askedTo{};
     Cast ground=[&](const Vec3& a,const Vec3& b)->std::optional<std::vector<Vec3>>{askedFrom=a;askedTo=b;
        const double t=(a[2]-0)/(a[2]-b[2]);if(t<0||t>1)return std::vector<Vec3>{};
        return std::vector<Vec3>{{a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t,0},{a[0]+(b[0]-a[0])*t*1.5,a[1]+(b[1]-a[1])*t*1.5,-50}};};
     auto a=aim(ground,v,300);CHECK(a.found&&near(a.at[1],100,1e-6)&&near(a.distance,100*std::sqrt(2.0),1e-6)&&a.hits==2);
     CHECK(near(askedTo[1],300/std::sqrt(2.0),1e-6));
     a=aim(ground,v,50);CHECK(!a.found&&a.why.find("nothing")==0);
     a=aim(ground,v,1e9);CHECK(near(askedTo[1],MaxRange/std::sqrt(2.0),1e-6));
     a=aim(nullptr,v,10);CHECK(!a.found&&a.why=="no ray query");}
    // The lab line.
    {auto c=parse("on run","run");CHECK(c.kind==Command::Kind::On);
     c=parse("goto 1 2 3 90 10 run","run");CHECK(c.kind==Command::Kind::Goto&&c.hasLook&&near(c.yaw,Pi/2)&&c.v[2]==3);
     c=parse("goto 1 2 3 run","run");CHECK(c.kind==Command::Kind::Goto&&!c.hasLook);
     c=parse("observer on run","run");CHECK(c.kind==Command::Kind::Observer&&c.flag);
     c=parse("behind run","run");CHECK(c.kind==Command::Kind::Behind&&!c.hasLook);c=parse("behind 90 run","run");CHECK(c.kind==Command::Kind::Behind&&c.hasLook&&near(c.yaw,Pi/2));CHECK(parse("behind x run","run").kind==Command::Kind::None);
     c=parse("aim run","run");CHECK(c.kind==Command::Kind::Aim&&c.range==300);
     c=parse("aim 120 run","run");CHECK(c.kind==Command::Kind::Aim&&c.range==120);
     CHECK(parse("on","run").kind==Command::Kind::None&&parse("on other","run").kind==Command::Kind::None);
     c=parse("make scene:lift 1 2 3 run","run");CHECK(c.kind==Command::Kind::Make&&c.item=="scene:lift"&&c.v[1]==2);CHECK(parse("make scene:lift 1 2 run","run").kind==Command::Kind::None&&parse("make scene:lift 1 x 3 run","run").kind==Command::Kind::None);
     CHECK(parse("goto 1 2 run","run").kind==Command::Kind::None&&parse("goto 1 x 3 run","run").kind==Command::Kind::None);
     CHECK(parse("goto 1 2 1e12 run","run").kind==Command::Kind::None&&parse("observer maybe run","run").kind==Command::Kind::None);}
    // From above everything is in the picture, whichever way is up; one place is in its middle; a glide goes the short way round.
    for(double yaw:{0.,1.,-2.5})for(double wide:{5.,200.,600.}){if(wide>400&&yaw!=0)continue;   // the highest view shows some 380 m from bottom to top
        const std::vector<Vec3> p{{1000-wide/2,300,140},{1000+wide/2,310,150},{990,300-wide/4,145},{1010,300+wide/4,139}};const auto v=over(p,yaw,70,16/9.);const auto t=transform(v);CHECK(t&&v.at[2]<=150+OverMax);
        if(t)for(auto& q:p){double c[3]={};for(size_t r=0;r<3;++r)for(size_t i=0;i<3;++i)c[r]+=(q[i]-t->position[i])*t->rotation[r*3+i];const double f=std::tan(35*Pi/180);CHECK(c[1]>10&&std::fabs(c[0]/c[1])<f&&std::fabs(c[2]/c[1])<f*9/16);}}
    {const Vec3 q{500,-200,80};const auto v=facing(q,2,10);const auto f=forward(v);const Vec3 d{q[0]-v.at[0],q[1]-v.at[1],q[2]-v.at[2]};const double n=std::sqrt(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);CHECK((d[0]*f[0]+d[1]*f[1]+d[2]*f[2])/n>0.99&&n>16&&n<60);}
    {View a,b;a.yaw=3;b.yaw=-3;b.at={10,0,0};const auto m=between(a,b,.5);CHECK(std::fabs(std::fabs(std::remainder(m.yaw,2*Pi))-Pi)<.01&&near(m.at[0],5)&&near(between(a,b,2).at[0],10)&&between(a,b,0).at==a.at);}
    if(failures)return 1;
    std::puts("flycam tests passed");return 0;
}
