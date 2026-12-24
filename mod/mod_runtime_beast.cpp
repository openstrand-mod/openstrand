// The monsters that a player leads (docs/design/wild.md): a boss of the job whose own mind sleeps while somebody rides it, or is it. beast.h
// says how it walks, turns and strikes; this file finds it in the game, puts its mind to sleep, moves it every frame and sets the controls of
// its animations (the ones its own mind would set), and holds the rider on its back.
#include "runtime.h"
#include "runtime_headers.h"
#include "animpose.h"
#include "beast.h"
#include "bossapi.h"
#include "btprobe.h"
#include "chargear.h"
#include "enemyanim.h"
#include "gamelayout.h"
#include "mule_goal.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
constexpr double Deg=57.29577951308232;
constexpr uint64_t RecordBytes=48,RecordKind=0xd,RecordValue=0x20,ManagerCount=0x50,ManagerSlots=0x58;
// Which controls of its animations say what it does, as its own mind sets them (game_offsets.md "A monster that is led").
enum class Says : uint8_t { Goes, Speed, Off, Turned, Flies, Strikes, Always };
struct Tells { uint8_t type;const char* control;Says says;float k; };
constexpr Tells TellTable[]={
    {mod::beast::Titan,"Move",Says::Goes,1},
    {mod::beast::Whale,"Speed",Says::Speed,1},{mod::beast::Whale,"Delta_Turn_Angle",Says::Turned,1},{mod::beast::Whale,"Fly",Says::Flies,1},
    {mod::beast::Octopus,"Move",Says::Goes,1},{mod::beast::Quad,"Move",Says::Goes,1},{mod::beast::Ghost,"Move",Says::Goes,1},
};
float told(Says says,const mod::beast::Out& o){switch(says){case Says::Goes:return o.goes?1:0;case Says::Speed:return float(o.speed);case Says::Off:return float(o.off);case Says::Turned:return float(o.turned);case Says::Flies:return o.flying?1:0;case Says::Strikes:return o.strikes?1:0;case Says::Always:return 1;}return 0;}
}
struct Runtime::Beast {
    mod::btprobe::Ref ref;uint64_t manager=0,world=0;std::vector<std::string> names;std::vector<uint8_t> kinds;std::vector<std::string> joints;
    struct Press { std::array<float,4> v{};uint64_t until=0; };std::map<size_t,Press> press;
    std::function<void(uint64_t)> sleep,wake;bool slept=false,tried=false,setters=false,settersTried=false;std::string why;
    uint64_t watchUntil=0,watchedAt=0,checkedAt=0,frameAt=0;std::vector<std::array<uint32_t,4>> last;std::array<double,3> lastAt{};
    double speed=0,turn=0,yaw=0;uint64_t goUntil=0;std::array<double,3> at{};bool going=false;
    int seat=-1;double seatUp=0;bool held=false;uint64_t rider=0;
    // Somebody leads it: his stick, his camera behind it, and the controls its animations go by.
    const mod::beast::Nature* nature=nullptr;mod::beast::Led led;mod::beast::Out out;bool leads=false,locked=false;double far=0;
    struct Tell { size_t control=0;Says says=Says::Goes;float k=1; };std::vector<Tell> tells;uint64_t toldAt=0;
};
// Every record's kind and value now; empty when it does not read.
static std::vector<std::array<uint32_t,4>> beastRecords(const mod::discovery::Sampler& s,uint64_t manager,size_t n,std::vector<uint8_t>* kinds=nullptr){
    uint64_t slots=0;uint32_t count=0;if(!s.read(manager+ManagerCount,&count,4)||count!=n||!s.read(manager+ManagerSlots,&slots,8)||!slots)return {};
    std::vector<uint8_t> raw(n*RecordBytes);if(!s.read(slots,raw.data(),raw.size()))return {};
    std::vector<std::array<uint32_t,4>> v(n);if(kinds)kinds->assign(n,0);
    for(size_t i=0;i<n;++i){std::memcpy(v[i].data(),&raw[i*RecordBytes+RecordValue],16);const uint8_t k=raw[i*RecordBytes+RecordKind];if(kinds)(*kinds)[i]=k;if(k==0)v[i]={v[i][0]&0xff,0,0,0};else if(k==1)v[i]={v[i][0],0,0,0};else if(k==2)v[i][3]=0;}
    return v;}
