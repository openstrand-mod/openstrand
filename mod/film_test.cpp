// What a job's cameras show (film.h): begins as it was taken, never jumps, keeps what it looks at in the picture, stays out of walls; one after the other, and out at a press. Each MUTANT_FILM_*
// build must fail.
#include "film.h"
#include "../common/test_support.h"
#include <cmath>
using namespace mod;using namespace mod::film;
static double dist(const flycam::Vec3& a,const flycam::Vec3& b){return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);}
int main(){
    for(auto& m:shotkinds::Moves)for(double yaw:{0.,90.,215.})for(double tilt:{-30.,0.,25.})for(double focus:{2.,15.,400.}){
        shotkinds::Shot k;k.move=m.id;k.seconds=5;auto s=shotOf({100,200,30},yaw,tilt,k);s.focus=focus;const auto a=view(s,0);
        CHECK(dist(a.at,{100,200,30})<1e-9&&std::fabs(std::remainder(a.yaw-yaw*3.14159265358979/180,6.283185307179586))<1e-9&&std::fabs(a.pitch+tilt*3.14159265358979/180)<1e-9);
        const double F=std::clamp(focus,FocusMin,FocusMax);const auto f0=flycam::forward(a);const flycam::Vec3 what{100+f0[0]*F,200+f0[1]*F,30+f0[2]*F};
        auto was=a;for(int i=1;i<=200;++i){const auto v=view(s,i/200.);CHECK(dist(v.at,was.at)<.8&&std::fabs(std::remainder(v.yaw-was.yaw,6.283185307179586))<.03&&std::fabs(v.pitch-was.pitch)<.03);was=v;}
        const std::string id=m.id;const double moved=dist(was.at,a.at);CHECK(id=="still"?moved==0:moved>.5&&moved<50);
        const auto f=flycam::forward(was);const double d=dist(was.at,what),see=((what[0]-was.at[0])*f[0]+(what[1]-was.at[1])*f[1]+(what[2]-was.at[2])*f[2])/d;CHECK(see>.93);
        if(id=="nearer")CHECK(d<F);if(id=="back")CHECK(d>F);if(id=="round"&&std::fabs(tilt)<1)CHECK(std::fabs(d-F)<1e-6);if(id=="up")CHECK(was.at[2]>30.5);
        s.room=1.1;CHECK(id=="round"||dist(view(s,1).at,a.at)<=.5+1e-9);s.room=.2;CHECK(id=="round"||dist(view(s,1).at,a.at)<1e-9);}
    {   auto to=[](const char* m){shotkinds::Shot k;k.move=m;auto s=shotOf({0,0,10},0,0,k);const auto v=view(s,1);return v.at;};CHECK(to("left")[0]<-1&&to("right")[0]>1&&to("nearer")[1]>1&&to("back")[1]<-1);}   // north: left is west
    {   shotkinds::Shot a;a.seconds=3;a.lens="long";shotkinds::Shot b;b.seconds=2;Reel r({shotOf({0,0,0},0,0,a),shotOf({9,0,0},0,0,b)},1000);using I=Reel::Is;
        CHECK(r.at(1000).is==I::Leaving&&r.at(1000+DarkMs).is==I::Shows&&r.at(1000+DarkMs).shot==0&&r.shots()[0].across<30);CHECK(r.at(1000+DarkMs+2999).shot==0&&r.at(1000+DarkMs+3000).shot==1);
        CHECK(std::fabs(r.at(1000+DarkMs+4000).u-.5)<1e-9&&r.at(1000+DarkMs+5000).is==I::Coming&&r.at(1000+2*DarkMs+5000).is==I::Over);
        r.skip(1000+DarkMs+500);CHECK(r.at(1000+DarkMs+500).is==I::Shows&&r.at(1000+2*DarkMs+500).is==I::Coming&&r.at(1000+3*DarkMs+500).is==I::Over);r.skip(1000+DarkMs+600);CHECK(r.end()==1000+2*DarkMs+500);
        Reel q({shotOf({0,0,0},0,0,a)},0);q.skip(10);CHECK(q.end()==2*DarkMs);CHECK(Reel().at(5).is==I::Over);}
    {   // Whoever finished: from before him, his chest in the middle, out of walls, and round him without a wall being asked for more than there is.
        const auto open=hero({10,20,5},0,[](const flycam::Vec3&,const flycam::Vec3&){return true;});CHECK(open&&open->at.at[1]>22.5&&std::fabs(open->at.pitch)<.2);const auto f=flycam::forward(open->at);CHECK(f[1]<-.8);
        const auto last=view(*open,1);CHECK(std::hypot(last.at[0]-10,last.at[1]-20)>3&&dist(last.at,open->at.at)>1);
        {const auto sits=hero({10,20,5},0,[](const flycam::Vec3&,const flycam::Vec3&){return true;},true);CHECK(sits&&open&&sits->at.at[2]<open->at.at[2]-.4);}   // his face is lower then
        const auto wall=hero({10,20,5},0,[](const flycam::Vec3&,const flycam::Vec3& to){return to[1]<20;});CHECK(wall&&wall->at.at[1]<20);CHECK(!hero({0,0,0},0,[](const flycam::Vec3&,const flycam::Vec3&){return false;}));}
    if(failures)return 1;
    std::puts("PASS: what a job's cameras show");return 0;}
