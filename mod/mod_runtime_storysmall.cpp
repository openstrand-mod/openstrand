#include "runtime.h"
#include "../world/orderflags.h"
// The small story features: the order gate (ordergate.h), the cuff's order list (orderhide.h), the difficulty match (settingsmatch.h),
// the subtitle relay (subrelay.h), and the title flow (titleflow.h: auto_load, skip_logos, the lab verbs titleload, roomwake, orderhide).
namespace mod_runtime {
    namespace {
        std::set<uint64_t> progressOf(const std::vector<mod::orders::Order>& orders){
            std::set<uint64_t> in;
            for(auto& o:orders)if(mod::ordergate::kindOf(o.detail)!=mod::ordergate::Kind::None&&o.state==mod::orders::Progress)in.insert(o.id);
            return in;}
    }
    bool Runtime::sharedStoryNow(uint64_t now){
        const auto s=storyPolicy.settings(config.shareStoryCases,config.groupOrders,now,config.storyFinish,config.storyEarlyFinish,config.storyLead);
        return mod::storymode::shared({config.storyShared,s.sharing});
    }
    void Runtime::tickStorySmall(uint64_t now){
        namespace og=mod::ordergate;namespace oh=mod::orderhide;namespace sm=mod::settingsmatch;namespace sr=mod::subrelay;namespace cf=mod::cutfollow;
        if(!sampler||!config.gameThread||!dispatchVerified)return;
        const double t=double(now);
        // The title: the boot logos once (the splash exists only before the title), the named save slot like auto_continue does.
        // skip_logos is normally installed in Runtime::init, before the game's first frame; this is the retry if that was refused.
        if(config.skipLogos&&!ssSplashTried){ssSplashTried=true;auto why=mod::titleflow::installSkipLogos(*sampler);note(why.empty()?"TITLE boot-logo skip installed\n":("TITLE boot-logo skip not installed: "+why+"\n").c_str());}
        if(config.skipLogos&&!ssSplashReported){
            const auto receipt=mod::titleflow::skipLogosReceipt();
            if(!receipt.empty()){ssSplashReported=true;note(receipt.c_str());}}
        if(!config.autoLoad.empty()){
            if(!ssLoadSpec&&!ssLoadChecked){ssLoadChecked=true;ssLoadSpec=mod::titleflow::parse(config.autoLoad);
                if(ssLoadSpec){autoLoadPace=mod::AutoContinue(true);note(("TITLE auto_load: save slot type "+std::to_string(ssLoadSpec->type)+" index "+std::to_string(ssLoadSpec->index)+"\n").c_str());}
                else note("TITLE auto_load ignored: expected \"TYPE INDEX\" (type 0..15, index 0..999)\n");}
            if(ssLoadSpec&&autoLoadPace.tick(now-startedAt,cache.available)){
                const bool ok=mod::titleflow::titleLoad(*sampler,*ssLoadSpec);
                if(autoLoadPace.calls()==1||ok)note(ok?"TITLE auto_load: asked the game to load the save\n":"TITLE auto_load: the title is not up yet\n");}}
        if(config.strandToken.empty())return;
        if(config.titleFlow||config.orderGate||config.orderHide||config.settingMatch||config.subtitleRelay)groupCourier();   // pump /coop/events for the small story features even before gameplay or without other consumers
        if(config.titleFlow&&!tfInit){
            tfInit=true;
            tfCoord.configure(true,mod::titleflow::sessionKeyOf(config.titleFlowSession));
            tfNewGameAdapter.reset();
            note(("TITLEFLOW on: shared-story title flow (session "+std::to_string(tfCoord.sessionKey())+(config.titleFlowApply?", apply on":", observe/coordinate only (title_flow_apply is off)")+(config.titleFlowNewGameLab?", newgame_lab on (automatic invocation disabled)":"")+")\n").c_str());
            if(auto ng=mod::titleflow::verifyNewGame(*sampler);!ng.empty())note(("TITLEFLOW note: "+ng+"\n").c_str());
        }
        if(config.titleFlow&&config.titleFlowApply&&!tfGateTried){
            tfGateTried=true;tfWhy=mod::titleflow::installTitleGate(*sampler);
            note(tfWhy.empty()?"TITLEFLOW Continue/Load gate detour installed\n":("TITLEFLOW Continue/Load gate unavailable: "+tfWhy+"\n").c_str());
            if(tfWhy.empty())note(("TITLEFLOW Continue is held "+(mod::titleflow::titleContinueWhy().empty()?std::string("before the title fades"):"only at the load: "+mod::titleflow::titleContinueWhy())+"\n").c_str());
            if(!tfWhy.empty())health.unsupported("title_flow","the title Continue/Load gate could not be installed here ("+tfWhy+")",mod::nowMs());
        }
        // What the group said.
        for(auto& a:std::exchange(ssReads,{})){
            if(!a.read)continue;
            if(config.titleFlow){   // a server restart (a new process epoch) forgets the peers and the local title phase
                const auto split=a.version.rfind('-');
                tfCoord.hearEpoch(a.version.substr(0,split));
                tfNewGameAdapter.syncEpoch(tfCoord.epochGeneration());
            }
            if(a.you>0){ssYou=a.you;if(config.titleFlow)tfCoord.setMe(a.you);}
            for(auto& e:a.events){
                if(e.kind=="orderclaim"&&config.orderGate)ogClaims.hear(e,t);
                else if(e.kind=="orderhide"&&config.orderHide){auto h=oh::fromEvent(e);if(h.ok)ohFollow.hear(h,t);}
                else if(e.kind=="setting"&&config.settingMatch)smBook.hear(e);
                else if(e.kind=="titleflow"&&config.titleFlow)tfCoord.hear(e,t);
                else if(e.kind=="subtitle"&&config.subtitleRelay){
                    sr::Line line;uint64_t gone=0;
                    if(srBook.hear(e,line,now,inEvent||cache.gated||playerFar(e.name,sr::NearM))){   // not in a scene, a menu or a load of this game's own
                        if(config.subtitleRelayApply&&srOn){const bool ok=sr::apply(*sampler,line);note(("SUBRELAY "+(e.name.empty()?std::string("player"):e.name)+(ok?" shown: ":" not shown (no owner yet): ")+line.text+"\n").c_str());}
                        else noteLimited("subrelay-would",5000,"SUBRELAY would show (subtitle_relay_apply is off): "+line.text+"\n");}
                    else if(srBook.removeOf(e,gone,now)&&config.subtitleRelayApply&&srOn){const bool ok=sr::applyRemove(*sampler,gone);
                        note(("SUBRELAY "+(e.name.empty()?std::string("player"):e.name)+(ok?" removed a line":" line not removed (no owner)")+"\n").c_str());}}}}
        // A relayed line whose sender's remove never came is taken down (the HUD would keep it).
        if(config.subtitleRelay&&srOn)for(auto k:srBook.expired(now))
            if(config.subtitleRelayApply){sr::applyRemove(*sampler,k);noteLimited("subrelay-expired",5000,"SUBRELAY took down a line whose remove never came\n");}
        if(now<ssAt)return;
        ssAt=now+250;
        const bool inWorld=inWorldNow();
        if(ssWasIn&&!inWorld){ohFollow.newWorld();srBook.leave(now);}
        ssWasIn=inWorld;
        std::vector<mod::groupevents::Event> say;
        // ---- Opt-in B9 shared-playthrough title flow (synchronized New Game & Continue/Load gating).
        if(config.titleFlow){
            const auto u=mod::ui::read(*sampler,sampler->base,inWorld);
            tfOnTitle=mod::titleflow::isTitleUi(u,inWorld,tfOnTitle);
            // The title loads the gate let through tell the coordinator this visit ended in a load (not a New Game); the host's
            // own load releases the guests. Only with the gate in: without it no load is seen, so nothing is inferred.
            tfCoord.watchLoads(config.titleFlowApply&&mod::titleflow::titleGateInstalled());
            for(auto& p:mod::titleflow::takeLoadPasses())
                if(auto said=tfCoord.titleLoadSeen(p,t);!said.empty())note(("TITLEFLOW "+said+"\n").c_str());
            uint64_t module=0;   // the world module (a New Game's comes up ~1.5 s after the accept, its porter minutes later)
            const bool worldModule=sampler->read(sampler->base+mod::game::GameModule::Slot,&module,8)&&module!=0;
            auto step=tfCoord.step(tfOnTitle,inWorld,t,worldModule);
            mod::titleflow::publishGate(step.gate);
            for(auto& e:step.say)say.push_back(e);
            for(auto& l:step.log)note(("TITLEFLOW "+l+"\n").c_str());
            for(auto& r:mod::titleflow::takeLoadRefusals())
                note(("TITLEFLOW refused title load slot "+std::to_string(r.requested.type)+" "+std::to_string(r.requested.index)+": "+mod::titleflow::gateWhyText(r.why)+"\n").c_str());
            if(step.triggerLoad){
                if(config.titleFlowApply){
                    const bool ok=mod::titleflow::titleLoad(*sampler,step.loadSpec);
                    note((std::string("TITLEFLOW synchronized load nonce ")+std::to_string(step.loadNonce)+" slot "+std::to_string(step.loadSpec.type)+" "+std::to_string(step.loadSpec.index)+(ok?": asked the game to load\n":": title load not ready\n")).c_str());
                }else note(("TITLEFLOW would load slot "+std::to_string(step.loadSpec.type)+" "+std::to_string(step.loadSpec.index)+" (nonce "+std::to_string(step.loadNonce)+"; title_flow_apply is off)\n").c_str());
            }
            if(step.triggerNewGame){
                if(config.titleFlowApply){
                    if(config.titleFlowNewGameLab){
                        const auto uFocus=mod::ui::read(*sampler,sampler->base,inWorld,true);
                        const auto v=mod::titleflow::dispatchNewGameNative(tfNewGameAdapter,*sampler,tfCoord,uFocus,now,
                            config.titleFlowApply,config.titleFlowNewGameLab,true,step.newGameNonce);
                        note((std::string("TITLEFLOW synchronized New Game nonce ")+std::to_string(step.newGameNonce)+" difficulty "+std::to_string(step.newGameDifficulty)+": adapter aborted ("+mod::titleflow::newGameAbortCode(v.abort)+": "+v.detail+") — automatic invocation is disabled\n").c_str());
                    }else{
                        std::string why;
                        const bool ok=mod::titleflow::startNewGameNative(*sampler,step.newGameDifficulty,why);
                        note((std::string("TITLEFLOW synchronized New Game nonce ")+std::to_string(step.newGameNonce)+" difficulty "+std::to_string(step.newGameDifficulty)+(ok?": started\n":(": native starter unavailable ("+why+") — start New Game manually on the title screen\n"))).c_str());
                    }
                }else note(("TITLEFLOW would start New Game (nonce "+std::to_string(step.newGameNonce)+" difficulty "+std::to_string(step.newGameDifficulty)+"; title_flow_apply is off)\n").c_str());
            }
        }
        const auto orders=inWorld?orderSnap.orders(*sampler,sampler->base,now):std::vector<mod::orders::Order>{};
        // ---- The order gate.
        if(config.orderGate){
            const auto world=storyWorld();
            if(world){
                if(ogWorld&&ogWorld!=*world){
                    og::setWide(0);og::clearView();
                    ogHolder.newWorld();ogClaims.forget();ogRetry.newWorld();ogWide.reset();ogDoneSeen=0;ogWideWasOn=false;}
                ogWorld=*world;
            }
            if(!world.value_or(0)){og::setWide(0);og::clearView();}
            if(!ogTried){ogTried=true;ogWhy=og::verify(*sampler);ogWide.configure(int(config.orderGateWideSeconds));
                if(ogWhy.empty()&&config.orderGateApply){try{og::install(*sampler);}catch(const std::exception& e){ogWhy=e.what();}}
                ogOn=ogWhy.empty();
                note(ogOn?(config.orderGateApply?"ORDERGATE on: claims said, the others' story orders held back (detours installed)\n":"ORDERGATE on: story order claims are said and counted (the detours are off: order_gate_apply)\n")
                         :("ORDERGATE unavailable: "+(ogWhy.empty()?std::string("the order functions differ"):ogWhy)+"\n").c_str());
                if(!ogOn)health.unsupported("order_gate","story orders are not led through the server here (the game's order code differs)",mod::nowMs());}
            if(ogOn&&world.value_or(0)&&ssYou>0){
                const bool sharing=config.shareStoryCases;
                // Whether one player leads each story order is the server's rule story_lead, else the player's own: with each nobody is refused
                // (the claims are still said); the gate (the held calls and the wide lock) applies only with one.
                const bool lead=storyPolicy.settings(config.shareStoryCases,config.groupOrders,now,config.storyFinish,config.storyEarlyFinish,config.storyLead).lead=="one";
                const bool gating=sharing&&lead;storyLeadOne=lead;
                if(ogLeadSeen!=int(lead)){ogLeadSeen=int(lead);
                    note(lead?(config.orderGateApply?"ORDERGATE story_lead is one: one player leads each story order, the others' games leave its start and finish to that player\n":"ORDERGATE story_lead is one, but the detours are off (order_gate_apply): the claims are said and nobody is held back\n")
                             :"ORDERGATE story_lead is each: nobody is refused a story order; the claims are still said\n");}
                // The wide lock follows the story cutscenes this game followed (Asked/Running only; Held is not playing).
                bool playing=false;int doneRow=-1;
                for(auto& [row,r]:cfFollower.records()){
                    if(r.state==cf::Follower::Asked||r.state==cf::Follower::Running)playing=true;
                    if(r.state==cf::Follower::Done&&r.doneAt>ogDoneSeen){ogDoneSeen=r.doneAt;doneRow=row;ogWide.followedEnded(r.doneAt);}}
                ogWide.step(t,playing,sfOn&&sfMirror.status().pending>0);
                const bool wideNow=gating&&ogWide.on(t);
                og::setWide(wideNow?ogWide.until():0);
                if(doneRow>=0){
                    if(!gating||ogWide.seconds()<=0||wideNow)
                        note(("ORDERGATE "+og::wideOpenedLine(ogWide.seconds(),cf::rowName(doneRow),og::installed(),sharing,lead)+"\n").c_str());
                    else if(playing)
                        note(("ORDERGATE wide lock suspended immediately after followed cutscene "+std::string(cf::rowName(doneRow))+" (another followed cutscene is active)\n").c_str());
                    else
                        note(("ORDERGATE wide lock already expired after followed cutscene "+std::string(cf::rowName(doneRow))+"\n").c_str());
                }
                if(ogWideWasOn&&!wideNow)note(("ORDERGATE "+og::wideClosedLine(ogWide,og::counts())+"\n").c_str());
                ogWideWasOn=wideNow;
                if(inWorld||wideNow){
                    auto view=std::make_shared<og::View>();view->sharing=gating;view->me=ssYou;
                    const auto gateOrders=inWorld?orders:orderSnap.orders(*sampler,sampler->base,now);
                    for(auto& o:gateOrders){auto k=og::kindOf(o.detail);if(k!=og::Kind::None)view->kinds[o.id]=k;}
                    view->holders=ogClaims.holders(t);
                    og::publish(view);
                }else og::clearView();
                if(inWorld&&sharing){auto step=ogHolder.step(progressOf(orders),ogClaims,ssYou,t);
                    for(auto& e:step.say)say.push_back(e);
                    for(auto& l:step.log)note(("ORDERGATE "+l+"\n").c_str());}
                for(auto& r:og::takeRefusals()){
                    note(("ORDERGATE refused "+std::string(r.call==og::Call::Start?"start":"success")+" of order "+std::to_string(r.mission)+": "+og::whyText(r.why)+(r.holder?" (party "+std::to_string(r.holder)+")":"")+"\n").c_str());
                    if(gating)ogRetry.refused(r,t);}
                // A refused call is not asked again by the game: repeat the follower's own call once the order is free (ordergate.h Retry).
                if(!gating)ogRetry.newWorld();
                else if(inWorld){
                    std::map<uint64_t,og::Local> local;
                    for(auto& o:orders)if(og::kindOf(o.detail)!=og::Kind::None)local[o.id]=o.state==mod::orders::Progress?og::Local::Progress:o.state==mod::orders::Available?og::Local::Available:og::Local::Other;
                    const bool settled=!(sfOn&&sfMirror.status().pending>0);
                    const auto before=ogRetry.gaveUp();
                    auto again=ogRetry.step(t,ogClaims.holders(t),ssYou,wideNow,settled,local);
                    for(auto& l:again.log)note(("ORDERGATE "+l+"\n").c_str());
                    for(auto& a:again.repeat){
                        const bool ok=og::repeat(*sampler,a.call,a.mission,a.a,a.b);
                        note(("ORDERGATE "+std::string(ok?"repeated":"could not repeat")+" the refused "+(a.call==og::Call::Start?"start":"success")+" of order "+std::to_string(a.mission)+"\n").c_str());}
                    if(ogRetry.gaveUp()>before)health.fail("story_lead","a refused story order call could not be repeated; the order may need finishing again",mod::nowMs());}
                health.nowText("story_lead",lead?"one player leads each story order ("+std::to_string(ogHolder.holding())+" led here, "+std::to_string(ogRetry.pending())+" refused calls waiting)":"nobody is refused; the claims are said");}}
        // ---- The cuff's order list.
        if(config.orderHide&&inWorld){
            if(!ohTried){ohTried=true;ohWhy=oh::verify(*sampler);
                if(ohWhy.empty()&&config.orderHideApply){try{ohSet=oh::nativeSet(*sampler);}catch(const std::exception& e){ohWhy=e.what();}}
                ohOn=ohWhy.empty();
                note(ohOn?(config.orderHideApply?"ORDERHIDE on: the cuff's order list follows the group\n":"ORDERHIDE on: hide and show are said to the group (the setter is off: order_hide_apply)\n")
                         :("ORDERHIDE unavailable: "+ohWhy+"\n").c_str());
                if(!ohOn)health.unsupported("order_hide","the cuff's order list does not follow the group here (the game's order code differs)",mod::nowMs());}
            if(ohOn&&ssYou>0){
                std::map<uint64_t,uint8_t> details;for(auto& o:orders)details[o.id]=o.detail;
                const bool shared=sharedStoryNow(now);
                if(ohSharedSeen!=int(shared)){ohSharedSeen=int(shared);
                    note(shared?"ORDERHIDE this group plays one shared story: the cuff's order list follows the group\n"
                               :"ORDERHIDE this is not one shared story here (each our own story, Own pace, or a server that shares no story orders): the cuff's order list stays this game's own\n");}
                auto out=ohFollow.step(oh::readLocals(orderSnap.table(*sampler,sampler->base,now),details),t,config.orderHideApply&&bool(ohSet),shared);
                for(auto& e:out.say)say.push_back(e);
                for(auto& l:out.log)note(("ORDERHIDE "+l+"\n").c_str());
                for(auto& s:out.set){
                    const auto locals=oh::readLocals(orderSnap.table(*sampler,sampler->base,now,0),details);bool ok=false;
                    for(auto& l:locals)if(l.mission==s.mission){ohSet(l.record,s.hide);ok=true;}
                    ohFollow.applied(s.mission,ok,t);
                    note(("ORDERHIDE "+std::string(s.hide?"hid":"showed")+" order "+std::to_string(s.mission)+(ok?"":" (not in the table)")+"\n").c_str());}}}
        // ---- The difficulty.
        if(config.settingMatch&&now>=smAt){
            smAt=now+5000;
            if(auto d=sm::readDifficulty(*sampler)){
                smBook.mine(sm::Difficulty,*d);
                if(sm::shouldSay(*d,smSaid,now,smSaidAt)){smSaid=*d;smSaidAt=now;say.push_back(sm::toEvent(sm::Difficulty,*d));}}
            auto w=smBook.warn(sm::Difficulty);if(!w.empty())note(("SETTINGS "+w+" (a warning only: nobody is refused)\n").c_str());}
        // ---- The subtitles.
        if(config.subtitleRelay){
            if(!srTried){srTried=true;auto why=sr::install(*sampler);srOn=why.empty();
                note(srOn?(config.subtitleRelayApply?"SUBRELAY on: this game's subtitles are said to the group and the group's shown\n":"SUBRELAY on: this game's subtitles are said to the group (showing the group's is off: subtitle_relay_apply)\n")
                         :("SUBRELAY unavailable: "+why+"\n").c_str());
                if(!srOn)health.unsupported("subtitle_relay","subtitles are not relayed here (the game's subtitle code differs)",mod::nowMs());}
            if(srOn){
                unsigned sent=0;
                for(auto& s:sr::takeSeen()){
                    const uint64_t key=sr::hashKey(s.key);
                    if(!s.show){srBook.localRemoved(key,now);say.push_back(sr::remove(key));continue;}
                    if(sent>=4||!world::orderflags::text(s.text,world::orderflags::SubtitleTextMost)||s.text.empty())continue;
                    sr::Line l;l.key=key;l.word5=s.p5;l.word6=s.p6;l.mode=s.mode>2?0:s.mode;l.text=s.text;
                    if(world::orderflags::text(s.speaker,world::orderflags::SubtitleSpeakerMost))l.speaker=s.speaker;
                    for(auto k:srBook.localShown(key,now))if(config.subtitleRelayApply)sr::applyRemove(*sampler,k);   // this game has its own talk now
                    say.push_back(sr::show(l));++sent;}}}
        if(!say.empty())if(auto* courier=groupCourier())courier->send(say);
    }
    // titleload TYPE INDEX, roomwake ID, ordergate status, orderhide ID 0|1 (lab).
    void Runtime::runStorySmallLab(const std::string& text,bool gameContext){
        std::istringstream line(text);std::string verb;line>>verb;
        const auto stamp=mod::runStamp();
        const auto args=mod::commands::arguments(text,verb,stamp);
        if(!args&&!mod::labreads::parseWord(text,stamp,verb.c_str()))return;
        std::istringstream in(args.value_or(""));
        if(!sampler||!gameContext){note(("LAB "+verb+" refused: not on the game thread\n").c_str());return;}
        if(verb=="titleload"){
            std::string rest;std::getline(in,rest);auto spec=mod::titleflow::parse(rest);
            if(!spec){note("TITLE titleload refused: expected TYPE INDEX (type 0..15, index 0..999)\n");return;}
            note(mod::titleflow::titleLoad(*sampler,*spec)?"TITLE titleload: asked the game to load the save\n":"TITLE titleload: the title is not up (or the load code differs)\n");}
        else if(verb=="cutwatch"){
            // cutwatch [status]: the mode in force and why, the guard, the fade; cutwatch fade: a test cover now (the screen is cut to black and
            // faded in 0.7 s later; its states are in the log as MOVEFADE lines). Lab only: refused in a release build.
            std::string sub;in>>sub;const uint64_t nowU=mod::nowMs();
            if(sub.empty()||sub=="status"){note((watchStatus(nowU)+"\n").c_str());return;}
            if(sub=="fade"){
#ifdef COOP_RELEASE
                note("CUTWATCH fade refused: refused in a release build (lab only)\n");
#else
                // fade [hold SECONDS]: with hold (at most 30) the player view reads as down for that long, so the fade in must wait and the cover
                // ends only after it (the screen is black meanwhile; a hold over 10 s also shows the log line that says so)
                std::string arg;long hold=0;in>>arg>>hold;
                const bool held=arg=="hold"&&hold>0;
                const bool ok=coverMove(held?"a test, held":"a test",nowU);
                if(ok&&held)cwHoldUntil=nowU+uint64_t(std::min(hold,30L))*1000;   // after the cut to black: the start needs the view up
                note(ok?"CUTWATCH fade: the screen is covered\n":"CUTWATCH fade: no cover (see MOVEFADE)\n");
#endif
                return;}
            note("CUTWATCH usage: cutwatch [status|fade] (then the stamp)\n");}
        else if(verb=="roomwake"){
            long id=-1;in>>id;
            if(id<0||id>0xffffff){note("ROOM roomwake refused: expected a room id\n");return;}
            note(mod::titleflow::roomWake(*sampler,uint32_t(id))?("ROOM roomwake "+std::to_string(id)+": called (from the open world this does not load the room)\n").c_str():"ROOM roomwake: the game's function differs\n");}
        else if(verb=="titleflow"){
            std::string sub;in>>sub;const double nowMs=double(mod::nowMs());
            if(sub.empty()||sub=="status"){
                // Read-only: the pinned native New Game candidate (nothing is called) and the title readiness a future
                // adapter would require. Automatic entry stays off; ng_adapter stays "off" unless title_flow_newgame_lab is set.
                const uint64_t nowU=mod::nowMs();
                const auto ngPin=mod::titleflow::newGamePinsDiffer(*sampler);
                const auto obs=mod::titleflow::titleObservation(*sampler,nowU);
                std::string adapterText="ng_adapter=off";
                if(config.titleFlowNewGameLab){
                    tfNewGameAdapter.syncEpoch(tfCoord.epochGeneration());
                    const bool inW=inWorldNow();
                    const auto uFocus=mod::ui::read(*sampler,sampler->base,inW,true);
                    const auto cv=tfCoord.newGameState(double(nowU));
                    const auto din=mod::titleflow::buildLiveNewGameDispatchInput(*sampler,tfCoord,uFocus,nowU,
                        config.titleFlowApply,config.titleFlowNewGameLab,false,cv.directiveNonce);
                    const auto dv=tfNewGameAdapter.evaluate(din);
                    adapterText=mod::titleflow::adapterStatusText(true,dv,din.textSizePanel,din.titleState);
                }
                note(("TITLEFLOW status: "+tfCoord.describe(nowMs)+" apply="+(config.titleFlowApply?"1":"0")+" gate_hook="+(mod::titleflow::titleGateInstalled()?"1":"0")
                      +" ng_candidate="+(ngPin.empty()?"pinned":"differs")+" ng_title_ready="+(mod::titleflow::newGameTitleReady(*sampler)?"1":"0")
                      +" "+mod::titleflow::observeStatusText(obs)+" "+adapterText+"\n").c_str());
                return;
            }
            if(sub=="adapter"){
                // Read-only pre-accept diagnostic: inspects the text-size panel, live title fields, input lock, and
                // coordinator readiness, plus names every unresolved runtime prerequisite. Never calls the game.
                const uint64_t nowU=mod::nowMs();
                tfNewGameAdapter.syncEpoch(tfCoord.epochGeneration());
                const bool inW=inWorldNow();
                const auto uFocus=mod::ui::read(*sampler,sampler->base,inW,true);
                const auto cv=tfCoord.newGameState(double(nowU));
                const auto din=mod::titleflow::buildLiveNewGameDispatchInput(*sampler,tfCoord,uFocus,nowU,
                    config.titleFlowApply,config.titleFlowNewGameLab,false,cv.directiveNonce);
                const auto dv=tfNewGameAdapter.evaluate(din);
                note(("TITLEFLOW adapter: "+mod::titleflow::adapterStatusText(config.titleFlowNewGameLab,dv,din.textSizePanel,din.titleState,true)
                      +" detail=\""+dv.detail+"\" "+mod::titleflow::unresolvedNewGamePrerequisites()+"\n").c_str());
                return;
            }
            if(sub=="launch"||sub=="direct"){
#ifdef COOP_RELEASE
                note("TITLEFLOW launch aborted (release_build): disposable New Game launch adapter is refused in release builds\n");
                return;
#else
                if(!config.titleFlow||!config.titleFlowApply||!config.titleFlowNewGameLab){
                    note("TITLEFLOW launch aborted (opt_in_off): explicit disposable opt-in (title_flow, title_flow_apply, title_flow_newgame_lab) is required\n");
                    return;
                }
                const uint64_t nowU=mod::nowMs();
                std::string rest;std::getline(in,rest);
                const auto first=rest.find_first_not_of(" \t");
                uint64_t reqNonce=0;
                if(first!=std::string::npos){
                    auto parsed=mod::titleflow::parseNewGameNonce(rest.substr(first));
                    if(!parsed){
                        note("TITLEFLOW launch aborted (malformed_nonce): expected decimal nonce 1..4294967295\n");
                        return;
                    }
                    reqNonce=*parsed;
                }else{
                    reqNonce=tfCoord.newGameState(double(nowU)).directiveNonce;
                }
                const bool inW=inWorldNow();
                const auto uFocus=mod::ui::read(*sampler,sampler->base,inW,true);
                if(sub=="launch"){
                    // The ordinary explicit launch path: still fail-closed at the runtime-proof gate; it never calls.
                    const auto dv=mod::titleflow::dispatchNewGameNative(tfNewGameAdapter,*sampler,tfCoord,uFocus,nowU,
                        config.titleFlowApply,config.titleFlowNewGameLab,false,reqNonce);
                    note((std::string("TITLEFLOW launch ")+(dv.allow?"dispatched":"aborted")+
                          " ("+mod::titleflow::newGameAbortCode(dv.abort)+"): "+dv.detail+"\n").c_str());
                }else{
                    // The one-shot lab-only direct invocation: the only path past the proof gate, guarded by the
                    // MinGW VEH trampoline in titleflow.cpp. It never runs automatically and only once per process.
                    const auto cv=tfCoord.newGameState(double(nowU));
                    std::string why;
                    const auto dv=mod::titleflow::dispatchNewGameLabOnce(tfNewGameAdapter,*sampler,tfCoord,uFocus,nowU,
                        config.titleFlowApply,config.titleFlowNewGameLab,reqNonce,
                        [&](uint64_t inst){return mod::titleflow::invokeNewGameNativeGuarded(*sampler,inst,cv.directiveDifficulty,why);});
                    note((std::string("TITLEFLOW direct ")+(dv.allow?"dispatched":"aborted")+
                          " ("+mod::titleflow::newGameAbortCode(dv.abort)+"): "+dv.detail+
                          (why.empty()?"":(" ["+why+"]"))+"\n").c_str());
                }
                return;
#endif
            }
            if(sub=="observe"){
                // The one opt-in lab observation of the live DSUITitleMenuFunction: patches only its Update vtable slot,
                // records `this` and forwards every call; it never starts New Game and installs nothing by default.
                std::string arg;in>>arg;
                if(arg=="on"||arg=="1"){
                    const auto why=mod::titleflow::installTitleObservation(*sampler);
                    note(why.empty()?"TITLEFLOW observe on: the title menu Update slot is watched (read-only; New Game is not called)\n"
                                    :("TITLEFLOW observe refused: "+why+"\n").c_str());
                }else if(arg=="off"||arg=="0"){
                    mod::titleflow::uninstallTitleObservation();
                    note("TITLEFLOW observe off: the title menu Update slot is restored\n");
                }else{
                    const auto obs=mod::titleflow::titleObservation(*sampler,mod::nowMs());
                    note(("TITLEFLOW observe: "+mod::titleflow::observeStatusText(obs)+"\n").c_str());
                }
                return;
            }
            if(!config.titleFlow){note("TITLEFLOW lab refused: title_flow is off\n");return;}
            auto diffArg=[&]()->int{
                int d=-1;if(in>>d)return d;
                if(auto cur=mod::settingsmatch::readDifficulty(*sampler))return *cur;
                return 2;
            };
            std::string err;
            if(sub=="ready"){int d=diffArg();err=d<0||d>4?"difficulty must be 0..4":tfCoord.readyNewGame(uint8_t(d),nowMs);}
            else if(sub=="newgame"){int d=diffArg();err=d<0||d>4?"difficulty must be 0..4":tfCoord.startNewGame(uint8_t(d),nowMs);}
            else if(sub=="gate"){err=tfCoord.gateLoad(nowMs);}
            else if(sub=="allow"){
                std::string rest;std::getline(in,rest);
                auto first=rest.find_first_not_of(" \t");
                if(first==std::string::npos||rest.substr(first)=="any")err=tfCoord.allowLoad(std::nullopt,nowMs);
                else if(rest.substr(first)=="continue")err=tfCoord.allowLoad(mod::titleflow::ContinueSpec,nowMs);
                else if(auto sp=mod::titleflow::parse(rest))err=tfCoord.allowLoad(*sp,nowMs);
                else err="expected continue, any, or TYPE INDEX";
            }else if(sub=="cancel"){err=tfCoord.cancel(nowMs);}
            else err="expected status, observe [on|off], adapter, launch [NONCE], direct [NONCE], ready [DIFF], newgame [DIFF], gate, allow [continue|any|TYPE INDEX], or cancel";
            if(!err.empty()){note(("TITLEFLOW lab refused: "+err+"\n").c_str());return;}
            ssAt=0;   // run tickStorySmall on the next game tick to publish the gate, send events and dispatch any trigger
            note(("TITLEFLOW lab "+sub+": "+tfCoord.describe(nowMs)+"\n").c_str());
        }
        else if(verb=="ordergate"){
            std::string sub;in>>sub;
            if(sub.empty()||sub=="status"){
                const double nowMs=double(mod::nowMs());
                const bool sharing=config.shareStoryCases;
                mod::ordergate::Status st;
                st.on=ogOn;st.apply=config.orderGateApply;st.installed=mod::ordergate::installed();
                st.sharing=sharing;st.wideSeconds=ogWide.seconds();
                st.wideOn=sharing&&ogWide.on(nowMs);st.wideLeftMs=st.wideOn?ogWide.leftMs(nowMs):0;
                st.opened=ogWide.opened();st.extended=ogWide.extended();st.suspended=ogWide.suspended();
                st.holding=ogHolder.holding();st.counts=mod::ordergate::counts();st.lead=storyLeadOne;st.waiting=ogRetry.pending();st.repeated=ogRetry.repeated();st.dropped=ogRetry.dropped();st.gaveUp=ogRetry.gaveUp();
                note(("ORDERGATE status: "+mod::ordergate::statusLine(st)+"\n").c_str());
            }else note("ORDERGATE lab refused: expected status\n");
        }
        else if(verb=="orderhide"){
            long id=-1,hide=-1;in>>id>>hide;
            if(id<1||hide<0||hide>1){note("ORDERHIDE lab refused: expected ORDER 0|1\n");return;}
            try{
                auto set=mod::orderhide::nativeSet(*sampler);std::map<uint64_t,uint8_t> details;
                const auto& table=orderSnap.table(*sampler,sampler->base,mod::nowMs(),0);
                for(auto& o:orderSnap.orders(*sampler,sampler->base,mod::nowMs()))details[o.id]=o.detail;
                bool done=false;for(auto& l:mod::orderhide::readLocals(table,details))if(l.mission==uint64_t(id)){set(l.record,hide==1);done=true;}
                note(done?("ORDERHIDE lab: order "+std::to_string(id)+(hide?" hidden\n":" shown\n")).c_str():"ORDERHIDE lab: that order is not under way here (or is a main order)\n");
            }catch(const std::exception& e){note((std::string("ORDERHIDE lab unavailable: ")+e.what()+"\n").c_str());}}
    }
}
