#include "runtime.h"
// Story cutscenes started together (cutfollow.h) and the mission step stream (missionsteps.h).
namespace mod_runtime {
    std::optional<uint64_t> Runtime::storyWorld(){
#ifdef MOD_FAKE_NETWORK
        return cache.available?1:0;
#else
        return mod::cutfollow::nativeWorld(*sampler);
#endif
    }
    // The game's own screen fade over a move of this game's Sam (movefade.h): proven once per session by its pins; a failed pin only
    // loses the fade. coverMove is called right before the move; tickMoveFade (every tick) fades the screen in again, whatever else
    // happens, so the screen is never left black by this mod.
    bool Runtime::coverMove(const char* why,uint64_t now){
        if(!sampler||!config.gameThread)return false;
        if(!cwFadeTried){cwFadeTried=true;
            try{cwFade=mod::movefade::nativeOps(*sampler);}catch(const std::exception& e){cwFadeWhy=e.what();}
            note(cwFade?"MOVEFADE on: the game's own screen fade covers a move of Sam made for a cutscene\n":("MOVEFADE unavailable: "+cwFadeWhy+"; moves are made without the fade\n").c_str());
            if(!cwFade)health.unsupported("cutscene_fade","the screen is not faded over a move for a friend's cutscene (the game's fade code differs)",mod::nowMs());}
        if(!cwFade)return false;
        std::string log;const bool ok=cwCover.start(double(now),why,fadeOps(now),log);
        note(("MOVEFADE "+log+"\n").c_str());
        if(ok){cwSeenUntil=now+60000;cwState=-2;}
        return ok;
    }
    mod::movefade::Ops Runtime::fadeOps(uint64_t now){
        auto ops=*cwFade;
        if(now<cwHoldUntil)ops.viewUp=[]{return false;};   // lab: the view reads as down, so the fade in has to wait
        return ops;
    }
    void Runtime::tickMoveFade(uint64_t now){
        if(!cwFade||(!cwCover.active()&&!cwCover.settling()&&now>=cwSeenUntil))return;
        const auto ops=fadeOps(now);
        const bool was=cwCover.active()||cwCover.settling();
        const auto line=was?cwCover.tick(double(now),ops):std::string();
        if(!line.empty())note(("MOVEFADE "+line+"\n").c_str());
        const int st=ops.state?ops.state():-1;
        if(st!=cwState){cwState=st;static const char* const words[]={"none","fading out","black","fading in"};
            note(("MOVEFADE state "+std::to_string(st)+" ("+(st>=0&&st<4?words[st]:"unreadable")+")\n").c_str());}
        if(was&&!cwCover.active()&&!cwCover.settling())cwSeenUntil=now+2000;   // the cover is over: 2 s more of watching the state come back to none
    }
    // One move of this game's Sam for a friend's cutscene (or back from it): under the game's fade, with the game's ground placement when `ground`
    // (else exactly where asked). false when nothing was moved.
    bool Runtime::moveSam(const std::array<double,3>& to,const std::array<float,9>& rotation,bool ground,const char* why,uint64_t now){
        coverMove(why,now);   // the game's own fade over the move; a refusal only loses the fade
        mod::puppet::Transform tr;tr.position=to;tr.rotation=rotation;
        const auto porter=mod::join::readPorter(*sampler,localNow());
        if(!porter.readable){note("CUTFOLLOW move failed: Sam is not readable\n");return false;}
        try{
#ifdef MOD_FAKE_NETWORK
            fakePlace(tr,false);(void)ground;
#elif defined(_WIN32)
            if(ground&&!cwGroundTried){cwGroundTried=true;try{cwGround=mod::join::nativeTeleport(*sampler);}catch(const std::exception& e){note((std::string("CUTFOLLOW ground placement unavailable: ")+e.what()+"; moves are exact\n").c_str());}}
            if(ground&&cwGround)cwGround(porter.player,tr);
            else{if(!keepOut)keepOut=mod::join::nativeTeleportExact(*sampler);keepOut(porter.player,tr);}
#else
            (void)ground;throw std::runtime_error("no native move on this platform");
#endif
        }catch(const std::exception& e){note((std::string("CUTFOLLOW move failed: ")+e.what()+"\n").c_str());return false;}
        return true;
    }
    // After a move for a cutscene (cutmove.h): a fall, a downed Sam or a cutscene that never began; the first is retried at the leader's own point,
    // then (and for the others) Sam is put back where he was, under the same fade.
    void Runtime::tickMoveNet(uint64_t now,const mod::join::Porter& porter,bool down,int area){
        if(!cwMove.active())return;
        if(cwMoveRow>=0){auto it=cfFollower.records().find(cwMoveRow);if(it!=cfFollower.records().end()&&it->second.beganAt>0)cwMove.began();}
        mod::cutmove::Probe pr;pr.readable=porter.readable;pr.pos=porter.position;pr.down=down;pr.areaChanged=area>=0&&cwMoveArea>=0&&area!=cwMoveArea;
        const auto o=cwMove.step(double(now),pr);
        if(o.kind==mod::cutmove::Out::Wait)return;
        if(o.kind==mod::cutmove::Out::Retry){
            note(("CUTFOLLOW move retried at the leader's own point: "+o.why+"\n").c_str());
            if(moveSam(o.to,porter.rotation,config.cutsceneMoveGround,"a friend's cutscene, again",now))cwMove.moved(double(now));
            return;}
        note(("CUTFOLLOW move undone: "+o.why+"\n").c_str());
        if(moveSam(o.to,cwBeforeRot,false,"a friend's cutscene, undone",now))storyLines.push_back(u"You were moved back: the move to a friend's cutscene did not work.");
    }
    std::string Runtime::watchStatus(uint64_t now){
        const auto rule=cwPolicy.rule(now);
        const char* why=cwTracker.guarded(double(now))?mod::cutwatch::guardWhy(cwTracker.in(double(now))):nullptr;
        return "CUTWATCH mode="+std::string(mod::cutwatch::modeName(cwMode))+" server_rule="+rule+" own="+config.cutsceneWatch+" metres="+std::to_string(config.cutsceneWatchMetres)
            +" short_s="+std::to_string(config.cutsceneShortSeconds)+" follow="+(config.cutsceneFollow?"1":"0")+" guard="+(why?why:"none")
            +" fade="+(cwFade?"on":cwFadeTried?"off":"untried")+" covers="+std::to_string(cwCover.covers())
            +" undone="+std::to_string(cwMove.undone())+" retried="+std::to_string(cwMove.retries())+" ground="+(config.cutsceneMoveGround?"1":"0")+" undo="+(config.cutsceneMoveUndo?"1":"0");
    }
    void Runtime::tickCutFollow(uint64_t now){
        namespace cf=mod::cutfollow;
        tickMoveFade(now);
        if(!config.cutsceneFollow||!config.cutsceneState||config.strandToken.empty()||!sampler||!config.gameThread||!dispatchVerified||!cutStateWhy.empty())return;
        const double t=double(now);
        groupCourier();   // the plans heard come through the courier; under cutscene_skip each nothing else pumps it (tickCutvote does not)
        // Plans heard are taken at once (their age is said with them).
        for(auto& a:std::exchange(cfReads,{})){
            if(!a.read)continue;
            if(a.you>0)cfYou=a.you;
            for(auto& e:a.events){
                if(e.kind!="cutplan"||e.own)continue;
                auto h=cf::fromEvent(e);if(h.ok)cfFollower.hear(h,t);}
        }
        if(now<cfAt)return;
        cfAt=now+250;
        if(!cfTried){cfTried=true;
            cfWhy=cf::verify(*sampler);
            if(cfWhy.empty()){try{cfApi=cf::nativeApi(*sampler);cfReader=std::make_unique<cf::Reader>(*sampler);}catch(const std::exception& e){cfWhy=e.what();}}
            cfOn=cfWhy.empty();
            note(cfOn?"CUTFOLLOW on: a story cutscene one player starts is started in the others' games (their own play fact, or the scene streamed in first)\n"
                     :("CUTFOLLOW unavailable: "+cfWhy+"\n").c_str());
            if(!cfOn)health.unsupported("cutscene_follow","story cutscenes are not started together here (the game's sequence code differs)",mod::nowMs());}
        if(!cfOn||!cfReader||!cfApi)return;
        const auto& api=*cfApi;
        const bool inWorld=inWorldNow();
        const auto world=storyWorld();
        if(!world)return;
        // Gameplay controls can be gated throughout the same world. A confirmed load or title clears its plans.
        if(cfWorld&&cfWorld!=*world){
            for(const auto& kv:cfFollower.records())if(kv.second.restore)note("CUTFOLLOW play fact restore dropped: world changed\n");
            cfFollower.newWorld();cfWatch.clear();cfPlanner=cf::Planner{};}
        cfWorld=*world;
        if(!cfWorld)return;
        // Where Sam stands (the porter's axes, as the move below takes them) and in which area; a change of area is a pause.
        const auto porter=mod::join::readPorter(*sampler,localNow());
        const int area=cfReader->area();
        if(area!=cfArea){cfArea=area;cfAreaAt=now;}
        const bool changing=area<0||now-cfAreaAt<3000;
        // The leader: the play facts and idle networks of the catalogued cutscenes, polled at 4 Hz.
        auto sights=cfReader->read(api.get);
        if(sights.ok)for(auto& s:cfWatch.feed(sights.sights,t))cfPlanner.note(s);
        const auto& o=cutTrack.now();
        // How the others' cutscenes are watched: the server's rule beats this player's choice. The room guard follows this game's own private
        // room (the game-flow bit and the state flags) and the private room's passages (the lift, the room's own cutscenes).
        const auto mode=mod::cutwatch::effective(cwPolicy.rule(now),config.cutsceneWatch);
        if(mode!=cwMode){cwMode=mode;note((std::string("CUTWATCH mode ")+mod::cutwatch::modeName(mode)+" (server rule "+cwPolicy.rule(now)+", own "+config.cutsceneWatch+")\n").c_str());}
        bool down=false;
        {   // the room flags of the state (ui.h): PrivateRoom, DirectIntoPrivateRoom, StayPrivateRoom
            constexpr uint64_t RoomFlags=(uint64_t(1)<<3)|(uint64_t(1)<<30)|(uint64_t(1)<<39);
            const auto u=mod::ui::read(*sampler,sampler->base,inWorld);
            constexpr uint64_t DownFlags=(uint64_t(1)<<13)|(uint64_t(1)<<14)|(uint64_t(1)<<42)|(uint64_t(1)<<43);   // GameOver, Faint, PlayerDied, PlayerFainted
            down=u.flagsKnown&&(u.flags&DownFlags);
            const bool room=(u.flagsKnown&&(u.flags&RoomFlags))||inPrivateRoom()==1;
            const bool passage=o.kind!=mod::cutstate::Kind::None&&o.rootKnown&&mod::cutwatch::roomPassage(o.root.data());
            const bool was=cwTracker.guarded(t);
            cwTracker.feed(t,room,passage);
            if(cwTracker.guarded(t)!=was)note(cwTracker.guarded(t)?(std::string("CUTWATCH move guard on: ")+mod::cutwatch::guardWhy(cwTracker.in(t))+"; no automatic move\n").c_str():"CUTWATCH move guard off\n");}
        tickMoveNet(now,porter,down,area);
        cf::Cut cut;cut.on=o.kind!=mod::cutstate::Kind::None;cut.kind=o.kind;cut.no=o.cutNo;cut.since=o.kindSince;cut.rootKnown=o.rootKnown;cut.root=o.root;
        cf::Where where;where.known=porter.readable&&area>=0;where.area=area;where.pos=porter.position;where.guarded=cwTracker.guarded(t);
        auto out=cfPlanner.step(cut,where,t);
        for(auto& l:out.log)note((l+"\n").c_str());
        if(mode==mod::cutwatch::Mode::Off&&!out.say.empty()){   // off: this game's cutscenes bring nobody
            if(!out.log.empty())note("CUTFOLLOW watching a friend's cutscene is off: the plan was kept here, not sent\n");
            out.say.clear();}
        std::vector<mod::groupevents::Event> say;
        const auto orderDone=[&](int mission)->int{   // this game's own order: 1 completed, 0 not, -1 not read (cutfollow.h runsOn)
            const auto reach=mod::storyfacts::reachOf(inWorld?orderSnap.orders(*sampler,sampler->base,now):std::vector<mod::orders::Order>{});
            return !reach.known?-1:reach.completed.count(mission)?1:0;};
        for(auto& p:out.say){
            // The row's transition integer as this game's trigger script set it (cutfollow.h): said with the plan.
            if(!p.ended)p.handedIn=orderDone(cf::missionOf(p.row))!=0;   // not read: said as handed in, so the others look at their own order
            cf::ScriptStart ss;
            if(!p.ended&&cf::scriptStart(p.row,ss)){
                const auto v=mod::storyfacts::readIntFact(*sampler,ss.transition.data(),0);
                if(v&&*v>0&&*v<=cf::TransitionMax)p.transition=int(*v);
                else if(std::exchange(cfNoTransition,p.row)!=p.row)note(("CUTFOLLOW "+std::string(cf::rowName(p.row))+": its transition integer "+ss.transitionName+(v?" is "+std::to_string(*v)+" here":std::string(" could not be read"))+", none said\n").c_str());}
            say.push_back(cf::toEvent(p));if(!p.ended){cfFollower.watched(p.row);++cfPlanned;}}
        if(!say.empty())if(auto* courier=groupCourier())courier->send(say);
        // The follower.
        cf::Env env;env.enabled=config.cutsceneFollow;env.watch={mode,double(config.cutsceneWatchMetres),int(config.cutsceneShortSeconds)};env.guard=cwTracker.in(t);env.inWorld=inWorld;env.areaChanging=changing;env.localCut=cut.on;env.area=area;
#ifdef _WIN32
        {uint64_t g=0,flags=0;   // the game state's BossBattle (bit 15) and AfterBeatBoss (bit 16): this game's own boss (GateIn::ownBoss)
         if(sampler->read(sampler->base+mod::game::DSGameState::Slot,&g,8)&&g&&sampler->read(g+8,&flags,8))env.ownBoss=((flags>>15)&3)!=0;}
#endif
        env.worldIdentity=cfWorld;
        env.poseKnown=porter.readable;env.pos=porter.position;env.me=cfYou;
        env.probe=[&](int row){return cfReader->probe(row,api.get);};
        env.orderDone=orderDone;
        env.played=[&](int row){const auto p=cfReader->probe(row,api.get);return p.value;};
        // The one exact completion fact (cs02_s03300's demo-finished fact), read only from the FactDatabase. Every
        // other row has none (completionFact false), so its quiet cutscene end is the only completion.
        env.finished=[&](int row){
            cf::Guid guid{};
            if(!cf::completionFact(row,guid))return -1;
            return mod::storyfacts::readBoolFact(*sampler,guid.data(),0);   // the checked table's DefaultValue
        };
        for(auto& a:cfFollower.step(env,t)){
            switch(a.kind){
            case cf::Act::Note:note(("CUTFOLLOW "+a.text+"\n").c_str());break;
            case cf::Act::StartFact:{
                note(("CUTFOLLOW "+a.text+"\n").c_str());
                const bool script=cfScriptStart(a);   // what the scene's own script does first (the network branches on it as it begins)
                const bool ok=api.set&&api.set(a.probe.fact,true);
                if(ok&&script&&api.notifyInGame)api.notifyInGame();   // the in-game queue, as the scene's script
                else if(ok&&api.notify)api.notify();
                cfFollower.result(a,ok,ok?"":"the play fact could not be set",t);if(ok)++cfFollowed;break;}
            case cf::Act::StartIdle:{
                note(("CUTFOLLOW "+a.text+"\n").c_str());
                const bool ok=api.start&&api.start(a.probe.inst);
                cfFollower.result(a,ok,ok?"":"the network could not be started",t);if(ok)++cfFollowed;break;}
            case cf::Act::Restore:{
                const bool ok=cfReader->restore(a,api,storyWorld().value_or(0));
                note(("CUTFOLLOW "+(ok?a.text:"play fact restore dropped: world changed or fact gone or replaced")+"\n").c_str());break;}
            case cf::Act::Tell:{
                note(("CUTFOLLOW told: "+a.text+"\n").c_str());
                storyLines.push_back(mod::debugmenu::wide(a.text));
                break;}
            case cf::Act::Pull:{
                note(("CUTFOLLOW "+a.text+"\n").c_str());
                bool ok=false;
                if(porter.readable){
                    ok=moveSam(a.to,porter.rotation,config.cutsceneMoveGround,"a friend's cutscene",now);
                    if(ok){cwMove.begin(double(now),porter.position,a.to,a.exact,config.cutsceneMoveUndo);cwMoveRow=a.row;cwMoveArea=area;cwBeforeRot=porter.rotation;}}
                cfFollower.result(a,ok,ok?"":"Sam could not be moved",t);
                if(ok)storyLines.push_back(u"Moved to a cutscene a teammate started.");
                break;}
            case cf::Act::Back:{
                // The follow let go of a cutscene that never began here after Sam was moved for it: back where he was, if he is still where the move put him.
                mod::cutmove::Probe pr;pr.readable=porter.readable;pr.pos=porter.position;pr.down=down;pr.areaChanged=area>=0&&cwMoveArea>=0&&area!=cwMoveArea;
                const auto o=cwMove.neverBegan(double(now),pr);
                if(o.kind==mod::cutmove::Out::Undo){
                    note("CUTFOLLOW move undone: the cutscene never began here\n");
                    note(("CUTFOLLOW told: "+a.text+"\n").c_str());
                    if(moveSam(o.to,cwBeforeRot,false,"a friend's cutscene, undone",now))storyLines.push_back(mod::debugmenu::wide(a.text));
                }else note("CUTFOLLOW the cutscene never began here; Sam is not moved back (he is elsewhere, or the undo is off)\n");
                break;}
            }
        }
    }
    // A followed scene its own script starts (cutfollow.h scriptStart): the script's steps before the play fact, in its order.
    // The transition integer is the leader's, set only over a 0 here (a value this game's own script set is its own); the
    // trigger-once fact is raised; then PreparationBeforeCutscene. True when the row is a script start: the caller then sets
    // the play fact and calls the in-game notify, whatever a step here could not do (each is logged).
    bool Runtime::cfScriptStart(const mod::cutfollow::Act& a){
        namespace cf=mod::cutfollow;namespace sf=mod::storyfacts;
        cf::ScriptStart ss;
        if(!cf::scriptStart(a.row,ss))return false;
        ++cfScriptStarts;
        const std::string row=cf::rowName(a.row);
        if(!cfIntTried){cfIntTried=true;
            cfIntWhy=sf::verify(*sampler);
            if(cfIntWhy.empty()){try{cfIntApi=sf::nativeApi(*sampler);}catch(const std::exception& e){cfIntWhy=e.what();}}}
        const bool facts=cfIntApi&&cfIntApi->setInt&&cfIntApi->setBool&&cfIntApi->guidStandIn;
        if(!facts)note(("CUTFOLLOW "+row+": its script's facts cannot be set here ("+cfIntWhy+")\n").c_str());
        if(facts&&a.transition<=0)note(("CUTFOLLOW "+row+": the leader said no transition integer ("+ss.transitionName+"; an older game): the scene may not end here\n").c_str());
        if(facts&&a.transition>0){
            const auto here=sf::readIntFact(*sampler,ss.transition.data(),0);
            if(!here)note(("CUTFOLLOW "+row+": "+ss.transitionName+" could not be read here: not set\n").c_str());
            else if(*here!=0)note(("CUTFOLLOW "+row+": "+ss.transitionName+" is already "+std::to_string(*here)+" here: kept\n").c_str());
            else{
                const uint64_t fact=cfIntApi->guidStandIn(ss.transition.data(),false,true);   // the ldfn_ facts are not saved
                const bool set=fact&&cfIntApi->setInt(fact,int32_t(a.transition));
                const auto after=sf::readIntFact(*sampler,ss.transition.data(),0);
                note(("CUTFOLLOW "+row+": "+ss.transitionName+(set?" set to the leader's "+std::to_string(a.transition):std::string(" could not be set"))+" (reads "+(after?std::to_string(*after):std::string("unreadable"))+")\n").c_str());
                if(set)++cfTransitionsSet;}}
        if(facts&&ss.hasOnce){
            const int here=sf::readBoolFact(*sampler,ss.once.data(),0);
            if(here==0){
                const uint64_t fact=cfIntApi->guidStandIn(ss.once.data(),false,false);
                const bool set=fact&&cfIntApi->setBool(fact,true);
                note(("CUTFOLLOW "+row+": "+ss.onceName+(set?" raised":" could not be raised")+" (reads "+std::to_string(sf::readBoolFact(*sampler,ss.once.data(),0))+")\n").c_str());}
            else note(("CUTFOLLOW "+row+": "+ss.onceName+(here==1?" is already raised here":" could not be read here")+"\n").c_str());}
        if(cfApi&&cfApi->prepare){cfApi->prepare();note(("CUTFOLLOW "+row+": prepared for the cutscene as its script does (PreparationBeforeCutscene)\n").c_str());}
        return true;
    }
    void Runtime::tickSteps(uint64_t now){
        namespace ms=mod::missionsteps;
        if(!config.storySteps||config.strandToken.empty()||!sampler||!config.gameThread||!dispatchVerified)return;
        for(auto& a:std::exchange(stepReads,{})){
            if(!a.read)continue;
            for(auto& e:a.events){
                if(e.kind!="step"||e.own)continue;
                auto h=ms::fromEvent(e);if(!h.ok)continue;
                ++stepHeard;
                if(stepHeard<=20)note(("STEPS player "+h.name+" ran mission "+std::to_string(h.node.mission)+" message "+std::to_string(h.node.msg)+"\n").c_str());}
        }
        if(now<stepAt)return;
        stepAt=now+250;
        if(!stepTried){stepTried=true;
            try{ms::install(*sampler);stepReader=std::make_unique<ms::Reader>(*sampler);stepOn=true;}catch(const std::exception& e){stepWhy=e.what();}
            note(stepOn?"STEPS on: the mission graph's steps are said to the server (a record; nothing is replayed)\n":("STEPS unavailable: "+stepWhy+"\n").c_str());
            if(!stepOn)health.unsupported("story_steps","the mission steps are not recorded here (the game's mission code differs)",mod::nowMs());}
        if(!stepOn||!stepReader)return;
        for(uint64_t entry:ms::drain()){
            ++stepRuns;
            const auto r=stepReader->resolve(entry);
            if(r.ok&&r.node.mission)stepStream.feed(r.node,double(now));}
        std::vector<mod::groupevents::Event> say;
        for(auto& n:stepStream.take(double(now)))say.push_back(ms::toEvent(n));
        if(!say.empty()){stepSaid+=say.size();if(auto* courier=groupCourier())courier->send(say);}
        if(now>=stepLogAt&&(stepSaid||stepHeard||stepRuns)){stepLogAt=now+60000;
            note(("STEPS handler runs "+std::to_string(stepRuns)+", said "+std::to_string(stepSaid)+", heard "+std::to_string(stepHeard)+", dropped "+std::to_string(stepStream.dropped()+ms::lost())+", unresolved "+std::to_string(stepReader->unresolved())+"\n").c_str());}
    }
    void Runtime::tickMissionStartProbe(uint64_t now){
        namespace mp=mod::missionstart;
        if(!config.labMissionStartProbe||!sampler||!config.gameThread||!dispatchVerified)return;
        if(!mspTried){
            mspTried=true;
            auto why=mp::verify(*sampler);
            if(why.empty()){try{mp::install(*sampler);mspOn=true;}catch(const std::exception& e){why=e.what();}}
            mspWhy=why;
            note(mspOn?"MSTART probe on: the mission start transition is watched (read-only)\n":("MSTART probe not installed: "+why+"\n").c_str());
        }
        if(!mspOn)return;
        for(auto& line:mp::drain())note((line+"\n").c_str());
        const auto c=mp::counts();
        const uint64_t total=c.calls[0]+c.calls[1]+c.calls[2];
        if(total!=mspCounts&&(mspCountersAt==0||now>=mspCountersAt)){
            mspCounts=total;mspCountersAt=now+2000;
            note((mp::countersLine(c)+"\n").c_str());
        }
    }
}
