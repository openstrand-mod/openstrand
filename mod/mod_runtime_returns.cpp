// Whoever falls, or walks into a place that sends him back, stands at his last checkpoint again (returns.h): where he first stood firmly once he had reached it, on what moves too, the way he has to go next.
#include "runtime.h"
#include "runtime_headers.h"
#include "motion.h"
#include "returns.h"
#include <cmath>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::Returns {
    mod::returns::Falls falls;unsigned run=0;int checkpoint=-2;bool wants=true;uint64_t backAt=0,heldUntil=0,count=0;
    std::optional<mod::puppet::Transform> safe;std::string on;mod::puppet::Transform rel;                 // on: the moving piece it is on, and where on it
};
void Runtime::tickReturns(uint64_t now){
    const auto* run=jobGlue?jobGlue->runner():nullptr;const bool told=jobGlue&&jobGlue->takeBack();
    if(!run||run->state()!=mod::jobs::State::Running||!sampler||(!run->job().falls&&!mod::jobs::sendsBack(run->job()))){if(returns&&!returns->backAt)returns.reset();return;}
    if(!returns)returns=std::make_shared<Returns>();
    auto& r=*returns;if(r.run!=jobGlue->serial()){r=Returns();r.run=jobGlue->serial();}
    const auto me=anchorNow();if(!me.pose.available)return;
    const auto& p=me.pose.position;const auto g=groundUnder(p[0],p[1],p[2]+.6);
    mod::returns::Seen s;s.now=now;s.z=p[2];if(g.found)s.ground=double(g.z);
    s.counts=now>=r.heldUntil&&!wildRoped()&&inWorldNow()&&!flyEditing&&!(cache.local.flags&(ds::Vehicle|ds::Down|ds::Caught|ds::Passenger))&&!beastSits()&&!jobBack.left(now)&&!filmOn()&&!talkView();
    const bool fell=r.falls.step(s,run->job().falls);
    if(run->lastCheckpoint()!=r.checkpoint){r.checkpoint=run->lastCheckpoint();r.wants=true;}
    if(r.wants&&r.falls.stands()&&s.counts){                                                            // from here on he comes back to this place
        r.wants=false;r.safe=me.pose.available?std::optional<mod::puppet::Transform>(mod::puppet::transform(me.pose)):std::nullopt;r.on=moversUnder(p);
        if(const auto* is=r.on.empty()?nullptr:moversIs(r.on);is&&r.safe)r.rel=mod::motion::on(*is,*r.safe);else r.on.clear();
        note(("RETURNS he comes back to "+std::to_string(p[0])+" "+std::to_string(p[1])+" "+std::to_string(p[2])+(r.on.empty()?std::string():" on "+r.on)+"\n").c_str());}
    if((!fell&&!told)||now<r.heldUntil)return;
    mod::puppet::Transform t;if(r.safe)t=*r.safe;else{const auto& a=run->job().start.at;t.position={a.x,a.z,a.y};t.position[2]=jobGround(t.position)+.2;}
    if(const auto* is=r.on.empty()?nullptr:moversIs(r.on))t=mod::motion::from(*is,r.rel);
    t.position[2]+=.15;t.rotation=mod::puppet::turned(0);if(const auto goal=run->target())t.rotation=mod::puppet::turned(std::atan2(goal->second.x-t.position[0],goal->second.z-t.position[1]));
    if(wildHeld())wildDrop();
    if(!movePorter(t,r.on.empty())){noteLimited("returns-move",5000,"RETURNS he could not be moved");return;}
    cameraBehind(&t.rotation);behindAt=now+250;r.backAt=now;r.heldUntil=now+700;++r.count;cardsAt=0;
    note(("RETURNS "+std::string(fell?"he fell":"he was sent back")+", "+std::to_string(r.count)+" time(s)\n").c_str());}
// Dark at once, and out of it.
bool Runtime::returnsPaint(mod::overlay::Scene& scene,std::string& key){
    if(!returns||!returns->backAt||filmOn())return false;
    const uint64_t now=mod::nowMs();if(now>returns->backAt+600){returns->backAt=0;return false;}
    const double at=mod::overlay::clock()+(double(returns->backAt)-double(now))/1000;auto& f=scene.film;f.on=true;f.from=at-.05;f.cut=f.end=at;scene.play=true;key+="+back|"+std::to_string(returns->backAt);return true;}
}
