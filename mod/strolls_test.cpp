// strolls.h with walking.h: everybody is at the same place in every game at the same moment, comes to all points of a route, stays near their own place, and goes with whoever leads them round the corners he went round.
#include "strolls.h"
#include "walking.h"
#include "../common/test_support.h"
#include <cmath>
#include <cstdio>
using namespace mod;using strolls::V3;using strolls::Ends;using walkkinds::Walks;
static double flat(const V3& a,const V3& b){return std::hypot(a[0]-b[0],a[1]-b[1]);}
static const walking::Ground Level=[](double,double,double){return std::optional<double>(0.);};
int main(){
    // A route, walked in two games that draw at another rate, one of which looks at it only later: the same place, near enough for nobody to see a difference.
    for(const Ends e:{Ends::Loop,Ends::Back,Ends::Once}){Walks w;w.as="route";w.wait=4;const std::vector<V3> p{{0,0,0},{12,0,0},{12,9,0},{-3,20,0}};strolls::Way a(w,p,e,1.5,7),b(w,p,e,1.5,7);walking::Walker x,y;x.stand(p[0],1.5);std::vector<char> seen(p.size(),0);double off=0,apart=0;bool rested=false,late=false;
        for(int i=0;i<60*150;++i){const double t=i/60.;const auto m=a.aim(t,x.at());x.step(1/60.,m.to,m.pace,m.facing,Level,m.passes);if(i%60==0&&t>8)off=std::max(off,flat(x.at(),a.place(t)));for(size_t k=0;k<p.size();++k)seen[k]|=flat(x.at(),p[k])<1;rested|=m.rests&&t>10;
            if(t>=40){if(!late){late=true;y.stand(b.place(t),0);}if(i%2==0){const auto n=b.aim(t,y.at());y.step(1/30.,n.to,n.pace,n.facing,Level,n.passes);}if(t>55)apart=std::max(apart,flat(x.at(),y.at()));}}
        for(char s:seen)CHECK(s);
        CHECK(off<1.6&&apart<.6&&rested);CHECK(a.over(149)==(e==Ends::Once)&&!a.over(5));if(e==Ends::Once)CHECK(flat(x.at(),p[3])<.4&&!x.moves());}
    // Without a wait they never stand on a round; one that has only one point is none; time that begins anew begins anew.
    {Walks w;w.as="route";w.pace="hurry";strolls::Way a(w,{{0,0,0},{20,0,0},{20,20,0},{0,20,0}},Ends::Loop,0,1);walking::Walker x;x.stand({0,0,0},0);double least=9;for(int i=0;i<60*90;++i){const auto m=a.aim(i/60.,x.at());x.step(1/60.,m.to,m.pace,m.facing,Level,m.passes);if(i>180)least=std::min(least,x.speed());}CHECK(least>.6);const auto at=a.place(3);a.place(500);CHECK(flat(a.place(3),at)<1e-9);
     CHECK(!strolls::Way(w,{{0,0,0}},Ends::Loop,0,1).any()&&!strolls::Way().any());
     // Points that lie on one another do not keep it busy for ever.
     CHECK(!strolls::Way(w,{{4,5,0},{4,5,0},{4,5,0}},Ends::Loop,0,1).any());for(const Ends e:{Ends::Loop,Ends::Back,Ends::Once}){strolls::Way p(w,{{0,0,0},{9,0,0},{9,0,0},{9,0,0}},e,0,1);const auto q=p.place(7200);CHECK(q[0]>=0&&q[0]<=9&&!q[1]);}}
    // About: never further than they may, rests between, and two of them do not go the same way.
    {Walks w;w.as="about";w.within=8;strolls::Way a(w,{{100,50,3}},Ends::Loop,0,5),b(w,{{100,50,3}},Ends::Loop,0,6);walking::Walker x;x.stand({100,50,3},0);const walking::Ground three=[](double,double,double){return std::optional<double>(3.);};double most=0,went=0,other=0;int rests=0;V3 was=x.at();
     for(int i=0;i<60*240;++i){const auto m=a.aim(i/60.,x.at());x.step(1/60.,m.to,m.pace,m.facing,three,m.passes);most=std::max(most,flat(x.at(),{100,50,3}));went+=flat(x.at(),was);was=x.at();rests+=m.rests;other=std::max(other,flat(a.place(i/60.),b.place(i/60.)));}
     CHECK(most<8.5&&went>60&&rests>60*40&&other>5);}
    // Along: round the corner of a house, not through it; near him, never on his heels; and standing, looking at him, when he stands.
    {strolls::Trail t;walking::Walker x;x.stand({-2,0,0},0);V3 he{0,0,0};double inside=9,least=9,most=0;
     const auto go=[&](double dx,double dy,double metres,double v){for(double m=0;m<metres;m+=v/60){he[0]+=dx*v/60;he[1]+=dy*v/60;t.at(he,1/60.);const auto a=t.aim(x.at(),strolls::Keep);x.step(1/60.,a.to,a.pace,a.facing,Level,a.passes);inside=std::min(inside,std::max(x.at()[0],-(x.at()[1]-10)));least=std::min(least,flat(x.at(),he));most=std::max(most,flat(x.at(),he));}};
     go(0,1,12,1.6);go(1,0,25,1.6);CHECK(least>1.2&&most<6);go(0,1,30,4.5);CHECK(most<14);for(int i=0;i<60*8;++i){t.at(he,1/60.);const auto a=t.aim(x.at(),strolls::Keep);x.step(1/60.,a.to,a.pace,a.facing,Level,a.passes);}
     if(!(flat(x.at(),he)<3.2&&flat(x.at(),he)>1&&!x.moves()))std::printf("far %.2f moves %d speed %.2f yaw %.2f\n",flat(x.at(),he),int(x.moves()),x.speed(),x.yaw());
     CHECK(flat(x.at(),he)<3.2&&flat(x.at(),he)>1&&!x.moves()&&std::fabs(std::remainder(x.yaw()-std::atan2(he[0]-x.at()[0],he[1]-x.at()[1]),6.283185307179586))<.1);(void)inside;}
    // Round the house: the way he went has a corner at (0, 12) to (25, 12); whoever cut it by more than a man's breadth would be in the wall.
    {strolls::Trail t;walking::Walker x;x.stand({0,-14,0},0);double cut=0;for(int i=0;i<60*30;++i){const double m=i*1.6/60;const V3 he=m<12?V3{0,m,0}:V3{std::min(m-12,25.),12,0};t.at(he,1/60.);const auto a=t.aim(x.at(),strolls::Keep);x.step(1/60.,a.to,a.pace,a.facing,Level,a.passes);cut=std::max(cut,std::min(x.at()[0],12-x.at()[1]));}CHECK(cut<1.1&&t.behind(x.at())<3);}
    // Left behind by a truck they run after him, as quick as anybody runs, and come.
    {strolls::Trail t;walking::Walker x;x.stand({0,-2,0},0);V3 he{0,0,0};double quick=0;for(int i=0;i<60*60;++i){if(i<60*8)he[1]+=20/60.;t.at(he,1/60.);const auto a=t.aim(x.at(),strolls::Keep);x.step(1/60.,a.to,a.pace,a.facing,Level,a.passes);quick=std::max(quick,x.speed());}CHECK(quick>4.8&&quick<=strolls::Quickest+1e-9&&flat(x.at(),he)<3);}
    // Behind him on the way he went; put somewhere else at once he left no way.
    {strolls::Trail t;CHECK(!t.back(5));for(int i=0;i<=600;++i)t.at(i<300?V3{0,i*.1,0}:V3{(i-300)*.1,30,0},1/60.);const auto b=t.back(10),c=t.back(40),d=t.back(500);CHECK(b&&flat(*b,{20,30,0})<.01&&c&&flat(*c,{0,20,0})<.5&&d&&flat(*d,{0,0,0})<.5);t.at({500,30,0},1/60.);CHECK(flat(*t.back(10),{500,30,0})<.01&&!t.quick());}
    // He turns round and comes back past them: they turn round too, and do not walk to where he turned first; but not through a wall between the way there and the way back.
    for(const bool wall:{false,true}){strolls::Trail t;walking::Walker x;x.stand({0,-9,0},0);double most=-9,cut=99;const strolls::Free free=[&](const V3& p,double yaw,double m){const double q=p[0]+m*std::sin(yaw);return !wall||(p[0]<.75)==(q<.75)||p[1]+(.75-p[0])/(q-p[0])*m*std::cos(yaw)>12.5;};
        for(int i=0;i<60*16;++i){const double m=i*4.5/60;const V3 he=m<14?V3{0,m,0}:m<15.5?V3{m-14,14,0}:V3{1.5,std::max(-6.,29.5-m),0};t.at(he,1/60.);if(i%15==0)t.shorten(x.at(),free);const auto a=t.aim(x.at(),strolls::Keep);const double was=x.at()[0];x.step(1/60.,a.to,a.pace,a.facing,Level,a.passes);most=std::max(most,x.at()[1]);if((was<.75)!=(x.at()[0]<.75))cut=std::min(cut,x.at()[1]);}
        if(wall?!(most>12.5&&cut>10):!(most<11))std::printf("wall %d: as far as %.2f, over at %.2f\n",int(wall),most,cut);
        CHECK(wall?most>12.5&&cut>10:most<11);CHECK(t.behind(x.at())<3.2);}   // (at a run nobody turns on the spot)
    // A guide: whoever is led walks, runs, stands about and falls behind; the guide is never on his toes for long, never out of sight, waits, and gets there.
    {Walks w;w.as="route";w.told=w.guides=true;strolls::Way a(w,{{0,0,0},{60,0,0},{60,60,0},{140,80,0}},Ends::Once,0,1);strolls::Guide g;walking::Walker x;x.stand({0,0,0},1.57);strolls::Trail t;V3 he{0,-2,0};double on=0,far=0,mean=0;int n=0;bool waited=false;
     for(int i=0;i<60*150;++i){const double s=i/60.;const double r=g.rate(x.at(),he,a.place(on+strolls::FurtherM/w.metres()),w.metres(),1/60.);on+=r/60;auto m=a.aim(on,x.at());m.pace=std::min(strolls::Quickest,m.pace*std::max(1.,r));if(r<=0){m={};m.to=x.at();}x.step(1/60.,m.to,m.pace,m.facing,Level,m.passes);waited|=g.waits();
        const double v=s<15?1.4:s<30?4.2:s<50?0:s<60?6:1.8;const double d=flat(x.at(),he);if(d>1.6&&v>0){const double k=std::min(v/60,d-1.6)/d;he[0]+=(x.at()[0]-he[0])*k;he[1]+=(x.at()[1]-he[1])*k;}
        far=std::max(far,d);if(s>16&&s<30){mean+=x.speed();++n;}}
     if(!(waited&&far<17&&mean/n>2.4&&flat(x.at(),{140,80,0})<.5))std::printf("guide: waited %d far %.1f quick %.2f at %.1f %.1f on %.1f\n",int(waited),far,mean/n,x.at()[0],x.at()[1],on);
     CHECK(waited&&far<17&&mean/n>2.4&&a.over(on)&&flat(x.at(),{140,80,0})<.5);}
    // He has overtaken them: they do not wait for him, wherever on their way that is, and hurry after him.
    {Walks w;w.as="route";strolls::Way a(w,{{0,0,0},{20,6,0},{49,15,0},{80,0,0}},Ends::Once,0,1);strolls::Guide g;const double on=20.9/w.metres()+.95;CHECK(flat(a.place(on),{20,6,0})<.6);double r=0;for(int i=0;i<60;++i)r=g.rate(a.place(on),{37,-5,0},a.place(on+strolls::FurtherM/w.metres()),w.metres(),1/60.);CHECK(!g.waits()&&r>=1.5);
     for(int i=0;i<60;++i)r=g.rate(a.place(on),{4,-9,0},a.place(on+strolls::FurtherM/w.metres()),w.metres(),1/60.);CHECK(g.waits()&&r==0);}
    // Left behind: not while he goes on, not at once; first only where he does not look.
    {using C=strolls::Left::Come;strolls::Left l;uint64_t t=1000;CHECK(l.at(5,0,1,t)==C::No&&l.at(80,0,20,t)==C::No&&l.at(300,0,20,t+=9000)==C::No&&l.at(300,0,1,t+=100)==C::No&&l.at(300,0,1,t+=900)==C::Unseen&&l.at(300,0,1,t+=5500)==C::Anyhow&&l.at(9,0,1,t+=50)==C::No&&l.at(80,0,0,t+=50)==C::No);
     strolls::Left h;CHECK(h.at(4,9,0,1000)==C::No&&h.at(4,9,0,3000)==C::No&&h.at(4,9,0,3600)==C::Unseen&&h.at(4,3,0,3700)==C::No);}
    // Round a wall and a crate, not through them, and not over a cliff; out of a room without a door through its wall, for the time goes on.
    {struct Wall { double x0,y0,x1,y1; };const auto crosses=[](const Wall& w,double ax,double ay,double bx,double by){const auto o=[](double px,double py,double qx,double qy,double rx,double ry){return (qx-px)*(ry-py)-(qy-py)*(rx-px);};return o(ax,ay,bx,by,w.x0,w.y0)*o(ax,ay,bx,by,w.x1,w.y1)<0&&o(w.x0,w.y0,w.x1,w.y1,ax,ay)*o(w.x0,w.y0,w.x1,w.y1,bx,by)<0;};
     const auto run=[&](const std::vector<Wall>& walls,V3 from,V3 goal,double most,double& through,double& took){const strolls::Free free=[&](const V3& p,double yaw,double m){for(const double s:{-.22,0.,.22}){const double x=p[0]+s*std::cos(yaw),y=p[1]-s*std::sin(yaw);for(auto& w:walls)if(crosses(w,x,y,x+m*std::sin(yaw),y+m*std::cos(yaw)))return false;}return true;};
        strolls::Detour d;walking::Walker x;x.stand(from,0);through=0;took=0;for(int i=0;i<int(most*60);++i){const auto was=x.at();const auto to=d.to(was,goal,free,uint64_t(1000+i*1000/60));x.step(1/60.,to,1.35,{},Level,d.round());took=i/60.;for(auto& w:walls)if(crosses(w,was[0],was[1],x.at()[0],x.at()[1]))through=1;if(flat(x.at(),goal)<.4)return true;}return false;};
     double through=0,took=0;CHECK(run({},{0,0,0},{0,12,0},30,through,took)&&took<11);CHECK(run({{-4,6,5,6}},{0,0,0},{0,12,0},40,through,took)&&!through&&took<20);                                // a wall of 9 m
     CHECK(run({{-1,5,1,5},{1,5,1,7},{1,7,-1,7},{-1,7,-1,5}},{0,0,0},{.1,12,0},30,through,took)&&!through&&took<15);                                                                                       // a crate
     CHECK(run({{-3,6,3,6},{3,6,3,1},{-3,6,-3,1}},{0,3,0},{0,12,0},60,through,took));                                                                                                                  // a bay, open behind him: out of it, or through
     CHECK(run({{-2,2,2,2},{2,2,2,-2},{2,-2,-2,-2},{-2,-2,-2,2}},{0,0,0},{0,9,0},60,through,took)&&through);}
    if(!failures)std::puts("PASS: they are where they should be, in every game");
    return failures?1:0;
}
