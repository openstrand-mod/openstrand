// Where a machine's wings, fins and jets are (rig.h): folded against it, out to both sides, the same on both, and each piece's middle where it should be.
#include "rig.h"
#include "tarsea.h"
#include <map>
#include "scenerykinds.h"
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod;using rig::Vec3;
static const rig::Piece* find(const rig::Rig& r,const std::string& id){for(auto& p:r.pieces)if(p.id==id)return &p;return nullptr;}
static double dot(const std::array<float,9>& r,int a,int b){double s=0;for(int i=0;i<3;++i)s+=double(r[size_t(a*3+i)])*double(r[size_t(b*3+i)]);return s;}
int main(){
    constexpr unsigned All=machine::Wings|machine::Jets;
    for(uint8_t v:{uint8_t(1),uint8_t(2)}){
        CHECK(rig::of(v,0,1).pieces.empty()&&rig::of(v,machine::Hover|machine::Wheels,1).pieces.empty());
        const auto in=rig::of(v,All,0),out=rig::of(v,All,1);CHECK(in.pieces.size()==out.pieces.size()&&out.flames.size()==(v==2?6u:2u));
        for(auto& p:out.pieces)CHECK(scenerykinds::find(std::string("scenery:")+p.kind)!=nullptr);                                     // pieces this build has
        const auto *r=find(out,"wing-r"),*l=find(out,"wing-l"),*fr=find(in,"wing-r");CHECK(r&&l&&fr);if(!r||!l||!fr)return 1;
        CHECK(r->at.position[0]>2&&std::fabs(r->at.position[0]+l->at.position[0])<1e-6&&std::fabs(r->at.position[2]-l->at.position[2])<1e-6&&r->at.rotation[8]>.98f&&l->at.rotation[8]>.98f&&r->at.rotation[3]>.98f&&l->at.rotation[3]<-.98f);   // flat, one to each side
        CHECK(std::fabs(fr->at.position[0])<1.7&&fr->at.position[1]<-1.5&&fr->at.rotation[4]<-.98f&&std::fabs(fr->at.rotation[8])<.05f);                                                                                                       // along its side, on edge
        if(v==2)CHECK(find(out,"tip-r")->at.position[0]>find(in,"tip-r")->at.position[0]+4&&find(out,"tip-r")->at.position[0]>7);
        // On the way every piece stays a turned thing, not a bent one, and moves without a jump.
        rig::Rig last=in;for(double u=0;u<=1;u+=.02){const auto now=rig::of(v,All,u);for(size_t i=0;i<now.pieces.size();++i){const auto& m=now.pieces[i].at.rotation;
                CHECK(now.pieces[i].id==in.pieces[i].id&&std::fabs(dot(m,0,0)-1)<1e-4&&std::fabs(dot(m,1,1)-1)<1e-4&&std::fabs(dot(m,2,2)-1)<1e-4&&std::fabs(dot(m,0,1))<1e-4&&std::fabs(dot(m,0,2))<1e-4&&std::fabs(dot(m,1,2))<1e-4);
                const Vec3 c=machine::cross({m[0],m[1],m[2]},{m[3],m[4],m[5]});CHECK(c[0]*double(m[6])+c[1]*double(m[7])+c[2]*double(m[8])>.99);
                double d=0;for(size_t k=0;k<3;++k)d+=std::pow(now.pieces[i].at.position[k]-last.pieces[i].at.position[k],2);CHECK(std::sqrt(d)<.5);}last=now;}
    }
    // On a vehicle that is turned and tilted; and a piece's own origin from its middle.
    rig::Transform car;car.position={100,200,50};car.rotation={0,-1,0,1,0,0,0,0,1};rig::Transform here;here.position={2,3,1};here.rotation={1,0,0,0,1,0,0,0,1};   // facing east
    const auto w=rig::on(car,here);CHECK(std::fabs(w.position[0]-103)<1e-6&&std::fabs(w.position[1]-198)<1e-6&&std::fabs(w.position[2]-51)<1e-6&&w.rotation==car.rotation);
    const auto o=rig::origin(here,5,0,2,10);CHECK(std::fabs(o.position[0]-1.5)<1e-6&&std::fabs(o.position[1]-3)<1e-6&&std::fabs(o.position[2]-(1-.7))<1e-6);
    CHECK(rig::origin(here,5,0,2,10,2).rotation[0]==2&&std::fabs(rig::origin(here,5,0,2,10,2).position[0]-1)<1e-6);
    // A cannon's barrel points where it is told and its lower end stays over the ground; its base lies flat under it.
    for(double tilt:{10.,45.,85.}){const auto c=rig::cannon({100,200,50},90,tilt);CHECK(c.size()==2&&c[0].id=="barrel"&&c[1].id=="base");const auto& m=c[0].at;const double t=tilt*3.14159265358979/180;
        CHECK(std::fabs(m.rotation[3]-std::cos(t))<1e-5&&std::fabs(m.rotation[5]-std::sin(t))<1e-5&&std::fabs(m.rotation[4])<1e-5);const double low=m.position[2]-field::BarrelHalf*std::sin(t)-field::BarrelWide*std::cos(t);CHECK(low>50.2&&low<51.2);
        double det=0;const auto& r=m.rotation;det=r[0]*(r[4]*r[8]-r[5]*r[7])-r[1]*(r[3]*r[8]-r[5]*r[6])+r[2]*(r[3]*r[7]-r[4]*r[6]);CHECK(std::fabs(det-1)<1e-4&&c[1].at.rotation[8]==1);}
    // The sea of tar: it comes and goes gently, says so once, is as wide as it is seen, and leaves nothing behind.
    {std::map<uint64_t,std::vector<uint8_t>> mem;unsigned told=0;const auto write=[&](uint64_t at,const void* d,size_t n){const auto* p=static_cast<const uint8_t*>(d);mem[at].assign(p,p+n);told+=at==tarsea::Told;};
     const auto f=[&](uint64_t at){float v=-1;std::memcpy(&v,mem.at(at).data(),4);return v;};tarsea::Sea sea;const Vec3 at{1000,-500,150};const tarsea::Disc d{{1100,-500,140},300};
     CHECK(!sea.step(.1,std::nullopt,at,1,write)&&mem.empty());
     CHECK(sea.step(.1,d,at,1,write)&&sea.on()&&told==1&&mem.at(tarsea::Told)[0]==1&&mem.at(tarsea::Changed)[0]==1&&f(tarsea::Share)==1&&f(tarsea::Weight)>0&&f(tarsea::Weight)<.1f&&f(tarsea::Radius)==300);
     double x=0;std::memcpy(&x,mem.at(tarsea::Middle).data(),8);CHECK(x==1100);std::memcpy(&x,mem.at(tarsea::Watcher).data(),8);CHECK(x==1000);
     for(int i=0;i<60;++i)sea.step(.1,d,at,1,write);CHECK(f(tarsea::Weight)==1&&told==1);
     int left=0;while(sea.step(.1,std::nullopt,at,1,write)&&left<100)++left;CHECK(left>15&&left<25&&told==2&&!sea.on()&&mem.at(tarsea::Told)[0]==0&&f(tarsea::Weight)==0&&f(tarsea::Share)==0&&f(tarsea::Radius)==0);
     mem.clear();CHECK(!sea.step(.1,std::nullopt,at,1,write)&&mem.empty());}
    // Its shore on a slope that falls to the east: straight below him, as far off as the land goes under there; nearer as it rises; round him once he stands in it.
    {const auto slope=[](double x,double){return std::optional<double>(100-x*.2);};tarsea::Shore shore;const Vec3 at{0,0,100};std::optional<tarsea::Disc> d;
     const auto edge=[&]{return std::hypot(d->middle[0]-at[0],d->middle[1]-at[1])-d->radius;};
     for(int i=0;i<200;++i)d=shore.step(1/60.,at,92,slope);CHECK(d&&d->radius==tarsea::Side&&std::fabs(edge()-40)<3&&d->middle[0]>300&&std::fabs(d->middle[1])<60);
     for(int i=0;i<300;++i)d=shore.step(1/60.,at,98,slope);CHECK(d&&std::fabs(edge()-10)<1.5);
     d=shore.step(1/60.,at,101,slope);CHECK(d&&d->radius==tarsea::All&&d->middle==at);
     tarsea::Shore none;for(int i=0;i<40;++i)d=none.step(1/60.,at,-500,slope);CHECK(!d);
     // Nothing known of the land, nothing drawn.
     tarsea::Shore blind;for(int i=0;i<40;++i)d=blind.step(1/60.,at,150,[](double,double)->std::optional<double>{return std::nullopt;});CHECK(!d);
     // He walks round a hill: the shore comes round with him, a little in every frame.
     const auto hill=[](double x,double y){return std::optional<double>(100-std::hypot(x,y)*.5);};tarsea::Shore round;double last=0,most=0;for(int i=0;i<1200;++i){const double a=i*.002;const Vec3 p{std::sin(a)*20,std::cos(a)*20,90};d=round.step(1/60.,p,75,hill);
         if(d&&i>60){const double w=std::atan2(d->middle[0]-p[0],d->middle[1]-p[1]);if(i>61)most=std::max(most,std::fabs(std::remainder(w-last,6.2831853)));last=w;if(i>300)CHECK(std::fabs(std::remainder(w-a,6.2831853))<.5);}}CHECK(most<.03);}
    // A truck drives north with its wagons behind it, his eye 10 m behind it and 4 m up: the first two are under his look and left out, the others are behind him.
    // From the side and from the front he sees the whole train; one that was left out needs a little more to be back.
    {const Vec3 truck{0,0,1.2},north{0,1,0},eye{0,-10,4};auto way=[&](double back,const Vec3& from){return rig::inTheWay(from,truck,{0,-back,.5},north,1);};
     CHECK(way(6.6,eye)&&way(11.5,eye)&&!way(16.4,eye)&&!way(21.3,eye));for(double b:{6.6,11.5,16.4,21.3})CHECK(!way(b,{16,-2,4})&&!way(b,{0,10,4}));
     const Vec3 beside{1.9,-6,.5};CHECK(!rig::inTheWay(eye,truck,beside,north,1)&&rig::inTheWay(eye,truck,beside,north,1.5));CHECK(rig::inTheWay(truck,truck,{0,-1,.5},north,1));   // an eye in the vehicle itself: nothing divides by nothing
     // On foot: next to a wagon he sees it, also right beside its wall. Behind it, or with his eye in it, he sees himself instead. It may stand any way round.
     const Vec3 at{0,0,.5};auto foot=[&](const Vec3& e,const Vec3& himself,const Vec3& ahead){return rig::inTheWay(e,{himself[0],himself[1],himself[2]+1.2},at,ahead,.2);};const Vec3 east{1,0,0};
     CHECK(!foot({1.1,-4,1.8},{1.1,-1,0},north)&&!foot({4,0,2},{2,0,0},north)&&foot({-3,0,2},{2,0,0},north)&&foot({.5,-1,1.5},{.5,3,0},north));
     CHECK(foot({1.7,-4,1.8},{1.7,1,0},east)&&!foot({0,3.4,2},{0,1.1,0},east)&&!foot({-3,0,6},{2,0,5},north));}
    if(!failures)std::puts("rig tests passed");
    return failures?1:0;
}
