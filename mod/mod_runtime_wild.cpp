// The wild things (docs/design/wild.md): Sam leaps and is thrown (leap.h), places pull another way (field.h), and the vehicle he drives has
// jets, wings, a cushion of air or enormous wheels (machine.h, truckworks.h). Those files say what should happen; this one reads the game,
// asks them, and does it: Sam is held at a place and the place is moved every frame, the way he rides along on a friend's truck
// (passenger.h), a vehicle's body gets its velocities, its numbers are its own. Whatever ends it (a cutscene, a load, another vehicle)
// gives everything back first.
#include "runtime.h"
#include "driveodd.h"
#include "runtime_headers.h"
#include "animpose.h"
#include "field.h"
#include "forceart.h"
#include "gamelayout.h"
#include "godmode.h"
#include "icons.h"
#include "gearlook.h"
#include "leap.h"
#include "strandbot.h"
#include "rig.h"
#include "train.h"
#include "changer.h"
#include "scenery.h"
#include "shove.h"
#include "tarsea.h"
#include "scenerykinds.h"
#include "machine.h"
#include "truckworks.h"
#include "wildpins.h"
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
constexpr unsigned OthersMachines=24,OthersWagons=60;  // of the other players: machines with parts, and wagons behind all of them, that are drawn here
// Let go as he comes down he died of it (live w2): the game measures how fast he was between two frames. It does not where he has no weight (0x360c0b0), so he
// has none in the air, stands still for a moment before he is let go, and gets it back a little later. And of the height he fell (live w3): the game's own flags
// for "nothing hurts him" are his from the moment he leaves the ground until shortly after (godmode.h; 0x28d4297 looks at one of them after its look at the height).
constexpr uint64_t StandMs=110,LightMs=700,SoftMs=9000;
constexpr double FreeLeapM=80,FreeWheels=2.5;   // what everyone has outside a run where the server's rule `powers` is on
mod::truckworks::Want wheelsOf(double k){mod::truckworks::Want w;w.wheels=k;w.torque=k>1?std::min(3.,1+(k-1)*.5):1;w.grip=k>1?std::min(2.5,1+(k-1)*.4):1;return w;}
constexpr const char* Rock="natr_rock_lugh_b003_c001";constexpr double RockScale=1.15;   // what the titan throws: nine metres of it
mod::puppet::Transform rockPiece(const mod::puppet::Transform& at){const auto* k=mod::scenerykinds::find(std::string(mod::scenerykinds::Prefix)+Rock);return k?mod::rig::origin(at,k->x,k->y,-double(k->up),k->h,RockScale):at;}
std::array<float,9> facing(double yaw){const float s=float(std::sin(yaw/Deg)),c=float(std::cos(yaw/Deg));return {c,-s,0,s,c,0,0,0,1};}   // right, forward, up; yaw clockwise from +y
}
struct Runtime::Wild {
    // Sam.
    mod::leap::Tune tune;mod::leap::Leaper leaper;uint64_t porter=0;bool can=false,held=false;std::optional<float> weight;uint64_t weighed=0;uint8_t weighedOn=1;float weighedShare=1;   // can: he may leap; weighed: the mover whose weight is changed, and what the game had there
    std::vector<mod::field::Field> fields;
    // The vehicle.
    mod::machine::Machine machine;mod::machine::Tune parts;std::map<uint64_t,mod::truckworks::Works> works;std::map<uint64_t,double> drawn;mod::truckworks::Want want;uint64_t vehicle=0;mod::machine::Out last;
    bool changes=false,changeKey=false;mod::changer::Has has;mod::changer::Changer changer;std::string shown;uint64_t shownAt=0;   // a machine that changes: what it has, what it is now, and since when that is told
    std::optional<float> world,worldWas;bool checked=false,good=false;
    // What machines carry to be seen (rig.h): of each vehicle its kind, parts and how far the wings are out; the pieces themselves are scenery that nothing touches.
    struct Carrier { uint8_t kind=2;unsigned parts=0,wheels=mod::forcekinds::WheelsOwn;double wings=0,flame=0,shown=0;bool fresh=true;std::optional<mod::puppet::Transform> at;uint64_t trainAt=0;std::vector<mod::overlay::Flame> flames;unsigned wagons=0,told=0;mod::train::Train train;std::set<unsigned> veiled; };
    std::map<uint64_t,Carrier> carriers;std::optional<mod::scenery::Api> rigApi;std::optional<mod::scenery::Set> rigs;bool rigTried=false;std::map<std::string,mod::puppet::Transform> rigFirst;
    // The lab: what is pressed for him, and for how long.
    mod::leap::In press,asked;uint64_t pressUntil=0;mod::machine::Hands hands;uint64_t handsUntil=0;uint64_t traceUntil=0,tracedAt=0;double top=0;
    std::string cannon;std::array<double,3> cannonAt{};uint64_t loadedAt=0,firedAt=0,standsUntil=0,lightUntil=0,softUntil=0;double fell=0;uint64_t safeParams=0;uint32_t safeBits=0;int safePins=-1;std::array<std::array<double,3>,2> muzzle{};   // the cannon he lies in; the last shot: its mouth and which way
    bool pushed=false;                          // his vehicle has jets for a while (picks.h)
    std::string hook;mod::puppet::Transform hookAt;mod::strandbot::Bot swinger;uint64_t swingUntil=0,upUntil=0;std::optional<float> baby;bool jumpWas=false,wants=false,hung=false,strandTold=false;unsigned swung=0;std::optional<mod::leap::Vec3> mark;uint64_t markAt=0;   // the strand: the jump key was held, and is held for one; he has hung on one before; what one would hold on to now
    std::string job;uint64_t drives=0;            // whose forces and powers these are (a run's digest and number, "" none); the job's vehicle whose machine is on
    uint64_t padAt=0,gainedAt=0;bool leapt=false,flew=false;      // when a controller was last used; when he got what he has now; he has done it once: no more words about it
    uint64_t frameAt=0;std::string said;bool inWell=false;unsigned away=0;   // away: frames he is not where the flight has him
    double stride=1;int strideHow=0;std::array<double,3> strode{};uint64_t strodeAt=0;   // the lab: his steps are so many times as long
    mod::tarsea::Sea sea;mod::tarsea::Shore shore;uint64_t seaAt=0,seaWorld=0;std::optional<mod::tarsea::Disc> seaLab;double seaMost=1;   // the job's tar, or the lab's
   std::optional<std::array<double,2>> look;   // where the camera looks: degrees clockwise from +y, and up
};
bool Runtime::wildReady(){
    if(!wild)wild=std::make_shared<Wild>();
    if(!wild->checked&&sampler){wild->checked=true;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        const auto why=mod::codepins::check(*sampler,mod::wildpins::weight());wild->good=why.empty();if(!why.empty())note(("WILD weight unavailable: "+why+"\n").c_str());
#endif
    }
    return wild->good;
}
// His own share of the world's gravity (nothing: the world's again).
void Runtime::wildWeight(uint64_t porter,std::optional<float> share){
    if(!wild||!sampler||!liveWriteReady())return;
    auto& w=*wild;uint64_t mover=0,vt=0;namespace wp=mod::wildpins;
    if(!porter||!sampler->read(porter+mod::game::Entity::Mover,&mover,8)||!mover||!sampler->read(mover,&vt,8)||vt!=sampler->base+mod::game::DSPlayerMover::Vtable){w.weighed=0;return;}
    uint8_t on=0;float now=1;if(!sampler->read(mover+wp::MoverOwnWeight,&on,1)||!sampler->read(mover+wp::MoverWeight,&now,4))return;
    // The game has the byte set with a whole share on foot. Left off, he walks as before, and the first time he falls he hangs there for good.
    if(share){const float f=std::clamp(*share,0.f,20.f);const uint8_t yes=1;if(w.weighed!=mover){w.weighedOn=on;w.weighedShare=std::isfinite(now)?now:1;}if(now!=f)liveWrite(mover+wp::MoverWeight,&f,4);if(!on)liveWrite(mover+wp::MoverOwnWeight,&yes,1);w.weighed=mover;}
    else if(w.weighed==mover){liveWrite(mover+wp::MoverWeight,&w.weighedShare,4);liveWrite(mover+wp::MoverOwnWeight,&w.weighedOn,1);w.weighed=0;}
}
// How far he has fallen, by the game's reckoning: from the place where his fall began (mover+0x220, x y z) to where he is, or what +0xe4 says if that is more
// (0x36072b0). It begins anew in every frame of a flight. The height it had: for the log.
double Runtime::wildFall(uint64_t porter,const std::array<double,3>& at){
    uint64_t mover=0,vt=0;if(!sampler||!liveWriteReady()||!sampler->read(porter+mod::game::Entity::Mover,&mover,8)||!mover||!sampler->read(mover,&vt,8)||vt!=sampler->base+mod::game::DSPlayerMover::Vtable)return -1;
    std::array<double,3> from{};float least=0;if(!sampler->read(mover+mod::wildpins::MoverFallFrom,from.data(),24)||!sampler->read(mover+mod::wildpins::MoverFallLeast,&least,4))return -1;
    const double high=std::max(from[2]-at[2],double(least));
    if(from!=at)liveWrite(mover+mod::wildpins::MoverFallFrom,at.data(),24);
    if(least!=0){const float none=0;liveWrite(mover+mod::wildpins::MoverFallLeast,&none,4);}
    return high;}
// Nothing hurts him, or as before: only the flags set here are taken back.
void Runtime::wildSafe(uint64_t porter,bool on){
    auto& w=*wild;namespace gm=mod::godmode;if(!sampler||(!on&&!w.safeBits)||!liveWriteReady())return;
    if(w.safePins<0){w.safePins=gm::pins(*sampler);if(!w.safePins)note("WILD he can be hurt as he lands: the game's flags are not where this build has them\n");}
    const auto p=w.safePins?gm::porter(*sampler,porter):std::nullopt;if(!p){if(!on)w.safeBits=0;return;}
    if(on){if(w.safeParams!=p->params){w.safeParams=p->params;w.safeBits=0;}
        const uint32_t miss=gm::Held&~p->flags;if(!miss)return;
        w.safeBits|=miss;const uint32_t f=p->flags|gm::Held;liveWrite(p->params+gm::FlagWord,&f,4);}
    else{if(p->params==w.safeParams&&!godmode.isOn()){const uint32_t f=p->flags&~w.safeBits;if(f!=p->flags)liveWrite(p->params+gm::FlagWord,&f,4);}w.safeBits=0;}}
