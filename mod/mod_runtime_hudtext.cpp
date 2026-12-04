// The group story display in the mod (storypanel.h for the rows, hudtext.h for the elements; docs/reference/features/story-panel.md):
// the order strip and the group panel, drawn with the game's own HUD text. The game thread decides the rows from the group story
// state and the facts of the game; the elements are made, changed and hidden only inside the HUD update (the info log's pre-update,
// uiprobe::hudTapOn), as the game itself changes its HUD. Fake builds (MOD_FAKE_NETWORK) apply the same panels from the tick with a
// backend that makes nothing, so a test reads the rows the game would draw.
#include "runtime.h"
#include <chrono>
#include <thread>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
// Strip: under the game's order tracker (about x 128-840, y 120-200 on a 1920x1080 canvas; up to three to-dos below the mission
// name, so the strip starts lower). Board: the same corner, taller; the strip is not shown while it is.
constexpr float StripX=128,StripY=232,BoardX=128,BoardY=212;
// The text size and the line height (canvas pixels): the game's own HUD text is 11-16 (the order tracker's lines about 13); a line
// of lines joined with <br> is about 1.7 times the size (measured live at 14: 16 of 720 screen pixels = 24 of 1080). Tune FontSize here.
constexpr int FontSize=14;constexpr float LineHeight=24;
// Held over the pause menu the panel moves below the menu's entries (the menu list ends near y 560 of the 1080 canvas).
constexpr float BoardPausedY=580;
// false: the panel and the strip are not shown while the pause menu is open (the panel drew dimmed and sliced under its backdrop).
constexpr bool PanelOverMenu=true;
constexpr mod::hudtext::Place StripPlace{mod::hudtext::Anchor::TopLeft,StripX,StripY,1300,LineHeight,FontSize,0,1,3};
constexpr mod::hudtext::Place BoardPlace{mod::hudtext::Anchor::TopLeft,BoardX,BoardY,1300,LineHeight,FontSize,1,8,3};
}
mod::hudtext::Backend Runtime::storyBackend(){
    mod::hudtext::Backend b;
#ifdef MOD_FAKE_NETWORK
    auto next=std::make_shared<uint64_t>(0x5000);
    b.make=[next](const mod::hudtext::Item&){*next+=0x100;return *next;};
    b.setText=[](uint64_t,const std::u16string&){};
    b.show=[](uint64_t,bool){};
    b.alive=[](uint64_t,int){return true;};
    b.destroy=[](uint64_t,int){};
    b.placed=[](uint64_t){return true;};   // the fake has no layout: the panel is tested in its multi-block mode (hudtext_test has the fallback)
#else
    auto n=storyNative;auto* sp=sampler.get();
    b.make=[this,n,sp](const mod::hudtext::Item& it)->uint64_t{
        namespace up=mod::uiprobe;
        const uint64_t H=storyCanvas.load(),logic=storyLogic.load();if(!H||!logic)return 0;
        // The info log's text resource: its typeface and style are borrowed (the probe's way), and it must be one.
        uint64_t res=0,stock=0,vt=0;
        if(!sp->read(logic+up::LogicResource,&res,8)||!res||!sp->read(res+up::InfoLogTextElement,&stock,8)||!stock||!sp->read(stock,&vt,8)||vt!=sp->base+up::TextResVtable)return 0;
        // The look of the order tracker's text (style "dropshadow"): borrowed from it when the canvas has one, else the info log's.
        std::vector<std::string> names;
        const uint64_t look=up::textResourceWithStyle(*sp,sp->base,H,"dropshadow",&names);
        storyLookFound=look!=0;
        if(storyLookNotes<4){++storyLookNotes;
            std::string l;for(auto& n2:names)l+=(l.empty()?"":",")+n2;
            note(("STORYPANEL text look: "+std::string(look?"dropshadow (the tracker's)":"the info log's (no dropshadow text found; styles in the canvas: "+l+")")+"\n").c_str());}
        if(look){uint64_t lvt=0;if(sp->read(look,&lvt,8)&&lvt==sp->base+up::TextResVtable)stock=look;}
        const uint64_t el=n->makeText(H,stock,mod::hudtext::textWrites(it));if(!el)return 0;
        // As the probe's PostMenu step drew bright over the pause menu: made and listed on layer 0, shown, then moved to the layer it is for.
        n->addRoot(H,0,el);
        if(it.layer!=0){n->showElement(el,false,0.f);n->showElement(el,true,0.f);n->removeRoot(H,0,el);n->addRoot(H,it.layer,el);}
        // A draw root's fade is constructed 0 and only a visibility change sets it: hide, then show (uiprobe.h).
        n->showElement(el,false,0.f);n->showElement(el,true,0.f);return el;};
    b.setText=[n,sp](uint64_t el,const std::u16string& t){
        n->setText(mod::uiprobe::textOf(*sp,el),t);};
    b.show=[n](uint64_t el,bool on){n->showElement(el,on,0.f);};
    b.alive=[this,sp](uint64_t el,int layer){return mod::uiprobe::rootListed(*sp,storyCanvas.load(),layer,el);};
    b.placed=[sp](uint64_t el){
        // The layout writes the element's transform; a parentless element keeps the identity (translation 0,0).
        float t[2]{};const uint64_t te=mod::uiprobe::textOf(*sp,el);
        return sp->read(te+mod::uiprobe::ElTransform+0x30,t,sizeof t)&&(t[0]>1.f||t[0]<-1.f||t[1]>1.f||t[1]<-1.f);};
    b.destroy=[this,n](uint64_t el,int layer){n->showElement(el,false,0.f);n->removeRoot(storyCanvas.load(),layer,el);};
#endif
    return b;}
