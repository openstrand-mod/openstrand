// The crates that sides steal from each other (raid.h, docs/design/raid.md): each is a piece of the game's own scenery that nobody can touch, with the light of its side. At home
// and where one lies it turns over the ground; whoever has it carries it over his head. The run says whose is where (jobs::Runner::raid).
#include "runtime.h"
#include "runtime_headers.h"
#include "arena.h"
#include "lampkinds.h"
#include "raid.h"
#include "rig.h"
#include "scenery.h"
#include <cmath>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
constexpr const char* Piece="scenery:assh_boxx_b115_c001";constexpr float Scale=.36f;               // a green lock box: drawn a third as large, so that somebody can carry it and still sees where he goes
constexpr const char* Light[mod::raid::SidesMost]={"blue","orange","green","violet"};
constexpr double Over=2.2,Floats=.55,DegreesPerSecond=50;
}
struct Runtime::Raids { struct Spot { mod::raid::Vec3 at{};double ground=0;bool looked=false; };std::array<Spot,mod::raid::SidesMost> spots;uint64_t settled=0;std::array<std::pair<mod::raid::Is,uint64_t>,mod::raid::SidesMost> said{};uint64_t run=0; };
// The crate of a side as it is in this moment: nullopt when the match has none for it.
std::optional<mod::scenery::Want> Runtime::crateAt(unsigned side){
    using St=mod::jobs::State;const auto* run=jobGlue?jobGlue->runner():nullptr;if(!run||run->state()!=St::Running||!run->raid().on()||side>=mod::raid::SidesMost)return std::nullopt;
    const auto& c=run->raid().crates()[side];const auto* kind=mod::scenerykinds::find(Piece);if(!c.there||!kind)return std::nullopt;
    if(!raids)raids=std::make_shared<Raids>();
    const double t=double(mod::nowUs())/1e6;std::array<double,3> at{c.at[0],c.at[2],c.at[1]};                                             // the run's height comes second, the game's last
    if(c.is==mod::raid::Is::Carried){
        const bool his=c.by==jobGlue->self();const uint64_t own=his?anchorNow().entity:charTagBody(c.by),body=own?own:otherBodies?otherBodies->entity(c.by):0;
        if(body&&sampler)if(const auto p=mod::puppet::readEntityPose(*sampler,body);p.available&&p.coherent)at={p.position[0],p.position[1],p.position[2]};
        at[2]+=Over*(body?std::max(.5,double(bodySize(body))):1.);}
    else{
        auto& s=raids->spots[side];if(!s.looked||s.at!=c.at){const auto g=floorUnder(at[0],at[1],at[2]+.5);s={c.at,g.found&&std::fabs(g.z-at[2])<8?double(g.z):at[2],true};}
        at[2]=s.ground+Floats+.08*std::sin(t*2+side);}
    auto w=mod::scenery::want("crate/"+std::to_string(side),*kind,at,0,0,0,true);
    auto mid=mod::scenery::placed({at[0],at[1],at[2]+kind->h*.05*double(Scale)},float(std::fmod(t*DegreesPerSecond+side*90,360.)));w.at=mod::rig::origin(mid,kind->x,kind->y,-double(kind->up),kind->h,Scale);return w;}
void Runtime::raidWant(std::vector<mod::scenery::Want>& wants,std::vector<Shining>& shining){
    for(unsigned s=0;s<mod::raid::SidesMost;++s)if(auto w=crateAt(s)){w->moving=true;shining.push_back({w->id,*mod::scenerykinds::find(Piece),Light[s],w->at});wants.push_back(std::move(*w));}}
void Runtime::raidFrame(){
    if(!scenerySet||!raids||!jobGlue||!jobGlue->runner()||!jobGlue->runner()->raid().on())return;
    const uint64_t now=mod::nowMs();const bool settle=now>=raids->settled+20000;if(settle)raids->settled=now;
    if(raids->run!=jobGlue->serial()){raids->run=jobGlue->serial();raids->said.fill({mod::raid::Is::Lies,~0ull});}
    for(unsigned s=0;s<mod::raid::SidesMost;++s){const auto& c=jobGlue->runner()->raid().crates()[s];if(!c.there||raids->said[s]==std::make_pair(c.is,c.by))continue;
        raids->said[s]={c.is,c.by};char b[160];std::snprintf(b,sizeof b,"RAID crate %u %s %llu at %.1f %.1f %.1f\n",s,c.is==mod::raid::Is::Home?"at home":c.is==mod::raid::Is::Carried?"carried by":"lies",(unsigned long long)c.by,c.at[0],c.at[2],c.at[1]);note(b);}
    for(unsigned s=0;s<mod::raid::SidesMost;++s){const std::string id="crate/"+std::to_string(s);if(!scenerySet->entity(id))continue;
        if(const auto w=crateAt(s)){scenerySet->carry(id,w->at);if(settle)scenerySet->settle(id);}}}
std::vector<mod::arena::Facts::Crate> Runtime::raidSeen(){
    std::vector<mod::arena::Facts::Crate> v;const auto* run=jobGlue?jobGlue->runner():nullptr;if(!run)return v;
    const uint64_t now=mod::nowMs();const auto mine=run->raid().carries(jobGlue->self());
    for(unsigned s=0;s<mod::raid::SidesMost;++s)if(const auto w=crateAt(s)){const auto& c=run->raid().crates()[s];const auto& p=w->at.position;
        v.push_back({s,{p[0],p[1],p[2]},c.is,c.is==mod::raid::Is::Carried?jobGlue->nameOf(c.by):std::string(),s==run->side(),mine&&*mine==s,unsigned(c.since+mod::raid::LiesMs>now?(c.since+mod::raid::LiesMs-now+999)/1000:0)});}
    return v;}
}
