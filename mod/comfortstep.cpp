#include "comfortstep.h"
#include "areachange.h"
#include "gamelayout.h"
#include "image.h"
#include "mule_goal.h"
#include "settingsmatch.h"
#include "vehicleload.h"
namespace mod::comfort {
uint64_t Step::options() const {
    const uint64_t profile=pointer(s_.base+settingsmatch::ProfileGlobalRva);return profile?pointer(profile+settingsmatch::ProfileBlock+settingsmatch::ProfileBytes):0;}
void Step::tips(uint64_t now) {
    if(now<tipsAt_+1000)return;
    tipsAt_=now;if(tips_.tick([this](uint64_t a,void* p,size_t n){return s_.read(a,p,n);},write_,options()))note_("FLOW the cards with tips: the game's own option at never\n");
}
void Step::camera(bool player,uint64_t now) {
    if(now<cameraAt_+1000)return;
    cameraAt_=now;const auto read=[this](uint64_t a,void* p,size_t n){return s_.read(a,p,n);};
    if(camera_.tick(read,write_,options(),player?pointer(s_.base+game::DSPlayerSystem::Slot):0))note_("FLOW the camera at BTs: the game's own option on\n");
}
void Step::results() {
    const uint64_t hub=pointer(s_.base+game::UIHub::Slot);if(!hub)return;
    const auto read=[this](uint64_t a,void* p,size_t n){return s_.read(a,p,n);};
    const auto did=results_.tick(read,write_,pointer(hub+flow::HubResults),[this](uint64_t r){return s_.base+r;});
    if(did!=flow::Page::None)note_(did==flow::Page::Held?"FLOW results: the game's own auto-skip on\n":"FLOW results: the last page confirmed\n");
}
// The world is loaded and the loading screen waits for "Resume game": pressed once that held for a moment (areachange.h, a group's travel does the same).
void Step::loading(uint64_t now) {
    if(!loadPins_){auto s=s_;if(s.sections.empty())s.sections=areachange::imageSections(s);loadPins_=areachange::pins(s);}
    if(!loadPins_->empty()){if(loadAt_!=~0ull){loadAt_=~0ull;note_("FLOW loading screens: not on this build: "+*loadPins_+"\n");}return;}
    if(!areachange::acceptWaiting(areachange::read(s_)))loadAt_=0;
    else if(!loadAt_)loadAt_=now;
    else if(now>=loadAt_+800){loadAt_=now+1200;
        const uint64_t f=s_.base.at(areachange::PressAccept);if(!image::unmapped(f)){reinterpret_cast<void(*)(void*)>(f)(nullptr);note_("FLOW loading screen: resumed by itself\n");}}
}
void Step::scenes(flow::Scenes want,const cutstate::Tracker::Out& cut,bool others,const Vote* vote,uint64_t now) {
    if(want==flow::Scenes::Off)return;
    const auto read=[this](uint64_t a,void* p,size_t n){return s_.read(a,p,n);};const bool known=cut.kind!=cutstate::Kind::None&&cut.rootKnown;
    cutscene::Scene scene;
    if(vote)scene=vote->scene;
    else{const auto state=cutscene::read(s_);identify_.expectRoot(1500);identify_.root(known?&cut.root:nullptr);
        cutscene::native::sync(s_,state,false,{},{});scene=identify_.sample(state,now);}
    const bool repeated=known&&listed_.has(read,s_.base+flow::SceneList,cut.root);
    if(skipper_.ask(scene.occurrence,scene.active,scene.skippable,want==flow::Scenes::All||repeated,others,now)){
        note_("FLOW scene "+std::to_string(scene.id)+(repeated?" (one the game repeats)":"")+": skipped by itself\n");
        if(vote)vote->cast(scene.id);else trigger_.ask(scene);}
    if(!vote){cutscene::Trigger::Ops ops;ops.open=[&]{return cutscene::native::open(s_,scene);};ops.skip=[&]{return cutscene::native::skip(s_,scene);};trigger_.tick(scene,now,ops);}
    if(!scene.active&&!trigger_.pending())trigger_.reset();
}
std::vector<cargolabels::Case> loaded(const discovery::Sampler& s,uint64_t manager,const std::vector<cargo::Record>& records) {
    std::vector<cargolabels::Case> cases;
    for(auto& r:records){
        if(r.carrier!=cargolabels::Cart&&r.carrier!=cargolabels::Truck&&r.carrier!=cargolabels::Bike)continue;
        uint64_t handle=0;if(!s.read(vehicleload::recordAddress(manager,r.index)+game::DSBaggage2::Handle,&handle,8))continue;
        cases.push_back({handle,r.carrier,r.carrierId,r.hash,r.mission});}
    return cases;
}
flow::Write gameWrite() {
    auto writable=mulegoal::nativeWritable();auto poke=mulegoal::nativePoke();
    return [writable,poke](uint64_t a,const void* from,size_t n){if(!writable(a,n))return false;poke(a,from,n);return true;};
}
}