static std::string beastValue(uint8_t kind,const std::array<uint32_t,4>& v){
    std::ostringstream o;o<<std::fixed<<std::setprecision(2);if(kind==0){o<<v[0];return o.str();}
    float f[4];std::memcpy(f,v.data(),16);const int n=kind==1?1:kind==2?3:4;for(int i=0;i<n;++i)o<<(i?",":"")<<f[i];return o.str();}
// The monster is still the one that was taken: the same actor under its id, and its animation manager is its own.
bool Runtime::beastThere(){
    if(!beast||!beast->ref.entity||!sampler)return false;
    auto& b=*beast;const auto a=anchorNow();if(!a.entity||a.entity!=b.world)return false;
    if(b.ref.actor&&mod::bossapi::catcherActor(*sampler,b.ref.id,b.ref.type)!=b.ref.actor)return false;
    uint64_t vt=0,owner=0;return sampler->read(b.manager,&vt,8)&&vt==animatorVtable&&sampler->read(b.manager+0x48,&owner,8)&&owner==b.ref.entity;}
std::optional<std::array<double,3>> Runtime::beastJoint(size_t j){
    namespace sm=mod::game::SkinnedModel;if(!beast||!sampler)return std::nullopt;
    uint64_t model=0,matrices=0;int32_t k=0;float m[16];const auto pose=mod::puppet::readEntityPose(*sampler,beast->ref.entity);if(!pose.available||!pose.coherent)return std::nullopt;
    if(!sampler->read(beast->ref.entity+mod::game::Entity::Model,&model,8)||!model||!sampler->read(model+sm::PoseIndex,&k,4)||k<0||k>1||!sampler->read(model+sm::Poses+sm::PoseBytes*uint64_t(k)+sm::PoseMatrices,&matrices,8)||!matrices||!sampler->read(matrices+sm::MatrixBytes*j,m,64))return std::nullopt;
    std::array<double,3> at=pose.position;for(size_t i=0;i<3;++i)for(size_t r=0;r<3;++r)at[i]+=double(m[12+r])*double(pose.rotation[3*r+i]);
    for(double v:at)if(!std::isfinite(v))return std::nullopt;return at;}
bool Runtime::beastPlace(const std::array<double,3>& at,double yaw){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
    auto& b=*beast;mod::bossapi::Transform t{};if(!sampler->read(b.ref.entity+mod::game::Entity::Position,t.position,24)||!sampler->read(b.ref.entity+mod::game::Entity::Rotation,t.basis,36))return false;
    const double cur=std::atan2(double(t.basis[3]),double(t.basis[4])),d=cur-yaw/Deg,c=std::cos(d),s=std::sin(d);   // clockwise from +y, as everywhere in the wild things
    for(int r=0;r<3;++r){const double x=t.basis[3*r],y=t.basis[3*r+1];t.basis[3*r]=float(x*c-y*s);t.basis[3*r+1]=float(x*s+y*c);}
    for(size_t i=0;i<3;++i){if(!std::isfinite(at[i]))return false;t.position[i]=at[i];}
    reinterpret_cast<void(*)(uint64_t,const mod::bossapi::Transform*)>(sampler->base+mod::bossapi::SetTransform)(b.ref.entity,&t);
    if(b.ref.actor)reinterpret_cast<void(*)(uint64_t,const mod::bossapi::Transform*)>(sampler->base+mod::btprobe::FnActorPlace)(b.ref.actor,&t);
    return true;
#else
    (void)at;(void)yaw;return false;
#endif
}
void Runtime::beastSet(size_t i,const std::array<float,4>& v){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
    auto& b=*beast;if(!b.settersTried){b.settersTried=true;b.setters=mod::animpose::settersOk(*sampler);if(!b.setters)note("BEAST its animations cannot be set in this build\n");}
    if(!b.setters||i>=b.kinds.size()||!mod::puppet::liveAnimationControl(*sampler,b.manager,int(i)))return;
    alignas(16) float a[4]{v[0],v[1],v[2],v[3]};const auto at=[&](uint64_t rva){return sampler->base+rva;};
    if(b.kinds[i]==0)reinterpret_cast<void(*)(uint64_t,int,bool)>(at(0x23971e0))(b.manager,int(i),a[0]!=0);
    else if(b.kinds[i]==1)reinterpret_cast<void(*)(uint64_t,int,float)>(at(0x2397220))(b.manager,int(i),a[0]);
    else if(b.kinds[i]==2)reinterpret_cast<void(*)(uint64_t,int,const float*)>(at(0x2397260))(b.manager,int(i),a);
    else if(b.kinds[i]==3)reinterpret_cast<void(*)(uint64_t,int,const float*)>(at(0x23972c0))(b.manager,int(i),a);
#else
    (void)i;(void)v;
#endif
}
bool Runtime::beastMind(bool awake){
    auto& b=*beast;if(!b.tried){b.tried=true;try{const auto a=mod::mulegoal::nativeAware(*sampler);b.sleep=a.sleep;b.wake=a.wake;}catch(const std::exception& e){b.why=e.what();}}
    const auto ai=mod::btprobe::aiOfEntity(*sampler,sampler->base,b.ref.entity);if(!ai.why.empty()||!ai.ai||!ai.sleep){b.why=ai.why.empty()?"its mind does not read":ai.why;return false;}
    if(awake){if(*ai.sleep!=0&&b.wake)b.wake(*ai.ai);b.slept=false;return true;}
    if(*ai.sleep==0&&b.sleep)b.sleep(*ai.ai);b.slept=true;return true;}
