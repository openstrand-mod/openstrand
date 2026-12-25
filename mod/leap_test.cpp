// Sam's leaps (leap.h) and the places that pull at him (field.h).
#include "leap.h"
#include "shove.h"
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod;using leap::Vec3;
static leap::World flat(double wall=1e9){leap::World w;w.ground=[](double,double,double)->std::optional<double>{return 0.;};
    w.hit=[wall](const Vec3& a,const Vec3& b)->std::optional<Vec3>{if(a[1]<wall&&b[1]>=wall&&std::min(a[2],b[2])<30){const double u=(wall-a[1])/(b[1]-a[1]);return Vec3{a[0]+(b[0]-a[0])*u,wall,a[2]+(b[2]-a[2])*u};}
        if(a[2]>0&&b[2]<=0){const double u=a[2]/(a[2]-b[2]);return Vec3{a[0]+(b[0]-a[0])*u,a[1]+(b[1]-a[1])*u,0};}return std::nullopt;};return w;}
static double len2(const Vec3& v){return std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);}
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
    // The strand. A wall ahead: it pulls him there, off the ground, quicker and quicker, and lets go right before it with a hop; the key still held takes hold of nothing new.
    {auto s=t;s.strand=120;const auto wall=flat(60);for(double fps:{30.,60.,144.}){leap::Leaper l;leap::In in;in.pitch=8;in.strand=true;const double dt=1/fps;const auto a=leap::Leaper::aim({},in,s,wall);CHECK(a&&std::fabs((*a)[1]-60)<.01&&(*a)[2]>8);
      auto r=l.step(dt,{},in,s,wall);CHECK(r.left&&r.caught&&l.strand()&&l.flying()&&!l.swings());double quick=0,secs=dt;Vec3 p=l.at();while(l.strand()&&secs<9){r=l.step(dt,p,in,s,wall);p=l.at();quick=std::max(quick,l.speed()[1]);secs+=dt;}
      CHECK(r.loose&&secs>1.5&&secs<3.5&&quick>28&&quick<36&&p[1]>56&&p[1]<60);CHECK(l.speed()[2]>5);r=l.step(dt,p,in,s,wall);CHECK(!l.strand()&&!r.caught);}
     // Let go halfway: he flies on with the speed he has. And again in the air, to the same wall.
     leap::Leaper l;leap::In in;in.pitch=8;in.strand=true;Vec3 p{};for(int i=0;i<60;++i){(void)l.step(1./60,p,in,s,wall);p=l.at();}CHECK(l.strand()&&p[1]>12&&p[1]<30&&l.rows()[7]>.2);const double v=l.speed()[1];in.strand=false;auto r=l.step(1./60,p,in,s,wall);CHECK(r.loose&&!l.strand()&&l.flying()&&std::fabs(l.speed()[1]-v)<1);
     in.strand=true;r=l.step(1./60,p,in,s,wall);CHECK(r.caught&&!r.left&&l.strand());in.strand=false;r=l.step(1./60,p,in,s,wall);const auto f=fly(l,l.at(),in,s,wall);CHECK(f.landed&&l.rows()[8]==1);
     // Nothing there, too near, out of reach, or he has none: nothing happens.
     leap::Leaper m;in.strand=true;in.pitch=80;CHECK(!leap::Leaper::aim({},in,s,wall)&&!m.step(1./60,{},in,s,wall).caught&&!m.flying());in.pitch=0;CHECK(!leap::Leaper::aim({0,57,0},in,s,wall));in.pitch=8;s.strand=40;CHECK(!leap::Leaper::aim({},in,s,wall)&&!leap::Leaper::aim({},in,t,wall));
     // From the middle of the picture: the camera is four metres behind him, and what is between the two is not meant.
     s.strand=120;in.pitch=4;in.eye=Vec3{1.2,-4,2.4};const auto a=leap::Leaper::aim({},in,s,wall);CHECK(a&&std::fabs((*a)[0]-1.2)<.01&&std::fabs((*a)[1]-60)<.01);}
    // Over his head: he swings, no further away than it is long, back and forth without end and without the ground; forward takes him up along it, back lets him down.
    {auto s=t;s.strand=60;const Vec3 hook{0,12,40};auto w2=flat();const auto plain=w2.hit;w2.hit=[=](const Vec3& a,const Vec3& b)->std::optional<Vec3>{Vec3 d{b[0]-a[0],b[1]-a[1],b[2]-a[2]};const double l2=d[0]*d[0]+d[1]*d[1]+d[2]*d[2],u=l2>0?std::clamp(((hook[0]-a[0])*d[0]+(hook[1]-a[1])*d[1]+(hook[2]-a[2])*d[2])/l2,0.,1.):0;const Vec3 q{a[0]+d[0]*u,a[1]+d[1]*u,a[2]+d[2]*u};
        if(std::hypot(q[0]-hook[0],q[1]-hook[1],q[2]-hook[2])<1)return q;return plain(a,b);};
     leap::Leaper l;l.toss({0,0,16},{0,4,0});leap::In in;in.pitch=62;in.strand=true;Vec3 p=l.at();auto r=l.step(1./60,p,in,s,w2);CHECK(r.caught&&l.swings());double far=0,late=0,low=99,quick=0;int turns=0;double was=1;
     for(int i=0;i<60*20;++i){r=l.step(1./60,p,in,s,w2);p=l.at();const double y=p[1]-hook[1];if(y*was<0){++turns;was=y;}far=std::max(far,std::hypot(p[0]-l.anchor()[0],p[1]-l.anchor()[1],p[2]+leap::Body-l.anchor()[2])-l.rope());if(i>60*14)late=std::max(late,std::fabs(y));low=std::min(low,p[2]);quick=std::max(quick,std::hypot(l.speed()[1],l.speed()[2]));}
     CHECK(l.strand()&&far<.02&&turns>=3&&late>5&&low>8&&quick>6&&quick<22);const double rope=l.rope();
     // Forward while he swings is for the way, and the strand stays as long as it is. Pressed while he hangs still it takes him up.
     in.forward=1;in.yaw=0;double push=0;for(int i=0;i<60*12;++i){(void)l.step(1./60,p,in,s,w2);p=l.at();push=std::max(push,std::hypot(l.speed()[1],l.speed()[2]));}CHECK(l.strand()&&push>6&&push<leap::SwingMost&&std::fabs(l.rope()-rope)<.01);
     leap::Leaper k;k.toss({0,12,20},{});leap::In still;still.pitch=88;still.strand=true;Vec3 q=k.at();(void)k.step(1./60,q,still,s,w2);for(int i=0;i<60;++i){(void)k.step(1./60,q,still,s,w2);q=k.at();}const double had=k.rope();still.forward=1;still.yaw=90;for(int i=0;i<60;++i){(void)k.step(1./60,q,still,s,w2);q=k.at();}CHECK(k.strand()&&k.rope()<had-5);
     in.forward=-1;for(int i=0;i<60*6;++i){(void)l.step(1./60,p,in,s,w2);p=l.at();}CHECK(l.strand()&&std::hypot(p[0]-l.anchor()[0],p[1]-l.anchor()[1],p[2]+leap::Body-l.anchor()[2])<=l.rope()+.02);
     // Hanging still he is let down, as far as his strand reaches.
     leap::Leaper h;h.toss({0,12,20},{});leap::In down;down.pitch=88;down.strand=true;p=h.at();(void)h.step(1./60,p,down,s,w2);CHECK(h.swings());down.forward=-1;down.yaw=90;for(int i=0;i<60*4;++i){(void)h.step(1./60,p,down,s,w2);p=h.at();}CHECK(h.strand()&&p[2]<1&&p[2]>=0);}
    // He looks where he goes, and what hangs over his way is found all the same; not the face of a wall, and not what is behind him. What he looks at comes first, but for the ground.
    {auto s=t;s.strand=60;const auto slab=[](Vec3 lo,Vec3 hi,double wall){auto w=flat(wall);const auto plain=w.hit;w.hit=[=](const Vec3& a,const Vec3& b)->std::optional<Vec3>{double in=0,out=1;for(size_t k=0;k<3;++k){const double d=b[k]-a[k];if(std::fabs(d)<1e-9){if(a[k]<lo[k]||a[k]>hi[k])return plain(a,b);continue;}double u=(lo[k]-a[k])/d,v=(hi[k]-a[k])/d;if(u>v)std::swap(u,v);in=std::max(in,u);out=std::min(out,v);}
            if(in>out)return plain(a,b);const Vec3 q{a[0]+(b[0]-a[0])*in,a[1]+(b[1]-a[1])*in,a[2]+(b[2]-a[2])*in};const auto o=plain(a,b);const auto far=[&](const Vec3& x){return std::hypot(x[0]-a[0],x[1]-a[1],x[2]-a[2]);};return o&&far(*o)<far(q)?o:std::optional<Vec3>(q);};return w;};
     const auto road=slab({-10,16,40},{10,40,41},1e6);leap::In in;for(double pitch:{0.,-8.,-30.}){in.pitch=pitch;const auto a=leap::Leaper::aim({0,0,8},in,s,road);CHECK(a&&(*a)[2]>39.9&&(*a)[1]>15.9);}
     in.pitch=0;in.yaw=180;CHECK(!leap::Leaper::aim({0,0,8},in,s,road));in.yaw=0;in.pitch=-60;CHECK(leap::Leaper::aim({0,0,8},in,s,slab({-10,300,40},{10,340,41},1e6)));const auto low=leap::Leaper::aim({0,0,8},in,s,slab({-10,300,40},{10,340,41},1e6));CHECK(low&&(*low)[2]<.1);
     for(double foot:{0.,20.}){const auto a=leap::Leaper::aim({0,0,8},in,s,slab({-10,40,foot},{10,42,900},1e6));CHECK(a&&(foot>0?(*a)[2]>35:(*a)[2]<.1));}   // a tower to the ground, one he can swing under
     // A strand that would be longer than what he hangs from is high gets shorter by itself: he swings through over the ground; pulled back he is let down to it.
     for(double fps:{30.,60.,144.}){leap::Leaper l;l.toss({0,0,8},{0,10,0});in.pitch=0;in.strand=true;in.forward=1;Vec3 p=l.at();auto r=l.step(1/fps,p,in,s,road);CHECK(r.caught&&l.swings());in.forward=0;double least=99,most=0;for(int i=0;i<int(fps*6);++i){(void)l.step(1/fps,p,in,s,road);p=l.at();least=std::min(least,p[2]);most=std::max(most,p[1]);}CHECK(l.strand()&&least>1.2&&most>24);}}
    // A wall between him and what it holds on to: it does not drag him against it for ever.
    {auto s=t;s.strand=120;leap::World w3=flat();bool first=true;w3.hit=[&first](const Vec3& a,const Vec3& b)->std::optional<Vec3>{if(first)return Vec3{0,80,1};if(a[1]<30&&b[1]>=30)return Vec3{0,30,1};return std::nullopt;};leap::Leaper l;leap::In in;in.strand=true;auto r=l.step(1./60,{},in,s,w3);first=false;CHECK(r.caught);double secs=0;Vec3 p=l.at();while(l.strand()&&secs<9){r=l.step(1./60,p,in,s,w3);p=l.at();secs+=1./60;}CHECK(r.loose&&secs<4&&p[1]<30.2);}
    // Shoving (shove.h): whoever stands close before him, to each side of where he looks; they fly away from him as far as it says, and over a degree each way another game knows where his strand holds.
    {const std::vector<std::pair<uint64_t,Vec3>> all{{1,{0,2,0}},{2,{2,1.5,0}},{3,{0,-2,0}},{4,{0,3.6,0}},{5,{0,2,3}},{6,{.1,-.1,0}}};CHECK(shove::before({},0,all)==(std::vector<uint64_t>{1,2,6})&&shove::before({},180,all)==(std::vector<uint64_t>{3,6}));
     const auto v=shove::thrown({0,2,0},{0,0,0},12);leap::Leaper l;l.toss({0,2,0},v);auto none=t;none.metres=0;const auto f=fly(l,{0,2,0},{},none,w);CHECK(f.landed&&std::fabs(f.metres-12)<1&&std::fabs(f.at[0])<.1&&f.top>1.5&&f.top<4);
     CHECK(shove::near({0,8,0},{})&&!shove::near({0,9,0},{})&&!shove::near({0,1,8},{})&&len2(shove::thrown({},{},12))>10);
     for(const Vec3& to:{Vec3{0,80,30},Vec3{-40,-60,5},Vec3{10,0,90},Vec3{70,1,-20}}){const auto s=shove::strandWay(shove::strandWord({0,0,1},to));const auto h=field::heading(s.first,s.second);const double d=std::sqrt(to[0]*to[0]+to[1]*to[1]+(to[2]-1)*(to[2]-1));CHECK((h[0]*to[0]+h[1]*to[1]+h[2]*(to[2]-1))/d>.9998);}CHECK(shove::strandWord({},{0,0,-9})!=shove::NoStrand&&shove::strandWord({},{-1e-9,1,0})/181<360);}
    if(!failures)std::puts("leap tests passed");
    return failures?1:0;
}
