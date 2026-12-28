// The group story display in the mod (storypanel.h for the rows, hudtext.h for the elements; docs/reference/features/story-panel.md):
// the order strip and the group panel, drawn with the game's own HUD text. The game thread decides the rows from the group story
// state and the facts of the game; the elements are made, changed and hidden only inside the HUD update (the info log's pre-update,
// uinative::hudTapOn), as the game itself changes its HUD. Fake builds (MOD_FAKE_NETWORK) apply the same panels from the tick with a
// backend that makes nothing, so a test reads the rows the game would draw.
#include "runtime.h"
#include "../common/tongue.h"
#include "storycards.h"
#include "../core/build_id.h"
#include <chrono>
#include <thread>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
// Strip: under the game's order tracker (about x 128-840 on a 1920x1080 canvas: the episode, the goal, the order and its first to-do end at
// y 270, live st54, where a strip at y 232 was drawn over the to-do; a second to-do fits too). The game's own lines on the left start at
// y 530. Board: the same corner, taller; the strip is not shown while it is.
constexpr float StripX=128,StripY=330,BoardX=128,BoardY=212;
// The text size and the row step (canvas pixels): the game's own HUD text is 11-16 (the tracker's lines about 13). One text element per row, row i at
// y + i*RowStep, so spacing is exact; lines joined with <br> in one element were about 33 apart live and collided with the next block.
constexpr int FontSize=14;constexpr float RowStep=34;
constexpr mod::hudtext::Place StripPlace{mod::hudtext::Anchor::TopLeft,StripX,StripY,1300,RowStep,FontSize,0};
constexpr mod::hudtext::Place BoardPlace{mod::hudtext::Anchor::TopLeft,BoardX,BoardY,1300,RowStep,FontSize,1};
// While the game shows its orders with their to-dos it has the left side down to y 430: the held panel is beside it (live gs56: one on top of the other).
constexpr mod::hudtext::Place BoardSidePlace{mod::hudtext::Anchor::TopLeft,860,BoardY,1040,RowStep,FontSize,1};
// The two cards (storycards.h) sit in the right part of the 1920 canvas, left aligned from x 1180. They are 680 wide: a full row of 56
// characters needs about 660 (live gs28: at 520 a row broke after 43 and its rest lay over the next one). The hand-in card is at y 584: above it
// the delivery page has its person and order block (to about y 555), below it are the usable
// materials (from y 810). The vote card is at the top. Both are on the layer over the pause menu; the hand card over the terminal's menu is
// proven (cd5, gs28); the vote card over a movie is not yet (it needs two players in one cutscene).
constexpr float CardX=1180,CardWidth=680;
// The status screen (modstatus.h): where the group panel draws, on the same layer; the strip and the panel are hidden while it is open.
constexpr mod::hudtext::Place StatusPlace{mod::hudtext::Anchor::TopLeft,BoardX,BoardY,1300,RowStep,FontSize,1};
constexpr mod::hudtext::Place HandPlace{mod::hudtext::Anchor::TopLeft,CardX,584,CardWidth,RowStep,FontSize,1};
// The hand-in page has the pictures of the cargo there, three rows of them for an order of nine (to y 770, live gs33): the card goes under them.
constexpr mod::hudtext::Place HandLowPlace{mod::hudtext::Anchor::TopLeft,CardX,815,CardWidth,RowStep,FontSize,1};
constexpr mod::hudtext::Place VotePlace{mod::hudtext::Anchor::TopLeft,CardX,60,CardWidth,RowStep,FontSize,1};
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
#else
    auto n=storyNative;auto* sp=sampler.get();
    b.make=[this,n,sp](const mod::hudtext::Item& it)->uint64_t{
        namespace up=mod::uinative;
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
        n->addRoot(H,it.layer,el);
        // A draw root's fade is constructed 0 and only a visibility change sets it: hide, then show (ui_native.h).
        n->showElement(el,false,0.f);n->showElement(el,true,0.f);return el;};
    b.setText=[n,sp](uint64_t el,const std::u16string& t){
        n->setText(mod::uinative::textOf(*sp,el),t);};
    b.show=[n](uint64_t el,bool on){n->showElement(el,on,0.f);};
    b.alive=[this,sp](uint64_t el,int layer){return mod::uinative::rootListed(*sp,storyCanvas.load(),layer,el);};
    b.destroy=[this,n](uint64_t el,int layer){n->showElement(el,false,0.f);n->removeRoot(storyCanvas.load(),layer,el);};
