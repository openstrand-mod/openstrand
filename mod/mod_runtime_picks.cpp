// What lies about to be picked up in a job (picks.h, docs/design/picks.md): the game's own meshes that turn there with a light in them (pickart.h), what the picture says of it, what it does to whoever takes
// it, and the short sounds of a job (cues.h). Leaps and jets are the wild things' (mod_runtime_wild.cpp), size and steps the giants' (mod_runtime_giant.cpp): they ask picksGive.
#include "runtime.h"
#include "runtime_headers.h"
#include "cues.h"
#include "lightkinds.h"
#include "lampkinds.h"
#include "pickart.h"
#include "scenery.h"
#include "testmode.h"
#include <algorithm>
#include <cmath>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
using Id=mod::pickkinds::Id;using St=mod::jobs::State;using mod::cues::Cue;
constexpr double MeshMetres=260,TurnMetres=70,LightMetres=90;constexpr size_t MeshesMost=140,LightsMost=48,TurnMost=40;   // the game draws the nearest ones; those near enough to see it turn; those with a light of their own
constexpr float Bright=5200,Reach=5;                                                                       // of that light, in the game's own measure (lampkinds.h)
constexpr uint64_t FillMs=600,SettleMs=20000;
}
struct Runtime::Picks {
    struct Lies { std::string id;const mod::pickart::Mesh* mesh=nullptr;std::array<double,3> at{};Id kind=Id::Crystal;unsigned tint=0,index=0; };
    std::vector<Lies> lies;std::vector<mod::overlay::Pop> pops;uint64_t run=0,fillUntil=0,settled=0,saidAt=0;size_t settleNext=0;bool any=false;   // lies: what the game draws now
    std::optional<mod::cues::Box> box;bool boxNoted=false,ready=false,went=false,over=false;size_t boxSaid=0;unsigned reached=0;
};
// How long he still has it, milliseconds; anybody else as well.
uint64_t Runtime::picksGive(mod::pickkinds::Id id,uint64_t player) const {
    if(!pickState||!pickState->any||flyEditing)return 0;
    const auto* run=jobGlue?jobGlue->runner():nullptr;return run&&run->state()==St::Running?run->picks().left(player?player:config.playerId,id,run->now()):0;}
bool Runtime::picksAny() const {return pickState&&pickState->any;}
std::set<std::string> Runtime::picksDrawn() const {std::set<std::string> v;if(pickState&&scenerySet)for(auto& l:pickState->lies)if(l.mesh&&scenerySet->entity(l.id))v.insert(l.id.substr(5));return v;}
void Runtime::cue(mod::cues::Cue c){
    if(!pickState||!pickState->box)return;
    const auto me=anchorNow();if(me.pose.available&&!pickState->box->play(c,me.pose.position,mod::nowMs()))noteLimited("cue",5000,"CUE "+std::to_string(int(c))+" was not played: "+std::to_string(pickState->box->here())+" here, "+std::to_string(pickState->box->sounding())+" sounding "+pickState->box->why()+"\n");}
