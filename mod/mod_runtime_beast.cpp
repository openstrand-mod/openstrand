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
#include "enemy_poses.h"
#include "enemyanim.h"
#include "gamelayout.h"
#include "mule_goal.h"
#include "runtime_enemyanim.h"
#include "runtime_spawners.h"
#include "trapsteer.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <set>
#include <sstream>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
constexpr double Deg=57.29577951308232;
constexpr uint8_t BeastBlock=7;                       // in an animation sample (runtime.h AnimBlock goes to 6): u8 strikes, u8 type, 3 x i32 centimetres where the last one landed
constexpr uint8_t Hurts=0x80,Striking=0x40,TypeBits=0x0f;constexpr int BlowShift=4;   // with the type: its strikes cost blood (one player is the monster); one is under way; and which the last one was (two bits, beast.h Quick)
constexpr double HurtPart=.38;                        // of all his blood, for who is under its foot
constexpr uint8_t SaddleKind=1;                       // the pose of who sits on its back: the trike's passenger (passenger.h pose)
constexpr double NearM=6.5;                           // the camera behind him who rides, at its nearest
constexpr uint64_t LedStaleMs=1500;                   // not heard of for so long: nobody leads it
constexpr uint64_t BothMs=2000,ShockEveryMs=1200;     // two who climbed on it together have found out by then; none of them strikes more often
constexpr double RideReach=45;                        // who rides along is on the one so near to where he says he is
constexpr uint64_t RecordBytes=48,RecordKind=0xd,RecordValue=0x20,ManagerCount=0x50,ManagerSlots=0x58;
// Which controls of its animations say what it does, as its own mind sets them (game_offsets.md "A monster that is led").
enum class Says : uint8_t { Goes, Speed, Pace, Off, Turned, Spins, Flies, Strikes, Always, Never };   // Never: not even when he gets off
struct Tells { uint8_t type;const char* control;Says says;float k,least; };   // that number times k, no less than `least`
constexpr float Any=-1e9f;
constexpr Tells TellTable[]={
    // Its legs go 1.7 m/s as they are made; Speed_Rate is how much quicker they go.
    {mod::beast::Titan,"Move",Says::Goes,1,Any},{mod::beast::Titan,"Speed_Rate",Says::Pace,1/1.7f,.6f},{mod::beast::Titan,"Turn",Says::Spins,1,Any},{mod::beast::Titan,"Turn_Angle",Says::Off,1,Any},{mod::beast::Titan,"Delta_Turn_Angle",Says::Turned,1,Any},
    // It swims on where it is: standing still it would hang there like a picture of itself.
    {mod::beast::Whale,"Speed",Says::Speed,1,9},{mod::beast::Whale,"Delta_Turn_Angle",Says::Turned,1,Any},
    // Until this is off it waits under the ground, standing on its tail; then it leaps out.
    {mod::beast::Whale,"Appear_Wait",Says::Never,1,Any},{mod::beast::Whale,"Wait",Says::Never,1,Any},
    {mod::beast::Quad,"Move",Says::Goes,1,Any},{mod::beast::Quad,"Speed",Says::Speed,1,.5f},{mod::beast::Quad,"Delta_Turn_Angle",Says::Turned,1,Any},
    {mod::beast::Octopus,"Move",Says::Goes,1,Any},{mod::beast::Octopus,"Speed",Says::Speed,1,0},
    {mod::beast::Ghost,"Move",Says::Goes,1,Any},{mod::beast::Ghost,"Speed",Says::Speed,1,0},
};
float told(Says says,float k,float least,const mod::beast::Out& o){
    float v=0;switch(says){case Says::Goes:v=o.goes?1:0;break;case Says::Speed:v=float(o.speed);break;case Says::Pace:if(!o.goes)return 1;v=float(o.speed);break;case Says::Off:v=float(o.off);break;case Says::Turned:v=float(o.turned);break;
        case Says::Spins:v=o.spins?1:0;break;case Says::Flies:v=o.flying?1:0;break;case Says::Strikes:v=o.strikes?1:0;break;case Says::Always:v=1;break;case Says::Never:break;}
    return std::max(v*k,least);}
// Where its rider sits: a joint of it by its name, so high over it and so far behind it.
struct Seats { uint8_t type;const char* joint;double up,back; };
constexpr Seats SeatTable[]={{mod::beast::Octopus,"JNT_C_B_004_Spine",1.2,0},{mod::beast::Quad,"JNT_C_B_004_Spine",1,0},{mod::beast::Whale,"JNT_C_B_001_Mouth",1.5,0},{mod::beast::Titan,"JNT_L_B_001_Arm",2.2,0}};   // between its tentacles; before its mask; on its shoulder
constexpr uint64_t StrandsRest=0x118;                 // DSCatcherTitanTentacleComponent: a byte that has its strands let go and hang, for one frame (0x2a44c70)
}
struct Runtime::Afloat { bool flew=false;uint64_t at=0,component=0; };                 // of a whale: what it was told last
struct Runtime::Saddle { int joint=-1;double up=0,back=0; };                            // where its rider sits: the joint, and how far over and behind it
struct Runtime::Beast {
    mod::btprobe::Ref ref;uint64_t manager=0,world=0;std::vector<std::string> names;std::vector<uint8_t> kinds;std::vector<std::string> joints;
    struct Press { std::array<float,4> v{};uint64_t until=0; };std::map<size_t,Press> press;
    std::function<void(uint64_t)> sleep,wake;bool slept=false,tried=false;std::string why;
    uint64_t watchUntil=0,watchedAt=0,checkedAt=0,frameAt=0;std::vector<std::array<uint32_t,4>> last;std::array<double,3> lastAt{};
    std::vector<std::array<uint32_t,4>> first;          // its controls as they were when it was taken: they get those back
    double speed=0,turn=0,yaw=0;uint64_t goUntil=0;std::array<double,3> at{};bool going=false;
    double zoom=1,zoomTo=1;bool pressedStick=false;     // the camera: 0 right behind him, 1 the whole monster
    Saddle seat;uint64_t strands=0;bool held=false;uint64_t rider=0;
    // Somebody leads it: his stick, his camera behind it, and the controls its animations go by.
    const mod::beast::Nature* nature=nullptr;mod::beast::Led led;mod::beast::Out out;bool leads=false,along=false,locked=false,sits=false;double far=0;   // along: somebody else leads it, and he sits behind them
    struct Tell { size_t control=0;Says says=Says::Goes;float k=1,least=Any; };std::vector<Tell> tells;uint64_t toldAt=0;
    std::set<size_t> pressed;int lab=-1;                // by the strike under way; lab: one that is asked for by a line
    int trace=-1;std::string traced;uint64_t tracedAt=0;   // the lab: how high that joint of it is, for five seconds from a strike's start
    // The job's: its key for the others' games (trapsteer.h; 0 the lab's), whether he is it or rides on it, and what they are told.
    uint64_t key=0;bool boss=false;unsigned place=0;Afloat afloat;mod::enemyanim::Gather gather;uint8_t strikes=0;int blow=0;std::optional<std::array<double,3>> aim;std::array<double,3> struck{};uint64_t ledAt=0,trodAt=0;std::map<uint64_t,uint64_t> trod;   // trod: who it knocked out, and when
};
// The monsters of the job that somebody may lead, and those that others lead now.
struct Runtime::BeastPack {
    struct Free { uint64_t key=0;mod::btprobe::Ref ref;bool boss=false;std::array<double,3> at{}; };std::vector<Free> all;uint64_t at=0,world=0;   // world: whose porter they were listed beside
    std::vector<mod::bossapi::CatcherSeen> seen;     // whom the game has in this frame
    // One that nobody leads stands where the job has it, or where it was left: in every game the same place.
    struct Rest { uint64_t entity=0,frameAt=0,strands=0;std::array<double,3> at{};double yaw=0;BeastControls c;bool down=false;Afloat afloat;Saddle saddle; };std::map<uint64_t,Rest> rests;
    struct Other { AnimHeard h;int strikes=-1;AnimBind b;uint64_t entity=0,strands=0,strikeAt=0,since=0,shockAt=0;bool reaches=false,striking=false;Afloat afloat;int blow=0;std::array<double,3> struck{}; };std::map<uint64_t,Other> others;   // reaches: the titan's strands may take hold of him now
    // A rock of the titan: in its hand from the start of a throw, then on its way, then where it fell for a while.
    struct Rock { uint64_t at=0,entity=0;const mod::beast::Blow* blow=nullptr;std::array<double,3> from{},to{}; };std::map<uint64_t,Rock> rocks;
    const Free* near=nullptr;bool led=false;double metres=0;   // near: the one he stands before; led: somebody has it already
    mod::marker::KeyEdge edge;std::string refused;
    const Free* of(uint64_t key) const {for(auto& f:all)if(f.key==key)return &f;return nullptr;}
};
// The list is a quarter of a second old, and a world can end in between: before anything of one is written, it is still this world's, the game has its actor
// under its number, and its animations are its own.
bool Runtime::beastAlive(uint64_t key){
    const auto* f=beastPack?beastPack->of(key):nullptr;const auto a=anchorNow();if(!f||!f->ref.entity||!a.entity||a.entity!=beastPack->world)return false;
    if(!f->ref.actor||mod::bossapi::actorIn(beastPack->seen,f->ref.id,f->ref.type)!=f->ref.actor)return false;
    const auto r=beastPack->rests.find(key);if(r==beastPack->rests.end()||r->second.entity!=f->ref.entity)return false;
    uint64_t vt=0,owner=0;const uint64_t m=r->second.c.manager;return !m||(sampler->read(m,&vt,8)&&vt==animatorVtable&&sampler->read(m+mod::game::EntityComponent::Owner,&owner,8)&&owner==f->ref.entity);}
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
// What its animations can be told: every control's name and kind, what each says now, and those that follow what it does (TellTable).
bool Runtime::beastControls(uint64_t entity,uint8_t type,BeastControls& c){
    const auto m=mod::btprobe::animationManagerOf(*sampler,sampler->base,entity);if(!m)return false;
    c=BeastControls();c.manager=m->first;c.first=beastRecords(*sampler,c.manager,m->second,&c.kinds);if(c.first.empty())return false;
    uint64_t slots=0;sampler->read(c.manager+ManagerSlots,&slots,8);c.names.resize(m->second);
    for(size_t i=0;i<c.names.size();++i){uint64_t n=0;char t[48]{};if(sampler->read(slots+RecordBytes*i,&n,8)&&n&&sampler->read(n,t,sizeof t-1))c.names[i]=t;}
    for(size_t q=0;q<std::size(TellTable);++q)if(TellTable[q].type==type)for(size_t i=0;i<c.names.size();++i)if(c.names[i]==TellTable[q].control)c.tells.push_back({i,q});
    return true;}