// A flight is no reason for his BB to be upset (it would be poisoned after some of them): its stress does not rise while he is in the air or has just come down.
void Runtime::wildBaby(uint64_t porter,bool on){
    auto& w=*wild;if(!on){w.baby.reset();return;}
    const auto at=sampler&&liveWriteReady()?mod::gearlook::stressAt(*sampler,porter):std::nullopt;float is=0;if(!at||!sampler->read(*at,&is,4)||!std::isfinite(is)||is<0){w.baby.reset();return;}
    if(!w.baby||is<=*w.baby)w.baby=is;else liveWrite(*at,&*w.baby,4);
    // To the game his landing is a fall, and what comes of that goes on for seconds after it (live 2026-12-26): it is over before it counts. What else is about, a gazer, stays.
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
    if(const auto seen=mod::gearlook::worries(*sampler,porter);seen.lock&&!seen.all.empty()&&TryAcquireSRWLockExclusive(reinterpret_cast<PSRWLOCK>(seen.lock))){
        const float none=0;for(auto& q:mod::gearlook::worries(*sampler,porter).all)if(q.kind==mod::gearlook::WorryDeed){liveWrite(q.at,&none,4);noteLimited("wild-baby",3000,"WILD the BB is spared "+std::to_string(q.rate)+" a second for "+std::to_string(q.left)+" s");}
            else noteLimited("wild-baby-"+std::to_string(q.kind),10000,"WILD something else upsets the BB: kind "+std::to_string(q.kind)+", "+std::to_string(q.rate)+" a second for "+std::to_string(q.left)+" s");
        ReleaseSRWLockExclusive(reinterpret_cast<PSRWLOCK>(seen.lock));}
#endif
}
void Runtime::wildWorld(std::optional<float> factor){
    if(!wildReady()||!liveWriteReady())return;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
    auto& w=*wild;namespace wp=mod::wildpins;uint64_t world=0;float now=0;if(!sampler->read(sampler->base+wp::World,&world,8)||!world||!sampler->read(world+wp::WorldFactor,&now,4)||!std::isfinite(now))return;
    if(factor){if(!w.worldWas)w.worldWas=now;const float f=std::clamp(*factor,0.f,5.f);if(f!=now){liveWrite(world+wp::WorldFactor,&f,4);reinterpret_cast<void(*)(uint64_t)>(sampler->base+wp::WorldTell)(world);}w.world=f;}
    else if(w.worldWas){liveWrite(world+wp::WorldFactor,&*w.worldWas,4);reinterpret_cast<void(*)(uint64_t)>(sampler->base+wp::WorldTell)(world);w.worldWas.reset();w.world.reset();}
#else
    (void)factor;
#endif
}
void Runtime::wildSees(const std::array<double,9>& r){if(wild)wild->look=std::array<double,2>{std::atan2(r[3],r[4])*Deg,std::asin(std::clamp(r[5],-1.,1.))*Deg};}   // the camera's rows: right, forward, up
void Runtime::wildStop(const char* why){
    if(!wild)return;
    auto& w=*wild;
    if(w.held){   // not from where he is in the air: on the ground under him
        if(w.leaper.flying()&&passengerApi.move){const auto& p=w.leaper.at();const auto g=groundUnder(p[0],p[1],p[2]);if(g.found&&g.z<p[2]){mod::puppet::Transform t;t.position={p[0],p[1],double(g.z)};t.rotation=facing(w.leaper.yaw());passengerApi.move(w.porter,t);}}
        if(passengerApi.release)passengerApi.release(w.porter);w.held=false;w.lightUntil=mod::nowMs()+LightMs;note((std::string("WILD set down: ")+why+"\n").c_str());}
    w.standsUntil=0;
    w.leaper.stop();if(mod::nowMs()>=w.lightUntil){if(w.weighed)wildWeight(w.porter,std::nullopt);if(w.safeBits)wildSafe(w.porter,false);}
    wildNumbers(0,mod::truckworks::Want());w.machine.reset();w.vehicle=0;
}
mod::truckworks::Mem Runtime::wildMemory(){
    return {[this](uint64_t a,void* o,size_t n){return sampler&&sampler->read(a,o,n);},[this](uint64_t a,const void* s,size_t n){return liveWrite(a,s,n);}};}
// A body drawn k times its size (animpose.h size): its model's root. All it wears and carries hangs on its joints and comes with it, but for the scanner on
// the shoulder, which the game puts there itself. How many models have a size now, or -1.
int Runtime::sizeBody(uint64_t entity,float k){
    namespace ge=mod::game::Entity;uint64_t model=0;if(!entity||!sampler||!animHookUp()||!sampler->read(entity+ge::Model,&model,8)||!model)return -1;
    auto* h=mod::animpose::hook();if(!h||!h->size(model,entity,k))return -1;
    uint64_t child=0;sampler->read(entity+ge::FirstChild,&child,8);
    for(int n=0;child&&n<160;++n){uint64_t vt=0,own=0;if(!sampler->read(child,&vt,8))break;
        if(vt==sampler->base+mod::game::DSOdradekArmEntity::Vtable&&sampler->read(child+ge::Model,&own,8)&&own){h->size(own,child,k);break;}
        if(!sampler->read(child+ge::NextSibling,&child,8))break;}
    return int(h->sized());}
// Thrown from there, whatever threw him: he flies like one who leaps, and comes down unhurt.
void Runtime::letDown(const std::string& why){   // what he stands on goes: he comes down unhurt, however high up that was. At the wheel nothing hurts him until he is down
    const auto me=anchorNow();const uint64_t now=mod::nowMs();if(!me.entity||!me.pose.available||inEvent)return;
    wildReady();wild->softUntil=now+SoftMs;if(!(localVehicle.riding&&localVehicle.at+1500>now)&&!wildHeld())wildToss(me.pose.position,{0,0,3});   // (a little up: in this frame the floor is still there for whoever asks, and he would have landed on it)
    note(("WILD he is let down: "+why+"\n").c_str());}
void Runtime::wildToss(const std::array<double,3>& from,const std::array<double,3>& speed){
    wildReady();auto& w=*wild;const auto me=anchorNow().entity;if(!me||!passengerReady()||!passengerApi.hold||inEvent)return;
    w.porter=me;w.leaper.toss(from,speed);mod::puppet::Transform t;t.position=from;t.rotation=facing(w.leaper.yaw());w.held=passengerApi.hold(me,t);w.top=from[2];w.standsUntil=0;}
// A fault in it is said, and he is given back: half a frame would be a flight without its safety (live w4, w5).
// The others see his strand until they hear that it is gone: however it ended (he let go, went through a portal, was shoved, a cutscene began).
void Runtime::wildStrandOver(){if(!wild||!wild->strandTold||wild->leaper.strand())return;wild->strandTold=false;cardsAt=0;if(jobGlue)jobGlue->strand(mod::shove::NoStrand);note("WILD the strand is gone\n");}
void Runtime::wildFrame(){
    wildStrandOver();
    try{beastFrame(mod::nowMs());}catch(const std::exception& e){noteLimited("beast-frame",10000,std::string("BEAST stopped: ")+e.what());beastFault();}
    try{beastRiders();}catch(const std::exception& e){noteLimited("beast-riders",10000,std::string("BEAST riders stopped: ")+e.what());}
    try{giantsFrame(mod::nowMs());}catch(const std::exception& e){noteLimited("giants-frame",10000,std::string("GIANT stopped: ")+e.what());if(giants){try{giantsCamera(1,mod::nowMs());}catch(...){}giantsEnd();}}
    try{wildOthers();wildStep();partyFrame(mod::nowMs());}catch(const std::exception& e){noteLimited("wild-frame",10000,std::string("WILD stopped: ")+e.what());try{wildStop("a fault");}catch(...){}}}
// He is put somewhere else now: whatever carried him through the air is over.
void Runtime::wildDrop(){
    if(!wild)return;
    auto& w=*wild;if(w.held&&passengerApi.release)passengerApi.release(anchorNow().entity);
    w.held=false;w.lightUntil=mod::nowMs()+LightMs;w.leaper.stop();}
std::optional<Runtime::WildFlight> Runtime::wildFlight() const {if(!wild||!wild->leaper.flying())return std::nullopt;return WildFlight{wild->leaper.at(),wild->leaper.speed(),wild->leaper.yaw()};}
std::optional<mod::overlay::Cord> Runtime::wildCord() const {
    if(!wild||!wild->leaper.strand())return std::nullopt;
    const auto& l=wild->leaper;const auto r=l.rows();mod::overlay::Cord c;for(size_t i=0;i<3;++i)c.from[i]=l.at()[i]+r[6+i]*1.25+r[3+i]*.22;c.to=l.anchor();return c;}   // from his chest
