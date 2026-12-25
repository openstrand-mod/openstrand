// Bodies of another size while a job says so (docs/design/wild.md): how large everyone is drawn, what somebody large sees and how far their steps go, and
// who gets under their feet. giant.h has the numbers; here is the game's: the body's root joint (animpose.h), the camera stack (spectate.h), the player's
// own teleport for the steps (passenger.h). Each game draws all of them, and each player's game looks for itself whether somebody treads on him.
#include "runtime.h"
#include "runtime_headers.h"
#include "btprobe.h"
#include "gamelayout.h"
#include "animpose.h"
#include "giant.h"
#include <algorithm>
#include <cmath>
#include <set>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
constexpr double Deg=57.29577951308232;
constexpr uint64_t RecordBytes=48,RecordValue=0x20,ManagerSlots=0x58;   // a control of an animation manager (mod_runtime_beast.cpp)
constexpr double TroddenPart=.5;                      // of all his blood, for who is right under a foot; his blood bags fill him up again in between
constexpr uint64_t AgainMs=1600;                      // thrown so lately, nobody treads on him again
constexpr double Same=.02;                            // a size so near to his own is his own
}
struct Runtime::Giants {
    struct Body { uint64_t entity=0,atUs=0;mod::giant::Grow grow;float drawn=1;uint64_t drawnAt=0;mod::giant::Falls falls;std::array<double,3> at{};double speed=0; };
    std::map<uint64_t,Body> bodies;                   // by player: his own as well
    std::string job;std::optional<uint64_t> giant;uint64_t askedAt=0,frameAt=0;   // the run they belong to; who is the giant of it (not known until this game has heard of who started it)
    mod::giant::Strider strider;uint64_t triedAt=0;
    std::optional<mod::spectate::StackApi> stack;std::unique_ptr<mod::spectate::PushedCamera> camera;   // its own way to the camera stack: each knows only the one camera it made
    uint64_t sweptAt=0,manager=0;int speedAt=-1;                // his own animations' control that says how fast he walks
    uint64_t trodAt=0,thrownAt=0;std::map<uint64_t,uint64_t> trod;
};
// How fast his own legs take him, as his animations are told: metres a second. The control keeps its last number when he stops, so the walking state is
// asked first: its part 1 is standing, the others are steps.
double Runtime::walksAt(uint64_t entity){
    namespace ga=mod::game;auto& g=*giants;uint64_t c=0,s=0,walk=0;uint8_t on=0,part=0;
    if(!sampler->read(entity+ga::DSPlayerEntity::Controller,&c,8)||!c||!sampler->read(c+ga::DSPlayerController::State,&s,8)||!s||!sampler->read(s+ga::DSPlayerState::Slots+8*ga::DSPlayerState::WalkingSlot,&walk,8)||!walk
        ||!sampler->read(walk+ga::DSPlayerState::SlotRunning,&on,1)||!(on&1)||!sampler->read(walk+ga::DSPlayerState::RestPart,&part,1)||part<=1)return 0;
    const auto m=mod::btprobe::animationManagerOf(*sampler,sampler->base,entity);if(!m)return 0;
    uint64_t slots=0;if(!sampler->read(m->first+ManagerSlots,&slots,8)||!slots)return 0;
    if(g.manager!=m->first){g.manager=m->first;g.speedAt=-1;for(uint32_t i=0;i<m->second&&g.speedAt<0;++i){uint64_t n=0;char t[8]{};if(sampler->read(slots+RecordBytes*i,&n,8)&&n&&sampler->read(n,t,6)&&std::string(t)=="Speed")g.speedAt=int(i);}}
    float v=0;return g.speedAt>=0&&sampler->read(slots+RecordBytes*uint64_t(g.speedAt)+RecordValue,&v,4)&&std::isfinite(v)?std::clamp(double(v),0.,12.):0;}
