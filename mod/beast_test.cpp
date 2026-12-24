#define TEST_LABEL "beast"
#include "beast.h"
#include "../common/test_support.h"
#include <cmath>
#include <cstdio>
using namespace mod;
int main(){
    const beast::Ground flat=[](double,double,double)->std::optional<double>{return 10.;};
    for(uint8_t t=0;t<5;++t){const auto* n=beast::of(t);CHECK(n&&n->type==t&&n->walk>0&&n->run>n->walk&&n->far>n->blows[0].wide&&n->blows[0].name);
        for(auto& w:n->blows){CHECK(!w.name||(w.hitMs<w.strikeMs&&w.wide>0&&w.throwM>0&&w.press[0].control&&(w.goes>0)==(&w==&n->blows[beast::Leap])));for(auto& q:w.press)CHECK(!q.control||(q.from<q.to&&q.to<=w.strikeMs));CHECK(!w.throwsMs||(w.aims&&w.throwsMs<w.hitMs));}}
    CHECK(!beast::of(5));
    const auto& titan=*beast::of(beast::Titan);const auto& quick=titan.blows[0];
    // Forward with the camera behind it: it gathers speed and goes that way, no faster than it can.
    {beast::Led b;b.begin(titan,{0,0,10},0);beast::In in;in.forward=1;beast::Out o;for(int i=0;i<200;++i)o=b.step(.05,in,flat);
     CHECK(o.goes&&std::fabs(o.speed-titan.walk)<1e-6&&std::fabs(o.at[0])<1e-6&&o.at[1]>titan.walk*9&&o.at[1]<titan.walk*10&&std::fabs(o.yaw)<1e-6&&o.off==0);
     in.fast=true;for(int i=0;i<100;++i)o=b.step(.05,in,flat);CHECK(std::fabs(o.speed-titan.run)<1e-6);
     in=beast::In();for(int i=0;i<60;++i)o=b.step(.05,in,flat);CHECK(!o.goes&&o.speed==0);}
    // Back: it turns on the spot first, no faster than its kind, and then comes.
    {beast::Led b;b.begin(titan,{0,0,10},0);beast::In in;in.forward=-1;auto o=b.step(.05,in,flat);CHECK(std::fabs(std::fabs(o.off)-180)<1e-6&&std::fabs(std::fabs(o.turned)-titan.turn)<1e-6&&o.speed==0);
     for(int i=0;i<30;++i)o=b.step(.05,in,flat);CHECK(std::hypot(o.at[0],o.at[1])<.5);
     for(int i=0;i<200;++i)o=b.step(.05,in,flat);CHECK(std::fabs(std::fabs(o.yaw)-180)<1e-6&&o.at[1]<-10&&o.off==0);}
    // To the side: a bend, and relative to the camera.
    {beast::Led b;b.begin(titan,{0,0,10},90);beast::In in;in.right=1;in.look=0;beast::Out o;for(int i=0;i<100;++i)o=b.step(.05,in,flat);CHECK(o.at[0]>10&&std::fabs(o.at[1])<1e-6);
     in.look=-90;for(int i=0;i<100;++i)o=b.step(.05,in,flat);CHECK(std::fabs(o.yaw)<1e-6&&o.at[1]>5);}
    // The ground is followed gently; no ground known keeps the height.
    {beast::Led b;b.begin(titan,{0,0,10},0);beast::In in;in.forward=1;const beast::Ground step=[](double,double y,double)->std::optional<double>{return y>4?12.:10.;};double most=0,z=10;
     for(int i=0;i<200;++i){const auto o=b.step(1/60.,in,step);most=std::max(most,o.at[2]-z);z=o.at[2];}CHECK(std::fabs(z-12)<.01&&most<.3);
     for(int i=0;i<20;++i)b.step(.05,in,[](double,double,double)->std::optional<double>{return std::nullopt;});CHECK(std::fabs(b.at()[2]-12)<.01);}
    // A strike: begins once, lands once, holds it nearly still, and rests before the next.
    {beast::Led b;b.begin(titan,{0,0,10},0);beast::In in;in.forward=1;in.strike[0]=true;int began=0,hits=0;double at=0,first=-1,second=-1;
     for(int i=0;i<2000;++i){const auto o=b.step(.005,in,flat);const double t=i*.005;if(o.began){++began;(first<0?first:second)=t;}if(o.hits){++hits;if(hits==1){at=t;CHECK(std::fabs(o.hit[1]-o.at[1]-quick.reach)<1e-6&&o.hit[2]==10);}}if(t>.2&&t<1.5)CHECK(o.strikes&&o.speed<=titan.walk*.12+1e-6);}
     CHECK(began==2&&hits==2&&std::fabs(at-quick.hitMs/1000.)<.011&&std::fabs(second-first-(quick.strikeMs+quick.restMs)/1000.)<.011);}
    // The great one has its own reach and time, and its animations are told for as long as it takes; a kind without one does nothing.
    {const auto& lion=*beast::of(beast::Quad);const auto& tail=lion.blows[1];beast::Led b;b.begin(lion,{0,0,10},0);beast::In in;in.strike[1]=true;unsigned most=0;int hits=0;
     for(int i=0;i<1000;++i){const auto o=b.step(.005,in,flat);if(i<800)CHECK(o.blow==1);if(o.blow==1)most=std::max(most,o.ms);if(o.hits){++hits;CHECK(std::fabs(o.hit[1]-o.at[1]-tail.reach)<1e-6);}in.strike[1]=false;}CHECK(hits==1&&most<tail.strikeMs&&most+10>tail.strikeMs);
     beast::Led t;t.begin(*beast::of(beast::Octopus),{0,0,10},0);in.strike[beast::Leap]=true;const auto o=t.step(.05,in,flat);CHECK(!o.began&&o.blow<0);}
    // The leap: it goes so far ahead by itself, high in the middle, strikes where it comes down, and runs on from there.
    {const auto& lion=*beast::of(beast::Quad);const auto& l=lion.blows[beast::Leap];beast::Led b;b.begin(lion,{0,0,10},0);beast::In in;in.strike[beast::Leap]=true;double most=0;beast::Out o;int hits=0;double at=0;
     for(int i=0;i<300;++i){o=b.step(.005,in,flat);in.strike={};in.forward=1;in.fast=true;most=std::max(most,o.at[2]);if(o.hits){++hits;at=o.at[1];CHECK(std::fabs(o.at[2]-10)<.2);}if(!hits)CHECK(o.flying&&o.goes);}
     CHECK(hits==1&&std::fabs(at-l.goes)<.5&&std::fabs(most-10-l.up)<.05&&std::fabs(o.at[2]-10)<1e-9&&o.speed<=lion.run+1e-9&&o.speed>1);}
    // What is aimed lands where he looked as it began, no farther than it reaches, whatever he looks at then; and it turns there.
    {const auto& t=titan.blows[beast::Quick];beast::Led b;b.begin(titan,{0,0,10},0);beast::In in;in.strike[beast::Quick]=true;in.aim=beast::Vec3{30,0,10};auto o=b.step(.01,in,flat);CHECK(o.began&&o.hit[0]==30&&o.hit[1]==0);in.strike={};in.aim=beast::Vec3{0,50,10};int hits=0;
     for(int i=0;i<400;++i){o=b.step(.01,in,flat);if(o.hits){++hits;CHECK(std::fabs(o.hit[0]-30)<1e-9&&std::fabs(o.yaw)>60);}}CHECK(hits==1);
     beast::Led c;c.begin(titan,{0,0,10},0);in.strike[beast::Quick]=true;in.aim=beast::Vec3{0,500,10};o=c.step(.01,in,flat);CHECK(std::fabs(o.hit[1]-t.reach)<1e-6);beast::Led e;e.begin(titan,{0,0,10},0);in.aim=beast::Vec3{0,1,10};o=e.step(.01,in,flat);CHECK(std::fabs(o.hit[1]-t.wide)<1e-6);}
    // It turns on the spot to what lies behind it, and says so; ahead of it, it does not.
    {beast::Led b;b.begin(titan,{0,0,10},0);beast::In in;in.forward=-1;CHECK(b.step(.05,in,flat).spins);in.forward=1;CHECK(!b.step(.05,in,flat).spins);}
    // One that flies already stays as high as it is.
    {const auto& whale=*beast::of(beast::Whale);beast::Led b;b.begin(whale,{0,0,40},0,30);beast::Out o;for(int i=0;i<100;++i)o=b.step(.05,beast::In(),flat);CHECK(std::fabs(o.at[2]-40)<1e-6&&o.flying);}
    // A gap in the ground narrower than half of it is nothing to the whale; into a wide one it sinks, and comes up the other side. What walks falls in.
    {const auto over=[](const beast::Nature& n,double wide){beast::Led b;b.begin(n,{0,0,10},0);beast::In in;in.forward=1;in.fast=true;double least=99;beast::Out o;
         for(int i=0;i<700;++i){o=b.step(.02,in,[&](double,double y,double z)->std::optional<double>{const double g=y>120&&y<120+wide?-40:10;return z+4>=g?std::optional<double>(g):std::nullopt;});CHECK(o.at[2]<10.3);least=std::min(least,o.at[2]);}CHECK(o.at[1]>120+wide+30&&std::fabs(o.at[2]-10)<.2);return least;};
     const auto& whale=*beast::of(beast::Whale);CHECK(over(whale,20)>9.9&&over(whale,90)<0&&over(*beast::of(beast::Quad),20)<0);}
    // The whale leaves the ground and comes down again; the others cannot.
    {const auto& whale=*beast::of(beast::Whale);beast::Led b;b.begin(whale,{0,0,10},0);beast::In in;in.up=1;beast::Out o;for(int i=0;i<100;++i)o=b.step(.05,in,flat);CHECK(o.flying&&o.at[2]>10+whale.climb*3&&o.at[2]<10+whale.climb*5);
     for(int i=0;i<600;++i)o=b.step(.05,in,flat);CHECK(std::fabs(b.high()-whale.high)<1e-6&&std::fabs(o.at[2]-10-whale.high)<.1&&std::fabs(o.hit[2]-(o.at[2]-whale.drop))<.1);   // too high up to strike the ground
     in.up=-1;for(int i=0;i<600;++i)o=b.step(.05,in,flat);CHECK(!o.flying&&std::fabs(o.at[2]-10)<.1);
     beast::Led t;t.begin(titan,{0,0,10},0);in.up=1;for(int i=0;i<100;++i)o=t.step(.05,in,flat);CHECK(!o.flying&&std::fabs(o.at[2]-10)<1e-6);}
    // The camera behind it, nearer before a wall and never inside it; who feels a strike.
    {const auto e=beast::eye({0,0,20},{0,1,0},30);CHECK(e[1]==-30&&e[2]==20);const auto w=beast::eye({0,0,20},{0,1,0},30,[](const beast::Vec3&,const beast::Vec3&){return 12.;});CHECK(std::fabs(w[1]+11.4)<1e-9);
     const auto c=beast::eye({0,0,20},{0,1,0},30,[](const beast::Vec3&,const beast::Vec3&){return .1;});CHECK(c[1]==-2.5);
     CHECK(beast::felt(quick,{0,0,10},{0,1,10})==1&&beast::felt(quick,{0,0,10},{quick.wide,0,10})==0&&beast::felt(quick,{0,0,10},{0,0,20})==0);
     const double half=beast::felt(quick,{0,0,10},{quick.wide*.6,0,10});CHECK(half>.4&&half<.7);}
    if(!failures)std::puts("beast tests passed");
    return failures?1:0;
}
