// The passenger's ride camera (ridecam.h): the parameters by kind, the yaw quaternion, the base point, the detours' freshness
// rule and the feeder's life cycle, against a fake camera mode.
#include "ridecam.h"
#include <cmath>
#include "../common/test_support.h"
using namespace mod::ridecam;
namespace {
mod::puppet::Transform at(double x,double y,double z,std::array<float,9> r={1,0,0,0,1,0,0,0,1}){mod::puppet::Transform t;t.position={x,y,z};t.rotation=r;return t;}
struct CameraGame {
    uint64_t mode=0x7000;bool still=true,failWrite=false;unsigned writes=0,modeCalls=0;Feed last;uint64_t lastMode=0;std::array<float,3> point{0,-1,2};
    Api api(){Api a;
        a.mode=[this](uint64_t){++modeCalls;return mode;};
        a.still=[this](uint64_t,uint64_t){return still;};
        a.write=[this](uint64_t m,const Feed& f){if(failWrite)return false;++writes;last=f;lastMode=m;return true;};
        a.cameraPoint=[this](uint64_t){return point;};
        a.onRoad=[](uint64_t){return false;};
        return a;}
};
}
int main(){
    // parameters by kind (1 trike, 2 truck, 3 roadster) and road
    CHECK(parameter(2,false)==0x2b&&parameter(1,false)==0x2c&&parameter(3,false)==0x2d);
    CHECK(parameter(2,true)==0x2e&&parameter(1,true)==0x2f&&parameter(3,true)==0x30);
    CHECK(parameter(0,false)==0&&parameter(9,true)==0);
    // yaw quaternion: facing +y is the identity; turned a quarter (forward -x) is 90 degrees about up; straight up has none
    float q[4];
    CHECK(yawQuaternion({1,0,0,0,1,0,0,0,1},q)&&std::fabs(q[3]-1)<1e-5&&std::fabs(q[0])+std::fabs(q[1])+std::fabs(q[2])<1e-5);
    CHECK(yawQuaternion({0,1,0,-1,0,0,0,0,1},q)&&std::fabs(q[2]-std::sqrt(0.5f))<1e-5&&std::fabs(q[3]-std::sqrt(0.5f))<1e-5);
    CHECK(!yawQuaternion({1,0,0,0,0,1,0,-1,0},q));
    // camera point sanity
    CHECK(sanePoint({1,2,3})==std::array<float,3>({1,2,3}));
    CHECK(sanePoint({11,0,0})==std::array<float,3>({0,0,0})&&sanePoint({0,NAN,0})==std::array<float,3>({0,0,0}));
    // lead: only from a recent tick and under 3 m
    CHECK(leadOf({1,0,0},{0,0,0},true,1100,1000)[0]==1);
    CHECK(leadOf({1,0,0},{0,0,0},false,1100,1000)[0]==0);
    CHECK(leadOf({1,0,0},{0,0,0},true,2000,1000)[0]==0);   // a second ago: a stale tick
    CHECK(leadOf({9,0,0},{0,0,0},true,1100,1000)[0]==0);   // a jump
    // the base: origin + camera point in the vehicle's frame + lead
    {auto f=makeFeed(2,false,at(10,20,5,{0,1,0,-1,0,0,0,0,1}),{2,3,4},{0.5,0,0});
     // right = +y, forward = -x: 2*right + 3*forward + 4*up
     CHECK(f&&f->parameter==0x2b&&f->flags==0xf&&std::fabs(f->base[0]-(10+0-3+0.5))<1e-4&&std::fabs(f->base[1]-(20+2))<1e-4&&std::fabs(f->base[2]-9)<1e-4&&f->haveYaw);
     CHECK(!makeFeed(0,false,at(0,0,0),{0,0,0},{}));}
    // the detours' rule: only the fed porter, only from the camera, only while fresh
    {Published p;p.set(0x7000,0x5000,0x6000,1000);
     CHECK(ignoreTreeFor(p,0x5000,true,1100)&&!ignoreTreeFor(p,0x5001,true,1100)&&!ignoreTreeFor(p,0x5000,false,1100));
     CHECK(!ignoreTreeFor(p,0x5000,true,1300));   // 300 ms after the feed: stale
     CHECK(ignoreParentFor(p,0x7000,1100)&&!ignoreParentFor(p,0x7001,1100)&&!ignoreParentFor(p,0x7000,1300));
     p.enabled=false;CHECK(!ignoreTreeFor(p,0x5000,true,1100)&&!ignoreParentFor(p,0x7000,1100));
     p.enabled=true;p.clear();CHECK(!ignoreTreeFor(p,0x5000,true,1000)&&!ignoreParentFor(p,0x7000,1000));}
    // the feeder
    {CameraGame g;auto a=g.api();Published pub;Feeder f;std::string why;
     CHECK(f.feed(5,6,2,at(0,0,0),a,pub,1000,why)&&f.active()&&g.writes==1&&g.last.parameter==0x2b&&pub.vehicle.load()==6);
     CHECK(f.feed(5,6,2,at(1,0,0),a,pub,1100,why)&&g.writes==2&&g.modeCalls==1);   // the mode is kept while it is still the porter's
     CHECK(std::fabs(g.last.base[0]-2)<1e-3&&std::fabs(g.last.base[1]-(-1))<1e-3&&std::fabs(g.last.base[2]-2)<1e-3);
     g.still=false;CHECK(f.feed(5,6,2,at(1,0,0),a,pub,1200,why)&&g.modeCalls==2&&f.counters().modeLost==1);
     f.stop(pub);CHECK(!f.active()&&pub.vehicle.load()==0&&!ignoreTreeFor(pub,5,true,1210));
     // a kind without a camera still publishes the vehicle for the collision filter
     g.still=true;CHECK(!f.feed(5,6,0,at(0,0,0),a,pub,1300,why)&&pub.vehicle.load()==6&&!why.empty());
     // no mode: nothing fed, nothing published
     CameraGame h;h.mode=0;auto b=h.api();Published p2;Feeder g2;CHECK(!g2.feed(5,6,2,at(0,0,0),b,p2,1000,why)&&p2.vehicle.load()==0);
     // a failed write ends the feed for this ride and clears the detours
     CameraGame w;w.failWrite=true;auto c=w.api();Published p3;Feeder f3;CHECK(!f3.feed(5,6,2,at(0,0,0),c,p3,1000,why)&&p3.vehicle.load()==0&&f3.counters().writeFailures==1);
     w.failWrite=false;CHECK(!f3.feed(5,6,2,at(0,0,0),c,p3,1100,why)&&w.writes==0);
     CHECK(f3.feed(5,7,2,at(0,0,0),c,p3,1200,why));}   // another vehicle: a fresh try
    return failures?1:0;
}
