// A rider in the seat of the vehicle drawn here (rideseat.h).
#include "rideseat.h"
#include "../common/test_support.h"
#include <cmath>
using namespace mod::rideseat;
// A vehicle at X,Y facing YAW (radians), its nose PITCH up.
static Transform vehicle(double x,double y,double yaw,double pitch=0){
    Transform t;t.position={x,y,10};
    const double c=std::cos(yaw),s=std::sin(yaw),cp=std::cos(pitch),sp=std::sin(pitch);
    const Vec right{c,s,0},forward{-s*cp,c*cp,sp},up{s*sp,-c*sp,cp};
    for(size_t k=0;k<3;++k){t.rotation[k]=float(right[k]);t.rotation[3+k]=float(forward[k]);t.rotation[6+k]=float(up[k]);}
    return t;}
static double gap(const Vec& a,const Vec& b){return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
int main(){
    const Vec cab{0.43,0.82,1.94},driver{-0.44,0.80,1.95};
    // passenger.h: the cab seat, then the roof, two abreast in three rows (RoofFirst, RoofStep, RoofSide, RoofUp)
    const std::vector<Vec> seats{cab,{0.5,-0.9,3.09},{-0.5,-0.9,3.09},{0.5,-1.85,2.94},{-0.5,-1.85,2.94},{0.5,-2.8,2.75},{-0.5,-2.8,2.75}};
    {   // a seat goes along the vehicle's own axes, on a slope too, and back
        const auto v=vehicle(100,200,0.7,0.25);const auto p=place(v,cab);
        CHECK(gap(local(v,p.position),cab)<1e-5);CHECK(p.rotation==v.rotation);
        CHECK(std::abs(p.position[2]-(10+0.82*std::sin(0.25)+1.94*std::cos(0.25)))<1e-5);   // up the slope: higher than flat
        CHECK(gap(driverSeat(v,place(v,driver).position),driver)<1e-5);}
    {   // ahead along the velocity, never more than LeadMaxMs
        const auto v=vehicle(0,1,0);CHECK(std::abs(ahead(v,{0,0.01,0},20).position[1]-1.2)<1e-9);
        CHECK(std::abs(ahead(v,{0,0.01,0},500).position[1]-(1+0.01*LeadMaxMs))<1e-9);
        Track t;CHECK(!t.velocity());t.push(0,vehicle(0,0,0));CHECK(!t.velocity());}
    {   // a truck at 11 m/s whose physics steps 1/60 s while frames come at 40 a second: 0, 1 or 2 steps between two frames.
        // Led by its velocity over the path, the place it is put at is within about half a step of where the next frame finds it;
        // led by its last step alone it is off by a whole step (18 cm) or more, often.
        Track t;double worst=0;const double step=11.0/60;
        auto at=[&](double ms){return vehicle(0,step*std::floor(ms*60/1000),0);};
        for(int f=0;f<80;++f){const double ms=f*25.0;t.push(ms,at(ms));
            if(f<8)continue;const auto v=t.velocity();CHECK(bool(v));if(!v)break;
            const double off=std::abs(ahead(t.newest(),*v,25).position[1]-at(ms+25).position[1]);worst=std::max(worst,off);}
        CHECK(worst<step*0.6);}
    {   // a passenger's place, 400 ms old, on a truck at 15 m/s drawn at 60 frames a second: the seat he is on, nearly exactly
        Track t;CHECK(t.empty());CHECK(!t.seatOf(seats,{0,0,0}));
        for(int i=0;i<=120;++i)t.push(i*1000.0/60,vehicle(0,15*i/60.0,0));
        for(size_t s=0;s<seats.size();++s){const auto m=t.seatOf(seats,place(vehicle(0,15*1.6,0),seats[s]).position);
            CHECK(m&&m->seat==s&&m->metres<0.01);}
        CHECK(gap(t.newest().position,vehicle(0,30,0).position)<1e-9);
        // nobody near any place: no seat; a place on the truck's side, off every seat: none either
        CHECK(!t.seatOf(seats,{40,40,10}));CHECK(!t.seatOf(seats,place(vehicle(0,15,0),{2.6,0,1}).position));}
    {   // drawn at 20 frames a second at 30 m/s (1.5 m a frame): a place between two frames is still found nearly exactly
        Track t;for(int i=0;i<=20;++i)t.push(i*50.0,vehicle(0,1.5*i,0));
        const auto m=t.seatOf(seats,place(vehicle(0,1.5*7+0.75,0),cab).position);CHECK(m&&m->seat==0&&m->metres<0.2);}
    {   // a frame no newer than the last is left out; the path keeps KeepMs: a place only the older path explains is no seat
        Track t;t.push(1000,vehicle(0,0,0));t.push(900,vehicle(50,0,0));CHECK(t.newest().position[0]==0);
        for(int i=1;i<=200;++i)t.push(1000+i*20.0,vehicle(0,0.2*i,0));
        CHECK(!t.seatOf(seats,place(vehicle(0,0,0),cab).position));CHECK(t.seatOf(seats,place(vehicle(0,40,0),cab).position));}
    {   // height first: a place 0.8 m under a roof place, 0.8 m from it, is not that roof place (a cab rider seen a moment late on a
        // curve); with no seat at his height, nothing
        Track t;t.push(0,vehicle(0,0,0));t.push(16,vehicle(0,0.2,0));
        const Vec roof{-0.5,-2.8,2.74};auto p=place(vehicle(0,0,0),roof).position;p[2]-=0.8;
        CHECK(!t.seatOf({cab,roof},p));
        const auto m=t.seatOf({cab,roof},place(vehicle(0,0.2,0),cab).position);CHECK(m&&m->seat==0);}
    {   // seating: the nearest until one is near enough to keep; then kept for the ride whatever comes, while its vehicle is drawn
        Seating s;CHECK(!s.pick({},true));
        auto a=s.pick({{7,3,0.6},{7,0,0.7}},true);CHECK(a&&a->seat==3&&!s.locked());
        a=s.pick({{7,0,0.5}},true);CHECK(a&&a->seat==0&&!s.locked());   // 0.5 against nothing for seat 3 this time
        a=s.pick({},true);CHECK(a&&a->seat==0);                         // nothing matched: the held one
        a=s.pick({{7,0,0.1}},true);CHECK(a&&a->seat==0&&s.locked());
        a=s.pick({{7,3,0.05}},true);CHECK(a&&a->seat==0);               // locked: a roof place passing by does not take him
        a=s.pick({{7,3,0.05}},false);CHECK(a&&a->seat==3);              // his vehicle is gone: matched afresh
        Seating u;a=u.pick({{7,3,0.6}},true);a=u.pick({{7,0,0.35},{7,3,0.6}},true);CHECK(a&&a->seat==3);   // the held one by KeepBonus less
        CHECK(!u.pick({},false));CHECK(!u.held());}
    {   // a jump (a teleport, a vehicle put elsewhere) starts the path again: no velocity across it, no seat along it
        Track t;t.push(0,vehicle(0,0,0));t.push(16,vehicle(0,0.2,0));t.push(32,vehicle(0,20,0));
        CHECK(!t.velocity());CHECK(!t.seatOf({cab},place(vehicle(0,10,0),cab).position));
        t.push(48,vehicle(0,20.2,0));const auto v=t.velocity();CHECK(v&&std::abs((*v)[1]-0.2/16)<1e-9);
        Track g;g.push(0,vehicle(0,0,0));g.push(3000,vehicle(0,0.1,0));CHECK(!g.velocity());}
    {   // each seat on its own: the truck's path brings the cab and a roof place near him, both are told
        Track t;for(int i=0;i<=60;++i)t.push(i*1000.0/60,vehicle(0,11*i/60.0,0));
        const auto p=place(vehicle(0,5,0),cab).position;const auto m=t.matches(seats,p);
        CHECK(m.size()==seats.size()&&m[0]&&*m[0]<0.01);for(size_t s=1;s<m.size();++s)CHECK(!m[s]);}   // the roof is not at his height
    {   // the meter: median, 90th and most of what it was given, then empty
        Meter m;CHECK(m.take().frames==0);
        for(int i=1;i<=10;++i)m.add(i/100.0);m.add(std::nan(""));CHECK(m.size()==10);
        const auto r=m.take();CHECK(r.frames==10&&std::abs(r.most-0.10)<1e-12&&std::abs(r.p90-0.09)<1e-12&&r.median>=0.05&&r.median<=0.06);
        CHECK(m.size()==0);}
    {   // a fleet display vehicle is read from where the mod put it, not from its entity (which lags it); a vehicle never put is read from its entity
        std::optional<Transform> none;CHECK(!placedUsable(none));
        CHECK(!placedUsable(Transform{}));
        CHECK(placedUsable(vehicle(0,10,0)));
    }
    if(!failures)std::puts("rideseat ok");
    return failures?1:0;
}