bool Runtime::beastLeads() const {return beast&&beast->leads;}
// He leads it from now on: its mind sleeps, his controls are the monster's, and the camera follows it. False with a reason.
bool Runtime::beastLead(std::string& why){
    if(!beast||!beastThere()){why="there is no monster";return false;}
    auto& b=*beast;if(b.leads)return true;if(!b.nature){why="nobody can lead that kind";return false;}
    if(!flycamReady()){why="the camera is not ready";return false;}
    const auto p=mod::puppet::readEntityPose(*sampler,b.ref.entity);if(!p.available||!p.coherent){why="its place does not read";return false;}
    if(!beastMind(false)){why=b.why;return false;}
    const double yaw=std::atan2(double(p.rotation[3]),double(p.rotation[4]))*Deg;b.led.begin(*b.nature,p.position,yaw);b.far=b.nature->far;
    mod::flycam::View v;v.at=p.position;v.at[2]+=b.nature->eye;v.pitch=.18;v.yaw=yaw/Deg;   // turned to where it looks once the camera is there
    if(!flycamStart(v,why))return false;
    if(!flyLock.take&&sampler)flyLock=mod::dialog::nativeLock(*sampler,0x4d464c59);
    b.locked=flyLock.take&&flyLock.take();b.leads=true;note((std::string("BEAST led: ")+b.nature->kind+(b.locked?"":" (the controls could not be locked)")+"\n").c_str());return true;}
void Runtime::beastLeave(const char* why){
    if(!beast||!beast->leads)return;auto& b=*beast;b.leads=false;
    for(auto& t:b.tells)beastSet(t.control,{});
    if(b.locked&&flyLock.give)flyLock.give();b.locked=false;
    if(flycamCamera&&flycamCamera->held())flycamStop(why);
    note((std::string("BEAST no longer led: ")+why+"\n").c_str());}
// Before the camera's own frame: his look turns it, and it stays behind the monster, on this side of a wall.
void Runtime::beastCamera(double dt){
    auto& b=*beast;mod::flycam::Input in;if(flycamInput.poll){const auto s=flycamInput.poll();in.mouseDx=s.mouseDx;in.mouseDy=s.mouseDy;}
    const auto pad=flyPad();auto stick=[](int16_t v){const double x=v/32767.0,d=.18;return std::fabs(x)<d?0.:(x>0?x-d:x+d)/(1-d);};
    in.mouseDx+=int32_t(stick(pad.rx)*2.2*std::min(dt,mod::flycam::MaxStep)/mod::flycam::MouseRadians);in.mouseDy-=int32_t(stick(pad.ry)*2.2*std::min(dt,mod::flycam::MaxStep)/mod::flycam::MouseRadians);
    flycamView=mod::flycam::step(flycamView,in,dt);
    auto focus=b.led.at();focus[2]+=b.nature->eye;const auto look=mod::flycam::forward(flycamView);
    flycamView.at=mod::beast::eye(focus,look,b.far,[this](const mod::beast::Vec3& from,const mod::beast::Vec3& to){
        const double all=std::sqrt(std::pow(to[0]-from[0],2)+std::pow(to[1]-from[1],2)+std::pow(to[2]-from[2],2));const auto ray=rays();if(!ray)return all;
        const auto h=ray(from,to,mod::groundz::WalkLayer);if(!h)return all;double least=all;for(auto& q:*h)least=std::min(least,std::sqrt(std::pow(q.at[0]-from[0],2)+std::pow(q.at[1]-from[1],2)+std::pow(q.at[2]-from[2],2)));return least;});
    if(const auto t=mod::flycam::transform(flycamView))flycamCamera->write(*t);}
