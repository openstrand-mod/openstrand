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
    if(mod::delivery::lab().active())mod::delivery::lab().tick([this](const std::string& line){note((line+"\n").c_str());},now);
    stepOneHandin(now);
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
    e.dialogs=config.storyDialogs&&!storyDialogsRefused;
    for(auto m:storyCases.underWay()){
        // An order with several destinations, or one whose destination was never read, is not known well enough to hold back.
        auto goal=earlyGoals.find(m);if(goal!=earlyGoals.end()&&goal->second)e.orders[m]=storyCases.others(m,now);}
    for(auto& u:v.units)if(e.orders.count(u.mission))e.units.push_back(u);
    // The ledger says which units another porter delivered.
    if(config.caseLedger&&caseCore)for(auto& [m,u]:caseCore->deliveredByOthers())if(e.orders.count(m))e.arrived.insert(mod::orders::UnitSync::key(m,uint8_t(u)));
    std::lock_guard<std::mutex> guard(earlyLock);earlyFinish.look(std::move(e));
}
void Runtime::tickEarlyFinish(uint64_t now){
    // The joiner's question (joinerask.h, docs/design/joiner-cargo.md) is a dialog of the same kind, wanted beside the early-finish questions.
    // Nobody can be asked when the game's dialogs are not available here: the server's fallback decides at once.
    std::vector<mod::storydialog::Want> joinerWants;
    if(caseCore&&caseCore->question().active){
        if(!config.storyDialogs||storyDialogsRefused){caseCore->answer("timeout");note("JOINER the question cannot be shown here: the server's fallback decides\n");}
        else joinerWants=joinerAsker.wants(caseCore->question(),now);}
    if(!config.groupOrders&&joinerWants.empty()&&!storyDialogs.up())return;
    // A cutscene vote has the key and the line first.
    const bool blocked=cutvoteHudUp||!cutvoteStep.hud.empty()||(cutvoteScene.active&&cutvoteRule!=mod::cutscene::Rule::Each)||(chatBox&&chatBox->typing());
    mod::earlyfinish::Step step;
    {std::lock_guard<std::mutex> guard(earlyLock);
     if(earlyFinish.idle()&&!earlyCaption.up()&&!storyDialogs.up()&&joinerWants.empty())return;
     if(config.groupOrders){
         earlyFinish.hold(keyFree(0x79)&&modKey(0x79),blocked,now);   // F10, as the cutscene vote
         step=earlyFinish.step(now);}}
    if(config.storyDialogs||storyDialogs.up()){auto wants=step.dialogs;for(auto& w:joinerWants)wants.push_back(std::move(w));driveStoryDialogs(wants,now);}
    // The dialog says the same as the caption: while one is up the caption stays down.
    if(storyDialogs.up())step.hud.clear();
    if(step.told&&!terminalNow)step.hud.clear();   // the message log has just said it; only a terminal hides that
    for(auto& line:step.log)note((line+"\n").c_str());
    for(auto& line:step.info)storyLines.push_back(mod::debugmenu::wide(line));
    if(!step.say.empty())if(auto* courier=groupCourier())courier->send(std::move(step.say));
    const bool taken=cutvoteHudUp||(debugPanel&&debugPanel->isOpen())||(editor&&editor->shown())||(jobBoard&&jobBoard->shown())||(chatBox&&chatBox->typing())||(helpPage&&helpPage->shown())||(roster&&roster->shown());
    const bool onCard=storyOnCards(now);
    if(!step.hud.empty()&&!onCard&&!jobHudReady())return;
    using W=mod::jobrunner::Telop::Who;
    const auto show=earlyCaption.tick(step.hud,taken,now);
    if(show.hide&&earlyNote.on){earlyNote={};if(!show.show)return;}
    if(show.show&&onCard){earlyNote=mod::hudcards::note({mod::debugmenu::wide(common::tongue::say("Story order")),mod::debugmenu::wide(common::tongue::say(step.hud))});return;}   // where a vote stands
    if(!jobHud)return;
    if(show.show){const bool other=telopOwner.show(W::Early);if(show.hide||other)jobHud->hide();
        mod::help::Place place;place.y=800;
        if(!jobHud->show(u"Story order",mod::debugmenu::wide(step.hud),place))earlyCaption.tick(std::string(),false,now);}
    else if(show.hide&&telopOwner.hide(W::Early))jobHud->hide();
}
void Runtime::driveStoryDialogs(const std::vector<mod::storydialog::Want>& wants,uint64_t now){
    namespace sd=mod::storydialog;
    if(!sampler||!config.gameThread||!dispatchVerified)return;
    if(!storyDialogPort){
        if(wants.empty()||storyDialogsRefused||now<storyDialogsRetry)return;
        std::string why;auto game=sd::makePort(*sampler,why);
        if(game||config.overlay)storyDialogPort=askStory(std::move(game));
        else{storyDialogsRefused=true;note(("STORYDIALOG unavailable, the questions stay captions: "+why+"\n").c_str());health.unsupported("story_dialogs","questions to the group stay short messages here (the game's dialog calls differ)",mod::nowMs());return;}
    }
    // What the game shows: from its own state flags (ui.h); nothing opens over a load, a cutscene, Game Over, a pause or another page.
    namespace ui=mod::ui;
    const auto st=ui::read(*sampler,sampler->base,false);
    sd::Env env;env.known=st.flagsKnown;
    if(st.flagsKnown){
        const uint64_t f=st.flags|st.next;
        env.loading=f&ui::LoadingMask;env.paused=f&ui::PausedMask;env.menu=f&ui::MenuMask;env.cutscene=f&ui::CutsceneMask;
        env.gameOver=f&(ui::bit(13)|ui::bit(14)|ui::bit(31+11)|ui::bit(31+12));   // GameOver, Faint, PlayerDied, PlayerFainted
        env.busy=(f&ui::StoppingMask)&&!(f&(ui::LoadingMask|ui::PausedMask|ui::MenuMask|ui::CutsceneMask));
    }
    // Another page is up (a menu the game opened, not ours).
    env.pageUp=st.menuKnown&&st.page!=0&&!storyDialogs.up();
    if(!storyDialogs.words)storyDialogs.words=[this](const std::u16string& t){return pageWords(t);};
    auto results=storyDialogs.step(now,wants,env,*storyDialogPort);
    for(const auto& line:storyDialogs.takeLog())note((line+"\n").c_str());
    if(!results.empty()){
        std::lock_guard<std::mutex> guard(earlyLock);
        for(const auto& r:results){
            if(mod::joinerask::Asker::ours(r.id)){const auto a=joinerAsker.answered(r,now);if(!a.empty()&&caseCore){caseCore->answer(a);note(("JOINER answered: "+a+"\n").c_str());}}
            else earlyFinish.answered(r.id,r.outcome,r.row,now);}
    }
}
void Runtime::shutdownStoryDialogs(){
    if(storyDialogPort){storyDialogs.shutdown(*storyDialogPort);storyDialogPort.reset();}
    mod::storydialog::restoreSlots();
}
}