void Runtime::tickPicks(uint64_t now){
    const auto* run=jobGlue?jobGlue->runner():nullptr;if(!run&&!pickState)return;
    if(!pickState)pickState=std::make_shared<Picks>();
    auto& p=*pickState;
    // The sounds of a job are here while one is loaded.
    if(run&&!p.box&&!p.boxNoted&&sampler){p.boxNoted=true;try{p.box.emplace(mod::cues::nativeApi(*sampler));}catch(const std::exception& e){note((std::string("CUE no sounds: ")+e.what()+"\n").c_str());}}
    if(p.box&&inWorldNow()){p.box->want(run!=nullptr,now);p.box->step(now);if(p.box->here()!=p.boxSaid){p.boxSaid=p.box->here();note(("CUE "+std::to_string(p.boxSaid)+" sounds are here "+p.box->why()+"\n").c_str());}}
    if(!run){p.any=false;p.lies.clear();if(!p.box||p.box->idle())pickState.reset();return;}   // (a job that is gone before its sounds came: their files are still to be let go)
    if(p.run!=jobGlue->serial()){p.run=jobGlue->serial();p.any=mod::jobs::picksOf(run->job())>0;p.pops.clear();p.fillUntil=0;p.ready=p.went=p.over=false;p.reached=0;}
    const auto state=run->state();const uint64_t go=jobGlue->goAt();
    if(state==St::Held&&go>now&&go<=now+3200&&!p.ready){p.ready=true;cue(Cue::Ready);}
    if(state==St::Running){
        if(!p.went){p.went=true;if(p.ready&&p.box)p.box->stop(Cue::Ready,250);if(run->together())cue(Cue::Go);}
        unsigned n=0;for(unsigned c=0;c<run->job().checkpoints.size();++c)n+=run->has(c);if(n>p.reached)cue(Cue::Checkpoint);p.reached=n;}
    if(state==St::Finished&&!p.over){p.over=true;if(!editorDry)cue(Cue::Done);}
    const auto& all=run->picks();
    for(auto& t:jobGlue->takePicks()){if(t.index>=all.things().size())continue;
        const auto& lies=all.things()[t.index];const bool his=t.who==jobGlue->self(),crystal=lies.kind==Id::Crystal;const auto& k=mod::pickkinds::of(t.gives);
        if(his||!lies.own){mod::overlay::Pop q;q.at={lies.at[0],lies.at[2],lies.at[1]};q.color=mod::pickart::color(lies.kind,lies.tint);q.when=mod::overlay::clock();
            if(his&&!crystal)q.text=k.gives;
            else if(his&&mod::jobs::pointsOf(run->job())){unsigned i=0;for(auto& o:run->job().objects)if(!o.pick.empty()&&i++==t.index)q.text="+"+std::to_string(o.worth);}
            if(p.pops.size()<24)p.pops.push_back(q);}
        if(!his){if(!lies.own)note(("PICKS player "+std::to_string(t.who)+" has "+std::to_string(t.index)+" ("+std::string(k.name)+"), "+std::to_string(all.found())+" of "+std::to_string(all.crystals())+" crystals\n").c_str());continue;}
        cue(crystal?mod::jobs::pointsOf(run->job())?Cue::Like:Cue::Crystal:t.gives==Id::Blood?Cue::Blood:Cue::Boon);
        if(t.gives==Id::Blood)p.fillUntil=now+FillMs;
        if(!crystal||now>=p.saidAt+2000){p.saidAt=now;note(("PICKS he has "+std::to_string(t.index)+" ("+std::string(k.name)+"), "+std::to_string(all.found())+" of "+std::to_string(all.crystals())+" crystals\n").c_str());}}
    // All the blood and stamina there is.
    if(p.fillUntil&&now<p.fillUntil&&rescueReady()&&!inEvent){const auto me=anchorNow();const uint64_t status=me.entity?rescueApi->status(me.entity):0;float v=0,m=0;
        if(status&&rescueApi->read(status,v,m)&&m>0){if(v<m)rescueApi->set(status,m);
            float s=0,most=0;if(sampler->read(status+mod::testmode::StaminaValue,&s,4)&&sampler->read(status+mod::testmode::StaminaMax,&most,4)&&std::isfinite(s)&&std::isfinite(most)&&most>0&&most<=mod::testmode::GaugeCeiling&&s<most&&liveWriteReady())liveWrite(status+mod::testmode::StaminaValue,&most,4);}}
    else p.fillUntil=0;}
// What of it the game draws: its own mesh turns there, for the nearest; and a light in it.
void Runtime::picksWant(std::vector<mod::scenery::Want>& wants,const mod::jobs::Job* job){
    pickLamps.clear();const bool building=flyEditing&&editor&&editor->active();
    const auto* held=building&&flyHand&&!flyHand->open()&&!flyWriting&&!editor->dragging()&&flyAim.found&&flyAim.thing.empty()?mod::pickkinds::find(flyHand->held()):nullptr;   // and what is in the hand, where it would go
    if(!job||(!mod::jobs::picksOf(*job)&&!held)){if(pickState)pickState->lies.clear();return;}
    if(!pickState)pickState=std::make_shared<Picks>();
    auto& p=*pickState;const auto* run=jobGlue?jobGlue->runner():nullptr;const bool plays=!building&&run&&run->state()==St::Running;
    const auto eye=flyEditing?flycamView.at:anchorNow().pose.position;const double t=mod::overlay::clock();p.lies.clear();std::vector<std::pair<double,Picks::Lies>> near;unsigned i=0;
    for(auto& o:job->objects){const auto* k=mod::pickkinds::find(o.pick);if(!k)continue;
        const unsigned n=i++;if(plays&&!run->picks().there(n,run->now()))continue;
        Picks::Lies l;l.at={o.spawn.at.x,o.spawn.at.z,o.spawn.at.y+o.lift*.1};const double away=std::hypot(l.at[0]-eye[0],l.at[1]-eye[1],l.at[2]-eye[2]);if(away>MeshMetres)continue;
        l.id="pick/"+o.id;l.index=n;l.kind=k->id;l.tint=unsigned(std::max(0,mod::pickkinds::tint(o.tint)));l.mesh=mod::pickart::mesh(k->id,o.worth);near.push_back({away,std::move(l)});}
    if(held){Picks::Lies l;l.id="pick/in the hand";l.at={flyAim.at.x,flyAim.at.z,flyAim.at.y+mod::pickkinds::LiftDefault*.1};l.kind=held->id;l.mesh=mod::pickart::mesh(held->id);near.push_back({0,std::move(l)});}
    std::sort(near.begin(),near.end(),[](auto& a,auto& b){return a.first<b.first;});
    const float light=mod::lampkinds::by(mod::lightkinds::bright(mod::worldlight::now()));size_t lamps=0;
    for(auto& [away,l]:near){
        if(l.mesh&&p.lies.size()<MeshesMost){mod::scenery::Want w;w.id=l.id;w.location=l.mesh->location;if(!mod::scenery::parseUuid(l.mesh->uuid,w.uuid))continue;
            w.soft=true;w.moving=true;w.at=mod::pickart::placed(*l.mesh,l.at,away<TurnMetres?t:0);wants.push_back(std::move(w));p.lies.push_back(l);}
        if(away<LightMetres&&lamps<LightsMost){++lamps;mod::lamps::Lamp x;x.at=l.at;x.colour=mod::pickart::light(mod::pickart::color(l.kind,l.tint));x.strength=Bright*light;x.reach=Reach;pickLamps[l.id]=x;}}}
