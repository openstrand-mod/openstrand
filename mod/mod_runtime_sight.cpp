// What stands between the camera and the places the overlay draws (overlay.h Part, silhouette.h): Sam in the pose he has now, with his
// load, the other players and the people of the camps near the camera. Who they are is looked up with the scene (solidsLook, every tick);
// where they are is read in the same moment as the camera, every frame (solids), or a runner would leave his own outline behind.
#include "runtime.h"
#include "runtime_headers.h"
#include "actor_layout.h"
#include "chargear.h"
#include "gamelayout.h"
#include "silhouette.h"
#include "vehicleload.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::Solids {
    struct Body { uint64_t entity=0;bool player=false;uint64_t pack=0;std::vector<mod::carryplace::Placed> cases; };
    struct Known { uint64_t model=0;mod::silhouette::Joints joints; };
    std::vector<Body> bodies;std::map<uint64_t,Known> known;std::vector<mod::carryplace::Placed> own,loose;uint64_t porter=0,pack=0,packAt=0,casesAt=0;unsigned parts=0,unread=0;uint64_t us=0;
};
void Runtime::solidsLook(const std::array<double,3>& eye){
    if(!solidsState)solidsState=std::make_shared<Solids>();
    auto& s=*solidsState;s.bodies.clear();if(!sampler)return;
    const auto anchor=anchorNow();if(!anchor.entity){s.known.clear();return;}
    // His backpack and what is on it. The gear read finds them only for other players (ownBackpack), and he builds alone too.
    const uint64_t now=mod::nowMs();if(s.porter!=anchor.entity){s.porter=anchor.entity;s.pack=s.packAt=s.casesAt=0;s.own.clear();}
    if(!s.packAt||now>=s.packAt+2000){s.packAt=now;s.pack=0;for(auto& n:mod::gear::snapshot(*sampler,anchor.entity))if(n.parent<0&&n.vtable==sampler->base+mod::gear::BackpackVtable){s.pack=n.entity;break;}}
    if(!s.pack)s.own.clear();
    else if(!s.casesAt||now>=s.casesAt+500){s.casesAt=now;uint64_t manager=0;const auto p=mod::puppet::readEntityPose(*sampler,s.pack);
        if(p.available&&p.coherent&&cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
            if(auto placed=mod::carryplace::readPlaced(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager,mod::puppet::transform(p)))s.own=std::move(*placed);}
    auto far=[&](const std::array<double,3>& p){return std::hypot(std::hypot(p[0]-eye[0],p[1]-eye[1]),p[2]-eye[2]);};
    std::vector<std::pair<double,Solids::Body>> all;
    if(anchor.pose.available&&far(anchor.pose.position)<mod::silhouette::SeeM)all.push_back({-1,{anchor.entity,true,s.pack,s.own}});   // he is never left out
    if(otherBodies)for(auto& o:othersShown)if(!o.render.stale){
        const auto& q=o.render.state.position;const double m=far({q[0],q[2],q[1]});if(m>=mod::silhouette::SeeM)continue;
        const uint64_t own=charTagBody(o.id),e=own?own:otherBodies->entity(o.id);if(e)all.push_back({m,{e,true,0,o.places?*o.places:std::vector<mod::carryplace::Placed>()}});}
    try{const auto& census=censusNow().units(*sampler);
        auto person=[&](const std::array<double,3>& at,uint64_t entity){const double m=far(at);if(entity&&m<mod::silhouette::SeeM)all.push_back({m,{entity,false,0,{}}});};
        for(auto& a:census.actors(mod::census::Kind::Mule))if(far(a.place)<mod::silhouette::SeeM)person(a.place,mod::actorlayout::actorEntity(*sampler,a.address));
        for(auto& o:warriorMade.owned)if(std::array<double,3> at{};o.actor&&sampler->read(o.actor+mod::spawners::ActorPosition,at.data(),24)&&std::isfinite(at[0]))person(at,mod::actorlayout::actorEntity(*sampler,o.actor));
    }catch(const std::exception&){}
    std::sort(all.begin(),all.end(),[](const auto& a,const auto& b){return a.first<b.first;});
    if(all.size()>mod::silhouette::Most)all.resize(mod::silhouette::Most);
    std::map<uint64_t,Solids::Known> known;
    for(auto& [m,b]:all){   // a body's joints are looked for once, and again when it has another model
        uint64_t model=0;if(!sampler->read(b.entity+mod::game::Entity::Model,&model,8))model=0;
        auto k=s.known.find(b.entity);if(k!=s.known.end()&&k->second.model==model)known.insert(*k);
        else{Solids::Known n;n.model=model;if(const auto r=mod::chargear::readModel(*sampler,b.entity))n.joints=mod::silhouette::find(r->joints);known[b.entity]=n;}
        s.bodies.push_back(std::move(b));}
    s.known=std::move(known);
}
std::vector<mod::overlay::Part> Runtime::solids(){
    std::vector<mod::overlay::Part> out;if(!solidsState||!sampler)return out;
    auto& s=*solidsState;const auto began=mod::nowUs();s.unread=0;
    for(auto& b:s.bodies){
        const auto pose=mod::puppet::readEntityPose(*sampler,b.entity);if(!pose.available||!pose.coherent)continue;
        const auto body=mod::puppet::transform(pose);const auto& joints=s.known[b.entity].joints;std::vector<mod::silhouette::Vec3> at;
        if(joints.person()){
            namespace sm=mod::game::SkinnedModel;uint64_t model=s.known[b.entity].model,skeleton=0,matrices=0;int32_t k=0,n=0;std::vector<float> m;
            if(model&&sampler->read(model+sm::PoseIndex,&k,4)&&k>=0&&k<=1&&sampler->read(model+sm::skeletonOf(k),&skeleton,8)&&skeleton&&sampler->read(skeleton+mod::game::Skeleton::JointCount,&n,4)&&n>0&&n<=int32_t(mod::chargear::MaxJoints)
               &&sampler->read(model+sm::Poses+sm::PoseBytes*uint64_t(k)+sm::PoseMatrices,&matrices,8)&&matrices){
                m.resize(size_t(n)*16);if(sampler->readOnce(matrices,m.data(),m.size()*4))for(int32_t i=0;i<n;++i){const float* t=&m[size_t(i)*16+12];at.push_back(mod::silhouette::world(body,{t[0],t[1],t[2]}));}}
            for(auto& p:at)for(size_t i=0;i<3;++i)if(!std::isfinite(p[i])||std::fabs(p[i]-body.position[i])>5){at.clear();break;}}
        auto parts=mod::silhouette::person(joints,at);
        if(at.empty())parts.clear();
        if(parts.empty()&&b.player){++s.unread;parts=mod::silhouette::standing(body.position);}
        std::optional<mod::puppet::Transform> pack;
        if(b.pack){const auto p=mod::puppet::readEntityPose(*sampler,b.pack);if(p.available&&p.coherent&&std::hypot(p.position[0]-body.position[0],p.position[1]-body.position[1])<3)pack=mod::puppet::transform(p);}
        else if(b.player&&joints.chest>=0&&size_t(joints.chest)<at.size()){pack=body;pack->position=at[size_t(joints.chest)];for(size_t i=0;i<3;++i)pack->position[i]-=.2*double(body.rotation[3+i]);}   // about where it hangs
        if(pack)for(auto& p:mod::silhouette::load(*pack,b.cases))parts.push_back(std::move(p));
        for(auto& p:parts)out.push_back(std::move(p));}
    if(solidsOutline)for(auto& c:s.loose)out.push_back(mod::silhouette::box(c.rel,mod::silhouette::caseHalf(c.volume),.01f));   // the lab: how the sizes fit, on the crates that lie about
    s.parts=unsigned(out.size());s.us=mod::nowUs()-began;
    return out;
}
void Runtime::sightLook(mod::overlay::Scene& scene,const std::array<double,3>& eye,uint64_t now){
    const auto ray=rays();if(!ray)return;
    if(!sightBoard)sightBoard=std::make_shared<mod::sight::Board>();
    sightBoard->paint(scene,now);const auto began=mod::nowUs();if(const unsigned n=sightBoard->look(eye,ray,now))sightUs=(mod::nowUs()-began)*1000/n;   // ns a ray
}
void Runtime::solidsTell(){   // the lab: where his cases sit against the backpack, and the crates that lie about him
    if(!solidsState)return;
    auto& s=*solidsState;s.loose.clear();uint64_t manager=0;const auto here=anchorNow();
    if(solidsOutline&&here.entity&&cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
        for(auto& r:cargoSnap.take(*sampler,manager,cargoManagerVtable,mod::nowMs(),0)){
            if(mod::cargo::location(r)!=mod::cargo::InWorld||std::hypot(r.position[0]-here.pose.position[0],r.position[1]-here.pose.position[1])>15)continue;
            const uint64_t record=mod::vehicleload::recordAddress(manager,r.index);uint64_t def=0;mod::carryplace::Placed c;
            if(!sampler->read(record+mod::carryplace::RecordWorld,&c.rel,60)||!sampler->read(record+mod::game::DSBaggage2::Item,&def,8)||!def)continue;
            sampler->read(def+mod::game::DSGameBaggageListItem::TypeOfVolume,&c.volume,1);sampler->read(def+mod::game::DSGameBaggageListItem::TypeOfCase,&c.type,1);s.loose.push_back(c);
            uint64_t mesh=0;sampler->read(record+0x148,&mesh,8);
            std::ostringstream o;o<<std::fixed<<std::setprecision(3)<<"FLYCAM crate volume "<<int(c.volume)<<" type "<<int(c.type)<<" mesh "<<std::hex<<mesh<<std::dec<<" rows";for(float x:c.rel.rotation)o<<" "<<x;note((o.str()+"\n").c_str());}
    for(auto& c:solidsState->own){std::ostringstream o;o<<std::fixed<<std::setprecision(3)<<"FLYCAM case "<<c.item<<" volume "<<int(c.volume)<<" type "<<int(c.type)<<" mesh "<<std::hex<<c.mesh<<std::dec<<" slot "<<int(c.slot)<<" at";for(double x:c.rel.position)o<<" "<<x;o<<" rows";for(float x:c.rel.rotation)o<<" "<<x;note((o.str()+"\n").c_str());}
}
std::string Runtime::solidsText() const {
    if(!solidsState)return "nobody";
    return (sightBoard?"("+std::to_string(sightBoard->hidden())+" of "+std::to_string(sightBoard->size())+" places behind something, "+std::to_string(sightUs)+" ns a look) ":std::string())+std::to_string(solidsState->bodies.size())+" bodies, "+std::to_string(solidsState->parts)+" parts, "+std::to_string(solidsState->unread)+" without joints, "+std::to_string(solidsState->us)+" us";
}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
