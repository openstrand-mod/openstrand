// The overlay outside the editor (cards.h): the title screen's card and the scoreboard of a points match. One picture at a time:
// the editor's own while a player builds, then these. Published only when the words change.
#include "runtime.h"
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
// The places of the job this player is in, drawn in the world: zones in the colour of who holds them, where to go next, or its start.
bool Runtime::placesPaint(mod::overlay::Scene& scene){
    using St=mod::jobs::State;const auto* run=jobGlue?jobGlue->runner():nullptr;
    if(!run||(run->state()!=St::Running&&run->state()!=St::Ready)){arenaCamera=0;arenaPainter.reset();return false;}
    placesLook();if(!arenaCamera)return false;
    if(!arenaPainter)arenaPainter=std::make_unique<mod::arena::Painter>([this](double x,double y,double z){const auto g=groundUnder(x,y,z);return g.found&&std::fabs(g.z-z)<60?double(g.z):z;});
    mod::arena::Facts f;f.job=&run->job();f.ready=run->state()==St::Ready;f.zones=run->zones();f.next=run->target();f.eye=arenaEye;
    if(f.next){for(auto& c:f.job->checkpoints)if(mod::route::ground(c.at,f.next->second)<1)f.nextRadius=c.radius;if(f.job->finish&&mod::route::ground(f.job->finish->at,f.next->second)<1)f.nextRadius=f.job->finish->radius;}
    return arenaPainter->paint(f,scene);
}
void Runtime::tickCards(uint64_t now){
    if(flyEditing){cardsKey="editor";arenaCamera=0;return;}                       // the editor has the picture (flyDraw)
    if(now<cardsAt+100)return;
    cardsAt=now;
    auto scene=std::make_shared<mod::overlay::Scene>();std::string key;
    const bool world=inWorldNow();
    if(config.overlay&&!world&&sampler&&now>=cardsTitleAt+200){     // the title menu itself: not its lists or questions
        cardsTitleAt=now;const auto u=mod::ui::read(*sampler,sampler->base,world,true);
        cardsTitle.reset();
        if(u.pageId==mod::titleflow::TitlePageId&&!u.dialogTag){
            mod::cards::TitleFacts f;f.group=!config.onlineServer.empty()&&!config.strandToken.empty();f.shared=config.storyShared;f.focus=u.focusName;
            if(config.titleFlow){const auto s=tfCoord.seen(double(now));f.host=s.leader;f.hostSeen=s.hostSeen;f.hostWaits=s.hostWaits;f.newGame=s.newGame;f.hostName=s.hostName;f.here=s.here;}
            else f.shared=false;
            if(config.storyPanel&&config.storyPanelKey)f.groupKey=keyName(config.storyPanelKey);
            if(config.statusScreen&&config.statusKey)f.statusKey=keyName(config.statusKey);
            cardsTitle=mod::cards::title(f);}}
    if(world)cardsTitle.reset();
    if(cardsTitle){scene->greeting=*cardsTitle;const auto& g=*cardsTitle;key="title|"+g.title+"|"+g.tip;for(auto& r:g.rows)key+="|"+r.name+r.text+(r.now?"*":"");for(auto& h:g.here)key+="|"+h;}
    else if(const auto* run=config.overlay&&jobGlue?jobGlue->runner():nullptr){
        using St=mod::jobs::State;const auto st=run->state();const bool over=st==St::Finished;
        if(!over)cardsOverAt=0;else if(!cardsOverAt)cardsOverAt=now;
        const auto* p=mod::jobs::pointsOf(run->job());
        if(p&&(st==St::Running||(over&&now<cardsOverAt+12000))&&world&&!inEvent&&!pauseOnlyNow){
            mod::cards::MatchFacts f;f.job=run->job().name;f.to=p->cases;f.timed=p->seconds&&!over;f.leftMs=run->pointsLeft();
            f.sides=run->sides()!=0;f.together=!mod::jobs::racing(run->mode());
            for(auto& x:run->scores())f.rows.push_back({jobGlue->nameOf(x),x.side,x.points,x.mine});
            using Z=mod::cards::MatchFacts::Zone;f.zone=run->contested()?Z::Contested:run->holding()?Z::Holding:Z::Away;
            if(auto t=run->target()){f.next=t->first;const auto& at=cache.local.position;f.metres=mod::route::ground(mod::jobs::Point{at[0],at[1],at[2]},t->second);}
            f.out=jobBack.left(now);f.outOf=p->back;f.over=over;f.outcome=over?jobGlue->outcome():std::string();
            f.won=over&&(f.together||(!f.rows.empty()&&f.rows[0].mine&&(f.rows.size()<2||f.rows[0].points>f.rows[1].points)));
            scene->score=mod::cards::match(f);const auto& s=scene->score;
            key="match|"+s.clock+"|"+s.zone+"|"+s.big+"|"+std::to_string(s.count);for(auto& x:s.sides)key+="|"+x.name+std::to_string(x.points);}}
    if(config.overlay&&finder&&world&&!inEvent&&!pauseOnlyNow){   // the finder, or what its key does now
        const auto run=finderRun(now);scene->play=true;scene->catalogue=finder->catalogue(run,gameArea,now);if(!scene->catalogue.open)scene->hint=finder->hint(run,now);
        if(scene->catalogue.open||scene->hint.on)key+=(key.empty()?"find|":"+find|")+std::to_string(now/100);}
    if(config.overlay&&world&&!inEvent&&!pauseOnlyNow){if(placesPaint(*scene)){scene->play=true;
        const auto& me=cache.local.position;scene->bodies.push_back({me[0],me[2],me[1]});for(auto& o:othersShown)if(!o.render.stale&&scene->bodies.size()<33){const auto& q=o.render.state.position;scene->bodies.push_back({q[0],q[2],q[1]});}
       key+=(key.empty()?"arena|":"+arena|")+std::to_string(now/100);}}else arenaCamera=0;
    // While a draft is tried: how to get back to building it, and what was just set off and why.
    if(!editorDry||!jobGlue||!jobGlue->runner()){dryFired.clear();dryTold.clear();}
    else{std::string told;const auto* run=jobGlue->runner();for(auto& id:run->firedIds())if(dryFired.insert(id).second){unsigned one=0;for(unsigned k=0;k<run->job().triggers.size();++k)if(run->job().triggers[k].id==id)one=run->convoy().picked(k);
        const auto t=mod::creator::because(run->job(),id,one);if(!t.empty()){told+=(told.empty()?"":". ")+t;note(("STRANDBOX set off "+id+": "+t+"\n").c_str());}}
        if(!told.empty()){dryTold=told.size()>120?told.substr(0,117)+"...":told;dryToldAt=now;}
        if(now>dryToldAt+8000)dryTold.clear();}
    if(config.overlay&&world&&editorDry&&!(editorTrial&&scene->hint.on)&&flyResume&&config.strandboxKey&&!inEvent&&!pauseOnlyNow){auto& h=scene->hint;h.on=true;h.ask=false;h.key=keyName(config.strandboxKey);h.text="Back to building";h.sub=!dryTold.empty()?dryTold:editor?editor->draft().name:std::string();h.color=0xffffe08b;scene->play=true;key+="|dry"+dryTold;}
    if(config.overlay&&world&&!inEvent&&!pauseOnlyNow&&songTold&&now<songTold+6500){scene->song=songNow;scene->play=true;key+=(key.empty()?"song|":"+song|")+songNow.title;}
    scene->play|=scene->score.on;
    if(key==cardsKey)return;
    const bool had=!cardsKey.empty();cardsKey=key;
    if(key.empty()){if(had)mod::overlay::publish(nullptr);return;}
    mod::overlay::publish(scene);
    const std::string what=key.substr(0,key.find('|'))+(cardsTitle?": "+cardsTitle->title+(cardsTitle->waits?" (waits)":""):std::string());
    if(what!=cardsNoted){cardsNoted=what;note(("CARD "+what+"\n").c_str());}
}
// The scoreboard says it: the run's caption is not needed over the gauges.
bool Runtime::cardsMatchShown() const {return cardsKey.rfind("match|",0)==0&&mod::overlay::drawing();}
}