// One frame of a monster that is led: his stick, its step, its body and its animations.
void Runtime::beastStep(double dt,uint64_t now){
    auto& b=*beast;if(!flycamCamera||!flycamCamera->held()){beastLeave("the camera was taken");return;}
    mod::beast::In in;const auto f=mod::flycam::forward(flycamView);in.look=std::atan2(f[0],f[1])*Deg;
    if(!chatTyping.load()&&!statusOpen&&!listKey.load()){
        uint8_t mouse=0;const auto pad=flyPad(&mouse);auto stick=[](int16_t v){const double x=v/32767.0,d=.2;return std::fabs(x)<d?0.:(x>0?x-d:x+d)/(1-d);};auto key=[](unsigned vk){return rawKeyDown(vk)?1.:0.;};
        in.forward=std::clamp(key('W')-key('S')+stick(pad.ly),-1.,1.);in.right=std::clamp(key('D')-key('A')+stick(pad.lx),-1.,1.);
        in.up=std::clamp(key(0x20)-key('C')+((pad.buttons&0x4000)?1.:0.)-((pad.buttons&0x2000)?1.:0.),-1.,1.);   // Space and C, X and B
        in.fast=rawKeyDown(0x10)||(pad.buttons&0x40);in.strike=rawKeyDown(1)||(mouse&1)||pad.rightTrigger>120;}
    b.out=b.led.step(dt,in,[this](double x,double y,double z)->std::optional<double>{const auto g=groundUnder(x,y,z+4);if(g.found)return double(g.z);return std::nullopt;});
    if(!beastPlace(b.out.at,b.out.yaw)){beastLeave("it cannot be moved");return;}
    for(auto& t:b.tells)beastSet(t.control,{told(t.says,b.out)*t.k});
    if(b.out.began)note("BEAST strikes\n");
    if(now<b.watchUntil&&now>=b.toldAt+500){b.toldAt=now;std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"BEAST led at "<<b.out.at[0]<<" "<<b.out.at[1]<<" "<<b.out.at[2]<<" yaw "<<b.out.yaw<<" speed "<<b.out.speed<<" off "<<b.out.off<<" high "<<b.led.high()<<" stick "<<in.forward<<" "<<in.right<<" "<<in.up<<"\n";note(o.str().c_str());}
}
void Runtime::beastDrop(const char* why){
    if(!beast)return;auto& b=*beast;const bool there=beastThere();beastLeave(why);
    if(b.held&&passengerApi.release){const auto j=there&&b.seat>=0?beastJoint(size_t(b.seat)):std::nullopt;if(j&&passengerApi.move){const auto g=groundUnder((*j)[0],(*j)[1],(*j)[2]);const auto p=mod::puppet::readEntityPose(*sampler,b.rider);if(p.available&&g.found){auto t=mod::puppet::transform(p);t.position={(*j)[0],(*j)[1],double(g.z)};passengerApi.move(b.rider,t);}}passengerApi.release(b.rider);}
    if(there&&b.slept)beastMind(true);
    if(b.ref.entity)note((std::string("BEAST let go: ")+why+"\n").c_str());beast.reset();}
