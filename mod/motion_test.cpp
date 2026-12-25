// Scenery that moves (motion.h): where a piece is so long after the run began, and who stands on it with it. Each MUTANT_MOTION_* build must fail.
#include "motion.h"
#include "decks.h"
#include "scenery.h"
#include "../common/test_support.h"
#include <cmath>
using namespace mod;using namespace mod::motion;
static bool near(double a,double b,double e=1e-4){return std::fabs(a-b)<e;}
static bool at(const puppet::Transform& t,const Vec3& p,double e=1e-3){return near(t.position[0],p[0],e)&&near(t.position[1],p[1],e)&&near(t.position[2],p[2],e);}
static double yawOf(const puppet::Transform& t){return std::atan2(double(t.rotation[3]),double(t.rotation[4]))*57.29577951308232;}
int main(){
    // A piece ten metres across, four along and two high; its file's own origin is a corner of its foot.
    auto piece=[](const Vec3& foot,double yaw){Piece p;p.foot=foot;p.yaw=yaw;p.size={10,4,2};p.at=scenery::placed(foot,float(yaw),0,{5,2,0});return p;};
    {   // there and back, with a rest at both ends, for ever
        Motion m;m.how=How::Slide;m.ahead=80;m.seconds=4;m.wait=2;m.after=3;
        CHECK(along(m,0)==0&&along(m,3)==0&&near(along(m,5),.5)&&along(m,7)==1&&along(m,8.9)==1&&near(along(m,11),.5)&&near(along(m,13),0)&&along(m,14.9)==0&&near(along(m,17),.5)&&near(along(m,5+12*500),.5,1e-6));
        CHECK(along(m,3.2)<.01&&along(m,6.8)>.99);                                                        // it sets off and stops gently
        auto p=piece({100,200,50},90);CHECK(at(place(m,p,0),{p.at.position[0],p.at.position[1],50}));      // it faces east: on is east
        const auto t=place(m,p,1);CHECK(at(t,{p.at.position[0]+8,p.at.position[1],50})&&t.rotation==p.at.rotation);
        m.ahead=0;m.side=30;m.up=-20;CHECK(at(place(m,p,1),{p.at.position[0],p.at.position[1]-3,48}));     // to its right is south
        Motion still;CHECK(place(still,p,1).position==p.at.position);}
    {   // round and round about its own middle, the way a yaw counts; about a place beside it; the other way
        Motion m;m.how=How::Round;m.turn=360;m.seconds=10;const auto p=piece({0,0,10},30);
        CHECK(along(m,5)==.5&&along(m,25)==2.5);
        const auto q=place(m,p,.25);CHECK(near(yawOf(q),120,1e-2));const auto mid=scenery::placed({0,0,10},120,0,{5,2,0});CHECK(at(q,mid.position));
        CHECK(near(yawOf(place(m,p,1)),30,1e-2)&&at(place(m,p,1),p.at.position));
        m.turn=-360;CHECK(near(yawOf(place(m,p,.25)),-60,1e-2));m.turn=360;
        m.ahead=100;const auto c=place(m,piece({0,0,10},0),.5);CHECK(at(c,{5,22,10}));                     // the middle of its circle is ten metres north: on the other side of it, turned about
        }
    {   // a door: a quarter round its left edge; a drawbridge: up about the edge at its back
        Motion m;m.how=How::Slide;m.turn=90;m.hinge=Hinge::Left;const auto p=piece({0,0,0},0);const auto t=place(m,p,1);
        CHECK(near(yawOf(t),90,1e-2)&&at(t,{-7,0,0}));                                                     // its corner was at -5,-2, its hinge is at -5,0
        m.axis=Axis::Side;m.hinge=Hinge::Back;const auto up=place(m,p,1);
        CHECK(at(up,{-5,-2,0})&&near(up.rotation[5],1)&&near(up.rotation[7],-1));                          // its front points up, its top to the back
        m.axis=Axis::Ahead;m.hinge=Hinge::Middle;const auto roll=place(m,p,1);CHECK(near(roll.position[2],6)&&near(roll.rotation[2],-1));}   // like the arms of a mill, seen from behind: its right goes down
    {   // only when it is told: it goes there and stays, and comes back when it is told again; whoever tells it while it is on its way changes nothing
        Motion m;m.how=How::Slide;m.up=50;m.seconds=4;m.told=true;Told d;CHECK(along(m,100,d)==0&&along(m,0,d)==0);
        d=tell(m,100,d);CHECK(along(m,100,d)==0&&near(along(m,102,d),.5)&&along(m,104,d)==1&&along(m,900,d)==1);
        const auto again=tell(m,101.5,d);CHECK(again.there&&near(along(m,102,again),.5));
        auto b=tell(m,200,d);CHECK(!b.there&&near(along(m,200,b),1)&&near(along(m,202,b),.5)&&near(along(m,204,b),0)&&along(m,900,b)==0);
        CHECK(!tell(m,202,b).there&&near(along(m,203,tell(m,202,b)),along(m,203,b)));d=tell(m,205,b);CHECK(d.there&&near(along(m,207,d),.5));
        m.after=2;d=tell(m,300,Told{});CHECK(along(m,302,d)==0&&near(along(m,304,d),.5)&&along(m,306,d)==1);}
    {   // with a rest it comes back by itself; told while it rests, it rests as long again; told on its way back, it turns round where it is
        Motion m;m.how=How::Slide;m.up=50;m.seconds=4;m.wait=10;m.told=true;auto d=tell(m,100,Told{});
        CHECK(along(m,104,d)==1&&along(m,113.9,d)==1&&near(along(m,116,d),.5)&&near(along(m,118,d),0)&&near(along(m,500,d),0));
        auto e=tell(m,110,d);CHECK(along(m,119.9,e)==1&&near(along(m,122,e),.5));
        e=tell(m,115,d);const double here=along(m,115,d);CHECK(here>.5&&near(along(m,115,e),here)&&along(m,116,e)>here&&along(m,118,e)==1&&along(m,125.9,e)==1&&near(along(m,140,e),0));
        e=tell(m,300,d);CHECK(near(along(m,302,e),.5));}
    {   // round and round: until it is told again, or for so long
        Motion m;m.how=How::Round;m.turn=90;m.seconds=4;m.told=true;auto d=tell(m,10,Told{});CHECK(near(along(m,14,d),1)&&near(along(m,30,d),5));
        d=tell(m,14,d);CHECK(near(along(m,99,d),1));d=tell(m,100,d);CHECK(near(along(m,102,d),1.5));
        {const auto e=tell(m,100.6,d);CHECK(e.there&&near(along(m,104,e),2)&&!tell(m,101.2,d).there);}                          // two who tell it in the same moment tell it once
        m.wait=6;d=tell(m,10,Told{});CHECK(near(along(m,14,d),1)&&near(along(m,16,d),1.5)&&near(along(m,99,d),1.5));d=tell(m,14,d);CHECK(near(along(m,20,d),2.5)&&near(along(m,99,d),2.5));}
    {   // what a job says of a piece, and the motion that makes
        namespace mk=movekinds;auto m=mk::fresh("slide",9.8);CHECK(m.on==100&&m.wait==2&&mk::motionOf(m).ahead==100&&mk::motionOf(m).how==How::Slide&&!mk::round(m));
        m=mk::fresh("door",9.8);CHECK(m.on==0&&m.turn==90&&mk::motionOf(m).hinge==Hinge::Left);m.far=true;CHECK(mk::motionOf(m).hinge==Hinge::Right&&mk::motionOf(m).axis==Axis::Up);
        m=mk::fresh("bridge",3);CHECK(mk::motionOf(m).hinge==Hinge::Back&&mk::motionOf(m).axis==Axis::Side);
        m=mk::fresh("round",3);m.on=50;CHECK(mk::round(m)&&mk::motionOf(m).turn==360&&mk::motionOf(m).ahead==50&&mk::motionOf(m).seconds==10);
        m=mk::fresh("mill",3);m.on=50;CHECK(mk::motionOf(m).ahead==0&&mk::motionOf(m).axis==Axis::Ahead);CHECK(!mk::fresh("spiral",3).any()&&mk::motionOf(mk::Moves{}).how==How::Still&&mk::fastest(mk::Moves{},9)==0);
        m=mk::fresh("slide",3);m.on=30;m.side=-20;m.seconds=4;CHECK(near(mk::fastest(m,9),3.14159/2/4*std::sqrt(13.),1e-3));m=mk::fresh("round",3);m.on=100;CHECK(near(mk::fastest(m,5),6.28318/10*15,1e-2));}
    {   // who stands on it goes with it: along, round, and he stays upright
        puppet::Transform a;a.position={10,20,5};a.rotation={1,0,0,0,1,0,0,0,1};auto b=a;b.position={12,20,6};puppet::Transform who;who.position={11,23,7};who.rotation={1,0,0,0,1,0,0,0,1};
        const auto w=carried(a,b,who);CHECK(at(w,{13,23,8})&&w.rotation==who.rotation);
        b=scenery::placed({10,20,5},90);const auto r=carried(a,b,who);CHECK(at(r,{13,19,7})&&near(yawOf(r),90,1e-2));
        b=scenery::placed({10,20,5},0,30);const auto lean=carried(a,b,who);CHECK(near(lean.rotation[8],1)&&near(lean.rotation[6],0)&&near(yawOf(lean),0,1e-2));}
    {   // it comes at him: pushed as far as it reaches into him, thrown by one that is quick, let alone by one that goes away, lifts or stands
        // A wall across his way whose front stands at x; a ray meets it from its front side only.
        const auto wall=[](double x,double low,double high){return [=](const Vec3& a,const Vec3& z)->std::optional<double>{
            if(a[0]<=x||z[0]>=x||a[2]<low||a[2]>high)return std::nullopt;
            return (a[0]-x)/(a[0]-z[0])*std::sqrt(std::pow(a[0]-z[0],2)+std::pow(a[1]-z[1],2)+std::pow(a[2]-z[2],2));};};
        puppet::Transform a;a.rotation={1,0,0,0,1,0,0,0,1};auto b=a;b.position={.05,0,0};const double dt=1/30.;
        const Vec3 he{10,0,0};
        auto h=bump(a,b,he,dt,wall(9.8,0,2));CHECK(h&&!h->thrown&&near(h->by[0],.18)&&near(h->by[1],0)&&h->by[2]==0);      // its front is 20 cm from his middle and belongs 38 away
        CHECK(!bump(a,b,he,dt,wall(9.6,0,2))&&!bump(a,b,he,dt,wall(9.8,1.6,2))&&!bump(a,b,he,dt,wall(9.8,0,.3)));                 // not there yet; over his head; under his knees
        CHECK(bump(a,b,he,dt,wall(9.8,1.2,2))&&bump(a,b,he,dt,wall(9.8,.3,.5)));                                                 // at his head, at his shins
        CHECK(!bump(b,a,he,dt,wall(9.8,0,2))&&!bump(a,a,he,dt,wall(9.8,0,2))&&!bump(a,b,he,0,wall(9.8,0,2)));                       // it goes away; it stands
        b.position={0,0,.2};CHECK(!bump(a,b,he,dt,wall(9.8,0,2)));b.position={.03,0,.2};CHECK(!bump(a,b,he,dt,wall(9.8,0,2)));                                                                // a lift
        b.position={.3,0,0};h=bump(a,b,he,dt,wall(9.9,0,2));CHECK(h&&h->thrown&&h->speed[0]>9&&h->speed[0]<11&&near(h->speed[1],0)&&h->speed[2]>3);   // nine metres a second
        b.position={3,0,0};h=bump(a,b,he,dt,wall(9.9,0,2));CHECK(h&&h->thrown&&near(h->speed[0],ThrowMost));
        // Wholly past him within one frame: he is pushed as if it were just before him, not left behind it.
        b.position={.6,0,0};h=bump(a,b,he,dt,wall(10.3,0,2));CHECK(h&&h->thrown);}
    {   // a truck on a ferry: parked it goes as the floor does; driven it keeps its own speed the way it points, and is not left behind to the side
        const auto d=ferried({5-.2,8,1},{5,0,1},{5.5,0,1},{0,1,0});CHECK(near(d[0],5.5)&&near(d[1],8)&&near(d[2],1));}
    {   // a parked truck: the same place on its slab, wherever that goes and however it tips
        const auto a=scenery::placed({10,20,5},30,0),b=scenery::placed({40,-3,9},120,25);const auto truck=scenery::placed({13,22,5.4},75);const auto r=on(a,truck);const auto same=from(a,r),there=from(b,r);
        CHECK(at(same,truck.position)&&near(yawOf(same),75,1e-2));const auto back=from(a,on(b,there));CHECK(at(back,truck.position)&&near(back.rotation[4],truck.rotation[4]));
        for(size_t i=0;i<3;++i){double n=0;for(size_t k=0;k<3;++k)n+=double(there.rotation[3*i+k])*there.rotation[3*i+k];CHECK(near(n,1));}CHECK(there.rotation[8]<.95);}
    {   // a truck that nobody drives, on a slab that goes to and fro: the floor takes a tenth of its speed away in every frame and it falls asleep while the slab rests
        Motion m;m.how=How::Slide;m.ahead=150;m.seconds=6;m.wait=4;const auto slab=piece({0,0,0},0);
        auto truck=scenery::placed({.5,1,2.4},90);const auto at0=on(slab.at,truck);auto was=slab.at;Vec3 v{},last{};bool awake=false;double still=0,most=0;int puts=0;constexpr double Dt=1/60.;
        for(double t=0;t<40;t+=Dt){const auto is=place(m,slab,along(m,t));Vec3 floor{};for(size_t i=0;i<3;++i)floor[i]=(is.position[i]-was.position[i])/Dt;const bool goes=std::hypot(floor[0],floor[1],floor[2])>0;
            if(goes){const auto wanted=from(is,at0);const auto h=held(truck,wanted,v,last,floor,0,1.8,awake);if(h.put){++puts;const double z=truck.position[2];truck=wanted;truck.position[2]=z;awake=true;v=floor;}else if(awake)v=h.v;}
            last=floor;was=is;still=goes?0:still+Dt;if(still>1.5)awake=false;
            if(awake){v[2]-=9.81*Dt;for(size_t i=0;i<2;++i)v[i]*=.9;for(size_t i=0;i<3;++i)truck.position[i]+=v[i]*Dt;if(truck.position[2]<1.8){truck.position[2]=1.8;v[2]=0;}}
            const auto w=from(is,at0);most=std::max(most,std::hypot(w.position[0]-truck.position[0],w.position[1]-truck.position[1]));}
        CHECK(most<.2&&puts>=2&&puts<=6&&near(truck.position[2],1.8));}
    {   // on a lift it is not held up in the air: it comes down onto it, and goes up with it; on a carousel it turns with it
        const auto h=held(scenery::placed({0,0,5},0),scenery::placed({0,0,5},10),{0,0,-2},{0,0,1},{0,0,1.5},.4,4,true);CHECK(!h.put&&near(h.v[2],1.5-3)&&h.turn<.4);
        CHECK(held(scenery::placed({0,0,5},0),scenery::placed({0,0,5},0),{},{},{0,0,1},0,5.5,true).put&&near(held(scenery::placed({0,0,5},0),scenery::placed({0,0,5},0),{0,0,-3},{},{1,0,0},0,5,true).v[2],-3));}
    {   // along a route: it begins where and as it stands, keeps its height over the route and its side to it, climbs with it unless it stays level, and rests at its ends
        Motion m;m.how=How::Route;m.pace=10;m.wait=3;m.track=std::make_shared<const track::Track>(std::vector<track::Vec3>{{0,0,0},{100,0,0},{200,0,60},{300,0,60}},track::Ends::Back);
        const auto slab=piece({0,0,8},0);CHECK(at(place(m,slab,along(m,0)),slab.at.position));double most=0;auto last=slab.at;
        for(double t=0;t<200;t+=.1){const auto is=place(m,slab,along(m,t));const Vec3 d{is.position[0]-last.position[0],is.position[1]-last.position[1],is.position[2]-last.position[2]};most=std::max(most,std::hypot(d[0],d[1],d[2]));last=is;for(size_t i=0;i<3;++i){double n=0;for(size_t k=0;k<3;++k)n+=double(is.rotation[3*i+k])*is.rotation[3*i+k];CHECK(near(n,1,1e-4));}}CHECK(most<1.3&&most>.9);
        const double half=m.track->length()/2,up=double(place(m,slab,half).rotation[8]);m.level=true;const auto flat=place(m,slab,half);CHECK(up<.95&&near(flat.rotation[8],1,1e-4)&&flat.position[2]>25&&near(yawOf(flat),yawOf(slab.at),1e-2));
        const auto end=place(m,slab,m.track->length());CHECK(at(end,Vec3{300+slab.at.position[0],slab.at.position[1],60+slab.at.position[2]},.1)&&at(place(m,slab,along(m,1000*2*(m.track->length()/10+2+3))),slab.at.position,.5));
        m.told=true;CHECK(along(m,50)==0&&along(m,50,tell(m,40,{}))>50&&tell(m,60,tell(m,40,{})).since==40&&along(m,41,tell(m,40,{}))>0);m.track.reset();CHECK(along(m,50,tell(m,40,{}))==0&&at(place(m,slab,30),slab.at.position));}
    {   // like a train: what stands behind another follows it round the bend, exactly where that one was; as one with it, it swings out there
        Motion m;m.how=How::Route;m.train=true;m.track=std::make_shared<const track::Track>(std::vector<track::Vec3>{{0,0,0},{0,100,0},{100,100,20},{200,100,20}},track::Ends::Once);
        const auto lead=piece({0,0,2},0),car=piece({0,-20,2},0);const double end=m.track->length();double most=0;CHECK(at(place(m,car,0),car.at.position));
        for(double k=20;k<=end;k+=5){const auto a=place(m,car,k),b=place(m,lead,k-20);CHECK(at(a,b.position,.3));for(size_t i=0;i<9;++i)CHECK(near(a.rotation[i],b.rotation[i],.02));}
        m.train=false;for(double k=20;k<=end;k+=5){const auto a=place(m,car,k),b=place(m,lead,k-20);most=std::max(most,std::hypot(a.position[0]-b.position[0],a.position[1]-b.position[1]));}CHECK(most>5&&at(place(m,car,10),Vec3{car.at.position[0],car.at.position[1]+10,car.at.position[2]},1.5));}
    {   // on wheels it goes over the land: up a rise with its nose, down into a dip, as high over it as it stood at its beginning; what stays level goes on as the route does
        Motion m;m.how=How::Route;m.wheels=3;m.track=std::make_shared<const track::Track>(std::vector<track::Vec3>{{0,0,0},{0,200,0}},track::Ends::Once);const auto truck=piece({0,0,1},0);
        const auto land=[](const track::Vec3& p)->std::optional<double>{return p[1]<60?0.:p[1]<80?(p[1]-60)*.08:p[1]<120?1.6:p[1]<140?1.6-(p[1]-120)*.13:-1.;};
        const auto o=truck.at.position;const auto over=[&](double k){return place(m,truck,k).position[2]-o[2];};
        m.bed=std::make_shared<track::Bed>();CHECK(at(place(m,truck,70),Vec3{o[0],o[1]+70,o[2]},.05));while(m.bed->look(*m.track,0,200,land,50)>0){}
        CHECK(near(over(70),.8,.3)&&place(m,truck,70).rotation[5]>.05&&near(over(100),1.6,.05)&&near(place(m,truck,100).rotation[8],1,1e-3)&&near(over(170),-1,.05)&&near(over(20),0,.05));
        double most=0,last=over(1);for(double k=1.1;k<190;k+=.1){const double is=over(k);most=std::max(most,std::fabs(is-last));last=is;}CHECK(most<.06);
        m.level=true;CHECK(near(over(100),0,.05));}
    {   // the freighter's hidden floors: where its decks and sides are, whatever way it stands, raised and tipped too
        const auto& ship=*scenerykinds::find("scenery:mnmd_ship_p001");const auto& slab=*scenerykinds::find(std::string("scenery:")+decks::Slab);const auto& d=decks::on(ship);const auto places=decks::of(ship.name);
        CHECK(d.size()==places.size()&&d.size()>40&&&decks::on(ship)==&d&&decks::on(slab).empty());
        const auto is=scenery::want("",ship,{100,200,32},90).at;for(size_t i=0;i<d.size();++i){const auto& p=places[i];const auto a=from(is,d[i]),b=scenery::want("",slab,{100+p.ahead,200-p.aside,32+p.top-(p.tilt?0:decks::SlabThick)},float(90+p.turn),0,p.tilt).at;
            CHECK(at(a,b.position,1e-3));for(size_t k=0;k<9;++k)CHECK(near(a.rotation[k],b.rotation[k],1e-4));}
        const auto tipped=scenery::want("",ship,{0,0,0},0,50,20).at;const auto up=from(tipped,d[0]);CHECK(near(up.rotation[8],tipped.rotation[8],1e-4)&&up.position[2]<tipped.position[2]);}
    if(failures)return 1;
    std::puts("PASS: scenery that moves, and who stands on it");return 0;}