// The titan's strands reach for whoever is near by themselves, asleep or not. Here they hang still: those of one that is ridden, or waits for its rider.
void Runtime::beastStrands(uint64_t entity,uint64_t& strands){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
    namespace ba=mod::bossapi;constexpr uint64_t Tries=600;                            // below that: frames in which it had none yet, looked at now and then
    if(strands==Tries||(strands&&strands<Tries&&++strands%60))return;
    uint64_t owner=0;if(strands>Tries&&(!sampler->read(strands+mod::game::EntityComponent::Owner,&owner,8)||owner!=entity))strands=0;
    if(strands<=Tries){std::string why;const uint64_t c=ba::componentOf(*sampler,entity,ba::TitanStrandsType,why);if(!c){strands=std::max<uint64_t>(strands,1);return;}strands=c;}
    *reinterpret_cast<volatile uint8_t*>(strands+StrandsRest)=1;
#else
    (void)entity;(void)strands;
#endif
}
// The monster is still the one that was taken: the same actor under its id, and its animation manager is its own.
bool Runtime::beastThere(){
    if(!beast||!beast->ref.entity||!sampler)return false;
    auto& b=*beast;const auto a=anchorNow();if(!a.entity||a.entity!=b.world)return false;
    if(b.ref.actor&&(b.key&&beastPack?mod::bossapi::actorIn(beastPack->seen,b.ref.id,b.ref.type):mod::bossapi::catcherActor(*sampler,b.ref.id,b.ref.type))!=b.ref.actor)return false;
    uint64_t vt=0,owner=0;return sampler->read(b.manager,&vt,8)&&vt==animatorVtable&&sampler->read(b.manager+mod::game::EntityComponent::Owner,&owner,8)&&owner==b.ref.entity;}
std::optional<std::array<double,3>> Runtime::beastJoint(size_t j){return beast?beastJointOf(beast->ref.entity,j):std::nullopt;}
std::optional<std::array<double,3>> Runtime::beastJointOf(uint64_t entity,size_t j){
    namespace sm=mod::game::SkinnedModel;if(!entity||!sampler)return std::nullopt;
    uint64_t model=0,matrices=0;int32_t k=0;float m[16];const auto pose=mod::puppet::readEntityPose(*sampler,entity);if(!pose.available||!pose.coherent)return std::nullopt;
    if(!sampler->read(entity+mod::game::Entity::Model,&model,8)||!model||!sampler->read(model+sm::PoseIndex,&k,4)||k<0||k>1||!sampler->read(model+sm::Poses+sm::PoseBytes*uint64_t(k)+sm::PoseMatrices,&matrices,8)||!matrices||!sampler->read(matrices+sm::MatrixBytes*j,m,64))return std::nullopt;
    std::array<double,3> at=pose.position;for(size_t i=0;i<3;++i)for(size_t r=0;r<3;++r)at[i]+=double(m[12+r])*double(pose.rotation[3*r+i]);
    for(double v:at)if(!std::isfinite(v))return std::nullopt;return at;}
bool Runtime::beastPlace(const std::array<double,3>& at,double yaw){return beastPut(beast->ref.entity,beast->ref.actor,at,yaw);}
bool Runtime::beastPut(uint64_t entity,uint64_t actor,const std::array<double,3>& at,double yaw){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
    mod::bossapi::Transform t{};if(!sampler->read(entity+mod::game::Entity::Position,t.position,24)||!sampler->read(entity+mod::game::Entity::Rotation,t.basis,36))return false;
    const double cur=std::atan2(double(t.basis[3]),double(t.basis[4])),d=cur-yaw/Deg,c=std::cos(d),s=std::sin(d);   // clockwise from +y, as everywhere in the wild things
    for(int r=0;r<3;++r){const double x=t.basis[3*r],y=t.basis[3*r+1];t.basis[3*r]=float(x*c-y*s);t.basis[3*r+1]=float(x*s+y*c);}
    for(size_t i=0;i<3;++i){if(!std::isfinite(at[i]))return false;t.position[i]=at[i];}
    reinterpret_cast<void(*)(uint64_t,const mod::bossapi::Transform*)>(sampler->base+mod::bossapi::SetTransform)(entity,&t);
    if(actor)reinterpret_cast<void(*)(uint64_t,const mod::bossapi::Transform*)>(sampler->base+mod::btprobe::FnActorPlace)(actor,&t);
    return true;
#else
    (void)entity;(void)actor;(void)at;(void)yaw;return false;
#endif
}
void Runtime::beastSet(size_t i,const std::array<float,4>& v){if(i<beast->kinds.size())beastWrite(beast->manager,i,beast->kinds[i],v);}
// One of its controls as it was before anybody touched it.
void Runtime::beastReset(size_t i){auto& b=*beast;std::array<float,4> v{};if(i<b.first.size()){if(b.kinds[i]==0)v[0]=b.first[i][0]&0xff?1.f:0.f;else std::memcpy(v.data(),b.first[i].data(),16);}for(auto& x:v)if(!std::isfinite(x)||std::fabs(x)>1e6f)x=0;beastSet(i,v);}
void Runtime::beastWrite(uint64_t manager,size_t i,uint8_t kind,const std::array<float,4>& v){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
    static const bool can=mod::animpose::settersOk(*sampler);if(!can){noteLimited("beast-setters",600000,"BEAST its animations cannot be set in this build");return;}
    if(!mod::puppet::liveAnimationControl(*sampler,manager,int(i)))return;
    alignas(16) float a[4]{v[0],v[1],v[2],v[3]};const auto at=[&](uint64_t rva){return sampler->base+rva;};
    if(kind==0)reinterpret_cast<void(*)(uint64_t,int,bool)>(at(mod::game::AnimationVariables::SetBool))(manager,int(i),a[0]!=0);
    else if(kind==1)reinterpret_cast<void(*)(uint64_t,int,float)>(at(mod::game::AnimationVariables::SetFloat))(manager,int(i),a[0]);
    else if(kind==2)reinterpret_cast<void(*)(uint64_t,int,const float*)>(at(mod::game::AnimationVariables::SetVec3))(manager,int(i),a);
    else if(kind==3)reinterpret_cast<void(*)(uint64_t,int,const float*)>(at(mod::game::AnimationVariables::SetVec4))(manager,int(i),a);
#else
    (void)manager;(void)i;(void)kind;(void)v;
#endif
}
bool Runtime::beastMind(bool awake){
    auto& b=*beast;if(!b.tried){b.tried=true;try{const auto a=mod::mulegoal::nativeAware(*sampler);b.sleep=a.sleep;b.wake=a.wake;}catch(const std::exception& e){b.why=e.what();}}
    const auto ai=mod::btprobe::aiOfEntity(*sampler,sampler->base,b.ref.entity);if(!ai.why.empty()||!ai.ai||!ai.sleep){b.why=ai.why.empty()?"its mind does not read":ai.why;return false;}
    if(awake){if(*ai.sleep!=0&&b.wake)b.wake(*ai.ai);b.slept=false;return true;}
    if(*ai.sleep==0&&b.sleep)b.sleep(*ai.ai);b.slept=true;return true;}
