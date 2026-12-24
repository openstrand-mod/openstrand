// Sam's leaps (leap.h) and the places that pull at him (field.h).
#include "leap.h"
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod;using leap::Vec3;
static leap::World flat(double wall=1e9){leap::World w;w.ground=[](double,double,double)->std::optional<double>{return 0.;};
    w.hit=[wall](const Vec3& a,const Vec3& b)->std::optional<Vec3>{if(a[1]<wall&&b[1]>=wall&&std::min(a[2],b[2])<30){const double u=(wall-a[1])/(b[1]-a[1]);return Vec3{a[0]+(b[0]-a[0])*u,wall,a[2]+(b[2]-a[2])*u};}
        if(a[2]>0&&b[2]<=0){const double u=a[2]/(a[2]-b[2]);return Vec3{a[0]+(b[0]-a[0])*u,a[1]+(b[1]-a[1])*u,0};}return std::nullopt;};return w;}
struct Fly { double metres=0,top=0,seconds=0,fall=0;Vec3 at{};bool landed=false; };
static Fly fly(leap::Leaper& l,Vec3 from,leap::In in,const leap::Tune& t,const leap::World& w,const std::vector<field::Field>& f={},double most=60,double dt=1./60){
    Fly o;Vec3 at=from;for(double s=0;s<most;s+=dt){const auto r=l.step(dt,at,in,t,w,field::at(f,l.flying()?l.at():at,l.speed()));if(l.flying()){at=l.at();o.top=std::max(o.top,at[2]);o.seconds+=dt;}if(r.landed){o.landed=true;o.fall=r.fall;at=l.at();break;}}
    o.at=at;o.metres=std::hypot(at[0]-from[0],at[1]-from[1]);return o;}
