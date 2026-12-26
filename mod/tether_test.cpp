// Tied together (tether.h): who holds whom, and what the rope does to whoever falls or walks off (leap.h).
#include "tether.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace mod;using leap::Vec3;using tether::One;
// A plain at height 0 that ends at y=0 in a wall straight down; far below, at -100, it goes on.
static leap::World cliff(){leap::World w;w.ground=[](double,double y,double z)->std::optional<double>{if(y<=0&&z>=-.6)return 0.;if(z>=-100.6&&z-45<-100)return -100.;return std::nullopt;};
    w.hit=[](const Vec3& a,const Vec3& b)->std::optional<Vec3>{   // the face of it, seen from outside
        if(a[1]>0&&b[1]<=0){const double u=a[1]/(a[1]-b[1]),z=a[2]+(b[2]-a[2])*u;if(z<0)return Vec3{a[0]+(b[0]-a[0])*u,0,z};}
        if(a[2]>0&&b[2]<=0){const double u=a[2]/(a[2]-b[2]),y=a[1]+(b[1]-a[1])*u;if(y<=0)return Vec3{a[0]+(b[0]-a[0])*u,y,0};}return std::nullopt;};return w;}
static double gap(const Vec3& p,const Vec3& to){return tether::apart({p[0],p[1],p[2]+leap::Body},to);}
int main(){
    // Who holds: a neighbour who stands. Nobody who falls as well, nobody further on, none who drives; and never the one who hangs from him.
    {std::vector<One> v{{30,{0,20,0},true,false},{10,{0,0,0},true,false},{20,{0,10,-5},false,false}};const auto l=tether::line(v);CHECK(l.size()==3&&l[0].id==10&&l[2].id==30);
     auto t=tether::holds(l,20,12);CHECK(t&&t->metres==12&&(t->to==Vec3{0,20,1}||t->to==Vec3{0,0,1}));
     auto g=l;g[2].stands=false;t=tether::holds(g,20,12);CHECK(t&&t->to==(Vec3{0,0,1}));g[0].stands=false;CHECK(!tether::holds(g,20,12));
     CHECK(!tether::holds(l,99,12)&&!tether::holds(l,20,0)&&!tether::holds(tether::line({v[0]}),30,12));
     // The third hangs from the second, who hangs from the first. The second is held by the first, not by the third.
     auto c=tether::line({{1,{0,0,0},true,false},{2,{0,2,-11},false,false},{3,{0,2,-22},false,false}});t=tether::holds(c,3,12);CHECK(t&&t->to==(Vec3{0,2,-10}));t=tether::holds(c,2,12);CHECK(t&&t->to==(Vec3{0,0,1}));
     c[1].at={0,2,-3};c[2].at={0,2,-14};CHECK(!tether::holds(c,3,12));   // the second still falls himself
     c=tether::line({{1,{0,0,0},true,true},{2,{0,2,-11},false,false}});CHECK(!tether::holds(c,2,12));
     CHECK(!tether::holds(tether::line({{1,{0,0,0},true,false},{2,{0,900,0},true,false}}),2,12));}
    const auto w=cliff();const leap::Tune none=[]{leap::Tune t;t.metres=0;return t;}();
    for(double fps:{20.,60.,144.}){const double dt=1/fps;
        // He runs over the edge: the game lets him fall, the rope takes over at its end, he swings against the wall and hangs there.
        leap::Leaper l;leap::In in;in.tie=leap::Tie{{0,-6,1},15};in.yaw=180;Vec3 p{0,.6,0},v{0,3,0};bool held=false;double most=0;double secs=0;
        for(;secs<6;secs+=dt){if(!l.flying()){v[2]-=9.81*dt;for(size_t i=0;i<3;++i)p[i]+=v[i]*dt;}const auto r=l.step(dt,p,in,none,w);held|=r.held;if(l.flying()){p=l.at();}if(held)most=std::max(most,gap(p,in.tie->to));}
        CHECK(held&&l.roped()&&!l.strand()&&l.flying()&&most<16.6&&std::fabs(gap(p,in.tie->to)-15)<.3&&p[2]<-9&&p[1]>-.1);
        // Forward takes him up the rope, over the edge, and he stands.
        in.forward=1;bool stood=false;double up=0;for(;up<14&&!stood;up+=dt){const auto r=l.step(dt,p,in,none,w);p=l.at();stood=r.landed;}CHECK(stood&&!l.flying()&&p[1]<=0&&std::fabs(p[2])<.1&&up>2);
        // Back lets him down again, and no further than the rope is long.
        leap::Leaper d;d.toss({0,1,-9},{});in.forward=0;in.tie->metres=8;p=d.at();for(int i=0;i<int(fps*6);++i){(void)d.step(dt,p,in,none,w);p=d.at();}CHECK(d.roped()&&gap(p,in.tie->to)<8.5);
        in.tie->metres=20;in.forward=-1;for(int i=0;i<int(fps*12);++i){(void)d.step(dt,p,in,none,w);p=d.at();}CHECK(d.roped()&&gap(p,in.tie->to)>19&&gap(p,in.tie->to)<20.2);
        // The one above is gone, or falls himself: he falls on.
        in.forward=0;in.tie.reset();auto r=d.step(dt,p,in,none,w);CHECK(r.loose&&!d.roped()&&d.flying());for(int i=0;i<int(fps*8)&&d.flying();++i){(void)d.step(dt,p,in,none,w);p=d.at();}CHECK(!d.flying()&&std::fabs(p[2]+100)<.1);}
    // Off a slab in the sky: he hangs before its edge, not under it, and steps back on to it.
    {const auto in_=[](const Vec3& p){return p[1]<0&&p[1]>-20&&p[2]<0&&p[2]>-1.5;};leap::World s;s.ground=[](double,double y,double z)->std::optional<double>{if(y<=0&&y>=-20&&z>=0)return 0.;if(z-45<-200)return -200.;return std::nullopt;};
     s.hit=[&](const Vec3& a,const Vec3& b)->std::optional<Vec3>{for(int i=0;i<=200;++i){Vec3 q;for(size_t k=0;k<3;++k)q[k]=a[k]+(b[k]-a[k])*i/200;if(in_(q))return q;}return std::nullopt;};
     const auto blocked=[&](const Vec3& a,const Vec3& b){return s.hit(a,b).has_value();};
     // Wherever he looks as he climbs: he comes up on to the edge.
     for(const double look:{180.,0.,90.})for(const double other:{-5.,-8.5,-9.6}){const leap::Tie hold{{0,other,1},10};   // with rope to spare, and with it all out at the edge
     leap::Leaper l;leap::In in;in.yaw=look;in.tie=hold;Vec3 p{0,-.2,0},v{0,2.5,0},stood=p;std::optional<leap::Tie> edge;bool under=false,stands=false,held=false;double first=0,low=0;
     for(int i=0;i<60*22&&!stands;++i){if(!l.flying()){v[2]-=p[1]>0?9.81/60:0;for(size_t k=0;k<3;++k)p[k]+=v[k]/60;if(p[1]<=0)stood=p;}
         in.tie=l.roped()&&edge?*edge:hold;in.forward=i>60*6?1:0;const auto r=l.step(1./60,p,in,none,s);held|=r.held;if(l.roped()&&!edge&&i%7==0){const auto e=tether::bent(hold,stood,l.at(),blocked);if(e.onto){edge=e;CHECK(e.metres<6&&e.to[1]>.5&&e.to[1]<1.2);}}
         if(l.flying()||r.landed)p=l.at();if(held)under|=in_(p)||in_({p[0],p[1],p[2]+1.6});if(edge&&l.roped())low=std::min(low,l.at()[2]-first);if(l.roped()&&edge&&first==0)first=l.at()[2];
         if(i==60*6)CHECK(l.roped()&&p[1]>.1&&p[2]<-1.5&&p[2]>-9);stands=r.landed;}
     CHECK(low>first-.5);CHECK(held&&edge&&stands&&!under&&p[1]<=0&&std::fabs(p[2])<.1);}
     const leap::Tie hold{{0,-5,1},10};const auto same=tether::bent(hold,{0,-5,0},{0,-5,8},blocked);CHECK(same.to==hold.to&&!same.onto);}
    // On the ground: whoever walks off is pulled back, once in a while; whoever stands while the other goes is not.
    {leap::Leaper l;leap::In in;in.tie=leap::Tie{{0,-30,1},15};Vec3 p{0,-16,0};unsigned pulls=0;double far=0;for(int i=0;i<60*12;++i){if(!l.flying())p[1]+=2./60;const auto r=l.step(1./60,p,in,none,w);pulls+=r.pulled;if(l.flying())p=l.at();far=std::max(far,gap(p,in.tie->to));}
     CHECK(pulls>=2&&pulls<=8&&far<16.4&&p[1]<-13);
     leap::Leaper s;Vec3 q{0,-12,0};for(int i=0;i<60*5;++i){in.tie->to[1]-=2./60;const auto r=s.step(1./60,q,in,none,w);CHECK(!r.pulled&&!r.held&&!s.flying());}}
    // Within its length it does nothing at all.
    {leap::Leaper l;leap::In in;in.tie=leap::Tie{{0,-10,1},15};for(int i=0;i<120;++i){const auto r=l.step(1./60,{0,-10+i*.1,0},in,none,w);CHECK(!r.left&&!r.held&&!r.pulled);}}
    // Drawn: tight it is straight, slack it hangs through, and it ends where it is tied.
    {const auto a=tether::drawn({0,0,1},{0,15,1},15),b=tether::drawn({0,0,1},{0,5,1},15);CHECK(a.size()==tether::Points&&std::fabs(a[4][2]-1)<.01&&b[4][2]<-1&&b.front()==(Vec3{0,0,1})&&b.back()==(Vec3{0,5,1}));}
    if(!failures)std::puts("tether tests passed");return failures?1:0;}