#endif
    return b;}
void Runtime::storyTap(uint64_t logic){
#ifndef MOD_FAKE_NETWORK
    uint64_t H=0;if(!sampler||!sampler->read(logic+mod::uinative::LogicCanvas,&H,8)||!H)return;
    storyLogic.store(logic);storyCanvas.store(H);++storyTaps;
    {const bool want=hudCoverWanted.load();if(want||hudCover.covered()){const uint64_t root=mod::uinative::gameRoot(*sampler,H);uint8_t shown=0;
        if(root&&!sampler->read(root+mod::uinative::ElVisible,&shown,1))shown=0;
        auto n=storyNative;hudCover.step(H,root,shown!=0,want,[n](uint64_t el,bool on){n->showElement(el,on,0.f);});}
     hudCovered.store(hudCover.covered());}
    if(storyStrip)storyStrip->apply(H);
    if(storyBoard)storyBoard->apply(H);
    if(storyBoardSide)storyBoardSide->apply(H);
    if(storyHand)storyHand->apply(H);
    if(storyHandLow)storyHandLow->apply(H);
    if(storyVote)storyVote->apply(H);
    if(statusPanel)statusPanel->apply(H);
#else
    (void)logic;
#endif
}
// How large the overlay's words are: one step up or down, kept in mod/overlay.txt; 0 reads it once.
void Runtime::overlaySize(int step){
    const auto file=modFolder/"overlay.txt";const auto set=[](int percent){mod::overlay::larger().store(float(percent)/100);};
    if(!step){int n=0;std::ifstream f(file);if(f>>n)set(mod::overlay::sizeAfter(n,0));return;}
    const int now=int(std::lround(mod::overlay::larger().load()*100)),next=mod::overlay::sizeAfter(now,step);
    flyGood=true;flySay=next==now?step>0?"as large as it gets":"as small as it gets":next==100?"the usual size":next==125?"larger":"the largest";flySaidAt=mod::nowMs();flySayUntil=flySaidAt+2000;
    if(next==now){flyGood=false;return;}
    set(next);std::string why;if(!common::replaceFile(file,std::to_string(next)+"\n",why))note(("OVERLAY size not kept: "+why+"\n").c_str());
    note(("OVERLAY size "+std::to_string(next)+"\n").c_str());}
// The overlay's language: the launcher's choice, else the one the game's own text is in. A translator's own table lies beside the co-op data
// as lang.tsv. Asked again when the game's changes (its options menu).
void Runtime::overlayLanguage(){
    std::string code=config.language;
    {uint64_t app=0;uint32_t v=0;if(sampler&&sampler->read(sampler->base+mod::game::Application::Slot,&app,8)&&app&&sampler->read(app+mod::game::Application::TextLanguage,&v,4))gameTongue=common::tongue::ofGame(v);}
    if(code.empty())code=gameTongue;
    if(code==overlayTongue)return;
    std::string own;{std::ifstream f(modFolder.parent_path().parent_path()/"lang.tsv",std::ios::binary);if(f){own.assign(std::istreambuf_iterator<char>(f),{});if(own.size()>2*1024*1024)own.clear();}}
    const bool ok=common::tongue::use(code,own);overlayTongue=code;
    note(("OVERLAY language "+common::tongue::code()+" (the game's is "+(gameTongue.empty()?"not known":gameTongue)+(own.empty()?")":"), with lang.tsv")+(ok?"":", "+code+" is not one of this version's")+"\n").c_str());}
