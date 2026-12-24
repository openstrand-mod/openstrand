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
    // Steps: five times as far as the game walks him, along the way he looks; nothing while he stands, or for somebody of his own size.
    {giant::Strider s;auto w=flat();giant::Vec3 at{0,0,10};CHECK(!s.step(.02,at,0,90,5,w)&&!s.step(.02,at,2,90,1,w));for(int i=0;i<100;++i){const auto p=s.step(.02,at,2,90,5,w);CHECK(p);at=*p;}CHECK(std::fabs(at[0]-20)<1e-6&&std::fabs(at[1])<1e-6&&at[2]==10);
     // The game moves him a little too, or not at all after a teleport: his way is the same.
     giant::Strider t;giant::Vec3 b{0,0,10};for(int i=0;i<100;++i){giant::Vec3 seen=b;seen[0]+=i%2?.04:0;b=*t.step(.02,seen,2,90,5,w);}CHECK(std::fabs(b[0]-20)<1e-6);
     // Put somewhere else he goes on from there.
     const auto q=t.step(.02,{500,0,10},2,90,5,w);CHECK(q&&std::fabs((*q)[0]-500.2)<1e-6);}
    {giant::Strider s;auto w=flat();w.hit=[](const giant::Vec3& a,const giant::Vec3& b)->std::optional<giant::Vec3>{return a[0]<=9&&b[0]>=9&&a[2]<14?std::optional<giant::Vec3>(giant::Vec3{9,a[1],a[2]}):std::nullopt;};giant::Vec3 at{0,0,10};
     for(int i=0;i<200;++i){at=*s.step(.02,at,2,90,5,w);}
     CHECK(at[0]>6&&at[0]<9);}   // a wall
    {giant::Strider s;giant::World w;w.ground=[](double x,double,double from,double down)->std::optional<double>{const double z=x>5?12.:10.;return from>=z&&from-down<=z?std::optional<double>(z):std::nullopt;};giant::Vec3 at{0,0,10};double most=0;
     for(int i=0;i<100;++i){const auto p=*s.step(.02,at,2,90,5,w);most=std::max(most,p[2]-at[2]);at=p;}CHECK(at[2]==12&&most<.5);}   // up a step he is taller than
    {giant::Strider s;giant::World w;w.ground=[](double x,double,double from,double down)->std::optional<double>{const double z=x>5?-90.:10.;return from>=z&&from-down<=z?std::optional<double>(z):std::nullopt;};giant::Vec3 at{0,0,10};int put=0;
     for(int i=0;i<100;++i)if(const auto p=s.step(.02,at,2,90,5,w)){at=*p;++put;}CHECK(put>10&&at[0]<6&&!s.on());}   // over an edge
    // Under its feet: who is near, while it walks; not who stands on a roof, not somebody of nearly the same size.
    {CHECK(!giant::under({0,0,0},5,0,0,{1,0,0})&&giant::under({0,0,0},5,2,0,{1,0,0})&&!giant::under({0,0,0},5,2,0,{3,0,0})&&!giant::under({0,0,0},5,2,0,{1,0,6})&&!giant::under({0,0,0},1.2,2,0,{.1,0,0}));
     const auto u=giant::under({0,0,0},5,2,0,{0,1,0});CHECK(u&&u->speed[1]>4&&u->speed[0]==0&&u->speed[2]>5&&u->part>.5);const auto far=giant::under({0,0,0},5,0,15,{5,0,0});CHECK(far&&far->part<u->part);CHECK(!giant::under({0,0,0},5,0,15,{9.5,0,0}));}
    {giant::Falls f;double z=40,v=0;int n=0;double fast=0;for(int i=0;i<200;++i){v+=9.81*.02;z=std::max(10.,z-v*.02);if(const double s=f.look(z,.02);s>0){++n;fast=s;}}CHECK(n==1&&fast>18&&fast<26);
     giant::Falls w;int m=0;for(int i=0;i<200;++i)m+=w.look(10-i*.02,.02)>0;CHECK(m==0);}   // walking down a hill is no landing
    if(!failures)std::puts("giant tests passed");
    return failures?1:0;
}
