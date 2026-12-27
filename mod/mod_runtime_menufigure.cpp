// The figure of the cargo menu as this player's character (menufigure.h, docs/design/character-choice.md 3.8). The self view's
// body in the field stays where it is; a second body of the same character, without copies of the gear, is made as soon as that one
// stands, takes its first poses deep under the ground, and waits hidden for the menu. While the figure stands:
//   1. the body is on the figure's place, or 60 m under it until it has its first poses (its bind pose is never seen);
//   2. the figure's own pose is published for it, by the tick and by every frame between two ticks;
//   3. then the figure's own meshes go. His gear and the cases stay the game's: the menu moves them about.
// When the menu closes the figure gets its meshes back first, then the body is hidden.
#include "runtime_selfview.h"
#include "charlooks.h"
#include "menufigure.h"
#include <sstream>
namespace mod_runtime {
namespace {
namespace mf=mod::menufigure;namespace cb=mod::charbody;
constexpr uint64_t Key=0;                       // the body's slot in its own Bodies and Poser
constexpr uint64_t KeepS=3600;                  // a hidden body is kept this long for the next menu
}
struct Runtime::MenuFigureState {
    bool tried=false,usable=false;mod::charlooks::PartsApi parts;mf::Hider hider;
    std::unique_ptr<cb::Bodies> bodies;std::unique_ptr<mod::charpose::Poser> poser;mod::selfview::Ready ready;
    uint64_t porter=0,figure=0,rated=0,openedAt=0;bool armed=false,open=false,told=false,warm=false;uint8_t pick=0;unsigned opens=0;int kind=-1;
};
void Runtime::menuFigureDrop(){
    auto& m=*menuFigure;m.armed=false;
    if(m.hider.figure()&&!m.hider.show(m.parts))m.hider.forget();
    if(m.poser)m.poser->forget();
    if(m.bodies&&m.bodies->size())m.bodies->clear();
    m.ready.reset();m.open=m.told=m.warm=false;}
void Runtime::tickMenuFigure(uint64_t now){
    auto& m=*menuFigure;m.armed=false;
    const auto& self=*selfState;
    if(!sampler||!self.started)return;
    const bool wanted=config.selfCharacter&&self.pick!=characters::SamId&&animHookUp()&&!self.gate.refused(self.pick);
    if(!wanted&&!m.hider.figure()&&!(m.bodies&&m.bodies->size()))return;   // a player who kept Sam: nothing is read
    if(!m.tried){m.tried=true;
        try{
#ifdef _WIN32
            mf::nativeChecks(*sampler);m.parts=mod::charlooks::nativeParts(*sampler);
#endif
            m.usable=bool(m.parts.tree)&&bool(m.parts.set);}
        catch(const std::exception& e){note((std::string("MENUFIGURE unavailable: ")+e.what()+" (the cargo menu shows Sam)\n").c_str());}}
    if(!m.usable)return;
    const uint64_t porter=anchorNow().entity;
    if(porter!=m.porter){m.hider.forget();m.ready.reset();m.porter=porter;m.open=m.told=m.warm=false;}
    const auto scene=mf::read(*sampler);
    const bool open=wanted&&mf::stands(scene,porter);
    if(open!=m.open){m.open=open;
        if(open){m.openedAt=now;++m.opens;m.kind=scene.kind;note(("MENUFIGURE menu "+std::to_string(m.opens)+" opens (kind "+std::to_string(scene.kind)+", state "+std::to_string(scene.state)+")\n").c_str());}
        else note(("MENUFIGURE the menu is closed ("+std::to_string(m.hider.again())+" parts were shown again meanwhile)\n").c_str());}
    if(!open&&m.hider.figure()&&m.hider.show(m.parts))m.told=false;          // the figure's meshes first
    if(m.bodies&&m.pick!=self.pick){m.bodies->clear();m.ready.reset();m.warm=false;}
    m.pick=self.pick;
    if(!m.bodies){
        if(!open&&!self.onSam)return;
        try{auto api=cb::nativeApi(*sampler,[this]{return menuFigure->porter;},[this](const std::string& r){note(("MENUFIGURE "+r).c_str());});
            api.detach=[this](uint64_t entity){if(menuFigure->poser)menuFigure->poser->detach(entity);};
            auto forget=api.forgetWorld;api.forgetWorld=[this,forget]{if(menuFigure->poser)menuFigure->poser->forget();if(forget)forget();};
            mod::characterrules::Settings s;s.loadMs=config.characterLoadMs;s.retries=config.characterRetries;s.retryS=config.characterRetryS;s.hideS=KeepS;
            m.bodies=std::make_unique<cb::Bodies>(std::move(api),s,[this](const std::string& r){note(("MENUFIGURE "+r).c_str());});}
        catch(const std::exception& e){m.usable=false;note((std::string("MENUFIGURE unavailable: ")+e.what()+" (the cargo menu shows Sam)\n").c_str());return;}}
    // Before the first menu: the body is made and posed once, out of sight, so the menu shows the character from its first moment.
    const bool warm=!open&&!m.warm&&self.onSam;
    if(!open&&!warm&&!m.bodies->size())return;
    // ---- the body: on the figure once it has poses, hidden while no menu is open
    mod::puppet::Transform at;bool placed=false;
    const uint64_t from=open?scene.figure:porter;
    if(open||warm){const auto pose=mod::puppet::readEntityPose(*sampler,from);if(pose.available){at=mod::puppet::transform(pose);placed=true;}}
    const bool ready=m.ready.ready(now);
    if(warm&&ready){m.warm=true;note("MENUFIGURE your character is ready for the cargo menu\n");}
    cb::Want w;w.player=Key;w.id=self.pick;w.shown=placed;w.at=at;
    if(!ready||!open)w.at.position[2]-=cb::SpawnBelowMetres;
    cb::Context ctx;ctx.now=now;ctx.world=porter;ctx.stopped=!porter||photoGuard.paused();
    m.bodies->tick(ctx,{w});
    const uint64_t e=m.bodies->entity(Key);const bool live=e&&m.bodies->state(Key)==cb::State::Live;
    // Without a body with poses in its place the figure has its own meshes: the menu never shows nobody.
    if(m.hider.figure()&&!(open&&placed&&live&&ready)){if(m.hider.show(m.parts))m.told=false;}
    if(!live){if(m.poser&&m.poser->size())m.poser->tick(now,{},self.samNames);m.ready.feed(false,0,now);m.warm=false;return;}
    if(!placed){   // it waits, hidden, for the next menu: out of the hook, its latch kept (charpose.h)
        mod::charpose::Player p;p.player=Key;selfPose(*this,porter,e,p);p.shown=p.posed=false;characterPoseBoard().clear(e);
        if(m.poser)m.poser->tick(now,{p},self.samNames);
        m.ready.feed(false,0,now);return;}
    // ---- its pose: the figure's
    m.figure=from;
    mod::charpose::Player p;p.player=Key;p.shown=true;p.armSpreadDeg=characters::fitFor(self.pick).arm_spread_deg;
    selfPose(*this,m.figure,e,p);if(!p.posed)characterPoseBoard().clear(e);
    if(!m.poser)m.poser=selfPoser(*this,"MENUFIGURE ");
    m.poser->tick(now,{p},self.samNames);
    uint64_t writes=0,refused=0;auto* hook=mod::animpose::hook();
    if(hook&&m.poser->registered(Key))hook->bodyCounters(p.body.model,writes,refused);
    m.ready.feed(m.poser->registered(Key),writes,now);
    if(hook&&!selfBodyLive())hook->tick(now,true,config.characterForceMs);
    updateEveryFrame(e,m.rated,"your character in the cargo menu");
    // ---- the figure's own meshes go once the body stood in its place in a tick with poses
    if(open&&ready&&m.bodies->shownEntity(Key)&&m.hider.hide(m.figure,m.parts)){m.armed=true;
        if(!m.told){m.told=true;const auto* b=characters::findById(self.pick);
            note(("MENUFIGURE showing "+std::string(b?b->key:"?")+" in the cargo menu, "+std::to_string(now-m.openedAt)+" ms after it opened ("+std::to_string(m.hider.hidden())+" top parts of the figure hidden)\n").c_str());}}}
// Every game frame between two ticks: the body goes on with the figure's pose of this frame.
void Runtime::menuFigureFrame(){
    auto& m=*menuFigure;
    if(!m.armed||!sampler||!m.bodies||photoGuard.paused())return;
    const uint64_t body=m.bodies->shownEntity(Key);const auto pose=mod::puppet::readEntityPose(*sampler,m.figure);
    if(!body||!pose.available||!m.bodies->follow(Key,mod::puppet::transform(pose)))return;
    mod::charpose::Player p;selfPose(*this,m.figure,body,p);}
}