// The game's own HUD is out of the way while he builds and while he is flown along a job, as long as the overlay draws and nothing that is
// shown in the HUD is asked for (text chat, the status screen, the keys on F1).
void Runtime::tickHudCover(uint64_t now){
    if(!overlaySizeRead&&!modFolder.empty()){overlaySizeRead=true;overlaySize(0);}
    if(now>=tongueAt){tongueAt=now+3000;overlayLanguage();}
    if(sayUntil){const bool up=now<sayUntil;jobTelop(now,up?sayCaption:std::u16string());if(!up)sayUntil=0;}   // the lab's caption (`sky say`)
    const bool want=config.overlay&&storyPanelUp&&(flyEditing||tourAt||talkView()||filmOn())&&mod::overlay::drawing()&&!chatTyping.load()&&!statusOpen&&!modKey(mod::help::Key)&&!helpHeld;
    if(want!=hudCoverWanted.exchange(want))note((std::string("HUD ")+(want?"out of the way":"back")+"\n").c_str());
    if(!want)hudNews.clear();
    const double t=mod::overlay::clock();hudNews.erase(std::remove_if(hudNews.begin(),hudNews.end(),[t](auto& n){return t>n.at+mod::overlay::NewsSeconds;}),hudNews.end());(void)now;}
// A line of the game's own message feed in the player's language. The game's font has the letters of every one of them, whatever its own texts are set to (live row3).
std::u16string Runtime::feedWords(const std::u16string& t) const {
    if(!common::tongue::foreign()||t.find(u'<')!=std::u16string::npos)return t;
    const std::string english=mod::hudcover::plain(t),said=common::tongue::say(english,common::tongue::Said::Name);
    return said==english?t:wide(said);}
// A page of the game's (a caption, a dialogue): line by line, and a line of cells ("P  Text chat") cell by cell.
std::u16string Runtime::pageWords(const std::u16string& t) const {
    std::u16string out;
    for(size_t at=0;at<=t.size();){
        const size_t e=std::min(t.find(u'\n',at),t.size());const auto line=t.substr(at,e-at);auto said=line;
        if(common::tongue::foreign()&&line.find(u'<')==std::u16string::npos){
            const std::string english=mod::hudcover::plain(line),told=common::tongue::sayCells(english,common::tongue::Said::Name);if(told!=english)said=wide(told);}
        out+=said;if(e<t.size())out+=u'\n';
        at=e+1;}
    return out;}
mod::help::Api Runtime::tongued(mod::help::Api a){
    a.show=[this,show=a.show](const std::u16string& title,const std::u16string& body,const mod::help::Place& p){auto said=pageWords(body);auto at=p;if(!p.pivot){said=mod::help::folded(said,p.x);at.y=mod::help::risen(said,p.y);}return show(feedWords(title),said,at);};
    return a;}
mod::dialog::Api Runtime::tongued(mod::dialog::Api a){
    a.open=[this,open=a.open](const mod::dialog::Request& r){
        auto w=r;w.body=pageWords(r.body);for(auto& x:w.rows)x=feedWords(x);
        if(w.body!=r.body){   // the names keep their colours where they stand now
            size_t from=0;std::vector<mod::colours::Span> tints;
            for(auto s:r.tints){const auto name=r.body.substr(std::min(s.start,r.body.size()),s.length);const size_t at=w.body.find(name,from);if(name.empty()||at==std::u16string::npos){tints.clear();break;}s.start=at;from=at+name.size();tints.push_back(s);}
            w.tints=std::move(tints);}
        return open(w);};
    return a;}
