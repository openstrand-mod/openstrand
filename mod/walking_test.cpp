// walking.h: a foot that is down stays there, nothing jumps, whoever goes somewhere arrives and stands as he should, on level ground, up a slope and round a corner.
#include "walking.h"
#include "../common/test_support.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
using namespace mod;using walking::Walker;using walking::V3;
constexpr double Pi=3.14159265358979323846;
static double flat(const V3& a,const V3& b){return std::hypot(a[0]-b[0],a[1]-b[1]);}
// Everything about one way: the most a planted foot moved, the quickest any joint moved against the body, how much the hips went up and down.
struct Seen { double slid=0,quick=0,jerk=0,high=0,low=9,seconds=0,wander=0; };
static Seen go(Walker& w,const V3& to,double pace,std::optional<double> facing,const walking::Ground& g,double dt,double most,double height=1){
    auto b=acting::standard();for(auto& t:b.t)for(double& c:t)c*=height;b.height=height;Seen s;std::vector<acting::V3> was;acting::Gait last=w.gait();V3 at=w.at();const V3 from=at;double yaw=w.yaw(),v=0;double t=0;
    const auto world=[](const V3& p,double y,const acting::V3& a){return V3{p[0]+std::cos(y)*a[0]+std::sin(y)*a[1],p[1]-std::sin(y)*a[0]+std::cos(y)*a[1],p[2]+a[2]};};
    while(t<most){w.step(dt,to,pace,facing,g);t+=dt;const auto gait=w.gait();const auto a=acting::act(b,personkinds::Pose::Stand,t,7,{},0,&gait);const auto p=acting::place(b,a);
        if(!was.empty()){for(unsigned j=1;j<acting::Joints;++j){double d=0;for(size_t i=0;i<3;++i)d+=std::pow(p.at[j][i]-was[j][i],2);s.quick=std::max(s.quick,std::sqrt(d)/dt);}
            const double up=(p.at[1][2]-was[1][2])/dt;s.jerk=std::max(s.jerk,std::fabs(up-v)/dt);v=up;
            for(int i=0;i<2;++i)if(gait.foot[i].heel==0&&last.foot[i].heel==0&&gait.go>.99&&last.go>.99){const auto x=world(w.at(),w.yaw(),{(i?-1:1)*gait.foot[i].ankle[0],gait.foot[i].ankle[1],gait.foot[i].ankle[2]}),y=world(at,yaw,{(i?-1:1)*last.foot[i].ankle[0],last.foot[i].ankle[1],last.foot[i].ankle[2]});s.slid=std::max(s.slid,std::hypot(x[0]-y[0],x[1]-y[1]));}}
        if(w.speed()>.8*pace){s.high=std::max(s.high,p.at[1][2]);s.low=std::min(s.low,p.at[1][2]);}
        was=p.at;last=gait;at=w.at();yaw=w.yaw();s.wander=std::max(s.wander,flat(at,from));s.seconds=t;if(w.there()&&t>.3)break;}
    return s;}
