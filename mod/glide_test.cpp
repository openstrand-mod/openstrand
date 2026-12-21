// The line another player's character is shown on between the ticks (glide.h).
#include "glide.h"
#include "../common/test_support.h"
#include <cstdio>
using namespace mod::glide;
using mod::puppet::Transform;
static Transform place(double x,double yaw=0){Transform t;t.position={x,2,3};const float c=float(std::cos(yaw)),s=float(std::sin(yaw));t.rotation={c,s,0,-s,c,0,0,0,1};return t;}
// A player running 4 m/s, ticks on whole frames at least 50 ms apart, drawn in every frame: the steps on screen.
static void runsEvenly(double frame){
    Places line;Delay delay;double tickAt=-1000,last=0;int moved=0,frames=0;double largest=0,smallest=1e9;
    for(int i=1;i<400;++i){const double t=1000+i*frame;
        if(t-tickAt>=50){delay.tick(t);line.push(t,place(t*0.004));tickAt=t;}
        const double x=line.at(delay.shown(t)).position[0];
        if(i>100){++frames;const double step=x-last;moved+=step>1e-6;largest=std::max(largest,step);smallest=std::min(smallest,step);CHECK(t*0.004-x<0.004*(MaxDelayMs+1));}
        last=x;}
    CHECK(moved==frames);CHECK(largest<1.2*frame*0.004);CHECK(smallest>0.8*frame*0.004);
}
int main(){
    for(double fps:{144.,60.,45.,30.,24.})runsEvenly(1000/fps);
    {   // a teleport is shown at once
        Places p;p.push(1000,place(0));p.push(1050,place(0.2));p.push(1100,place(80));
        CHECK(p.at(1040).position[0]==80&&p.at(1200).position[0]==80);}
    {   // past the newest place: held, not guessed; before the oldest: the oldest
        Places p;CHECK(p.empty());p.push(1000,place(1));p.push(1050,place(2));
        CHECK(p.at(5000).position[0]==2&&p.at(0).position[0]==1);CHECK(std::abs(p.at(1025).position[0]-1.5)<1e-6);}
    {   // ticks far apart: a new line
        Places p;p.push(1000,place(1));p.push(2000,place(2));CHECK(p.at(1500).position[0]==2);}
    {   // the delay changes slowly: the time shown never stands or runs back when the ticks get slower or faster
        Delay d;double before=0,t=1000;
        for(int i=0;i<400;++i){t+=16;if(i%(i<100?4:i<200?7:3)==0)d.tick(t);const double at=d.shown(t);if(i)CHECK(at-before>10&&at-before<22);before=at;}
        CHECK(d.ms()>=MinDelayMs&&d.ms()<=MaxDelayMs);}
    {   // turning: half way, and still a rotation
        const auto m=mix(place(0,0.2),place(0,0.6),0.5f);const auto want=place(0,0.4);
        for(size_t i=0;i<9;++i)CHECK(std::abs(m.rotation[i]-want.rotation[i])<1e-5);
        const auto round=mix(place(0,0),place(1,3.14159265),0.5f);CHECK(std::abs(round.rotation[4]+1)<1e-4);}
    if(!failures)std::puts("glide ok");
    return failures?1:0;
}