bool Runtime::wildRoped() const {return wild&&wild->leaper.roped();}
bool Runtime::wildHeld() const {return wild&&(wild->held||wild->leaper.flying());}
void Runtime::wildStep(){
    if(!wild||!sampler)return;
    auto& w=*wild;const uint64_t us=mod::nowUs();const double dt=w.frameAt&&us>w.frameAt?std::min(.1,double(us-w.frameAt)/1e6):0;w.frameAt=us;const uint64_t now=mod::nowMs();
    if(beastSits()){const auto me=anchorNow();if(me.entity&&!inEvent){w.porter=me.entity;wildSafe(me.entity,true);}return;}   // he sits on a monster, or is it: its strikes, its tar and whoever shoots at it do not reach him
    const bool shield=picksGive(mod::pickkinds::Id::Shield)>0||now<w.softUntil;   // nothing hurts him for a while
    if(!shield&&!w.can&&!w.held&&!w.lightUntil&&w.job.empty()&&w.fields.empty()&&!w.parts.parts&&w.want.nothing()&&!w.weight&&!w.weighed&&!w.safeBits&&w.works.empty()&&w.stride==1&&now>=w.traceUntil)return;
    const auto anchor=anchorNow();
    if(!anchor.entity)return;   // a load, or not to be read just now: what was changed is given back when he is there again, or went with his world
    if(w.porter&&w.porter!=anchor.entity){w.held=false;w.weighed=0;w.leaper.stop();w.safeBits=0;w.works.clear();w.drawn.clear();w.machine.reset();w.vehicle=0;w.carriers.clear();}   // another world: nothing to give back
    if(inEvent||!cache.available||rider.riding()){if(w.held||w.weighed||w.safeBits||!w.works.empty())wildStop(inEvent?"a game event":"he rides along");return;}
    w.porter=anchor.entity;
    if(localVehicle.riding&&localVehicle.entity&&localVehicle.at+1500>now){if(w.held)wildStop("he drives");if(shield||w.safeBits)wildSafe(anchor.entity,shield);wildDrive(dt,now);return;}
    if(w.vehicle){if(w.job.empty()){wildNumbers(0,mod::truckworks::Want());}else if(auto i=w.works.find(w.vehicle);i!=w.works.end()){auto rest=w.want;rest.unbound=false;wildNumbers(w.vehicle,rest);}w.machine.reset();w.vehicle=0;}   // parked it keeps its wheels, and nothing else
    if(!passengerReady()||!passengerApi.move)return;
    // ---- Sam on his own feet, or in the air.
    const auto pose=mod::puppet::readEntityPose(*sampler,anchor.entity);if(!pose.available||!pose.coherent)return;
    const auto ray=rays();mod::leap::World world;
    if(ray){
        world.hit=[&ray](const mod::leap::Vec3& a,const mod::leap::Vec3& b)->std::optional<mod::leap::Vec3>{const auto h=ray(a,b,mod::groundz::WalkLayer);if(!h||h->empty())return std::nullopt;
            const mod::groundz::Hit* best=nullptr;double least=1e18;for(auto& q:*h){const double d=std::pow(q.at[0]-a[0],2)+std::pow(q.at[1]-a[1],2)+std::pow(q.at[2]-a[2],2);if(d<least){least=d;best=&q;}}return best->at;};
        const double deep=w.leaper.strand()||w.leaper.roped()?45:9;                                        // on a strand: soon enough to come over it
        world.ground=[&ray,deep](double x,double y,double z)->std::optional<double>{const auto h=ray({x,y,z},{x,y,z-deep},mod::groundz::WalkLayer);if(!h||h->empty())return std::nullopt;double top=-1e18;for(auto& q:*h)top=std::max(top,q.at[2]);return top;};}
    if(w.stride!=1&&!w.held){   // the way his own legs took him since the last frame, so many times over: along the ground, up to the next wall
        auto to=pose.position;const double x=to[0]-w.strode[0],y=to[1]-w.strode[1],v=dt>0?std::hypot(x,y)/dt:0,k=w.stride-1;
        if(w.strodeAt&&us-w.strodeAt<200000&&v>.3&&v<14&&ray){const std::array<double,3> next{to[0]+x*k,to[1]+y*k,to[2]+1};const auto wall=ray({to[0],to[1],to[2]+1},next,mod::groundz::WalkLayer);const auto here=world.ground(to[0],to[1],to[2]+1.4),there=world.ground(next[0],next[1],to[2]+1.4);
            if(wall&&wall->empty()&&here&&there&&std::fabs(*there-*here)<1.4){to={next[0],next[1],to[2]+*there-*here};
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                if(w.strideHow==1){mod::puppet::Transform t=mod::puppet::transform(pose);t.position=to;if(passengerApi.exactSeat)passengerApi.exactSeat(anchor.entity,t);}
                else{mod::bossapi::Transform t{};if(sampler->read(anchor.entity+mod::game::Entity::Position,t.position,24)&&sampler->read(anchor.entity+mod::game::Entity::Rotation,t.basis,36)){for(size_t i=0;i<3;++i)t.position[i]=to[i];
                    reinterpret_cast<void(*)(uint64_t,const mod::bossapi::Transform*)>(sampler->base+(w.strideHow==2?mod::spectate::SetWorldTransformRva:mod::bossapi::SetTransform))(anchor.entity,&t);}}
#endif
            }}
        w.strode=to;w.strodeAt=us;}
    mod::leap::In in;
    const auto* job=jobGlue?jobGlue->runner():nullptr;const auto goal=now<w.swingUntil&&job?job->target():std::nullopt;   // the lab: he swings to the job's next place by himself
    if(goal){const auto& q=goal->second;in=w.swinger.step(w.leaper,w.leaper.flying()?w.leaper.at():pose.position,{q.x,q.z,q.y},w.tune,world,dt);}
    else if(now<w.pressUntil+80){in=w.press;const bool still=now<w.pressUntil;in.jump=still&&!w.press.strand;in.strand=still&&w.press.strand;}   // (let go it still goes the way the line said)
    else{
        const auto pad=flyPad();const bool busy=chatTyping.load()||statusOpen||listKey.load();
        auto stick=[](int16_t v){const double x=v/32767.0,d=.22;return std::fabs(x)<d?0.:(x>0?x-d:x+d)/(1-d);};
        if(pad.buttons||std::abs(pad.lx)>9000||std::abs(pad.ly)>9000||std::abs(pad.rx)>9000)w.padAt=now;
        in.jump=!busy&&(rawKeyDown(0x20)||(pad.buttons&0x4000));
        in.forward=std::clamp((rawKeyDown('W')?1.:0)-(rawKeyDown('S')?1.:0)+stick(pad.ly),-1.,1.);in.right=std::clamp((rawKeyDown('D')?1.:0)-(rawKeyDown('A')?1.:0)+stick(pad.lx),-1.,1.);
        if(w.look){in.yaw=(*w.look)[0];in.pitch=(*w.look)[1];}else in.yaw=std::atan2(pose.rotation[3],pose.rotation[4])*Deg;}
    auto tune=w.tune;if(!w.can)tune.metres=tune.strand=0;
    // The strand: the jump key once more in the air, his own jump's too, held as long as he hangs on it.
    if(tune.strand>0){
        const auto low=world.ground?world.ground(pose.position[0],pose.position[1],pose.position[2]+.5):std::nullopt;const bool aloft=w.leaper.flying()||!low||pose.position[2]-*low>.4;
        if(in.jump&&!w.jumpWas&&aloft)w.wants=true;
        if(!in.jump)w.wants=false;
        in.strand|=w.wants;if(arenaCamera&&now>=w.pressUntil+80&&!goal)in.eye=arenaEye;
        if(now>=w.markAt+120&&!w.leaper.strand()){w.markAt=now;w.mark=mod::leap::Leaper::aim(w.leaper.flying()?w.leaper.at():pose.position,in,tune,world);}
        if(w.leaper.strand())w.mark.reset();}
    else w.mark.reset();
    w.jumpWas=in.jump;
    // Somebody put him somewhere else while he flew (brought to a friend, sent back to a start): that is where he is now.
    if(w.held&&w.leaper.flying()){const auto& at=w.leaper.at();const auto& v=w.leaper.speed();const double off=std::sqrt(std::pow(pose.position[0]-at[0],2)+std::pow(pose.position[1]-at[1],2)+std::pow(pose.position[2]-at[2],2)),speed=std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
        w.away=off>12+speed*.2?w.away+1:0;if(w.away>=2){w.away=0;note(("WILD he was put "+std::to_string(int(off))+" m away: the flight is over\n").c_str());if(passengerApi.release)passengerApi.release(anchor.entity);w.held=false;w.lightUntil=now+LightMs;w.leaper.stop();return;}}
    else w.away=0;
    const mod::leap::Vec3 sam=pose.position,here=w.leaper.flying()?w.leaper.at():sam;const auto pull=mod::field::at(w.fields,here,w.leaper.speed());
    w.inWell=pull.sling>0&&w.leaper.flying();
    in.out=!chatTyping.load()&&(rawKeyDown('C')||(flyPad().buttons&0x2000));
    if(w.leaper.strand()&&!w.hook.empty()){if(const auto* is=moversIs(w.hook))w.leaper.anchor(mod::motion::from(*is,w.hookAt).position);else w.hook.clear();}
    if(party)in.tie=partyTie(now,here,world,dt);
    const auto o=w.leaper.step(dt,sam,in,tune,world,pull);
    if(o.held||o.pulled){cardsAt=0;note((std::string("WILD the rope ")+(o.held?"holds him":"pulls him back")+", "+std::to_string(int(std::sqrt(std::pow(w.leaper.at()[0]-(in.tie?in.tie->to[0]:0),2)+std::pow(w.leaper.at()[1]-(in.tie?in.tie->to[1]:0),2)+std::pow(w.leaper.at()[2]-(in.tie?in.tie->to[2]:0),2))))+" m from its other end\n").c_str());}
    auto place=[&]{mod::puppet::Transform t;t.position=w.leaper.at();const auto r=w.leaper.rows();for(size_t i=0;i<9;++i)t.rotation[i]=float(r[i]);return t;};
    if(o.loaded){w.held=w.held||passengerApi.hold(anchor.entity,place());w.cannon.clear();double least=9;   // which one it is: its barrel follows his look
        if(const auto* run=jobGlue?jobGlue->runner():nullptr;run&&!w.job.empty())for(auto& x:run->job().objects)if(x.force==mod::forcekinds::of(mod::forcekinds::Id::Cannon).name){const double d=std::hypot(x.spawn.at.x-sam[0],x.spawn.at.z-sam[1]);if(d<least){least=d;w.cannon=x.id;w.cannonAt={x.spawn.at.x,x.spawn.at.z,x.spawn.at.y};}}
        w.loadedAt=now;note((std::string("WILD into the cannon")+(w.held?"":" (not held)")+"\n").c_str());}
    if(w.leaper.barrel()){if(w.held&&!passengerApi.move(anchor.entity,place())&&passengerApi.state&&!passengerApi.state(anchor.entity))w.held=passengerApi.hold(anchor.entity,place());
        if(!w.cannon.empty()&&scenerySet)for(auto& q:mod::rig::cannon(w.cannonAt,w.leaper.yaw(),w.leaper.aim()))if(const auto* k=mod::scenerykinds::find(std::string(mod::scenerykinds::Prefix)+q.kind))
            scenerySet->carry(w.cannon+"/"+q.id,mod::rig::origin(q.at,k->x,k->y,-double(k->up),k->h,q.scale));}
    if(o.fired){w.firedAt=now;const auto r=w.leaper.rows();const auto& p=w.leaper.at();w.muzzle[0]={p[0]-r[6]*.4,p[1]-r[7]*.4,p[2]-r[8]*.4};w.muzzle[1]={r[6],r[7],r[8]};note("WILD fired\n");}
    w.asked=in;if(o.left&&w.can)w.leapt=true;
    if(o.caught){   // what it holds on to may go on: a ship, a platform
        const auto& a=w.leaper.anchor();w.hook=moversMet({w.leaper.at()[0],w.leaper.at()[1],w.leaper.at()[2]+1.1},a);mod::puppet::Transform t;t.position=a;t.rotation=mod::puppet::turned(0);if(const auto* is=w.hook.empty()?nullptr:moversIs(w.hook))w.hookAt=mod::motion::on(*is,t);}
    if(o.caught){w.hung=w.strandTold=true;w.swung+=w.leaper.swings();cardsAt=0;if(jobGlue)jobGlue->strand(mod::shove::strandWord({w.leaper.at()[0],w.leaper.at()[1],w.leaper.at()[2]+1.25},w.leaper.anchor()));note(("WILD a strand of "+std::to_string(int(w.leaper.rope()))+" m, "+(w.leaper.swings()?"he swings":"it pulls him")+"\n").c_str());}
    wildStrandOver();
    if(o.left||o.again){if(!w.held){w.held=passengerApi.hold(anchor.entity,place());w.top=sam[2];}
        note(("WILD leaves the ground at "+std::to_string(int(std::sqrt(std::pow(w.leaper.speed()[0],2)+std::pow(w.leaper.speed()[1],2)+std::pow(w.leaper.speed()[2],2))*3.6))+" km/h"+(o.again?" again":"")+(w.held?"":" (not held)")+"\n").c_str());}
    if(w.leaper.flying()){w.top=std::max(w.top,w.leaper.at()[2]);if(w.held&&!passengerApi.move(anchor.entity,place())&&passengerApi.state&&!passengerApi.state(anchor.entity))w.held=passengerApi.hold(anchor.entity,place());}
    if(w.leaper.flying()||w.leaper.barrel())w.standsUntil=0;
    else if(w.held&&!o.landed&&now>=w.standsUntil){passengerApi.release(anchor.entity);w.held=false;w.lightUntil=now+LightMs;}   // he has stood there for a moment
    if(o.landed){if(w.held){passengerApi.move(anchor.entity,place());w.standsUntil=now+StandMs;}
        note(("WILD lands at "+std::to_string(int(o.fall*3.6))+" km/h, "+std::to_string(int(w.top-w.leaper.at()[2]))+" m under the top\n").c_str());}
    // His weight on his own feet: the place's, or what the lab says.
    if(w.lightUntil&&now>=w.lightUntil)w.lightUntil=0;   // (held again meanwhile: that alone keeps him)
    wildSafe(anchor.entity,w.held||w.lightUntil||shield);
    {const auto low=!w.held&&world.ground?world.ground(sam[0],sam[1],sam[2]+.5):std::nullopt;if(w.held||!low||sam[2]-*low>1.2)w.upUntil=now+1500;}   // in the air: a fall of his own as well
    wildBaby(anchor.entity,now<w.upUntil);
    if(w.held||w.lightUntil){const double high=wildFall(anchor.entity,w.held?w.leaper.at():sam);w.fell=std::max(w.fell,high);}
    if(o.landed||(w.lightUntil&&now+20>=w.lightUntil)){const auto p=mod::godmode::porter(*sampler,anchor.entity);std::ostringstream t;t<<"WILD the game counted a fall of "<<w.fell<<" m; flags "<<std::hex<<(p?p->flags:0)<<std::dec<<", blood "<<(p?p->blood:-1)<<"\n";note(t.str().c_str());if(!o.landed)w.fell=0;}
    if(w.held||w.lightUntil)wildWeight(anchor.entity,0.f);
    else if(w.weight)wildWeight(anchor.entity,w.weight);else if(pull.weight!=1)wildWeight(anchor.entity,float(pull.weight));else if(w.weighed)wildWeight(anchor.entity,std::nullopt);
    if(now<w.traceUntil&&now>=w.tracedAt+100){w.tracedAt=now;std::ostringstream t;t<<std::fixed<<std::setprecision(2)<<"WILD sam "<<sam[0]<<" "<<sam[1]<<" "<<sam[2]<<" phase "<<int(w.leaper.phase())<<" at "<<w.leaper.at()[0]<<" "<<w.leaper.at()[1]<<" "<<w.leaper.at()[2]<<" held "<<w.held
            <<" mover "<<(passengerApi.state?int(passengerApi.state(anchor.entity)):-1)<<" weight "<<pull.weight;
        {const auto at_=mod::gearlook::stressAt(*sampler,anchor.entity);float is=-1;if(at_)sampler->read(*at_,&is,4);t<<" baby "<<std::setprecision(4)<<is<<" held "<<(w.baby?1:0)<<"\n";}note(t.str().c_str());}
}
void Runtime::wildDrive(double dt,uint64_t now){
    auto& w=*wild;if(!driveReady()||!driveApi->own||!driveApi->setOwn||!liveWriteReady())return;
    const uint64_t e=localVehicle.entity;if(w.vehicle!=e){w.machine.reset();w.vehicle=e;}
    if(w.changes){   // one machine, one shape at a time: a press goes on to the next
        const bool key=!chatTyping.load()&&(rawKeyDown('M')||(flyPad().buttons&0x40));   // M: the game has none of its own there (G is its scope)
        if(key&&!w.changeKey&&w.changer.next(w.has,w.last.air)){w.shown=mod::changer::name(w.changer.shape());w.shownAt=now;if(w.changer.shape()!=mod::changer::Shape::Wings)w.machine.fold(false);note(("WILD it changes: "+w.shown+"\n").c_str());}
        w.changeKey=key;w.changer.step(dt,w.has);w.parts.parts=w.changer.parts(w.has);w.want=wheelsOf(w.changer.wheels());}
    // Its numbers first: they are its own data and need no body that is awake (live w1: a parked truck kept the old wheels).
    auto want=w.want;want.unbound|=w.parts.parts&&(w.last.flame>0||w.machine.wings()>0||w.last.speed>25);
    wildNumbers(e,want);
    const auto own=driveApi->own(e,localVehicle.kind);const auto pose=driveApi->pose(e);if(!pose)return;
    if(!own){   // what it is given could not be read in this moment: what it carries goes along all the same
        noteLimited("wild-own",5000,"WILD his vehicle's inputs could not be read");
        if(auto i=w.carriers.find(e);i!=w.carriers.end()&&i->second.at){auto& c=i->second;mod::puppet::Transform t;t.position=pose->position;t.rotation=pose->rotation;
            if(w.last.set)for(size_t k=0;k<3;++k)t.position[k]+=w.last.v[k]*dt;c.at=t;wildCarry(e);}
        return;}
    if(own->odd&&driveOddNoted<8){++driveOddNoted;note(mod::drivenative::oddLine(*own).c_str());}
    decltype(own->body)::value_type still{};const auto& body=own->body?*own->body:still;   // a parked one sleeps: it stands, and the first velocities wake it
    mod::machine::Body b;b.at=pose->position;for(size_t i=0;i<9;++i)b.rows[i]=double(pose->rotation[i]);for(size_t i=0;i<3;++i){b.v[i]=double(body.vel[i]);b.w[i]=double(body.ang[i]);}
    float f[4];std::memcpy(f,own->inputs.bytes.data(),sizeof f);   // the game's own: throttle, steering, brake, booster (over 1 while it burns; live w1)
    mod::machine::Hands h;h.throttle=std::clamp(double(f[0]),0.,1.);h.steer=std::clamp(double(f[1]),-1.,1.);h.brake=std::clamp(double(f[2]),0.,1.);h.boost=f[3]>1.000001f||(w.parts.parts&mod::machine::Jets&&rawKeyDown(0x10));   // jets need no battery
    const bool out=w.machine.wings()>.5;
    if(now<w.handsUntil)h=w.hands;
    else if(out){const auto pad=flyPad();auto stick=[](int16_t v){const double x=v/32767.0,d=.15;return std::fabs(x)<d?0.:(x>0?x-d:x+d)/(1-d);};
        h.pitch=std::clamp(-stick(pad.ly)+(rawKeyDown('S')?1.:0)-(rawKeyDown('W')?1.:0),-1.,1.);h.roll=std::clamp(stick(pad.lx)+(rawKeyDown('D')?1.:0)-(rawKeyDown('A')?1.:0),-1.,1.);h.steer=0;
        h.brake=pad.leftTrigger/255.;h.throttle=1;h.boost|=rawKeyDown(0x10);}
    // The ground under it, from a little over its wheels down; its slope from two more places.
    mod::machine::Under g;const auto ray=rays();const auto right=mod::machine::row(b.rows,0),nose=mod::machine::row(b.rows,1);
    if(ray){auto under=[&](double ahead,double aside)->std::optional<double>{const mod::groundz::Vec3 a{b.at[0]+nose[0]*ahead+right[0]*aside,b.at[1]+nose[1]*ahead+right[1]*aside,b.at[2]+.35};const auto hit=ray(a,{a[0],a[1],a[2]-60},mod::groundz::WalkLayer);
            if(!hit||hit->empty())return std::nullopt;double top=-1e18;for(auto& q:*hit)top=std::max(top,q.at[2]);return top;};
        if(const auto z=under(0,0)){g.found=true;g.gap=std::max(0.,b.at[2]-*z);if(g.gap<12){const auto y=under(2,0),x=under(0,1.2);if(y&&x){const mod::machine::Vec3 u{nose[0]*2,nose[1]*2,*y-*z},s{right[0]*1.2,right[1]*1.2,*x-*z};auto n=mod::machine::cross(s,u);const double l=mod::machine::length(n);if(l>1e-6&&n[2]/l>.2)g.normal={n[0]/l,n[1]/l,n[2]/l};}}}}
    // The wings swing out by themselves once it is fast enough for them, and in again when it has landed and slowed down.
    if(w.parts.parts&mod::machine::Wings&&now>=w.handsUntil){const double kmh=w.last.speed*3.6;if(!w.machine.out()&&kmh>65){w.machine.fold(true);note("WILD the wings go out\n");}
        else if(w.machine.out()&&kmh<38&&!w.last.air){w.machine.fold(false);note("WILD the wings go in\n");}}
    if(w.last.air&&w.machine.wings()>.9)w.flew=true;
    auto o=w.machine.step(dt,b,h,w.parts,g,mod::field::at(w.fields,b.at,b.v));w.last=o;
    {auto& c=w.carriers[e];c.kind=localVehicle.kind;c.parts=w.changes?w.has.parts:w.parts.parts;c.wings=o.wings;c.flame=o.flame;mod::puppet::Transform t;t.position=pose->position;t.rotation=pose->rotation;
        // The picture is made after the next step of the physics: what it carries goes where it will be then, or it trails behind (live w6: metres at 170 km/h).
        for(size_t i=0;i<3;++i)t.position[i]+=(o.set?o.v[i]:b.v[i])*dt;c.at=t;wildCarry(e);}
    if(o.set)driveApi->setOwn(e,localVehicle.kind,{float(o.v[0]),float(o.v[1]),float(o.v[2])},{float(o.w[0]),float(o.w[1]),float(o.w[2])});
    if(now<w.traceUntil&&now>=w.tracedAt+200){w.tracedAt=now;std::ostringstream t;t<<std::fixed<<std::setprecision(2)<<"WILD truck "<<b.at[0]<<" "<<b.at[1]<<" "<<b.at[2]<<" kmh "<<o.speed*3.6<<" v "<<b.v[0]<<" "<<b.v[1]<<" "<<b.v[2]<<" gap "<<(g.found?g.gap:-1)<<" wings "<<o.wings<<" flame "<<o.flame<<" carried "<<o.carried
            <<" nose "<<nose[0]<<" "<<nose[1]<<" "<<nose[2]<<" up "<<b.rows[8]<<" in "<<f[0]<<" "<<f[1]<<" "<<f[2]<<" "<<f[3]<<(own->body?"":" asleep")<<"\n";note(t.str().c_str());}
}
// A vehicle's own numbers and its wheels as they are drawn; vehicle 0: every one of them its own again.
void Runtime::wildNumbers(uint64_t vehicle,const mod::truckworks::Want& want){
    if(!wild||!sampler||!liveWriteReady())return;
    auto& w=*wild;const auto m=wildMemory();const auto base=sampler->base.address();
    if(!vehicle){const auto me=anchorNow().entity;if(!me)return;   // they stay listed: wildRigs gives them back, or they go with his world
        if(me==w.porter)for(auto& [e,k]:w.works){const unsigned n=k.found()?k.found()->wheels:0;k.release(m,base);if(n&&w.drawn.count(e))mod::truckworks::drawWheels(m,e,n,1);}w.works.clear();w.drawn.clear();return;}
    auto i=w.works.find(vehicle);if(want.nothing()&&i==w.works.end())return;
    if(i==w.works.end())i=w.works.emplace(vehicle,mod::truckworks::Works()).first;
    std::string why;if(!i->second.hold(m,vehicle,base,want,&why)){if(why!=w.said){w.said=why;note(("WILD its numbers: "+why+"\n").c_str());}if(want.nothing()){w.drawn.erase(vehicle);w.works.erase(i);}return;}
    if(want.wheels!=1){if(mod::truckworks::drawWheels(m,vehicle,i->second.found()->wheels,want.wheels))w.drawn[vehicle]=want.wheels;}
    else if(w.drawn.count(vehicle)){mod::truckworks::drawWheels(m,vehicle,i->second.found()->wheels,1);w.drawn.erase(vehicle);}
    if(want.nothing())w.works.erase(i);
}
// The pieces of one machine to where they belong now, and its flames.
void Runtime::wildCarry(uint64_t vehicle){
    auto& w=*wild;const auto i=w.carriers.find(vehicle);if(i==w.carriers.end()||!i->second.at)return;
    auto& c=i->second;const auto r=mod::rig::of(c.kind,c.parts,c.wings);
    if(w.rigs&&w.rigApi)for(auto& q:r.pieces)if(const uint64_t e=w.rigs->entity(std::to_string(vehicle)+"/"+q.id))if(const auto* k=mod::scenerykinds::find(std::string(mod::scenerykinds::Prefix)+q.kind))
        w.rigApi->move(e,mod::rig::origin(mod::rig::on(*c.at,q.at),k->x,k->y,-double(k->up),k->h,q.scale));
    // Its wagons go where it has been. Those that came off stay where they are.
    if(c.wagons){const uint64_t us=mod::nowUs();const double dt=c.trainAt&&us>c.trainAt?std::min(.5,double(us-c.trainAt)/1e6):0;c.trainAt=us;const auto& t=c.at->rotation;
        c.train.step(dt,c.at->position,{double(t[3]),double(t[4]),double(t[5])},c.wagons,c.kind==2?4.6:2.1);
        // What is in the way of his own view is far under the ground meanwhile (rig.h).
        const bool his=(vehicle==w.vehicle&&localVehicle.riding)||(rider.riding()&&rider.truck()==vehicle);const auto me=anchorNow();
        const bool looks=arenaCamera&&(his||(me.entity&&me.pose.available));mod::rig::Vec3 look=his?c.at->position:me.pose.position;look[2]+=1.2;if(!looks)c.veiled.clear();
        if(w.rigs&&w.rigApi)for(unsigned n=0;n<c.train.wagons().size();++n){const auto& g=c.train.wagons()[n];const bool was=c.veiled.count(n)!=0;
            const bool veiled=looks&&mod::rig::inTheWay(arenaEye,look,g.at,g.ahead,his?(was?1.5:1.):(was?.5:.2));if(veiled)c.veiled.insert(n);else c.veiled.erase(n);
            for(auto& q:mod::rig::wagon(n,g.at,g.ahead))if(const uint64_t e=w.rigs->entity(std::to_string(vehicle)+"/"+q.id))
                if(const auto* k=mod::scenerykinds::find(std::string(mod::scenerykinds::Prefix)+q.kind)){auto t=mod::rig::origin(q.at,k->x,k->y,-double(k->up),k->h,q.scale);if(veiled)t.position[2]-=400;w.rigApi->move(e,t);}}
        const unsigned gone=c.wagons-c.train.held();if(vehicle==w.vehicle&&gone>c.told){note(("WILD "+std::to_string(gone-c.told)+" wagons came off, "+std::to_string(c.train.held())+" left\n").c_str());jobSay(c.train.held()?std::to_string(c.train.held())+" wagons left.":"All wagons are gone.");}
        c.told=gone;}
    c.flames.clear();{if(c.flame>.02)for(auto& f:r.flames){mod::puppet::Transform l;l.position=f.at;l.rotation={1,0,0,0,1,0,0,0,1};mod::overlay::Flame o;o.at=mod::rig::on(*c.at,l).position;
            for(size_t n=0;n<3;++n)o.back[n]=-double(c.at->rotation[3+n]);o.wide=float(f.wide);o.length=float(f.longest*c.flame);c.flames.push_back(o);}}
}
// Every frame: the tar of a job, where it is now (tarsea.h).
void Runtime::wildSea(){
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
    auto& w=*wild;const uint64_t us=mod::nowUs();const double dt=w.seaAt&&us>w.seaAt?std::min(.1,double(us-w.seaAt)/1e6):0;w.seaAt=us;
    const auto me=anchorNow();const auto* run=jobGlue?jobGlue->runner():nullptr;const bool runs=run&&run->state()==mod::jobs::State::Running&&run->job().tar.on;
    if((!runs&&!w.seaLab&&!w.sea.on())||!me.entity||!me.pose.available)return;
    const auto& at=me.pose.position;std::optional<mod::tarsea::Disc> disc=w.seaLab;
    if(runs){const auto t=run->tar();disc.reset();
        if(t.radius){const auto& p=run->job().start.at;if(*t.radius>0)disc=mod::tarsea::Disc{{p.x,p.z,at[2]},*t.radius};}   // a job's places are y up
        else if(t.ground)disc=mod::tarsea::Disc{at,mod::tarsea::All};
        else if(t.level)disc=w.shore.step(dt,at,*t.level,[&](double x,double y)->std::optional<double>{const auto g=groundUnder(x,y,at[2]+30);if(g.found)return double(g.z);return std::nullopt;});}
    else w.shore.forget();
    uint64_t world=0,vt=0;if(!sampler->read(sampler->base+mod::tarsea::World,&world,8)||!world){w.sea.forget();return;}
    if(world!=w.seaWorld){w.seaWorld=world;w.sea.forget();if(!disc)return;}
    float has[5]{};if(!sampler->read(world,&vt,8)||vt<sampler->base||vt-sampler->base>0x10000000||!sampler->read(world+mod::tarsea::Share,has,sizeof has)||!(has[0]>=0&&has[0]<=1)||!(has[1]>=0&&has[1]<=1e5f)||!(has[2]>=0&&has[2]<=1)){
        noteLimited("tar-sea",60000,"WILD the tar is not shown: the game's sea is not where this build has it\n");return;}
    const bool was=w.sea.on();w.sea.step(dt,disc,at,w.seaMost,[world](uint64_t o,const void* p,size_t n){std::memcpy(reinterpret_cast<void*>(world+o),p,n);});
    if(was!=w.sea.on())note(w.sea.on()?"WILD the tar comes\n":"WILD the tar is gone\n");
#endif
}
// Every frame: the machines he does not drive himself, where they are drawn now.
void Runtime::wildOthers(){
    if(!wild||!sampler)return;
    wildSea();
    if(wild->rigs&&wild->rigApi)for(auto& [id,at]:beastRocks(mod::nowMs()))if(const uint64_t e=wild->rigs->entity(id))wild->rigApi->move(e,rockPiece(at));
    for(auto& [e,c]:wild->carriers){if(e==wild->vehicle)continue;
        const auto p=mod::puppet::readEntityPose(*sampler,e);if(!p.available||!p.coherent)continue;
        const auto t=mod::puppet::transform(p);const bool stands=c.at&&c.at->position==t.position&&c.at->rotation==t.rotation&&!c.wagons&&c.flame<=0&&c.flames.empty()&&c.wings==c.shown;
        c.at=t;c.shown=c.wings;if(!stands||c.fresh){c.fresh=false;wildCarry(e);}}
}
// What his own machine has, for the others' games.
mod::drivewire::Extra Runtime::wildExtra() const {
    mod::drivewire::Extra x;if(!wild||!localVehicle.riding||!localVehicle.entity||wild->vehicle!=localVehicle.entity)return x;
    const auto& w=*wild;const auto c=w.carriers.find(w.vehicle);
    x.parts=uint8_t((w.changes?w.has.parts:w.parts.parts)&mod::drivewire::PartsMask);x.wheels=uint8_t(std::clamp(std::lround(w.want.wheels*10),long(mod::drivewire::WheelsLeast),long(mod::drivewire::WheelsMost)));
    if(c!=w.carriers.end())x.wagons=uint8_t(std::min(c->second.wagons,unsigned(mod::drivewire::WagonsMost)));
    x.wings=w.machine.wings();x.flame=w.last.flame;return x;}