// What ends it whatever it does: nullptr while he may stay on it.
const char* Runtime::beastNo(){
    using W=mod::spectate::PushedCamera::Where;
    if(!flycamCamera||!flycamCamera->held())return "the camera was taken";
    if(const auto w=flycamCamera->where();w==W::Gone||w==W::Covered){flycamStop(w==W::Gone?"the camera left the stack":"the game pushed its own camera over it");return "the camera was taken";}
    if(inEvent||(cache.local.flags&(ds::PrivateRoom|ds::Down|ds::Caught)))return "he is somewhere else";
    return nullptr;}
bool Runtime::beastLeads() const {return beast&&beast->leads;}
bool Runtime::beastSits() const {return beast&&(beast->leads||beast->along);}
// He leads it from now on: its mind sleeps, his controls are the monster's, and the camera follows it. False with a reason.
bool Runtime::beastLead(std::string& why,bool along){
    if(!beast||!beastThere()){why="there is no monster";return false;}
    auto& b=*beast;if(b.leads||(along&&b.along))return true;if(!b.nature){why="nobody can lead that kind";return false;}
    if(!flycamReady()){why="the camera is not ready";return false;}
    const auto p=mod::puppet::readEntityPose(*sampler,b.ref.entity);if(!p.available||!p.coherent){why="its place does not read";return false;}
    if(!along&&!beastMind(false)){why=b.why;return false;}
    const double yaw=std::atan2(double(p.rotation[3]),double(p.rotation[4]))*Deg;double high=0;if(b.nature->flies)if(const auto g=groundUnder(p.position[0],p.position[1],p.position[2]+4);g.found)high=std::max(0.,p.position[2]-double(g.z));
    b.led.begin(*b.nature,p.position,yaw,high);b.far=b.nature->far;if(!b.along){b.zoom=1;b.zoomTo=b.boss?1:.6;}
    mod::flycam::View v;v.at=p.position;v.at[2]+=b.nature->eye;v.pitch=.18;v.yaw=yaw/Deg;   // turned to where it looks once the camera is there
    if(!b.along){   // from behind somebody else to the front: the camera is there already
        if(!flycamStart(v,why))return false;
        if(!flyLock.take&&sampler)flyLock=mod::dialog::nativeLock(*sampler,0x4d464c59);
        b.locked=flyLock.take&&flyLock.take();}
    wildReady();   // nothing hurts him up there (wildStep)
    b.leads=!along;b.along=along;if(!along)b.ledAt=mod::nowMs();note((std::string(along?"BEAST rides along: ":"BEAST led: ")+b.nature->kind+(b.locked?"":" (the controls could not be locked)")+"\n").c_str());return true;}
void Runtime::beastLeave(const char* why){
    if(!beastSits())return;auto& b=*beast;if(b.leads&&beastThere()){for(auto& t:b.tells)if(t.says!=Says::Never)beastReset(t.control);for(auto i:b.pressed)beastReset(i);}
    b.pressed.clear();
    b.leads=b.along=false;
    if(b.locked&&flyLock.give)flyLock.give();b.locked=false;
    if(flycamCamera&&flycamCamera->held())flycamStop(why);
    note((std::string("BEAST no longer led: ")+why+"\n").c_str());}
// Before the camera's own frame: his look turns it, and it stays behind the monster, on this side of a wall.
void Runtime::beastCamera(double dt){
    auto& b=*beast;mod::flycam::Input in;int wheel=0;if(flycamInput.poll){const auto s=flycamInput.poll();in.mouseDx=s.mouseDx;in.mouseDy=s.mouseDy;wheel=s.wheel;}
    const auto pad=flyPad();auto stick=[](int16_t v){const double x=v/32767.0,d=.18;return std::fabs(x)<d?0.:(x>0?x-d:x+d)/(1-d);};
    // The wheel, or the right stick pressed: from right behind him to all of the monster.
    const bool press=(pad.buttons&0x80)!=0;if(press&&!b.pressedStick)b.zoomTo=b.zoomTo>.75?(b.boss?.45:0):b.zoomTo>.3?1:.55;b.pressedStick=press;
    b.zoomTo=std::clamp(b.zoomTo-wheel*.12,b.boss?.35:0.,1.);b.zoom+=(b.zoomTo-b.zoom)*(1-std::exp(-std::clamp(dt,0.,.1)*6));
    in.mouseDx+=int32_t(stick(pad.rx)*2.2*std::min(dt,mod::flycam::MaxStep)/mod::flycam::MouseRadians);in.mouseDy-=int32_t(stick(pad.ry)*2.2*std::min(dt,mod::flycam::MaxStep)/mod::flycam::MouseRadians);
    flycamView=mod::flycam::step(flycamView,in,dt);
    auto focus=b.led.at();if(b.along)if(const auto p=mod::puppet::readEntityPose(*sampler,b.ref.entity);p.available&&p.coherent)focus=p.position;
    const auto look=mod::flycam::forward(flycamView);const double flat=std::max(.05,std::hypot(look[0],look[1]));focus[0]+=look[1]/flat*b.nature->side;focus[1]-=look[0]/flat*b.nature->side;focus[2]+=b.nature->eye;
    if(b.zoom<.995&&!b.boss)if(const auto t=beastSeat()){const double k=b.zoom*b.zoom*(3-2*b.zoom);for(size_t i=0;i<3;++i)focus[i]=t->position[i]+(i==2?1.3:0)+(focus[i]-t->position[i]-(i==2?1.3:0))*k;}
    flycamView.at=mod::beast::eye(focus,look,std::exp(std::log(NearM)+(std::log(b.far)-std::log(NearM))*b.zoom),[this](const mod::beast::Vec3& from,const mod::beast::Vec3& to){
        const double all=std::sqrt(std::pow(to[0]-from[0],2)+std::pow(to[1]-from[1],2)+std::pow(to[2]-from[2],2));const auto ray=rays();if(!ray)return all;
        const auto h=ray(from,to,mod::groundz::WalkLayer);if(!h)return all;double least=all;for(auto& q:*h)least=std::min(least,std::sqrt(std::pow(q.at[0]-from[0],2)+std::pow(q.at[1]-from[1],2)+std::pow(q.at[2]-from[2],2)));return least;});
    if(const auto t=mod::flycam::transform(flycamView))flycamCamera->write(*t);}
// What its own kind is told by a message (bossapi.h): the whale to stay up, to fly and to come down again.
void Runtime::beastTell(uint64_t entity,uint32_t hash,uint32_t payload){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
    namespace ba=mod::bossapi;ba::NotifyMessage m;m.vtable=sampler->base+ba::NotifyVtable;m.hash=hash;m.payload=payload;m.consumed=0;reinterpret_cast<void(*)(uint64_t,void*,int)>(sampler->base+ba::SendNotify)(entity,&m,0);
#else
    (void)entity;(void)hash;(void)payload;
#endif
}
// A whale swims at the top of the tar, and is told again and again: by itself it goes under, at the end of its Crash for good. In every game.
void Runtime::beastAfloat(uint64_t entity,bool flies,bool strikes,Afloat& a,uint64_t now){
    namespace ba=mod::bossapi;
    if(flies!=a.flew){a.flew=flies;beastTell(entity,ba::SetFlyMode,flies);note(flies?"BEAST it flies\n":"BEAST it is down again\n");}
    if(strikes){a.at=0;return;}
    if(flies||now<a.at+1000)return;
    a.at=now;beastTell(entity,ba::EnableAutoSinking,0);beastTell(entity,ba::SetRising,1);
    uint64_t owner=0;if(!a.component||!sampler->read(a.component+mod::game::EntityComponent::Owner,&owner,8)||owner!=entity){std::string why;a.component=ba::componentOf(*sampler,entity,ba::WhaleType,why);}
    float sunk=0;if(a.component&&sampler->read(a.component+ba::WhaleSunk,&sunk,4)&&sunk>0){beastTell(entity,ba::SetSunk,0);note("BEAST the whale comes up again\n");}}
