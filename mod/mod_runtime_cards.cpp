// The overlay outside the editor (cards.h): the title screen's card and the scoreboard of a points match. One picture at a time:
// the editor's own while a player builds, then these. Published only when the words change.
#include "runtime.h"
#include "../common/tongue.h"
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
// The places of the job this player is in, drawn in the world: zones in the colour of who holds them, where to go next, or its start.
bool Runtime::placesPaint(mod::overlay::Scene& scene){
    using St=mod::jobs::State;const auto* run=jobGlue?jobGlue->runner():nullptr;
    const auto st=run?run->state():St::Idle;const bool places=st==St::Running||st==St::Ready||st==St::Held,says=(places||st==St::Loaded||st==St::Suspended)&&mod::jobs::signsOf(run->job());
    if(!places)arenaPainter.reset();
    const auto* stays=homesJob();if(stays&&!mod::jobs::signsOf(*stays)&&!mod::jobs::portalsOf(*stays))stays=nullptr;
    if(!places&&!says&&!stays){arenaCamera=0;return false;}
    placesLook();if(!arenaCamera)return false;
    const auto live=[this](const std::string& text){return mod::signkinds::filled(common::tongue::say(text),[this](const std::string& what){return finder?finder->board(what,mod::nowMs()):std::string();});};   // (in his language first, then the news)
    const bool words=(says&&mod::arena::signs(run->job(),arenaEye,scene,live))|(stays&&mod::arena::signs(*stays,arenaEye,scene,live))|(stays&&!jobBusy()&&mod::arena::doors(*stays,arenaEye,scene,[this](const std::string& id){return homesBeyond(id);}));if(!places)return words;
    if(!arenaPainter)arenaPainter=std::make_unique<mod::arena::Painter>([this](double x,double y,double z){const auto g=floorNear(x,y,z);return g.found&&std::fabs(g.z-z)<60?double(g.z):z;});
    mod::arena::Facts f;f.job=&run->job();f.ready=st!=St::Running;f.zones=run->zones();f.next=run->target();f.then=run->afterNext();f.tour=tourAt!=0;f.eye=arenaEye;f.base=run->base();f.crates=raidSeen();
    f.nextTalks=run->seeks()!=nullptr||run->escorts();
    if(f.next){if(const auto* c=mod::jobs::checkpointAt(*f.job,f.next->second))f.nextRadius=c->radius;else if(f.job->finish&&mod::route::ground(f.job->finish->at,f.next->second)<1)f.nextRadius=f.job->finish->radius;}
    return arenaPainter->paint(f,scene)||words;
}
// ---- The best run, to run against (rival.h) ----
void Runtime::rivalTick(uint64_t now){
    using St=mod::jobs::State;const auto* run=jobGlue?jobGlue->runner():nullptr;const auto st=run?run->state():St::Idle;
    if(!run||mod::jobs::pointsOf(run->job())||st==St::Idle||st==St::Abandoned){rivalBest.reset();rivalAsked.clear();rivalSaid.clear();rivalGap.reset();rivalRuns=false;rivalGround.clear();return;}
    const std::string mode=mod::jobs::modeName(run->mode()),key="best "+run->digest()+" "+mode;
    if((st==St::Loaded||st==St::Ready)&&rivalRuns){rivalRuns=false;rivalAsked.clear();rivalGap.reset();rivalSaid.clear();}   // once more: the best may be another by now, his own too
    if(st==St::Running)rivalRuns=true;
    if(rivalAsked!=key){rivalAsked=key;rivalBest.reset();rivalGround.clear();
        if(jobWorker&&mod::jobclient::serverId(run->job().id))jobWorker->post({key,"GET",std::string(api::JobBest)+"?id="+run->job().id+"&digest="+run->digest()+"&mode="+mode,""});}
    std::vector<bool> has;for(unsigned c=0;c<run->job().checkpoints.size();++c)has.push_back(run->has(c));
    if(st==St::Loaded||st==St::Ready||st==St::Held)rivalGap.reset();
    if(const auto gap=rivalGap.tick(rivalBest?&*rivalBest:nullptr,has,run->elapsed())){rivalSaid=mod::rival::said(*gap,*rivalBest);rivalAhead=*gap<0;rivalSaidAt=now;note(("RIVAL checkpoint "+std::to_string(rivalGap.done())+": "+rivalSaid+"\n").c_str());}
    if(now>rivalSaidAt+6000)rivalSaid.clear();
}
void Runtime::rivalAnswer(const std::string& tag,const mod::jobclient::Answer& ans){
    const auto* run=jobGlue?jobGlue->runner():nullptr;if(!run||tag!=rivalAsked)return;
    if(ans.status!=200){if(ans.status!=404)note(("RIVAL no best run: "+std::to_string(ans.status)+"\n").c_str());return;}
    std::string why;rivalBest=mod::rival::bestOf(ans.body,run->job(),&why);
    if(!rivalBest||rivalBest->digest!=run->digest()){rivalBest.reset();note(("RIVAL best run not taken: "+(why.empty()?std::string("of another version"):why)+"\n").c_str());return;}
    note(("RIVAL best run "+std::string(rivalBest->mine?"(his own)":"of "+rivalBest->name)+": "+mod::route::clock(rivalBest->ms)+", "+std::to_string(rivalBest->track.size())+" places\n").c_str());
}
// Where he was at this moment of his run: three seconds of his way and the next one, for the drawing to run him along.
bool Runtime::rivalPaint(mod::overlay::Scene& scene){
    const auto* run=jobGlue?jobGlue->runner():nullptr;if(!run||!rivalBest||run->state()!=mod::jobs::State::Running||!arenaCamera)return false;
    const int64_t clock=int64_t(run->elapsed());if(clock>int64_t(rivalBest->ms)+4000)return false;
    mod::overlay::Racer r;r.color=mod::cards::bestColor();r.name=rivalBest->mine?"Your best":rivalBest->name.empty()?std::string("Best run"):rivalBest->name;r.sub=mod::route::clock(rivalBest->ms);
    const double at=mod::overlay::clock();unsigned looks=8;
    for(int i=-30;i<=12;++i){const auto p=mod::rival::spot(*rivalBest,clock+i*100);if(!p){if(i<0){r.path.clear();continue;}break;}
        double z=(*p)[2];const std::pair<int,int> cell{int(std::floor((*p)[0])),int(std::floor((*p)[1]))};auto g=rivalGround.find(cell);
        if(g==rivalGround.end()&&looks){--looks;const auto u=groundUnder((*p)[0],(*p)[1],z+2);if(rivalGround.size()>4000)rivalGround.clear();g=rivalGround.emplace(cell,u.found?double(u.z):-1e9).first;}
        if(g!=rivalGround.end()&&std::fabs(g->second-z)<4)z=g->second;
        if(!r.path.empty()&&std::fabs(z-r.path.back().second[2])<1.5)z=r.path.back().second[2]*.6+z*.4;                 // from cell to cell without a step
        r.path.push_back({at+i*.1,{(*p)[0],(*p)[1],z}});}
    if(r.path.size()<2)return false;
    scene.racers.push_back(std::move(r));return true;
}
// The group's key: it opens the group's menu, or (without that) shows the panel while it is held.
bool Runtime::groupMenuHere() const {return config.groupMenu&&(config.caseLedger||config.storyShared)&&(config.groupMenuKey||(config.storyPanel&&config.storyPanelKey));}
unsigned Runtime::groupKeyHere() const {return groupMenuHere()&&config.groupMenuKey?config.groupMenuKey:config.storyPanel?config.storyPanelKey:0u;}
void Runtime::tickCards(uint64_t now){
    if(flyEditing){cardsKey="editor";arenaCamera=0;return;}                       // the editor has the picture (flyDraw)
    if(now<cardsAt+100&&!groupMenuFresh()&!askFresh()&!chatFresh())return;   // what he does in the menu is seen at once
    cardsAt=now;if(!cardsDrew&&config.overlay&&mod::overlay::drawing())cardsDrew=true;rivalTick(now);if(jobGlue)jobGlue->drawn(config.overlay&&mod::overlay::drawing());
    if(!config.jobFinder&&crowd&&!config.onlineServer.empty())tickWelcome(now,inWorldNow()&&!pauseOnlyNow);   // on a server open to everyone the finder does it
    auto scene=std::make_shared<mod::overlay::Scene>();std::string key;
    const bool world=inWorldNow();
    if(config.overlay&&!world&&sampler&&now>=cardsTitleAt+200){     // the title menu itself: not its lists or questions
        cardsTitleAt=now;const auto u=mod::ui::read(*sampler,sampler->base,world,true);
        cardsTitle.reset();
        const bool asks=u.dialogTag&&cardsNoSave&&cardsSavesAt;   // the game says a new game overwrites his save: the card says it does not
        if(u.pageId==mod::titleflow::TitlePageId&&(!u.dialogTag||asks)){
            mod::cards::TitleFacts f;f.group=!config.onlineServer.empty()&&!config.strandToken.empty();f.shared=config.storyShared;f.focus=u.focusName;
            if(!cardsSavesAt||now>=cardsSavesAt+3000){cardsSavesAt=now;cardsNoSave=false;try{cardsNoSave=!mod::story::newest(mod::story::account(storyFolder,mod::story::storeOf(sampler->base)).folder);}catch(const std::exception&){}}   // not to be told: the ordinary words
            f.noSave=cardsNoSave;
            if(config.titleFlow){const auto s=tfCoord.seen(double(now));f.host=s.leader;f.hostSeen=s.hostSeen;f.hostWaits=s.hostWaits;f.newGame=s.newGame;f.hostName=s.hostName;f.here=s.here;}
            else f.shared=false;
            f.groupMenu=groupMenuHere();if(const unsigned k=groupKeyHere())f.groupKey=keyName(k);
            if(config.statusScreen&&config.statusKey)f.statusKey=keyName(config.statusKey);
            if(config.jobFinder&&config.playKey)f.playKey=keyName(config.playKey);
            if(config.strandbox&&config.strandboxKey)f.buildKey=keyName(config.strandboxKey);
            cardsTitle=mod::cards::title(f);}}
    if(world)cardsTitle.reset();
    if(cardsTitle){scene->greeting=*cardsTitle;const auto& g=*cardsTitle;key="title|"+g.title+"|"+g.tip;for(auto& r:g.rows)key+="|"+r.name+r.text+(r.now?"*":"");for(auto& h:g.here)key+="|"+h;}
    else if(const auto* run=config.overlay&&jobGlue?jobGlue->runner():nullptr){
        using St=mod::jobs::State;const auto st=run->state();const auto* p=mod::jobs::pointsOf(run->job());const bool over=st==St::Finished||(!p&&st==St::Failed);
        if(!over)cardsOverAt=0;else if(!cardsOverAt)cardsOverAt=now;
        if(p&&(st==St::Running||(over&&now<cardsOverAt+12000))&&world&&!inEvent&&!pauseOnlyNow){
            mod::cards::MatchFacts f;f.job=run->job().name;f.to=p->cases;f.timed=p->seconds&&!over;f.leftMs=run->pointsLeft();
            f.sides=run->sides()!=0;f.together=!mod::jobs::racing(run->mode());
            std::vector<uint64_t> ids;for(auto& x:run->scores()){f.rows.push_back({jobGlue->nameOf(x),x.side,x.points,x.mine});ids.push_back(x.player);}
            if(const auto& r=run->raid();r.on()){for(auto& x:f.rows)if(const auto& c=r.crates()[x.side%mod::raid::SidesMost];c.there)x.crate=c.is==mod::raid::Is::Home?1:c.is==mod::raid::Is::Carried?2:3;
                f.has=r.carries(jobGlue->self()).has_value();}
            using Z=mod::cards::MatchFacts::Zone;f.zone=run->contested()?Z::Contested:run->holding()?Z::Holding:Z::Away;
            if(auto t=run->target()){f.next=t->first;const auto& at=cache.local.position;f.metres=mod::route::ground(mod::jobs::Point{at[0],at[1],at[2]},t->second);f.robbed=t->first=="Your crate";}
            f.out=jobBack.left(now);f.outOf=p->back;f.base=run->base()!=nullptr;if(f.out)if(const auto by=shotOutBy())f.by=jobGlue->nameOf(by);f.over=over;f.outcome=over?jobGlue->outcome():std::string();
            if(const auto c=run->chaseNow();!p->chase.empty()){f.to=0;f.hunts=c.mine;const auto& at=cache.local.position;if(c.on)f.chase=run->objectiveLine({at[0],at[1],at[2]});for(size_t i=0;i<f.rows.size()&&i<ids.size();++i)f.rows[i].catches=c.it.count(ids[i])>0;}
            f.won=over&&(f.together||(!f.rows.empty()&&f.rows[0].mine&&(f.rows.size()<2||f.rows[0].points>f.rows[1].points)));
            scene->score=mod::cards::match(f);const auto& s=scene->score;
            key="match|"+s.clock+"|"+s.zone+"|"+s.big+"|"+std::to_string(s.count);for(auto& x:s.sides)key+="|"+x.name+std::to_string(x.points);}
        else if(!p&&!tourAt&&world&&!inEvent&&!pauseOnlyNow&&(st==St::Loaded||st==St::Ready||st==St::Held||st==St::Running||(over&&now<cardsOverAt+(jobGlue->field().size()>1?25000:12000)))){
            using N=mod::cards::RunFacts::Now;mod::cards::RunFacts f;f.now=st==St::Finished?N::Done:st==St::Failed?N::Failed:st==St::Running?N::Running:N::Before;
            f.ms=st==St::Finished?run->result():run->elapsed();f.penaltyMs=run->penalty();for(auto& x:run->job().restrictions)if(x.rule==mod::jobs::Rule::TimeLimit)f.limitMs=uint64_t(x.seconds)*1000;
            const auto& at=cache.local.position;f.objective=run->objectiveLine({at[0],at[1],at[2]});f.cargo=f.objective.find("argo")!=std::string::npos||f.objective.rfind("Deliver ",0)==0||f.objective.rfind("Your crates",0)==0;f.enemies=f.objective.rfind("Beat ",0)==0||f.objective.rfind("Stay ",0)==0;
            const auto [place,field]=jobGlue->place();f.place=place;f.field=field;if(!mod::jobs::racing(run->mode())&&run->team())f.together=unsigned(run->convoy().active().size());
            f.all=unsigned(run->job().checkpoints.size())+(run->job().finish?1:0);f.done=rivalGap.done()+(st==St::Finished&&run->job().finish?1:0);
            f.outlast=mod::jobs::outlastOf(run->job());f.monster=beastRun&&beastRun==jobGlue->serial();f.hunt=!f.monster&&mod::jobs::bossOf(run->job());if(f.monster&&st==St::Running){f.objective="Do not let them bring you down";f.cargo=false;f.enemies=true;}
            if(st==St::Running&&(f.monster||f.objective.rfind("Beat ",0)==0)){   // what is left of the bosses: those beaten count as nothing left, one that is not read here not at all
                float left=0;unsigned known=0,bosses=0,down=0,all=0;
                for(const auto& [t,key]:jobGlue->spawnTraps()){const auto lives=trapLives.find(t);if(lives==trapLives.end()||lives->second.empty())continue;
                    const auto owner=mod::spawnreg::ownerOfTag(key);unsigned unread=0;for(auto& x:lives->second)if(x){left+=*x;++known;}else ++unread;
                    down+=std::min(unread,unsigned(spawnReg.trapState(owner).fallen));bosses+=unsigned(lives->second.size());for(const auto& [gk,g]:spawnReg.groups())if(g.p.owner==owner)all+=g.p.count;}
                if(known){f.life=left/float(known+down);f.lone=bosses==1&&all==1;}}
            if(rivalBest&&!f.outlast&&!f.monster){f.best=rivalBest->ms;f.bestName=rivalBest->name;f.bestMine=rivalBest->mine;}
            f.peril=run->tarLine({at[0],at[1],at[2]});if(run->inTar())f.near=1;else if(const auto t=run->tar();t.level||t.radius){const auto& from=run->job().start.at;const double m=t.radius?mod::route::ground(from,mod::jobs::Point{at[0],at[1],at[2]})-*t.radius:at[1]-*t.level;f.near=float(std::clamp(1-m/(t.radius?80.:15.),0.,.9));}
            f.gap=rivalSaid;f.ahead=rivalAhead;f.reason=run->reason();f.verdict=jobGlue->verdictText();for(auto& x:jobGlue->field())f.rows.push_back({x.name,x.done,x.ms,x.finished,x.out,x.mine});
            scene->run=mod::cards::run(f);scene->play=true;const auto& r=scene->run;key="run|"+r.clock+"|"+r.under+"|"+r.step+"|"+r.sub+"|"+std::to_string(int(r.life*200))+"|"+r.place+"|"+std::to_string(r.done)+"|"+r.gap+"|"+r.big+"|"+r.small+"|"+r.peril;for(auto& x:r.field)key+="|"+x.name+x.text;}}
    if(config.overlay&&world&&!inEvent&&!pauseOnlyNow&&jobGlue&&jobGlue->shoots()&&shotPaint(*scene)){scene->play=true;key+=(key.empty()?"fire|":"+fire|")+std::to_string(int(scene->fire.hit*20))+"|"+std::to_string(int(scene->fire.hurt*20));}
    // Three, two, one: until the start and a moment past it.
    if(const auto* run=config.overlay&&world&&!inEvent&&!pauseOnlyNow&&jobGlue?jobGlue->runner():nullptr){
        const uint64_t go=jobGlue->goAt();const double at=mod::overlay::clock();
        if(run->state()==mod::jobs::State::Held&&go>now)scene->go=at+double(go-now)/1000;else if(run->state()==mod::jobs::State::Running&&run->elapsed()<1500&&run->together())scene->go=at-double(run->elapsed())/1000;
        if(scene->go>0){scene->play=true;key+=(key.empty()?"go|":"+go|")+std::to_string(now/100);}}
    if(config.overlay&&finder&&world&&!inEvent&&!pauseOnlyNow){   // the finder, or what its key does now
        const auto run=finderRun(now);scene->play=true;scene->catalogue=finder->catalogue(run,gameArea,now);if(!scene->catalogue.open)scene->hint=finder->hint(run,now);
        if(welcomeGuide&&welcomeGuide->shown(now)&&!(jobGlue&&jobGlue->runner())&&!scene->hint.ask&&!scene->hint.key.empty())scene->hint=mod::overlay::Hint();   // the card says these keys already; somebody who asks, or an answer, still shows
        if(scene->catalogue.open||scene->hint.on)key+=(key.empty()?"find|":"+find|")+std::to_string(now/100);}
    if(config.overlay&&welcomeGuide&&welcomeGuide->shown(now)&&world&&!inEvent&&!pauseOnlyNow&&!scene->catalogue.open&&!(jobGlue&&jobGlue->runner())){   // the first visits: what there is to do here
        scene->play=true;scene->steps.title=welcomeGuide->title();scene->steps.right=!config.jobFinder;key+="+welcome|"+welcomeGuide->title();
        const auto say=keyCap(mod::quickchat::Key);auto named=[](unsigned k){return k?keyCap(k):std::string();};
        for(auto& r:config.jobFinder?welcomeGuide->rows({named(config.playKey),say,named(config.playKey),named(config.strandboxKey)}):welcomeGuide->rows({named(mod::help::Key),say,named(groupKeyHere()),named(mod::grouppings::PingKey)},true,groupMenuHere())){key+=r.done?"*":"-";scene->steps.rows.push_back({r.key,r.text,r.done});}}
    if(config.overlay&&world&&!inEvent&&!pauseOnlyNow){const bool places=placesPaint(*scene),runner=rivalPaint(*scene),folk=peoplePaint(*scene),wilds=wildPaint(*scene,now),lies=picksPaint(*scene,key);if(places||runner||wilds||folk||lies){scene->play=true;sightLook(*scene,arenaEye,now);key+=(key.empty()?"arena|":"+arena|")+std::to_string(now/100);}}else arenaCamera=0;
    // While a draft is tried: how to get back to building it, and what was just set off and why.
    if(!editorDry||!jobGlue||!jobGlue->runner()){dryFired.clear();dryTold.clear();}
    else{std::vector<std::pair<std::string,std::string>> told;const auto* run=jobGlue->runner();   // what, why: things with one reason are said together
        for(auto& id:run->firedIds())if(dryFired.insert(id).second){unsigned one=0;for(unsigned k=0;k<run->job().triggers.size();++k)if(run->job().triggers[k].id==id)one=run->convoy().picked(k);
        const auto t=mod::creator::because(run->job(),id,one);if(!t.empty()){const auto at=t.rfind(": ");const std::string what=t.substr(0,at),why=at==std::string::npos?std::string():t.substr(at+2);auto same=std::find_if(told.begin(),told.end(),[&](auto& x){return x.second==why;});if(same==told.end())told.push_back({what,why});else same->first+=", "+what;note(("STRANDBOX set off "+id+": "+t+"\n").c_str());}}
        if(!told.empty()){std::string all;for(auto& x:told)all+=(all.empty()?"":". ")+x.first+(x.second.empty()?"":": ")+x.second;dryTold=all.size()>120?unicode::cut(all,117)+"...":all;dryToldAt=now;}
        if(now>dryToldAt+8000)dryTold.clear();}
    if(config.overlay&&world&&editorDry&&!(editorTrial&&scene->hint.on)&&flyResume&&config.strandboxKey&&!inEvent&&!pauseOnlyNow){auto& h=scene->hint;h.on=true;h.ask=false;h.key=keyName(config.strandboxKey);h.text="Back to building";h.sub=!dryTold.empty()?dryTold:editor?editor->draft().name:std::string();h.color=0xffffe08b;scene->play=true;key+="|dry"+dryTold;}
    // He wants to build and sits on a vehicle (flyedit.h Wish).
    if(config.overlay&&world&&flyWanted&&flyWish.waits()&&flyRides()&&config.strandboxKey&&!inEvent&&!pauseOnlyNow&&!scene->catalogue.open){auto& h=scene->hint;h.on=true;h.ask=false;h.key=keyName(config.strandboxKey);h.text=flyResume?"Back to building":"Build your own job";h.sub="Get off your vehicle first.";h.color=0xffffe08b;scene->play=true;key+=(key.empty()?"off|":"+off|")+h.text;}
    if(config.overlay&&world&&!watchLine.empty()&&!inEvent&&!pauseOnlyNow){auto& h=scene->hint;h=mod::overlay::Hint();h.on=true;h.key="Esc";h.text="Stop watching";h.sub=watchLine;h.color=0xffffe08b;scene->play=true;key+=(key.empty()?"watch|":"+watch|")+watchLine;}   // through a friend's eyes
    if(helpCard&&world&&!inEvent&&!pauseOnlyNow){for(auto& g:mod::help::groups(helpFacts,keyCap))scene->sheets.push_back({g.title,std::move(g.rows)});scene->sheetsEnd={keyCap(mod::help::Key),"Let go to close"};scene->play=true;key+=(key.empty()?"keys":"+keys");for(auto& g:scene->sheets)key+=std::to_string(g.rows.size());}   // every key of the mod that does something here
    if(tourAt&&jobGlue&&jobGlue->runner()&&now<tourAt+uint64_t(tourFlight?tourFlight->length():0)){const auto* run=jobGlue->runner();   // its name while the camera flies along it
        scene->song={true,run->job().name,mod::tour::facts(run->job(),run->mode())};scene->play=true;key+=(key.empty()?"tour|":"+tour|")+run->job().name;}
    if(quickDrawn&&quickWheel&&quickWheel->open()&&world){   // what he can say, while he holds the key
        scene->play=true;scene->catalogue={};auto& q=scene->wheel;q.on=true;q.key=keyCap(mod::quickchat::Key);q.chosen=int(quickWheel->selected())-1;for(auto l:quicklines::Lines)q.words.push_back(l);key+="+wheel|"+std::to_string(q.chosen);}
    if(!tourAt&&config.overlay&&world&&!inEvent&&!pauseOnlyNow&&songTold&&now<songTold+6500){scene->song=songNow;scene->play=true;key+=(key.empty()?"song|":"+song|")+songNow.title;}
    talkPaint(*scene,key);filmPaint(*scene,key);returnsPaint(*scene,key);partyPaint(*scene,key);groupMenuPaint(*scene,key,now);storyPaint(*scene,key);chatPaint(*scene,key,now);askPaint(*scene,key,now);
    scene->play|=scene->score.on;
    if(key==cardsKey)return;
    const bool had=!cardsKey.empty();cardsKey=key;
    if(key.empty()){if(had)mod::overlay::publish(nullptr);return;}
    mod::overlay::publish(scene);
    const std::string what=key.substr(0,key.find('|'))+(cardsTitle?": "+cardsTitle->title+(cardsTitle->waits?" (waits)":""):std::string());
    if(what!=cardsNoted){cardsNoted=what;note(("CARD "+what+"\n").c_str());}
}
// The scoreboard says it: the run's caption is not needed over the gauges.
bool Runtime::cardsMatchShown() const {
    const auto* run=jobGlue?jobGlue->runner():nullptr;const bool told=run&&(run->state()==mod::jobs::State::Finished||(!mod::jobs::pointsOf(run->job())&&run->state()==mod::jobs::State::Failed));   // the card said how it went
    return config.overlay&&((told&&cardsDrew)||((tourAt||cardsKey.rfind("match|",0)==0||cardsKey.rfind("run|",0)==0)&&mod::overlay::drawing()));}   // (with the card gone nothing is drawn, and it is still said)
}
