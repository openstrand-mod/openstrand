#include "runtime.h"
namespace mod_runtime {
    std::string Runtime::cutvoteState() const {
        return "CUTVOTE source="+std::string(mod::cutscene::sourceName(cutvoteScene.source))+" id="+std::to_string(cutvoteScene.id)
            +" occurrence="+std::to_string(cutvoteScene.occurrence)+" active="+std::to_string(cutvoteScene.active)
            +" skippable="+std::to_string(cutvoteScene.skippable)+" each="+std::to_string(cutvoteBypass||cutvoteRule==mod::cutscene::Rule::Each)
            +" allow="+std::to_string(cutvoteStep.allowLocalSkip)+" attempts="+std::to_string(cutvoteTrigger.attempts());
    }
    bool Runtime::cutvoteRequest(){
        std::unique_lock<std::timed_mutex> guard(mutex,std::try_to_lock);
        if(!guard)return true; // never hold a native menu waiting for the transport or another callback
        tickCutvote(mod::nowMs(),true);return cutvoteBypass||cutvoteStep.allowLocalSkip;
    }
    void Runtime::cutvoteCast(){
        std::unique_lock<std::timed_mutex> guard(mutex,std::try_to_lock);if(!guard)return;
        cutvote.vote(cutvoteScene.id,true,mod::nowMs());
    }
    // cutstate.h: this player's cutscene (kind, the root behind his entity) read and held steady; the root names the scene for the vote, the others in
    // the same cutscene (and the ones in another) are counted from what the server hands out. Read only.
    void Runtime::cutStateTick(uint64_t now){
        namespace cs=mod::cutstate;
        if(!cutStateTried){cutStateTried=true;cutStateWhy=cs::verify(*sampler);
            note(cutStateWhy.empty()?"CUTSTATE on: the cutscene a player is in is read from their sequence and named from the story tables\n":("CUTSTATE unavailable: "+cutStateWhy+"\n").c_str());
            if(!cutStateWhy.empty())health.unsupported("cutscene_state","who is in which cutscene is not read here (the game's sequence code differs)",mod::nowMs());}
        if(!cutStateWhy.empty())return;
        const auto reading=cs::read(*sampler,localNow().entity);
        const auto before=cutTrack.now().kind;const auto& o=cutTrack.feed(reading,double(now));
        cutvoteIdentity.expectRoot(1500);
        cutvoteIdentity.root(o.kind!=cs::Kind::None&&o.rootKnown?&o.root:nullptr);
        const bool rootTold=mod::cutstate::rootNews(o,cutStateRootSeen);   // a root read after the cutscene began is said too
        if(o.kind!=before||o.cutNo!=cutStateNo||rootTold){
            cutStateNo=o.cutNo;
            std::string line="CUTSTATE "+std::string(cs::kindName(o.kind));
            if(o.kind!=cs::Kind::None){
                line+=" no "+std::to_string(o.cutNo);
                if(o.rootKnown){const auto name=mod::cutnames::ofRoot(o.root);line+=" root "+cs::hex(o.root)+(name.known?" "+name.text:std::string(" (not in the story tables)"));}
                else line+=" root unknown ("+std::string(reading.why)+")";
                if(o.frameKnown)line+=" frame "+std::to_string(o.frame)+"/"+std::to_string(o.stop);}
            note((line+"\n").c_str());}
        // Who else is in it: the entries the server handed out, by their key (the vote's key of the root's GUID and kind).
        if(!cutvoteScene.active||cutvoteScene.source!=mod::cutscene::IdSource::SequenceUuid){cutStateTold=0;return;}
        const auto key=uint64_t(mod::cutscene::keyOf(cutvoteScene.id));
        const auto cuts=cutvoteGroup.together.cuts(double(now),mod::cutscene::GroupView::StaleMs);
        unsigned same=0,other=0;std::string elsewhere;
        for(auto& c:cuts){if(c.key==key)same+=unsigned(c.parties.size());else{other+=unsigned(c.parties.size());
            if(elsewhere.empty()){const auto n=mod::cutnames::ofKey(int64_t(c.key));if(n.known)elsewhere=n.name;}}}
        const uint64_t shape=(uint64_t(same)<<32)|other;
        if(shape!=cutStateTold&&now>=cutStateLogAt){cutStateTold=shape;cutStateLogAt=now+2000;
            const auto mine=mod::cutnames::ofKey(int64_t(key));
            note(("CUTSTATE group: "+std::to_string(same)+" other player(s) in this cutscene"+(mine.known?" ("+mine.name+")":std::string())+", "+std::to_string(other)+" in another"+(elsewhere.empty()?std::string():" ("+elsewhere+")")+"\n").c_str());
            if(same||other)storyLines.push_back(mod::debugmenu::wide(same?std::to_string(same)+" other player(s) in this cutscene"+(other?", "+std::to_string(other)+" in another":std::string())+".":std::to_string(other)+" player(s) in another cutscene."));}
    }
    void Runtime::tickCutvote(uint64_t now,bool intercept){
        using namespace mod::cutscene;
        if(!sampler||!config.gameThread||!dispatchVerified)return;
        const Own own{config.cutsceneSkip,config.cutsceneVoteSeconds,config.cutsceneWindowSeconds,config.cutsceneTogether};
        auto settings=cutvotePolicy.settings(own,now);
        const auto mode=tickMode(settings.rule,cutvoteLab,cutvoteScene.active,config.cutsceneState);
        if(mode==Tick::Skip)return;
        // Each (the default) means nobody votes, not that nobody reads: the cutscene the player is in is still read for the follow (cutfollow.h).
        if(mode==Tick::ReadOnly){cutStateTick(now);return;}
        // Courier reads are shared with the other event consumers. They arrive while the world is gated too.
        if(!config.strandToken.empty()&&settings.rule!=Rule::Each&&!intercept)groupCourier();
        if(now>=cutvoteOrdersAt){cutvoteOrdersAt=now+250;
            cutvoteIdentity.orders(orderSnap.orders(*sampler,sampler->base,now));}
        if(config.cutsceneState)cutStateTick(now);
        auto state=mod::cutscene::read(*sampler);auto scene=cutvoteIdentity.sample(state,now);
        const bool changed=scene.id!=cutvoteScene.id||scene.occurrence!=cutvoteScene.occurrence||scene.active!=cutvoteScene.active;
        if(changed||settings.rule!=cutvoteRule){
            // A menu callback is still using its copied vtable. Restore on the next ordinary tick, after it returns.
            if(!intercept)native::sync(*sampler,state,false,{},{});
            cutvoteTrigger.reset();cutvoteBypass=false;
            if(cutvoteScene.active)cutvote.leave(cutvoteScene.id,Why::Ended,now);
            if(scene.loading)cutvote.reset();
            if(scene.active){cutvote.enter(scene.id,scene.kind,scene.skippable,now);note(("CUTVOTE identity="+std::string(sourceName(scene.source))+" id="+std::to_string(scene.id)+" occurrence="+std::to_string(scene.occurrence)+"\n").c_str());}
        }
        cutvoteScene=scene;cutvoteRule=settings.rule;
        View view;view.settings=settings;view.hostIsMe=cutvoteGroup.host;view.gone=cutvoteGroup.gone;
        // No nearby-roster LEAVE is called a disconnect: the relay also removes players when their pose is hidden
        // by a cutscene. Explicit cutscene leaves and the planner's 45 s timeout supply departure evidence.
        view.online=crowd&&crowd->client().online();
        if(crowd)view.nearby=unsigned(crowd->client().nearby().size());
        if(cutvoteBypass)cutvote.leave(scene.id,Why::Ended,now); // stop counting an instance that cannot intercept
        // A separate input, not the transient OnSkip pulse. modKey includes the scripted keyboard path.
        cutvote.holdSkip(keyFree(0x79)&&modKey(0x79),now); // F10, hold 3 s
        cutvoteStep=cutvote.step(view,now);
        if(cutvoteBypass){cutvoteStep.allowLocalSkip=true;cutvoteStep.skip=false;cutvoteStep.hud.clear();}
        bool needed=scene.active&&scene.skippable&&settings.rule!=Rule::Each&&!cutvoteStep.allowLocalSkip&&!cutvoteBypass;
        if(!intercept){
            // Not installed yet (no menu to intercept, so nothing to skip with either) is no failure: the next callback tries again.
            if(!native::sync(*sampler,state,needed,[this]{return cutvoteRequest();},[this]{cutvoteCast();})&&needed&&!native::healthy()){
                cutvoteBypass=true;cutvoteStep.allowLocalSkip=true;
                cutvoteStep.skip=false;cutvoteStep.say.clear();cutvoteStep.hud.clear();
                cutvote.leave(scene.id,Why::Ended,now);
                if(!cutvoteWarned){cutvoteWarned=true;note("CUTVOTE menu interception unavailable; each player's skip applies\n");health.unsupported("cutscene_skip","cutscenes cannot be voted on together here (the game's menu differs); each player skips alone",mod::nowMs());}
            }
        }
        for(auto& line:cutvoteStep.log){
            note((line+"\n").c_str());
            // Decision results outlast the cutscene HUD. Keep the player-facing part, without the scene id.
            const auto vote=line.find(" skipped by vote: ");
            if(vote!=std::string::npos)storyLines.push_back(mod::debugmenu::wide("Cutscene"+line.substr(vote)+"."));
            else if(line.find(" already decided by the group: skipping")!=std::string::npos)storyLines.push_back(u"Cutscene already decided by the group: skipping.");
            else if(line.find(" the vote ran out: skip again to skip alone")!=std::string::npos)storyLines.push_back(u"Cutscene vote ran out: skip again to skip alone.");
            else if(line.find(" skip held: skipping alone")!=std::string::npos)storyLines.push_back(u"Cutscene: skipping alone.");
            else if(line.find(" the game did not skip: skip it yourself")!=std::string::npos)storyLines.push_back(u"The game did not skip the cutscene: skip it yourself.");
        }
        if(!intercept&&!cutvoteStep.say.empty())if(auto* out=groupCourier())out->send(cutvoteStep.say);
        // An intercepted request must not eat unsent planner events generated while refreshing.
        if(intercept&&!cutvoteStep.say.empty()&&enemyCourier)enemyCourier->send(cutvoteStep.say);
        if(!intercept&&(cutvoteStep.hud!=cutvoteHud||(!cutvoteStep.hud.empty()&&!cutvoteHudUp))&&(cutvoteStep.hud.empty()||now>=cutvoteHudAt)){
            cutvoteHudAt=now+500;
            if(cutvoteHudUp&&jobHud){jobHud->hide();cutvoteHudUp=false;}
            cutvoteHud=cutvoteStep.hud;
            if(telopOwner.hide(mod::jobrunner::Telop::Who::Early)&&jobHud)jobHud->hide();   // the early-finish question gives way
            if(!cutvoteHud.empty()&&jobHudReady()){mod::help::Place place;place.y=800;
                cutvoteHudUp=jobHud->show(u"Cutscene",mod::debugmenu::wide(cutvoteHud),place);}}
        if(cutvoteStep.skip&&cutvoteStep.skipId==scene.id)cutvoteTrigger.ask(scene);
        if(!intercept){Trigger::Ops ops;
            ops.open=[this]{return native::open(*sampler,cutvoteScene);};
            ops.skip=[this]{return native::skip(*sampler,cutvoteScene);};
            cutvoteTrigger.tick(scene,now,ops);
            if(cutvoteTrigger.exhausted())cutvoteBypass=true;
        }
        if(!scene.active&&!cutvoteTrigger.pending())cutvoteLab=false;
    }
    // The lab's line (puppet.environment): `flow camera|results on|off`, `flow scenes off|repeated|all`, `flow watch on|off`.
    void Runtime::flowLine(const std::string& line){
        std::istringstream in(line);std::string what,value;in>>what>>value;const bool on=value=="on";
        if(what=="loading")config.skipLoadingWait=on;else if(what=="camera"){config.skipBtCamera=on;if(!on)flowCamera.restore([this](uint64_t a,const void* p,size_t n){return liveWriteReady()&&liveWrite(a,p,n);});}
        else if(what=="results")config.skipResults=on;else if(what=="scenes"&&mod::flow::scenesOf(value))config.skipScenes=value;else if(what=="watch")flowWatch=on;
        else{note("FLOW lab: camera|results|loading|watch on|off, scenes off|repeated|all\n");return;}
        note(("FLOW lab: camera "+std::string(config.skipBtCamera?"on":"off")+", results "+(config.skipResults?"on":"off")+", loading "+(config.skipLoadingWait?"on":"off")+", scenes "+config.skipScenes+", watch "+(flowWatch?"on":"off")+"\n").c_str());}
    // What he has seen before, gone through by itself (flow.h). His own game only.
    void Runtime::tickFlow(uint64_t now){
        if(!sampler||!config.gameThread||!dispatchVerified||(!config.skipBtCamera&&!config.skipResults&&config.skipScenes=="off"&&!config.skipLoadingWait&&!flowWatch))return;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        const auto read=[this](uint64_t a,void* p,size_t n){return sampler->read(a,p,n);};
        const auto write=[this](uint64_t a,const void* p,size_t n){return liveWriteReady()&&liveWrite(a,p,n);};
        const auto pointer=[&](uint64_t a){uint64_t p=0;return a&&read(a,&p,8)?p:0;};
        const uint64_t hub=pointer(sampler->base+mod::game::UIHub::Slot);
        if(flowWatch){   // lab: the slow motion the scanner's scene asks for (its id decides the camera), and the page after a delivery
            uint32_t demo=0;if(const auto player=cache.available?pointer(sampler->base+mod::game::DSPlayerSystem::Slot):0)read(player+mod::flow::PlayerDemo,&demo,4);
            char c[160];const auto r=hub?pointer(hub+mod::flow::HubResults):0;uint8_t part=0,held=0;int32_t at=0,count=0;if(r&&pointer(r)==sampler->base+mod::flow::ResultsVtable){read(r+mod::flow::ResultsPart,&part,1);read(r+mod::flow::ResultsAuto,&held,1);read(r+mod::flow::ResultsNow,&at,4);read(r+mod::flow::ResultsCount,&count,4);}
            std::snprintf(c,sizeof c,"FLOW demo %08x results %s part %u auto %u at %d of %d\n",demo,r?"up":"none",part,held,at,count);if(flowSaw!=c){flowSaw=c;note(c);}}
        if(config.skipResults&&hub){using P=mod::flow::Page;const auto did=flowResults.tick(read,write,pointer(hub+mod::flow::HubResults),[this](uint64_t r){return sampler->base+r;});
            if(did!=P::None)note(did==P::Held?"FLOW results: the game's own auto-skip on\n":"FLOW results: the last page confirmed\n");}
        if(config.skipBtCamera&&now>=flowAt+1000){flowAt=now;
            const uint64_t profile=pointer(sampler->base+mod::settingsmatch::ProfileGlobalRva),options=profile?pointer(profile+mod::settingsmatch::ProfileBlock+mod::settingsmatch::ProfileBytes):0;
            if(flowCamera.tick(read,write,options,cache.available?pointer(sampler->base+mod::game::DSPlayerSystem::Slot):0))note("FLOW the camera at BTs: the game's own option on\n");}
        // The world is loaded and the loading screen waits for "Resume game": pressed once that held for a moment (areachange.h, the group's travel does the same).
        if(config.skipLoadingWait){
            if(!flowLoadPins){auto s=*sampler;if(s.sections.empty())s.sections=mod::areachange::imageSections(s);flowLoadPins=mod::areachange::pins(s);}
            if(!flowLoadPins->empty()){if(flowLoadAt!=~0ull){flowLoadAt=~0ull;note(("FLOW loading screens: not on this build: "+*flowLoadPins+"\n").c_str());}}
            else if(!mod::areachange::acceptWaiting(mod::areachange::read(*sampler)))flowLoadAt=0;
            else if(!flowLoadAt)flowLoadAt=now;
            else if(now>=flowLoadAt+800){flowLoadAt=now+1200;const uint64_t f=sampler->base.at(mod::areachange::PressAccept);if(!mod::image::unmapped(f)){reinterpret_cast<void(*)(void*)>(f)(nullptr);note("FLOW loading screen: resumed by itself\n");}}}
        // Under a vote the group decides: there his vote is cast (tickCutvote). Alone or each for himself the game's own skip is asked.
        const auto want=mod::flow::scenesOf(config.skipScenes).value_or(mod::flow::Scenes::Off);
        if(want==mod::flow::Scenes::Off)return;
        const bool vote=cutvoteRule!=mod::cutscene::Rule::Each&&cutvoteScene.active;
        mod::cutscene::Scene scene=cutvoteScene;
        if(!vote){const auto state=mod::cutscene::read(*sampler);const auto& o=cutTrack.now();flowIdentify.expectRoot(1500);flowIdentify.root(o.kind!=mod::cutstate::Kind::None&&o.rootKnown?&o.root:nullptr);
            mod::cutscene::native::sync(*sampler,state,false,{},{});scene=flowIdentify.sample(state,now);}
        const auto& o=cutTrack.now();const bool repeated=o.kind!=mod::cutstate::Kind::None&&o.rootKnown&&flowListed.has(read,sampler->base+mod::flow::SceneList,o.root);
        const bool others=config.cutsceneFollow&&crowd&&crowd->client().online()&&!crowd->client().nearby().empty();
        if(flowSkipper.ask(scene.occurrence,scene.active,scene.skippable,want==mod::flow::Scenes::All||repeated,others,now)){
            note(("FLOW scene "+std::to_string(scene.id)+(repeated?" (one the game repeats)":"")+": skipped by itself\n").c_str());
            if(vote)cutvote.vote(scene.id,true,now);else flowTrigger.ask(scene);}
        if(!vote){mod::cutscene::Trigger::Ops ops;ops.open=[&]{return mod::cutscene::native::open(*sampler,scene);};ops.skip=[&]{return mod::cutscene::native::skip(*sampler,scene);};flowTrigger.tick(scene,now,ops);}
        if(!scene.active&&!flowTrigger.pending())flowTrigger.reset();
#else
        (void)now;
#endif
    }
}