// Every frame: those near him turn.
void Runtime::picksFrame(){
    if(!scenerySet||!pickState||pickState->lies.empty())return;
    auto& p=*pickState;const uint64_t now=mod::nowMs();const size_t due=now>=p.settled+SettleMs/TurnMost?p.settleNext++%TurnMost:TurnMost;if(due<TurnMost)p.settled=now;   // one of them at a time
    const auto eye=flyEditing?flycamView.at:anchorNow().pose.position;const double t=mod::overlay::clock();
    for(size_t n=0;n<p.lies.size()&&n<TurnMost;++n){auto& l=p.lies[n];if(!l.mesh||std::hypot(l.at[0]-eye[0],l.at[1]-eye[1],l.at[2]-eye[2])>TurnMetres||!scenerySet->entity(l.id))continue;
        scenerySet->carry(l.id,mod::pickart::placed(*l.mesh,l.at,t));if(n==due)scenerySet->settle(l.id);}}
// In the picture: what is there now, what was just taken, and what he has of it.
bool Runtime::picksPaint(mod::overlay::Scene& scene,std::string& key){
    const auto* run=jobGlue?jobGlue->runner():nullptr;if(!run||!pickState||!pickState->any)return false;
    auto& p=*pickState;const auto st=run->state();if(st!=St::Running&&st!=St::Ready&&st!=St::Held)return false;
    const auto& all=run->picks();const uint64_t now=run->now();const double at=mod::overlay::clock();
    for(unsigned i=0;i<all.things().size();++i){const auto& x=all.things()[i];if(st==St::Running&&!all.there(i,now))continue;
        const mod::overlay::Vec3 q{x.at[0],x.at[2],x.at[1]};if(std::hypot(q[0]-arenaEye[0],q[1]-arenaEye[1])>mod::overlay::GemsFar)continue;
        bool drawn=false;for(auto& l:p.lies)if(l.index==i)drawn=l.mesh&&scenerySet&&scenerySet->entity(l.id);
        scene.gems.push_back(mod::pickart::gem(x.kind,x.tint,q,drawn));}
    p.pops.erase(std::remove_if(p.pops.begin(),p.pops.end(),[&](auto& q){return at>q.when+mod::overlay::PopSeconds;}),p.pops.end());scene.pops=p.pops;
    if(st==St::Running){
        if(const unsigned n=all.crystals();n&&!mod::jobs::pointsOf(run->job())){unsigned need=n,have=all.found();for(auto& s:run->job().stages)for(auto& o:s.objectives)if(o.kind==mod::jobs::ObjectiveKind::Collect){const int tint=mod::pickkinds::tint(o.to);need=o.cases?o.cases:all.crystals(tint);have=o.cases?all.taken(tint):all.found(tint);}
            have=std::min(have,need);mod::overlay::Boon b;b.icon=mod::icons::Crystal;b.color=mod::pickkinds::Tints[0].color;b.text=std::to_string(have)+" of "+std::to_string(need);b.part=float(have)/float(need);scene.boons.push_back(b);}
        for(auto id:{Id::Leap,Id::Speed,Id::Shield,Id::Giant})if(const uint64_t left=all.left(jobGlue->self(),id,now)){const auto& k=mod::pickkinds::of(id);mod::overlay::Boon b;b.icon=mod::pickart::sign(id);b.color=k.color;b.part=float(left)/float(k.seconds*1000);b.text=std::to_string((left+999)/1000)+" s";b.hurry=left<3000;scene.boons.push_back(b);}}
    if(scene.gems.empty()&&scene.pops.empty()&&scene.boons.empty())return false;
    key+="+picks";return true;}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
