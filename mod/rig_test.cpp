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
    // The tar that rises: its ball stands as high as it is told under him, and hardly lower a few steps on; it comes and goes gently, says so once, and leaves
    // nothing behind.
    {const auto b=tarsea::ball({1000,-500,150},140);CHECK(std::fabs(tarsea::levelAt(b,1000,-500)-140)<1e-6);const double off=tarsea::levelAt(b,1030,-500);CHECK(off<140&&off>138.5&&tarsea::levelAt(b,1000+tarsea::Wide*2,-500)<-1e8);
     std::map<uint64_t,std::vector<uint8_t>> mem;unsigned told=0;const auto write=[&](uint64_t at,const void* d,size_t n){const auto* p=static_cast<const uint8_t*>(d);mem[at].assign(p,p+n);told+=at==tarsea::Told;};
     const auto f=[&](uint64_t at){float v=-1;std::memcpy(&v,mem.at(at).data(),4);return v;};tarsea::Sea sea;const Vec3 at{1000,-500,150};
     CHECK(!sea.step(.1,std::nullopt,at,tarsea::Wide,1,write)&&mem.empty());
     CHECK(sea.step(.1,140.,at,tarsea::Wide,1,write)&&sea.on()&&told==1&&mem.at(tarsea::Told)[0]==1&&mem.at(tarsea::Changed)[0]==1&&f(tarsea::Share)==1&&f(tarsea::Weight)>0&&f(tarsea::Weight)<.1f&&f(tarsea::Radius)==float(tarsea::Wide));
     double z=0;std::memcpy(&z,mem.at(tarsea::Middle).data()+16,8);CHECK(std::fabs(z+tarsea::Wide*tarsea::Rim-140)<1e-6);
     for(int i=0;i<60;++i)sea.step(.1,140.+i*.1,at,tarsea::Wide,1,write);CHECK(f(tarsea::Weight)==1&&told==1);std::memcpy(&z,mem.at(tarsea::Middle).data()+16,8);CHECK(std::fabs(z+tarsea::Wide*tarsea::Rim-145.9)<1e-6);
     int left=0;while(sea.step(.1,std::nullopt,at,tarsea::Wide,1,write)&&left<100)++left;CHECK(left>15&&left<25&&told==2&&!sea.on()&&mem.at(tarsea::Told)[0]==0&&f(tarsea::Weight)==0&&f(tarsea::Share)==0&&f(tarsea::Radius)==0);
     mem.clear();CHECK(!sea.step(.1,std::nullopt,at,tarsea::Wide,1,write)&&mem.empty());}
    if(!failures)std::puts("rig tests passed");
    return failures?1:0;
}
