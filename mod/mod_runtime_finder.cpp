// Something to play in the game (finder.h): the server's jobs and who wants to play them, read in the background; the play key; the
// way to a job's start and back. The picture is mod_runtime_cards.cpp's.
#include "../common/utf8.h"
#include "runtime.h"
#include "../common/tongue.h"
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
mod::finder::Run Runtime::finderRun(uint64_t now) const {
    mod::finder::Run r;const auto* run=jobGlue?jobGlue->runner():nullptr;if(!run)return r;
    using S=mod::jobs::State;using Is=mod::finder::Run::Is;const auto st=run->state();const auto& j=run->job();r.name=j.name;r.digest=mod::jobs::digest32(run->digest());r.min=run->mode()==mod::jobs::Mode::Coop?j.teamMin:1;
    r.is=st==S::Loaded?Is::Loaded:st==S::Ready?Is::Ready:st==S::Held?Is::Starting:st==S::Running||st==S::Suspended?Is::Running:Is::Over;
    if(st==S::Finished||st==S::Failed)r.team=run->team();
    const auto& at=cache.local.position;r.metres=j.start.anywhere?0:mod::route::ground(mod::jobs::Point{at[0],at[1],at[2]},j.start.at);
    r.reachable=!j.start.region||!gameArea||j.start.region==gameArea;r.here=jobGlue->here(now);r.coming=jobGlue->coming(now);
    if(cache.local.flags&(ds::Vehicle|ds::Passenger))r.why="Get off your vehicle first.";
    else if(cache.local.flags&(ds::Down|ds::Caught))r.why="Not while you are down.";
    else if(inEvent)r.why="Not right now.";
    return r;}
void Runtime::finderDo(const mod::finder::Act& a,uint64_t now){
    if(!a.say.empty())finder->say(a.say,now);
    if(a.refresh)finderListAt=0;
    if(!a.line.empty()){if(a.line.rfind("fetch ",0)==0||a.line=="go")flyUp=true;   // (he rests, or fell asleep over the list: up)
        note(("FINDER "+a.line+"\n").c_str());commandInbox.post("puppet.job",mod::commands::line(a.line,mod::runStamp()),now);}
    if(!a.build.empty()&&jobWorker){note(("FINDER opens "+a.build+" to change it\n").c_str());jobWorker->post({"build","GET",std::string(api::Job)+"?id="+a.build,""});finder->say("Opening it...",now);}
    if(!a.along.empty()){note(("FINDER builds along: "+a.along+"\n").c_str());alongJoin(a.along,now);finder->say("Opening it...",now);}
    if(a.visit){travelWanted=std::to_string(a.visit);travelVisit=true;travelNextPoll=0;note(("FINDER asks for the way to player "+travelWanted+"\n").c_str());}
    if(a.quiet)silence(a.quiet,a.name);
    if(!a.report.empty()){note(("FINDER reports "+a.report+"\n").c_str());if(jobWorker)jobWorker->post({"report","POST",api::Report,a.report});else finder->reported(0,false,now);}
    if(a.event&&jobWorker){note(("FINDER world event: "+std::string(a.comes?"signs up":"does not come")+"\n").c_str());jobWorker->post({"event","POST",api::JobEvent,"{\"start\":"+std::to_string(a.event)+",\"on\":"+(a.comes?"true":"false")+"}"});}
    if(!a.side.empty()){note(("FINDER plays for "+a.side+"\n").c_str());if(jobWorker)jobWorker->post({"side","POST",api::JobFaction,"{\"faction\":\""+a.side+"\"}"});else finder->sided(0,{},now);}
    if(!a.crew.empty()){note(("FINDER crew: "+a.crew+"\n").c_str());if(jobWorker)jobWorker->post({"crew","POST",api::JobCrew,a.crew});else finder->crewed(0,{},now);}
    if(!a.home.empty()||!a.change.empty()||!a.down.empty()||!a.hide.empty()||!a.share.empty())homesDo(a,now);
    if(a.go)finderGo(now);
    if(a.back&&finderFrom){finderMove={*finderFrom,now,now+12000,0,true};finderFrom.reset();finder->movedFrom(false);note("FINDER back to where he was\n");}}
// Whom he does not want to hear (quietlist.h), kept in mod/silenced.txt: read once, written as he turns somebody.
void Runtime::hearing(){
    if(silencedRead||modFolder.empty())return;
    silencedRead=true;std::ifstream f(modFolder/"silenced.txt",std::ios::binary);silenced=mod::quietlist::List(std::string((std::istreambuf_iterator<char>(f)),{}));
    if(silenced.size())note(("SILENCED "+std::to_string(silenced.size())+" players\n").c_str());}