// One frame of a monster that is led: his stick, its step, its body and its animations.
void Runtime::beastStep(double dt,uint64_t now){
    auto& b=*beast;if(const char* no=beastNo()){beastDrop(no);return;}
    mod::beast::In in;const auto f=mod::flycam::forward(flycamView);in.look=std::atan2(f[0],f[1])*Deg;
    if(!chatTyping.load()&&!statusOpen&&!listKey.load()){
        uint8_t mouse=0;const auto pad=flyPad(&mouse);auto stick=[](int16_t v){const double x=v/32767.0,d=.2;return std::fabs(x)<d?0.:(x>0?x-d:x+d)/(1-d);};auto key=[](unsigned vk){return rawKeyDown(vk)?1.:0.;};
        in.forward=std::clamp(key('W')-key('S')+stick(pad.ly),-1.,1.);in.right=std::clamp(key('D')-key('A')+stick(pad.lx),-1.,1.);
        in.up=std::clamp(key(0x20)-key('C')+((pad.buttons&0x4000)?1.:0.)-((pad.buttons&0x2000)?1.:0.),-1.,1.);   // Space and C, X and B
        in.fast=rawKeyDown(0x10)||(pad.buttons&0x40);in.strike={rawKeyDown(1)||(mouse&1)||pad.rightTrigger>120,rawKeyDown(2)||(mouse&2)||pad.leftTrigger>120,rawKeyDown(0x20)||(pad.buttons&0x4000)};}
    in.aim=b.aim=beastAim();
    if(b.lab>=0&&b.lab<mod::beast::Blows){in.strike[size_t(b.lab)]=true;b.lab=-1;}
    b.out=b.led.step(dt,in,[this](double x,double y,double z)->std::optional<double>{const auto g=groundUnder(x,y,z+4);if(g.found)return double(g.z);return std::nullopt;});
    if(!beastPlace(b.out.at,b.out.yaw)){beastDrop("it cannot be moved");return;}
    if(b.nature->flies)beastAfloat(b.ref.entity,b.out.flying,b.out.blow>=0,b.afloat,now);
    if(b.ref.type==mod::beast::Titan)beastStrands(b.ref.entity,b.strands);   // here they would reach for him who leads it
    for(auto& t:b.tells)beastSet(t.control,{told(t.says,t.k,t.least,b.out)});
    if(b.out.began)note((std::string("BEAST strikes: ")+b.nature->blows[size_t(b.out.blow)].name+"\n").c_str());
    if(b.trace>=0){if(b.out.began){b.traced=std::string("BEAST trace ")+b.nature->blows[size_t(b.out.blow)].name;b.tracedAt=now;}
        if(!b.traced.empty()&&now<b.tracedAt+5000){if(const auto j=beastJoint(size_t(b.trace))){char t[60];std::snprintf(t,sizeof t," %u:%.1f/%.1f",unsigned(now-b.tracedAt),(*j)[2]-b.out.at[2]+b.out.lift,std::hypot((*j)[0]-b.out.at[0],(*j)[1]-b.out.at[1]));if(b.traced.size()<9000)b.traced+=t;}}else if(!b.traced.empty()){note((b.traced+"\n").c_str());b.traced.clear();}}
    std::set<size_t> pressed;if(b.out.blow>=0)for(auto& q:b.nature->blows[size_t(b.out.blow)].press)if(q.control&&b.out.ms>=q.from&&b.out.ms<q.to)for(size_t i=0;i<b.names.size();++i)if(b.names[i]==q.control){beastSet(i,{q.v});pressed.insert(i);}
    for(auto i:b.pressed)if(!pressed.count(i))beastReset(i);
    b.pressed=std::move(pressed);
    const auto& quick=b.nature->blows[0];
    if(b.out.began){b.blow=b.out.blow;b.struck=b.out.hit;beastThrows(b.key,b.ref.entity,b.nature->blows[size_t(b.blow)],b.struck,now);}
    if(b.out.hits){++b.strikes;b.struck=b.out.hit;trample(b.out.hit,b.nature->blows[size_t(b.blow)].wide,now,b.trod);}
    else if(b.out.speed>2&&!b.out.flying&&now>=b.trodAt+200){b.trodAt=now;trample(b.out.at,quick.wide*.4,now,b.trod);}
    if(const auto v=beastRecords(*sampler,b.manager,b.names.size());!v.empty()){std::vector<mod::enemyanim::Record> frame(v.size());for(size_t i=0;i<v.size();++i){frame[i].kind=mod::enemyanim::Kind(b.kinds[i]);frame[i].raw=v[i];}b.gather.add(frame);}
    if(now<b.watchUntil&&now>=b.toldAt+500){b.toldAt=now;std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<"BEAST led at "<<b.out.at[0]<<" "<<b.out.at[1]<<" "<<b.out.at[2]<<" yaw "<<b.out.yaw<<" speed "<<b.out.speed<<" off "<<b.out.off<<" high "<<b.led.high()<<" stick "<<in.forward<<" "<<in.right<<" "<<in.up;if(b.aim)o<<" aim "<<(*b.aim)[0]<<" "<<(*b.aim)[1]<<" "<<(*b.aim)[2];o<<"\n";note(o.str().c_str());}
}
// Where its rider is: on the joint that is his seat, or so high over its middle. place: 0 who leads it, from 1 those behind him.
std::optional<mod::puppet::Transform> Runtime::beastSeat(){return beastSeatOn(beast->ref.entity,beast->ref.type,beast->seat,beast->boss,beast->along?beast->place:0);}
std::optional<mod::puppet::Transform> Runtime::beastSeatOn(uint64_t entity,uint8_t type,const Saddle& seat,bool boss,unsigned place){
    const auto* n=mod::beast::of(type);const auto p=mod::puppet::readEntityPose(*sampler,entity);if(!p.available||!p.coherent)return std::nullopt;
    mod::puppet::Transform t=mod::puppet::transform(p);
    if(const auto j=seat.joint>=0&&!boss?beastJointOf(entity,size_t(seat.joint)):std::nullopt){t.position=*j;for(size_t i=0;i<3;++i)t.position[i]-=double(t.rotation[3+i])*seat.back;t.position[2]+=seat.up;}
    else if(n)for(size_t i=0;i<3;++i)t.position[i]+=double(t.rotation[3+i])*(boss?0:-n->back)+(i==2?n->up*(boss?.45:1):0);   // who is the monster is inside it, where nobody sees him
    if(n)if(const auto g=groundUnder(t.position[0],t.position[1],std::max(t.position[2],p.position[2])+6);g.found&&t.position[2]<double(g.z)+.3)t.position[2]=double(g.z)+.3;   // it may dive under the ground; he does not
    if(place){const double back=1.6*((place+1)/2),side=place%2?.9:-.9;for(size_t i=0;i<3;++i)t.position[i]+=double(t.rotation[i])*side-double(t.rotation[3+i])*back;}   // behind who leads it, left and right
    const double yaw=std::atan2(double(t.rotation[3]),double(t.rotation[4]));const float c=float(std::cos(yaw)),s=float(std::sin(yaw));t.rotation={c,-s,0,s,c,0,0,0,1};   // upright, whatever it does under him
    return t;}
// Which of those who ride along he is: by their numbers, so that every game comes to the same.
unsigned Runtime::beastPlaceOf(uint64_t player){unsigned n=1+(config.playerId<player);for(const auto q:rosterIds())n+=q<player;return n;}
// Where somebody else sits on its copy here, who leads a monster or rides along. Where he says he is, that one was a moment ago: at 25 m a second he hung metres
// behind it. held: his game says that he rides. Nothing when he is on none that is here.
std::optional<mod::puppet::Transform> Runtime::beastRiderAt(uint64_t player,bool held,const std::array<double,3>& p){
    if(!beastPack||!sampler)return std::nullopt;
    const uint64_t now=mod::nowMs();const BeastPack::Free* on=nullptr;unsigned place=0;double least=RideReach;
    const auto led=[&](uint64_t key){const auto o=beastPack->others.find(key);return o!=beastPack->others.end()&&now<=o->second.h.at+LedStaleMs;};
    for(auto& [key,o]:beastPack->others)if(o.h.from==player&&led(key))on=beastPack->of(key);
    if(!on&&held)for(auto& f:beastPack->all){if(f.boss||!(led(f.key)||(beastLeads()&&beast->key==f.key)))continue;
        const auto at=mod::puppet::readEntityPose(*sampler,f.ref.entity);if(!at.available||!at.coherent)continue;
        if(const double d=std::hypot(at.position[0]-p[0],at.position[1]-p[1]);d<least){least=d;on=&f;place=beastPlaceOf(player);}}
    if(!on)return std::nullopt;
    const auto r=beastPack->rests.find(on->key);if(r==beastPack->rests.end()||r->second.entity!=on->ref.entity)return std::nullopt;
    return beastSeatOn(on->ref.entity,on->ref.type,r->second.saddle,on->boss,place);}
Runtime::Saddle Runtime::beastSaddle(uint64_t entity,uint8_t type){
    Saddle s;for(auto& q:SeatTable)if(q.type==type)if(const auto r=mod::chargear::readModel(*sampler,entity))for(size_t j=0;j<r->joints.size();++j)if(r->joints[j]==q.joint)s={int(j),q.up,q.back};
    return s;}
// He comes down from it: thrown a little to its side, and unhurt (leap.h).
void Runtime::beastFall(){
    auto& b=*beast;const auto me=anchorNow().entity;const bool his=me&&me==b.rider,held=b.held;b.held=false;
    if(his&&b.sits)standRider(me);
    if(!his||!held)return;
    wildReady();const auto p=mod::puppet::readEntityPose(*sampler,me);
    // In a scene of the game, dead or in the hands of BTs he is let go where he is: nobody would end that flight.
    if(!p.available||!p.coherent||inEvent||!passengerReady()||(cache.local.flags&(ds::PrivateRoom|ds::Down|ds::Caught))){if(passengerApi.release)passengerApi.release(me);return;}
    const double yaw=(b.led.yaw()+90)/Deg;wildToss(p.position,{std::sin(yaw)*6,std::cos(yaw)*6,3});}