// Every tick: which machines there are near him (the one he drives, and the job's that stand about), and their pieces made or taken away.
void Runtime::wildRigs(uint64_t now){
    if(!wild||!sampler)return;
    auto& w=*wild;const auto anchor=anchorNow();const auto* run=jobGlue?jobGlue->runner():nullptr;std::map<uint64_t,Wild::Carrier> keep;
    if(anchor.entity&&!w.job.empty()&&run)for(auto& v:jobVehicles)if(v.second.entity)for(auto& o:run->job().objects)if(o.id==v.first&&!o.machine.plain()){
        const auto* k=mod::vehiclekinds::find(o.vehicle);Wild::Carrier c;if(const auto had=w.carriers.find(v.second.entity);had!=w.carriers.end())c=had->second;
        c.kind=k?k->kind:uint8_t(2);c.parts=(o.machine.jets?mod::machine::Jets:0u)|(o.machine.wings?mod::machine::Wings:0u)|(o.machine.hover?mod::machine::Hover:0u);c.wheels=o.machine.wheels;c.wagons=o.machine.train;
        if(v.second.entity!=w.vehicle){c.wings=c.flame=0;if(c.wheels!=mod::forcekinds::WheelsOwn)wildNumbers(v.second.entity,wheelsOf(c.wheels*.1));const auto p=mod::puppet::readEntityPose(*sampler,v.second.entity);if(p.available&&p.coherent)c.at=mod::puppet::transform(p);}   // parked
        keep[v.second.entity]=c;}
    // The machines of the others: their games say what they have (drivewire.h), on the vehicle that shows them here. One that was left keeps what it had.
    unsigned machines=0,wagons=0;   // (whatever their games say: so many with parts, and so many wagons together)
    if(anchor.entity)for(auto& v:riderVehicles()){const auto h=v.owner?driveLast.find(v.owner):driveLast.end();if(h==driveLast.end()||h->second.extra.plain()||++machines>OthersMachines)continue;
        auto x=h->second.extra;x.wagons=uint8_t(std::min<unsigned>(x.wagons,OthersWagons-wagons));wagons+=x.wagons;const bool drives=now<h->second.at+1500;Wild::Carrier c;if(const auto had=w.carriers.find(v.entity);had!=w.carriers.end())c=had->second;
        if(!c.at||c.parts!=x.parts||c.wheels!=x.wheels||c.wagons!=x.wagons)note((std::string("WILD another player's machine:")+(x.parts&mod::machine::Jets?" jets":"")+(x.parts&mod::machine::Wings?" wings":"")+(x.parts&mod::machine::Hover?" cushion":"")+", "+std::to_string(x.wagons)+" wagons, wheels "+std::to_string(x.wheels)+"\n").c_str());
        c.kind=v.kind;c.parts=x.parts;c.wheels=x.wheels;c.wagons=x.wagons;c.wings=x.wings;c.flame=drives?x.flame:0;if(const auto p=mod::puppet::readEntityPose(*sampler,v.entity);p.available&&p.coherent)c.at=mod::puppet::transform(p);
        if(c.wheels!=mod::forcekinds::WheelsOwn)wildNumbers(v.entity,wheelsOf(c.wheels*.1));keep[v.entity]=c;}
    if(w.vehicle&&w.parts.parts&&localVehicle.riding)keep[w.vehicle]=w.carriers[w.vehicle];   // the lab gives any vehicle parts
    for(auto k=w.works.begin();k!=w.works.end();){const uint64_t e=(k++)->first;if(e!=w.vehicle&&!keep.count(e))wildNumbers(e,mod::truckworks::Want());}
    const auto rocks=beastRocks(now);
    w.carriers=std::move(keep);if(w.carriers.empty()&&rocks.empty()&&(!w.rigs||w.rigs->idle())){w.rigFirst.clear();return;}
    if(!w.rigs&&!w.rigTried){w.rigTried=true;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        try{w.rigApi=mod::scenery::nativeApi(*sampler,[this]{return anchorNow().entity;},[this](const std::string& t){note(t.c_str());});w.rigApi->changed={};w.rigs.emplace(*w.rigApi);}catch(const std::exception& e){note((std::string("WILD wings and jets are not shown: ")+e.what()+"\n").c_str());}
#endif
    }
    if(!w.rigs)return;
    std::vector<mod::scenery::Want> wants;
    for(auto& [e,c]:w.carriers){if(!c.at)continue;
        auto pieces=mod::rig::of(c.kind,c.parts,c.wings).pieces;for(auto& q:pieces)q.at=mod::rig::on(*c.at,q.at);
        for(unsigned n=0;n<c.train.wagons().size();++n)for(auto& q:mod::rig::wagon(n,c.train.wagons()[n].at,c.train.wagons()[n].ahead))pieces.push_back(std::move(q));
        for(auto& q:pieces){const auto* k=mod::scenerykinds::find(std::string(mod::scenerykinds::Prefix)+q.kind);if(!k)continue;
            const std::string id=std::to_string(e)+"/"+q.id;auto x=mod::scenery::want(id,*k,{0,0,0},0,0,0,true);const auto at=mod::rig::origin(q.at,k->x,k->y,-double(k->up),k->h,q.scale);
            // Until it stands it is asked for at one place: a place that moves would begin anew every time.
            const auto first=w.rigFirst.emplace(id,at).first;if(w.rigs->entity(id))first->second=at;else c.fresh=true;
            x.at=first->second;x.box={};wants.push_back(std::move(x));}}
    if(const auto* k=mod::scenerykinds::find(std::string(mod::scenerykinds::Prefix)+Rock))for(auto& [id,t]:rocks){auto x=mod::scenery::want(id,*k,{0,0,0},0,0,0,true);const auto at=rockPiece(t);
        const auto first=w.rigFirst.emplace(id,at).first;if(w.rigs->entity(id))first->second=at;x.at=first->second;x.box={};wants.push_back(std::move(x));}
    w.rigs->step(wants,anchor.pose.available?anchor.pose.position:std::array<double,3>{},anchor.entity,now,[this](const std::string& t){note(t.c_str());});
    for(auto i=w.rigFirst.begin();i!=w.rigFirst.end();){bool wanted=false;for(auto& x:wants)wanted|=x.id==i->first;if(wanted)++i;else i=w.rigFirst.erase(i);}
}
// What the overlay shows of it while he plays: the arc of the leap he gathers himself for, how fast and how high his machine is, and for a
// while after he got something new, how it is done.
bool Runtime::wildPaint(mod::overlay::Scene& scene,uint64_t now){
    if(!wild)return false;
    auto& w=*wild;bool any=beastPaint(scene,w.padAt&&now<w.padAt+15000);const bool drives=localVehicle.riding&&localVehicle.entity&&localVehicle.at+1500>now,pad=w.padAt&&now<w.padAt+15000;
    if((w.parts.parts||w.changes)&&drives){any=true;auto& g=scene.gauge;g.on=true;g.kmh=unsigned(std::lround(w.last.speed*3.6));g.heat=float(w.last.flame);g.wings=w.machine.wings()>.5;
        if(w.last.air&&w.machine.wings()>.5){const auto& at=localVehicle.position;const auto z=groundUnder(at[0],at[1],at[2]);g.metres=z.found?std::max(0,int(std::lround(at[2]-z.z))):0;}}
    // Tar that has risen over the ground, where the sea itself cannot be drawn: how high it stands, round him.
    if(const auto* run=jobGlue?jobGlue->runner():nullptr;run&&run->state()==mod::jobs::State::Running&&run->job().tar.on)if(const auto t=run->tar();t.level)if(const auto me=anchorNow();me.pose.available){
        const auto& at=me.pose.position;const double over=at[2]-*t.level;const auto g=over<45&&over>1?groundUnder(at[0],at[1],at[2]):mod::groundz::Ground{};   // (level with it the rings would lie across the whole picture)
        if(over<45&&over>1&&(!g.found||*t.level>double(g.z)+.8)){any=true;const uint32_t a=uint32_t(std::clamp(230-over*4,50.,230.));for(double q:{4.,10.,20.,34.}){mod::overlay::Ring r;r.at={at[0],at[1],*t.level};r.radius=float(q);r.color=(a<<24)|0xb79bff;r.width=2.5f;scene.rings.push_back(r);}}}
    if(!drives&&((w.leaper.phase()==mod::leap::Phase::Charge&&w.can)||w.leaper.barrel())){
        const auto ray=rays();mod::leap::World world;if(ray)world.hit=[&ray](const mod::leap::Vec3& a,const mod::leap::Vec3& b)->std::optional<mod::leap::Vec3>{const auto h=ray(a,b,mod::groundz::WalkLayer);if(!h||h->empty())return std::nullopt;
            const mod::groundz::Hit* best=nullptr;double least=1e18;for(auto& q:*h){const double d=std::pow(q.at[0]-a[0],2)+std::pow(q.at[1]-a[1],2)+std::pow(q.at[2]-a[2],2);if(d<least){least=d;best=&q;}}return best->at;};
        const auto p=mod::puppet::readEntityPose(*sampler,w.porter);
        if(p.available&&p.coherent){auto tune=w.tune;const auto arc=w.leaper.arc(p.position,w.asked,tune,world,24);any=true;
            mod::overlay::Line l;l.points=arc;l.color=0xffffe08b;l.width=3;l.flows=true;scene.lines.push_back(l);
            mod::overlay::Ring r;r.at=arc.back();r.at[2]+=.1;r.radius=2.2f;r.color=0xffffe08b;r.width=3;r.wall=1.4f;r.strong=true;scene.rings.push_back(r);
            const double m=std::hypot(arc.back()[0]-p.position[0],arc.back()[1]-p.position[1]);mod::overlay::Label t;t.at={arc.back()[0],arc.back()[1],arc.back()[2]+2};t.text=std::to_string(int(m+.5))+" m";t.color=0xffffe08b;t.icon=mod::icons::Launch;t.weight=1;scene.labels.push_back(t);}}
    if(!drives&&w.leaper.barrel()&&now<w.loadedAt+12000){scene.keys.push_back({pad?"X":keyName(0x20),"Fire"});scene.keys.push_back({pad?"B":"C","Climb out"});return true;}
    if(!drives&&w.inWell&&w.leaper.flying()){scene.keys.push_back({pad?"X":keyName(0x20),"Throw yourself out"});return true;}
    // In words, until he has done it once.
    const bool fresh=now<w.gainedAt+30000;
    if(drives&&w.changes&&(fresh||now<w.shownAt+4000)){scene.keys.push_back({pad?"L3":"M",now<w.shownAt+4000?w.shown:std::string("Changes its shape")});any=true;}
    if(fresh&&drives&&w.parts.parts){auto& k=scene.keys;if(w.parts.parts&mod::machine::Jets)k.push_back({"Booster","Jets"});
        if(w.parts.parts&mod::machine::Wings&&!w.flew){k.push_back({pad?"Stick back":"S","Take off, once the wings are out"});}
        any|=!k.empty();}
    else if(fresh&&!drives&&!beastSits()&&w.can&&!w.leapt){const std::string jump=pad?"X":keyName(0x20);auto& k=scene.keys;
        if(w.tune.metres>0)k.push_back({jump,"Hold, look where you want to go, let go"});
        if(w.tune.again)k.push_back({jump,"Again in the air"});
        if(w.tune.glide)k.push_back({jump,"Hold on the way down to glide"});
        any|=!k.empty();}
    if(!drives&&w.can&&w.tune.strand>0){   // what it would hold on to, and until he has done it once how
        if(w.mark){mod::overlay::Ring g;g.at=*w.mark;g.radius=.45f;g.color=0xff5ad1ff;g.width=2.5f;g.strong=true;scene.rings.push_back(g);any=true;}
        if(!w.hung&&now<w.gainedAt+60000){scene.keys.push_back({pad?"X":keyName(0x20),"Again in the air, and hold it: a strand to where you look"});any=true;}
        else if(w.leaper.hangs()){scene.keys.push_back({pad?"Stick":"W S","Up and down the strand"});any=true;}
        else if(w.leaper.strand()&&w.leaper.swings()&&w.swung<4){scene.keys.push_back({pad?"X":keyName(0x20),"Let go on the way up"});any=true;}}
    return any;
}
std::vector<mod::overlay::Flame> Runtime::wildFlames() const {
    std::vector<mod::overlay::Flame> v;if(!wild)return v;
    for(auto& c:wild->carriers)v.insert(v.end(),c.second.flames.begin(),c.second.flames.end());   // his own, and those of the others' machines
    if(const uint64_t t=mod::nowMs()-wild->firedAt;wild->firedAt&&t<420){const float k=1-float(t)/420.f;mod::overlay::Flame f;f.at=wild->muzzle[0];f.back=wild->muzzle[1];f.wide=.75f*(1.25f-k*.5f);f.length=6.5f*k;v.push_back(f);}   // the shot
    return v;}