void Runtime::storyTap(uint64_t logic){
#ifndef MOD_FAKE_NETWORK
    uint64_t H=0;if(!sampler||!sampler->read(logic+mod::uiprobe::LogicCanvas,&H,8)||!H)return;
    storyLogic.store(logic);storyCanvas.store(H);++storyTaps;
    // The pause menu is seen here, in the HUD update (the mod's tick does not run while it is open): when it opens or closes the panel
    // is added to the draw list again, lower while paused, inside this very update.
    {const bool paused=mod::photomode::pausedOnly(mod::ui::read(*sampler,sampler->base,true));
     if(paused!=storyTapPaused.exchange(paused)&&storyBoard&&PanelOverMenu){
         storyBoard->replace(paused?BoardPausedY:BoardY);
         note(("STORYPANEL pause seen in the HUD update: paused="+std::to_string(paused)+" taps="+std::to_string(storyTaps.load())+"\n").c_str());}}
    if(storyStrip)storyStrip->apply(H);
    if(storyBoard)storyBoard->apply(H);
#else
    (void)logic;
#endif
}
void Runtime::tickStoryPanel(uint64_t now){
    if(!config.storyPanel)return;
    if(!storyPanelTried){
        storyPanelTried=true;
        try{
#ifndef MOD_FAKE_NETWORK
            if(!sampler)throw std::runtime_error("no game memory reader");
            storyNative=std::make_shared<mod::uiprobe::Native>(mod::uiprobe::native(*sampler));   // checks the pinned bytes of every call
#endif
            storyStrip=std::make_unique<mod::hudtext::Panel>(StripPlace,mod::storypanel::StripRows,storyBackend());
            storyBoard=std::make_unique<mod::hudtext::Panel>(BoardPlace,mod::storypanel::PanelRows,storyBackend());
#ifndef MOD_FAKE_NETWORK
            const std::string why=mod::uiprobe::hudTapOn(*sampler,[](void* self,uint64_t logic){static_cast<Runtime*>(self)->storyTap(logic);},this);
            if(!why.empty())throw std::runtime_error(why);
#endif
            storyPanelUp=true;
            note(("STORYPANEL on: hold key "+std::to_string(config.storyPanelKey)+" for the group panel\n").c_str());
        }catch(const std::exception& e){
            storyPanelWhy=e.what();storyStrip.reset();storyBoard.reset();
            note(("STORYPANEL unavailable: "+storyPanelWhy+"\n").c_str());}}
    if(!storyPanelUp)return;
    // The facts, every tick (a cutscene or a load hides at once); the rows at most 5 times a second unless a fact changed.
    mod::storypanel::Facts f;
    f.inWorld=cache.available&&!cache.gated;
    f.cutscene=mod::storypanel::cutsceneFact(gameEvent?gameEvent():inEvent,pauseOnlyNow);
    f.loading=!f.inWorld;
    f.paused=pauseOnlyNow;f.photoMode=photoModeNow&&!pauseOnlyNow;
    f.dead=vitalsSeen.dead||vitalsSeen.caught;
    f.held=f.inWorld&&modKey(config.storyPanelKey)&&(PanelOverMenu||!pauseOnlyNow);
    const bool same=f.inWorld==storyFacts.inWorld&&f.cutscene==storyFacts.cutscene&&f.loading==storyFacts.loading&&f.paused==storyFacts.paused
                    &&f.photoMode==storyFacts.photoMode&&f.dead==storyFacts.dead&&f.held==storyFacts.held;
    const bool anything=mod::storypanel::stripShown(f)||mod::storypanel::panelShown(f)||storyStripWanted||storyBoardWanted;
    if(same&&now<storyPanelAt+(f.held?200:500)){
#ifdef MOD_FAKE_NETWORK
        storyStrip->apply(1);storyBoard->apply(1);
#endif
        return;}
    if(f.held!=storyFacts.held||f.paused!=storyFacts.paused)
        note(("STORYPANEL facts held="+std::to_string(f.held)+" paused="+std::to_string(f.paused)+" in_world="+std::to_string(f.inWorld)+" cutscene="+std::to_string(f.cutscene)
              +" loading="+std::to_string(f.loading)+" taps="+std::to_string(storyTaps.load())+"\n").c_str());
    storyFacts=f;storyPanelAt=now;
    mod::storypanel::Rows r;
    if(anything)r=mod::storypanel::rows(storyStateDocument(),f);
    storyStripWanted=!r.strip.empty();storyBoardWanted=!r.panel.empty();
    storyStrip->want(std::move(r.strip));storyBoard->want(std::move(r.panel));++storyPanelSets;
#ifdef MOD_FAKE_NETWORK
    storyStrip->apply(1);storyBoard->apply(1);
#endif
}
void Runtime::shutdownStoryPanel(){
    if(!storyPanelUp)return;
    // Hidden by the next HUD update, then the tap is taken out; the HUD update is not left calling into this module.
    storyStrip->want({});storyBoard->want({});
#ifndef MOD_FAKE_NETWORK
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    mod::uiprobe::hudTapOff();
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
#endif
    storyPanelUp=false;}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