void Runtime::beastDrop(const char* why){
    if(!beast)return;auto& b=*beast;const bool there=beastThere();beastLeave(why);
    beastFall();
    if(there&&b.slept&&!b.key)beastMind(true);   // the job's sleeps on until somebody else leads it
    if(b.ref.entity)note((std::string("BEAST let go: ")+why+"\n").c_str());beast.reset();}
// Something of it could not be read or written: he is given back whole, his keys and his view first. The job's are listed again in the next tick.
void Runtime::beastFault(){
    try{beastDrop("a fault");}catch(...){
        try{beastLeave("a fault");}catch(...){}
        if(beast&&beast->held&&beast->rider==anchorNow().entity&&passengerApi.release)passengerApi.release(beast->rider);
        beast.reset();}
    beastPack.reset();}
// Every frame: those that nobody leads.
void Runtime::beastRests(uint64_t now){
    if(!beastPack||!sampler)return;
    for(auto& [key,r]:beastPack->rests){const auto* f=beastPack->of(key);if(!f||f->ref.entity!=r.entity||!beastAlive(key))continue;
        const auto o=beastPack->others.find(key);const bool mine=beast&&beast->key==key&&beast->leads,theirs=o!=beastPack->others.end()&&now<=o->second.h.at+LedStaleMs;
        if(mine){r.at=beast->led.at();r.yaw=beast->led.yaw();r.down=true;continue;}
        if(theirs){r.at=o->second.h.s.at;const auto h=mod::enemyposes::upright(o->second.h.s.heading);r.yaw=std::atan2(double(h[3]),double(h[4]))*Deg;r.down=true;continue;}
        if(r.down){   // left in the air it comes down first
            const double dt=r.frameAt&&now>r.frameAt?std::min(.1,double(now-r.frameAt)/1000):0;const auto g=groundUnder(r.at[0],r.at[1],r.at[2]+4);if(!g.found||r.at[2]<=double(g.z)+.05){if(g.found)r.at[2]=g.z;r.down=!g.found;}else r.at[2]=std::max(double(g.z),r.at[2]-9*dt);}
        r.frameAt=now;if(!beastPut(r.entity,f->ref.actor,r.at,r.yaw))continue;
        if(f->ref.type==mod::beast::Titan)beastStrands(r.entity,r.strands);
        if(f->ref.type==mod::beast::Whale)beastAfloat(r.entity,false,false,r.afloat,now);
        if(!r.c.manager)continue;
        const mod::beast::Out still;for(auto& [i,q]:r.c.tells)if(i<r.c.kinds.size())beastWrite(r.c.manager,i,r.c.kinds[i],{told(TellTable[q].says,TellTable[q].k,TellTable[q].least,still)});}}
void Runtime::beastFrame(uint64_t now){
    if(beastPack&&sampler)beastPack->seen=beastPack->all.empty()?std::vector<mod::bossapi::CatcherSeen>():mod::bossapi::catchersSeen(*sampler);
    beastOthers(now);beastRests(now);
    if(!beast||!sampler)return;auto& b=*beast;const uint64_t us=mod::nowUs();const double dt=b.frameAt&&us>b.frameAt?std::min(.1,double(us-b.frameAt)/1e6):0;b.frameAt=us;
    if(!b.ref.entity)return;
    if(!beastThere()){note("BEAST it is gone\n");beastLeave("it is gone");beastFall();beast.reset();return;}
    if(b.along)if(const char* no=beastNo()){beastDrop(no);return;}
    if(b.leads){beastStep(dt,now);if(!beast)return;}
    else if(now<b.goUntil&&b.slept){
        if(!b.going){const auto p=mod::puppet::readEntityPose(*sampler,b.ref.entity);if(p.available&&p.coherent){b.at=p.position;b.yaw=std::atan2(double(p.rotation[3]),double(p.rotation[4]))*Deg;b.going=true;}}
        if(b.going){b.yaw+=b.turn*dt;b.at[0]+=std::sin(b.yaw/Deg)*b.speed*dt;b.at[1]+=std::cos(b.yaw/Deg)*b.speed*dt;const auto g=groundUnder(b.at[0],b.at[1],b.at[2]+6);if(g.found&&std::fabs(g.z-b.at[2])<12)b.at[2]+=(g.z-b.at[2])*std::min(1.,dt*6);beastPlace(b.at,b.yaw);}}
    else b.going=false;
    for(auto i=b.press.begin();i!=b.press.end();){if(now>=i->second.until){beastReset(i->first);i=b.press.erase(i);}else{beastSet(i->first,i->second.v);++i;}}
    if((b.seat.joint>=0||(beastSits()&&b.key))&&passengerReady()&&passengerApi.move)if(const auto t=beastSeat()){const auto me=anchorNow().entity;
        if(!b.held||(passengerApi.state&&!passengerApi.state(me)))b.held=passengerApi.hold(me,*t);else if(passengerApi.move(me,*t)&&!inEvent&&passengerApi.exactSeat&&riderCapsule.heldBy(me,passengerApi.capsule))passengerApi.exactSeat(me,*t);   // seated, his body is out of the way of everything, and only this moves him (movePassenger does the same on a truck)
        b.rider=me;if(!b.sits&&beastSits()&&!b.boss){b.sits=true;seatRider(me,SaddleKind);}}   // as on the back of a trike
    if(now<b.watchUntil&&now>=b.watchedAt+150){b.watchedAt=now;const auto p=mod::puppet::readEntityPose(*sampler,b.ref.entity);const auto v=beastRecords(*sampler,b.manager,b.names.size());
        std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"BEAST at "<<p.position[0]<<" "<<p.position[1]<<" "<<p.position[2]<<" yaw "<<std::setprecision(1)<<std::atan2(double(p.rotation[3]),double(p.rotation[4]))*Deg;
        if(!v.empty())for(size_t i=0;i<v.size();++i)if(b.last.size()!=v.size()||v[i]!=b.last[i])o<<" "<<b.names[i]<<"="<<beastValue(b.kinds[i],v[i]);
        if(!v.empty())b.last=v;note((o.str()+"\n").c_str());}
}
bool Runtime::beastTake(const mod::btprobe::Ref& ref,std::string& why){
    const auto me=anchorNow();BeastControls c;if(!beastControls(ref.entity,ref.type,c)){why="its animations are not found";return false;}
    beastDrop("another one");beast=std::make_shared<Beast>();auto& b=*beast;b.ref=ref;b.world=me.entity;b.manager=c.manager;b.kinds=c.kinds;b.names=c.names;b.first=b.last=c.first;
    b.nature=mod::beast::of(b.ref.type);for(auto& [i,q]:c.tells)b.tells.push_back({i,TellTable[q].says,TellTable[q].k,TellTable[q].least});
    b.seat=beastSaddle(ref.entity,ref.type);
    return true;}