// The view of somebody so large: the game's own camera goes on under the mod's, which stands as many times as far from his feet. Size 1: the game's again.
void Runtime::giantsCamera(double size,uint64_t now){
    auto& g=*giants;const auto me=anchorNow();
    const bool see=std::fabs(size-1)>Same&&me.entity&&me.pose.available&&me.pose.coherent&&!inEvent&&!localVehicle.riding&&!rider.riding()&&!beastSits()&&!(flycamCamera&&flycamCamera->held())
        &&!(cache.local.flags&(ds::PrivateRoom|ds::Down|ds::Caught))&&flycamReady()&&flycamApis.stack.available();
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
    if(see&&!g.stack){try{g.stack=mod::spectate::nativeStackApi(*sampler,[this]{return gameGate.thread()==currentThread();});}catch(const std::exception& e){g.stack=mod::spectate::StackApi();note((std::string("GIANT no camera of his size: ")+e.what()+"\n").c_str());}}
#endif
    if(!see||!g.stack||!g.stack->available()){if(g.camera&&g.camera->held())g.camera->pop("his own size, or somewhere else");return;}
    const uint64_t player=g.stack->player(me.entity);const auto stack=player?g.stack->stack(player):std::nullopt;if(!stack)return;
    if(!g.camera)g.camera=std::make_unique<mod::spectate::PushedCamera>(*g.stack,[this](const std::string& row){note(("GIANT "+row).c_str());});
    if(g.camera->held()){using W=mod::spectate::PushedCamera::Where;const auto w=g.camera->where();if(w==W::Gone||w==W::Covered){g.camera->pop("the game shows something else");g.triedAt=now;return;}}
    uint64_t own=0;for(auto i=stack->rbegin();i!=stack->rend()&&!own;++i)if(*i&&!(g.camera->held()&&*i==g.camera->camera()))own=*i;
    const auto c=own?g.stack->read(own):mod::Pose{};if(!c.available)return;
    mod::puppet::Transform t;t.rotation=c.rotation;
    t.position=mod::giant::camera(me.pose.position,c.position,size,[this](const mod::giant::Vec3& from,const mod::giant::Vec3& to){
        const auto away=[&](const mod::giant::Vec3& p){return std::sqrt(std::pow(p[0]-from[0],2)+std::pow(p[1]-from[1],2)+std::pow(p[2]-from[2],2));};
        double least=away(to);const auto ray=rays();if(ray)if(const auto h=ray(from,to,mod::groundz::WalkLayer))for(auto& q:*h)least=std::min(least,away(q.at));return least;});
    if(g.camera->held()){g.camera->write(t);return;}
    if(now<g.triedAt+1200)return;
    g.triedAt=now;std::string why;if(!g.camera->push(me.entity,t,why))note(("GIANT no camera of his size: "+why+"\n").c_str());}