void Runtime::beastFrame(uint64_t now){
    if(!beast||!sampler)return;auto& b=*beast;const uint64_t us=mod::nowUs();const double dt=b.frameAt&&us>b.frameAt?std::min(.1,double(us-b.frameAt)/1e6):0;b.frameAt=us;
    if(!b.ref.entity)return;
    if(!beastThere()){note("BEAST it is gone\n");if(b.held&&passengerApi.release&&anchorNow().entity==b.rider)passengerApi.release(b.rider);beast.reset();return;}
    if(b.leads){beastStep(dt,now);if(!beast)return;}
    else if(now<b.goUntil&&b.slept){
        if(!b.going){const auto p=mod::puppet::readEntityPose(*sampler,b.ref.entity);if(p.available&&p.coherent){b.at=p.position;b.yaw=std::atan2(double(p.rotation[3]),double(p.rotation[4]))*Deg;b.going=true;}}
        if(b.going){b.yaw+=b.turn*dt;b.at[0]+=std::sin(b.yaw/Deg)*b.speed*dt;b.at[1]+=std::cos(b.yaw/Deg)*b.speed*dt;const auto g=groundUnder(b.at[0],b.at[1],b.at[2]+6);if(g.found&&std::fabs(g.z-b.at[2])<12)b.at[2]+=(g.z-b.at[2])*std::min(1.,dt*6);beastPlace(b.at,b.yaw);}}
    else b.going=false;
    for(auto i=b.press.begin();i!=b.press.end();){if(now>=i->second.until){beastSet(i->first,{});i=b.press.erase(i);}else{beastSet(i->first,i->second.v);++i;}}
    if(b.seat>=0&&passengerReady()&&passengerApi.move)if(auto j=beastJoint(size_t(b.seat))){const auto p=mod::puppet::readEntityPose(*sampler,b.ref.entity);mod::puppet::Transform t;t.position=*j;t.position[2]+=b.seatUp;t.rotation=p.rotation;const auto me=anchorNow().entity;
        if(!b.held||(passengerApi.state&&!passengerApi.state(me)))b.held=passengerApi.hold(me,t);else passengerApi.move(me,t);b.rider=me;}
    if(now<b.watchUntil&&now>=b.watchedAt+150){b.watchedAt=now;const auto p=mod::puppet::readEntityPose(*sampler,b.ref.entity);const auto v=beastRecords(*sampler,b.manager,b.names.size());
        std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"BEAST at "<<p.position[0]<<" "<<p.position[1]<<" "<<p.position[2]<<" yaw "<<std::setprecision(1)<<std::atan2(double(p.rotation[3]),double(p.rotation[4]))*Deg;
        if(!v.empty())for(size_t i=0;i<v.size();++i)if(b.last.size()!=v.size()||v[i]!=b.last[i])o<<" "<<b.names[i]<<"="<<beastValue(b.kinds[i],v[i]);
        if(!v.empty())b.last=v;note((o.str()+"\n").c_str());}
}
// The lab: `puppet.wild beast ...`.
bool Runtime::beastLine(const std::vector<std::string>& v,std::ostringstream& o,uint64_t now){
    const std::string what=v.size()>1?v[1]:"list";auto num=[&](size_t i,double d){return i<v.size()?std::atof(v[i].c_str()):d;};
    const auto me=anchorNow();o<<"beast "<<what;
    if(what=="list"||what=="take"){
        auto all=mod::btprobe::enumerate(*sampler,sampler->base,[this](uint32_t id,uint8_t type){return mod::bossapi::catcherActor(*sampler,id,type);});
        std::vector<std::pair<double,mod::btprobe::Ref>> near;for(auto& r:all)if(r.entity)if(const auto at=mod::btprobe::placeOf(*sampler,r);at&&me.pose.available)near.push_back({std::hypot((*at)[0]-me.pose.position[0],(*at)[1]-me.pose.position[1]),r});
        std::sort(near.begin(),near.end(),[](auto& a,auto& b){return a.first<b.first;});
        for(auto& [m,r]:near)if(m<400)o<<" | "<<mod::btprobe::kindName(r.kind)<<" type "<<int(r.type)<<" id "<<std::hex<<r.id<<" entity "<<r.entity<<" actor "<<r.actor<<std::dec<<" "<<int(m)<<" m";
        if(what=="list")return true;
        const mod::btprobe::Ref* one=nullptr;for(auto& [m,r]:near)if(!one&&r.kind==mod::btprobe::Kind::Catcher&&(v.size()<3||int(r.type)==int(num(2,3))))one=&r;
        if(!one){o<<" | none of that kind";return true;}
        beastDrop("another one");beast=std::make_shared<Beast>();auto& b=*beast;b.ref=*one;b.world=me.entity;
        const auto m=mod::btprobe::animationManagerOf(*sampler,sampler->base,b.ref.entity);if(!m){o<<" | no animation manager";beast.reset();return true;}
        b.manager=m->first;const auto r=beastRecords(*sampler,b.manager,m->second,&b.kinds);uint64_t slots=0;sampler->read(b.manager+ManagerSlots,&slots,8);b.names.resize(m->second);
        for(size_t i=0;i<b.names.size();++i){uint64_t n=0;char t[48]{};if(sampler->read(slots+RecordBytes*i,&n,8)&&n&&sampler->read(n,t,sizeof t-1))b.names[i]=t;}
        b.nature=mod::beast::of(b.ref.type);for(auto& t:TellTable)if(t.type==b.ref.type)for(size_t i=0;i<b.names.size();++i)if(b.names[i]==t.control)b.tells.push_back({i,t.says,t.k});
        b.last=r;o<<" | taken, "<<b.names.size()<<" controls";for(size_t i=0;i<b.names.size()&&i<r.size();++i)o<<" "<<b.names[i]<<"/"<<int(b.kinds[i])<<"="<<beastValue(b.kinds[i],r[i]);
        const auto check=b.ref.actor?mod::btprobe::placeCheck(*sampler,sampler->base,b.ref.actor):std::string("no actor");o<<" | place "<<(check.empty()?"ok":check);return true;}
    if(!beast||!beast->ref.entity){o<<" | none taken";return true;}
    auto& b=*beast;
    if(what=="sleep"||what=="wake")o<<(beastMind(what=="wake")?" done":" not: "+b.why);
    else if(what=="set"&&v.size()>3){size_t i=0;while(i<b.names.size()&&b.names[i]!=v[2])++i;if(i==b.names.size())o<<" | no control "<<v[2];else{Beast::Press p;std::istringstream in(v[3]);std::string s;for(size_t k=0;k<4&&std::getline(in,s,',');++k)p.v[k]=float(std::atof(s.c_str()));p.until=now+uint64_t(num(4,1000));b.press[i]=p;o<<" "<<v[2]<<" = "<<v[3];}}
    else if(what=="go"){b.speed=num(2,3);b.turn=num(3,0);b.goUntil=now+uint64_t(num(4,3000));o<<" speed "<<b.speed;}
    else if(what=="watch"){b.watchUntil=now+uint64_t(num(2,10000));b.last.clear();}
    else if(what=="joints"){if(const auto r=mod::chargear::readModel(*sampler,b.ref.entity)){b.joints=r->joints;const auto p=mod::puppet::readEntityPose(*sampler,b.ref.entity);for(size_t j=0;j<b.joints.size();++j)if(const auto at=beastJoint(j)){o<<std::setprecision(1)<<" "<<j<<"="<<b.joints[j]<<"@"<<(*at)[0]-p.position[0]<<","<<(*at)[1]-p.position[1]<<","<<(*at)[2]-p.position[2];}}else o<<" | no model";}
    else if(what=="seat"){b.seat=int(num(2,0));b.seatUp=num(3,0);o<<" on joint "<<b.seat;}
    else if(what=="lead"){std::string why;if(beastLead(why))o<<" done";else o<<" not: "<<why;}
    else if(what=="far"){b.far=num(2,30);o<<" "<<b.far;}
    else if(what=="leave")beastLeave("the lab");
    else if(what=="tell"&&v.size()>3){static const std::map<std::string,Says> all{{"goes",Says::Goes},{"speed",Says::Speed},{"off",Says::Off},{"turned",Says::Turned},{"flies",Says::Flies},{"strikes",Says::Strikes},{"always",Says::Always}};   // NAME WHAT [K]: another control that follows what it does
        size_t i=0;while(i<b.names.size()&&b.names[i]!=v[2])++i;const auto q=all.find(v[3]);if(i==b.names.size()||q==all.end())o<<" | no such control or word";else{b.tells.erase(std::remove_if(b.tells.begin(),b.tells.end(),[&](auto& t){return t.control==i;}),b.tells.end());b.tells.push_back({i,q->second,float(num(4,1))});o<<" "<<v[2]<<" "<<v[3]<<" "<<num(4,1);}}
    else if(what=="notell"){for(auto& t:b.tells)beastSet(t.control,{});b.tells.clear();}
    else if(what=="off")beastDrop("the lab");
    else o<<" | unknown";
    return true;}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