// ---- The job's ----
// Which there are, whether he stands before one, and getting on and off. Every tick.
void Runtime::tickBeasts(uint64_t now){
    using St=mod::jobs::State;const auto* run=jobGlue?jobGlue->runner():nullptr;const bool on=run&&run->state()==St::Running&&!flyEditing&&sampler&&mod::jobs::wild(run->job());
    if(!on){if(beast&&beast->key)beastDrop("the job is over");beastPack.reset();return;}
    if(!beastPack)beastPack=std::make_shared<BeastPack>();
    auto& p=*beastPack;const auto me=anchorNow();if(!p.all.empty())flycamReady();   // its camera takes a moment to be found
    if(me.entity&&p.world!=me.entity){p.world=me.entity;p.all.clear();p.rests.clear();p.others.clear();p.rocks.clear();p.at=0;}
    if(now>=p.at+250&&me.entity){p.at=now;p.all.clear();p.seen=mod::bossapi::catchersSeen(*sampler);unsigned solo=0;
        for(const auto& [gk,g]:spawnReg.groups()){const auto lead=g.p.options.get("lead");if(lead!="ride"&&lead!="boss")continue;
            for(size_t i=0;i<g.members.size();++i){++solo;const auto k=uint32_t(g.members[i]);const auto b=bosses.bosses().find(k);const auto f=spawnMade.fights.find(k);
                if(b==bosses.bosses().end()||f==spawnMade.fights.end()||b->second.state!=mod::bossapi::State::Fighting||!b->second.entity)continue;
                if(const auto z=spawnerState->optStates.find(k);z==spawnerState->optStates.end()||!z->second.asleep)continue;   // it is still rising
                BeastPack::Free q;q.key=trapMemberKey(gk,i).value_or(solo);q.boss=lead=="boss";q.ref.kind=mod::btprobe::Kind::Catcher;q.ref.type=mod::bossapi::catcherType(b->second.kind);q.ref.id=f->second.fight.id;q.ref.entity=b->second.entity;q.ref.actor=mod::bossapi::actorIn(p.seen,q.ref.id,q.ref.type);
                const auto at=mod::puppet::readEntityPose(*sampler,q.ref.entity);if(!at.available||!at.coherent)continue;q.at=at.position;p.all.push_back(q);
                auto& r=p.rests[q.key];if(r.entity!=q.ref.entity){r=BeastPack::Rest();r.entity=q.ref.entity;r.at=b->second.at;const auto& from=run->job().start.at;r.yaw=std::atan2(from.x-r.at[0],from.z-r.at[1])*Deg;   // it looks at those who begin
                    if(const auto g=groundUnder(r.at[0],r.at[1],r.at[2]+20);g.found)r.at[2]=g.z;if(!beastControls(r.entity,q.ref.type,r.c))note("BEAST its animations are not found\n");r.saddle=beastSaddle(r.entity,q.ref.type);}}}
        for(auto i=p.rests.begin();i!=p.rests.end();)if(!p.of(i->first))i=p.rests.erase(i);else ++i;
        for(auto i=p.others.begin();i!=p.others.end();)if(!p.of(i->first)||now>i->second.h.at+10000)i=p.others.erase(i);else ++i;
        for(auto& [key,o]:p.others)if(const auto* f=p.of(key)){o.entity=f->ref.entity;if(f->ref.actor)animBind(o.b,f->ref.actor);}}
    if(beastSits()&&beast->sits)keepSeated(me.entity,SaddleKind);
    if(beastLeads()&&beast->boss)beastRun=jobGlue->serial();   // this run he is the monster: its end is another one for him (cards.h)
    p.near=nullptr;p.metres=1e9;const bool walks=me.pose.available&&!inEvent&&cache.available&&!localVehicle.riding&&!rider.riding()&&!beastSits();
    if(walks)for(auto& f:p.all){const auto* n=mod::beast::of(f.ref.type);if(!n)continue;const auto o=p.others.find(f.key);const bool led=o!=p.others.end()&&now<o->second.h.at+LedStaleMs;if(led&&f.boss)continue;
        const double m=std::hypot(f.at[0]-me.pose.position[0],f.at[1]-me.pose.position[1]);if(m<n->near&&m<p.metres){p.near=&f;p.led=led;p.metres=m;}}
    // Who led it is gone: the one behind has it now.
    if(beast&&beast->along)if(const auto o=p.others.find(beast->key);o==p.others.end()||now>=o->second.h.at+LedStaleMs){std::string why;if(!beastLead(why)){note(("BEAST not led on: "+why+"\n").c_str());beastDrop("nobody leads it");}}
    const bool key=!chatTyping.load()&&((config.passengerKey&&rawKeyDown(config.passengerKey))||(flyPad().buttons&0x8000));   // Y / triangle on a controller
    if(p.edge.pressed(key,now)){
        if(beastSits()&&beast->key){if(now>beast->ledAt+800){beastRun=0;beastDrop("he gets off");}}
        else if(p.near){const auto f=*p.near;const bool along=p.led;std::string why;
            if(beastTake(f.ref,why)){beast->key=f.key;beast->boss=f.boss;beast->ledAt=now;beast->place=beastPlaceOf(config.playerId);if(!beastLead(why,along))beastDrop("not led");}
            if(!why.empty()){note(("BEAST not led: "+why+"\n").c_str());jobSay("It does not let you: "+why+".");}
            else if(!along)p.others.erase(f.key);}}
}
// What this game tells of the one he leads, beside the other animations it says (tickEnemyAnim).
void Runtime::beastSay(std::vector<mod::enemyanim::Sample>& out){
    if(!beastLeads()||!mod::trapsteer::isTrapKey(beast->key)||!beast->gather.ready())return;
    auto& b=*beast;const auto p=mod::puppet::readEntityPose(*sampler,b.ref.entity);if(!p.available||!p.coherent)return;
    auto s=b.gather.take(b.key,b.out.at,mod::enemyposes::heading(p.rotation),mod::enemyanim::layoutHash(b.names));
    std::vector<uint8_t> v{b.strikes,uint8_t(b.ref.type|(b.boss?Hurts:0)|(b.out.strikes?Striking:0)|(b.blow<<BlowShift))};for(double x:b.struck){const auto c=int32_t(std::lround(std::clamp(x,-90000.,90000.)*100));for(int i=0;i<4;++i)v.push_back(uint8_t(uint32_t(c)>>(8*i)));}
    s.blocks.push_back({BeastBlock,std::move(v)});out.push_back(std::move(s));}
// Somebody else's: true when it was about a monster that is led, whoever it is said to belong to.
bool Runtime::beastHear(uint64_t from,const mod::enemyanim::Sample& s,uint64_t now){
    if(!beastPack)return false;
    const uint64_t key=mod::authority::bare(s.key);const auto* free=beastPack->of(key);if(!free)return false;
    if(!jobGlue||!jobGlue->runner()||!jobGlue->runner()->players().count(from))return true;   // only who plays this run with him leads anything in it
    // Both at once: the lower number has it, in every game. Once somebody has led it for a moment, it is his until he gets off.
    if(beastLeads()&&beast->key==key){if(from>config.playerId||now>beast->ledAt+BothMs)return true;beastDrop("somebody was quicker");}
    auto& o=beastPack->others[key];auto& h=o.h;const bool fresh=h.from&&now<h.at+LedStaleMs;if(fresh&&h.from!=from&&(from>h.from||now>o.since+BothMs))return true;
    if(!fresh||h.from!=from)o.since=now;
    h.two=h.from==from&&h.at&&now-h.at<=AnimStaleMs;if(h.two){h.prev=h.s;h.prevAt=h.at;}else o.strikes=-1;
    h.s=s;h.from=from;h.at=now;h.pulsed=false;
    for(auto& b:s.blocks)if(b.id==BeastBlock&&b.bytes.size()==14){std::array<double,3> hit{};for(size_t k=0;k<3;++k){uint32_t c=0;for(size_t i=0;i<4;++i)c|=uint32_t(b.bytes[2+4*k+i])<<(8*i);hit[k]=int32_t(c)/100.;}
        const bool hurts=free->boss&&(b.bytes[1]&Hurts);o.reaches=hurts&&(b.bytes[1]&Striking);o.blow=(b.bytes[1]>>BlowShift)&3;o.struck=hit;const bool strikes=(b.bytes[1]&Striking)!=0;
        if(strikes&&!o.striking){o.strikeAt=now;if(const auto* n=mod::beast::of(b.bytes[1]&TypeBits);n&&o.blow<mod::beast::Blows)if(const auto* f=beastPack->of(key))beastThrows(key,f->ref.entity,n->blows[size_t(o.blow)],hit,now);}
        o.striking=strikes;
        if(o.strikes>=0&&b.bytes[0]!=uint8_t(o.strikes)&&now>=o.shockAt+ShockEveryMs){o.shockAt=now;beastShock(free->ref.type,(b.bytes[1]>>BlowShift)&3,hit,hurts,from);}
        o.strikes=b.bytes[0];}
    return true;}
// What it does to enemies on foot: those under a strike, and those it walks over, lie there knocked out. In the game of who leads it; the others' copies fall
// as they do for any player's hit (enemysync).
void Runtime::trample(const std::array<double,3>& at,double wide,uint64_t now,std::map<uint64_t,uint64_t>& trod){
    if(!sampler)return;
    if(!enemyTried){enemyTried=true;try{enemyDefeat=censusWriter(mod::enemies::nativeDefeat(*sampler));}catch(const std::exception& e){note((std::string("ENEMY unavailable: ")+e.what()+"\n").c_str());}}
    if(!enemyDefeat)return;
    unsigned n=0;auto hit=[&](uint64_t actor,const std::array<double,3>& p){
        if(std::hypot(p[0]-at[0],p[1]-at[1])>wide||std::fabs(p[2]-at[2])>5)return;auto& last=trod[actor];if(last&&now<last+4000)return;last=now;enemyDefeat(actor,mod::enemies::Knocked);++n;};
    try{for(auto& a:censusNow().units(*sampler).actors(mod::census::Kind::Mule))hit(a.address,a.place);}catch(const std::exception&){}
    for(auto& o:warriorMade.owned)if(std::array<double,3> p{};o.actor&&sampler->read(o.actor+mod::spawners::ActorPosition,p.data(),24)&&std::isfinite(p[0]))hit(o.actor,p);
    if(n)note(("WILD knocked out "+std::to_string(n)+" under its feet\n").c_str());}
// It struck there: who stands near is thrown.
void Runtime::beastShock(uint8_t type,int blow,const std::array<double,3>& hit,bool hurts,uint64_t by){
    const auto* of=mod::beast::of(type);const auto me=anchorNow();if(!of||blow<0||blow>=mod::beast::Blows||!of->blows[size_t(blow)].name||!me.pose.available||inEvent||localVehicle.riding||rider.riding()||beastSits())return;const auto* n=&of->blows[size_t(blow)];
    const auto& at=me.pose.position;const double k=mod::beast::felt(*n,hit,at);if(k<=0||!blowReaches(by,at,mod::nowMs()))return;
    double x=at[0]-hit[0],y=at[1]-hit[1];const double l=std::hypot(x,y);if(l<.3){x=0;y=1;}else{x/=l;y/=l;}
    const double up=6+5*k,seconds=2*up/9.81,flat=n->throwM*k/seconds;note(("BEAST its strike throws him, "+std::to_string(int(n->throwM*k))+" m\n").c_str());wildToss(at,{x*flat,y*flat,up});
    if(hurts)wildHurt(float(HurtPart*k),"struck down",mod::nowMs(),by);}
