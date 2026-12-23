// One vehicle's own numbers (truckworks.h) on a made-up vehicle in made-up memory.
#include "truckworks.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <cmath>
using namespace mod::truckworks;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::printf("FAILED %s:%d %s\n",__FILE__,__LINE__,#x);++failures;}}while(0)
struct Fake {
    static constexpr uint64_t Base=0x140000000;std::map<uint64_t,uint8_t> b;unsigned writes=0;
    template<class T> void set(uint64_t a,T v){uint8_t r[sizeof v];std::memcpy(r,&v,sizeof v);for(size_t i=0;i<sizeof v;++i)b[a+i]=r[i];}
    template<class T> T get(uint64_t a){uint8_t r[sizeof(T)];for(size_t i=0;i<sizeof(T);++i)r[i]=b[a+i];T v;std::memcpy(&v,r,sizeof v);return v;}
    Mem mem(){return {[this](uint64_t a,void* o,size_t n){for(size_t i=0;i<n;++i){auto it=b.find(a+i);if(it==b.end())return false;static_cast<uint8_t*>(o)[i]=it->second;}return true;},
                      [this](uint64_t a,const void* s,size_t n){for(size_t i=0;i<n;++i)if(!b.count(a+i))return false;for(size_t i=0;i<n;++i)b[a+i]=static_cast<const uint8_t*>(s)[i];++writes;return true;}};}
    // A truck at `e` whose parts lie from `at` on.
    void truck(uint64_t e,uint64_t at,unsigned wheels=4,float radius=.5f){
        const uint64_t w=at,i=at+0x1000,d=at+0x2000,l=at+0x3000,s=at+0x4000,sl=at+0x5000,en=at+0x6000,g=at+0x7000,dr=at+0x8000;
        set(e+Physics,w);set(w+Instance,i);set(i,Base+InstanceVtable);set(i+Data,d);set(d+DataWheels,uint8_t(wheels));set(d+DataWheelList,l);set(i+Springs,s);set(s+SpringList,sl);set(i+Engine,en);set(i+Gears,g);set(i+Drag,dr);
        for(unsigned k=0;k<wheels;++k){set(l+WheelBytes*k+WheelRadius,radius);set(l+WheelBytes*k+WheelGrip,1.5f);set(sl+SpringBytes*k+SpringLength,.4f);}
        set(g+GearRatio,3.f);set(en+EngineTorque,900.f);set(dr+DragArea,1.f);set(w+Flags,uint32_t(1));set(w+JumpState,int32_t(0));}
};
int main(){
    Fake f;const uint64_t E=0x500000,A=0x700000;f.truck(E,A);auto m=f.mem();std::string why;
    const auto at=find(m,E,Fake::Base);CHECK(at&&at->wheels==4&&at->physics==A);const auto n=read(m,*at);CHECK(n&&n->radius[3]==.5f&&n->length[0]==.4f&&n->ratio==3&&n->torque==900);
    CHECK(!find(m,0x900000,Fake::Base,&why)&&!why.empty());{Fake g;g.truck(E,A);g.set(A+0x1000,uint64_t(1));auto q=g.mem();CHECK(!find(q,E,Fake::Base,&why));}{Fake g;g.truck(E,A,7);auto q=g.mem();CHECK(!find(q,E,Fake::Base,&why));}
    Works w;CHECK(w.hold(m,E,Fake::Base,{})&&f.writes==0);                                                                    // nothing asked for: nothing touched
    Want big;big.wheels=3;big.spring=2;big.torque=2;big.unbound=true;CHECK(w.hold(m,E,Fake::Base,big));
    const auto now=read(m,*at);CHECK(now&&now->radius[0]==1.5f&&now->radius[3]==1.5f&&now->length[1]==.8f&&now->ratio==9&&now->torque==1800&&now->drag==0&&std::fabs(w.lift()-1.4)<1e-6);
    CHECK(f.get<uint32_t>(A+Flags)==9&&f.get<int32_t>(A+JumpState)==JumpNone);
    {const auto was=f.writes;w.hold(m,E,Fake::Base,big);CHECK(f.writes==was);}                                                  // held: no more writes than needed
    {f.set(at->radius[2],.5f);w.hold(m,E,Fake::Base,big);CHECK(f.get<float>(at->radius[2])==1.5f);}                            // something put one back
    // A new body has its own numbers, and they are the ones it gets back.
    f.truck(E,A+0x10000,4,.6f);CHECK(w.hold(m,E,Fake::Base,big));const auto anew=find(m,E,Fake::Base);CHECK(anew&&std::fabs(read(m,*anew)->radius[0]-1.8f)<1e-5);
    w.release(m,Fake::Base);CHECK(read(m,*anew)->radius[0]==.6f&&read(m,*anew)->ratio==3&&read(m,*anew)->drag==1&&f.get<uint32_t>(A+0x10000+Flags)==1&&f.get<int32_t>(A+0x10000+JumpState)==0&&!w.entity());
    // Another vehicle: the first gets its own back; one that is gone is left alone.
    const uint64_t F=0x600000;f.truck(F,A+0x20000);CHECK(w.hold(m,E,Fake::Base,big)&&w.hold(m,F,Fake::Base,big)&&read(m,*anew)->radius[0]==.6f);
    f.b.erase(F+Physics);const auto was=f.writes;w.release(m,Fake::Base);CHECK(f.writes==was);
    // The trike has three wheels.
    f.truck(E,A+0x30000,3,.4f);CHECK(w.hold(m,E,Fake::Base,big)&&w.found()->wheels==3);
    // The wheels as they are drawn: the scale of four joints in both poses, nothing beside it; joints the skeleton does not have are left alone.
    {Fake g;g.truck(E,A);const uint64_t M=0x780000,J=0x790000,S=0x7a0000;auto q=g.mem();g.set(E+Model,M);for(int k=0;k<2;++k){g.set(M+PoseJoints+PoseBytes*uint64_t(k),J+0x1000*uint64_t(k));g.set(M+PoseSkeleton+PoseBytes*uint64_t(k),S);for(unsigned i=0;i<8*12;++i)g.set(J+0x1000*uint64_t(k)+i*4,1.f);}
     g.set(S+SkeletonJoints,int32_t(8));for(unsigned i=0;i<4;++i)g.set(E+TruckWheelJoints+4*i,int32_t(i*2));
     CHECK(drawWheels(q,E,4,3)==8&&g.get<float>(J+JointBytes*2+JointScale)==3&&g.get<float>(J+0x1000+JointBytes*6+JointScale+8)==3&&g.get<float>(J+JointBytes*2+JointScale+12)==1&&g.get<float>(J+JointBytes*3+JointScale)==1&&g.get<float>(J+JointBytes*2+0x10)==1);
     const auto n=g.writes;CHECK(drawWheels(q,E,4,3)==8&&g.writes==n);CHECK(drawWheels(q,E,4,1)==8&&g.get<float>(J+JointBytes*2+JointScale)==1);g.set(E+TruckWheelJoints,int32_t(99));CHECK(drawWheels(q,E,4,2)==6);CHECK(drawWheels(q,F+0x100000,4,2)==0);}
    if(failures)return 1;
    std::puts("truckworks tests passed");return 0;
}
