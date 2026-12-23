// A cargo train (train.h).
#include "train.h"
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod;using train::Vec3;
int main(){
    auto apart=[](const Vec3& a,const Vec3& b){return std::sqrt(std::pow(a[0]-b[0],2)+std::pow(a[1]-b[1],2)+std::pow(a[2]-b[2],2));};
    struct Drive { train::Train t;Vec3 at{};double yaw=0;void go(double seconds,double speed,double turn,unsigned n=10,double climb=0){for(double s=0;s<seconds;s+=1./60){yaw+=turn/60;at[0]+=std::sin(yaw)*speed/60;at[1]+=std::cos(yaw)*speed/60;at[2]+=climb/60;t.step(1./60,at,{std::sin(yaw),std::cos(yaw),0},n,4.2);}} };
    // Ten in line behind it from the first moment, each as far from the next, and so they stay on a straight road.
    {Drive d;d.go(.05,0,0);const auto& w=d.t.wagons();CHECK(w.size()==10&&d.t.held()==10&&std::fabs(w[0].at[1]+6.2)<.1&&std::fabs(w[9].at[1]+6.2+9*train::Pitch)<.1&&w[0].at[2]==train::Floats);
     d.go(20,20,0);for(size_t i=1;i<10;++i)CHECK(std::fabs(apart(w[i].at,w[i-1].at)-train::Pitch)<.15&&w[i].ahead[1]>.999);CHECK(d.t.held()==10&&std::fabs(d.at[1]-w[0].at[1]-6.2)<.3);}
    // Round a bend each goes where the one before it went, not across: at the same place it points the same way.
    {Drive d;d.go(5,10,0);d.go(6,10,.3);const auto& w=d.t.wagons();CHECK(d.t.held()==10);const auto then=w[0];d.go(train::Pitch/10,10,.3);CHECK(apart(w[1].at,then.at)<.5&&std::fabs(w[1].ahead[0]-then.ahead[0])<.08);}
    // Too fast into it: the wagon that is there comes off and all behind it stay with it; what is before it goes on.
    {Drive d;d.go(6,40,0);d.go(1.6,40,1.2);const auto& w=d.t.wagons();const unsigned left=d.t.held();CHECK(left<10);for(size_t i=1;i<10;++i)CHECK(!(w[i].held&&!w[i-1].held));const auto last=w[9];d.go(3,10,0);CHECK(apart(w[9].at,last.at)<1e-9&&!w[9].held);}
    // Into the air and down again; put somewhere else they are all there again; another number is another train; none at all is nothing.
    {Drive d;d.go(4,30,0,10,15);const auto& w=d.t.wagons();CHECK(w[0].at[2]>w[9].at[2]+15&&w[3].ahead[2]>.3&&d.t.held()==10);d.at={5000,0,0};d.go(.02,0,0);CHECK(d.t.held()==10&&apart(w[0].at,d.at)<8);d.go(.1,1,0,4);CHECK(w.size()==4);d.go(.1,1,0,0);CHECK(w.empty());d.go(.1,1,0,99);CHECK(w.size()==train::Most);}
    if(!failures)std::puts("train tests passed");
    return failures?1:0;
}