std::optional<std::array<double,2>> Runtime::wildAim(const std::string& cannon) const {if(wild&&wild->leaper.barrel()&&wild->cannon==cannon)return std::array<double,2>{wild->leaper.yaw(),wild->leaper.aim()};return std::nullopt;}
// What the job he plays gives him: its forces and powers while it runs, and the machine of the job's vehicle he sits in. All of it ends with the run.
void Runtime::wildJob(){
    using St=mod::jobs::State;const auto* run=jobGlue?jobGlue->runner():nullptr;const bool on=run&&run->state()==St::Running&&!flyEditing&&(mod::jobs::wild(run->job())||picksAny());
    // Outside a run: what the server gives everyone (its rule `powers`). A run has only what its job gives.
    const bool everywhere=!on&&config.powers&&!flyEditing&&(!run||(run->state()!=St::Running&&run->state()!=St::Held&&run->state()!=St::Suspended));
    const std::string key=on?run->digest()+"/"+std::to_string(jobGlue->serial()):everywhere?std::string("everywhere"):std::string();
    if(key.empty()&&(!wild||wild->job.empty()))return;
    wildReady();auto& w=*wild;
    if(w.job!=key){
        // Over while he is in the air: he comes down first, and so does the machine he flies.
        if(!w.job.empty())w.fields.clear();   // (nothing holds him up there any more)
        if(!w.job.empty()&&!inEvent&&(w.held||w.leaper.flying()||w.leaper.barrel()||(w.vehicle&&w.parts.parts&&w.last.air&&localVehicle.riding)))return;
        if(!w.job.empty())wildStop("the job is over");
        w.job=key;w.fields.clear();w.can=false;w.tune=mod::leap::Tune();w.parts=mod::machine::Tune();w.want=mod::truckworks::Want();w.drives=0;w.changes=false;
        if(on){w.gainedAt=mod::nowMs();w.leapt=false;const auto& j=run->job();w.fields=mod::forceart::fields(j);w.can=j.powers.leaps();w.tune.metres=j.powers.leap;w.tune.again=j.powers.again;w.tune.glide=j.powers.glide;w.tune.strand=j.powers.strand;w.hung=false;w.swung=0;
            note(("WILD the job has "+std::to_string(w.fields.size())+" forces, leaps of "+std::to_string(j.powers.leap)+" m, "+std::to_string(j.powers.again)+" in the air"+(j.powers.glide?", gliding":"")+(j.powers.strand?", strands of "+std::to_string(j.powers.strand)+" m":"")+(j.powers.tied?", a rope of "+std::to_string(j.powers.tied)+" m":"")+"\n").c_str());}
        else if(everywhere){w.gainedAt=mod::nowMs();w.can=true;w.tune.metres=FreeLeapM;w.tune.again=1;w.tune.glide=true;note("WILD the server gives everyone leaps, and vehicles that change\n");}}
    if(!on&&!everywhere)return;
    if(on&&picksAny()){   // what he picked up lets him leap for a while, or gives his vehicle jets
        const auto& j=run->job();const bool leaps=picksGive(mod::pickkinds::Id::Leap)>0,push=picksGive(mod::pickkinds::Id::Speed)>0&&localVehicle.riding;
        if(leaps&&!w.can){w.gainedAt=mod::nowMs();w.leapt=false;}
        w.can=j.powers.leaps()||leaps;w.tune.metres=std::max(double(j.powers.leap),leaps?mod::pickkinds::LeapMetres:0);w.tune.again=std::max(j.powers.again,leaps?mod::pickkinds::LeapAgain:0u);
        if(push&&!w.pushed&&!(w.parts.parts&mod::machine::Jets)&&w.drives==localVehicle.entity){w.pushed=true;w.parts.parts|=mod::machine::Jets;w.gainedAt=mod::nowMs();}
        else if(!push&&w.pushed){w.pushed=false;w.parts.parts&=~mod::machine::Jets;}}
    const uint64_t e=localVehicle.riding?localVehicle.entity:0;if(e==w.drives)return;
    w.drives=e;w.pushed=false;w.parts=mod::machine::Tune();w.want=mod::truckworks::Want();w.changes=false;if(e)w.gainedAt=mod::nowMs();
    if(everywhere){if(e){w.has={mod::machine::Jets|mod::machine::Wings,FreeWheels};w.changes=true;w.changer.reset();w.parts.parts=w.changer.parts(w.has);w.want=wheelsOf(1);}return;}
    for(auto& v:jobVehicles)if(e&&v.second.entity==e)for(auto& o:run->job().objects)if(o.id==v.first&&!o.machine.plain()){const auto& m=o.machine;
        w.parts.parts=(m.jets?mod::machine::Jets:0u)|(m.wings?mod::machine::Wings:0u)|(m.hover?mod::machine::Hover:0u);if(m.jets)w.parts.thrust=m.jets;
        w.want=wheelsOf(m.wheels*.1);
        w.changes=m.changes;w.has={w.parts.parts,m.wheels*.1};w.changer.reset();if(w.changes){w.parts.parts=w.changer.parts(w.has);w.want=wheelsOf(1);}
        note(("WILD he drives a machine: jets "+std::to_string(m.jets)+", wings "+std::to_string(m.wings)+", hover "+std::to_string(m.hover)+", wheels "+std::to_string(m.wheels)+"\n").c_str());}
}
// The lab: `puppet.wild`.
void Runtime::tickWild(uint64_t now){
    if(sampler&&config.jobs)animHookUp();   // for bodies of another size; never put in once the world is there
    if(sampler){wildJob();wildRigs(now);tickBeasts(now);}
    if(sampler&&jobGlue&&jobGlue->runner())rescueReady();   // what takes blood is looked up beside the game: begun here, or the first blow costs nothing
    if(wild&&(wild->can||wild->leaper.roped()||wild->parts.parts||beastPack||std::any_of(wild->carriers.begin(),wild->carriers.end(),[](const auto& c){return c.second.wagons>0;}))&&!arenaCamera&&!flyEditing)placesLook();   // the way he looks is the way he leaps
    if(wildCommand.empty()||!sampler||!config.puppetProbe||!commandWaiting(wildCommand))return;
    std::istringstream in(takeCommand(wildCommand));std::vector<std::string> v;for(std::string s;in>>s;)v.push_back(s);
    if(v.size()<2||v.back()!=mod::runStamp()){note("WILD ignored a malformed or foreign line\n");return;}
    v.pop_back();wildReady();auto& w=*wild;auto num=[&](size_t i,double d){return i<v.size()?std::atof(v[i].c_str()):d;};const std::string& verb=v[0];const std::string what=v.size()>1?v[1]:"";
    std::ostringstream o;o<<std::fixed<<std::setprecision(3)<<"WILD ";
    if(verb=="off"){wildStop("the lab");w.can=false;w.fields.clear();w.parts=mod::machine::Tune();w.want=mod::truckworks::Want();w.weight.reset();wildWorld(std::nullopt);if(w.weighed)wildWeight(w.porter,std::nullopt);o<<"off";}
    else if(verb=="weight"){if(what=="off")w.weight.reset();else w.weight=float(num(1,1));o<<"weight "<<what;}
    else if(verb=="world"){wildWorld(what=="off"?std::optional<float>():std::optional<float>(float(num(1,1))));o<<"world "<<what<<" (was "<<(w.worldWas?*w.worldWas:-1.f)<<")";}
    else if(verb=="leap"){w.can=what!="off";if(w.can)w.tune.metres=num(1,80);w.tune.again=unsigned(num(2,0));w.tune.glide=num(3,0)>0;o<<"leap "<<what;}
    else if(verb=="strand"){w.can=true;w.tune.strand=num(1,120);o<<"strand "<<w.tune.strand;}
    else if(verb=="grab"){w.press=mod::leap::In();w.press.strand=true;w.press.yaw=num(2,0);w.press.pitch=num(3,0);w.pressUntil=now+uint64_t(num(1,1500));o<<"grab "<<what;}
    else if(verb=="swing"){w.swinger=mod::strandbot::Bot();w.swinger.letGo=num(2,w.swinger.letGo);w.swingUntil=what=="off"?0:now+uint64_t(num(1,60)*1000);o<<"swing "<<what;}   // swing SECONDS [DEGREES]: to the job's next place, and the next
    else if(verb=="press"){w.press=mod::leap::In();w.press.jump=true;w.press.yaw=num(2,0);w.press.pitch=num(3,0);w.pressUntil=now+uint64_t(num(1,1000));o<<"press "<<what;}
    else if(verb=="toss"){const auto p=mod::puppet::readEntityPose(*sampler,anchorNow().entity);if(p.available)wildToss(p.position,{num(1,0),num(2,0),num(3,10)});o<<"toss held "<<w.held;}
    else if(verb=="field"){if(what=="off")w.fields.clear();else if(const auto* k=mod::forcekinds::find(what)){mod::field::Field f;f.kind=k->id;f.at={num(2,0),num(3,0),num(4,0)};f.radius=num(5,k->radius);f.strength=num(6,k->strength);f.yaw=num(7,0);f.tilt=num(8,45);w.fields.push_back(f);}o<<"fields "<<w.fields.size();}
    else if(verb=="truck"){
        if(what=="wheels"){w.want.wheels=num(2,2);w.want.spring=num(3,1);w.want.torque=num(4,1);w.want.grip=num(5,1);}
        else if(what=="jets"||what=="wings"||what=="hover"){const unsigned bit=what=="jets"?mod::machine::Jets:what=="wings"?mod::machine::Wings:mod::machine::Hover;if(v.size()>2&&v[2]=="off")w.parts.parts&=~bit;else w.parts.parts|=bit;if(what=="jets"&&num(3,0)>0)w.parts.thrust=num(3,26);}
        else if(what=="unfold")w.machine.fold(true);else if(what=="fold")w.machine.fold(false);
        else if(what=="hands"){w.hands=mod::machine::Hands();w.hands.throttle=num(3,0);w.hands.brake=num(4,0);w.hands.steer=num(5,0);w.hands.pitch=num(6,0);w.hands.roll=num(7,0);w.hands.boost=num(8,0)>0;w.handsUntil=now+uint64_t(num(2,1000));}
        else if(what=="off"){w.parts=mod::machine::Tune();w.want=mod::truckworks::Want();w.machine.reset();}
        o<<"truck "<<what<<" parts "<<w.parts.parts<<" wheels "<<w.want.wheels;}
    else if(verb=="beast"){beastLine(v,o,now);note((o.str()+"\n").c_str());return;}
    else if(verb=="size"){   // size K [PLAYER]: his own body, or another player's, drawn K times its size
        uint64_t e=v.size()>2&&otherBodies?otherBodies->entity(std::strtoull(v[2].c_str(),nullptr,10)):anchorNow().entity;o<<"size "<<what<<" "<<sizeBody(e,float(num(1,1)))<<" body "<<std::hex<<e;
        uint64_t c=0;if(e&&sampler->read(e+mod::game::Entity::FirstChild,&c,8))for(int n=0;c&&n<40;++n){uint64_t vt=0,model=0,next=0;sampler->read(c,&vt,8);sampler->read(c+mod::game::Entity::Model,&model,8);o<<" child "<<c<<(model?" model":"")<<" class "<<(vt?vt-sampler->base:0);if(!sampler->read(c+mod::game::Entity::NextSibling,&next,8))break;c=next;}
        o<<std::dec;}
    else if(verb=="sea"){   // sea RADIUS [AHEAD] [ASIDE] [WEIGHT]: a sea of tar seen as far as that round the place so far north and east of him; sea off
        if(what=="off")w.seaLab.reset();else{const auto p=mod::puppet::readEntityPose(*sampler,anchorNow().entity);if(p.available){w.seaLab=mod::tarsea::Disc{{p.position[0]+num(3,0),p.position[1]+num(2,0),p.position[2]},num(1,mod::tarsea::All)};w.seaMost=num(4,1);}}
        o<<"sea "<<what;if(w.seaLab)o<<" round "<<w.seaLab->middle[0]<<" "<<w.seaLab->middle[1];}
    else if(verb=="stride"){w.stride=num(1,1);w.strideHow=int(num(2,0));w.strodeAt=0;o<<"stride "<<w.stride<<" by "<<w.strideHow;}
    else if(verb=="under"){   // under [R]: what he stands on, and the nearest places within R metres that are no bare ground (their surface, layer and how far it stands over the land)
        const auto p=mod::puppet::readEntityPose(*sampler,anchorNow().entity);const auto ray=rays();o<<"under"<<std::fixed<<std::setprecision(2);
        const auto look=[&](double x,double y,double up,double down){std::vector<std::pair<double,int>> v;if(ray)if(const auto h=ray({x,y,p.position[2]+up},{x,y,p.position[2]-down},mod::groundz::WalkLayer))for(auto& q:*h)v.push_back({q.at[2],q.layer});std::sort(v.begin(),v.end(),[](auto& a,auto& b){return a.first>b.first;});return v;};
        if(p.available){o<<" he "<<p.position[2];for(auto& [z,l]:look(p.position[0],p.position[1],.6,6))o<<" "<<z<<"/"<<l;}
        {namespace ga=mod::game;uint64_t c=0,s=0;if(sampler->read(anchorNow().entity+ga::DSPlayerEntity::Controller,&c,8)&&c&&sampler->read(c+ga::DSPlayerController::State,&s,8)&&s){o<<" states";for(unsigned i=0;i<37;++i){uint64_t q=0;uint8_t on=0,part=0;if(sampler->read(s+ga::DSPlayerState::Slots+8*i,&q,8)&&q&&sampler->read(q+ga::DSPlayerState::SlotRunning,&on,1)&&(on&1)&&sampler->read(q+ga::DSPlayerState::RestPart,&part,1))o<<" "<<i<<":"<<int(part);}}}
        std::vector<std::pair<double,std::string>> near;const double r=num(1,0);if(p.available)for(double x=-r;x<=r&&r>0;x+=1)for(double y=-r;y<=r;y+=1){const auto v=look(p.position[0]+x,p.position[1]+y,12,20);double land=-1e9;for(auto& [z,l]:v)if(l==mod::groundz::LandLayer)land=std::max(land,z);
            if(!v.empty()&&v[0].second!=mod::groundz::LandLayer&&land>-1e8&&v[0].first>land+.5){std::ostringstream t;t<<std::fixed<<std::setprecision(1)<<" | "<<p.position[0]+x<<" "<<p.position[1]+y<<" "<<v[0].first<<" layer "<<v[0].second<<" over "<<v[0].first-land;near.push_back({std::hypot(x,y),t.str()});}}
        std::sort(near.begin(),near.end());for(size_t i=0;i<near.size()&&i<12;++i)o<<near[i].second;}
    else if(verb=="hurt"){wildHurt(float(num(1,.2)),"the lab",now);o<<"hurt "<<what;}
    else if(verb=="trace"){w.traceUntil=now+uint64_t(num(1,5000));o<<"trace "<<what;}
    else if(verb!="status"){note("WILD unknown line\n");return;}
    // What the game has now: his mover, the world, and the vehicle's own numbers.
    namespace wp=mod::wildpins;const auto anchor=anchorNow();uint64_t mover=0,world=0;uint8_t onOwn=0;float own=0,rise=0,factor=0,g[3]{};
    if(anchor.entity&&sampler->read(anchor.entity+mod::game::Entity::Mover,&mover,8)&&mover){sampler->read(mover+wp::MoverOwnWeight,&onOwn,1);sampler->read(mover+wp::MoverWeight,&own,4);sampler->read(mover+wp::MoverRise,&rise,4);}
    if(sampler->read(sampler->base+wp::World,&world,8)&&world){sampler->read(world+wp::WorldFactor,&factor,4);sampler->read(world+wp::WorldGravity,g,12);}
    o<<" | mover own "<<int(onOwn)<<" share "<<own<<" rise "<<rise<<" world "<<factor<<" gravity "<<g[0]<<" "<<g[1]<<" "<<g[2];
    if(localVehicle.riding&&localVehicle.entity){std::string why;const auto m=wildMemory();const auto f=mod::truckworks::find(m,localVehicle.entity,sampler->base.address(),&why);
        if(!f)o<<" | vehicle: "<<why;
        else if(const auto n=mod::truckworks::read(m,*f)){float top=0,kmh=0,wreck=0,scale=0;uint32_t flags=0;int32_t state=0;sampler->read(f->physics+mod::truckworks::TopSpeed,&top,4);sampler->read(f->physics+mod::truckworks::SpeedNow,&kmh,4);sampler->read(f->physics+mod::truckworks::WreckLimit,&wreck,4);sampler->read(f->physics+mod::truckworks::SpeedScale,&scale,4);sampler->read(f->physics+mod::truckworks::Flags,&flags,4);sampler->read(f->physics+mod::truckworks::JumpState,&state,4);
            o<<" | vehicle kind "<<int(localVehicle.kind)<<" wheels "<<f->wheels<<" radius "<<n->radius[0]<<" "<<n->radius[2]<<" spring "<<n->length[0]<<" "<<n->length[2]<<" grip "<<n->grip[0]<<" ratio "<<n->ratio<<" torque "<<n->torque<<" drag "<<n->drag<<" top "<<top<<" kmh "<<kmh<<" wreck "<<wreck<<" scale "<<scale<<" flags "<<std::hex<<flags<<std::dec<<" state "<<state;}
        else o<<" | vehicle: its numbers are not plausible";}
    note((o.str()+"\n").c_str());
}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