// A notice while the HUD is out of the way: drawn by the overlay while he builds; on a flight along a job it waits (the notifier asks again).
bool Runtime::hudTold(const std::u16string& text,uint32_t rgb){
    if(!flyEditing)return false;
    if(hudNews.size()>=mod::overlay::NewsMost)hudNews.erase(hudNews.begin());
    hudNews.push_back({mod::hudcover::plain(text),rgb?0xff000000u|(rgb&0xff)<<16|(rgb&0xff00)|((rgb>>16)&0xff):0xffffe08bu,mod::overlay::clock()});return true;}
void Runtime::tickStoryPanel(uint64_t now){
    tickHudCover(now);
    if(!config.storyPanel&&!config.statusScreen)return;
    if(!storyPanelTried){
        storyPanelTried=true;
        try{
#ifndef MOD_FAKE_NETWORK
            if(!sampler)throw std::runtime_error("no game memory reader");
            storyNative=std::make_shared<mod::uinative::Calls>(mod::uinative::calls(*sampler));   // checks the pinned bytes of every call
#endif
            storyStrip=std::make_unique<mod::hudtext::Panel>(StripPlace,mod::storypanel::StripRows,storyBackend());
            storyBoard=std::make_unique<mod::hudtext::Panel>(BoardPlace,mod::storypanel::PanelRows,storyBackend());
            storyBoardSide=std::make_unique<mod::hudtext::Panel>(BoardSidePlace,mod::storypanel::PanelRows,storyBackend());
            storyHand=std::make_unique<mod::hudtext::Panel>(HandPlace,mod::storycards::HandRows,storyBackend());
            storyHandLow=std::make_unique<mod::hudtext::Panel>(HandLowPlace,mod::storycards::HandRows,storyBackend());
            storyVote=std::make_unique<mod::hudtext::Panel>(VotePlace,mod::storycards::VoteRows,storyBackend());
            statusPanel=std::make_unique<mod::hudtext::Panel>(StatusPlace,mod::modstatus::MaxPanelRows,storyBackend());
#ifndef MOD_FAKE_NETWORK
            const std::string why=mod::uinative::hudTapOn(*sampler,[](void* self,uint64_t logic){static_cast<Runtime*>(self)->storyTap(logic);},this);
            if(!why.empty())throw std::runtime_error(why);
#endif
            storyPanelUp=true;
            note(("STORYPANEL on: hold key "+std::to_string(config.storyPanelKey)+" for the group panel\n").c_str());
        }catch(const std::exception& e){
            storyPanelWhy=e.what();storyStrip.reset();storyBoard.reset();storyBoardSide.reset();storyHand.reset();storyHandLow.reset();storyVote.reset();statusPanel.reset();
            note(("STORYPANEL unavailable: "+storyPanelWhy+"\n").c_str());
            if(config.storyPanel)health.unavailable("story_panel","cannot draw the story strip, the group panel and the hand-in cards here (the game's HUD differs); orders and cases still work",mod::nowMs());
            if(config.statusScreen)health.unavailable("status_screen","cannot draw the status screen here (the game's HUD differs); you still get a short message when something stops working",mod::nowMs());}}
    const bool onCards=storyOnCards(now);
    if(!storyPanelUp&&!onCards)return;
    // The facts, every tick (a cutscene or a load hides at once); the rows at most 5 times a second unless a fact changed.
    mod::storypanel::Facts f;
    f.inWorld=cache.available&&!cache.gated;
    f.cutscene=gameEvent?gameEvent():inEvent;
    f.loading=!f.inWorld;f.roomy=onCards;
    f.paused=pauseOnlyNow;f.photoMode=photoModeNow&&!pauseOnlyNow;
    f.dead=vitalsSeen.dead||vitalsSeen.caught;
    f.held=config.storyPanel&&f.inWorld&&groupPanelHeld();
#ifndef MOD_FAKE_NETWORK
    if(config.storyPanel&&f.inWorld&&!f.cutscene&&sampler)f.tracker=mod::uinative::trackerShown(*sampler,sampler->base,storyTracker);
#endif
    // The cards: the terminal's menu (the game's flags), the group vote's own scene (a vote the planner counts), when this game's vote
    // was decided (the card says so for a moment), and their switches.
    f.terminal=terminalNow;
#ifndef MOD_FAKE_NETWORK
    if(terminalNow&&sampler){const int page=mod::ui::terminalPage(*sampler,sampler->base);f.handPage=mod::ui::handInPage(page);f.cargoPage=page==mod::ui::PageHandOver;f.box=f.handPage&&mod::ui::dialogOpen(*sampler,sampler->base);
        if(f.handPage){uint64_t missions=0;const mod::handin::Read read=[this](uint64_t at,void* out,size_t n){return sampler->read(at,out,n);};
            if(sampler->read(sampler->base+mod::game::DSMissionSystem::Slot,&missions,8)&&missions)
                {const auto b=mod::handin::readBatch(read,missions+mod::handin::BatchAt);f.handing=b.known;for(auto& g:b.groups)if(g.choice==mod::handin::Choice::Partial)f.partial.insert(int64_t(g.order));}}}
#endif
    if(terminalNow&&f.inWorld)for(auto& [mission,m]:caseMissions)   // where each shared order is handed in, from the last look at the orders
        if(m.hasDestination&&mod::storycards::elsewhere(m.destination,{cache.local.position[0],cache.local.position[1],cache.local.position[2]}))f.elsewhere.insert(int64_t(mission));
    f.cardTerminal=config.storyCardTerminal;f.cardCutscene=config.storyCardCutscene;
    f.voteScene=cutvoteScene.active&&cutvoteRule!=mod::cutscene::Rule::Each&&cutvoteStep.tally.total>1;
#ifdef MOD_FAKE_NETWORK
    f.voteScene=f.cutscene;   // the fake game has no cutscene vote: its test cutscene (mod_test_set_event) stands for a running vote, the replayed document says what it shows
#endif
    {const bool decided=f.voteScene&&cutvoteStep.tally.decided;
     if(decided&&!voteDecidedSeen){voteDecidedSeen=true;voteDecidedAt=now;}else if(!decided)voteDecidedSeen=false;
     // Only whether it is still fresh matters to the rows (0: fresh, over DecidedMs: not), so a change of it is a change of the facts.
     f.voteDecidedMs=!decided?-1:now-voteDecidedAt>uint64_t(mod::storycards::DecidedMs)?mod::storycards::DecidedMs+1:0;}
    tickStatusScreen(now,f);
    const bool same=statusOpen==statusShown&&f.inWorld==storyFacts.inWorld&&f.cutscene==storyFacts.cutscene&&f.loading==storyFacts.loading&&f.paused==storyFacts.paused
                    &&f.photoMode==storyFacts.photoMode&&f.dead==storyFacts.dead&&f.held==storyFacts.held&&f.tracker==storyFacts.tracker
                    &&f.elsewhere==storyFacts.elsewhere&&f.partial==storyFacts.partial&&f.handing==storyFacts.handing&&f.box==storyFacts.box&&f.terminal==storyFacts.terminal&&f.handPage==storyFacts.handPage&&f.cargoPage==storyFacts.cargoPage&&f.voteScene==storyFacts.voteScene&&f.voteDecidedMs==storyFacts.voteDecidedMs;
    const bool anything=config.storyPanel&&(mod::storypanel::stripShown(f)||mod::storypanel::panelShown(f)||mod::storycards::handCardShown(f)||mod::storycards::voteCardShown(f)
                        ||storyStripWanted||storyBoardWanted||storyHandWanted||storyVoteWanted);
    if(same&&now<storyPanelAt+(f.held?200:500)){
#ifdef MOD_FAKE_NETWORK
        storyStrip->apply(1);storyBoard->apply(1);storyBoardSide->apply(1);storyHand->apply(1);storyHandLow->apply(1);storyVote->apply(1);statusPanel->apply(1);
#endif
        return;}
    if(f.held!=storyFacts.held||f.paused!=storyFacts.paused)
        note(("STORYPANEL facts held="+std::to_string(f.held)+" paused="+std::to_string(f.paused)+" in_world="+std::to_string(f.inWorld)+" cutscene="+std::to_string(f.cutscene)
              +" loading="+std::to_string(f.loading)+" taps="+std::to_string(storyTaps.load())+"\n").c_str());
    storyFacts=f;storyPanelAt=now;statusShown=statusOpen;
    mod::storypanel::Rows r;
    const json::Value doc=anything?storyStateDocument():json::Value();
    if(anything)r=mod::storypanel::rows(doc,f);
#ifndef MUTANT_STATUS_STRIP_SHOWN
    if(statusOpen){r.strip.clear();r.panel.clear();}
#endif
      // the status screen has the corner: the strip and the group panel wait
    storyStripWanted=!r.strip.empty();storyBoardWanted=!r.panel.empty();
    mod::storycards::Cards cards;
    if(anything)cards=mod::storycards::cards(doc,f);
    // Why each card is or is not drawn, once per change (a card with every precondition met that stays hidden says which one failed).
    if(f.terminal||f.voteScene||!storyCardsWhy.empty()){
        const std::string why="hand="+(cards.hand.empty()?mod::storycards::handWhy(doc,f):std::string("shown"))+" vote="+(cards.vote.empty()?mod::storycards::voteWhy(doc,f):std::string("shown"));
        if(why!=storyCardsWhy){storyCardsWhy=why;
            note(("STORYPANEL cards terminal="+std::to_string(f.terminal)+" vote_scene="+std::to_string(f.voteScene)+" in_world="+std::to_string(f.inWorld)+" event="+std::to_string(f.cutscene)
                  +" paused="+std::to_string(f.paused)+" "+why+"\n").c_str());}}
    storyHandWanted=!cards.hand.empty();storyVoteWanted=!cards.vote.empty();
    if(common::tongue::foreign()){
        const auto say=[](const std::string& t){return common::tongue::say(t,common::tongue::Said::Name);};
        for(auto* x:{&r.strip,&r.panel,&cards.hand,&cards.vote})*x=mod::rowwords::rows(std::move(*x),say);}
    if(onCards){storyNote=mod::hudcards::note(r.strip);storyHandNote=mod::hudcards::note(cards.hand);storyHandNote.low=f.cargoPage;storyVoteNote=mod::hudcards::note(cards.vote);r.strip.clear();cards.hand.clear();cards.vote.clear();}
    else{storyNote={};storyHandNote={};storyVoteNote={};}
    ++storyPanelSets;if(!storyPanelUp)return;
    storyStrip->want(std::move(r.strip));(f.tracker?storyBoard:storyBoardSide)->want({});(f.tracker?storyBoardSide:storyBoard)->want(std::move(r.panel));(f.cargoPage?storyHand:storyHandLow)->want({});(f.cargoPage?storyHandLow:storyHand)->want(std::move(cards.hand));storyVote->want(std::move(cards.vote));
#ifdef MOD_FAKE_NETWORK
    storyStrip->apply(1);storyBoard->apply(1);storyBoardSide->apply(1);storyHand->apply(1);storyHandLow->apply(1);storyVote->apply(1);statusPanel->apply(1);
#endif
}
mod::modstatus::Summary Runtime::statusSummary() const {
    mod::modstatus::Summary s;
    {char b[16];std::snprintf(b,sizeof b,"%02x%02x%02x%02x",ds::ModBuild[0],ds::ModBuild[1],ds::ModBuild[2],ds::ModBuild[3]);s.version=std::string("OpenStrand (build ")+b+")";}
    {auto& v=s.server;v.configured=!config.onlineServer.empty();v.kind=mod::modstatus::addressKind(config.onlineServer);
     v.online=v.configured&&crowd&&crowd->client().online();
     if(v.online&&crowd->client().rttMs()>=0)v.pingMs=int(std::lround(crowd->client().rttMs()));
     v.players=statusPlayers;v.near=statusNear;}
    s.mode=config.onlineServer.empty()?"solo":config.shareStoryCases?"shared story":"side by side";
    return s;}