// It costs him this part of all his blood. It never kills him; where who dies is out, he is out of the run instead, and has some of it back.
void Runtime::wildHurt(float part,const char* why,uint64_t now,uint64_t by){
    if(part<=0||godmode.isOn()||picksGive(mod::pickkinds::Id::Shield)||!rescueReady())return;                                            // "Unhurt while you try it" holds against these as well
    const auto me=anchorNow();const uint64_t status=me.entity?rescueApi->status(me.entity):0;float v=0,m=0;if(!status||!rescueApi->read(status,v,m)||!(m>0))return;
    float left=v-part*m;const auto* run=jobGlue?jobGlue->runner():nullptr;
    if(by&&run&&run->foe(by))shotBy(by,now);                                                                     // a knock-out would be that one's doing
    if(const auto* p=run?mod::jobs::pointsOf(run->job(),run->stage()):nullptr;p&&p->back&&run->state()==mod::jobs::State::Running)left=std::max(1.f,left);   // a match brings him back from the floor (comeback.h)
    else if(left<=m*.02f){bool last=false;if(run&&run->state()==mod::jobs::State::Running){last=mod::jobs::outlastOf(run->job());for(auto& r:run->job().restrictions)last|=r.rule==mod::jobs::Rule::NoDeath||r.rule==mod::jobs::Rule::NoDown;}
        left=last?m*.5f:m*.01f;if(last){note((std::string("WILD he is out of the run: ")+why+"\n").c_str());jobGlue->fall(why,now);}}
    if(left!=v)rescueApi->set(status,left);}
// Every frame: what others lead stands where they say, and moves as theirs.
void Runtime::beastOthers(uint64_t now){
    if(!beastPack||!sampler)return;
    for(auto& [key,o]:beastPack->others){const auto* f=beastPack->of(key);if(!f||now>o.h.at+LedStaleMs||!o.entity||o.entity!=f->ref.entity||!beastAlive(key))continue;
        std::array<double,3> at{};double heading=0;animPlaceAt(o.h,now,at,heading);const auto r=mod::enemyposes::upright(heading);
        if(!beastPut(f->ref.entity,f->ref.actor,at,std::atan2(double(r[3]),double(r[4]))*Deg))continue;
        if(f->ref.type==mod::beast::Titan&&!o.reaches)beastStrands(f->ref.entity,o.strands);
        if(f->ref.type==mod::beast::Whale){const auto g=groundUnder(at[0],at[1],at[2]+4);const double high=g.found?at[2]-double(g.z):50;beastAfloat(f->ref.entity,high>(o.afloat.flew?1.5:4),o.striking,o.afloat,now);}
        if(!o.b.manager||!animFrameBound(o.b,now)||o.b.layout!=o.h.s.layout||o.b.records!=o.h.s.records)continue;
        std::vector<uint8_t> kinds;const auto v=beastRecords(*sampler,o.b.manager,o.b.records,&kinds);if(v.empty())continue;
        std::vector<mod::enemyanim::Record> now2(v.size());for(size_t i=0;i<v.size();++i){now2[i].kind=mod::enemyanim::Kind(kinds[i]);now2[i].raw=v[i];}
        for(const auto& q:mod::enemyanim::plan(o.h.s,now2,!o.h.pulsed,&o.b.skip)){std::array<float,4> a{};std::memcpy(a.data(),q.raw.data(),16);if(q.op==mod::enemyanim::OpKind::Pulse)a={1,0,0,0};else if(q.kind==mod::enemyanim::Kind::Bool)a={(q.raw[0]&0xff)?1.f:0.f,0,0,0};beastWrite(o.b.manager,q.index,uint8_t(q.kind),a);}
        o.h.pulsed=true;}}
// The ground he looks at, for what is aimed; nothing for a monster that does not aim.
std::optional<std::array<double,3>> Runtime::beastAim(){
    auto& b=*beast;bool aims=false;for(auto& w:b.nature->blows)aims|=w.aims;const auto ray=aims?rays():mod::groundz::RayCast{};if(!ray)return std::nullopt;
    const auto& from=flycamView.at;const auto f=mod::flycam::forward(flycamView);const auto h=ray(from,{from[0]+f[0]*330,from[1]+f[1]*330,from[2]+f[2]*330},mod::groundz::WalkLayer);
    std::optional<std::array<double,3>> best;double least=1e18;if(h)for(auto& q:*h){const double d=std::pow(q.at[0]-from[0],2)+std::pow(q.at[1]-from[1],2)+std::pow(q.at[2]-from[2],2);if(d<least){least=d;best=q.at;}}
    if(!best){const auto& at=b.led.at();std::array<double,3> p{at[0]+f[0]*400,at[1]+f[1]*400,at[2]};best=p;}   // over the horizon: as far as it reaches that way
    return best;}
// A blow that throws: the rock is in its hand from now on, in every game.
void Runtime::beastThrows(uint64_t key,uint64_t entity,const mod::beast::Blow& w,const std::array<double,3>& to,uint64_t now){
    if(!w.throwsMs||!beastPack)return;auto& r=beastPack->rocks[key];r=BeastPack::Rock();r.at=now;r.entity=entity;r.blow=&w;r.to=to;const auto p=mod::puppet::readEntityPose(*sampler,entity);r.from=p.available?p.position:to;r.from[2]+=20;}
std::vector<std::pair<std::string,mod::puppet::Transform>> Runtime::beastRocks(uint64_t now){
    constexpr size_t Hand=55;constexpr uint64_t LiesMs=14000;                            // JNT_R_B_003_Hand of the titan
    std::vector<std::pair<std::string,mod::puppet::Transform>> v;if(!beastPack)return v;
    for(auto i=beastPack->rocks.begin();i!=beastPack->rocks.end();){auto& r=i->second;const uint64_t ms=now-r.at;if(ms>r.blow->hitMs+LiesMs){i=beastPack->rocks.erase(i);continue;}
        std::array<double,3> at=r.to;double turn=ms*.0035;
        if(ms<r.blow->throwsMs){if(const auto j=beastJointOf(r.entity,Hand)){r.from=*j;r.from[2]-=2.5;}at=r.from;turn=0;}
        else if(ms<r.blow->hitMs){const double f=double(ms-r.blow->throwsMs)/double(r.blow->hitMs-r.blow->throwsMs),far=std::hypot(r.to[0]-r.from[0],r.to[1]-r.from[1]);for(size_t k=0;k<3;++k)at[k]=r.from[k]+(r.to[k]-r.from[k])*f;at[2]+=4*(6+far*.1)*f*(1-f);}
        else{at[2]+=1.2;turn=r.blow->hitMs*.0035;}
        mod::puppet::Transform t;t.position=at;const float a=float(std::cos(turn)),b=float(std::sin(turn)),c=float(std::cos(turn*.7)),d=float(std::sin(turn*.7));t.rotation={a,b,0,-b*c,a*c,d,b*d,-a*d,c};
        v.push_back({"rock/"+std::to_string(i->first),t});++i;}
    return v;}
// What he may press.
bool Runtime::beastPaint(mod::overlay::Scene& scene,bool pad){
    // Where an aimed blow lands: before it, for him who aims; while it is on its way for everyone.
    const auto ring=[&](const std::array<double,3>& at,double wide,uint32_t color,bool strong){mod::overlay::Ring r;r.at={at[0],at[1],at[2]+.15};r.radius=float(wide);r.color=color;r.width=strong?4.f:2.5f;r.wall=strong?1.6f:0;r.strong=strong;scene.rings.push_back(r);};
    bool rings=false;const uint64_t now=mod::nowMs();
    if(beastLeads()){auto& b=*beast;const auto& w=b.nature->blows;const bool strikes=b.out.blow>=0&&w[size_t(b.out.blow)].aims&&b.out.ms<w[size_t(b.out.blow)].hitMs;
        if(strikes){ring(b.struck,w[size_t(b.out.blow)].wide,0xff5e6bff,true);rings=true;}
        else if(b.aim&&w[0].aims){const auto& at=b.led.at();const double x=(*b.aim)[0]-at[0],y=(*b.aim)[1]-at[1],d=std::max(.01,std::hypot(x,y));if(d<=w[0].reach){ring(*b.aim,w[0].wide,0xffffe08b,false);rings=true;}
            if(w[1].aims&&d<=w[1].reach+20){const double to=std::min(d,w[1].reach);const std::array<double,3> p{at[0]+x/d*to,at[1]+y/d*to,(*b.aim)[2]};if(d>w[0].reach)ring(p,w[1].wide,0xc0ffe08b,false);rings=true;}}}
    if(beastPack)for(auto& [key,o]:beastPack->others){const auto* f=beastPack->of(key);const auto* n=f?mod::beast::of(f->ref.type):nullptr;if(!n||!o.striking||now>o.h.at+LedStaleMs||o.blow>=mod::beast::Blows)continue;
        const auto& w=n->blows[size_t(o.blow)];if(w.aims&&now<o.strikeAt+w.hitMs){ring(o.struck,w.wide,0xff5e6bff,true);rings=true;}}
    if(beast&&beast->along){scene.keys.push_back({pad?"Y":keyName(config.passengerKey),"Get off"});return true;}
    if(beastLeads()&&beast->key){auto& k=scene.keys;const auto& w=beast->nature->blows;if(w[0].name)k.push_back({pad?"R2":"Left mouse button",w[0].name});if(w[1].name)k.push_back({pad?"L2":"Right mouse button",w[1].name});if(w[2].name)k.push_back({pad?"X":"Space",w[2].name});if(beast->nature->flies)k.push_back({pad?"X / B":"Space / C","Up and down"});k.push_back({pad?"R3":"Wheel","Nearer, farther"});k.push_back({pad?"Y":keyName(config.passengerKey),beast->boss?"Leave it":"Get off"});return true;}
    if(beastPack&&beastPack->near){scene.keys.push_back({pad?"Y":keyName(config.passengerKey),beastPack->near->boss?"Be the monster":beastPack->led?"Ride along":"Climb on its back"});return true;}
    return rings;}