// How large the game draws this body now.
double Runtime::bodySize(uint64_t entity) const {if(giants&&entity)for(auto& b:giants->bodies)if(b.second.entity==entity)return b.second.grow.now();return 1;}
// Every frame.
void Runtime::giantsFrame(uint64_t now){
    using St=mod::jobs::State;const auto* run=jobGlue?jobGlue->runner():nullptr;const bool on=run&&run->state()==St::Running&&!flyEditing&&(run->job().powers.sized()||picksAny())&&cache.available;
    if(!on&&!giants)return;
    if(!sampler)return;
    if(!giants)giants=std::make_shared<Giants>();
    auto& g=*giants;const uint64_t us=mod::nowUs();const double dt=g.frameAt&&us>g.frameAt?std::min(.1,double(us-g.frameAt)/1e6):0;g.frameAt=us;
    const std::string key=on?run->digest()+"/"+std::to_string(jobGlue->serial()):std::string();
    if(key!=g.job){g.job=key;g.giant.reset();g.askedAt=0;g.trod.clear();}
    if(on&&run->job().powers.giant&&!g.giant&&now>=g.askedAt+300){g.askedAt=now;auto here=run->players();for(auto id:rosterIds())here.insert(id);
        g.giant=jobGlue->startedBy(here);
        if(g.giant){const bool mine=*g.giant==config.playerId;note(("GIANT player "+std::to_string(*g.giant)+(mine?" (this one)":"")+", "+std::to_string(run->job().powers.giant)+" percent\n").c_str());
            if(mine)jobSay("You are the giant. Whoever gets under your feet is thrown.");else{std::string who="One of the others";for(auto& s:othersShown)if(s.id==*g.giant&&!s.name.empty())who=s.name;jobSay(who+" is the giant. Stay out from under those feet.");}}}
    const auto want=[&](uint64_t id){if(!on)return 1.;const auto& p=run->job().powers;const double own=(p.giant&&g.giant&&id==*g.giant?p.giant:p.size)/100.;return picksGive(mod::pickkinds::Id::Giant,id)?std::max(own,1.)*mod::pickkinds::GiantTimes:own;};
    const auto me=anchorNow();std::set<uint64_t> ids;if(on){ids=run->players();ids.insert(config.playerId);}
    for(auto& b:g.bodies)ids.insert(b.first);
    for(auto id:ids){auto& b=g.bodies[id];const uint64_t e=id==config.playerId?me.entity:otherBodies?otherBodies->entity(id):0;
        if(e!=b.entity){b.entity=e;b.drawn=1;b.falls=mod::giant::Falls();b.atUs=0;b.speed=0;}   // another body of his: it begins at the game's size
        const float k=float(b.grow.to(want(id),dt));if(e&&(k!=b.drawn||(k!=1&&now>=b.drawnAt+1000))&&sizeBody(e,k)>=0){b.drawn=k;b.drawnAt=now;}}   // (again now and then: what hangs on it changes)
    auto& mine=g.bodies[config.playerId];const double k=mine.grow.now();
    giantsCamera(k,now);
    const bool walks=me.entity&&me.pose.available&&me.pose.coherent&&!inEvent&&!localVehicle.riding&&!rider.riding()&&!beastSits()&&!(wild&&wildHeld())&&!(cache.local.flags&(ds::PrivateRoom|ds::Down|ds::Caught));
    const double far=std::max(1.,k)*(picksGive(mod::pickkinds::Id::Speed)?mod::pickkinds::SpeedTimes:1);   // his steps: as long as his legs, or he has taken something that makes him quick
    if(!walks||far<=1+Same)g.strider.stop();
    else if(passengerReady()&&passengerApi.exactSeat){   // (the lab sees how far his steps go: `puppet.wild trace`)
        const auto ray=rays();mod::giant::World w;
        if(ray){w.hit=[&ray](const mod::giant::Vec3& a,const mod::giant::Vec3& b)->std::optional<mod::giant::Vec3>{const auto h=ray(a,b,mod::groundz::WalkLayer);if(!h||h->empty())return std::nullopt;return h->front().at;};
            w.ground=[&ray](double x,double y,double z,double down)->std::optional<double>{const auto h=ray({x,y,z},{x,y,z-down},mod::groundz::WalkLayer);if(!h||h->empty())return std::nullopt;double top=-1e18;for(auto& q:*h)top=std::max(top,double(q.at[2]));return top;};}
        const double natural=walksAt(me.entity),yaw=std::atan2(double(me.pose.rotation[3]),double(me.pose.rotation[4]))*Deg;
        if(const auto to=g.strider.step(dt,me.pose.position,natural,yaw,far,w)){auto t=mod::puppet::transform(me.pose);t.position=*to;passengerApi.exactSeat(me.entity,t);
            if(k>=1.5&&now>=g.trodAt+200){g.trodAt=now;trample(*to,mod::giant::foot(k),now,g.trod);}}}
    // Whoever is much larger than he is and near him.
    for(auto& [id,b]:g.bodies){if(id==config.playerId||!b.entity)continue;
        const auto p=mod::puppet::readEntityPose(*sampler,b.entity);if(!p.available||!p.coherent){b.atUs=0;continue;}
        const double step=b.atUs&&us>b.atUs?double(us-b.atUs)/1e6:0;double fell=0;if(step>0&&step<.5){b.speed+=(std::hypot(p.position[0]-b.at[0],p.position[1]-b.at[1])/step-b.speed)*std::min(1.,step*6);fell=b.falls.look(p.position[2],step);}
        b.at=p.position;b.atUs=us;
        if(!on||!walks||b.grow.now()<k*1.5||now<g.thrownAt+AgainMs||!blowReaches(id,me.pose.position,now))continue;
        if(const auto u=mod::giant::under(p.position,b.grow.now(),b.speed,fell,me.pose.position)){g.thrownAt=now;note(("GIANT player "+std::to_string(id)+(fell>0?" lands beside him":" treads on him")+", part "+std::to_string(u->part)+"\n").c_str());
            wildToss(me.pose.position,u->speed);if(run->mode()!=mod::jobs::Mode::Coop)wildHurt(float(TroddenPart*u->part),"trampled by the giant",now,id);}}
    if(!on){bool all=true;for(auto i=g.bodies.begin();i!=g.bodies.end();){if(i->second.grow.still()&&i->second.grow.now()==1)i=g.bodies.erase(i);else{all=false;++i;}}
        if(all&&!(g.camera&&g.camera->held())){giantsEnd();return;}}
    if(now>=g.sweptAt+2000){g.sweptAt=now;if(auto* h=mod::animpose::hook();h&&h->sized())h->sweep([this](uint64_t model,uint64_t entity){uint64_t m=0;return sampler->read(entity+mod::game::Entity::Model,&m,8)&&m==model;});}   // bodies that are gone
}
// Every body has the size the game gives it.
void Runtime::giantsEnd(){if(auto* h=mod::animpose::hook())h->sweep([](uint64_t,uint64_t){return false;});giants.reset();}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