void Runtime::silence(uint64_t id,const std::string& name){
    hearing();if(!silenced.turn(id,name)){finder->say("There is no more room in your list of silenced players.",mod::nowMs());return;}
    const bool now=silenced.has(id);note(("SILENCED "+std::string(now?"":"no longer ")+std::to_string(id)+" "+name+"\n").c_str());
    finder->quiet(silenced.ids());if(chatLink)chatLink->quiet(silenced.ids());
    std::string why;if(!modFolder.empty()&&!common::replaceFile(modFolder/"silenced.txt",silenced.text(),why))note(("SILENCED not kept: "+why+"\n").c_str());}
// The first visits (welcome.h): to a server open to everyone, or to a group that plays the story. The steps he takes are seen here and where they are
// taken (tickQuickChat, tickGroupPings).
void Runtime::tickWelcome(uint64_t now,bool world){
    if(!config.overlay||modFolder.empty())return;
    const bool open=config.jobFinder;const auto file=modFolder/(open?"welcome.txt":"welcome_group.txt");using S=mod::welcome::Step;
    if(!welcomeGuide){
        std::string kept;{std::ifstream f(file);std::getline(f,kept);}
        const unsigned say=config.quickChat?1u<<S::Say:0;const auto came=mod::finder::cameFor(config.playAs);
        const unsigned can=say|(open?1u<<S::Find|1u<<S::Play|(editor&&config.strandboxKey&&(came==mod::finder::Came::Build||came==mod::finder::Came::Matches)?1u<<S::Build:0):(config.helpPage?1u<<S::Keys:0)|(groupKeyHere()?1u<<S::Group:0)|(config.groupPings?1u<<S::Ping:0));
        welcomeGuide=std::make_unique<mod::welcome::Guide>(kept,can);if(open&&came==mod::finder::Came::Build)welcomeGuide->lead(S::Build);if(!welcomeGuide->over())note(open?"WELCOME the card of the first visits\n":"WELCOME the card of the first visits to a group\n");}
    auto& g=*welcomeGuide;if(world&&!inEvent)g.inWorld(now);
    if(open){
        if(finder&&finder->shown())g.saw(S::Find,now);
        if(flyEditing)g.saw(S::Build,now);
        if(const auto* run=jobGlue?jobGlue->runner():nullptr)if(run->state()==mod::jobs::State::Running&&!editorDry)g.saw(S::Play,now);
    }else{if(helpPage&&helpPage->shown())g.saw(S::Keys,now);if(storyFacts.held||groupMenuShown())g.saw(S::Group,now);}
    if(g.changed()){std::string why;if(!common::replaceFile(file,g.kept(),why))note(("WELCOME not kept: "+why+"\n").c_str());}}
void Runtime::finderGo(uint64_t now){
    const auto* run=jobGlue?jobGlue->runner():nullptr;if(!run)return;
    const auto r=finderRun(now);if(!r.reachable||!r.why.empty()){finder->say(r.reachable?r.why:"That job is on another part of the map. Travel there first.",now);return;}
    const auto& at=cache.local.position;if(!finderFrom)finderFrom={at[0],at[2],at[1]};finder->movedFrom(true);
    // Not all on one spot; game axes (z up).
    const auto& s=run->job().start;const double a=double(config.playerId%16)*0.392699,off=std::min(3.0,s.radius*.5);
    finderMove={{s.at.x+off*std::cos(a),s.at.z+off*std::sin(a),s.at.y},now,now+12000,0,true};
    note(("FINDER to the start of "+run->job().name+", "+std::to_string(int(r.metres))+" m\n").c_str());}
// Far away the ground is not there yet: he is held at the place until it is under him, then set on it.
void Runtime::tickFinderMove(uint64_t now){
    if(!finderMove.on||now<finderMove.at)return;
    if(!inWorldNow()){if(now>finderMove.until)finderMove.on=false;return;}
    finderMove.at=now+200;const auto& to=finderMove.to;
    const auto g=floorUnder(to[0],to[1],to[2]);const bool ground=g.found&&std::fabs(g.z-to[2])<6;
    mod::puppet::Transform t;t.position=to;t.rotation=mod::puppet::turned(0);const auto* run=jobGlue?jobGlue->runner():nullptr;
    if(const auto goal=!finderMove.place.empty()?homesLooksTo(finderMove.place):run?mod::jobs::looksTo(run->job()):std::nullopt)t.rotation=mod::puppet::turned(std::atan2(goal->x-to[0],goal->z-to[1]));t.position[2]=(ground?double(g.z):to[2])+(ground?0.3:1.0);
    const auto& at=cache.local.position;const bool there=std::hypot(at[0]-to[0],at[2]-to[1])<4;
    if(ground&&there&&now>=finderMove.from+1500){
        if(++finderMove.stood==1)movePorter(t,true);
        else if(finderMove.stood==2){if(!cameraBehind(&t.rotation)&&now<finderMove.until)finderMove.stood=1;}   // (the first time in a game its calls are only just being found)
        else if(finderMove.stood>=5){finderMove.on=false;note("FINDER he stands there\n");}
        return;}
    if(now>finderMove.until){finderMove.on=false;movePorter(t,ground);note(ground?"FINDER he was set down there\n":"FINDER no ground was found under the place\n");return;}
    if(!movePorter(t,false))noteLimited("finder-move",5000,"FINDER he could not be moved\n");}
