// What a person covers of the picture (silhouette.h) and how the drawing leaves it out (overlay.h Cover).
#include "silhouette.h"
#include <cstdio>
using namespace mod;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::printf("FAILED %s:%d %s\n",__FILE__,__LINE__,#x);++failures;}}while(0)
int main(){
    const std::vector<std::string> names{"JNT_C_B_000_Root","JNT_C_B_001_Hips","JNT_C_B_002_Spine","JNT_C_B_005_Spine","JNT_R_B_000_Shoulder","JNT_R_B_001_Arm","JNT_R_B_002_Arm","JNT_R_B_003_Hand","JNT_R_H_050_Thumb","MTP_R_Hand_a",
        "JNT_C_B_006_Neck","JNT_C_B_007_Neck","JNT_C_B_008_Head","MTP_Head_a","JNT_L_B_001_Arm","JNT_L_B_002_Arm","JNT_L_B_003_Hand","JNT_R_B_100_Leg","JNT_R_B_101_Leg","JNT_R_B_102_Foot","JNT_R_B_103_Toe","JNT_L_B_100_Leg","JNT_L_B_101_Leg","JNT_L_B_102_Foot","JNT_L_B_103_Toe"};
    const auto j=silhouette::find(names);
    CHECK(j.person()&&j.hips==1&&j.chest==3&&j.neck==10&&j.head==12&&j.side[1].arm==5&&j.side[1].hand==7&&j.side[0].arm==14&&j.side[0].thigh==21&&j.side[0].toe==24);
    CHECK(!silhouette::find({"root","leg"}).person()&&silhouette::person({},{}).empty());
    // Sam a step in front of the camera's middle, his back to it, arms down, legs apart; metres, z up.
    std::vector<overlay::Vec3> at(names.size());auto put=[&](int i,double x,double z){at[size_t(i)]={x,0,z};};
    put(1,0,1);put(3,0,1.35);put(10,0,1.5);put(12,0,1.62);for(int s=0;s<2;++s){const double k=s?1:-1;const auto& q=j.side[size_t(s)];put(q.arm,.18*k,1.45);put(q.elbow,.28*k,1.2);put(q.hand,.33*k,.95);put(q.thigh,.1*k,.95);put(q.knee,.2*k,.5);put(q.foot,.28*k,.1);put(q.toe,.28*k,.03);}
    overlay::Camera cam;cam.at={0,-5,1.3};cam.solid=silhouette::person(j,at);const double W=1920,H=1080;CHECK(cam.solid.size()>=14);
    auto see=[&](const overlay::Camera& c,const overlay::Vec3& p){const auto s=overlay::project(c,p,W,H);return overlay::Cover(c,W,H).clear(s[0],s[1],s[2]);};
    // Behind his chest and his head nothing shows; between his legs, beside him and over him it does.
    auto behind=[&](double x,double z){const double k=17./5;return overlay::Vec3{x*k,12,1.3+(z-1.3)*k};};   // the place 12 m past him that he covers at (x, z)
    CHECK(see(cam,behind(0,1.2))==0&&see(cam,behind(0,1.68))==0&&see(cam,behind(-.2,.5))==0&&see(cam,behind(0,.35))==1&&see(cam,behind(.8,1.2))==1&&see(cam,behind(0,2.1))==1);
    CHECK(see(cam,{0,-1,1.2})==1);                                                                  // in front of him
    {auto c=cam;c.at={0,5,1.3};CHECK(see(c,behind(0,1.2))==1);}                                     // he is behind the camera
    {overlay::Camera c=cam;c.at={0,-.1,1.3};(void)see(c,behind(0,1.2));}                            // in the camera: nothing to divide by
    float last=0;for(double x=0;x<1;x+=.004){const float v=see(cam,behind(x,1.62));CHECK(v>=last);last=v;}CHECK(last==1);   // from hidden to clear once, going outwards
    // His cases: turned with the pack, and what is behind them goes too.
    puppet::Transform pack;pack.position={0,-.3,1.5};pack.rotation={1,0,0,0,1,0,0,0,1};carryplace::Placed top;top.rel=pack;top.rel.position={0,0,.7};
    CHECK(see(cam,behind(0,2.1))==1);{auto c=cam;for(auto& p:silhouette::load(pack,{top}))c.solid.push_back(p);CHECK(see(c,{0,12,1.3+(2.2-1.3)*17/4.7})==0&&see(c,{0,12,1.3+(2.6-1.3)*17/4.7})==1);}
    // As the game packs them (live): a small case about its place, a turned larger one in its layer, whole, and one on top.
    {puppet::Transform o;o.rotation={1,0,0,0,1,0,0,0,1};auto span=[&](const carryplace::Placed& c){const auto v=silhouette::load(o,{c});overlay::Vec3 lo{9,9,9},hi{-9,-9,-9};for(auto& p:v.back().at)for(size_t i=0;i<3;++i){lo[i]=std::min(lo[i],p[i]);hi[i]=std::max(hi[i],p[i]);}return std::make_pair(lo,hi);};
     auto is=[](const overlay::Vec3& a,const overlay::Vec3& b){return std::fabs(a[0]-b[0])<.002&&std::fabs(a[1]-b[1])<.002&&std::fabs(a[2]-b[2])<.002;};
     carryplace::Placed c;c.slot=1;c.volume=0;c.rel=o;c.rel.position={0,-.118,.112};auto s=span(c);CHECK(is(s.first,{-.191,-.184,-.025})&&is(s.second,{.191,-.052,.249}));
     c.volume=1;c.rel.position={-.191,-.382,.112};c.rel.rotation={0,0,-1,0,1,0,1,0,0};s=span(c);CHECK(is(s.first,{-.191,-.448,-.299})&&is(s.second,{.191,-.316,.249}));
     c.volume=2;c.rel.position={0,-.2,.6};c.rel.rotation={-1,0,0,0,0,-1,0,-1,0};s=span(c);CHECK(is(s.first,{-.191,-.453,.468})&&is(s.second,{.191,.095,.732}));
     c.slot=4;c.volume=0;c.rel.position={-.274,.028,-.444};s=span(c);CHECK(s.first[0]<-.4&&s.second[0]<0);}
    {puppet::Transform t;t.position={10,20,30};t.rotation={0,1,0,-1,0,0,0,0,1};const auto p=silhouette::world(t,{1,2,3});CHECK(p[0]==8&&p[1]==21&&p[2]==33);}
    // A line across him: only the stretch near him is looked at in pieces.
    {const overlay::Cover c(cam,W,H);const auto a=c.along({0,540},{1920,540});CHECK(a.first>.4&&a.first<.5&&a.second>.5&&a.second<.6);const auto b=c.along({0,20},{1920,20});CHECK(b.first>=b.second);CHECK(c.touches(900,500,1000,600)&&!c.touches(0,0,300,300));}
    {const overlay::Cover none(overlay::Camera{},W,H);CHECK(none.clear(900,500,20)==1&&!none.touches(0,0,1920,1080)&&none.along({0,0},{9,9}).first>=none.along({0,0},{9,9}).second);}
    CHECK(silhouette::standing({0,0,0}).size()==3);
    if(failures)return 1;
    std::puts("silhouette tests passed");return 0;
}