// The lab: `puppet.wild beast ...`.
bool Runtime::beastLine(const std::vector<std::string>& v,std::ostringstream& o,uint64_t now){
    const std::string what=v.size()>1?v[1]:"list";auto num=[&](size_t i,double d){return i<v.size()?std::atof(v[i].c_str()):d;};
    const auto me=anchorNow();o<<"beast "<<what;
    if(what=="list"||what=="take"){
        auto all=mod::btprobe::enumerate(*sampler,sampler->base,[this](uint32_t id,uint8_t type){return mod::bossapi::catcherActor(*sampler,id,type);});
        std::vector<std::pair<double,mod::btprobe::Ref>> near;for(auto& r:all)if(r.entity)if(const auto at=mod::btprobe::placeOf(*sampler,r);at&&me.pose.available)near.push_back({std::hypot((*at)[0]-me.pose.position[0],(*at)[1]-me.pose.position[1]),r});
        std::sort(near.begin(),near.end(),[](auto& a,auto& b){return a.first<b.first;});
        for(auto& [m,r]:near)if(m<400)o<<" | "<<mod::btprobe::kindName(r.kind)<<" type "<<int(r.type)<<" id "<<std::hex<<r.id<<" entity "<<r.entity<<" actor "<<r.actor<<std::dec<<" "<<int(m)<<" m";
        for(auto& [m,r]:near)if(m<400&&r.kind==mod::btprobe::Kind::Catcher)if(const auto at=mod::btprobe::placeOf(*sampler,r))o<<std::setprecision(2)<<" | catcher type "<<int(r.type)<<" at "<<(*at)[0]<<" "<<(*at)[1]<<" "<<(*at)[2];
        for(auto& s:othersShown)if(const auto seat=mountOf(s)){const uint64_t body=charBodyOf(s.id)?charBodyOf(s.id):otherBodies?otherBodies->entity(s.id):0;const auto at=body?mod::puppet::readEntityPose(*sampler,body):mod::Pose();   // who else sits on one, and how far his body is from his seat
            const auto said=mod::puppet::fromState(s.render.state.position,s.render.state.yaw).position;const auto off=[&](const std::array<double,3>& q){return std::sqrt(std::pow(q[0]-seat->position[0],2)+std::pow(q[1]-seat->position[1],2)+std::pow(q[2]-seat->position[2],2));};
            o<<std::setprecision(2)<<" | rider "<<s.id<<" body "<<(at.available?off(at.position):-1.)<<" m from his seat, where he says he is "<<off(said)<<" m";}
        if(what=="list")return true;
        const mod::btprobe::Ref* one=nullptr;for(auto& [m,r]:near)if(!one&&r.kind==mod::btprobe::Kind::Catcher&&(v.size()<3||int(r.type)==int(num(2,3))))one=&r;
        if(!one){o<<" | none of that kind";return true;}
        std::string why;if(!beastTake(*one,why)){o<<" | "<<why;return true;}
        auto& b=*beast;const auto& r=b.last;
        o<<" | taken, "<<b.names.size()<<" controls";for(size_t i=0;i<b.names.size()&&i<r.size();++i)o<<" "<<b.names[i]<<"/"<<int(b.kinds[i])<<"="<<beastValue(b.kinds[i],r[i]);
        const auto check=b.ref.actor?mod::btprobe::placeCheck(*sampler,sampler->base,b.ref.actor):std::string("no actor");o<<" | place "<<(check.empty()?"ok":check);return true;}
    if(!beast||!beast->ref.entity){o<<" | none taken";return true;}
    auto& b=*beast;
    if(what=="sleep"||what=="wake")o<<(beastMind(what=="wake")?" done":" not: "+b.why);
    else if(what=="set"&&v.size()>3){size_t i=0;while(i<b.names.size()&&b.names[i]!=v[2])++i;if(i==b.names.size())o<<" | no control "<<v[2];else{Beast::Press p;std::istringstream in(v[3]);std::string s;for(size_t k=0;k<4&&std::getline(in,s,',');++k)p.v[k]=float(std::atof(s.c_str()));p.until=now+uint64_t(num(4,1000));b.press[i]=p;o<<" "<<v[2]<<" = "<<v[3];}}
    else if(what=="go"){b.speed=num(2,3);b.turn=num(3,0);b.goUntil=now+uint64_t(num(4,3000));o<<" speed "<<b.speed;}
    else if(what=="watch"){b.watchUntil=now+uint64_t(num(2,10000));b.last.clear();}
    else if(what=="joints"){if(const auto r=mod::chargear::readModel(*sampler,b.ref.entity)){b.joints=r->joints;const auto p=mod::puppet::readEntityPose(*sampler,b.ref.entity);for(size_t j=0;j<b.joints.size();++j)if(const auto at=beastJoint(j)){o<<std::setprecision(1)<<" "<<j<<"="<<b.joints[j]<<"@"<<(*at)[0]-p.position[0]<<","<<(*at)[1]-p.position[1]<<","<<(*at)[2]-p.position[2];}}else o<<" | no model";}
    else if(what=="seat"&&v.size()>2){   // seat JOINT|NAME [UP] [BACK]
        b.seat.joint=std::atoi(v[2].c_str());if(const auto r=mod::chargear::readModel(*sampler,b.ref.entity))for(size_t j=0;j<r->joints.size();++j)if(r->joints[j]==v[2])b.seat.joint=int(j);
        b.seat.up=num(3,0);b.seat.back=num(4,0);o<<" on joint "<<b.seat.joint;if(const auto t=beastSeat())o<<std::setprecision(2)<<" at "<<t->position[0]<<" "<<t->position[1]<<" "<<t->position[2];}
    else if(what=="lead"){std::string why;if(beastLead(why))o<<" done";else o<<" not: "<<why;}
    else if(what=="far"){b.far=num(2,30);o<<" "<<b.far;}
    else if(what=="zoom"){b.zoomTo=std::clamp(num(2,1),0.,1.);o<<" "<<b.zoomTo;}
    else if(what=="leave")beastLeave("the lab");
    else if(what=="tell"&&v.size()>3){static const std::map<std::string,Says> all{{"goes",Says::Goes},{"speed",Says::Speed},{"pace",Says::Pace},{"off",Says::Off},{"turned",Says::Turned},{"spins",Says::Spins},{"flies",Says::Flies},{"strikes",Says::Strikes},{"always",Says::Always}};   // NAME WHAT [K]: another control that follows what it does
        size_t i=0;while(i<b.names.size()&&b.names[i]!=v[2])++i;const auto q=all.find(v[3]);if(i==b.names.size()||q==all.end())o<<" | no such control or word";else{b.tells.erase(std::remove_if(b.tells.begin(),b.tells.end(),[&](auto& t){return t.control==i;}),b.tells.end());b.tells.push_back({i,q->second,float(num(4,1)),float(num(5,Any))});o<<" "<<v[2]<<" "<<v[3]<<" "<<num(4,1);}}
    else if(what=="notell"){for(auto& t:b.tells)beastReset(t.control);b.tells.clear();}
    else if(what=="trace"&&v.size()>2){b.trace=std::atoi(v[2].c_str());if(const auto r=mod::chargear::readModel(*sampler,b.ref.entity))for(size_t j=0;j<r->joints.size();++j)if(r->joints[j]==v[2])b.trace=int(j);o<<" joint "<<b.trace;}   // trace JOINT|NAME: its height all through every strike
    else if(what=="blow"&&v.size()>2){b.lab=std::atoi(v[2].c_str());o<<" "<<b.lab;}
    else if(what=="off")beastDrop("the lab");
    else o<<" | unknown";
    return true;}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