void Runtime::finderSignals(const std::vector<ds::broadcast::SignalNews>& in,uint64_t now){
    if(!finder)return;
    for(auto& n:in)if(silenced.has(n.source))continue;   // no invitation is shown; who stands at a job's start still counts there (jobrunner.cpp)
        else if(n.kind==ds::broadcast::SignalKind::JobJoin&&!ds::broadcast::jobTeam(n.target)&&ds::broadcast::jobArg(n.target)==ds::broadcast::JobStateNone)finder->over(n.source,n.serial);
        else if(n.kind==ds::broadcast::SignalKind::JobJoin&&!ds::broadcast::jobTeam(n.target)&&finder->heard(n.source,n.serial,now))finderListAt=0;}
std::string Runtime::finderCommand(const std::vector<std::string>& w,uint64_t now){
    if(!finder)return "the job finder is off here";
    using K=mod::finder::Key;static const std::map<std::string,K> keys={{"up",K::Up},{"down",K::Down},{"left",K::Left},{"right",K::Right},{"enter",K::Enter},{"back",K::Back},{"pgup",K::PageUp},{"pgdn",K::PageDown},{"erase",K::Erase},{"more",K::More}};
    if(w[1]=="list"&&w.size()==3)finderDo(finder->list(finderRun(now),now),now);
    else if(w[1]=="press"&&w.size()==3)finderDo(finder->press(finderRun(now),now),now);
    else if(w[1]=="key"&&w.size()==4&&keys.count(w[2]))finderDo(finder->key(keys.at(w[2]),finderRun(now),now),now);
    else if(w[1]=="type"&&w.size()==4)for(size_t i=0;i<w[2].size();)finder->type(unicode::next(w[2],i));
    else if(w[1]!="state")return "find press, list, key KEY, type WORD or state";
    const auto c=finder->catalogue(finderRun(now),gameArea,now);const auto h=finder->hint(finderRun(now),now);
    note(("FINDER state "+std::string(finder->shown()?"open":"closed")+", "+std::to_string(finder->known())+" jobs, shelf "+(c.shelf<c.shelves.size()?c.shelves[c.shelf].name:std::string())+", "+std::to_string(c.cards.size())+" cards"
          +(c.cards.empty()?std::string():", on "+c.cards[c.card].name+" ("+c.cards[c.card].verb+(c.cards[c.card].tag.empty()?std::string():", "+c.cards[c.card].tag)+")")+(h.on?"; "+h.key+": "+h.text+(h.sub.empty()?"":" - "+h.sub):std::string())+"\n").c_str());
    return {};}
