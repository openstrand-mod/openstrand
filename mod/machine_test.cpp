// Jets, wings and the cushion of air (machine.h), flown in a small world: a body that falls and turns as its velocities say, over flat ground or a slope.
#include "machine.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include "../common/test_support.h"
using namespace mod;using machine::Vec3;
struct World {
    machine::Body b;machine::Machine m;machine::Tune t;std::vector<field::Field> f;machine::Out last;double seconds=0,slope=0;   // slope: rise per metre along +y
    double floorAt(const Vec3& p) const {return p[1]*slope;}
    void turn(double dt){auto& r=b.rows;const double a=machine::length(b.w)*dt;if(a<1e-12)return;const Vec3 k{b.w[0]*dt/a,b.w[1]*dt/a,b.w[2]*dt/a};
        for(int i=0;i<3;++i){const Vec3 v=machine::row(r,i),c=machine::cross(k,v);const double d=machine::dot(k,v);for(size_t j=0;j<3;++j)r[size_t(i*3)+j]=v[j]*std::cos(a)+c[j]*std::sin(a)+k[j]*d*(1-std::cos(a));}}
    void run(double secs,const std::function<machine::Hands(double)>& h,double dt=1./60){
        for(double s=0;s<secs;s+=dt){
            machine::Under g;const double n=std::sqrt(1+slope*slope);g.found=b.at[2]-floorAt(b.at)<80;g.gap=(b.at[2]-floorAt(b.at))/n;g.normal={0,-slope/n,1/n};
            last=m.step(dt,b,h(seconds),t,g,field::at(f,b.at,b.v));if(last.set){b.v=last.v;b.w=last.w;}
            b.v[2]-=field::G*dt;for(size_t i=0;i<3;++i)b.at[i]+=b.v[i]*dt;turn(dt);
            const double z=floorAt(b.at);if(b.at[2]<z){b.at[2]=z;const double into=machine::dot(b.v,g.normal);if(into<0)for(size_t i=0;i<3;++i)b.v[i]-=g.normal[i]*into;for(auto& w:b.w)w*=.9;}
            seconds+=dt;}}
};
static machine::Hands none(double){return {};}
int main(){
    // Jets: faster and faster, for as long as he holds them, along the ground and straight on.
    {World w;w.t.parts=machine::Jets;auto on=[](double){machine::Hands h;h.boost=true;return h;};w.run(4,on);const double four=w.last.speed;w.run(6,on);const double ten=w.last.speed;CHECK(four>90&&ten>four+130&&std::fabs(w.b.at[0])<1&&w.b.at[2]<.5&&w.last.flame==1);w.run(30,on);CHECK(w.last.speed>420&&w.last.speed<=machine::SpeedMax+1);
     const double was=w.last.speed;w.run(2,none);CHECK(w.last.flame==0&&w.last.speed<=was+.1);}
    // Without parts nothing is touched.
    {World w;w.b.v={0,60,0};w.run(1,[](double){machine::Hands h;h.boost=true;h.throttle=1;return h;});CHECK(!w.last.set);}
    // Wings: it rolls, lifts off when he pulls, climbs, and flies level by itself when he lets go.
    {World w;w.t.parts=machine::Wings|machine::Jets;w.m.fold(true);w.b.v={0,12,0};
     auto fly=[](double s){machine::Hands h;h.throttle=1;h.boost=s<4;if(s>3&&s<5.5)h.pitch=.7;return h;};w.run(3,fly);CHECK(w.b.at[2]<2.5&&w.last.wings==1);w.run(5,fly);const double high=w.b.at[2];CHECK(high>40&&w.last.air&&w.last.carried>.9);
     w.run(25,fly);const auto nose=machine::row(w.b.rows,1),up=machine::row(w.b.rows,2);CHECK(std::fabs(nose[2])<.08&&up[2]>.99&&std::fabs(w.b.v[2])<4&&w.last.speed>40&&w.last.speed<95);
     // Banked to the right it turns to the right, and comes level again.
     const double before=std::atan2(w.b.v[0],w.b.v[1]);const double from=w.seconds;auto bank=[from](double s){machine::Hands h;h.throttle=1;if(s-from<.6)h.roll=1;h.level=s-from>3;return h;};w.run(3,bank);const double after=std::atan2(w.b.v[0],w.b.v[1]);CHECK(after>before+.4);w.run(4,bank);CHECK(machine::row(w.b.rows,2)[2]>.97);}
    // Pulled right over he does not hang there: it finds the horizon again, the right way up.
    {World w;w.t.parts=machine::Wings;w.m.fold(true);w.b.at={0,0,600};w.b.v={0,60,0};auto loop=[](double s){machine::Hands h;h.throttle=1;if(s<2.2)h.pitch=1;return h;};w.run(2.2,loop);CHECK(machine::row(w.b.rows,2)[2]<0);w.run(14,loop);CHECK(machine::row(w.b.rows,2)[2]>.97&&std::fabs(machine::row(w.b.rows,1)[2])<.15);}
    // Too slow the nose drops, it picks up speed and flies again instead of falling flat.
    {World w;w.t.parts=machine::Wings;w.m.fold(true);w.b.at={0,0,900};w.b.v={0,3,0};w.run(12,none);CHECK(w.b.at[2]>500&&w.last.speed>w.t.lift&&w.last.carried>.8);}
    // Wings folded in: it is a truck again.
    {World w;w.t.parts=machine::Wings;w.m.fold(true);w.run(2,none);CHECK(w.m.wings()==1);w.m.fold(false);w.run(2,none);CHECK(w.m.wings()==0&&!w.last.set);}
    // The cushion: at its height, still, and up a slope no truck climbs; it does not slide back down.
    {World w;w.t.parts=machine::Hover;w.b.at={0,0,.3};w.run(4,none);CHECK(std::fabs(w.b.at[2]-w.t.height)<.35&&std::fabs(w.b.v[2])<.1);auto go=[](double){machine::Hands h;h.throttle=1;return h;};w.run(4,go);CHECK(w.last.speed>25&&w.last.speed<52);
     World s;s.slope=1;s.t.parts=machine::Hover;s.b.at={0,0,1.5};s.run(5,go);CHECK(s.b.at[1]>25&&machine::row(s.b.rows,2)[1]<-.5);
     World r;r.t.parts=machine::Hover;r.b.at={0,0,1.5};r.b.v={0,15,0};r.run(1,[](double){machine::Hands h;h.steer=1;return h;});CHECK(machine::row(r.b.rows,1)[0]>.8);}
    // Places pull at a machine too: a pad throws it, little weight makes it fall slowly.
    {World w;w.f={{field::Kind::Pad,{0,0,0},4,120,0,45}};w.run(.02,none);CHECK(w.b.v[2]>20&&w.b.v[1]>20);}
    {World a,b;a.b.at=b.b.at={0,0,50};b.f={{field::Kind::Light,{},400,17}};a.run(2,none);b.run(2,none);CHECK(b.b.at[2]>a.b.at[2]+10);}
    // The same at any frame rate, nearly.
    {double far[2];int i=0;for(double dt:{1./30,1./120}){World w;w.t.parts=machine::Jets;w.run(5,[](double){machine::Hands h;h.boost=true;return h;},dt);far[i++]=w.last.speed;}CHECK(std::fabs(far[0]-far[1])<4);}
    // Somebody else's: wings and flames from how it moves. It drives off with its engine: neither; its jets push: both; it coasts, slows down and stands: they go.
    {machine::Seen e;machine::Tune t;t.parts=machine::Jets|machine::Wings;double y=0,v=0;auto go=[&](double seconds,double push,double most){for(double s=0;s<seconds;s+=.05){v=std::clamp(v+push*.05,0.,most);y+=v*.05;e.step(.05,{0,y,0},{0,1,0},t);}};
     go(4,3,12);CHECK(e.wings()==0&&e.flame()==0&&e.speed()>10);go(2.5,20,1e9);CHECK(e.flame()==1&&e.wings()==1);go(4,0,1e9);CHECK(e.flame()==0&&e.wings()==1);go(4,25,1e9);go(2,0,1e9);CHECK(e.speed()>t.cruise+8&&e.flame()==1);   // that fast only jets go
     go(12,-15,1e9);CHECK(e.flame()==0&&e.wings()==0);go(2,30,1e9);y+=5000;e.step(.05,{0,y,0},{0,1,0},t);CHECK(e.speed()==0);
     machine::Seen plain;machine::Tune none;double z=0;for(int i=0;i<100;++i){z+=5;plain.step(.05,{0,z,0},{0,1,0},none);}CHECK(plain.wings()==0&&plain.flame()==0);}
    if(!failures)std::puts("machine tests passed");
    return failures?1:0;
}