int main(){
    const leap::Tune t;const auto w=flat();
    // Held for a second and let go: as far as it says, the way he looks, and he is told how hard he came down.
    {leap::Leaper l;leap::In in;in.jump=true;Vec3 at{};leap::Out r;for(int i=0;i<60;++i)r=l.step(1./60,at,in,t,w);CHECK(l.phase()==leap::Phase::Charge&&r.charge==1&&!l.flying());
     const auto arc=l.arc(at,in,t,w);CHECK(arc.size()>8&&std::fabs(arc.back()[1]-t.metres)<4&&std::fabs(arc.back()[2])<.2);
     in.jump=false;r=l.step(1./60,at,in,t,w);CHECK(r.left&&l.flying());const auto f=fly(l,at,in,t,w);CHECK(f.landed&&std::fabs(f.metres-80)<3&&f.at[1]>70&&std::fabs(f.at[0])<.5&&f.top>12&&f.top<30&&f.seconds>2&&f.seconds<5&&f.fall>10);}
    // A tap is the game's own jump: he is not taken from it.
    {leap::Leaper l;leap::In in;in.jump=true;for(int i=0;i<6;++i)(void)l.step(1./60,{},in,t,w);in.jump=false;const auto r=l.step(1./60,{},in,t,w);CHECK(!r.left&&l.phase()==leap::Phase::Ground);}
    // Half a charge goes half as far or so; more of it always further.
    {double last=0;for(double s:{.3,.5,.7,.9}){leap::Leaper l;leap::In in;in.jump=true;for(double q=0;q<s;q+=1./60)(void)l.step(1./60,{},in,t,w);in.jump=false;(void)l.step(1./60,{},in,t,w);const auto f=fly(l,{},in,t,w);CHECK(f.landed&&f.metres>last+3);last=f.metres;}}
    // The way he steers counts more than where he looks, and in the air he can bend it.
    {leap::Leaper l;leap::In in;in.jump=true;in.right=1;for(int i=0;i<60;++i)(void)l.step(1./60,{},in,t,w);in.jump=false;(void)l.step(1./60,{},in,t,w);auto f=fly(l,{},in,t,w);CHECK(f.at[0]>70&&std::fabs(f.at[1])<2);
     leap::Leaper m;in=leap::In();in.jump=true;for(int i=0;i<60;++i)(void)m.step(1./60,{},in,t,w);in.jump=false;(void)m.step(1./60,{},in,t,w);in.right=1;f=fly(m,{},in,t,w);CHECK(f.at[0]>20&&f.at[1]>60);}
    // Pressed as he lands: he bounds on, further each time, but not without end; a moment later it begins anew.
    {leap::Leaper l;leap::In in;in.jump=true;Vec3 at{};for(int i=0;i<60;++i)(void)l.step(1./60,at,in,t,w);
     in.jump=false;(void)l.step(1./60,at,in,t,w);std::vector<double> far;
     for(int n=0;n<8;++n){const auto f=fly(l,at,in,t,w);at=f.at;far.push_back(f.metres);in.jump=true;const auto r=l.step(1./60,at,in,t,w);CHECK(r.left);in.jump=false;}
     CHECK(far[1]>far[0]*1.1&&far[2]>far[1]*1.1&&far[7]<t.metres*leap::BoundMax*1.1);
     (void)fly(l,at,in,t,w);for(int i=0;i<40;++i)(void)l.step(1./60,at,in,t,w);CHECK(l.bounds()==0);}
    // A wall stops him and he comes down in front of it.
    {leap::Leaper l;leap::In in;in.jump=true;const auto wall=flat(30);for(int i=0;i<60;++i)(void)l.step(1./60,{},in,t,wall);in.jump=false;(void)l.step(1./60,{},in,t,wall);const auto f=fly(l,{},in,t,wall);CHECK(f.landed&&f.at[1]<30&&f.at[1]>15);}
    // Another leap in the air, once; a glide goes further and comes down softly.
    {auto two=t;two.again=1;leap::Leaper l;leap::In in;l.toss({0,0,1},{0,20,10});for(int i=0;i<30;++i)(void)l.step(1./60,{},in,two,w);CHECK(l.flying());}
    {leap::Leaper l;auto two=t;two.again=1;leap::In in;in.jump=true;Vec3 at{};for(int i=0;i<60;++i)(void)l.step(1./60,at,in,two,w);in.jump=false;(void)l.step(1./60,at,in,two,w);for(int i=0;i<60;++i)(void)l.step(1./60,at,in,two,w);in.jump=true;auto r=l.step(1./60,at,in,two,w);CHECK(r.again);in.jump=false;(void)l.step(1./60,at,in,two,w);
     for(int i=0;i<30;++i)(void)l.step(1./60,at,in,two,w);in.jump=true;r=l.step(1./60,at,in,two,w);CHECK(!r.again);}
    {auto g=t;g.glide=true;leap::Leaper a,b;a.toss({0,0,60},{0,20,0});b.toss({0,0,60},{0,20,0});leap::In no,yes;yes.jump=true;const auto f=fly(a,{},no,g,w),s=fly(b,{},yes,g,w);CHECK(s.metres>f.metres*2&&s.fall<5&&f.fall>25);}
    // Places. Little weight: slower and further; a pad throws him as far as it says, once; a well holds him at its middle; a rising wind lifts him.
    {std::vector<field::Field> f{{field::Kind::Light,{},500,17}};leap::Leaper l;l.toss({0,0,0.1},{0,10,10});const auto s=fly(l,{},{},t,w,f);leap::Leaper m;m.toss({0,0,.1},{0,10,10});const auto n=fly(m,{},{},t,w);CHECK(s.metres>n.metres*4&&s.fall<11);
     CHECK(field::at(f,{0,0,70},{}).weight==1&&field::at(f,{501,0,1},{}).weight==1&&field::at(f,{0,0,1},{}).weight==.17);}
    {std::vector<field::Field> f{{field::Kind::Pad,{},4,120,90,45}};auto none=t;none.metres=0;leap::Leaper l;const auto r=l.step(1./60,{},{},none,w,field::at(f,{},{}));CHECK(r.left);const auto s=fly(l,{},{},none,w,f);CHECK(s.landed&&std::fabs(s.at[0]-120)<5&&std::fabs(s.at[1])<1);}
    {std::vector<field::Field> f{{field::Kind::Well,{0,0,20},30,14}};leap::Leaper l;(void)l.step(1./60,{10,0,0},{},t,w,field::at(f,{10,0,0},{}));CHECK(l.flying());const auto s=fly(l,{10,0,0},{},t,w,f,20);CHECK(!s.landed&&std::hypot(s.at[0],s.at[1])<1.5&&std::fabs(s.at[2]-20)<2);
     // Out of it: a press throws him the way he looks, whatever he can do by himself; held on, it does so once. One that looks down comes to the ground.
     auto none=t;none.metres=0;leap::In out;out.jump=true;out.yaw=90;auto o=l.step(1./60,s.at,out,none,w,field::at(f,l.at(),l.speed()));CHECK(o.again&&l.speed()[0]>25);double most=0;
     for(int i=0;i<110&&l.flying();++i){o=l.step(1./60,s.at,out,none,w,field::at(f,l.at(),l.speed()));CHECK(!o.again);most=std::max(most,l.at()[0]);}CHECK(most>32);
     leap::Leaper d;d.toss({0,0,20},{0,0,0});leap::In down;for(int i=0;i<30;++i)(void)d.step(1./60,{},down,none,w,field::at(f,d.at(),d.speed()));down.jump=true;down.pitch=-60;const auto low=fly(d,{},down,none,w,f,3);CHECK(low.landed);}
    {std::vector<field::Field> f{{field::Kind::Lift,{},12,12}};leap::Leaper l;(void)l.step(1./60,{},{},t,w,field::at(f,{},{}));CHECK(l.flying());const auto s=fly(l,{},{},t,w,f,4);CHECK(s.top>25);}
    {std::vector<field::Field> f{{field::Kind::Burst,{},25,18}};const auto p=field::at(f,{5,0,0},{});CHECK(p.grip>0&&p.flow[0]>10&&p.flow[2]>1);}
    {std::vector<field::Field> f{{field::Kind::Light,{},50,10},{field::Kind::Heavy,{},50,300}};CHECK(field::at(f,{},{}).weight==.1);f.erase(f.begin());CHECK(field::at(f,{},{}).weight==3);}
    CHECK(forcekinds::find("launch_pad")&&forcekinds::find("launch_pad")->aimed&&!forcekinds::find("nothing"));for(auto& k:forcekinds::Kinds)CHECK(&forcekinds::of(k.id)==&k&&k.low<=k.strength&&k.strength<=k.high);
    // Slow frames give the same leap as quick ones, and nothing breaks on a frame that took no time.
    {double far[2];int i=0;for(double dt:{1./30,1./144}){leap::Leaper l;l.toss({0,0,.1},{0,20,20});far[i++]=fly(l,{},{},t,w,{},60,dt).metres;}
     CHECK(std::fabs(far[0]-far[1])<2);leap::Leaper l;(void)l.step(0,{},{},t,w);}
    {leap::Leaper l;l.toss({},{0,9,9});l.stop();CHECK(!l.flying());}
    // A cannon: he climbs in, it follows his look, fires him as far as it says, head first at first and upright on the ground again; or he climbs out.
    {std::vector<field::Field> f{{field::Kind::Cannon,{},3,250,90,45}};auto none=t;none.metres=0;leap::Leaper l;leap::In in;in.yaw=0;in.pitch=9.1;Vec3 at{1,-1,0};
     CHECK(field::at(f,{5,0,0},{}).barrel==std::nullopt&&field::at(f,at,{}).barrel&&!field::at(f,at,{}).thrown);
     auto r=l.step(1./60,at,in,none,w,field::at(f,at,{}));CHECK(r.loaded&&l.barrel()&&!l.flying()&&l.at()[2]>1.5&&std::fabs(l.yaw()-90)<1);
     for(int i=0;i<120;++i)r=l.step(1./60,l.at(),in,none,w);
     CHECK(l.barrel()&&std::fabs(l.yaw())<1&&std::fabs(l.aim()-45)<1);const auto b=l.rows();CHECK(std::fabs(b[8]-.707)<.02&&std::fabs(b[7]-.707)<.02&&b[5]<-.6);   // he lies along it, looking down
     const auto arc=l.arc(l.at(),in,none,w);CHECK(arc.size()>10&&std::fabs(arc.back()[1]-254)<12&&std::fabs(arc.back()[0])<4);
     in.jump=true;r=l.step(1./60,l.at(),in,none,w);CHECK(r.fired&&r.left&&l.flying()&&l.rows()[8]>.5&&l.rows()[8]<.8);in.jump=false;
     double lean=1;Fly s;Vec3 p=l.at();for(int i=0;i<3000&&l.flying();++i){r=l.step(1./60,p,in,none,w,field::at(f,l.at(),l.speed()));p=l.at();lean=std::min(lean,l.rows()[8]);if(l.speed()[2]<-15)CHECK(l.rows()[8]>.9);}
     CHECK(r.landed&&std::fabs(p[1]-254)<10&&std::fabs(p[0])<4&&lean<.1&&l.rows()[8]==1);
     leap::Leaper q;r=q.step(1./60,at,in,none,w,field::at(f,at,{}));CHECK(r.loaded);in.out=true;r=q.step(1./60,at,in,none,w);CHECK(r.landed&&!q.barrel()&&std::hypot(q.at()[0],q.at()[1])>field::BarrelReach);in.out=false;
     r=q.step(1./60,at,in,none,w,field::at(f,at,{}));CHECK(!r.loaded);for(int i=0;i<200;++i)r=q.step(1./60,at,in,none,w);r=q.step(1./60,at,in,none,w,field::at(f,at,{}));CHECK(r.loaded);}   // and in again a moment later
    // What his own leap weighs is his; what throws him does not make him heavier.
    {leap::Leaper a,b;a.toss({0,0,.1},{0,20,20});const auto x=fly(a,{},{},t,w);CHECK(std::fabs(x.metres-2*20*20/9.81)<2);leap::In in;in.jump=true;Vec3 at{};for(int i=0;i<60;++i)(void)b.step(1./60,at,in,t,w);in.jump=false;(void)b.step(1./60,at,in,t,w);const auto y=fly(b,at,in,t,w);CHECK(std::fabs(y.metres-80)<3);}
    // Little weight: a tap is a hop as on the moon, forward the way he walks, straight up when he stands; where he weighs what he always does it stays the game's.
    {std::vector<field::Field> f{{field::Kind::Light,{},300,17}};auto none=t;none.metres=0;for(auto& k:{none,t}){leap::Leaper l;leap::In in;in.jump=true;auto r=l.step(1./60,{},in,k,w,field::at(f,{},{}));in.jump=false;if(!r.left)r=l.step(1./60,{},in,k,w,field::at(f,{},{}));
      CHECK(r.left);const auto s=fly(l,{},in,k,w,f);CHECK(s.landed&&s.metres<.1&&s.top>4.5&&s.top<6&&s.seconds>4);}
     leap::Leaper l;leap::In in;in.jump=true;in.forward=1;(void)l.step(1./60,{},in,none,w,field::at(f,{},{}));in.jump=false;const auto s=fly(l,{},in,none,w,f);CHECK(s.metres>20&&s.at[1]>20);
     leap::Leaper m;in.jump=true;CHECK(!m.step(1./60,{},in,none,w).left);in.jump=false;CHECK(!m.step(1./60,{},in,none,w).left);}
    if(!failures)std::puts("leap tests passed");
    return failures?1:0;
}
