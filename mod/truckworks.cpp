#include "truckworks.h"
#include <algorithm>
#include <cmath>
namespace mod::truckworks {
namespace {
bool pointer(uint64_t p){return p>0x10000&&p<0x7fffffff0000ULL&&!(p&7);}
bool ptr(const Mem& m,uint64_t at,uint64_t& out){return m.read(at,&out,8)&&pointer(out);}
bool number(const Mem& m,uint64_t at,float& out,double lo,double hi){return m.read(at,&out,4)&&std::isfinite(out)&&out>=lo&&out<=hi;}
}
std::optional<Found> find(const Mem& m,uint64_t e,uint64_t base,std::string* why){
    auto no=[&](const char* w)->std::optional<Found>{if(why)*why=w;return std::nullopt;};
    Found f;uint64_t vt=0,data=0,list=0,springs=0,lengths=0,engine=0,gears=0,drag=0;uint8_t n=0;
    if(!e||!m.read||!ptr(m,e+Physics,f.physics))return no("no physics object: it is far away, or not a vehicle");
    if(!ptr(m,f.physics+Instance,f.instance)||!m.read(f.instance,&vt,8)||vt!=base+InstanceVtable)return no("its physics object is not the one this build has");
    if(!ptr(m,f.instance+Data,data)||!m.read(data+DataWheels,&n,1)||n<3||n>WheelsMax||!ptr(m,data+DataWheelList,list))return no("its wheels are not where this build keeps them");
    if(!ptr(m,f.instance+Springs,springs)||!ptr(m,springs+SpringList,lengths)||!ptr(m,f.instance+Engine,engine)||!ptr(m,f.instance+Gears,gears)||!ptr(m,f.instance+Drag,drag))return no("its springs or its engine are not where this build keeps them");
    f.wheels=n;for(unsigned i=0;i<n;++i){f.radius[i]=list+WheelBytes*i+WheelRadius;f.grip[i]=list+WheelBytes*i+WheelGrip;f.length[i]=lengths+SpringBytes*i+SpringLength;}
    f.ratio=gears+GearRatio;f.torque=engine+EngineTorque;f.drag=drag+DragArea;return f;}
std::optional<Numbers> read(const Mem& m,const Found& f){
    Numbers n;for(unsigned i=0;i<f.wheels;++i)if(!number(m,f.radius[i],n.radius[i],.05,12)||!number(m,f.length[i],n.length[i],0,12)||!number(m,f.grip[i],n.grip[i],0,100))return std::nullopt;
    if(!number(m,f.ratio,n.ratio,.001,1000)||!number(m,f.torque,n.torque,0,1e7)||!number(m,f.drag,n.drag,-100,1000))return std::nullopt;
    return n;}
void Works::put(const Mem& m,const Want& w){
    auto set=[&](uint64_t at,double v){const float x=float(v);float now=0;if(m.read(at,&now,4)&&now!=x)m.write(at,&x,4);};
    const Found& f=*found_;
    for(unsigned i=0;i<f.wheels;++i){set(f.radius[i],stock_.radius[i]*w.wheels);set(f.length[i],stock_.length[i]*w.spring);set(f.grip[i],stock_.grip[i]*w.grip);}
    // A wheel twice as large turns half as often for the same way: geared down by as much it pulls as before and goes as fast.
    set(f.ratio,stock_.ratio*w.wheels);set(f.torque,stock_.torque*w.torque);set(f.drag,w.unbound?0:stock_.drag);
    lift_=stock_.radius[0]*(w.wheels-1)+stock_.length[0]*(w.spring-1);
    uint32_t flags=0;int32_t state=0;
    if(m.read(f.physics+Flags,&flags,4)&&m.read(f.physics+JumpState,&state,4)){
        const uint32_t want=w.unbound?flags|Unbound:flags&~Unbound;const int32_t next=w.unbound?JumpNone:state==JumpNone?0:state;
        if(next!=state)m.write(f.physics+JumpState,&next,4);
        if(want!=flags)m.write(f.physics+Flags,&want,4);}
}
unsigned drawWheels(const Mem& m,uint64_t e,unsigned wheels,double scale){
    uint64_t model=0;if(wheels<3||wheels>WheelsMax||!ptr(m,e+Model,model))return 0;
    int32_t joint[WheelsMax]{};if(!m.read(e+(wheels==4?TruckWheelJoints:BikeWheelJoints),joint,4*wheels))return 0;
    unsigned n=0;for(uint64_t k=0;k<2;++k){uint64_t list=0,skeleton=0;int32_t joints=0;if(!ptr(m,model+PoseJoints+PoseBytes*k,list)||!ptr(m,model+PoseSkeleton+PoseBytes*k,skeleton)||!m.read(skeleton+SkeletonJoints,&joints,4)||joints<1||joints>1024)continue;
        for(unsigned i=0;i<wheels;++i){if(joint[i]<0||joint[i]>=joints)continue;
            const uint64_t at=list+JointBytes*uint64_t(joint[i])+JointScale;float now[3],want[3]={float(scale),float(scale),float(scale)};if(!m.read(at,now,12))continue;
            if(now[0]==want[0]&&now[1]==want[1]&&now[2]==want[2]){++n;continue;}
            bool sane=true;for(float v:now)sane=sane&&std::isfinite(v)&&v>.02f&&v<50;
            if(sane&&m.write(at,want,12))++n;}}
    return n;}
bool Works::hold(const Mem& m,uint64_t e,uint64_t base,const Want& w,std::string* why){
    if(entity_&&entity_!=e)release(m,base);
    const auto f=find(m,e,base,why);if(!f){entity_=e;found_.reset();held_.reset();lift_=0;return false;}
    if(!found_||!(*found_==*f)){const auto n=read(m,*f);if(!n){if(why)*why="its numbers are not plausible";found_.reset();return false;}found_=f;stock_=*n;held_.reset();}   // a new body: these are its own numbers
    entity_=e;if(w.nothing()&&!held_)return true;
    put(m,w);held_=w;if(w.nothing())held_.reset();return true;}
void Works::release(const Mem& m,uint64_t base){
    if(entity_&&found_&&held_)if(const auto f=find(m,entity_,base);f&&*f==*found_)put(m,Want());
    entity_=0;found_.reset();held_.reset();lift_=0;}
}
