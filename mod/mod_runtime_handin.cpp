#include "runtime.h"
namespace mod_runtime {
void Runtime::tickHandin(){
    using namespace mod::handin;
    if(!sampler||!config.gameThread||!dispatchVerified)return;
    if(!handinCommand.empty()&&commandWaiting(handinCommand)){
        auto text=takeCommand(handinCommand,"handin");
        if(!handinLab.command(text,mod::runStamp()))note("HANDIN usage: trace on|off, block N (0..1000), state; stamp last\n");
        else note((native::state(*sampler)+" trace="+std::to_string(handinLab.trace)+" blocks="+std::to_string(handinLab.blocks)+"\n").c_str());
    }
    const uint64_t now=mod::nowMs();
    tickEarlyFinish(now);
    bool early=false;{std::lock_guard<std::mutex> guard(earlyLock);early=config.groupOrders&&earlyFinish.needed(now);}
    const bool needed=handinLab.needed()||early;
    if(!needed&&!handinArmed)return;
    auto state=mod::ui::read(*sampler,sampler->base,false);
    if(!state.flagsKnown||((state.flags|state.next)&mod::ui::LoadingMask))handinLab.blocks=0;
    bool ok=native::sync(*sampler,needed,handinLab.trace,[this](const Batch& b){
            if(handinLab.blocks)return handinLab.decide(b);   // the test verb wins while it is set
            std::lock_guard<std::mutex> guard(earlyLock);return earlyFinish.decide(b,mod::nowMs());},
        [this](const std::string& row){note(row.c_str());});
    handinArmed=needed||!ok;
    if(!ok&&!native::healthy())handinLab.reset(); // native logs the failed check once
}
void Runtime::lookEarlyFinish(const mod::storycases::View& v,const mod::storycases::Settings& settings,uint64_t now){
    mod::earlyfinish::View e;e.at=now;
    // A gate that failed its checks passes every confirm: nothing is asked then.
    e.rule=mod::handin::native::healthy()?mod::earlyfinish::ruleFrom(settings.earlyFinish):mod::earlyfinish::Rule::Allow;
    e.listen=!(settings.earlyByServer&&settings.earlyFinish=="allow");
    e.sharing=v.sharing;e.connected=v.connected;e.loading=v.loading;e.announced=!storyCases.announcementsRefused();
    for(auto m:storyCases.underWay()){
        // An order with several destinations, or one whose destination was never read, is not known well enough to hold back.
        auto goal=earlyGoals.find(m);if(goal!=earlyGoals.end()&&goal->second)e.orders[m]=storyCases.others(m,now);}
    for(auto& u:v.units)if(e.orders.count(u.mission))e.units.push_back(u);
    for(auto k:storyCases.arrived())if(e.orders.count(world::storycases::mission(k)))e.arrived.insert(k);
    // With the case ledger the others' hand-ins are not told as unit events: the ledger says which units another porter delivered.
    if(config.caseLedger&&caseCore)for(auto& [m,u]:caseCore->deliveredByOthers())if(e.orders.count(m))e.arrived.insert(mod::orders::UnitSync::key(m,uint8_t(u)));
    std::lock_guard<std::mutex> guard(earlyLock);earlyFinish.look(std::move(e));
}
void Runtime::tickEarlyFinish(uint64_t now){
    if(!config.groupOrders)return;
    // A cutscene vote has the key and the line first.
    const bool blocked=cutvoteHudUp||!cutvoteStep.hud.empty()||(cutvoteScene.active&&cutvoteRule!=mod::cutscene::Rule::Each)||(chatBox&&chatBox->typing());
    mod::earlyfinish::Step step;
    {std::lock_guard<std::mutex> guard(earlyLock);
     if(earlyFinish.idle()&&!earlyCaption.up())return;
     earlyFinish.hold(keyFree(0x79)&&modKey(0x79),blocked,now);   // F10, as the cutscene vote
     step=earlyFinish.step(now);}
    for(auto& line:step.log)note((line+"\n").c_str());
    for(auto& line:step.info)orderLines.push_back(mod::debugmenu::wide(line));
    if(!step.say.empty())if(auto* courier=groupCourier())courier->send(std::move(step.say));
    const bool taken=cutvoteHudUp||(debugPanel&&debugPanel->isOpen())||(editor&&editor->shown())||(jobBoard&&jobBoard->shown())||(chatBox&&chatBox->typing())||(helpPage&&helpPage->shown())||(roster&&roster->shown());
    if(!step.hud.empty()&&!jobHudReady())return;
    using W=mod::jobrunner::Telop::Who;
    const auto show=earlyCaption.tick(step.hud,taken,now);
    if(!jobHud)return;
    if(show.show){const bool other=telopOwner.show(W::Early);if(show.hide||other)jobHud->hide();
        mod::help::Place place;place.y=800;
        if(!jobHud->show(u"Story order",mod::debugmenu::wide(step.hud),place))earlyCaption.tick(std::string(),false,now);}
    else if(show.hide&&telopOwner.hide(W::Early))jobHud->hide();
}
}