// The status screen (modstatus.h): the key's press (an edge) opens page 1 and turns the page, Escape closes, a cutscene, a load, the pause menu
// or photo mode close it. The rows come from the health table; the panel only draws them.
void Runtime::tickStatusScreen(uint64_t now,const mod::storypanel::Facts& f){
    if(!config.statusScreen||!statusPanel)return;
    const bool down=config.statusKey&&f.inWorld&&!groupMenuTakes(mod::groupmenu::Menu::Page::Status)&&modKey(config.statusKey);
    const bool pressed=down&&!statusKeyDown;statusKeyDown=down;
    const bool escDown=f.inWorld&&modKey(0x1b);
    const bool escape=escDown&&!statusEscDown;statusEscDown=escDown;
    bool refreshed=false;
    if(pressed||statusScreen.open){
        if(pressed||now>=statusPagesAt+250){
            statusPagesAt=now;refreshed=true;
            const auto s=statusSummary();
            statusPages=mod::modstatus::pages(health.entries(now),s);}}
    const auto next=mod::modstatus::step(statusScreen,{pressed,escape,mod::modstatus::allowedNow(f.inWorld,f.cutscene,f.loading,f.paused,f.photoMode)},statusPages.size());
    const bool changed=next.open!=statusScreen.open||next.page!=statusScreen.page||(next.open&&refreshed);
    statusScreen=next;statusOpen=next.open;
    if(changed){
        if(!next.open||statusPages.empty())statusPanel->want({});
        else statusPanel->want(mod::modstatus::render(statusPages[std::min(next.page,statusPages.size()-1)],std::min(next.page,statusPages.size()-1),statusPages.size(),mod::modstatus::keyLabel(config.statusKey)));
        if(next.open!=statusShown)note(next.open?"STATUS opened\n":"STATUS closed\n");}
}
// The overlay has these cards as long as it draws them: with something to show and nothing drawn for a while the game's own text has them from then on.
bool Runtime::storyOnCards(uint64_t now){
    if(!config.overlay||storyNotesFailed||!mod::overlay::trouble().empty())return false;
    if(!(storyNote.on||storyHandNote.on||storyVoteNote.on)||mod::overlay::drawing())storyNotesFrom=0;
    else if(!storyNotesFrom)storyNotesFrom=now;
    else if(now>=storyNotesFrom+4000){storyNotesFailed=true;storyPanelAt=0;note("STORYPANEL the overlay does not draw: the game's text shows the story\n");}
    return !storyNotesFailed;}
void Runtime::storyPaint(mod::overlay::Scene& scene,std::string& key){
    if(talkView()||filmOn()||tourAt)return;
    for(const auto& [from,to]:{std::pair{&storyNote,&scene.story},{&storyHandNote,&scene.handIn},{&storyVoteNote,&scene.vote}})
        if(from->on){*to=*from;scene.play=true;key+=(key.empty()?"story|":"+story|")+mod::hudcards::key(*from);}
    if(earlyNote.on&&!scene.vote.on){scene.vote=earlyNote;scene.play=true;key+=(key.empty()?"early|":"+early|")+mod::hudcards::key(earlyNote);}}
void Runtime::shutdownStoryPanel(){
    if(!storyPanelUp)return;
    // Hidden by the next HUD update, then the tap is taken out; the HUD update is not left calling into this module.
    storyStrip->want({});storyBoard->want({});storyBoardSide->want({});storyHand->want({});storyHandLow->want({});storyVote->want({});if(statusPanel)statusPanel->want({});
#ifndef MOD_FAKE_NETWORK
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    mod::uinative::hudTapOff();
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
#endif
    storyPanelUp=false;}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
