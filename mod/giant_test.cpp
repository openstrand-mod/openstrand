// Bodies of another size (giant.h): growing, the camera, long steps, what is under the feet, landing.
#define TEST_LABEL "giant"
#include "giant.h"
#include "../common/test_support.h"
#include <cmath>
#include <cstdio>
using namespace mod;
static giant::World flat(double z=10){giant::World w;w.ground=[z](double,double,double from,double down)->std::optional<double>{return from>=z&&from-down<=z?std::optional<double>(z):std::nullopt;};return w;}
int main(){
    {giant::Grow g;CHECK(g.to(1,.1)==1&&g.still());double last=1;for(int i=0;i<200;++i){const double k=g.to(5,.01);CHECK(k>=last&&k<=5);last=k;}CHECK(last==5&&g.still());for(int i=0;i<200;++i)g.to(.5,.01);CHECK(g.now()==.5);g.set(3);CHECK(g.now()==3&&g.still());}
    // The camera: the same way round, as many times as far; a wall brings it nearer, never into his head.
    {const auto c=giant::camera({10,20,5},{10,17,6.9},5);CHECK(c[0]==10&&std::fabs(c[1]-5)<1e-9&&std::fabs(c[2]-14.5)<1e-9);
     const auto n=giant::camera({0,0,0},{0,-3,1.8},5,[](const giant::Vec3&,const giant::Vec3&){return 8.;});CHECK(n[1]<-5&&n[1]>-8);const auto w=giant::camera({0,0,0},{0,-3,1.8},5,[](const giant::Vec3&,const giant::Vec3&){return .1;});CHECK(w[1]<-1.5);
     const auto small=giant::camera({0,0,0},{0,-3,1.8},.4);CHECK(std::fabs(small[1]+1.2)<1e-9);}
    // Steps: five times as far as the game walks him, along the way he looks; nothing while he stands, or for somebody of his own size. The game walks him
    // from where he was put, but in some frames after a teleport not at all.
    struct Game { giant::Vec3 at{0,0,10};int n=0;double rate=1; };
    const auto walk=[](giant::Strider& s,Game& g,const giant::World& w,int frames,double natural,double yaw,double k,bool really=true){int put=0;for(int i=0;i<frames;++i){++g.n;if(really&&(g.rate>=1||g.n%2))  {g.at[0]+=std::sin(yaw/57.29577951)*natural*.02;g.at[1]+=std::cos(yaw/57.29577951)*natural*.02;}
        if(const auto p=s.step(.02,g.at,natural,yaw,k,w)){g.at=*p;++put;}}return put;};
    {giant::Strider s;Game g;auto w=flat();walk(s,g,w,20,2,90,5);const double x=g.at[0];const int put=walk(s,g,w,100,2,90,5);CHECK(put==100&&std::fabs(g.at[0]-x-20)<.01&&std::fabs(g.at[1])<1e-6&&g.at[2]==10);
     // The key is let go, and the game goes on saying two metres a second: he stands within a quarter of a second.
     const double stop=g.at[0];walk(s,g,w,300,2,90,5,false);CHECK(!s.on()&&g.at[0]-stop<3);const double there=g.at[0];walk(s,g,w,300,2,90,5,false);CHECK(g.at[0]==there);
     giant::Strider t;Game h;CHECK(walk(t,h,w,200,2,90,5,false)==0&&h.at[0]==0);                  // he never moved: he is not taken anywhere
     giant::Strider u;Game e;CHECK(walk(u,e,w,50,2,90,1)==0&&std::fabs(e.at[0]-2)<1e-6);           // his own size: the game's steps
     // Half of the frames without a step of the game's own: his way is the same.
     giant::Strider v;Game f;f.rate=.5;walk(v,f,w,30,2,90,5);const double y=f.at[0];walk(v,f,w,100,2,90,5);CHECK(std::fabs(f.at[0]-y-20)<.05);
     // Put somewhere else he goes on from there.
     f.at={500,0,10};walk(v,f,w,10,2,90,5);CHECK(f.at[0]>500&&f.at[0]<504);}
    {giant::Strider s;Game g;auto w=flat();w.hit=[](const giant::Vec3& a,const giant::Vec3& b)->std::optional<giant::Vec3>{return a[0]<=9&&b[0]>=9&&a[2]<14?std::optional<giant::Vec3>(giant::Vec3{9,a[1],a[2]}):std::nullopt;};
     for(int i=0;i<200;++i){
         g.at[0]=std::min(g.at[0]+.04,8.9);if(const auto p=s.step(.02,g.at,2,90,5,w))g.at=*p;}
     CHECK(g.at[0]>6&&g.at[0]<9);}   // a wall
    {giant::Strider s;Game g;giant::World w;w.ground=[](double x,double,double from,double down)->std::optional<double>{const double z=x>5?12.:10.;return from>=z&&from-down<=z?std::optional<double>(z):std::nullopt;};double most=0;
     for(int i=0;i<120;++i){const double z=g.at[2];walk(s,g,w,1,2,90,5);most=std::max(most,g.at[2]-z);}CHECK(g.at[2]==12&&most<.5);}   // up a step he is taller than
    {giant::Strider s;Game g;giant::World w;w.ground=[](double x,double,double from,double down)->std::optional<double>{const double z=x>5?-90.:10.;return from>=z&&from-down<=z?std::optional<double>(z):std::nullopt;};int put=0;
     for(int i=0;i<100&&g.at[0]<5;++i)put+=walk(s,g,w,1,2,90,5);CHECK(put>10&&walk(s,g,w,20,2,90,5)==0&&!s.on());}   // over an edge
    // Under its feet: who is near, while it walks; not who stands on a roof, not somebody of nearly the same size.
    {CHECK(!giant::under({0,0,0},5,0,0,{1,0,0})&&giant::under({0,0,0},5,2,0,{1,0,0})&&!giant::under({0,0,0},5,2,0,{3,0,0})&&!giant::under({0,0,0},5,2,0,{1,0,6})&&!giant::under({0,0,0},1.2,2,0,{.1,0,0}));
     const auto u=giant::under({0,0,0},5,2,0,{0,1,0});CHECK(u&&u->speed[1]>4&&u->speed[0]==0&&u->speed[2]>5&&u->part>.5);const auto edge=giant::under({0,0,0},5,2,0,{0,2.5,0});CHECK(edge&&edge->part>=.6&&edge->part<u->part);const auto far=giant::under({0,0,0},5,0,15,{5,0,0});CHECK(far&&far->part<u->part);CHECK(!giant::under({0,0,0},5,0,15,{9.5,0,0}));}
    {giant::Falls f;double z=40,v=0;int n=0;double fast=0;for(int i=0;i<200;++i){v+=9.81*.02;z=std::max(10.,z-v*.02);if(const double s=f.look(z,.02);s>0){++n;fast=s;}}CHECK(n==1&&fast>18&&fast<26);
     giant::Falls w;int m=0;for(int i=0;i<200;++i)m+=w.look(10-i*.02,.02)>0;CHECK(m==0);}   // walking down a hill is no landing
    if(!failures)std::puts("giant tests passed");
    return failures?1:0;
}