int main(){
    const walking::Ground level=[](double,double,double){return std::optional<double>(0.);};
    for(const double pace:{walking::Walk,walking::Hurry,walking::Run})for(const double dt:{1/30.,1/60.,1/144.}){Walker w;w.stand({0,0,0},0);const auto s=go(w,{0,30,0},pace,Pi/2,level,dt,60);
        if(failures==0&&(!w.there()||s.slid>1e-6))std::printf("pace %.2f dt %.4f there %d slid %g\n",pace,dt,int(w.there()),s.slid);
        CHECK(w.there()&&flat(w.at(),{0,30,0})<.36&&std::fabs(std::remainder(w.yaw()-Pi/2,2*Pi))<.05&&s.seconds<30/pace+4&&s.slid<1e-6&&std::fabs(w.at()[2])<1e-6);
        CHECK(s.quick<2.2*pace+3.5&&s.high-s.low>.015&&s.high-s.low<(pace>3?.14:.075)&&s.high<1.02&&s.low>.80);                                  // a hand's breadth up and down, no more
        if(dt<.01)CHECK(s.jerk*dt*dt<.009);}                                                                      // and never a jolt: in one picture no more than that beside where it was going
    // Standing: it stands as the pose does, its feet beside it, and nothing of a stride is left.
    {Walker w;w.stand({3,4,5},1);const auto g=w.gait();CHECK(!w.moves()&&w.there()&&g.go==0&&std::fabs(g.foot[0].ankle[0]-g.foot[1].ankle[0])<1e-9&&g.foot[0].ankle[2]==.085);go(w,{3,4,5},1,{},level,1/60.,1);CHECK(!w.moves()&&w.there()&&w.at()==V3({3,4,5}));}
    // Turned round where it stands: with steps, not like a figure on a plate, and it stays there.
    {Walker w;w.stand({0,0,0},0);const auto s=go(w,{0,0,0},1.35,3.0,level,1/60.,10);CHECK(w.there()&&std::fabs(std::remainder(w.yaw()-3.0,2*Pi))<.05&&s.wander<.01&&s.seconds>.8&&s.seconds<4&&s.quick<6);const auto g=w.gait();for(auto& f:g.foot)CHECK(std::fabs(f.ankle[1])<.06&&std::fabs(f.toe-7)<20);}
    // Somewhere behind him: he turns first and does not go round in a circle; and round a corner in the middle of the way.
    {Walker w;w.stand({0,0,0},0);const auto s=go(w,{0,-8,0},1.35,{},level,1/60.,20);CHECK(w.there()&&s.wander<8.4&&s.seconds<11);Walker c;c.stand({0,0,0},0);for(int i=0;i<240;++i)c.step(1/60.,{0,40,0},1.35,{},level);const auto t=go(c,{30,5,0},1.35,{},level,1/60.,60);CHECK(c.there()&&t.slid<1e-6&&t.quick<9);}
    // Up and down a hill he is on the ground; over an edge he does not step.
    {const walking::Ground hill=[](double,double y,double){return std::optional<double>(y<20?y*.3:6-(y-20)*.25);};Walker w;w.stand({0,0,0},0);double off=0;for(int i=0;i<60*40&&!(w.there()&&i>60);++i){w.step(1/60.,{0,40,1},1.35,{},hill);off=std::max(off,std::fabs(w.at()[2]-*hill(0,w.at()[1],0)));}CHECK(w.there()&&off<.14);
     // Over an edge he falls no quicker than anybody and stands below it; onto a crate he climbs; into a rock he does not.
     const walking::Ground edge=[](double,double y,double){return std::optional<double>(y<5?0.:-12.);};Walker e;e.stand({0,0,0},0);double was=0,most=0,first=-1,down=-1;int n=0;for(;n<60*20&&!(e.there()&&n>60);++n){e.step(1/60.,{0,9,0},1.35,{},edge);most=std::max(most,(was-e.at()[2])*60);was=e.at()[2];if(first<0&&was<-1)first=n/60.;if(down<0&&was<-11.9)down=n/60.;}CHECK(down-first>.8&&down-first<2&&e.there()&&std::fabs(e.at()[2]+12)<.01&&most>8&&most<17);
     const walking::Ground crate=[](double,double y,double){return std::optional<double>(y>5&&y<9?1.2:0.);};Walker c;c.stand({0,0,0},0);go(c,{0,7,0},1.35,{},crate,1/60.,20);CHECK(c.there()&&std::fabs(c.at()[2]-1.2)<.01);
     const walking::Ground rock=[](double,double y,double){return std::optional<double>(y>5?9.:0.);};Walker r;r.stand({0,0,0},0);go(r,{0,7,0},1.35,{},rock,1/60.,20);CHECK(std::fabs(r.at()[2])<.01);}
    // On a lift that rises and turns they stand as they stood, and walk on it as on the ground.
    {Walker w;w.stand({1,2,0},.3);double z=0,slid=0;const auto up=[&](double dz,double turn){z+=dz;w.carried([&](const V3& p){const double c=std::cos(turn),s=std::sin(turn);return V3{p[0]*c+p[1]*s,p[1]*c-p[0]*s,p[2]+dz};},turn);};const walking::Ground floor=[&](double,double,double){return std::optional<double>(z);};
     auto was=w.gait();for(int i=0;i<300;++i){up(.02,.004);w.step(1/60.,w.at(),0,{},floor);const auto g=w.gait();for(int k=0;k<2;++k)slid=std::max(slid,std::hypot(g.foot[k].ankle[0]-was.foot[k].ankle[0],g.foot[k].ankle[1]-was.foot[k].ankle[1],g.foot[k].ankle[2]-was.foot[k].ankle[2]));was=g;}
     CHECK(slid<1e-9&&std::fabs(w.at()[2]-6)<1e-9&&std::fabs(std::remainder(w.yaw()-1.5,2*Pi))<1e-9&&w.there());
     for(int i=0;i<240;++i){up(.02,0);w.step(1/60.,{w.at()[0]+1,w.at()[1]+4,z},1.35,{},floor,true);}CHECK(w.speed()>1.2&&std::fabs(w.at()[2]-z)<.02);}
    // A tall and a small one: as long steps as their legs are.
    {double steps[2]={0,0};for(int i=0;i<2;++i){Walker w;w.stand({0,0,0},0,i?1.15:.8);const auto s=go(w,{0,20,0},1.35,{},level,1/60.,40,i?1.15:.8);CHECK(w.there()&&s.slid<1e-6);steps[i]=s.high;}CHECK(steps[1]>steps[0]*1.3);}
    if(!failures)std::puts("PASS: whoever walks stays on his feet");
    return failures?1:0;
}