void Runtime::tickFinder(uint64_t now){
    if(!config.jobFinder||!jobGlue)return;
    if(!finder){finder=std::make_unique<mod::finder::Finder>(config.playerId,keyName(config.playKey));hearing();finder->quiet(silenced.ids());finder->speaks([](const std::string& t){return common::tongue::say(t);});if(editor&&config.strandboxKey&&config.overlay)finder->builder(keyName(config.strandboxKey));finder->came(mod::finder::cameFor(config.playAs));if(!config.jobOpen.empty())finder->show(config.jobOpen);
        note(("FINDER on: "+keyName(config.playKey)+(config.jobOpen.empty()?std::string():", opens on "+config.jobOpen)+"\n").c_str());}
    tickFinderMove(now);
    const bool world=inWorldNow()&&!pauseOnlyNow;
    if(world){finder->hello(now);if(now>=finderLandAt){finderLandAt=now+1000;const auto& p=cache.local.position;finder->stands(gameArea,{p[0],p[1],p[2]},now);}}
    tickWelcome(now,world);
    const bool eventSoon=finder->event()&&finder->event()->me&&now+60000>finder->event()->at;   // who signed up is wanted fresh while it begins
    if(jobWorker&&world&&now>=finderListAt){finderListAt=now+(finder->shown()||finderAlone||eventSoon?10000:45000);jobWorker->post({"finder","GET",std::string(api::Jobs)+"?sort=new",""});}
    const bool other=(debugPanel&&debugPanel->isOpen())||(editor&&editor->shown())||flyEditing||(jobBoard&&jobBoard->shown())||(chatBox&&chatBox->typing())||(helpPage&&helpPage->shown())||(roster&&roster->shown())||statusOpen||spectating()||groupMenuShown()||askUp();
    if(finder->shown()&&(!world||other||inEvent))finder->close();
    const auto run=finderRun(now);finder->saw(run,now);
    {const bool alone=run.is==mod::finder::Run::Is::Ready&&!run.here;if(alone&&!finderAlone)finderListAt=0;finderAlone=alone;}   // are the others in the middle of it already?
    // Where the key would do something at once it waits to be let go: held it opens the list instead.
    {const bool down=modKey(config.playKey),may=world&&!other&&!inEvent;
     if(finderEdge.pressed(down,now)&&may){if(finder->acts(run,now))finderHeld=now;else finderDo(finder->press(run,now),now);}
     if(finderHeld){if(!may)finderHeld=0;else if(!down){finderHeld=0;finderDo(finder->press(run,now),now);}else if(now>=finderHeld+mod::finder::HoldMs){finderHeld=0;finderDo(finder->list(run,now),now);}}}
    if(world&&!other&&!inEvent)if(const auto a=finder->eventStep(run,now);a.go||!a.line.empty())finderDo(a,now);
    if(auto j=finder->takeJoin()){finderJoin=j;finderJoinUntil=now+60000;}
    if(finderJoin){   // into a run under way: as soon as he stands at its start
        if(now>finderJoinUntil)finderJoin.reset();
        else if(run.is==mod::finder::Run::Is::Ready){const auto no=jobGlue->join(finderJoin->first,finderJoin->second,now);note(("FINDER joins the run under way: "+(no.empty()?std::string("yes"):no)+"\n").c_str());finderJoin.reset();}}
    if(finder->takeGoWhenLoaded())finderGoUntil=now+20000;
    if(finderGoUntil){using Is=mod::finder::Run::Is;if(now>finderGoUntil||run.is==Is::Ready)finderGoUntil=0;else if(run.is==Is::Loaded&&world){finderGoUntil=0;if(const auto* his=jobGlue->runner();his&&run.metres>double(his->job().start.radius))finderGo(now);}}   // however near: the others wait for him, or it begins by itself (live ps48: one 41 m away was left behind)
    if(jobWorker)if(const auto id=finder->peek(run,now);!id.empty())jobWorker->post({"peek:"+id,"GET",std::string(api::Job)+"?id="+id,""});
    // Its keys, as the job board takes them: the game does not hear them while it is open.
    const bool shown=finder->shown();
    if(shown&&!finderKeysTaken)finderKeysTaken=boardKeys.take();
    using K=mod::finder::Key;
    if(finderKeysTaken)for(auto& p:boardKeys.presses()){
        using P=mod::chat::Press;std::optional<K> k;
        switch(p.kind){case P::Up:k=K::Up;break;case P::Down:k=K::Down;break;case P::Left:k=K::Left;break;case P::Right:k=K::Right;break;case P::PageUp:k=K::PageUp;break;case P::PageDown:k=K::PageDown;break;
            case P::Enter:k=K::Enter;break;case P::Escape:k=K::Back;break;case P::Back:k=K::Erase;break;case P::Delete:k=K::More;break;case P::Char:finder->type(char32_t(p.ch));break;}
        finder->hands(false);if(k&&finder->shown())finderDo(finder->key(*k,run,now),now);}
    {uint16_t pad=mod::debugmenu::nativePad();
     if(padShared.enabled.load(std::memory_order_acquire)){std::lock_guard<std::mutex> l(padShared.lock);mod::pad::Gamepad g;if(padShared.player.sample(mod::nowMs(),g))pad|=g.buttons;}
     using N=mod::debugmenu::Nav;
     if(shown&&(pad&uint16_t(~finderPad))){finder->hands(true);if(pad&uint16_t(~finderPad)&0x4000)finderDo(finder->key(K::More,run,now),now);}   // 0x4000: X
     if(shown&&!mod::debugmenu::padChord(finderPad,pad))for(auto n:mod::debugmenu::padKeys(finderPad,pad)){
         const K k=n==N::Up?K::Up:n==N::Down?K::Down:n==N::Left?K::Left:n==N::Right?K::Right:n==N::Enter?K::Enter:n==N::Back?K::Back:n==N::PageUp?K::PageUp:K::PageDown;
         if(finder->shown())finderDo(finder->key(k,run,now),now);}
     finderPad=pad;}
    if(!groupMenuShown()&&!askUp())listKey.store(finder->shown()&&config.playKey?config.playKey:0u,std::memory_order_relaxed);
    if(finder->shown())writesNow|=1u;else writesNow&=~1u;
    if(!finder->shown()&&finderKeysTaken){finderKeysTaken=false;if(!(chatBox&&chatBox->typing()))boardKeys.give();}
}
}
